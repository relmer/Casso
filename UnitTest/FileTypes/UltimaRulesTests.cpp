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
        Assert::IsTrue  (UltimaRules::HasMagic (Game::Ultima4, L'F'));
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


    TEST_METHOD (AGameWithNoConfirmedRuleHasNoLimit)
    {
        constexpr Game  kGames[] = { Game::Ultima1981, Game::Ultima1, Game::Ultima2, Game::Ultima4, Game::Ultima5 };

        for (Game game : kGames)
        {
            Assert::IsFalse (UltimaRules::GetLevel          (game, 1000).has_value());
            Assert::IsFalse (UltimaRules::GetMostAttribute  (game, L'H', UltimaRules::kStrength).has_value());
            Assert::IsFalse (UltimaRules::GetMostMagic      (game, L'F', 35, 21).has_value());
            Assert::IsTrue  (UltimaRules::CanUseWeapon      (game, L'W', 14));
            Assert::IsTrue  (UltimaRules::CanUseArmor       (game, L'W', 6));
            Assert::IsFalse (UltimaRules::IsEquippedCounted (game));
        }
    }
};
