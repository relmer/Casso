#include "Pch.h"
#include "Machines/Apple2/Common/UltimaRules.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaRulesTests
//
//  The values are the ones measured in the game.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UltimaRulesTests)
{
public:

    using Game = UltimaSavedGame::Game;


    static void AssertMagic (wchar_t characterClass, int most, int mostExchanged)
    {
        std::wstring  name (1, characterClass);

        Assert::AreEqual (most,          *UltimaRules::GetMostMagic (Game::Ultima3, characterClass, 35, 21), name.c_str());
        Assert::AreEqual (mostExchanged, *UltimaRules::GetMostMagic (Game::Ultima3, characterClass, 21, 35), name.c_str());
    }


    static void AssertEquipment (wchar_t characterClass, int weapon, int armor)
    {
        constexpr int  kExoticWeapon = 15;
        constexpr int  kExoticArmor  = 7;
        std::wstring   name (1, characterClass);

        for (int item = 0; item <= kExoticWeapon; item++)
        {
            Assert::AreEqual (item <= weapon || item == kExoticWeapon, UltimaRules::CanUseWeapon (Game::Ultima3, characterClass, item), name.c_str());
        }

        for (int item = 0; item <= kExoticArmor; item++)
        {
            Assert::AreEqual (item <= armor || item == kExoticArmor, UltimaRules::CanUseArmor (Game::Ultima3, characterClass, item), name.c_str());
        }
    }


    static void AssertAttributes (wchar_t race, std::array<int, 4> most)
    {
        for (int attribute = 0; attribute < (int) most.size(); attribute++)
        {
            Assert::AreEqual (most[(size_t) attribute], *UltimaRules::GetMostAttribute (Game::Ultima3, race, attribute));
        }
    }


    TEST_METHOD (Ultima3sLevelIsTheHundredsOfTheExperiencePlus1)
    {
        Assert::AreEqual (1,   *UltimaRules::GetLevel (Game::Ultima3, 0));
        Assert::AreEqual (1,   *UltimaRules::GetLevel (Game::Ultima3, 99));
        Assert::AreEqual (2,   *UltimaRules::GetLevel (Game::Ultima3, 100));
        Assert::AreEqual (6,   *UltimaRules::GetLevel (Game::Ultima3, 500));
        Assert::AreEqual (100, *UltimaRules::GetLevel (Game::Ultima3, 9999));
    }


    TEST_METHOD (Ultima3sAttributesHaveALimitForEachRace)
    {
        AssertAttributes (L'H', { 75, 75, 75, 75 });
        AssertAttributes (L'E', { 75, 99, 75, 50 });
        AssertAttributes (L'D', { 99, 75, 50, 75 });
        AssertAttributes (L'B', { 75, 50, 75, 99 });
        AssertAttributes (L'F', { 25, 99, 99, 75 });
    }


    TEST_METHOD (Ultima3sMagicPointsHaveALimitForEachClass)
    {
        AssertMagic (L'W', 35, 21);
        AssertMagic (L'C', 21, 35);
        AssertMagic (L'L', 17, 10);
        AssertMagic (L'A', 17, 10);
        AssertMagic (L'P', 10, 17);
        AssertMagic (L'I', 10, 17);
        AssertMagic (L'R', 10, 10);
        AssertMagic (L'D', 17, 17);
        AssertMagic (L'F', 0,  0);
        AssertMagic (L'B', 0,  0);
        AssertMagic (L'T', 0,  0);

        Assert::IsTrue  (UltimaRules::HasMagic (Game::Ultima3, L'W'));
        Assert::IsTrue  (UltimaRules::HasMagic (Game::Ultima3, L'X'));
        Assert::IsFalse (UltimaRules::HasMagic (Game::Ultima3, L'F'));
    }


    TEST_METHOD (Ultima3sClassesHaveABestWeaponAndArmor)
    {
        AssertEquipment (L'F', 14, 6);
        AssertEquipment (L'C', 2,  3);
        AssertEquipment (L'W', 1,  1);
        AssertEquipment (L'T', 6,  2);
        AssertEquipment (L'P', 14, 4);
        AssertEquipment (L'B', 14, 2);
        AssertEquipment (L'L', 14, 1);
        AssertEquipment (L'I', 2,  2);
        AssertEquipment (L'D', 2,  1);
        AssertEquipment (L'A', 1,  1);
        AssertEquipment (L'R', 10, 6);
    }


    TEST_METHOD (Ultima3CountsTheEquippedItem)
    {
        Assert::IsTrue   (UltimaRules::IsEquippedCounted (Game::Ultima3));
        Assert::AreEqual (std::wstring (L"Bow"),     UltimaRules::GetWeaponName (Game::Ultima3, 5));
        Assert::AreEqual (std::wstring (L"Leather"), UltimaRules::GetArmorName  (Game::Ultima3, 2));
    }


    TEST_METHOD (AnUnknownRaceOrClassHasNoLimit)
    {
        Assert::IsFalse (UltimaRules::GetMostAttribute (Game::Ultima3, L'X', UltimaRules::kStrength).has_value());
        Assert::IsFalse (UltimaRules::GetMostAttribute (Game::Ultima3, L'H', 4).has_value());
        Assert::IsFalse (UltimaRules::GetMostMagic     (Game::Ultima3, L'X', 35, 21).has_value());
        Assert::IsTrue  (UltimaRules::CanUseWeapon     (Game::Ultima3, L'X', 14));
        Assert::IsTrue  (UltimaRules::CanUseArmor      (Game::Ultima3, L'X', 6));
    }


    TEST_METHOD (Ultima4sLevelsDoubleTheExperience)
    {
        const std::vector<std::pair<int64_t, int>>  levels = { { 0,    1 }, { 99,   1 }, { 100,  2 }, { 199,  2 }, { 200,  3 }, { 399,  3 }, { 400,  4 }, { 800,  5 },
                                                               { 1599, 5 }, { 1600, 6 }, { 3199, 6 }, { 3200, 7 }, { 6399, 7 }, { 6400, 8 }, { 9999, 8 } };



        for (auto [experience, level] : levels)
        {
            Assert::AreEqual (level, *UltimaRules::GetLevel (Game::Ultima4, experience));
        }
    }


    TEST_METHOD (Ultima4sMagicPointsHaveALimitForEachClass)
    {
        const std::vector<std::pair<wchar_t, int>>  most = { { L'M', 62 }, { L'B', 31 }, { L'F', 0 }, { L'D', 46 }, { L'T', 15 }, { L'P', 31 }, { L'R', 31 }, { L'S', 0 } };



        for (auto [characterClass, points] : most)
        {
            Assert::AreEqual (points,      *UltimaRules::GetMostMagic (Game::Ultima4, characterClass, 31, 0));
            Assert::AreEqual (points != 0, UltimaRules::HasMagic (Game::Ultima4, characterClass));
        }

        Assert::AreEqual (99, *UltimaRules::GetMostMagic     (Game::Ultima4, L'M', 50, 0));
        Assert::AreEqual (50, *UltimaRules::GetMostAttribute (Game::Ultima4, 0, UltimaRules::kStrength));
    }

    //  The classes that can use each item, by their letters.


    TEST_METHOD (Ultima4sEquipmentHasAListOfClasses)
    {
        const std::vector<std::wstring>  weapons = { L"MBFDTPRS", L"MBFDTPRS", L"MBFDTPRS", L"MBFDTPRS", L"BFDTPRS", L"BFTPRS", L"BFTPRS", L"BFDTPR",
                                                     L"BFDTPR",   L"MBFDTPRS", L"FTP",      L"TP",       L"FTPR",    L"BDTPR",  L"MBD",    L"MBFDTPRS" };
        const std::vector<std::wstring>  armor   = { L"MBFDTPRS", L"MBFDTPRS", L"BFDTPRS",  L"FTP",      L"FTP",     L"FP",     L"P",      L"MBFDTPRS" };



        for (wchar_t characterClass : std::wstring (L"MBFDTPRS"))
        {
            for (int item = 0; item < (int) weapons.size(); item++)
            {
                Assert::AreEqual (weapons[(size_t) item].contains (characterClass), UltimaRules::CanUseWeapon (Game::Ultima4, characterClass, item));
            }

            for (int item = 0; item < (int) armor.size(); item++)
            {
                Assert::AreEqual (armor[(size_t) item].contains (characterClass), UltimaRules::CanUseArmor (Game::Ultima4, characterClass, item));
            }
        }

        Assert::IsTrue  (UltimaRules::CanUseWeapon      (Game::Ultima4, L'M', 16), L"a weapon the game doesn't have");
        Assert::IsFalse (UltimaRules::IsEquippedCounted (Game::Ultima4));
    }


    TEST_METHOD (Ultima4sClassesHaveALetterEach)
    {
        Assert::AreEqual (L'M', UltimaRules::GetUltima4Class (0));
        Assert::AreEqual (L'S', UltimaRules::GetUltima4Class (7));
        Assert::IsTrue   (UltimaRules::GetUltima4Class (8)  == 0);
        Assert::IsTrue   (UltimaRules::GetUltima4Class (-1) == 0);
    }


    TEST_METHOD (Ultima1sLevelIsTheThousandsOfTheExperiencePlus1)
    {
        Assert::AreEqual (1,  *UltimaRules::GetLevel (Game::Ultima1, 999));
        Assert::AreEqual (2,  *UltimaRules::GetLevel (Game::Ultima1, 1000));
        Assert::AreEqual (10, *UltimaRules::GetLevel (Game::Ultima1, 9999));
    }


    TEST_METHOD (Ultima1CountsTheEquippedItemAndHasNoClassLimits)
    {
        Assert::IsTrue   (UltimaRules::IsEquippedCounted (Game::Ultima1));
        Assert::IsTrue   (UltimaRules::CanUseWeapon      (Game::Ultima1, L'W', 14));
        Assert::IsTrue   (UltimaRules::CanUseArmor       (Game::Ultima1, L'W', 5));
        Assert::AreEqual (std::wstring (L"Phazor"),     UltimaRules::GetWeaponName (Game::Ultima1, 14));
        Assert::AreEqual (std::wstring (L"Plate mail"), UltimaRules::GetArmorName  (Game::Ultima1, 3));
        Assert::AreEqual (std::wstring (L"Prayer"),     UltimaRules::GetSpellName  (Game::Ultima1, 0));
        Assert::IsTrue   (UltimaRules::GetSpellName (Game::Ultima3, 0).empty());
    }


    TEST_METHOD (Ultima1981sLevelIsTheThousandsOfTheTimePlus1)
    {
        Assert::AreEqual (1, *UltimaRules::GetLevel (Game::Ultima1981, 999));
        Assert::AreEqual (6, *UltimaRules::GetLevel (Game::Ultima1981, 5000));
    }


    TEST_METHOD (Ultima1981CountsTheEquippedItemAndHasNoClassLimits)
    {
        Assert::IsTrue   (UltimaRules::IsEquippedCounted (Game::Ultima1981));
        Assert::IsTrue   (UltimaRules::CanUseWeapon      (Game::Ultima1981, L'W', 14));
        Assert::AreEqual (std::wstring (L"Phazor"),     UltimaRules::GetWeaponName (Game::Ultima1981, 14));
        Assert::AreEqual (std::wstring (L"Plate mail"), UltimaRules::GetArmorName  (Game::Ultima1981, 3));
        Assert::AreEqual (std::wstring (L"Prayer"),     UltimaRules::GetSpellName  (Game::Ultima1981, 0));
    }


    TEST_METHOD (Ultima2sLevelIsTheHundredsOfTheExperience)
    {
        Assert::AreEqual (0,  *UltimaRules::GetLevel (Game::Ultima2, 99));
        Assert::AreEqual (45, *UltimaRules::GetLevel (Game::Ultima2, 4567));
        Assert::AreEqual (99, *UltimaRules::GetLevel (Game::Ultima2, 9999));
    }


    TEST_METHOD (Ultima2ComparesAnItemWithTheByteOfTheAttribute)
    {
        Assert::IsTrue  (UltimaRules::HasAttributeFor (Game::Ultima2, 0, 0));
        Assert::IsTrue  (UltimaRules::HasAttributeFor (Game::Ultima2, 3, 19));
        Assert::IsFalse (UltimaRules::HasAttributeFor (Game::Ultima2, 3, 18));
        Assert::IsFalse (UltimaRules::HasAttributeFor (Game::Ultima2, 9, 48));
        Assert::IsTrue  (UltimaRules::HasAttributeFor (Game::Ultima2, 9, 49));
        Assert::IsTrue  (UltimaRules::HasAttributeFor (Game::Ultima1, 9, 1));
    }


    TEST_METHOD (Ultima2CountsTheEquippedItemAndHasNoClassLimits)
    {
        Assert::IsTrue   (UltimaRules::IsEquippedCounted (Game::Ultima2));
        Assert::IsTrue   (UltimaRules::CanUseWeapon      (Game::Ultima2, L'W', 9));
        Assert::AreEqual (std::wstring (L"Quick sword"), UltimaRules::GetWeaponName (Game::Ultima2, 9));
        Assert::AreEqual (std::wstring (L"Power"),       UltimaRules::GetArmorName  (Game::Ultima2, 6));
        Assert::AreEqual (std::wstring (L"Passwall"),    UltimaRules::GetSpellName  (Game::Ultima2, 4));
    }


    TEST_METHOD (Ultima5sRulesHaveNoClassLimitForEquipment)
    {
        const std::vector<std::pair<wchar_t, int>>  most = { { L'A', 25 }, { L'M', 25 }, { L'B', 12 }, { L'F', 0 }, { L'D', 0 }, { L'T', 0 }, { L'P', 0 }, { L'R', 0 }, { L'S', 0 } };



        for (auto [characterClass, points] : most)
        {
            Assert::AreEqual (points,      *UltimaRules::GetMostMagic (Game::Ultima5, characterClass, 25, 0));
            Assert::AreEqual (points != 0, UltimaRules::HasMagic (Game::Ultima5, characterClass));
        }

        Assert::IsFalse  (UltimaRules::GetMostMagic (Game::Ultima5, L'X', 25, 0).has_value());
        Assert::AreEqual (6,  *UltimaRules::GetLevel (Game::Ultima5, 1600));
        Assert::AreEqual (8,  *UltimaRules::GetLevel (Game::Ultima5, 9999));
        Assert::AreEqual (30, *UltimaRules::GetMostAttribute (Game::Ultima5, 0, UltimaRules::kStrength));
        Assert::IsTrue   (UltimaRules::CanUseWeapon      (Game::Ultima5, L'M', 14));
        Assert::IsTrue   (UltimaRules::CanUseArmor       (Game::Ultima5, L'M', 6));
        Assert::IsFalse  (UltimaRules::IsEquippedCounted (Game::Ultima5));
    }
};
