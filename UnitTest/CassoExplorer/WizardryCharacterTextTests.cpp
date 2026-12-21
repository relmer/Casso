#include "Pch.h"
#include "CassoExplorer/Model/WizardryCharacterText.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterTextTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WizardryCharacterTextTests)
{
public:

    TEST_METHOD (IdentityLineIsSentenceCase)
    {
        Assert::AreEqual (std::wstring (L"Good human priest"), WizardryCharacterText::GetIdentityLine (L"Good", L"Human", L"Priest"));
    }

    TEST_METHOD (SpellCellIsHyphenWhenMostIsZero)
    {
        Assert::AreEqual (std::wstring (L"-"),   WizardryCharacterText::GetSpellCell (0, 0));
        Assert::AreEqual (std::wstring (L"2/3"), WizardryCharacterText::GetSpellCell (2, 3));
    }

    TEST_METHOD (KnownSpellsLineCountsAndLists)
    {
        Assert::AreEqual (std::wstring (L"Knows 2 spells: HALITO, KATINO"), WizardryCharacterText::GetKnownSpellsLine ({ L"HALITO", L"KATINO" }));
        Assert::AreEqual (std::wstring (L"Knows 1 spell: DIOS"),            WizardryCharacterText::GetKnownSpellsLine ({ L"DIOS" }));
        Assert::AreEqual (std::wstring (L"Knows no spells"),                WizardryCharacterText::GetKnownSpellsLine ({}));
    }

    TEST_METHOD (LevelSpellsLineListsOrSaysNoneKnown)
    {
        Assert::AreEqual (std::wstring (L"Priest level 2: MATU, CALFO"), WizardryCharacterText::GetLevelSpellsLine (false, 2, { L"MATU", L"CALFO" }));
        Assert::AreEqual (std::wstring (L"Mage level 3: none known"),    WizardryCharacterText::GetLevelSpellsLine (true, 3, {}));
    }

    TEST_METHOD (KnowsCountTextFollowsAMiddleDot)
    {
        Assert::AreEqual (std::wstring (L"\u00B7 knows 3 of 12"), WizardryCharacterText::GetKnowsCountText (3, 12));
    }

    TEST_METHOD (CastsTextIsNoCastsWhenMostIsZero)
    {
        Assert::AreEqual (std::wstring (L"no casts"),    WizardryCharacterText::GetCastsText (0, 0));
        Assert::AreEqual (std::wstring (L"2/3 casts"),   WizardryCharacterText::GetCastsText (2, 3));
    }

    TEST_METHOD (SpellRowTextMutesTheMeaningAndEffect)
    {
        size_t  mutedAt = 0;

        Assert::AreEqual (std::wstring (L"HALITO  Little fire \u00B7 1d8 damage"), WizardryCharacterText::GetSpellRowText (L"HALITO", L"Little fire", L"1d8 damage", mutedAt));
        Assert::AreEqual ((size_t) 8, mutedAt);
        Assert::AreEqual (std::wstring (L"DIOS  Heal"), WizardryCharacterText::GetSpellRowText (L"DIOS", L"Heal", L"", mutedAt));
    }

    TEST_METHOD (SpellTitleLineLeavesOutAnEmptyMeaning)
    {
        Assert::AreEqual (std::wstring (L"HALITO \u00B7 Little fire"), WizardryCharacterText::GetSpellTitleLine (L"HALITO", L"Little fire"));
        Assert::AreEqual (std::wstring (L"DIOS"),                      WizardryCharacterText::GetSpellTitleLine (L"DIOS", L""));
    }

    TEST_METHOD (SpellFactsLineLeavesOutEmptyParts)
    {
        Assert::AreEqual (std::wstring (L"Mage level 1 \u00B7 combat \u00B7 1 monster \u00B7 1d8"),
                          WizardryCharacterText::GetSpellFactsLine (true, 1, L"combat", L"1 monster", L"1d8"));
        Assert::AreEqual (std::wstring (L"Priest level 3 \u00B7 camp"),
                          WizardryCharacterText::GetSpellFactsLine (false, 3, L"camp", L"", L""));
    }
};





