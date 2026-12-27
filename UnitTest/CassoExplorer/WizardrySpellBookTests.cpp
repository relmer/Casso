#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../FileTypes/WizardryMessagesBuilder.h"
#include "../FileTypes/WizardrySaveSlotBuilder.h"
#include "../FileTypes/WizardryScenarioBuilder.h"
#include "CassoExplorer/Model/RosterEditSession.h"
#include "CassoExplorer/Model/WizardrySlotSession.h"
#include "CassoExplorer/Model/WizardrySpellBook.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookTests
//
//  The book of WizardryScenarioBuilder's Wizardry I mage, and Werdna's in
//  WizardrySaveSlotBuilder's file, with spell 1 known.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WizardrySpellBookTests)
{
public:

    using Slots = WizardrySaveSlotBuilder;


    static WizardrySlotSession MakeSlots()
    {
        std::vector<Byte>    bytes   = Slots::MakeFile();
        WizardrySlotSession  session;

        Slots::FillSlot (bytes, 0);

        for (size_t at = 138; at < 146; at += 2)
        {
            Slots::PutWord (bytes, 0, at, 0);
        }

        Slots::PutWord (bytes, 0, 138, 1 << 1);
        AssertSucceeded (session.Open (bytes, L"WERDNA.DATA", WizardryMessagesBuilder::MakeMessages()));

        return session;
    }


    TEST_METHOD (Werdna_HasMageSpellsAndTheCastsLeft)
    {
        WizardrySlotSession  session = MakeSlots();
        WizardrySpellBook    book (session, 0);
        int                  known   = 0;
        int                  total   = 0;

        book.CountSpells (true, known, total);

        Assert::IsFalse  (book.HasPriestPage());
        Assert::AreEqual (std::wstring (L"WERDNA's spell book"), book.GetTitle());
        Assert::AreEqual (std::wstring (L"ZAP"),                 book.GetSpellName (1), L"from the game's messages");
        Assert::AreEqual (1,  known);
        Assert::AreEqual (21, total);
        Assert::AreEqual (std::wstring (L"Level 1 \u00B7 8 casts left"), book.GetLevelHeading (true, 1));

        book.Toggle (2);
        Assert::AreEqual (std::wstring (L"Level 1 \u00B7 8 casts left"), book.GetLevelHeading (true, 1), L"a spell doesn't change the points");
    }


    TEST_METHOD (Werdna_ApplyToWritesTheChangedSpells)
    {
        WizardrySlotSession  session = MakeSlots();
        WizardrySpellBook    book (session, 0);

        Assert::IsFalse (book.ApplyTo (session, 0));
        Assert::IsFalse (session.IsChanged (0));

        book.Toggle (1);
        book.Toggle (5);

        Assert::IsTrue  (book.ApplyTo (session, 0));
        Assert::IsFalse (session.GetEdit (0).edited.werdna.IsSpellKnown (1));
        Assert::IsTrue  (session.GetEdit (0).edited.werdna.IsSpellKnown (5));
        Assert::IsTrue  (session.IsChanged (0));
    }


    TEST_METHOD (Wizardry1_HasBothPagesAndAppliesToTheRoster)
    {
        RosterEditSession  session;

        AssertSucceeded (session.Open (WizardryScenarioBuilder::MakeScenario(), L"SCENARIO.DATA"));

        WizardrySpellBook  book (session, 0);
        bool               wasKnown = book.IsKnown (4);

        Assert::IsTrue   (book.HasPriestPage());
        Assert::AreEqual (std::wstring (L"GANDALF's spell book"), book.GetTitle());
        Assert::AreEqual (std::wstring (L"HALITO"),               book.GetSpellName (1));

        book.Toggle (4);
        Assert::IsTrue   (book.GetLevelHeading (true, 1).ends_with (L"9/9 casts"), L"the formula's for a level 13 mage");
        Assert::IsTrue   (book.ApplyTo (session, 0));
        Assert::AreEqual (!wasKnown, session.GetEdit (0).edited.IsSpellKnown (4));
    }
};





