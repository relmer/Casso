#include "Pch.h"

#include "KeyboardMapText.h"
#include "Ui/AppleKeyText.h"
#include "Ui/Dialogs/DialogDefinition.h"





////////////////////////////////////////////////////////////////////////////////
//
//  KeyboardMapText::BuildBody
//
//  Assemble the dialog body for one machine, naming only keys that machine
//  actually has.
//
//  A row about a key the hardware lacks is worse than no row: on a ][+ the up
//  arrow does nothing, and a help text promising cursor movement sends the
//  reader looking for a fault in the emulator. Marking such a row "//e and //c
//  only" was the same information wearing an apology, so the row is simply not
//  built, and the dialog sizes itself to what is left.
//
//  Everything here is something a menu cannot carry. Shortcuts are printed
//  beside their own menu items, and repeating a subset of them here once made
//  this dialog read as the complete list while holding a third of it.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DialogTextRun> KeyboardMapText::BuildBody (const Machine & machine)
{
    std::vector<DialogTextRun>  body;
    DialogTextRun               row;



    if (machine.hasAppleKeys)
    {
        row.text      = L"Left Alt";
        row.rightText = AppleKeyText::GetOpen();
        body.push_back (row);

        row.text      = L"Right Alt";
        row.rightText = AppleKeyText::GetClosed();
        body.push_back (row);
    }

    if (machine.hasApple3Keys)
    {
        row.text      = machine.hasAppleKeysAtLeft ? L"Left Windows" : L"Left Alt";
        row.rightText = AppleKeyText::GetOpen();
        body.push_back (row);

        row.text      = machine.hasAppleKeysAtLeft ? L"Left Alt" : L"Right Alt";
        row.rightText = AppleKeyText::GetClosed();
        body.push_back (row);

        row.text = L"Caps Lock";      row.rightText = L"Alpha Lock";
        body.push_back (row);

        row.text = L"Numeric keypad"; row.rightText = L"Keypad 0-9, period and minus";
        body.push_back (row);

        row.text = L"Keypad +";       row.rightText = L"Keypad comma";
        body.push_back (row);
    }

    // True of every model: the Apple has no separate backspace key, so the
    // host's reaches the left arrow, which is the one that erases.
    row.text = L"Backspace";  row.rightText = L"Left arrow, the Apple's backspace";
    body.push_back (row);

    // Ctrl+F12 is on the Machine menu too, but F12 is on no menu, and the two
    // are clearest side by side.
    if (machine.hasResetKeyAlone)
    {
        row.text = L"F12";    row.rightText = L"Reset";
        body.push_back (row);
    }

    row.text = L"Ctrl+F12";   row.rightText = L"Control-Reset";
    body.push_back (row);

    if (machine.hasAppleKeys)
    {
        row.text = L"Left Alt+Ctrl+F12";   row.rightText = AppleKeyText::GetOpen()   + L"-Control-Reset";
        body.push_back (row);

        row.text = L"Right Alt+Ctrl+F12";  row.rightText = AppleKeyText::GetClosed() + L"-Control-Reset";
        body.push_back (row);
    }

    if (machine.hasGamePort)
    {
        body.push_back ({ L"", false, L"" });
        body.push_back ({ L"In joystick mode:", false, L"" });

        row.text = L"Arrow keys";  row.rightText = L"Joystick, not the keyboard";
        body.push_back (row);
        // An Apple ///'s Apple keys aren't on the joystick's switches, so Alt
        // doesn't fire there.
        row.text = L"X / Z";       row.rightText = machine.hasApple3Keys ? L"Buttons 0 and 1" : L"Buttons 0 and 1 (either Alt fires too)";
        body.push_back (row);
    }

    return body;
}
