#include "Pch.h"
#include "../EhmTestHelper.h"
#include "Ultima3DiskBuilder.h"
#include "FileTypes/DiskSaveTable.h"
#include "Machines/Apple2/Common/Ultima3Save.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3SaveTests
//
//  A player disk built here in the layout Ultima III writes: a party of
//  two at column 6, row 13, from roster slots 3 and 1; the two members'
//  characters; a roster with those two and one more; and a map of grass
//  with water along its top row and a town under the party.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Ultima3SaveTests)
{
public:

    using Builder = Ultima3DiskBuilder;


    static std::wstring GetText (const DecodedFile & decoded)
    {
        std::wstring  text;

        for (const Paragraph & paragraph : FlattenRecordTables (decoded.paragraphs))
        {
            for (const Run & run : paragraph.runs)
            {
                text += run.text;
            }

            text += L"\n";
        }

        return text;
    }


    static size_t CountOf (const std::wstring & text, const wchar_t * what)
    {
        size_t  count = 0;

        for (size_t at = text.find (what); at != std::wstring::npos; at = text.find (what, at + 1))
        {
            count++;
        }

        return count;
    }


    TEST_METHOD (APlayerDiskIsFound)
    {
        std::vector<Byte>  disk = Builder::MakeDisk();

        Assert::IsTrue (Ultima3Save::IsFound (disk));
    }


    TEST_METHOD (ADiskWithNoPartyHasItsRoster)
    {
        std::vector<Byte>  disk = Builder::MakeDiskWithNoParty();
        DecodedFile        decoded;
        std::wstring       error;
        std::wstring       text;

        Assert::IsTrue (Ultima3Save::IsFound (disk));
        AssertSucceeded (Ultima3Save::Decode (disk, {}, decoded, error));
        text = GetText (decoded);

        Assert::IsTrue  (text.find (L"No party is formed.\n") != std::wstring::npos);
        Assert::IsTrue  (text.find (L"Roster\n")              != std::wstring::npos);
        Assert::IsTrue  (text.find (L"column")                == std::wstring::npos);
        Assert::IsTrue  (text.find (L"arty\n")                == std::wstring::npos, L"No heading for the party");
        Assert::AreEqual ((size_t) 1, CountOf (text, L"ROB"));
        Assert::AreEqual ((size_t) 1, CountOf (text, L"MANDI"));
        Assert::AreEqual ((size_t) 1, CountOf (text, L"LOKIL"));
    }


    TEST_METHOD (TheOtherReleasesDiskWithNoPartyHasItsLayout)
    {
        std::vector<Byte>    disk   = Builder::MakeLaterDisk();
        size_t               party  = Builder::kPartyAt + Builder::kLaterBy;
        Ultima3Save::Layout  layout;

        disk[party + 1] = 0;
        std::fill_n (disk.begin() + (ptrdiff_t) party + 6,                                4,                    (Byte) 0);
        std::fill_n (disk.begin() + (ptrdiff_t) (Builder::kMembersAt + Builder::kLaterBy), 4 * Builder::kRecord, (Byte) 0);

        Assert::IsTrue   (Ultima3Save::TryFindLayout (disk, layout));
        Assert::AreEqual (party, layout.partyAt);
    }


    TEST_METHOD (ADiskWithNoPartyAndNoRosterIsNotFound)
    {
        std::vector<Byte>  disk = Builder::MakeDiskWithNoParty();

        std::fill_n (disk.begin() + Builder::kRosterAt, 20 * Builder::kRecord, (Byte) 0);

        Assert::IsFalse (Ultima3Save::IsFound (disk));
    }


    TEST_METHOD (ADiskWithNoPartyAndOtherDataInARosterSlotIsNotFound)
    {
        std::vector<Byte>  disk = Builder::MakeDiskWithNoParty();

        disk[Builder::kRosterAt + 7 * Builder::kRecord] = 0x20;

        Assert::IsFalse (Ultima3Save::IsFound (disk));
    }


    TEST_METHOD (ADiskWhoseMapIsNotTerrainIsNotFound)
    {
        std::vector<Byte>  disk = Builder::MakeDisk();

        std::fill (disk.begin() + Builder::kMapAt, disk.begin() + Builder::kMapAt + 64 * 64, (Byte) 0x9D);

        Assert::IsFalse (Ultima3Save::IsFound (disk));
    }


    TEST_METHOD (ADiskOfTheWrongSizeIsNotFound)
    {
        std::vector<Byte>  disk = Builder::MakeDisk();

        disk.resize (disk.size() / 2);

        Assert::IsFalse (Ultima3Save::IsFound (disk));
    }


    TEST_METHOD (ThePartyIsReadWithItsSlotsFromZero)
    {
        std::vector<Byte>    disk = Builder::MakeDisk();
        Ultima3Save::Layout  layout;
        Ultima3Save::Party   party;

        Assert::IsTrue (Ultima3Save::TryFindLayout (disk, layout));
        Assert::IsTrue (Ultima3Save::TryReadParty (disk, layout, party));
        Assert::AreEqual (6,  party.x);
        Assert::AreEqual (13, party.y);
        Assert::AreEqual (2,  party.size);
        Assert::AreEqual ((size_t) 2, party.slots.size());
        Assert::AreEqual (2, party.slots[0]);
        Assert::AreEqual (0, party.slots[1]);
    }


    TEST_METHOD (ACharacterIsReadAsDecimal)
    {
        std::vector<Byte>       disk = Builder::MakeDisk();
        Ultima3Save::Character  character;

        Assert::IsTrue (Ultima3Save::TryReadCharacter (std::span<const Byte> (disk).subspan (Builder::kMembersAt, Builder::kRecord), character));
        Assert::AreEqual (std::wstring (L"ROB"), character.name);
        Assert::AreEqual (20,  character.strength);
        Assert::AreEqual (15,  character.dexterity);
        Assert::AreEqual (123, character.hitPoints);
        Assert::AreEqual (150, character.maxHitPoints);
        Assert::AreEqual (30,  character.experience);
        Assert::AreEqual (35,  character.food);
        Assert::AreEqual (55,  character.gold);
        Assert::AreEqual (L'P', character.characterClass);
    }


    TEST_METHOD (ACharactersInventoryIsRead)
    {
        std::vector<Byte>       disk = Builder::MakeDisk();
        Ultima3Save::Character  character;

        disk[Builder::kMembersAt + 0x0F] = 0x21;
        disk[Builder::kMembersAt + 0x25] = 0x43;
        disk[Builder::kMembersAt + 0x26] = 0x65;
        disk[Builder::kMembersAt + 0x27] = 0x87;

        Assert::IsTrue   (Ultima3Save::TryReadCharacter (std::span<const Byte> (disk).subspan (Builder::kMembersAt, Builder::kRecord), character));
        Assert::AreEqual (21, character.torches);
        Assert::AreEqual (43, character.gems);
        Assert::AreEqual (65, character.keys);
        Assert::AreEqual (87, character.powders);
    }


    TEST_METHOD (ACharactersItemsAreCountedByTheirNumbers)
    {
        std::vector<Byte>       disk = Builder::MakeDisk();
        Ultima3Save::Character  character;

        //  The byte before each group is the number of the equipped item.
        disk[Builder::kMembersAt + 0x29] = 0x10;
        disk[Builder::kMembersAt + 0x2F] = 0x07;
        disk[Builder::kMembersAt + 0x31] = 0x12;
        disk[Builder::kMembersAt + 0x3F] = 0x99;

        Assert::IsTrue   (Ultima3Save::TryReadCharacter (std::span<const Byte> (disk).subspan (Builder::kMembersAt, Builder::kRecord), character));
        Assert::AreEqual (0,  character.armorCounts[0],   L"skin isn't counted");
        Assert::AreEqual (10, character.armorCounts[1]);
        Assert::AreEqual (0,  character.armorCounts[2]);
        Assert::AreEqual (7,  character.armorCounts[7]);
        Assert::AreEqual (0,  character.weaponCounts[0],  L"nor are hands");
        Assert::AreEqual (12, character.weaponCounts[1]);
        Assert::AreEqual (0,  character.weaponCounts[2]);
        Assert::AreEqual (99, character.weaponCounts[15]);
        Assert::AreEqual (2,  character.armor);
        Assert::AreEqual (5,  character.weapon);
    }


    TEST_METHOD (EachCardAndMarkIsABit)
    {
        using Quest = Ultima3Save::Quest;

        constexpr Quest         kQuests[] = { Quest::CardOfLove,  Quest::CardOfSol,  Quest::CardOfMoons, Quest::CardOfDeath,
                                              Quest::MarkOfForce, Quest::MarkOfFire, Quest::MarkOfSnake, Quest::MarkOfKings };
        std::vector<Byte>       disk      = Builder::MakeDisk();
        Ultima3Save::Character  character;

        for (size_t bit = 0; bit < std::size (kQuests); bit++)
        {
            disk[Builder::kMembersAt + 0x0E] = (Byte) (1 << bit);

            Assert::IsTrue (Ultima3Save::TryReadCharacter (std::span<const Byte> (disk).subspan (Builder::kMembersAt, Builder::kRecord), character));

            for (size_t quest = 0; quest < std::size (kQuests); quest++)
            {
                Assert::AreEqual (quest == bit, Ultima3Save::HasQuest (character, kQuests[quest]));
            }
        }
    }


    TEST_METHOD (AnEmptySlotIsNotACharacter)
    {
        std::vector<Byte>       disk = Builder::MakeDisk();
        Ultima3Save::Character  character;

        Assert::IsFalse (Ultima3Save::TryReadCharacter (std::span<const Byte> (disk).subspan (Builder::kRosterAt + 5 * Builder::kRecord, Builder::kRecord), character));
    }


    TEST_METHOD (TheDocumentListsTheMembersAndTheRestOfTheRoster)
    {
        std::vector<Byte>  disk = Builder::MakeDisk();
        DecodedFile        decoded;
        std::wstring       error;
        std::wstring       text;

        AssertSucceeded (Ultima3Save::Decode (disk, {}, decoded, error));
        text = GetText (decoded);

        Assert::IsTrue (decoded.kind == DecodedFile::Kind::Document);
        Assert::IsTrue (decoded.format == FileFormat::UltimaSave);
        Assert::AreEqual ((size_t) 1, CountOf (text, L"ROB"),   L"a member's roster slot isn't listed again");
        Assert::AreEqual ((size_t) 1, CountOf (text, L"MANDI"), L"a member's roster slot isn't listed again");
        Assert::AreEqual ((size_t) 1, CountOf (text, L"LOKIL"));
        Assert::IsTrue (text.find (L"Elf paladin, male") != std::wstring::npos);
    }


    TEST_METHOD (TheMapComesFirstWithThePartyMarked)
    {
        std::vector<Byte>  disk      = Builder::MakeDisk();
        DecodedFile        decoded;
        std::wstring       error;
        size_t             pictureAt = 0;
        int                tile      = 5;
        int                center    = 2;

        AssertSucceeded (Ultima3Save::Decode (disk, {}, decoded, error));

        while (pictureAt < decoded.paragraphs.size() && decoded.paragraphs[pictureAt].picture.empty())
        {
            pictureAt++;
        }

        Assert::IsTrue (pictureAt < decoded.paragraphs.size());
        Assert::IsTrue (pictureAt <= 2, L"the map comes right after the title");

        const Paragraph &  map = decoded.paragraphs[pictureAt];

        Assert::AreEqual (64 * tile, map.width);
        Assert::AreEqual (6 * tile + 2,  map.pingX, L"the ping is the middle of the party's tile");
        Assert::AreEqual (13 * tile + 2, map.pingY);
        Assert::IsTrue   (map.canZoom);
        Assert::IsTrue   (decoded.paragraphs[pictureAt + 1].isLegend, L"the legend follows the map");
        Assert::AreEqual (0xFFFFFFFFu, map.picture[(size_t) (13 * tile + center) * (size_t) map.width + (size_t) (6 * tile + center)], L"the party's tile is white");
        Assert::AreEqual (0xFF5AA046u, map.picture[(size_t) (20 * tile + center) * (size_t) map.width + (size_t) (20 * tile + center)], L"grass is green");
        Assert::AreEqual (0xFF2846A0u, map.picture[(size_t) center * (size_t) map.width + (size_t) center], L"water is blue");
    }


    TEST_METHOD (AnUnreadableSectorsRowsAreStriped)
    {
        std::vector<Byte>  disk       = Builder::MakeDisk();
        bool               lost[560]  = {};
        DecodedFile        decoded;
        std::wstring       error;
        size_t             pictureAt  = 0;
        int                tile       = 5;
        uint32_t           pixel      = 0;

        //  Track 4 sector 0 is the map's rows 12 to 15.
        lost[4 * 16] = true;

        AssertSucceeded (Ultima3Save::Decode (disk, std::span<const bool> (lost), decoded, error));

        while (decoded.paragraphs[pictureAt].picture.empty())
        {
            pictureAt++;
        }

        pixel = decoded.paragraphs[pictureAt].picture[(size_t) (14 * tile) * (size_t) decoded.paragraphs[pictureAt].width + (size_t) (30 * tile)];

        Assert::IsTrue (pixel == 0xFF282828u || pixel == 0xFFC8C8C8u, L"a lost row is striped");
    }


    TEST_METHOD (EachMapTileHasALabelWithItsTerrainAndPlace)
    {
        std::vector<Byte>  disk = Builder::MakeDisk();
        DecodedFile        decoded;
        std::wstring       error;
        size_t             at   = 0;

        AssertSucceeded (Ultima3Save::Decode (disk, {}, decoded, error));

        while (decoded.paragraphs[at].picture.empty())
        {
            at++;
        }

        const Paragraph &  map = decoded.paragraphs[at];

        std::optional<PictureTip>  water = map.GetTipAt (3 * 5 + 2, 2);
        std::optional<PictureTip>  grass = map.GetTipAt (20 * 5 + 2, 30 * 5 + 2);
        std::optional<PictureTip>  party = map.GetTipAt (6 * 5 + 2, 13 * 5 + 2);

        Assert::AreEqual (5, map.tipCell);
        Assert::AreEqual ((size_t) 64 * 64, map.tipKinds.size());
        Assert::IsTrue   (water.has_value() && grass.has_value() && party.has_value());

        if (!water.has_value() || !grass.has_value() || !party.has_value())
        {
            return;
        }

        Assert::AreEqual (std::wstring (L"Column 3, row 0"), water->lines[0].second);
        Assert::AreEqual (std::wstring (L"Water"),           water->lines[1].second);
        Assert::AreEqual (0xFF2846A0u,                       water->lines[1].first, L"the swatch is the color the map draws water in");
        Assert::AreEqual (std::wstring (L"Grass"),           grass->lines[1].second);
        Assert::AreEqual (std::wstring (L"The party"),       party->lines[1].second);
        Assert::AreEqual (std::wstring (L"Town"),            party->lines[2].second, L"and the terrain under the party");
    }


    TEST_METHOD (ThePartyAndRosterAreRecordTables)
    {
        std::vector<Byte>                 disk = Builder::MakeDisk();
        DecodedFile                       decoded;
        std::wstring                      error;
        std::vector<const RecordTable *>  tables;

        AssertSucceeded (Ultima3Save::Decode (disk, {}, decoded, error));

        for (const Paragraph & paragraph : decoded.paragraphs)
        {
            if (paragraph.table != nullptr)
            {
                tables.push_back (paragraph.table.get());
            }
        }

        Assert::AreEqual ((size_t) 2, tables.size(), L"one for the party and one for the rest of the roster");
        Assert::AreEqual ((size_t) 2, tables[0]->records.size());
        Assert::AreEqual ((size_t) 1, tables[1]->records.size());
    }


    TEST_METHOD (TheSaveTableFindsAPlayerDisk)
    {
        std::vector<Byte>             disk  = Builder::MakeDisk();
        const DiskSaveTable::Entry  * entry = DiskSaveTable::Find (disk);
        DecodedFile                   decoded;

        Assert::IsNotNull (entry);
        AssertSucceeded (entry->decode (disk, {}, decoded));
        Assert::IsTrue (decoded.format == FileFormat::UltimaSave);
    }


    TEST_METHOD (ADiskWithNoSaveFailsToDecode)
    {
        std::vector<Byte>  disk (Ultima3Save::kImageBytes, 0);
        DecodedFile        decoded;
        std::wstring       error;

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), Ultima3Save::Decode (disk, {}, decoded, error));
        Assert::IsFalse (error.empty());
    }


    TEST_METHOD (TheLayoutHasThePartyTheMembersAndTheRoster)
    {
        Ultima3Save::Layout  layout;

        Assert::IsTrue   (Ultima3Save::TryFindLayout (Builder::MakeDisk(), layout));
        Assert::AreEqual (Builder::kPartyAt,   layout.partyAt);
        Assert::AreEqual (Builder::kMembersAt, layout.membersAt);
        Assert::AreEqual (Builder::kRosterAt,  layout.rosterAt);
        Assert::AreEqual (Builder::kMapAt,     layout.mapAt);
        Assert::IsFalse  (Ultima3Save::TryFindLayout (std::vector<Byte> (Ultima3Save::kImageBytes, 0), layout));
    }


    TEST_METHOD (TheOtherReleasesLayoutIsOneSectorLater)
    {
        std::vector<Byte>    disk = Builder::MakeLaterDisk();
        Ultima3Save::Layout  layout;

        Assert::IsTrue   (Ultima3Save::IsFound (disk));
        Assert::IsTrue   (Ultima3Save::TryFindLayout (disk, layout));
        Assert::AreEqual (Builder::kPartyAt   + Builder::kLaterBy, layout.partyAt);
        Assert::AreEqual (Builder::kMembersAt + Builder::kLaterBy, layout.membersAt);
        Assert::AreEqual (Builder::kRosterAt  + Builder::kLaterBy, layout.rosterAt);
        Assert::AreEqual (Builder::kMapAt     + Builder::kLaterBy, layout.mapAt);
        Assert::IsNotNull (DiskSaveTable::Find (disk));
    }


    TEST_METHOD (TheOtherReleasesDocumentIsTheSame)
    {
        DecodedFile   first;
        DecodedFile   later;
        std::wstring  error;

        AssertSucceeded (Ultima3Save::Decode (Builder::MakeDisk(),      {}, first, error));
        AssertSucceeded (Ultima3Save::Decode (Builder::MakeLaterDisk(), {}, later, error));

        Assert::IsFalse  (GetText (first).empty());
        Assert::AreEqual (GetText (first), GetText (later));
        Assert::AreEqual (first.paragraphs.size(), later.paragraphs.size());

        for (size_t i = 0; i < first.paragraphs.size(); i++)
        {
            Assert::IsTrue   (first.paragraphs[i].picture == later.paragraphs[i].picture, L"the map is the same");
            Assert::IsTrue   (first.paragraphs[i].tipKinds == later.paragraphs[i].tipKinds);
            Assert::AreEqual (first.paragraphs[i].tips.size(), later.paragraphs[i].tips.size());

            for (size_t tip = 0; tip < first.paragraphs[i].tips.size(); tip++)
            {
                Assert::IsTrue (first.paragraphs[i].tips[tip].lines == later.paragraphs[i].tips[tip].lines, L"and so is each tile's tip");
            }
        }
    }


    TEST_METHOD (TheOtherReleasesUnreadableSectorIsStripedInItsRows)
    {
        std::vector<Byte>  disk      = Builder::MakeLaterDisk();
        bool               lost[560] = {};
        DecodedFile        decoded;
        std::wstring       error;
        size_t             pictureAt = 0;
        int                tile      = 5;
        uint32_t           striped   = 0;
        uint32_t           grass     = 0;

        //  Track 4 sector 1 is the map's rows 12 to 15.
        lost[4 * 16 + 1] = true;

        AssertSucceeded (Ultima3Save::Decode (disk, std::span<const bool> (lost), decoded, error));

        while (decoded.paragraphs[pictureAt].picture.empty())
        {
            pictureAt++;
        }

        striped = decoded.paragraphs[pictureAt].picture[(size_t) (14 * tile) * (size_t) decoded.paragraphs[pictureAt].width + (size_t) (30 * tile)];
        grass   = decoded.paragraphs[pictureAt].picture[(size_t) (17 * tile) * (size_t) decoded.paragraphs[pictureAt].width + (size_t) (30 * tile)];

        Assert::IsTrue   (striped == 0xFF282828u || striped == 0xFFC8C8C8u, L"a lost row is striped");
        Assert::AreEqual (0xFF5AA046u, grass, L"and the row after it isn't");
    }
};
