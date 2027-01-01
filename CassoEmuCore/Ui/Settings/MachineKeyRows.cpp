#include "Pch.h"

#include "MachineKeyRows.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Build
//
//  The Apple keys fire the joystick buttons on every Apple II with a game port,
//  and a machine with no Apple keys has no other row for them. The Apple ///'s
//  joystick buttons aren't wired to its Apple keys.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<MachineKeyRow> MachineKeyRows::Build (const MachineKeyFacts & machine, const MachineKeys & keys)
{
    std::vector<MachineKeyRow>    rows;
    const AppleKeyPair          & apple    = keys.GetAppleKeys (machine.family);
    bool                          isApple3 = machine.family == AppleKeyFamily::Apple3;



    if (isApple3)
    {
        rows.push_back ({ L"Caps Lock",      L"Alpha Lock" });
        rows.push_back ({ L"Numeric keypad", L"Keypad 0-9, period, minus, and Enter" });
        rows.push_back ({ L"Keypad +",       L"Keypad comma" });
    }

    rows.push_back ({ L"Backspace", L"Left arrow, backspace on an Apple II" });

    if (machine.hasGamePort)
    {
        rows.push_back ({ L"Arrow keys", L"Joystick, in joystick mode" });
    }

    if (machine.hasGamePort && !isApple3)
    {
        rows.push_back ({ std::format (L"{} / {}", MachineKeys::GetLabel (apple.open), MachineKeys::GetLabel (apple.closed)),
                          L"Buttons 0 and 1, in joystick mode" });
    }

    return rows;
}
