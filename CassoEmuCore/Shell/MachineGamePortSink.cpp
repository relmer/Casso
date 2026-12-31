#include "Pch.h"

#include "Shell/MachineGamePortSink.h"

#include "Debugger/Reverse/DivergenceGate.h"

#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleGamePort.h"
#include "Machines/Apple2/Common/SiriusJoyport.h"
#include "Machines/Apple3/Apple3AnalogInputs.h"
#include "Shell/HostInputGate.h"





//  The Apple /// inputs of ports A and B: the X and Y axes, and switches 0
//  and 1 as offsets from $C060. Each player's joystick is two paddles and two
//  buttons.
static constexpr size_t  s_kApple3PortCount          = 2;
static constexpr int     s_kApple3AxisX[]            = { 0, 1 };
static constexpr int     s_kApple3AxisY[]            = { 2, 3 };
static constexpr int     s_kApple3Switches[][2]      = { { 1, 3 }, { 2, 0 } };
static constexpr int     s_kPlayerButtons[][2]       = { { 0, 1 }, { 2, 3 } };





////////////////////////////////////////////////////////////////////////////////
//
//  MachineGamePortSink
//
//  getTargets is asked for the devices on every write, under the lifetime
//  lock, so the sink never holds a pointer across a machine rebuild. Writes
//  pass through the input gate when one is set, which reverse execution holds
//  while the machine is behind live.
//
////////////////////////////////////////////////////////////////////////////////

MachineGamePortSink::MachineGamePortSink (
    std::shared_mutex  & lifetimeLock,
    TargetsFn            getTargets) :
    m_lifetimeLock (lifetimeLock),
    m_getTargets   (std::move (getTargets))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetDivergenceGate
//
////////////////////////////////////////////////////////////////////////////////

void MachineGamePortSink::SetDivergenceGate (
    DivergenceGate         * divergenceGate,
    std::function<void()>    onHeld)
{
    m_divergenceGate = divergenceGate;
    m_onHeld         = std::move (onHeld);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryApply
//
//  Returns false when a machine rebuild holds the devices, or while reverse
//  execution has the machine behind live, in which case nothing is written
//  and the mixer keeps the state pending until the machine is live again. A
//  machine with no game port accepts the state and writes nothing (FR-017).
//
//  Behind live the refused state is held, line by line, until the guest reads
//  a line it changes or the machine is live.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineGamePortSink::TryApply (const GamePortState & target, const GamePortState * lastApplied)
{
    std::shared_lock<std::shared_mutex>  lifetime (m_lifetimeLock, std::try_to_lock);
    HostInputGate::Entry                 gate;
    GamePortTargets                      targets;
    bool                                 isAvailable = lifetime.owns_lock();
    bool                                 isLive      = true;



    if (isAvailable)
    {
        targets = m_getTargets();
        isLive  = m_inputGate == nullptr || m_inputGate->TryEnter (gate);
    }

    if (isAvailable && isLive)
    {
        WritePaddles (targets, target, lastApplied);
        WriteButtons (targets, target, lastApplied);
        WriteShift   (targets, target, lastApplied);
        WriteJacks   (targets, target, lastApplied);
    }
    else if (isAvailable)
    {
        JudgeBehindLive (targets, target, lastApplied);
    }

    return isAvailable && isLive;
}





////////////////////////////////////////////////////////////////////////////////
//
//  JudgeBehindLive
//
//  The states compared see only the lines the machine reads, so a line it
//  has no wire for, or one the Joyport stands in front of, is never held.
//
////////////////////////////////////////////////////////////////////////////////

void MachineGamePortSink::JudgeBehindLive (
    const GamePortTargets  & targets,
    const GamePortState    & target,
    const GamePortState    * lastApplied)
{
    GamePortState  lastWritten;
    GamePortState  wanted = target;



    if (m_divergenceGate == nullptr)
    {
        return;
    }

    if (lastApplied != nullptr)
    {
        lastWritten = *lastApplied;
    }

    for (size_t port = 0; targets.apple3 != nullptr && port < s_kApple3PortCount; port++)
    {
        std::optional<size_t>  player = targets.apple3Players[port];



        targets.apple3->SetPortPlayer (port, player.has_value() ? (int) *player : Apple3AnalogInputs::kNoPlayer);
    }

    MaskUnread (targets, lastWritten);
    MaskUnread (targets, wanted);

    m_divergenceGate->JudgeGamePort (true, lastWritten, wanted);

    if (m_onHeld)
    {
        m_onHeld();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MaskUnread
//
//  Puts every line the machine does not read at rest: the axes past the
//  ones it has, PB2 on the //c (its mouse button's line), and the Joyport's
//  switches while it is detached. While it is attached it answers the
//  buttons in their place, and with nothing in its rear sockets the paddles
//  too.
//
//  On the //e, a read of $C063 is a read of the Shift key, so the Shift key
//  replaces PB2 in the comparison. A controller's PB2 is ignored there.
//
////////////////////////////////////////////////////////////////////////////////

void MachineGamePortSink::MaskUnread (
    const GamePortTargets  & targets,
    GamePortState          & state)
{
    constexpr size_t  kShiftButton  = 2;
    constexpr size_t  kApple3Button = 3;
    GamePortState     rest;
    bool              hasPaddles    = targets.gamePort != nullptr || targets.iieSwitches != nullptr || targets.apple3 != nullptr;
    bool              hasButtons    = targets.gamePort != nullptr || targets.iieKeyboard != nullptr || targets.apple3 != nullptr;
    bool              isJoyportOn   = targets.joyport  != nullptr && targets.joyport->IsAttached();
    bool              isIieKeyboard = targets.gamePort == nullptr && targets.iieKeyboard != nullptr;
    bool              isMouseOnPb2  = isIieKeyboard && targets.iieKeyboard->HasMouseOnShiftLine();
    bool              arePaddlesOut = isJoyportOn && !targets.joyport->ArePaddlesConnected();



    for (size_t axis = 0; axis < state.paddle.size(); axis++)
    {
        if (!hasPaddles || arePaddlesOut || axis >= targets.axisCount)
        {
            state.paddle[axis] = rest.paddle[axis];
        }
    }

    if (targets.apple3 == nullptr)
    {
        state.buttons.reset (kApple3Button);
    }

    if (!hasButtons || isJoyportOn)
    {
        state.buttons.reset();
    }
    else if (isIieKeyboard)
    {
        state.buttons.set (kShiftButton, state.isShiftDown && !isMouseOnPb2);
    }

    if (!isJoyportOn)
    {
        state.jacks = rest.jacks;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WritePaddles
//
//  Only the axes the machine has. The //c's soft-switch bank models all four
//  one-shots, but its PDL2 and PDL3 lines are the mouse, so a value held for
//  them is never written there.
//
////////////////////////////////////////////////////////////////////////////////

void MachineGamePortSink::WritePaddles (
    const GamePortTargets  & targets,
    const GamePortState    & target,
    const GamePortState    * lastApplied)
{
    int  axisCount = static_cast<int> (std::min (targets.axisCount, target.paddle.size()));



    for (int axis = 0; axis < axisCount; axis++)
    {
        bool  isChanged = lastApplied == nullptr || lastApplied->paddle[axis] != target.paddle[axis];

        if (!isChanged)
        {
            continue;
        }

        if (targets.gamePort != nullptr)
        {
            targets.gamePort->SetPaddle (axis, target.paddle[axis]);
        }

        if (targets.iieSwitches != nullptr)
        {
            targets.iieSwitches->SetPaddle (axis, target.paddle[axis]);
        }

        for (size_t port = 0; targets.apple3 != nullptr && port < s_kApple3PortCount; port++)
        {
            std::optional<size_t>  player = targets.apple3Players[port];

            if (player.has_value() && (size_t) axis / 2 == *player)
            {
                targets.apple3->SetAxis ((axis % 2 == 0) ? s_kApple3AxisX[port] : s_kApple3AxisY[port], target.paddle[axis]);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteButtons
//
//  On the //e, PB0 and PB1 are the keyboard's Open-Apple and Solid-Apple
//  lines. PB2 is not written on a //e or //c. The //e's PB2 is the Shift line,
//  which already reads 1 at rest, and a button connects it to the same +5V, so
//  a press changes nothing. The //c's PB2 is the mouse button.
//
////////////////////////////////////////////////////////////////////////////////

void MachineGamePortSink::WriteButtons (
    const GamePortTargets  & targets,
    const GamePortState    & target,
    const GamePortState    * lastApplied)
{
    constexpr int  kOpenAppleButton    = 0;
    constexpr int  kSolidAppleButton   = 1;
    constexpr int  kLastGamePortButton = 2;



    for (int index = 0; index < static_cast<int> (target.buttons.size()); index++)
    {
        bool  isPressed = target.buttons.test (index);
        bool  isChanged = lastApplied == nullptr || lastApplied->buttons.test (index) != isPressed;

        if (!isChanged)
        {
            continue;
        }

        // PB3 is an Apple /// line only.
        if (targets.gamePort != nullptr && index <= kLastGamePortButton)
        {
            targets.gamePort->SetButton (index, isPressed);
        }

        for (size_t port = 0; targets.apple3 != nullptr && port < s_kApple3PortCount; port++)
        {
            std::optional<size_t>  player = targets.apple3Players[port];

            for (size_t number = 0; player.has_value() && number < std::size (s_kPlayerButtons[*player]); number++)
            {
                if (s_kPlayerButtons[*player][number] == index)
                {
                    targets.apple3->SetButton (s_kApple3Switches[port][number], isPressed);
                }
            }
        }

        if (targets.iieKeyboard == nullptr)
        {
            continue;
        }

        if (index == kOpenAppleButton)
        {
            targets.iieKeyboard->SetOpenApple (isPressed);
        }
        else if (index == kSolidAppleButton)
        {
            targets.iieKeyboard->SetClosedApple (isPressed);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteShift
//
//  The //e alone has the Shift line at $C063. The //c has its mouse button
//  there, and the ][ and ][+ have no keyboard line on the game port.
//
////////////////////////////////////////////////////////////////////////////////

void MachineGamePortSink::WriteShift (
    const GamePortTargets  & targets,
    const GamePortState    & target,
    const GamePortState    * lastApplied)
{
    bool  isChanged = lastApplied == nullptr || lastApplied->isShiftDown != target.isShiftDown;



    if (isChanged && targets.iieKeyboard != nullptr && !targets.iieKeyboard->HasMouseOnShiftLine())
    {
        targets.iieKeyboard->SetShift (target.isShiftDown);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteJacks
//
//  Written whether or not the Joyport is attached, so attaching it mid-game
//  reads the switches as they are now rather than as they were when it was
//  last attached.
//
////////////////////////////////////////////////////////////////////////////////

void MachineGamePortSink::WriteJacks (
    const GamePortTargets  & targets,
    const GamePortState    & target,
    const GamePortState    * lastApplied)
{
    HRESULT  hr = S_OK;



    BAIL_OUT_IF (targets.joyport == nullptr, S_OK);

    for (size_t jack = 0; jack < JoyportJacks::kJackCount; jack++)
    {
        bool  isChanged = lastApplied == nullptr || lastApplied->jacks.jack[jack] != target.jacks.jack[jack];

        if (isChanged)
        {
            targets.joyport->SetJackSwitches (jack, target.jacks.jack[jack]);
        }
    }

Error:
    return;
}
