#include "Pch.h"
#include "CassoExplorer/Model/UltimaCharacterText.h"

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
        Assert::AreEqual (std::wstring (L"Dwarf thief"),       UltimaCharacterText::GetIdentityLine (L"Dwarf", L"Thief", L""));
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


    TEST_METHOD (AMessageForSeveralFieldsIsThereOnce)
    {
        Assert::AreEqual (std::wstring (L"one\ntwo"), UltimaCharacterText::JoinLines ({ L"one", L"", L"two", L"one" }));
        Assert::AreEqual (std::wstring(),            UltimaCharacterText::JoinLines ({}));
    }


    TEST_METHOD (ThePartysRowHasItsMembers)
    {
        size_t  mutedAt = 0;



        Assert::AreEqual (std::wstring (L"Party  4 members"), UltimaCharacterText::GetPartyRow (4, mutedAt));
        Assert::AreEqual ((size_t) 7, mutedAt);
        Assert::AreEqual (std::wstring (L"Party  1 member"),  UltimaCharacterText::GetPartyRow (1, mutedAt));
    }


    TEST_METHOD (AnAttributeHasItsChange)
    {
        Assert::AreEqual (std::wstring (L"Strength 24 (+3)"), UltimaCharacterText::GetAttributeChangeText (L"Strength", 24, 3));
        Assert::AreEqual (std::wstring (L"Strength 24"),      UltimaCharacterText::GetAttributeChangeText (L"Strength", 24, 0));
    }
};
