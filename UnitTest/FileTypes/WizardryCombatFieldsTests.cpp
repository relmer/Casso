#include "Pch.h"
#include "../EhmTestHelper.h"
#include "FileTypes/WizardryCombatFields.h"
#include "FileTypes/WizardryScenario.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCombatFieldsTests
//
//  Each expected value is from the record of a character that the game wrote
//  after the character was in the maze.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WizardryCombatFieldsTests)
{
public:

    using W      = WizardryCharacter;
    using Fields = WizardryCombatFields;
    using Game   = WizardryCharacter::Game;

    static constexpr size_t  kRecordBytes = 246;
    static constexpr int     kUntouched   = 0x5A5A;
    static constexpr int     kHuman       = 1;
    static constexpr int     kElf         = 2;
    static constexpr int     kDwarf       = 3;
    static constexpr int     kGnome       = 4;
    static constexpr int     kHobbit      = 5;


    //  Items from the scenario disk that more than one test uses.
    static constexpr WizardryItemRecords::Item  kGoldPlate5 { .type = 1, .classes = 225, .healing = 1, .resistance = 127, .armorClass = 10, .bonuses = { 25, 25 } };
    static constexpr WizardryItemRecords::Item  kLark       { .type = 5, .classes = 255, .protection = 8, .bonuses = { 10, 10 } };
    static constexpr WizardryItemRecords::Item  kAnkh       { .type = 6, .classes = 255, .healing = 1, .armorClass = 1 };


    //  Every field that depends on the items.
    struct GameFields
    {
        int  toHit        = 0;
        int  armorClass   = 0;
        int  bonuses      = 0;    // the bytes at 134 and 135
        int  healing      = 0;
        int  critical     = 0;
        int  swings       = 0;
        int  damageDice   = 0;
        int  damageSides  = 0;
        int  damageBonus  = 0;
        int  range        = 0;
        int  protection   = 0;
        int  resistance   = 0;
        int  monsterKinds = 0;
        int  bodyArmor    = 0;
    };


    static WizardryCharacter Make (int race, int kind, int level, int strength, int luck)
    {
        WizardryCharacter  character;

        character.race                     = race;
        character.kind                     = kind;
        character.level                    = level;
        character.attributes[W::kStrength] = strength;
        character.attributes[W::kLuck]     = luck;

        return character;
    }


    static std::vector<Byte> Write (Game game, const WizardryCharacter & character, const std::vector<Fields::Equipment> & equipment = {}, bool isEquipmentKnown = true)
    {
        std::vector<Byte>  record (kRecordBytes, (Byte) 0x5A);

        Fields::Write (game, character, equipment, isEquipmentKnown, record);

        return record;
    }


    static std::vector<Byte> WriteWizardry5 (const WizardryCharacter & character, const std::vector<Fields::CarriedItem> & items = {}, bool areItemsKnown = true)
    {
        std::vector<Byte>  record (kRecordBytes, (Byte) 0x5A);

        Fields::WriteWizardry5 (character, items, areItemsKnown, record);

        return record;
    }


    static void AssertSaves (std::array<int, 4> expected, const std::vector<Byte> & record)
    {
        for (size_t i = 0; i < expected.size(); i++)
        {
            Assert::AreEqual (expected[i], (int) record[48 + i]);
        }
    }


    static void AssertWord (int expected, const std::vector<Byte> & record, size_t at)
    {
        Assert::AreEqual (expected, WizardryScenario::ReadWord (record, at));
    }


    static void AssertFields (const GameFields & expected, const std::vector<Byte> & record)
    {
        for (auto [at, value] : { std::pair<size_t, int> { 130, expected.toHit        },
                                  std::pair<size_t, int> { 132, expected.armorClass   },
                                  std::pair<size_t, int> { 134, expected.bonuses      },
                                  std::pair<size_t, int> { 136, expected.healing      },
                                  std::pair<size_t, int> { 140, expected.critical     },
                                  std::pair<size_t, int> { 142, expected.swings       },
                                  std::pair<size_t, int> { 144, expected.damageDice   },
                                  std::pair<size_t, int> { 146, expected.damageSides  },
                                  std::pair<size_t, int> { 148, expected.damageBonus  },
                                  std::pair<size_t, int> { 150, expected.range        },
                                  std::pair<size_t, int> { 152, expected.protection   },
                                  std::pair<size_t, int> { 156, expected.resistance   },
                                  std::pair<size_t, int> { 160, expected.monsterKinds },
                                  std::pair<size_t, int> { 204, expected.bodyArmor    } })
        {
            Assert::AreEqual (value, WizardryScenario::ReadWord (record, at), std::format (L"The word at {}", at).c_str());
        }
    }


    TEST_METHOD (Wizardry1sSavesAreTheGames)
    {
        AssertSaves ({ 0x52, 0x52, 0x54, 0x02 }, Write (Game::Wizardry1, Make (kGnome, W::kClassSamurai, 2, 11, 4)));
        AssertSaves ({ 0x13, 0x4E, 0x6F, 0x02 }, Write (Game::Wizardry1, Make (kDwarf, W::kClassPriest,  3, 11, 8)));
        AssertSaves ({ 0x73, 0x46, 0x13, 0x02 }, Write (Game::Wizardry1, Make (kElf,   W::kClassMage,    3, 8,  8)));
    }


    TEST_METHOD (Wizardry3sFieldsAreTheGames)
    {
        std::vector<Byte>  hagar = Write (Game::Wizardry3, Make (kDwarf,  W::kClassFighter, 1, 18, 12));
        std::vector<Byte>  john  = Write (Game::Wizardry3, Make (kDwarf,  W::kClassPriest,  3, 16, 12));
        std::vector<Byte>  dan   = Write (Game::Wizardry3, Make (kHobbit, W::kClassThief,   1, 8,  18));

        AssertSaves ({ 0x4F, 0x4A, 0x4E, 0x02 }, hagar);
        AssertSaves ({ 0xF2, 0x49, 0x4E, 0x02 }, john);
        AssertSaves ({ 0x31, 0x46, 0xCE, 0x01 }, dan);

        AssertWord (5, hagar, 174);
        AssertWord (3, hagar, 188);
        AssertWord (1, hagar, 182);
        AssertWord (4, john,  174);
        AssertWord (1, john,  188);
        AssertWord (0, dan,   174);
        AssertWord (0, dan,   188);
    }


    //  DIRTY DAN with a sword of to-hit 8 and 3 swings, and armor.
    TEST_METHOD (EquipmentAddsToTheFields)
    {
        std::vector<Fields::Equipment>  equipment = { { true, true, 8, 0, 3 }, { true, false, 0, 0, 0 }, { true, false, 0, 0, 0 } };
        WizardryCharacter               dan       = Make (kGnome, W::kClassSamurai, 2, 11, 4);
        std::vector<Byte>               record    = Write (Game::Wizardry1, dan, equipment);

        AssertWord (10, record, 174);
        AssertWord (3,  record, 182);
        AssertWord (0,  record, 188);
        AssertWord (kUntouched, record, 176);

        //  One item of another alignment takes 1 and adds nothing.
        equipment[0].isMatch = false;
        record               = Write (Game::Wizardry1, dan, equipment);

        AssertWord (1, record, 174);
        AssertWord (1, record, 182);
    }


    TEST_METHOD (Wizardry5sFieldsAreTheGames)
    {
        std::vector<Byte>  alpha   = WriteWizardry5 (Make (kHuman,  W::kClassFighter, 1, 16, 10));
        std::vector<Byte>  bravo   = WriteWizardry5 (Make (kElf,    W::kClassMage,    4, 8,  8));
        std::vector<Byte>  charlie = WriteWizardry5 (Make (kDwarf,  W::kClassFighter, 1, 18, 17));
        std::vector<Byte>  echo    = WriteWizardry5 (Make (kGnome,  W::kClassPriest,  3, 8,  8));
        std::vector<Byte>  foxtrot = WriteWizardry5 (Make (kElf,    W::kClassBishop,  4, 9,  7));
        std::vector<Byte>  golf    = WriteWizardry5 (Make (kHobbit, W::kClassThief,   1, 5,  15));

        AssertSaves ({ 0x0C, 0x42, 0x10, 0x02 }, alpha);
        AssertSaves ({ 0x10, 0x3A, 0xB0, 0x01 }, bravo);
        AssertSaves ({ 0x0D, 0x42, 0x0C, 0x02 }, charlie);
        AssertSaves ({ 0x70, 0x41, 0x10, 0x02 }, echo);
        AssertSaves ({ 0xD0, 0x31, 0xB0, 0x01 }, foxtrot);
        AssertSaves ({ 0x10, 0x42, 0xAD, 0x01 }, golf);

        AssertWord (2, alpha,   130);
        AssertWord (1, alpha,   142);
        AssertWord (1, alpha,   148);
        AssertWord (1, bravo,   130);
        AssertWord (4, charlie, 130);
        AssertWord (3, charlie, 148);
        AssertWord (2, echo,    130);
        AssertWord (1, foxtrot, 130);
        AssertWord (0, golf,    130);
    }


    //  ALPHA with the Halberd and nothing else, as the game computed it.
    TEST_METHOD (Wizardry5sWeaponSetsTheDamage)
    {
        Fields::CarriedItem  halberd { { .toHit = 1, .damageDice = 2, .damageSides = 4, .damageBonus = 5, .range = 1 }, true };
        std::vector<Byte>    record  = WriteWizardry5 (Make (kHuman, W::kClassFighter, 1, 16, 10), { halberd });

        AssertWord (3,  record, 130);
        AssertWord (10, record, 132);
        AssertWord (1,  record, 142);
        AssertWord (2,  record, 144);
        AssertWord (4,  record, 146);
        AssertWord (6,  record, 148);
        AssertWord (1,  record, 150);
    }


    //  The game's result isn't known for a Ninja with an item that doesn't
    //  match, or for one before a weapon with critical hits.
    TEST_METHOD (Wizardry5sUncheckedCriticalHitsAreLeft)
    {
        Fields::CarriedItem  evil  { { .type = 6, .alignment = W::kAlignEvil }, true };
        Fields::CarriedItem  axe   { { .isCritical = true }, true };
        WizardryCharacter    ninja = Make (kHuman, W::kClassNinja,   9, 10, 10);
        WizardryCharacter    alpha = Make (kHuman, W::kClassFighter, 1, 10, 10);

        AssertWord (kUntouched, WriteWizardry5 (ninja, { evil }),      140);
        AssertWord (kUntouched, WriteWizardry5 (ninja, { axe, evil }), 140);
        AssertWord (kUntouched, WriteWizardry5 (alpha, { evil, axe }), 140);
        AssertWord (0,          WriteWizardry5 (alpha, { axe, evil }), 140);
        AssertWord (0,          WriteWizardry5 (alpha, { evil }),      140);
        AssertWord (1,          WriteWizardry5 (alpha, { axe }),       140);
    }


    TEST_METHOD (Wizardry5sBonusesOverTheLimitAreLeft)
    {
        Fields::CarriedItem  charm { { .type = 6, .bonuses = { 50, 20 } }, true };
        WizardryCharacter    alpha = Make (kHuman, W::kClassFighter, 1, 10, 10);

        AssertWord (100 | (40 << 8), WriteWizardry5 (alpha, { charm, charm }),        134);
        AssertWord (kUntouched,      WriteWizardry5 (alpha, { charm, charm, charm }), 134);
    }


    //  Of the items a character has and hasn't equipped, only one the class
    //  can use, that matches and isn't cursed, adds to the fields.
    TEST_METHOD (Wizardry5sCarriedItemsAddWhenUsable)
    {
        constexpr int        kFighterBit = 1 << W::kClassFighter;
        constexpr int        kMageBit    = 1 << W::kClassMage;
        WizardryCharacter    alpha       = Make (kHuman, W::kClassFighter, 1, 10, 10);
        Fields::CarriedItem  usable      { { .type = 6, .classes = kFighterBit, .healing = 1, .protection = 1, .resistance = 1, .armorClass = 1, .toHit = 1 } };
        Fields::CarriedItem  mages       { { .type = 6, .classes = kMageBit,    .healing = 2, .protection = 2, .resistance = 2 } };
        Fields::CarriedItem  evil        { { .type = 6, .alignment = W::kAlignEvil, .classes = kFighterBit, .healing = 3, .protection = 4, .resistance = 4 } };
        Fields::CarriedItem  cursed      { { .type = 6, .isCursed = true, .classes = kFighterBit, .healing = -1, .protection = 8, .resistance = 8 } };
        std::vector<Byte>    record      = WriteWizardry5 (alpha, { mages, evil, cursed, usable });

        AssertWord (1,  record, 136);
        AssertWord (1,  record, 152);
        AssertWord (1,  record, 156);
        AssertWord (10, record, 132);
        AssertWord (1,  record, 130);
    }


    //  In this test and the ones after it that use AssertFields, the
    //  character's items, and for two of them the class and level, were
    //  written into a save disk. The game then equipped the items, and
    //  computed every expected value.
    //
    //  ALPHA with the Axe of Death, Gold Plate +5, and the evil Ring of Skulls.
    //  The ring clears the axe's critical hits.
    TEST_METHOD (Wizardry5sEvilRingClearsTheAxesCriticalHits)
    {
        Fields::CarriedItem  axe   { { .isCursed = true, .isCritical = true, .classes = 225, .healing = -1, .armorClass = -2, .toHit = 4, .damageDice = 4, .damageSides = 4, .damageBonus = 8 }, true };
        Fields::CarriedItem  plate { kGoldPlate5, true };
        Fields::CarriedItem  ring  { { .type = 6, .alignment = W::kAlignEvil, .classes = 255, .protection = 1024, .armorClass = 1, .bonuses = { 10, 10 } }, true };
        WizardryCharacter    alpha = Make (kHuman, W::kClassFighter, 1, 16, 10);

        alpha.alignment = W::kAlignGood;

        AssertFields ({ .toHit = 5, .armorClass = 3, .bonuses = 25 | (25 << 8), .swings = 1, .damageDice = 4, .damageSides = 4, .damageBonus = 9, .protection = 1024, .resistance = 127, .bodyArmor = 10 },
                      WriteWizardry5 (alpha, { axe, plate, ring }));

        //  After the shop's Uncurse removed the ring.
        AssertFields ({ .toHit = 6, .armorClass = 2, .bonuses = 25 | (25 << 8), .critical = 1, .swings = 1, .damageDice = 4, .damageSides = 4, .damageBonus = 9, .resistance = 127, .bodyArmor = 10 },
                      WriteWizardry5 (alpha, { axe, plate }));
    }


    //  BRAVO with the Staff of Death, Wizard's Cap, and Ring of Frozz.
    TEST_METHOD (Wizardry5sCursedStaffTakesHealingFromAMage)
    {
        Fields::CarriedItem  staff { { .isCursed = true, .isCritical = true, .classes = 22, .healing = -1, .armorClass = -2, .damageDice = 3, .damageSides = 4, .damageBonus = 3 }, true };
        Fields::CarriedItem  cap   { { .type = 3, .classes = 2, .resistance = 64, .armorClass = 1, .bonuses = { 10, 10 } }, true };
        Fields::CarriedItem  ring  { { .type = 6, .classes = 2, .resistance = 2,  .armorClass = 2, .bonuses = { 5, 5 } }, true };
        WizardryCharacter    bravo = Make (kElf, W::kClassMage, 4, 8, 8);

        bravo.alignment = W::kAlignNeutral;

        AssertFields ({ .toHit = 1, .armorClass = 9, .bonuses = 15 | (15 << 8), .healing = -1, .critical = 1, .swings = 1, .damageDice = 3, .damageSides = 4, .damageBonus = 3, .resistance = 66 },
                      WriteWizardry5 (bravo, { staff, cap, ring }));
    }


    //  CHARLIE with the Soulstealer, Gold Plate +5, Shield Pro Magi, and
    //  Petrified Demon, and with the Lark in a Cage and Blue Candle carried.
    TEST_METHOD (Wizardry5sCarriedCharmsAddProtection)
    {
        Fields::CarriedItem  sword   { { .isCursed = true, .classes = 225, .armorClass = -4, .toHit = 2, .damageDice = 4, .damageSides = 5, .damageBonus = 4, .monsterKinds = 1 }, true };
        Fields::CarriedItem  plate   { kGoldPlate5, true };
        Fields::CarriedItem  shield  { { .type = 2, .classes = 225, .protection = 2, .resistance = 64, .armorClass = 3, .bonuses = { 25, 25 } }, true };
        Fields::CarriedItem  demon   { { .type = 6, .isCursed = true, .classes = 255, .healing = -1, .protection = 2048, .resistance = 70, .armorClass = 2, .bonuses = { 50, 50 } }, true };
        Fields::CarriedItem  lark    { kLark };
        Fields::CarriedItem  candle  { { .type = 5, .classes = 255, .protection = 1024 } };
        WizardryCharacter    charlie = Make (kDwarf, W::kClassFighter, 1, 18, 17);

        charlie.alignment = W::kAlignNeutral;

        AssertFields ({ .toHit = 6, .armorClass = -1, .bonuses = 100 | (100 << 8), .swings = 1, .damageDice = 4, .damageSides = 5, .damageBonus = 7, .protection = 3082, .resistance = 127, .monsterKinds = 1, .bodyArmor = 10 },
                      WriteWizardry5 (charlie, { sword, plate, shield, demon, lark, candle }));
    }


    //  ECHO, a Samurai, with the Muramasa Katana and Plate Mail +3, and with
    //  the Ankh of Wonder carried.
    TEST_METHOD (Wizardry5sKatanaAddsSwings)
    {
        Fields::CarriedItem  katana { { .isCritical = true, .classes = 160, .toHit = 6, .damageDice = 5, .damageSides = 4, .damageBonus = 10, .swings = 3, .monsterKinds = 16 }, true };
        Fields::CarriedItem  plate  { { .type = 1, .classes = 225, .resistance = 38, .armorClass = 8 }, true };
        Fields::CarriedItem  ankh   { kAnkh };
        WizardryCharacter    echo   = Make (kGnome, W::kClassSamurai, 6, 8, 8);

        echo.alignment = W::kAlignGood;

        AssertFields ({ .toHit = 11, .armorClass = 2, .healing = 1, .critical = 1, .swings = 3, .damageDice = 5, .damageSides = 4, .damageBonus = 10, .resistance = 38, .monsterKinds = 16, .bodyArmor = 8 },
                      WriteWizardry5 (echo, { katana, plate, ankh }));
    }


    //  FOXTROT, a Bishop with weapons and armor, and nothing equipped.
    TEST_METHOD (Wizardry5sUnequippedWeaponsAndArmorAddNothing)
    {
        Fields::CarriedItem  dagger     { { .classes = 235, .toHit = 1, .damageDice = 1, .damageSides = 3, .damageBonus = 1 } };
        Fields::CarriedItem  robes      { { .type = 1, .classes = 255, .armorClass = 1 } };
        Fields::CarriedItem  blackblade { { .isCursed = true, .classes = 225, .healing = -1, .toHit = -2, .damageDice = 2, .damageSides = 4, .damageBonus = 4, .monsterKinds = 4 } };
        Fields::CarriedItem  bow        { { .classes = 233, .toHit = 4, .damageDice = 4, .damageSides = 4, .damageBonus = 10, .swings = 3, .monsterKinds = 8192, .range = 3 } };
        Fields::CarriedItem  plate      { { .type = 1, .classes = 65, .armorClass = 5 } };
        WizardryCharacter    foxtrot    = Make (kElf, W::kClassBishop, 4, 9, 7);

        foxtrot.alignment = W::kAlignGood;

        AssertFields ({ .toHit = 1, .armorClass = 10, .swings = 1, .damageDice = 2, .damageSides = 2 },
                      WriteWizardry5 (foxtrot, { dagger, robes, blackblade, bow, plate }));
    }


    //  GOLF, a Ninja, with the Lark in a Cage and Ankh of Wonder carried. The
    //  Leather Armor is carried, and then equipped.
    TEST_METHOD (Wizardry5sNinjaHasBareHandedFieldsUntilArmorIsEquipped)
    {
        Fields::CarriedItem  leather { { .type = 1, .classes = 253, .armorClass = 2 } };
        Fields::CarriedItem  lark    { kLark };
        Fields::CarriedItem  ankh    { kAnkh };
        WizardryCharacter    golf    = Make (kHobbit, W::kClassNinja, 9, 5, 15);

        golf.alignment = W::kAlignNeutral;

        AssertFields ({ .toHit = 5, .armorClass = 4, .healing = 1, .critical = 1, .swings = 3, .damageDice = 2, .damageSides = 6, .range = 1, .protection = 8 },
                      WriteWizardry5 (golf, { leather, lark, ankh }));

        leather.isEquipped = true;

        AssertFields ({ .toHit = 5, .armorClass = 8, .healing = 1, .critical = 1, .swings = 3, .damageDice = 2, .damageSides = 2, .protection = 8, .bodyArmor = 2 },
                      WriteWizardry5 (golf, { leather, lark, ankh }));
    }


    TEST_METHOD (UnknownEquipmentLeavesAllButTheSaves)
    {
        std::vector<Byte>  record = WriteWizardry5 (Make (kHuman, W::kClassNinja, 9, 16, 10), {}, false);

        for (size_t at = 0; at < kRecordBytes; at += 2)
        {
            if (at != 48 && at != 50)
            {
                AssertWord (kUntouched, record, at);
            }
        }

        Assert::AreNotEqual (kUntouched, WizardryScenario::ReadWord (record, 48));
    }


    TEST_METHOD (ABareHandedNinjasArmorFollowsTheLevel)
    {
        std::vector<Byte>  first = Write (Game::Wizardry1, Make (kHuman, W::kClassNinja, 9, 16, 10));
        std::vector<Byte>  fifth = WriteWizardry5 (Make (kHuman, W::kClassNinja, 9, 16, 10));

        AssertWord (10 - 9 / 3 - 2, first, 176);
        AssertWord (10 - 9 / 2 - 2, fifth, 132);
        AssertWord (4 + 2,          fifth, 146);
        AssertWord (1,              fifth, 150);
        AssertWord (kUntouched, Write (Game::Wizardry1, Make (kHuman, W::kClassNinja, 9, 16, 10), std::vector<Fields::Equipment> (1)), 176);
    }


    TEST_METHOD (OnlyTheLevelStrengthAndLuckAffectTheFields)
    {
        WizardryCharacter  original = Make (kHuman, W::kClassFighter, 3, 10, 10);
        WizardryCharacter  edited   = original;

        edited.gold                      = 5;
        edited.attributes[W::kVitality]  = 18;
        Assert::IsFalse (Fields::IsAffected (original, edited));

        edited.level = 4;
        Assert::IsTrue (Fields::IsAffected (original, edited));

        edited                          = original;
        edited.attributes[W::kStrength] = 11;
        Assert::IsTrue (Fields::IsAffected (original, edited));

        edited                      = original;
        edited.attributes[W::kLuck] = 11;
        Assert::IsTrue (Fields::IsAffected (original, edited));
    }
};
