#include "Pch.h"

#include "CppUnitTest.h"

#include "Core/UnicodeSymbols.h"
#include "Ui/AppleKeyText.h"
#include "Ui/Dialogs/KeyboardMapText.h"
#include "Ui/Dialogs/DialogDefinition.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  KeyboardMapTextTests
//
//  The dialog must describe the machine in front of the user and no other.
//  A row naming a key the hardware lacks sends the reader hunting for a fault
//  in the emulator when the key was never there, so absence is asserted as
//  hard as presence.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (KeyboardMapTextTests)
{
public:

    static KeyboardMapText::Machine MakeTwoPlus()
    {
        KeyboardMapText::Machine  m;

        m.hasAppleKeys     = false;
        m.hasGamePort      = true;    // the ][+ has a game port
        m.hasResetKeyAlone = true;

        return m;
    }


    static KeyboardMapText::Machine MakeTwoe()
    {
        KeyboardMapText::Machine  m;

        m.hasAppleKeys = true;
        m.hasGamePort  = true;

        return m;
    }


    static KeyboardMapText::Machine MakeAppleThree()
    {
        KeyboardMapText::Machine  m;

        m.hasApple3Keys    = true;
        m.hasGamePort      = true;
        m.hasResetKeyAlone = true;

        return m;
    }


    // True when any row of the body mentions `needle`, on either side.
    static bool Mentions (const std::vector<DialogTextRun> & body, const wchar_t * needle)
    {
        for (const DialogTextRun & run : body)
        {
            if (run.text.find (needle) != std::wstring::npos ||
                run.rightText.find (needle) != std::wstring::npos)
            {
                return true;
            }
        }

        return false;
    }


    // The right cell of the row whose left cell is `key`, or empty.
    static std::wstring FindRightText (const std::vector<DialogTextRun> & body, const std::wstring & key)
    {
        for (const DialogTextRun & run : body)
        {
            if (run.text == key)
            {
                return run.rightText;
            }
        }

        return L"";
    }


    static size_t CountColumnRows (const std::vector<DialogTextRun> & body)
    {
        size_t  rows = 0;

        for (const DialogTextRun & run : body)
        {
            if (run.IsColumnRow())
            {
                rows++;
            }
        }

        return rows;
    }


    TEST_METHOD (TwoPlus_NamesNoKeyItLacks)
    {
        std::vector<DialogTextRun>  body = KeyboardMapText::BuildBody (MakeTwoPlus());

        Assert::IsFalse (Mentions (body, L"Open Apple"),
            L"the ][+ has no Open Apple key, so no row may mention one");
        Assert::IsFalse (Mentions (body, L"Closed Apple"),
            L"the ][+ has no Closed Apple key, so no row may mention one");
    }

    TEST_METHOD (TwoPlus_StillNamesWhatItHas)
    {
        std::vector<DialogTextRun>  body = KeyboardMapText::BuildBody (MakeTwoPlus());

        Assert::IsTrue (Mentions (body, L"Backspace"),
            L"every model reaches the left arrow with Backspace");
        Assert::IsTrue (Mentions (body, L"X / Z"),
            L"a ][+ has a game port, so the fire buttons apply");
    }

    TEST_METHOD (Twoe_NamesEveryKeyItAdds)
    {
        std::vector<DialogTextRun>  body = KeyboardMapText::BuildBody (MakeTwoe());

        Assert::IsTrue (Mentions (body, L"Open Apple"),   L"//e has an Open Apple key");
        Assert::IsTrue (Mentions (body, L"Closed Apple"), L"//e has a Closed Apple key");
    }

    TEST_METHOD (Apple3_ListsItsKeys_AndNotTheTwoesAppleKeys)
    {
        std::vector<DialogTextRun>  body = KeyboardMapText::BuildBody (MakeAppleThree());

        Assert::IsTrue  (Mentions (body, L"Alpha Lock"));
        Assert::IsTrue  (Mentions (body, L"Keypad comma"));
        Assert::AreEqual (AppleKeyText::GetOpen(),           FindRightText (body, L"Left Alt"));
        Assert::AreEqual (AppleKeyText::GetClosed(),         FindRightText (body, L"Right Alt"));
        Assert::AreEqual (std::wstring (L"Buttons 0 and 1"), FindRightText (body, L"X / Z"), L"Alt isn't a joystick button on an Apple ///");
        Assert::IsTrue   (FindRightText (body, L"Left Alt+Ctrl+F12").empty());
    }

    //  An Apple key through Control-Reset restarts a //e, or runs its
    //  self-test. The map has the keys as their keycaps' symbols and nothing
    //  else.
    TEST_METHOD (Twoe_ListsTheResetsWithAnAppleKey)
    {
        std::vector<DialogTextRun>  body = KeyboardMapText::BuildBody (MakeTwoe());

        Assert::AreEqual (AppleKeyText::GetOpen()   + L"-Control-Reset", FindRightText (body, L"Left Alt+Ctrl+F12"));
        Assert::AreEqual (AppleKeyText::GetClosed() + L"-Control-Reset", FindRightText (body, L"Right Alt+Ctrl+F12"));
        Assert::AreEqual (AppleKeyText::GetOpen(),                       FindRightText (body, L"Left Alt"));
        Assert::IsTrue   (FindRightText (KeyboardMapText::BuildBody (MakeTwoPlus()), L"Left Alt+Ctrl+F12").empty());
    }

    TEST_METHOD (AppleKeyText_HasTheSymbols_OrTheWordsWithNoFont)
    {
        std::wstring  open    = s_kpszOpenApple;
        std::wstring  closed  = s_kpszClosedApple;
        std::wstring  words   = L"Open Apple, Closed Apple, Open Apple";
        std::wstring  symbols = open + L", " + closed + L", " + open;

        Assert::AreEqual (open,                          AppleKeyText::GetOpen   (true));
        Assert::AreEqual (closed,                        AppleKeyText::GetClosed (true));
        Assert::AreEqual (std::wstring (L"Open Apple"),   AppleKeyText::GetOpen   (false));
        Assert::AreEqual (std::wstring (L"Closed Apple"), AppleKeyText::GetClosed (false));
        Assert::AreEqual (symbols,                       AppleKeyText::ToSymbols (words, true));
        Assert::AreEqual (words,                         AppleKeyText::ToSymbols (words, false));
        Assert::AreEqual (words,                         AppleKeyText::ToWords   (symbols));
    }

    TEST_METHOD (F12_IsListedOnlyWhereItWorksAlone)
    {
        for (const KeyboardMapText::Machine & m : { MakeTwoPlus(), MakeTwoe(), MakeAppleThree() })
        {
            std::vector<DialogTextRun>  body  = KeyboardMapText::BuildBody (m);
            std::wstring                alone = m.hasResetKeyAlone ? L"Reset" : L"";

            Assert::AreEqual (alone,                           FindRightText (body, L"F12"));
            Assert::AreEqual (std::wstring (L"Control-Reset"), FindRightText (body, L"Ctrl+F12"));
        }

        Assert::IsFalse (MakeTwoe().hasResetKeyAlone, L"the //e is the machine with no F12 row");
    }

    //  The dialog sizes itself from the rows, so a machine with fewer keys
    //  must actually produce fewer rows rather than blank ones.
    TEST_METHOD (FewerKeys_ProduceFewerRows)
    {
        std::vector<DialogTextRun>  twoPlus = KeyboardMapText::BuildBody (MakeTwoPlus());
        std::vector<DialogTextRun>  twoe    = KeyboardMapText::BuildBody (MakeTwoe());

        Assert::IsTrue (CountColumnRows (twoPlus) < CountColumnRows (twoe),
            L"the ][+ body must be shorter than the //e body, not padded to match");
    }

    //  No game port means the joystick mapping moves nothing, so it is not
    //  described. Guards the same rule as the key rows.
    TEST_METHOD (NoGamePort_DropsTheJoystickRows)
    {
        KeyboardMapText::Machine  m = MakeTwoe();

        m.hasGamePort = false;

        std::vector<DialogTextRun>  body = KeyboardMapText::BuildBody (m);

        Assert::IsFalse (Mentions (body, L"Joystick"),
            L"with no game port there is nothing for the arrows to drive");
        Assert::IsTrue (Mentions (body, L"Open Apple"),
            L"dropping the joystick rows must not disturb the key rows");
    }

    TEST_METHOD (AppleThree_AppleKeysAtTheLeft_AreLeftWindowsAndLeftAlt)
    {
        KeyboardMapText::Machine    machine = MakeAppleThree();
        std::vector<DialogTextRun>  body;
        std::vector<DialogTextRun>  atLeft;



        body                       = KeyboardMapText::BuildBody (machine);
        machine.hasAppleKeysAtLeft = true;
        atLeft                     = KeyboardMapText::BuildBody (machine);

        Assert::AreEqual (AppleKeyText::GetOpen(),   FindRightText (body,   L"Left Alt"));
        Assert::AreEqual (AppleKeyText::GetClosed(), FindRightText (body,   L"Right Alt"));
        Assert::AreEqual (AppleKeyText::GetOpen(),   FindRightText (atLeft, L"Left Windows"));
        Assert::AreEqual (AppleKeyText::GetClosed(), FindRightText (atLeft, L"Left Alt"));
        Assert::IsFalse  (Mentions (atLeft, L"Right Alt"));
        Assert::AreEqual (body.size(), atLeft.size(), L"the dialog changes the rows' text in place");
    }

    //  A row whose halves say the same thing teaches nothing: Delete meant
    //  Delete, and each cursor key meant itself. Pinned as a rule rather than
    //  as the absence of one row, so the next one to be written fails here.
    TEST_METHOD (NoRowExplainsAKeyToItself)
    {
        for (const KeyboardMapText::Machine & m : { MakeTwoPlus(), MakeTwoe() })
        {
            for (const DialogTextRun & run : KeyboardMapText::BuildBody (m))
            {
                if (run.IsColumnRow())
                {
                    Assert::AreNotEqual (run.text, run.rightText,
                        L"a row mapping a key to its own name says nothing");
                }
            }
        }
    }

    //  Every key row is a column row, because the arrows have to line up.
    TEST_METHOD (KeyRows_AreColumnRows)
    {
        std::vector<DialogTextRun>  body = KeyboardMapText::BuildBody (MakeTwoe());

        Assert::IsTrue (CountColumnRows (body) >= 3,
            L"the two Apple keys and Backspace are all column rows");

        for (const DialogTextRun & run : body)
        {
            if (run.IsColumnRow())
            {
                Assert::IsFalse (run.text.empty(),
                    L"a column row needs a left cell as well as a right one");
            }
        }
    }
};
