#include "Pch.h"
#include "../EhmTestHelper.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/Ultima3Save.h"
#include "Machines/Apple2/Common/Ultima4Save.h"
#include "Machines/Apple2/Common/Ultima5Save.h"
#include "Machines/Apple2/Common/UltimaParty.h"
#include "Ultima3DiskBuilder.h"
#include "Ultima4DiskBuilder.h"
#include "Ultima5DiskBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPartyTests
//
//  Who is in the party after characters join and leave. The Ultima III disk
//  has ROB and MANDI, of roster slots 3 and 1, in the party, and LOKIL in
//  slot 2.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UltimaPartyTests)
{
public:

    using Game = UltimaSavedGame::Game;


    static UltimaSavedGame Open (const std::vector<Byte> & disk)
    {
        UltimaSavedGame  save;



        AssertSucceeded (save.Open (disk));

        return save;
    }


    //  The saved game with the members in `slots`, and any edits already in
    //  `sectors`.
    static UltimaSavedGame Change (const UltimaSavedGame & save, std::vector<int> slots, std::vector<Byte> sectors)
    {
        AssertSucceeded (UltimaParty::SetMembers (save, slots, sectors));

        return Open (sectors);
    }


    static UltimaSavedGame Change (const std::vector<Byte> & disk, std::vector<int> slots)
    {
        return Change (Open (disk), std::move (slots), disk);
    }


    //  The members' names in party order.
    static std::wstring GetNames (const UltimaSavedGame & save)
    {
        std::wstring  names;



        for (size_t member : save.GetMembers())
        {
            names += save.GetCharacters()[member].name + L" ";
        }

        return names;
    }


    static std::vector<Byte> GetRecord (const std::vector<Byte> & sectors, size_t at)
    {
        return std::vector<Byte> (sectors.begin() + (ptrdiff_t) at, sectors.begin() + (ptrdiff_t) (at + Ultima3DiskBuilder::kRecord));
    }


    static std::vector<Byte> MakeUltima4Disk (Byte partySize)
    {
        std::vector<Byte>  roster = Ultima4DiskBuilder::MakeRoster();
        const char       * names[] = { "IOLO", "GEOFFREY", "JAANA", "JULIA", "DUPRE", "SHAMINO" };



        for (size_t i = 0; i < std::size (names); i++)
        {
            Ultima4DiskBuilder::PutCharacter (roster, (i + 2) * Ultima4DiskBuilder::kRecord, names[i], false, (Byte) (i + 2));
        }

        return Ultima4DiskBuilder::MakeDisk (roster, partySize);
    }


    //  Sixteen characters, with the first `members` in the party.
    static std::vector<Byte> MakeUltima5Roster (int members)
    {
        std::vector<Byte>  roster  = Ultima5DiskBuilder::MakeRoster();
        const char       * names[] = { "Casso", "Shamino", "Iolo", "Mariah", "Geoffrey", "Jaana", "Julia", "Dupre", "Katrina", "Sentri", "Gwenno", "Johne", "Gorn", "Maxwell", "Toshi", "Saduj" };



        for (int i = 0; i < (int) std::size (names); i++)
        {
            Ultima5DiskBuilder::PutCharacter (roster, i, names[i], i < members, false, 'F');
            roster[Ultima5Save::kEquipmentAt + (size_t) i * Ultima5Save::kSlots] = (Byte) (i + 1);
        }

        return roster;
    }


    static std::vector<Byte> GetUltima5Roster (const UltimaSavedGame & save)
    {
        std::vector<size_t>  roster;
        std::vector<size_t>  party;



        Assert::IsTrue (Ultima5Save::TryFindFiles (save.GetSectors(), roster, party));

        return UltimaSavedGame::ReadBytes (save.GetSectors(), roster);
    }


    TEST_METHOD (TheSameMembersChangeNoByte)
    {
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();
        std::vector<Byte>  sectors = disk;

        AssertSucceeded (UltimaParty::SetMembers (Open (disk), std::vector<int> { 2, 0 }, sectors));

        Assert::IsTrue (disk == sectors);
    }


    TEST_METHOD (AnUltima3MemberIsAddedInBothPlaces)
    {
        using Disk = Ultima3DiskBuilder;

        std::vector<Byte>  disk   = Disk::MakeDisk();
        UltimaSavedGame    save   = Change (disk, { 2, 0, 1 });
        std::vector<Byte>  lokil  = GetRecord (disk, Disk::kRosterAt + Disk::kRecord);
        std::vector<Byte>  bytes  = save.GetSectors();

        lokil[Ultima3Save::kInPartyAt] = Ultima3Save::kInParty;

        Assert::AreEqual (std::wstring (L"ROB MANDI LOKIL "), GetNames (save));
        Assert::IsTrue   (lokil == GetRecord (bytes, Disk::kMembersAt + 2 * Disk::kRecord));
        Assert::IsTrue   (lokil == GetRecord (bytes, Disk::kRosterAt + Disk::kRecord));
        Assert::AreEqual ((Byte) 3, bytes[Disk::kPartyAt + 1]);
        Assert::AreEqual ((Byte) 2, bytes[Disk::kPartyAt + 8]);
    }


    TEST_METHOD (AnUltima3MemberWhoLeavesHasTheMembersCopyOnTheRoster)
    {
        using Disk = Ultima3DiskBuilder;

        constexpr size_t   kGoldAt = 0x24;
        std::vector<Byte>  disk    = Disk::MakeDisk();
        UltimaSavedGame    save    = Open (disk);
        std::vector<Byte>  edited  = disk;
        std::vector<Byte>  empty (Disk::kRecord, 0);
        std::vector<Byte>  bytes;

        edited[Disk::kMembersAt + kGoldAt]                 = 0x77;
        edited[Disk::kMembersAt + Ultima3Save::kInPartyAt] = Ultima3Save::kInParty;

        save  = Change (save, { 0 }, edited);
        bytes = save.GetSectors();

        Assert::AreEqual (std::wstring (L"MANDI "), GetNames (save));
        Assert::AreEqual ((Byte) 0x77, bytes[Disk::kRosterAt + 2 * Disk::kRecord + kGoldAt]);
        Assert::AreEqual ((Byte) 0,    bytes[Disk::kRosterAt + 2 * Disk::kRecord + Ultima3Save::kInPartyAt]);
        Assert::IsTrue   (empty == GetRecord (bytes, Disk::kMembersAt + Disk::kRecord));
        Assert::AreEqual ((Byte) 1, bytes[Disk::kPartyAt + 1]);
        Assert::AreEqual ((Byte) 1, bytes[Disk::kPartyAt + 6]);
        Assert::AreEqual ((Byte) 0, bytes[Disk::kPartyAt + 7]);
    }


    TEST_METHOD (TheLaterUltima3LayoutHasItsMembersChanged)
    {
        UltimaSavedGame  save = Change (Ultima3DiskBuilder::MakeLaterDisk(), { 1, 2 });

        Assert::AreEqual (std::wstring (L"LOKIL ROB "), GetNames (save));
    }


    TEST_METHOD (AnUltima4CompanionIsSwappedIntoTheParty)
    {
        UltimaSavedGame  save = Change (MakeUltima4Disk (2), { 0, 1, 4 });

        Assert::AreEqual (std::wstring (L"JAMES MARIAH JAANA "), GetNames (save));
        Assert::AreEqual (std::wstring (L"GEOFFREY"),            save.GetCharacters()[3].name);
        Assert::AreEqual (std::wstring (L"IOLO"),                save.GetCharacters()[4].name);
        Assert::AreEqual ((size_t) 8, save.GetCharacters().size());
    }


    TEST_METHOD (AnUltima4CompanionWhoLeavesIsAfterTheMembers)
    {
        UltimaSavedGame  save = Change (MakeUltima4Disk (4), { 0, 2, 3 });

        Assert::AreEqual (std::wstring (L"JAMES IOLO GEOFFREY "), GetNames (save));
        Assert::AreEqual (std::wstring (L"MARIAH"),               save.GetCharacters()[3].name);
        Assert::IsFalse  (save.GetCharacters()[3].isInParty);
    }


    TEST_METHOD (AnUltima5CharacterMovesWithTheEquipment)
    {
        UltimaSavedGame    save   = Change (Ultima5DiskBuilder::MakeDisk (MakeUltima5Roster (2)), { 0, 1, 4 });
        std::vector<Byte>  roster = GetUltima5Roster (save);

        Assert::AreEqual (std::wstring (L"Casso Shamino Geoffrey "), GetNames (save));
        Assert::AreEqual (std::wstring (L"Iolo"),   save.GetCharacters()[3].name);
        Assert::AreEqual (std::wstring (L"Mariah"), save.GetCharacters()[4].name);
        Assert::AreEqual ((Byte) 5, roster[Ultima5Save::kEquipmentAt + 2 * Ultima5Save::kSlots]);
        Assert::AreEqual ((Byte) 3, roster[Ultima5Save::kEquipmentAt + 3 * Ultima5Save::kSlots]);
    }


    TEST_METHOD (AnUltima5CharacterNotMetIsNoLongerInTheTown)
    {
        std::vector<Byte>  roster = GetUltima5Roster (Change (Ultima5DiskBuilder::MakeDisk (MakeUltima5Roster (2)), { 0, 1, 4 }));

        //  Geoffrey is person 12 of place 24.
        for (size_t at = Ultima5Save::kLeftPlaceAt; at < Ultima5Save::kLeftPlaceAt + 0x80; at++)
        {
            Assert::AreEqual ((Byte) (at == Ultima5Save::kLeftPlaceAt + 23 * 4 + 1 ? 0x10 : 0), roster[at]);
        }
    }


    TEST_METHOD (AnUltima5CharacterAtAnInnIsAddedWithNoChangeToATown)
    {
        std::vector<Byte>  before = MakeUltima5Roster (2);
        std::vector<Byte>  roster;

        before[0x80 + 4 * 16] = 9;
        roster                = GetUltima5Roster (Change (Ultima5DiskBuilder::MakeDisk (before), { 0, 1, 4 }));

        Assert::AreEqual ((Byte) 0, roster[0x80 + 2 * 16]);
        Assert::AreEqual ((Byte) 0, roster[Ultima5Save::kLeftPlaceAt + 23 * 4 + 1]);
    }


    TEST_METHOD (AnUltima5MemberWhoLeavesIsLastAtTheInn)
    {
        UltimaSavedGame    save   = Change (Ultima5DiskBuilder::MakeDisk (MakeUltima5Roster (3)), { 0, 2 });
        std::vector<Byte>  roster = GetUltima5Roster (save);

        Assert::AreEqual (std::wstring (L"Casso Iolo "), GetNames (save));
        Assert::AreEqual (std::wstring (L"Mariah"),      save.GetCharacters()[2].name);
        Assert::AreEqual (std::wstring (L"Shamino"),     save.GetCharacters()[15].name);
        Assert::AreEqual ((Byte) 2, roster[0x80 + 15 * 16]);
        Assert::AreEqual ((Byte) 1, roster[0x80 + 15 * 16 + 15]);
        Assert::AreEqual ((Byte) 2, roster[Ultima5Save::kEquipmentAt + 15 * Ultima5Save::kSlots]);
    }


    TEST_METHOD (AnUltima5RosterWithNoPlaceForAByteIsNotChanged)
    {
        std::vector<Byte>    disk       = Ultima5DiskBuilder::MakeDisk (MakeUltima5Roster (2));
        std::vector<size_t>  roster;
        std::vector<size_t>  party;
        std::vector<Byte>    sectors;
        UltimaSavedGame      save;
        HRESULT              hr         = S_OK;
        int                  data[2]    = {};
        int                  indexBlock = 0;
        auto                 at         = [&disk] (int block, size_t offset) { return ProDosSkeleton::GetBlockByteOffset (disk.size(), block, offset); };

        Assert::IsTrue (Open (disk).CanChangeMembers());
        Assert::IsTrue (Ultima5Save::TryFindFiles (disk, roster, party));

        for (int block = 0; block < ProDosSkeleton::kTotalBlocks; block++)
        {
            data[0] = at (block, 0) == roster[0]                              ? block : data[0];
            data[1] = at (block, 0) == roster[ProDosSkeleton::kBlockByteSize] ? block : data[1];
        }

        for (int block = 0; block < ProDosSkeleton::kTotalBlocks; block++)
        {
            bool  isIndex = disk[at (block, 0)] == (Byte) data[0] && disk[at (block, 256)] == (Byte) (data[0] >> 8)
                            && disk[at (block, 1)] == (Byte) data[1] && disk[at (block, 257)] == (Byte) (data[1] >> 8);

            indexBlock = isIndex ? block : indexBlock;
        }

        //  A block that isn't stored, which ProDOS reads as zeros.
        Assert::AreNotEqual (0, indexBlock);
        disk[at (indexBlock, 1)]   = 0;
        disk[at (indexBlock, 257)] = 0;

        save    = Open (disk);
        sectors = disk;
        hr      = UltimaParty::SetMembers (save, std::vector<int> { 0, 1, 4 }, sectors);
        Assert::IsFalse (save.CanChangeMembers());
        Assert::IsTrue  (FAILED (hr));
        Assert::IsTrue  (sectors == disk);
    }


    TEST_METHOD (EachGameHasASafePlace)
    {
        for (Game game : { Game::Ultima1981, Game::Ultima1, Game::Ultima2, Game::Ultima3, Game::Ultima4, Game::Ultima5 })
        {
            Assert::IsFalse (UltimaParty::GetSafePlace (game).empty());
        }
    }
};
