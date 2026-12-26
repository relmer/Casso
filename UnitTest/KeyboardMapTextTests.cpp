#include "Pch.h"

#include "CppUnitTest.h"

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

        Assert::IsTrue  (Mentions (body, L"Apple 1"));
        Assert::IsTrue  (Mentions (body, L"Apple 2"));
        Assert::IsTrue  (Mentions (body, L"Alpha Lock"));
        Assert::IsTrue  (Mentions (body, L"Keypad comma"));
        Assert::IsFalse (Mentions (body, L"Open Apple"));
        Assert::IsFalse (Mentions (body, L"Closed Apple"));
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
