#include "Pch.h"
#include "../EhmTestHelper.h"
#include "FileTypes/WizardrySpells.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellsTests
//
//  Wizardry I's spell table against the spell level ranges the inn uses.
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
            WizardrySpells::GetLevelRange (spell.isMage, spell.level, first, last);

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
                WizardrySpells::GetLevelRange (isMage, level, first, last);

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
        Assert::AreEqual ((size_t) 0,                          WizardrySpells::GetSpells (Game::Wizardry5).size());
        Assert::AreEqual (std::wstring (L"TILTOWAI"), std::wstring (WizardrySpells::FindSpell (Game::Wizardry1, 21)->name));
        Assert::IsNull   (WizardrySpells::FindSpell (Game::Wizardry1, 0));
    }
};
