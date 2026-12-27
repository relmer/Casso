#include "Pch.h"
#include "../EhmTestHelper.h"
#include "FileTypes/WizardrySpells.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellsTests
//
//  Each game's spell table against the spell level ranges the inn uses.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WizardrySpellsTests)
{
public:

    using Game = WizardryCharacter::Game;


    TEST_METHOD (EverySpellIsInItsSpellLevelsRange)
    {
        std::span<const WizardrySpell>  spells = WizardrySpells::GetSpells (Game::Wizardry1);
        int                             first  = 0;
        int                             last   = 0;

        Assert::AreEqual ((size_t) WizardrySpells::kLastSpell, spells.size());

        for (const WizardrySpell & spell : spells)
        {
            WizardrySpells::GetLevelRange (Game::Wizardry1, spell.isMage, spell.level, first, last);

            Assert::IsTrue (spell.index >= first && spell.index <= last, spell.name);
        }
    }


    TEST_METHOD (EverySpellHasItsOwnIndex)
    {
        std::span<const WizardrySpell>  spells = WizardrySpells::GetSpells (Game::Wizardry1);

        Assert::AreEqual ((size_t) WizardrySpells::kLastSpell, spells.size());

        for (int i = 0; i < (int) spells.size(); i++)
        {
            Assert::AreEqual (i + WizardrySpells::kFirstSpell, spells[(size_t) i].index);
            Assert::AreEqual (i < 21, spells[(size_t) i].isMage);
        }
    }


    TEST_METHOD (TheRangesCoverEverySpellOnce)
    {
        int  first = 0;
        int  last  = 0;
        int  next  = WizardrySpells::kFirstSpell;

        for (bool isMage : { true, false })
        {
            for (int level = 1; level <= WizardryCharacter::kSpellLevels; level++)
            {
                WizardrySpells::GetLevelRange (Game::Wizardry1, isMage, level, first, last);

                Assert::AreEqual (next, first);
                Assert::IsTrue   (last >= first);

                next = last + 1;
            }
        }

        Assert::AreEqual (WizardrySpells::kLastSpell + 1, next);
    }


    TEST_METHOD (TheGamesShareWizardryIsSpells)
    {
        Assert::AreEqual ((size_t) WizardrySpells::kLastSpell, WizardrySpells::GetSpells (Game::Wizardry2).size());
        Assert::AreEqual ((size_t) WizardrySpells::kLastSpell, WizardrySpells::GetSpells (Game::Wizardry3).size());
        Assert::AreEqual (std::wstring (L"TILTOWAIT"), std::wstring (WizardrySpells::FindSpell (Game::Wizardry1, 21)->name));
        Assert::IsNull   (WizardrySpells::FindSpell (Game::Wizardry1, 0));
    }


    //  The four names longer than eight letters, as the scenario disks have
    //  them.
    TEST_METHOD (TheLongNamesHaveEveryLetter)
    {
        struct { int spell; const wchar_t * name; }  rows[] =
        {
            { 21, L"TILTOWAIT" },
            { 33, L"LATUMAPIC" },
            { 37, L"LATUMOFIS" },
            { 48, L"LOKTOFEIT" },
        };

        for (Game game : { Game::Wizardry1, Game::Wizardry2, Game::Wizardry3, Game::Wizardry4 })
        {
            for (const auto & row : rows)
            {
                Assert::AreEqual (std::wstring (row.name), std::wstring (WizardrySpells::FindSpell (game, row.spell)->name));
            }
        }
    }


    TEST_METHOD (Wizardry5sSpellsAreInTheirRanges)
    {
        std::span<const WizardrySpell>  spells = WizardrySpells::GetSpells (Game::Wizardry5);
        int                             first  = 0;
        int                             last   = 0;

        Assert::AreEqual ((size_t) WizardrySpells::kLastWizardry5Spell, spells.size());

        for (int i = 0; i < (int) spells.size(); i++)
        {
            const WizardrySpell  & spell = spells[(size_t) i];

            WizardrySpells::GetLevelRange (Game::Wizardry5, spell.isMage, spell.level, first, last);

            Assert::AreEqual (i + WizardrySpells::kFirstSpell, spell.index);
            Assert::AreEqual (i < 31, spell.isMage);
            Assert::IsTrue   (spell.index >= first && spell.index <= last, spell.name);
        }
    }


    TEST_METHOD (Wizardry5sRangesFollowTheInns)
    {
        int  mage[]   = { 1, 5, 10, 14, 18, 23, 27, 32 };
        int  priest[] = { 32, 37, 41, 46, 51, 56, 60, 64 };
        int  first    = 0;
        int  last     = 0;

        for (int level = 1; level <= WizardryCharacter::kSpellLevels; level++)
        {
            WizardrySpells::GetLevelRange (Game::Wizardry5, true, level, first, last);
            Assert::AreEqual (mage[level - 1], first);
            Assert::AreEqual (mage[level] - 1, last);

            WizardrySpells::GetLevelRange (Game::Wizardry5, false, level, first, last);
            Assert::AreEqual (priest[level - 1], first);
            Assert::AreEqual (priest[level] - 1, last);
        }
    }


    TEST_METHOD (Wizardry5sBitsHaveTheGamesSpells)
    {
        Assert::AreEqual (std::wstring (L"KATINO"),   std::wstring (WizardrySpells::FindSpell (Game::Wizardry5, 1)->name));
        Assert::AreEqual (std::wstring (L"HALITO"),   std::wstring (WizardrySpells::FindSpell (Game::Wizardry5, 2)->name));
        Assert::AreEqual (std::wstring (L"ABRIEL"),   std::wstring (WizardrySpells::FindSpell (Game::Wizardry5, 30)->name));
        Assert::AreEqual (std::wstring (L"DIOS"),     std::wstring (WizardrySpells::FindSpell (Game::Wizardry5, 32)->name));
        Assert::AreEqual (std::wstring (L"BAKADI"),   std::wstring (WizardrySpells::FindSpell (Game::Wizardry5, 63)->name));
        Assert::IsNull   (WizardrySpells::FindSpell (Game::Wizardry5, 64));
    }


    //  Rolls of the casting code where the manual has others, and the
    //  armor class of MOGREF, which the manual has as 2.
    TEST_METHOD (Wizardry5sEffectsAreTheCastingCodes)
    {
        struct { const wchar_t * name; int spell; const wchar_t * roll; const wchar_t * effect; }  rows[] =
        {
            { L"MOGREF",    4,  L"",      L"Armor class 4 better"        },
            { L"TZALIK",    14, L"20d3",  L"Damage"                      },
            { L"MAMOGREF",  23, L"",      L"Sets the armor class to -10" },
            { L"LADALTO",   26, L"10d10", L"Cold damage"                 },
            { L"TILTOWAIT", 29, L"10d15", L"Damage"                      },
            { L"BADIAL",    47, L"6d5",   L"Damage"                      },
            { L"BARIKO",    50, L"5d3",   L"Damage"                      },
            { L"KAKAMEN",   59, L"7d7",   L"Fire damage"                 },
            { L"MABARIKO",  60, L"12d6",  L"Damage"                      },
        };

        for (const auto & row : rows)
        {
            const WizardrySpell  * spell = WizardrySpells::FindSpell (Game::Wizardry5, row.spell);

            Assert::AreEqual (std::wstring (row.name),   std::wstring (spell->name));
            Assert::AreEqual (std::wstring (row.roll),   std::wstring (spell->roll));
            Assert::AreEqual (std::wstring (row.effect), std::wstring (spell->effect));
        }
    }


    //  Every spell of both tables is cast at one of the same places.
    TEST_METHOD (BothTablesUseTheSamePlaces)
    {
        std::set<std::wstring>  places = { L"Combat", L"Camp", L"Any time", L"Chest", L"Door" };

        for (Game game : { Game::Wizardry1, Game::Wizardry5 })
        {
            for (const WizardrySpell & spell : WizardrySpells::GetSpells (game))
            {
                Assert::IsTrue (places.contains (spell.where), spell.name);
            }
        }
    }
};
