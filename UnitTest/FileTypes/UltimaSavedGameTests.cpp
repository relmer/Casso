#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../Inspector/RepairFixtures.h"
#include "Machines/Apple2/Common/Ultima1981Save.h"
#include "Machines/Apple2/Common/UltimaFields.h"
#include "Machines/Apple2/Common/UltimaSavedGame.h"
#include "Ultima1981DiskBuilder.h"
#include "Ultima1DiskBuilder.h"
#include "Ultima2DiskBuilder.h"
#include "Ultima3DiskBuilder.h"
#include "Ultima4DiskBuilder.h"
#include "Ultima5DiskBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaSavedGameTests
//
//  A disk of each game, built in memory.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UltimaSavedGameTests)
{
public:

    using Game      = UltimaSavedGame::Game;
    using Character = UltimaSavedGame::Character;

    static constexpr size_t  kSectorBytes = 256;


    static UltimaSavedGame Open (const std::vector<Byte> & disk, Game game)
    {
        UltimaSavedGame  save;

        AssertSucceeded (save.Open (disk));
        Assert::IsTrue  (save.GetGame()    == game);
        Assert::IsTrue  (save.GetSectors() == disk);

        return save;
    }


    static void AssertCannotOpen (const std::vector<Byte> & disk)
    {
        UltimaSavedGame  save;

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), save.Open (disk));
        Assert::IsTrue   (save.GetCharacters().empty());
        Assert::IsTrue   (save.GetSectors().empty());
    }


    static void AssertCharacter (const Character & character, const wchar_t * name, int slot, bool isInParty)
    {
        Assert::AreEqual (std::wstring (name), character.name);
        Assert::AreEqual (slot, character.slot);
        Assert::AreEqual (isInParty, character.isInParty);
    }


    //  The places are `count` bytes in a row, from `at`.
    static void AssertRun (const std::vector<size_t> & places, size_t at, size_t count)
    {
        Assert::AreEqual (count, places.size());

        for (size_t i = 0; i < count; i++)
        {
            Assert::AreEqual (at + i, places[i]);
        }
    }


    static Byte GetByte (const std::vector<Byte> & disk, const std::vector<size_t> & places, size_t at)
    {
        return disk[places[at]];
    }


    static double GetNumber (const std::vector<Byte> & disk, const Character & character, size_t at)
    {
        return Ultima1981Save::ReadFloat (UltimaSavedGame::ReadBytes (disk, character.places), at);
    }


    TEST_METHOD (Ultima1981HasOneCharacter)
    {
        std::vector<Byte>  disk = Ultima1981DiskBuilder::MakeDisk();
        UltimaSavedGame    save = Open (disk, Game::Ultima1981);

        Assert::IsFalse  (save.HasParty());
        Assert::AreEqual ((size_t) 1, save.GetCharacters().size());
        Assert::IsTrue   (save.GetMembers().empty());
        Assert::IsTrue   (save.GetPartyPlaces().empty());
        AssertCharacter  (save.GetCharacters()[0], L"CASSO", 0, false);

        Assert::AreEqual (Ultima1981Save::kRecordBytes, save.GetCharacters()[0].places.size());
        Assert::AreEqual (100.0, GetNumber (disk, save.GetCharacters()[0], 0));
        Assert::AreEqual (96.5,  GetNumber (disk, save.GetCharacters()[0], Ultima1981Save::kFoodAt));
    }


    TEST_METHOD (Ultima1HasOneCharacter)
    {
        std::vector<Byte>  vars = Ultima1DiskBuilder::MakeVars();
        std::vector<Byte>  disk = Ultima1DiskBuilder::MakeDisk (vars);
        UltimaSavedGame    save = Open (disk, Game::Ultima1);

        Assert::IsFalse  (save.HasParty());
        Assert::AreEqual ((size_t) 1, save.GetCharacters().size());
        Assert::IsTrue   (save.GetMembers().empty());
        Assert::IsTrue   (save.GetPartyPlaces().empty());
        AssertCharacter  (save.GetCharacters()[0], L"Casso", 0, false);
        Assert::IsTrue   (UltimaSavedGame::ReadBytes (disk, save.GetCharacters()[0].places) == vars);
    }


    TEST_METHOD (Ultima2HasOneCharacter)
    {
        std::vector<Byte>  disk = Ultima2DiskBuilder::MakeDisk();
        UltimaSavedGame    save = Open (disk, Game::Ultima2);

        Assert::IsFalse  (save.HasParty());
        Assert::AreEqual ((size_t) 1, save.GetCharacters().size());
        Assert::IsTrue   (save.GetMembers().empty());
        AssertCharacter  (save.GetCharacters()[0], L"CASSO", 0, false);
        AssertRun        (save.GetCharacters()[0].places, 0x4800, 256);
    }


    TEST_METHOD (Ultima3ListsAMemberOnceWithThePartysValues)
    {
        constexpr size_t   kStrengthAt = 0x12;
        std::vector<Byte>  disk        = Ultima3DiskBuilder::MakeDisk();
        UltimaSavedGame    save;

        //  ROB's record in the party is different from the one on the roster.
        disk[Ultima3DiskBuilder::kMembersAt + kStrengthAt] = 0x44;

        save = Open (disk, Game::Ultima3);

        Assert::IsTrue   (save.HasParty());
        Assert::AreEqual ((size_t) 3, save.GetCharacters().size());
        Assert::IsTrue   (save.GetMembers() == std::vector<size_t> { 0, 1 });
        AssertCharacter  (save.GetCharacters()[0], L"ROB",   2, true);
        AssertCharacter  (save.GetCharacters()[1], L"MANDI", 0, true);
        AssertCharacter  (save.GetCharacters()[2], L"LOKIL", 1, false);
        AssertRun        (save.GetCharacters()[0].places, 0x3600, 64);
        AssertRun        (save.GetCharacters()[1].places, 0x3640, 64);
        AssertRun        (save.GetCharacters()[2].places, 0x3740, 64);
        AssertRun        (save.GetPartyPlaces(),          0x3500, 16);
        Assert::AreEqual ((Byte) 0x44, GetByte (disk, save.GetCharacters()[0].places, kStrengthAt));
    }


    TEST_METHOD (Ultima3sOtherReleaseHasEachPlaceOneSectorLater)
    {
        UltimaSavedGame  save = Open (Ultima3DiskBuilder::MakeLaterDisk(), Game::Ultima3);

        Assert::AreEqual ((size_t) 3, save.GetCharacters().size());
        Assert::IsTrue   (save.GetMembers() == std::vector<size_t> { 0, 1 });
        AssertCharacter  (save.GetCharacters()[0], L"ROB",   2, true);
        AssertCharacter  (save.GetCharacters()[2], L"LOKIL", 1, false);
        AssertRun        (save.GetCharacters()[0].places, 0x3700, 64);
        AssertRun        (save.GetCharacters()[2].places, 0x3840, 64);
        AssertRun        (save.GetPartyPlaces(),          0x3600, 16);
    }


    TEST_METHOD (Ultima3SectorsOfZerosHaveNoCharacter)
    {
        std::vector<Byte>  disk = Ultima3DiskBuilder::MakeDisk();
        std::vector<Byte>  noParty;
        std::vector<Byte>  noMembers;
        std::vector<Byte>  noRoster;

        noParty   = disk;
        noMembers = disk;
        noRoster  = disk;
        std::fill_n (noParty.begin()   + Ultima3DiskBuilder::kPartyAt,   kSectorBytes, (Byte) 0);
        std::fill_n (noMembers.begin() + Ultima3DiskBuilder::kMembersAt, kSectorBytes, (Byte) 0);
        std::fill_n (noRoster.begin()  + Ultima3DiskBuilder::kRosterAt,  kSectorBytes, (Byte) 0);

        AssertCannotOpen (noParty);
        AssertCannotOpen (noMembers);
        Assert::AreEqual ((size_t) 2, Open (noRoster, Game::Ultima3).GetCharacters().size(), L"the members, and none from the roster");
    }


    TEST_METHOD (Ultima4sFirstCharactersAreTheParty)
    {
        std::vector<Byte>  roster = Ultima4DiskBuilder::MakeRoster();
        std::vector<Byte>  disk;
        std::vector<Byte>  party;
        UltimaSavedGame    save;

        //  Slot 2 is empty.
        Ultima4DiskBuilder::PutCharacter (roster, 3 * Ultima4DiskBuilder::kRecord, "IOLO", false, 1);

        disk = Ultima4DiskBuilder::MakeDisk (roster, 2);
        save = Open (disk, Game::Ultima4);

        Assert::IsTrue   (save.HasParty());
        Assert::AreEqual ((size_t) 3, save.GetCharacters().size());
        Assert::IsTrue   (save.GetMembers() == std::vector<size_t> { 0, 1 });
        AssertCharacter  (save.GetCharacters()[0], L"JAMES",  0, true);
        AssertCharacter  (save.GetCharacters()[1], L"MARIAH", 1, true);
        AssertCharacter  (save.GetCharacters()[2], L"IOLO",   3, false);

        for (const Character & character : save.GetCharacters())
        {
            std::vector<Byte>  record = UltimaSavedGame::ReadBytes (disk, character.places);

            Assert::AreEqual (Ultima4DiskBuilder::kRecord, record.size());
            Assert::IsTrue   (std::equal (record.begin(), record.end(), roster.begin() + (ptrdiff_t) ((size_t) character.slot * Ultima4DiskBuilder::kRecord)));
        }

        party = UltimaSavedGame::ReadBytes (disk, save.GetPartyPlaces());

        Assert::AreEqual (Ultima4Save::kRosterBytes + Ultima4Save::kPartyBytes, party.size());
        Assert::AreEqual ((Byte) 0x50, party[0x100], L"the first virtue in ROST");
        Assert::AreEqual ((Byte) Ultima4DiskBuilder::kPartyX, party[Ultima4Save::kRosterBytes], L"the column in PRTY");
    }


    TEST_METHOD (AnUltima4PartyOfZerosHasNoMembers)
    {
        std::vector<Byte>  disk = Ultima4DiskBuilder::MakeDisk (Ultima4DiskBuilder::MakeRoster(), 2);
        UltimaSavedGame    save = Open (disk, Game::Ultima4);

        for (size_t i = Ultima4Save::kRosterBytes; i < save.GetPartyPlaces().size(); i++)
        {
            disk[save.GetPartyPlaces()[i]] = 0;
        }

        save = Open (disk, Game::Ultima4);

        Assert::IsTrue   (save.GetMembers().empty());
        Assert::AreEqual ((size_t) 2, save.GetCharacters().size());
        Assert::IsFalse  (save.GetCharacters()[0].isInParty);
        Assert::IsFalse  (save.GetCharacters()[1].isInParty);
    }


    TEST_METHOD (Ultima5ListsThePartyAndTheOthers)
    {
        constexpr size_t   kFoodAt = 0x180;
        std::vector<Byte>  roster  = Ultima5DiskBuilder::MakeRoster();
        std::vector<Byte>  disk;
        std::vector<Byte>  record;
        std::vector<Byte>  party;
        UltimaSavedGame    save;

        Ultima5DiskBuilder::PutCharacter (roster, 5, "SHAMINO", true, false, 'F');

        disk = Ultima5DiskBuilder::MakeDisk (roster);
        save = Open (disk, Game::Ultima5);

        Assert::IsTrue   (save.HasParty());
        Assert::AreEqual ((size_t) 3, save.GetCharacters().size());
        Assert::IsTrue   (save.GetMembers() == std::vector<size_t> { 0, 2 });
        AssertCharacter  (save.GetCharacters()[0], L"CASSO",   0, true);
        AssertCharacter  (save.GetCharacters()[1], L"IOLO",    1, false);
        AssertCharacter  (save.GetCharacters()[2], L"SHAMINO", 5, true);

        Assert::AreEqual (std::wstring (L"Bard"), save.GetCharacters()[1].className);
        Assert::AreEqual (std::wstring (L"male"), save.GetCharacters()[1].sexName);
        Assert::IsTrue   (save.GetCharacters()[1].characterClass == L'B');

        //  The name's 8 bytes, the record's 16, then the equipment's 6.
        record = UltimaSavedGame::ReadBytes (disk, save.GetCharacters()[1].places);

        Assert::AreEqual ((size_t) 30, record.size());
        Assert::IsTrue   (std::equal (record.begin(),      record.begin() + 8,  roster.begin() + 8));
        Assert::IsTrue   (std::equal (record.begin() + 8,  record.begin() + 24, roster.begin() + 0x90));
        Assert::IsTrue   (std::equal (record.begin() + 24, record.end(),        roster.begin() + 0x196));

        party = UltimaSavedGame::ReadBytes (disk, save.GetPartyPlaces());

        Assert::AreEqual (Ultima5Save::kRosterBytes + Ultima5Save::kPartyBytes, party.size());
        Assert::AreEqual ((Byte) 0x02, party[kFoodAt]);
        Assert::AreEqual ((Byte) Ultima5DiskBuilder::kPartyX, party[Ultima5Save::kRosterBytes]);
    }


    //  From slot 8 on, a record is in ROSTER's second sector, and the name is
    //  in the first.
    TEST_METHOD (AnUltima5RecordOfZerosIsNotACharacter)
    {
        std::vector<Byte>  roster = Ultima5DiskBuilder::MakeRoster();

        Ultima5DiskBuilder::PutCharacter (roster, 9, "GWENNO", false, true, 'B');
        std::fill_n (roster.begin() + kSectorBytes, kSectorBytes, (Byte) 0);

        Assert::AreEqual ((size_t) 2, Open (Ultima5DiskBuilder::MakeDisk (roster), Game::Ultima5).GetCharacters().size());
    }


    TEST_METHOD (ADiskWithNoUltimaSaveCannotBeOpened)
    {
        AssertCannotOpen (std::vector<Byte>());
        AssertCannotOpen (std::vector<Byte> (Ultima2Save::kImageBytes, 0));
        AssertCannotOpen (RepairFixtures::MakeDos33());
        AssertCannotOpen (RepairFixtures::MakeProDos());
    }


    TEST_METHOD (AFailedOpenClearsTheEarlierSave)
    {
        UltimaSavedGame  save = Open (Ultima3DiskBuilder::MakeDisk(), Game::Ultima3);
        HRESULT          hr   = save.Open (RepairFixtures::MakeDos33());

        Assert::IsTrue (FAILED (hr));
        Assert::IsTrue (save.GetCharacters().empty());
        Assert::IsTrue (save.GetMembers().empty());
        Assert::IsTrue (save.GetPartyPlaces().empty());
        Assert::IsTrue (save.GetSectors().empty());
    }


    TEST_METHOD (AByteWithNoPlaceIsReadAsZero)
    {
        std::vector<Byte>    sectors = { 0x11, 0x22, 0x33 };
        std::vector<size_t>  places  = { 2, UltimaFields::kNoPlace, 0 };

        Assert::IsTrue (UltimaSavedGame::ReadBytes (sectors, places) == std::vector<Byte> { 0x33, 0x00, 0x11 });
    }
};
