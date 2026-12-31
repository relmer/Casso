#include "Pch.h"

#include "Controllers/GamePortInputMixer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SetSink
//
//  Points the mixer at the machine it writes to, or at nothing. A different
//  sink may hold any state, so the next write covers every field.
//
////////////////////////////////////////////////////////////////////////////////

void GamePortInputMixer::SetSink (IGamePortSink * sink)
{
    std::unique_lock<std::mutex>  lock (m_mutex);



    m_sink       = sink;
    m_hasApplied = false;

    lock.unlock();
    ScheduleApply();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetApplyThread
//
//  Names the one thread allowed to write the machine, and how to wake it.
//  A submission from any other thread records its values and calls
//  requestFlush, at most once until that thread flushes; the woken thread
//  then calls FlushPending. With no apply thread set, every caller writes
//  inline, which is what single-threaded tests want.
//
////////////////////////////////////////////////////////////////////////////////

void GamePortInputMixer::SetApplyThread (std::thread::id applyThread, std::function<void()> requestFlush)
{
    std::lock_guard<std::mutex>  lock (m_mutex);



    m_applyThread    = applyThread;
    m_requestFlush   = std::move (requestFlush);
    m_flushRequested = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetAxisOwner
//
//  Chooses which source drives every axis at once. The new owner's last
//  contribution takes effect immediately, so a source that has been
//  submitting all along does not wait for its next change.
//
////////////////////////////////////////////////////////////////////////////////

void GamePortInputMixer::SetAxisOwner (AxisOwner owner)
{
    std::unique_lock<std::mutex>  lock    (m_mutex);
    bool                          changed = false;



    for (AxisOwner & axisOwner : m_owners)
    {
        changed   = changed || axisOwner != owner;
        axisOwner = owner;
    }

    lock.unlock();

    if (changed)
    {
        ScheduleApply();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetAxisOwner
//
//  Chooses which source drives one axis. Each axis has exactly one owner, so
//  handing an axis to a source displaces its previous owner for that axis
//  and no other.
//
////////////////////////////////////////////////////////////////////////////////

void GamePortInputMixer::SetAxisOwner (size_t axis, AxisOwner owner)
{
    HRESULT                       hr      = S_OK;
    std::unique_lock<std::mutex>  lock    (m_mutex);
    bool                          changed = false;



    CBRA (axis < GamePortContribution::kAxisCount);

    changed        = m_owners[axis] != owner;
    m_owners[axis] = owner;
    lock.unlock();

    if (changed)
    {
        ScheduleApply();
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Submit
//
//  Records what one source currently asks of the game port. Nothing is
//  written when the contribution is unchanged.
//
////////////////////////////////////////////////////////////////////////////////

void GamePortInputMixer::Submit (GamePortSource source, const GamePortContribution & contribution)
{
    HRESULT                       hr      = S_OK;
    std::unique_lock<std::mutex>  lock    (m_mutex);
    size_t                        index   = static_cast<size_t> (source);
    bool                          changed = false;



    CBRA (index < kSourceCount);

    changed = !(m_contributions[index] == contribution);
    m_contributions[index] = contribution;
    lock.unlock();

    if (changed)
    {
        ScheduleApply();
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReleaseSource
//
//  Returns one source to rest: no axes, no buttons.
//
////////////////////////////////////////////////////////////////////////////////

void GamePortInputMixer::ReleaseSource (GamePortSource source)
{
    Submit (source, GamePortContribution());
}





////////////////////////////////////////////////////////////////////////////////
//
//  NotifyMachineRebuilt
//
//  The machine's devices were replaced, so nothing the mixer wrote before is
//  in them. The next write covers every field, and it is scheduled now rather
//  than waiting for the next input change. This is also what delivers a write
//  the sink refused while the rebuild held the machine.
//
////////////////////////////////////////////////////////////////////////////////

void GamePortInputMixer::NotifyMachineRebuilt()
{
    std::unique_lock<std::mutex>  lock (m_mutex);



    m_hasApplied = false;
    lock.unlock();

    ScheduleApply();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlushPending
//
//  Apply thread. Writes the target state if it differs from what was last
//  written. Returns true when the machine holds the target state afterward.
//  The sink runs outside the lock, so a submission from another thread during
//  the write is recorded and requests another flush rather than blocking.
//
////////////////////////////////////////////////////////////////////////////////

bool GamePortInputMixer::FlushPending()
{
    std::unique_lock<std::mutex>    lock       (m_mutex);
    IGamePortSink                 * sink       = m_sink;
    GamePortState                   target     = ComputeTargetLocked();
    GamePortState                   last       = m_lastApplied;
    bool                            hasApplied = m_hasApplied;
    bool                            applied    = false;
    bool                            upToDate   = false;



    m_flushRequested = false;
    lock.unlock();

    if (sink != nullptr && !(hasApplied && target == last))
    {
        applied = sink->TryApply (target, hasApplied ? &last : nullptr);
    }

    lock.lock();

    if (applied)
    {
        m_lastApplied = target;
        m_hasApplied  = true;
    }

    upToDate = m_hasApplied && ComputeTargetLocked() == m_lastApplied;

    return upToDate;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasPendingWrite
//
//  True while the machine does not yet hold the target state: before the
//  first write, after a refused write, and between a submission from another
//  thread and the flush it requested.
//
////////////////////////////////////////////////////////////////////////////////

bool GamePortInputMixer::HasPendingWrite() const
{
    std::lock_guard<std::mutex>  lock (m_mutex);



    return !m_hasApplied || !(ComputeTargetLocked() == m_lastApplied);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTargetState
//
////////////////////////////////////////////////////////////////////////////////

GamePortState GamePortInputMixer::GetTargetState() const
{
    std::lock_guard<std::mutex>  lock (m_mutex);



    return ComputeTargetLocked();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ScheduleApply
//
//  Writes now when called on the apply thread; otherwise asks that thread to
//  flush, once per flush.
//
////////////////////////////////////////////////////////////////////////////////

void GamePortInputMixer::ScheduleApply()
{
    std::unique_lock<std::mutex>  lock         (m_mutex);
    bool                          applyHere    = m_applyThread == std::thread::id() ||
                                                 m_applyThread == std::this_thread::get_id();
    bool                          shouldWake   = false;
    std::function<void()>         requestFlush;



    if (!applyHere && !m_flushRequested && m_requestFlush)
    {
        m_flushRequested = true;
        shouldWake       = true;
        requestFlush     = m_requestFlush;
    }

    lock.unlock();

    if (applyHere)
    {
        FlushPending();
    }
    else if (shouldWake)
    {
        requestFlush();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputeTargetLocked
//
//  Buttons and Shift OR across every source, so a release by one source never
//  releases a button another source is pressing. Each axis comes from the
//  owner of that axis alone, or rests at center when the owner does not drive
//  it.
//
////////////////////////////////////////////////////////////////////////////////

GamePortState GamePortInputMixer::ComputeTargetLocked() const
{
    GamePortState  state;
    size_t         axis  = 0;



    for (const GamePortContribution & contribution : m_contributions)
    {
        state.buttons     |= contribution.buttons;
        state.isShiftDown  = state.isShiftDown || contribution.isShiftDown;
    }

    for (axis = 0; axis < m_owners.size(); axis++)
    {
        const GamePortContribution  * axisSource = GetOwnerContributionLocked (m_owners[axis]);

        if (axisSource != nullptr && axisSource->paddle[axis].has_value())
        {
            state.paddle[axis] = axisSource->paddle[axis].value();
        }
    }

    state.jacks = ComputeJacksLocked();

    return state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputeJacksLocked
//
//  The controllers have already placed each player on a jack, and a jack
//  they give to Player 1 on the arrow keys takes the keys' switches, with the
//  fire keys' PB0 as fire: so Player 1 on the keys and Player 2 on a
//  controller split the jacks. With no placement from the controllers, the
//  keys drive the jacks their own contribution marks, which is both while
//  Player 1 plays them in a jack and none otherwise. The mouse paddle drives
//  no switches -- an Atari stick has no paddle for it to stand in for -- and
//  with nothing placed every switch is open. The Apple modifier keys never reach the switches: on a
//  //e they are Open Apple and Closed Apple, which the Joyport's lines
//  replace.
//
////////////////////////////////////////////////////////////////////////////////

JoyportJacks GamePortInputMixer::ComputeJacksLocked() const
{
    const GamePortContribution  & controller = m_contributions[static_cast<size_t> (GamePortSource::Controller)];
    const GamePortContribution  & arrows     = m_contributions[static_cast<size_t> (GamePortSource::ArrowKeys)];
    const GamePortContribution  & fire       = m_contributions[static_cast<size_t> (GamePortSource::FireKeys)];
    JoyportJacks                  jacks;
    JoystickSwitches              keys       = GetSwitchesFromKeys (arrows, fire);
    size_t                        jack       = 0;



    if (controller.jacks.has_value())
    {
        jacks = controller.jacks.value();

        for (jack = 0; jack < JoyportJacks::kJackCount; jack++)
        {
            if (controller.keyJacks.test (jack))
            {
                jacks.jack[jack] = keys;
            }
        }
    }
    else
    {
        for (jack = 0; jack < JoyportJacks::kJackCount; jack++)
        {
            if (arrows.keyJacks.test (jack))
            {
                jacks.jack[jack] = keys;
            }
        }
    }

    return jacks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSwitchesFromKeys
//
//  The arrow keys submit each axis at one end or at center, never both ends,
//  so the switches need no threshold: an end is a closed switch.
//
////////////////////////////////////////////////////////////////////////////////

JoystickSwitches GamePortInputMixer::GetSwitchesFromKeys (
    const GamePortContribution  & arrows,
    const GamePortContribution  & fire)
{
    constexpr Byte    kNearEnd = 0;
    constexpr Byte    kFarEnd  = 255;
    JoystickSwitches  switches;
    Byte              x        = arrows.paddle[0].value_or (GamePortState::kPaddleCenter);
    Byte              y        = arrows.paddle[1].value_or (GamePortState::kPaddleCenter);



    switches.set (static_cast<size_t> (JoystickSwitch::Left),  x == kNearEnd);
    switches.set (static_cast<size_t> (JoystickSwitch::Right), x == kFarEnd);
    switches.set (static_cast<size_t> (JoystickSwitch::Up),    y == kNearEnd);
    switches.set (static_cast<size_t> (JoystickSwitch::Down),  y == kFarEnd);
    switches.set (static_cast<size_t> (JoystickSwitch::Fire),  fire.buttons.test (0));

    return switches;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetOwnerContributionLocked
//
////////////////////////////////////////////////////////////////////////////////

const GamePortContribution * GamePortInputMixer::GetOwnerContributionLocked (AxisOwner owner) const
{
    const GamePortContribution  * contribution = nullptr;



    switch (owner)
    {
        case AxisOwner::ArrowKeys:
            contribution = &m_contributions[static_cast<size_t> (GamePortSource::ArrowKeys)];
            break;

        case AxisOwner::MousePaddle:
            contribution = &m_contributions[static_cast<size_t> (GamePortSource::MousePaddle)];
            break;

        case AxisOwner::Controller:
            contribution = &m_contributions[static_cast<size_t> (GamePortSource::Controller)];
            break;

        case AxisOwner::None:
        default:
            break;
    }

    return contribution;
}
