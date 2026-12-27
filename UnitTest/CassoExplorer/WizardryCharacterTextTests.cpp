#include "Pch.h"
#include "CassoExplorer/Model/WizardryCharacterText.h"
#include "Core/UnicodeSymbols.h"
#include "FileTypes/WizardryCharacter.h"
#include "FileTypes/WizardryRoster.h"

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

    //  By the status's label, so the numbers and the labels stay in one order.
    TEST_METHOD (EachStatusHasItsHint)
    {
        struct { const wchar_t * status; const wchar_t * hint; }  cases[] =
        {
            { L"OK",        L"" },
            { L"Afraid",    L"Wears off in the game." },
            { L"Asleep",    L"Wears off in the game." },
            { L"Paralyzed", L"Cured at the Temple or by a spell." },
            { L"Stoned",    L"Cured at the Temple or by a spell." },
            { L"Dead",      L"The Temple can raise the dead. A failed attempt leaves ashes." },
            { L"Ashes",     L"The Temple has one more attempt. If it fails, the character is lost." },
            { L"Lost",      L"Gone for good in the game. Restore brings the character back." },
        };
        int  status = 0;

        for (const auto & each : cases)
        {
            Assert::AreEqual (std::wstring (each.status), WizardryRoster::GetStatusName (status));
            Assert::AreEqual (std::wstring (each.hint),   WizardryCharacterText::GetStatusHint (status));
            status++;
        }

        Assert::AreEqual (WizardryCharacter::kStatusCount, status);
    }

    TEST_METHOD (SpellCellIsHyphenWhenMostIsZero)
    {
        Assert::AreEqual (std::wstring (L"-"),   WizardryCharacterText::GetSpellCell (0, 0));
        Assert::AreEqual (std::wstring (L"2/3"), WizardryCharacterText::GetSpellCell (2, 3));
    }

    TEST_METHOD (LevelChangeTextHasAnArrowOnlyWhenTheLevelChanges)
    {
        std::wstring  arrow = s_kpszRightArrow;

        Assert::AreEqual (L"1 " + arrow + L" 2",  WizardryCharacterText::GetLevelChangeText (1, 2));
        Assert::AreEqual (L"13 " + arrow + L" 9", WizardryCharacterText::GetLevelChangeText (13, 9));
        Assert::AreEqual (std::wstring (L"4"),    WizardryCharacterText::GetLevelChangeText (4, 4));
    }

    TEST_METHOD (KnownSpellsLineCountsAndLists)
    {
        Assert::AreEqual (std::wstring (L"Knows 2 spells: HALITO, KATINO"), WizardryCharacterText::GetKnownSpellsLine ({ L"HALITO", L"KATINO" }));
        Assert::AreEqual (std::wstring (L"Knows 1 spell: DIOS"),            WizardryCharacterText::GetKnownSpellsLine ({ L"DIOS" }));
        Assert::AreEqual (std::wstring (L"Knows no spells"),                WizardryCharacterText::GetKnownSpellsLine ({}));
    }

    TEST_METHOD (LevelSpellsLineListsOrSaysNoneKnown)
    {
        Assert::AreEqual (std::wstring (L"Priest level 2, 3 of 5 casts left: MATU, CALFO"), WizardryCharacterText::GetLevelSpellsLine (false, 2, 3, 5, { L"MATU", L"CALFO" }));
        Assert::AreEqual (std::wstring (L"Mage level 3: none known"),                         WizardryCharacterText::GetLevelSpellsLine (true, 3, 0, 0, {}));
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

    TEST_METHOD (LevelHeadingTextHasTheCastsAfterAMiddleDot)
    {
        Assert::AreEqual (std::wstring (L"Level 1 \u00B7 2/2 casts"), WizardryCharacterText::GetLevelHeadingText (1, 2, 2));
        Assert::AreEqual (std::wstring (L"Level 7 \u00B7 0/3 casts"), WizardryCharacterText::GetLevelHeadingText (7, 0, 3));
        Assert::AreEqual (std::wstring (L"Level 1 \u00B7 no casts"),  WizardryCharacterText::GetLevelHeadingText (1, 0, 0));
    }

    TEST_METHOD (LevelLeftTextHasNoMost)
    {
        Assert::AreEqual (std::wstring (L"Level 1 \u00B7 3 casts left"),  WizardryCharacterText::GetLevelLeftText (1, 3));
        Assert::AreEqual (std::wstring (L"Level 2 \u00B7 1 cast left"),   WizardryCharacterText::GetLevelLeftText (2, 1));
        Assert::AreEqual (std::wstring (L"Level 7 \u00B7 no casts left"), WizardryCharacterText::GetLevelLeftText (7, 0));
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





