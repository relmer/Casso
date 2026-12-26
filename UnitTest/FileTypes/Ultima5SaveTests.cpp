#include "Pch.h"
#include "../EhmTestHelper.h"
#include "Ultima5DiskBuilder.h"
#include "../Inspector/RepairFixtures.h"
#include "FileTypes/DiskSaveTable.h"
#include "Machines/Apple2/Common/Ultima5Save.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5SaveTests
//
//  A Britannia disk built here in the layout Ultima V writes: a ProDOS disk
//  whose blocks 152 to 279 are a world of deep water with grass at column
//  74, row 9, and whose catalog has ROSTER, with two characters, food and
//  gold, and PRTY.DATA, with the party on that grass and the date.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Ultima5SaveTests)
{
public:

    using Builder = Ultima5DiskBuilder;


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


    TEST_METHOD (ABritanniaDiskIsFound)
    {
        Assert::IsTrue (Ultima5Save::IsFound (Builder::MakeDisk()));
    }


    TEST_METHOD (AProDosDiskWithoutTheWorldIsNotFound)
    {
        Assert::IsFalse (Ultima5Save::IsFound (RepairFixtures::MakeProDos()));
    }


    TEST_METHOD (TheWorldIsReadAChunkAHalfBlock)
    {
        std::vector<Byte>  disk = Builder::MakeDisk();

        Assert::AreEqual (Builder::kGrass,     Ultima5Save::GetTile (disk, Builder::kPartyX, Builder::kPartyY));
        Assert::AreEqual (Builder::kDeepWater, Ultima5Save::GetTile (disk, Builder::kPartyX + 1, Builder::kPartyY));
    }


    TEST_METHOD (ANameEndsAtItsLowBitLetter)
    {
        std::vector<Byte>       roster (Ultima5Save::kRosterBytes, 0);
        Ultima5Save::Character  character;

        Builder::PutCharacter (roster, 0, "IOLO", true, false, 'B');
        roster[4] = 'X' | 0x80;

        Assert::IsTrue   (Ultima5Save::TryReadCharacter (roster, 0, character));
        Assert::AreEqual (std::wstring (L"IOLO"), character.name);
        Assert::AreEqual (240, character.maxHitPoints);
        Assert::AreEqual (350, character.experience);
        Assert::IsFalse  (Ultima5Save::TryReadCharacter (roster, 2, character), L"an empty slot");
    }


    TEST_METHOD (TheMapHasThePartyMarkedAndATipForEachTile)
    {
        std::vector<Byte>  disk = Builder::MakeDisk();
        DecodedFile        decoded;
        std::wstring       error;

        AssertSucceeded (Ultima5Save::Decode (disk, {}, decoded, error));

        const Paragraph &   map   = FindMap (decoded);
        const PictureTip *  party = map.GetTipAt (Builder::kPartyX * 2, Builder::kPartyY * 2);

        Assert::AreEqual (512, map.width);
        Assert::AreEqual (Builder::kPartyX * 2 + 1, map.pingX);
        Assert::IsTrue   (map.canZoom);
        Assert::IsTrue   ((&map)[1].isLegend, L"the legend follows the map");
        Assert::IsNotNull (party);
        Assert::AreEqual (std::wstring (L"Column 74, row 9"), party->lines[0].second);
        Assert::AreEqual (std::wstring (L"The party"),        party->lines[1].second);
        Assert::AreEqual (std::wstring (L"Grass"),            party->lines[2].second);
    }


    TEST_METHOD (ThePartyAndRosterAreTables)
    {
        std::vector<Byte>  disk = Builder::MakeDisk();
        DecodedFile        decoded;
        std::wstring       error;
        std::wstring       text;

        AssertSucceeded (Ultima5Save::Decode (disk, {}, decoded, error));
        text = GetText (decoded);

        Assert::IsTrue (text.find (L"CASSO") != std::wstring::npos);
        Assert::IsTrue (text.find (L"Avatar, male") != std::wstring::npos);
        Assert::IsTrue (text.find (L"Bard, male") != std::wstring::npos);
        Assert::IsTrue (text.find (L"HP 120 / 240") != std::wstring::npos);
        Assert::IsTrue (text.find (L"Str 21   Dex 19   Int 15") != std::wstring::npos);
        Assert::IsTrue (text.find (L"Food 234   Gold 660") != std::wstring::npos);
        Assert::IsTrue (text.find (L"on 4-7-139 at 9:05") != std::wstring::npos);
        Assert::IsTrue (text.find (L"Party") < text.find (L"Roster"));
    }


    TEST_METHOD (TheSaveTableFindsABritanniaDisk)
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
        std::vector<Byte>    roster = Builder::MakeRoster();
        std::vector<Byte>    disk   = Builder::MakeDisk (roster);
        std::vector<size_t>  rosterPlaces;
        std::vector<size_t>  partyPlaces;

        Assert::IsTrue   (Ultima5Save::TryFindFiles (disk, rosterPlaces, partyPlaces));
        Assert::AreEqual (Ultima5Save::kRosterBytes, rosterPlaces.size());
        Assert::AreEqual (Ultima5Save::kPartyBytes,  partyPlaces.size());

        for (size_t i = 0; i < roster.size(); i++)
        {
            Byte  stored = rosterPlaces[i] < disk.size() ? disk[rosterPlaces[i]] : (Byte) 0;

            Assert::AreEqual (roster[i], stored);
        }

        Assert::AreEqual ((Byte) Builder::kPartyX, disk[partyPlaces[0]]);
        Assert::IsFalse  (Ultima5Save::TryFindFiles (RepairFixtures::MakeProDos(), rosterPlaces, partyPlaces));
    }


    TEST_METHOD (ACharacterIsItsNameItsRecordAndItsEquipment)
    {
        std::vector<size_t>  offsets = Ultima5Save::GetCharacterOffsets (3);

        Assert::AreEqual (Ultima5Save::kNameBytes + Ultima5Save::kRecordBytes + Ultima5Save::kSlots, offsets.size());
        Assert::AreEqual ((size_t) 0x18, offsets[0]);
        Assert::AreEqual ((size_t) 0x1F, offsets[7]);
        Assert::AreEqual ((size_t) 0xB0, offsets[8]);
        Assert::AreEqual ((size_t) 0xBF, offsets[23]);
        Assert::AreEqual ((size_t) 0x1A2, offsets[24]);
        Assert::AreEqual ((size_t) 0x1A7, offsets[29]);
    }
};
