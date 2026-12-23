#include "Pch.h"
#include "../EhmTestHelper.h"
#include "FileTypes/WizardryLevelRules.h"
#include "FileTypes/WizardryScenario.h"
#include "WizardryScenarioBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryLevelRulesTests
//
//  The level rules of Wizardry I, on a synthetic experience table: for each
//  class, entry n is n times 1,000, and the step past level 12 is 50,000.
//  Wizardry V's rules follow, where they differ.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WizardryLevelRulesTests)
{
public:

    using W     = WizardryCharacter;
    using Rules = WizardryLevelRules;
    using Game  = WizardryCharacter::Game;

    static constexpr int     kTableBlock = WizardryScenarioBuilder::kBlocks;
    static constexpr size_t  kZoneAt     = 7;


    static Rules::ExperienceTable MakeTable()
    {
        Rules::ExperienceTable  table;

        for (int kind = 0; kind < Rules::kClassCount; kind++)
        {
            table.entries[kind][0] = 50'000;

            for (int entry = 1; entry <= Rules::kTableLevels; entry++)
            {
                table.entries[kind][entry] = (uint64_t) entry * 1'000;
            }
        }

        return table;
    }


    //  The scenario with an experience zone of one record in two more
    //  blocks. The fighter's entry 12 is 1,234,567,890, to read all three
    //  words of an amount.
    static std::vector<Byte> MakeScenarioWithTable()
    {
        std::vector<Byte>  bytes = WizardryScenarioBuilder::MakeScenario();
        size_t             at    = kTableBlock * WizardryScenario::kBlockBytes;

        bytes.resize (bytes.size() + 2 * WizardryScenario::kBlockBytes, 0);
        WizardryScenarioBuilder::PutWord (bytes, 90 + 2 * kZoneAt, kTableBlock);

        for (int kind = 0; kind < Rules::kClassCount; kind++)
        {
            for (int entry = 0; entry <= Rules::kTableLevels; entry++)
            {
                size_t  amountAt = at + ((size_t) kind * 13 + (size_t) entry) * 6;

                WizardryScenarioBuilder::PutWord (bytes, amountAt, (kind + 1) * 100 + entry);
            }
        }

        WizardryScenarioBuilder::PutWord (bytes, at + 12 * 6,     7890);
        WizardryScenarioBuilder::PutWord (bytes, at + 12 * 6 + 2, 3456);
        WizardryScenarioBuilder::PutWord (bytes, at + 12 * 6 + 4, 12);

        return bytes;
    }


    TEST_METHOD (ReadsTheScenariosExperienceTable)
    {
        Rules::ExperienceTable  table;

        Assert::IsTrue (Rules::TryReadExperienceTable (MakeScenarioWithTable(), table));

        Assert::AreEqual ((uint64_t) 100,           table.entries[0][0]);
        Assert::AreEqual ((uint64_t) 101,           table.entries[0][1]);
        Assert::AreEqual ((uint64_t) 1'234'567'890, table.entries[0][12]);
        Assert::AreEqual ((uint64_t) 805,           table.entries[7][5]);
    }


    TEST_METHOD (AScenarioWithoutTheZoneHasNoTable)
    {
        std::vector<Byte>       bytes = WizardryScenarioBuilder::MakeScenario();
        Rules::ExperienceTable  table;

        WizardryScenarioBuilder::PutWord (bytes, 58 + 2 * kZoneAt, 0);

        Assert::IsFalse (Rules::TryReadExperienceTable (bytes, table));
    }


    TEST_METHOD (TheLevelFollowsTheTableAndThenTheStep)
    {
        Rules::ExperienceTable  table = MakeTable();

        Assert::AreEqual ((uint64_t) 0,       Rules::GetExperienceForLevel (table, W::kClassMage, 1));
        Assert::AreEqual ((uint64_t) 1'000,   Rules::GetExperienceForLevel (table, W::kClassMage, 2));
        Assert::AreEqual ((uint64_t) 12'000,  Rules::GetExperienceForLevel (table, W::kClassMage, 13));
        Assert::AreEqual ((uint64_t) 62'000,  Rules::GetExperienceForLevel (table, W::kClassMage, 14));
        Assert::AreEqual ((uint64_t) 112'000, Rules::GetExperienceForLevel (table, W::kClassMage, 15));

        Assert::AreEqual (1,  Rules::GetLevelForExperience (table, W::kClassMage, 0));
        Assert::AreEqual (1,  Rules::GetLevelForExperience (table, W::kClassMage, 999));
        Assert::AreEqual (2,  Rules::GetLevelForExperience (table, W::kClassMage, 1'000));
        Assert::AreEqual (13, Rules::GetLevelForExperience (table, W::kClassMage, 61'999));
        Assert::AreEqual (14, Rules::GetLevelForExperience (table, W::kClassMage, 62'000));
    }


    TEST_METHOD (TheHitPointRangeFollowsClassAndVitality)
    {
        int  low  = 0;
        int  high = 0;

        Rules::GetHpRange (Game::Wizardry1, W::kClassMage, 10, 5, 0, true, low, high);
        Assert::AreEqual (5,  low);
        Assert::AreEqual (20, high);

        Rules::GetHpRange (Game::Wizardry1, W::kClassFighter, 18, 1, 0, true, low, high);
        Assert::AreEqual (4,  low);
        Assert::AreEqual (13, high);

        Rules::GetHpRange (Game::Wizardry1, W::kClassThief, 16, 3, 0, true, low, high);
        Assert::AreEqual (6,  low);
        Assert::AreEqual (21, high);

        Rules::GetHpRange (Game::Wizardry1, W::kClassMage, 4, 2, 0, true, low, high);
        Assert::AreEqual (2, low);
        Assert::AreEqual (6, high);
    }


    TEST_METHOD (ASamuraiRollsOneMoreTime)
    {
        int  low  = 0;
        int  high = 0;

        Rules::GetHpRange (Game::Wizardry1, W::kClassSamurai, 3, 2, 0, true, low, high);

        Assert::AreEqual (3,  Rules::GetHpRollCount (W::kClassSamurai, 2));
        Assert::AreEqual (3,  low);
        Assert::AreEqual (18, high);
    }


    TEST_METHOD (AGainNeverLowersTheMostHitPoints)
    {
        int  low  = 0;
        int  high = 0;

        Rules::GetHpRange (Game::Wizardry1, W::kClassMage, 10, 2, 30, true, low, high);
        Assert::AreEqual (31, low);
        Assert::AreEqual (31, high);

        Rules::GetHpRange (Game::Wizardry1, W::kClassMage, 10, 2, 30, false, low, high);
        Assert::AreEqual (2, low);
        Assert::AreEqual (8, high);
    }


    TEST_METHOD (SpellPointsFollowTheClassAndLevel)
    {
        Rules::SpellPoints  mage   = {};
        Rules::SpellPoints  priest = {};

        Rules::GetSpellPoints (Game::Wizardry1, W::kClassMage, 5, 0, mage, priest);
        Assert::IsTrue (mage   == Rules::SpellPoints { 5, 3, 1, 0, 0, 0, 0 });
        Assert::IsTrue (priest == Rules::SpellPoints {});

        //  The game's MOROCK, a level 6 Priest, has most points 6, 4 and 2.
        Rules::GetSpellPoints (Game::Wizardry1, W::kClassPriest, 6, 0, mage, priest);
        Assert::IsTrue (priest == Rules::SpellPoints { 6, 4, 2, 0, 0, 0, 0 });

        Rules::GetSpellPoints (Game::Wizardry1, W::kClassBishop, 8, 0, mage, priest);
        Assert::IsTrue (mage   == Rules::SpellPoints { 8, 4, 0, 0, 0, 0, 0 });
        Assert::IsTrue (priest == Rules::SpellPoints { 5, 1, 0, 0, 0, 0, 0 });

        Rules::GetSpellPoints (Game::Wizardry1, W::kClassLord, 4, 0, mage, priest);
        Assert::IsTrue (mage   == Rules::SpellPoints {});
        Assert::IsTrue (priest == Rules::SpellPoints { 1, 0, 0, 0, 0, 0, 0 });

        Rules::GetSpellPoints (Game::Wizardry1, W::kClassSamurai, 6, 0, mage, priest);
        Assert::IsTrue (mage == Rules::SpellPoints { 3, 0, 0, 0, 0, 0, 0 });

        Rules::GetSpellPoints (Game::Wizardry1, W::kClassMage, 20, 0, mage, priest);
        Assert::IsTrue (mage == Rules::SpellPoints { 9, 9, 9, 9, 9, 9, 8 });

        Rules::GetSpellPoints (Game::Wizardry1, W::kClassFighter, 20, 0, mage, priest);
        Assert::IsTrue (mage   == Rules::SpellPoints {});
        Assert::IsTrue (priest == Rules::SpellPoints {});
    }


    //  The game's JOHN PAUL, a level 2 Bishop with mage spells 1, 3 and 4 and
    //  priest spells 22 to 26 known, has points 3 and 5.
    TEST_METHOD (IsSpellClass_FalseForFighterThiefAndNinja)
    {
        for (int kind : { W::kClassMage, W::kClassPriest, W::kClassBishop, W::kClassSamurai, W::kClassLord })
        {
            Assert::IsTrue (Rules::IsSpellClass (kind));
        }

        for (int kind : { W::kClassFighter, W::kClassThief, W::kClassNinja })
        {
            Assert::IsFalse (Rules::IsSpellClass (kind));
        }
    }


    TEST_METHOD (SpellsKnownRaiseTheSpellPoints)
    {
        Rules::SpellPoints  mage   = {};
        Rules::SpellPoints  priest = {};
        uint64_t            known  = (1ull << 1) | (1ull << 3) | (1ull << 4) | (0x1Full << 22);

        Rules::GetSpellPoints (Game::Wizardry1, W::kClassBishop, 2, known, mage, priest);

        Assert::IsTrue (mage   == Rules::SpellPoints { 3, 0, 0, 0, 0, 0, 0 });
        Assert::IsTrue (priest == Rules::SpellPoints { 5, 0, 0, 0, 0, 0, 0 });
    }


    TEST_METHOD (SwingsFollowTheClassAndLevel)
    {
        Assert::AreEqual (1,  Rules::GetSwings (Game::Wizardry1, W::kClassFighter, 1));
        Assert::AreEqual (3,  Rules::GetSwings (Game::Wizardry1, W::kClassFighter, 10));
        Assert::AreEqual (2,  Rules::GetSwings (Game::Wizardry1, W::kClassNinja,   1));
        Assert::AreEqual (3,  Rules::GetSwings (Game::Wizardry1, W::kClassNinja,   5));
        Assert::AreEqual (2,  Rules::GetSwings (Game::Wizardry1, W::kClassLord,    5));
        Assert::AreEqual (1,  Rules::GetSwings (Game::Wizardry1, W::kClassMage,    20));
        Assert::AreEqual (1,  Rules::GetSwings (Game::Wizardry1, W::kClassThief,   20));
        Assert::AreEqual (10, Rules::GetSwings (Game::Wizardry1, W::kClassFighter, 99));
    }


    TEST_METHOD (TheToHitBonusFollowsClassLevelAndStrength)
    {
        Assert::AreEqual (5,  Rules::GetToHitBonus (Game::Wizardry1, W::kClassFighter, 1,  18));
        Assert::AreEqual (4,  Rules::GetToHitBonus (Game::Wizardry1, W::kClassPriest,  6,  12));
        Assert::AreEqual (2,  Rules::GetToHitBonus (Game::Wizardry1, W::kClassMage,    10, 10));
        Assert::AreEqual (1,  Rules::GetToHitBonus (Game::Wizardry1, W::kClassMage,    10, 5));
        Assert::AreEqual (-3, Rules::GetToHitBonus (Game::Wizardry1, W::kClassThief,   1,  3));
    }


    TEST_METHOD (TheAbilitiesFollowTheClassAndLevel)
    {
        WizardryCharacter          bishop;
        WizardryCharacter          lord;
        std::vector<std::wstring>  lines;

        bishop.kind                     = W::kClassBishop;
        bishop.level                    = 4;
        bishop.attributes[W::kAgility]  = 10;
        bishop.attributes[W::kStrength] = 10;

        lines = Rules::GetAbilities (Game::Wizardry1, bishop);

        Assert::AreEqual (std::wstring (L"To-hit bonus: +0"),                                      lines[0]);
        Assert::AreEqual (std::wstring (L"Disarm a trap on maze level 1: 3 in 70. Reduced by 1 for each level below."), lines[1]);
        Assert::AreEqual (std::wstring (L"Inspect a chest for traps: 10%"),                              lines[2]);
        Assert::AreEqual (std::wstring (L"Identify an item: 30%, with a 23% chance of a curse"),   lines[3]);
        Assert::AreEqual (std::wstring (L"Dispel undead of level 1: 40%, 10% less for each level more"), lines[4]);

        lord.kind  = W::kClassLord;
        lord.level = 8;

        lines = Rules::GetAbilities (Game::Wizardry1, lord);

        Assert::AreEqual ((size_t) 3, lines.size());
    }


    TEST_METHOD (Wizardry5sHitDiceStartHigher)
    {
        struct { int kind; int low; int high; }  dice[] =
        {
            { W::kClassFighter, 4, 10 },
            { W::kClassMage,    2, 4  },
            { W::kClassPriest,  3, 8  },
            { W::kClassThief,   3, 6  },
            { W::kClassBishop,  3, 6  },
            { W::kClassSamurai, 3, 8  },
            { W::kClassLord,    4, 10 },
            { W::kClassNinja,   3, 6  },
        };
        int  low  = 0;
        int  high = 0;

        for (const auto & die : dice)
        {
            int  rolls = (die.kind == W::kClassSamurai) ? 3 : 2;

            Rules::GetHpRange (Game::Wizardry5, die.kind, 10, 2, 0, true, low, high);

            Assert::AreEqual (rolls * die.low,  low);
            Assert::AreEqual (rolls * die.high, high);
        }

        //  The vitality bonus, and no roll below 1.
        Rules::GetHpRange (Game::Wizardry5, W::kClassFighter, 18, 1, 0, true, low, high);
        Assert::AreEqual (7,  low);
        Assert::AreEqual (13, high);

        Rules::GetHpRange (Game::Wizardry5, W::kClassMage, 3, 2, 0, true, low, high);
        Assert::AreEqual (2, low);
        Assert::AreEqual (4, high);
    }


    TEST_METHOD (Wizardry5sSpellPointsFollowTheClassAndLevel)
    {
        Rules::SpellPoints  mage   = {};
        Rules::SpellPoints  priest = {};

        Rules::GetSpellPoints (Game::Wizardry5, W::kClassMage, 5, 0, mage, priest);
        Assert::IsTrue (mage   == Rules::SpellPoints { 5, 3, 1, 0, 0, 0, 0 });
        Assert::IsTrue (priest == Rules::SpellPoints {});

        Rules::GetSpellPoints (Game::Wizardry5, W::kClassPriest, 20, 0, mage, priest);
        Assert::IsTrue (mage   == Rules::SpellPoints {});
        Assert::IsTrue (priest == Rules::SpellPoints { 9, 9, 9, 9, 9, 9, 8 });

        Rules::GetSpellPoints (Game::Wizardry5, W::kClassBishop, 8, 0, mage, priest);
        Assert::IsTrue (mage   == Rules::SpellPoints { 8, 4, 0, 0, 0, 0, 0 });
        Assert::IsTrue (priest == Rules::SpellPoints { 5, 1, 0, 0, 0, 0, 0 });

        Rules::GetSpellPoints (Game::Wizardry5, W::kClassLord, 6, 0, mage, priest);
        Assert::IsTrue (priest == Rules::SpellPoints { 3, 1, 0, 0, 0, 0, 0 });

        Rules::GetSpellPoints (Game::Wizardry5, W::kClassSamurai, 7, 0, mage, priest);
        Assert::IsTrue (mage == Rules::SpellPoints { 4, 1, 0, 0, 0, 0, 0 });

        //  BRAVO's two spells, and every priest spell of level 3.
        Rules::GetSpellPoints (Game::Wizardry5, W::kClassMage, 1, 0x06, mage, priest);
        Assert::IsTrue (mage == Rules::SpellPoints { 2, 0, 0, 0, 0, 0, 0 });

        Rules::GetSpellPoints (Game::Wizardry5, W::kClassPriest, 1, 0x1Full << 41, mage, priest);
        Assert::IsTrue (priest == Rules::SpellPoints { 1, 0, 5, 0, 0, 0, 0 });
    }


    TEST_METHOD (Wizardry5sSwingsFollowTheClassAndLevel)
    {
        Assert::AreEqual (3,  Rules::GetSwings (Game::Wizardry5, W::kClassFighter, 10));
        Assert::AreEqual (2,  Rules::GetSwings (Game::Wizardry5, W::kClassNinja,   1));
        Assert::AreEqual (10, Rules::GetSwings (Game::Wizardry5, W::kClassNinja,   99));
        Assert::AreEqual (1,  Rules::GetSwings (Game::Wizardry5, W::kClassThief,   7));
        Assert::AreEqual (2,  Rules::GetSwings (Game::Wizardry5, W::kClassThief,   8));
        Assert::AreEqual (4,  Rules::GetSwings (Game::Wizardry5, W::kClassThief,   40));
        Assert::AreEqual (1,  Rules::GetSwings (Game::Wizardry5, W::kClassMage,    11));
        Assert::AreEqual (2,  Rules::GetSwings (Game::Wizardry5, W::kClassMage,    36));
        Assert::AreEqual (3,  Rules::GetSwings (Game::Wizardry5, W::kClassPriest,  36));
        Assert::AreEqual (2,  Rules::GetSwings (Game::Wizardry5, W::kClassBishop,  36));
    }


    static std::vector<std::wstring> GetLines (int kind, int level, int strength, int agility)
    {
        WizardryCharacter  character;

        character.kind                     = kind;
        character.level                    = level;
        character.attributes[W::kStrength] = strength;
        character.attributes[W::kAgility]  = agility;

        return Rules::GetAbilities (Game::Wizardry5, character);
    }


    TEST_METHOD (Wizardry5sToHitBonusFollowsClassLevelAndStrength)
    {
        struct { int kind; int level; int strength; int bonus; }  cases[] =
        {
            { W::kClassFighter, 1,  10, 1 },
            { W::kClassFighter, 9,  10, 5 },
            { W::kClassSamurai, 9,  10, 6 },
            { W::kClassLord,    9,  10, 6 },
            { W::kClassNinja,   9,  10, 6 },
            { W::kClassPriest,  9,  10, 4 },
            { W::kClassThief,   9,  10, 3 },
            { W::kClassMage,    9,  10, 2 },
            { W::kClassBishop,  9,  10, 2 },
            { W::kClassFighter, 9,  15, 5 },
            { W::kClassFighter, 9,  18, 8 },
            { W::kClassFighter, 9,  4,  3 },
            { W::kClassMage,    1,  3,  0 },
        };

        for (const auto & expected : cases)
        {
            Assert::AreEqual (expected.bonus, Rules::GetToHitBonus (Game::Wizardry5, expected.kind, expected.level, expected.strength));
        }
    }


    TEST_METHOD (Wizardry5sThiefAndNinjaHide)
    {
        std::vector<std::wstring>  thief = GetLines (W::kClassThief, 8, 10, 16);
        std::vector<std::wstring>  ninja = GetLines (W::kClassNinja, 60, 10, 12);

        Assert::AreEqual ((size_t) 5, thief.size());
        Assert::AreEqual (std::wstring (L"To-hit bonus: +2"),                                                         thief[0]);
        Assert::AreEqual (std::wstring (L"Disarm a trap on maze level 1: 67%. Reduced by 1% for each level below."),  thief[1]);
        Assert::AreEqual (std::wstring (L"Inspect a chest for traps: 95%"),                                           thief[2]);
        Assert::AreEqual (std::wstring (L"80% chance to hide during combat"),                                         thief[3]);

        Assert::AreEqual ((size_t) 6, ninja.size());
        Assert::AreEqual (std::wstring (L"Disarm a trap on maze level 1: 100%. Reduced by 1% for each level below."), ninja[1]);
        Assert::AreEqual (std::wstring (L"Inspect a chest for traps: 48%"),                                           ninja[2]);
        Assert::AreEqual (std::wstring (L"96% chance to hide during combat"),                                         ninja[3]);
        Assert::AreEqual (std::wstring (L"Critical hits: up to a 50% chance to kill with one blow"),                  ninja[4]);

        ninja = GetLines (W::kClassNinja, 7, 10, 12);

        Assert::AreEqual (std::wstring (L"Critical hits: up to a 14% chance to kill with one blow"),                  ninja[4]);
    }


    TEST_METHOD (Wizardry5sMageHasNoClassAbilities)
    {
        std::vector<std::wstring>  mage = GetLines (W::kClassMage, 1, 10, 9);

        Assert::AreEqual ((size_t) 4, mage.size());
        Assert::AreEqual (std::wstring (L"To-hit bonus: +0"),                                                       mage[0]);
        Assert::AreEqual (std::wstring (L"Disarm a trap on maze level 1: 0%. Reduced by 1% for each level below."), mage[1]);
        Assert::AreEqual (std::wstring (L"Inspect a chest for traps: 9%"),                                          mage[2]);
    }


    TEST_METHOD (Wizardry5sBishopIdentifiesAndDispels)
    {
        std::vector<std::wstring>  third  = GetLines (W::kClassBishop, 3, 10, 10);
        std::vector<std::wstring>  fourth = GetLines (W::kClassBishop, 4, 10, 10);

        Assert::AreEqual ((size_t) 5, third.size());
        Assert::AreEqual (std::wstring (L"Identify an item of level 3: 20%. 20% more for each level below, up to 75%."), third[3]);

        Assert::AreEqual ((size_t) 6, fourth.size());
        Assert::AreEqual (std::wstring (L"Dispel undead of level 1: 40%, 10% less for each level more"),     fourth[4]);
    }


    TEST_METHOD (Wizardry5sPriestAndLordDispel)
    {
        Assert::AreEqual (std::wstring (L"Dispel undead of level 1: 45%, 10% less for each level more"),  GetLines (W::kClassPriest, 1, 10, 10)[3]);
        Assert::AreEqual (std::wstring (L"Dispel undead of level 1: 100%, 10% less for each level more"), GetLines (W::kClassPriest, 20, 10, 10)[3]);
        Assert::AreEqual (std::wstring (L"Dispel undead of level 1: 55%, 10% less for each level more"),  GetLines (W::kClassLord, 9, 10, 10)[3]);
        Assert::AreEqual ((size_t) 4, GetLines (W::kClassLord, 8, 10, 10).size());
    }


    //  The record's byte plus Agility, div 10.
    TEST_METHOD (Wizardry5sSwimIsTheSkillPlusAgility)
    {
        WizardryCharacter  character;



        character.kind                    = W::kClassFighter;
        character.level                   = 1;
        character.swim                    = 25;
        character.attributes[W::kAgility] = 15;

        Assert::AreEqual (std::wstring (L"Swim: 4"), Rules::GetAbilities (Game::Wizardry5, character).back());

        character.swim = 24;
        Assert::AreEqual (std::wstring (L"Swim: 3"), Rules::GetAbilities (Game::Wizardry5, character).back());
    }
};
