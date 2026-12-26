#include "Pch.h"
#include "CassoExplorer/Model/UltimaCharacterText.h"
#include "Machines/Apple2/Common/UltimaGameTables.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterTextTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UltimaCharacterTextTests)
{
public:

    TEST_METHOD (TheIdentityLineLeavesOutAnEmptyPart)
    {
        Assert::AreEqual (std::wstring (L"Elf paladin, male"), UltimaCharacterText::GetIdentityLine (L"Elf", L"paladin", L"male"));
        Assert::AreEqual (std::wstring (L"Mage, female"),      UltimaCharacterText::GetIdentityLine (L"",    L"mage",    L"female"));
        Assert::AreEqual (std::wstring (L"Elf, male"),         UltimaCharacterText::GetIdentityLine (L"Elf", L"",        L"male"));
        Assert::AreEqual (std::wstring (L"Elf paladin"),       UltimaCharacterText::GetIdentityLine (L"Elf", L"paladin", L""));
        Assert::AreEqual (std::wstring(),                      UltimaCharacterText::GetIdentityLine (L"",    L"",        L""));
    }


    TEST_METHOD (AListRowHasTheClassAndTheLevel)
    {
        size_t  mutedAt = 0;

        Assert::AreEqual (std::wstring (L"ROB  Paladin 3"), UltimaCharacterText::GetListRow (L"ROB", L"paladin", 3, mutedAt));
        Assert::AreEqual ((size_t) 5, mutedAt);
        Assert::AreEqual (std::wstring (L"ROB  Paladin"),   UltimaCharacterText::GetListRow (L"ROB", L"paladin", std::nullopt, mutedAt));
    }


    TEST_METHOD (Ultima3sItemsAreInThreeGroups)
    {
        UltimaGameTables                             tables;
        std::vector<UltimaCharacterText::ItemGroup>  groups = UltimaCharacterText::GetItemGroups (tables.GetFields (UltimaSavedGame::Game::Ultima3));

        Assert::AreEqual ((size_t) 3, groups.size());
        Assert::AreEqual (std::wstring (L"Weapons"), groups[0].heading);
        Assert::AreEqual (std::wstring (L"Armor"),   groups[1].heading);
        Assert::AreEqual (std::wstring (L"Items"),   groups[2].heading);
        Assert::AreEqual ((size_t) 15, groups[0].fields.size());
        Assert::AreEqual ((size_t) 7,  groups[1].fields.size());
        Assert::AreEqual (L"Torches",  groups[2].fields[0].label);
    }


    TEST_METHOD (AMessageForSeveralFieldsIsThereOnce)
    {
        Assert::AreEqual (std::wstring (L"one\ntwo"), UltimaCharacterText::JoinLines ({ L"one", L"", L"two", L"one" }));
        Assert::AreEqual (std::wstring(),            UltimaCharacterText::JoinLines ({}));
    }
};
