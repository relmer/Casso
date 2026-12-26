#include "Pch.h"
#include "../EhmTestHelper.h"
#include "Ultima4DiskBuilder.h"
#include "../Inspector/RepairFixtures.h"
#include "FileTypes/DiskSaveTable.h"
#include "Machines/Apple2/Common/Ultima4Save.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima4SaveTests
//
//  A save disk built here in the layout Ultima IV writes: a DOS 3.3 disk
//  whose tracks 0 to 15 are a world of grass with a town at column 86, row
//  107, and whose catalog has ROST, with two characters and the virtues,
//  and PRTY, with the party at that town.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Ultima4SaveTests)
{
public:

    using Builder = Ultima4DiskBuilder;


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


    static const Paragraph & FindMap (const DecodedFile & decoded)
    {
        size_t  at = 0;

        while (at + 1 < decoded.paragraphs.size() && decoded.paragraphs[at].picture.empty())
        {
            at++;
        }

        return decoded.paragraphs[at];
    }


    TEST_METHOD (ASaveDiskIsFound)
    {
        Assert::IsTrue (Ultima4Save::IsFound (Builder::MakeDisk()));
    }


    TEST_METHOD (ADosDiskWithoutTheWorldIsNotFound)
    {
        Assert::IsFalse (Ultima4Save::IsFound (RepairFixtures::MakeDos33()));
    }


    TEST_METHOD (ADiskWithTheWorldButNoRosterIsNotFound)
    {
        std::vector<Byte>  disk = RepairFixtures::MakeDos33();

        std::fill (disk.begin(), disk.begin() + 16 * 16 * 256, Builder::kGrass);

        Assert::IsFalse (Ultima4Save::IsFound (disk));
    }


    TEST_METHOD (TheWorldIsReadARegionASector)
    {
        std::vector<Byte>  disk = Builder::MakeDisk();

        Assert::AreEqual (Builder::kTown,  Ultima4Save::GetTile (disk, Builder::kPartyX, Builder::kPartyY));
        Assert::AreEqual (Builder::kGrass, Ultima4Save::GetTile (disk, Builder::kPartyX + 1, Builder::kPartyY));
    }


    TEST_METHOD (TheMapHasThePartyMarkedAndATipForEachTile)
    {
        std::vector<Byte>  disk = Builder::MakeDisk();
        DecodedFile        decoded;
        std::wstring       error;

        AssertSucceeded (Ultima4Save::Decode (disk, {}, decoded, error));

        const Paragraph &   map   = FindMap (decoded);
        const PictureTip *  party = map.GetTipAt (Builder::kPartyX * 2, Builder::kPartyY * 2);

        Assert::AreEqual (512, map.width);
        Assert::AreEqual (Builder::kPartyX * 2 + 1, map.pingX, L"the ping is the middle of the party's tile");
        Assert::AreEqual (Builder::kPartyY * 2 + 1, map.pingY);
        Assert::IsTrue   (map.canZoom);
        Assert::IsTrue   ((&map)[1].isLegend, L"the legend follows the map");
        Assert::AreEqual ((size_t) 256 * 256, map.tips.size());
        Assert::IsNotNull (party);
        Assert::AreEqual (std::wstring (L"Column 86, row 107"), party->lines[0].second);
        Assert::AreEqual (std::wstring (L"The party"),          party->lines[1].second);
        Assert::AreEqual (std::wstring (L"Town"),               party->lines[2].second);
        Assert::AreEqual (0xFFFFFFFFu, map.picture[(size_t) (Builder::kPartyY * 2) * 512 + (size_t) (Builder::kPartyX * 2)], L"the party's mark is white");
    }


    TEST_METHOD (TheCharactersAreATableWithArmorAndWeaponLabeled)
    {
        std::vector<Byte>  disk = Builder::MakeDisk();
        DecodedFile        decoded;
        std::wstring       error;
        std::wstring       text;

        AssertSucceeded (Ultima4Save::Decode (disk, {}, decoded, error));
        text = GetText (decoded);

        Assert::IsTrue (decoded.kind == DecodedFile::Kind::Document);
        Assert::IsTrue (text.find (L"JAMES") != std::wstring::npos);
        Assert::IsTrue (text.find (L"Bard, male") != std::wstring::npos);
        Assert::IsTrue (text.find (L"Mage, female") != std::wstring::npos);
        Assert::IsTrue (text.find (L"HP 300 / 300") != std::wstring::npos);
        Assert::IsTrue (text.find (L"Level 3   Exp 240") != std::wstring::npos);
        Assert::IsTrue (text.find (L"Armor Cloth   Weapon Sling") != std::wstring::npos);
        Assert::IsTrue (text.find (L"Honesty 50") != std::wstring::npos);
        Assert::IsTrue (text.find (L"Humility 57") != std::wstring::npos);
    }


    TEST_METHOD (TheSaveTableFindsASaveDisk)
    {
        std::vector<Byte>             disk  = Builder::MakeDisk();
        const DiskSaveTable::Entry  * entry = DiskSaveTable::Find (disk);
        DecodedFile                   decoded;

        Assert::IsNotNull (entry);
        AssertSucceeded (entry->decode (disk, {}, decoded));
        Assert::IsTrue (decoded.format == FileFormat::UltimaSave);
    }


    TEST_METHOD (TheFilesHaveThePlaceOfEachByte)
    {
        std::vector<Byte>    roster      = Builder::MakeRoster();
        std::vector<Byte>    disk        = Builder::MakeDisk (roster, 2);
        std::vector<size_t>  rosterPlaces;
        std::vector<size_t>  partyPlaces;

        Assert::IsTrue   (Ultima4Save::TryFindFiles (disk, rosterPlaces, partyPlaces));
        Assert::AreEqual (Ultima4Save::kRosterBytes, rosterPlaces.size());
        Assert::AreEqual (Ultima4Save::kPartyBytes,  partyPlaces.size());

        for (size_t i = 0; i < roster.size(); i++)
        {
            Assert::AreEqual (roster[i], disk[rosterPlaces[i]]);
        }

        Assert::AreEqual ((Byte) Builder::kPartyX, disk[partyPlaces[0]]);
        Assert::AreEqual ((Byte) Builder::kPartyY, disk[partyPlaces[1]]);
        Assert::IsFalse  (Ultima4Save::TryFindFiles (RepairFixtures::MakeDos33(), rosterPlaces, partyPlaces));
    }


    TEST_METHOD (ThePartySizeIsFrom0To8)
    {
        std::vector<Byte>  party (Ultima4Save::kPartyBytes, 0xEE);

        for (int size : { 0, 1, 8 })
        {
            party[0x0F] = (Byte) size;
            Assert::AreEqual (size, Ultima4Save::GetPartySize (party));
        }

        party[0x0F] = 9;
        Assert::AreEqual (0, Ultima4Save::GetPartySize (party), L"9 isn't a size");
        Assert::AreEqual (0, Ultima4Save::GetPartySize ({}));
    }


    TEST_METHOD (ThePartysStoresAndQuestProgressAreRead)
    {
        std::vector<Byte>   roster = Ultima4DiskBuilder::MakeRoster();
        std::vector<Byte>   files (Ultima4Save::kPartyBytes, 0);
        Ultima4Save::Party  party;



        std::iota (roster.begin() + 0x118, roster.begin() + 0x120, (Byte) 0x01);
        std::iota (roster.begin() + 0x120, roster.begin() + 0x12A, (Byte) 0x10);
        std::iota (roster.begin() + 0x138, roster.begin() + 0x140, (Byte) 0x20);

        roster[0x101] = 0x00;
        roster[0x108] = 0x11;
        roster[0x109] = 0x12;
        roster[0x10A] = 0x13;
        roster[0x10B] = 0x14;
        roster[0x10C] = 0x81;
        roster[0x10D] = 0x40;
        roster[0x10E] = 0x45;
        roster[0x10F] = 0x02;
        roster[0x110] = 0x12;
        roster[0x111] = 0x34;
        roster[0x113] = 0x56;
        roster[0x114] = 0x78;
        roster[0x115] = 0x01;
        roster[0x117] = 0xFF;
        roster[0x159] = 0x99;
        files[0x00]   = 86;
        files[0x01]   = 107;
        files[0x0E]   = 0x14;

        Assert::IsTrue   (Ultima4Save::TryReadParty (roster, files, party));
        Assert::AreEqual (86,   party.x);
        Assert::AreEqual (107,  party.y);
        Assert::AreEqual (1234, party.food);
        Assert::AreEqual (5678, party.gold);
        Assert::AreEqual (11,   party.torches);
        Assert::AreEqual (12,   party.gems);
        Assert::AreEqual (13,   party.keys);
        Assert::AreEqual (14,   party.sextants);
        Assert::AreEqual (0,    party.virtues[1]);
        Assert::AreEqual (57,   party.virtues[7]);
        Assert::AreEqual (8,    party.armor[7]);
        Assert::AreEqual (19,   party.weapons[9]);
        Assert::AreEqual (27,   party.reagents[7]);
        Assert::AreEqual (99,   party.mixtures[25]);
        Assert::IsTrue   (party.stones     == std::vector<bool> { true, false, false, false, false, false, false, true });
        Assert::IsTrue   (party.runes      == std::vector<bool> { false, true, false, false, false, false, false, false });
        Assert::IsTrue   (party.questFlags == std::vector<bool> { true, false, false, true, false });
        Assert::IsTrue   (party.questItems == std::vector<Ultima4Save::State> { Ultima4Save::State::Used, Ultima4Save::State::None, Ultima4Save::State::InParty, Ultima4Save::State::Used });
        Assert::IsFalse  (Ultima4Save::TryReadParty (std::span (roster).first (0x100), files, party), L"a short file");
    }


    TEST_METHOD (TheTransportHasAName)
    {
        Assert::AreEqual (std::wstring (L"Ship"),        Ultima4Save::GetTransportName (0x10));
        Assert::AreEqual (std::wstring (L"Ship"),        Ultima4Save::GetTransportName (0x13));
        Assert::AreEqual (std::wstring (L"Horse"),       Ultima4Save::GetTransportName (0x15));
        Assert::AreEqual (std::wstring (L"Balloon"),     Ultima4Save::GetTransportName (0x18));
        Assert::AreEqual (std::wstring (L"On foot"),     Ultima4Save::GetTransportName (0x1F));
        Assert::AreEqual (std::wstring (L"Transport 0"), Ultima4Save::GetTransportName (0));
    }


    TEST_METHOD (AQuestItemsValueIsItsBitsForTheState)
    {
        using State = Ultima4Save::State;



        Assert::AreEqual (0x04, Ultima4Save::GetQuestItemValue (Ultima4Save::kBell,   State::InParty));
        Assert::AreEqual (0x22, Ultima4Save::GetQuestItemValue (Ultima4Save::kBook,   State::Used));
        Assert::AreEqual (0x11, Ultima4Save::GetQuestItemValue (Ultima4Save::kCandle, State::Used));
        Assert::AreEqual (0xFF, Ultima4Save::GetQuestItemValue (Ultima4Save::kSkull,  State::Used));
        Assert::AreEqual (0,    Ultima4Save::GetQuestItemValue (Ultima4Save::kSkull,  State::None));

        for (int item = Ultima4Save::kBell; item <= Ultima4Save::kSkull; item++)
        {
            for (State state : { State::None, State::InParty, State::Used })
            {
                Assert::IsTrue (Ultima4Save::GetQuestItemState (item, Ultima4Save::GetQuestItemValue (item, state)) == state);
            }
        }
    }
};
