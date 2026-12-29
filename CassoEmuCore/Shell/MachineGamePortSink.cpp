#include "Pch.h"

#include "Shell/MachineGamePortSink.h"

#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleGamePort.h"
#include "Machines/Apple2/Common/SiriusJoyport.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachineGamePortSink
//
//  getTargets is asked for the devices on every write, under the lifetime
//  lock, so the sink never holds a pointer across a machine rebuild.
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
//  TryApply
//
//  Returns false only when a machine rebuild holds the devices, in which case
//  nothing is written and the mixer keeps the state pending. A machine with no
//  game port accepts the state and writes nothing (FR-017).
//
////////////////////////////////////////////////////////////////////////////////

bool MachineGamePortSink::TryApply (const GamePortState & target, const GamePortState * lastApplied)
{
    std::shared_lock<std::shared_mutex>  lifetime (m_lifetimeLock, std::try_to_lock);
    GamePortTargets                      targets;
    bool                                 isAvailable = lifetime.owns_lock();



    if (isAvailable)
    {
        targets = m_getTargets();

        WritePaddles (targets, target, lastApplied);
        WriteButtons (targets, target, lastApplied);
        WriteShift   (targets, target, lastApplied);
        WriteJacks   (targets, target, lastApplied);
    }

    return isAvailable;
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
    constexpr int  kOpenAppleButton  = 0;
    constexpr int  kSolidAppleButton = 1;



    for (int index = 0; index < static_cast<int> (target.buttons.size()); index++)
    {
        bool  isPressed = target.buttons.test (index);
        bool  isChanged = lastApplied == nullptr || lastApplied->buttons.test (index) != isPressed;

        if (!isChanged)
        {
            continue;
        }

        if (targets.gamePort != nullptr)
        {
            targets.gamePort->SetButton (index, isPressed);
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
