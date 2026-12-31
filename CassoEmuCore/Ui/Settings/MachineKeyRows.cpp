#include "Pch.h"

#include "MachineKeyRows.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Build
//
//  The Apple keys fire the joystick buttons on every machine with a game port,
//  and a machine with no Apple keys has no other row for them.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<MachineKeyRow> MachineKeyRows::Build (const MachineKeyFacts & machine, const MachineKeys & keys)
{
    std::vector<MachineKeyRow>    rows;
    const AppleKeyPair          & apple = keys.GetAppleKeys (machine.family);



    rows.push_back ({ L"Backspace", L"Left arrow, backspace on an Apple II" });

    if (machine.hasGamePort)
    {
        rows.push_back ({ L"Arrow keys", L"Joystick, in joystick mode" });
        rows.push_back ({ std::format (L"{} / {}", MachineKeys::GetLabel (apple.open), MachineKeys::GetLabel (apple.closed)),
                          L"Buttons 0 and 1, in joystick mode" });
    }

    return rows;
}
