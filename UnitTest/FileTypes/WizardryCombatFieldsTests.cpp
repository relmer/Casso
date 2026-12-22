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
        std::vector<Byte>  alpha   = Write (Game::Wizardry5, Make (kHuman,  W::kClassFighter, 1, 16, 10));
        std::vector<Byte>  bravo   = Write (Game::Wizardry5, Make (kElf,    W::kClassMage,    4, 8,  8));
        std::vector<Byte>  charlie = Write (Game::Wizardry5, Make (kDwarf,  W::kClassFighter, 1, 18, 17));
        std::vector<Byte>  echo    = Write (Game::Wizardry5, Make (kGnome,  W::kClassPriest,  3, 8,  8));
        std::vector<Byte>  foxtrot = Write (Game::Wizardry5, Make (kElf,    W::kClassBishop,  4, 9,  7));
        std::vector<Byte>  golf    = Write (Game::Wizardry5, Make (kHobbit, W::kClassThief,   1, 5,  15));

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


    TEST_METHOD (UnknownEquipmentLeavesAllButTheSaves)
    {
        std::vector<Byte>  record = Write (Game::Wizardry5, Make (kHuman, W::kClassNinja, 9, 16, 10), {}, false);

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
        std::vector<Byte>  fifth = Write (Game::Wizardry5, Make (kHuman, W::kClassNinja, 9, 16, 10));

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
