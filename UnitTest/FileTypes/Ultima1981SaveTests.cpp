#include "Pch.h"
#include "../EhmTestHelper.h"
#include "Ultima1981DiskBuilder.h"
#include "../Inspector/RepairFixtures.h"
#include "FileTypes/DiskSaveTable.h"
#include "Machines/Apple2/Common/Ultima1981Save.h"
#include "Machines/Apple2/Common/UltimaFields.h"
#include "Machines/Apple2/Common/UltimaSavedGame.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981SaveTests
//
//  A player disk built here in the layout the 1981 Ultima writes: a DOS 3.3
//  disk with the file NAME=CASSO, and Applesoft variables on track 26 for a
//  dwarf thief at column 40, row 34 of the second continent, whose map is
//  the file BTERRA1.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Ultima1981SaveTests)
{
public:

    using Builder = Ultima1981DiskBuilder;

    //  The first sector of the save file.
    static constexpr size_t  kFileAt = (26 * 16 + 11) * 256;


    TEST_METHOD (AnApplesoftFloatIsRead)
    {
        Assert::AreEqual (100.0, Ultima1981Save::ReadFloat (Builder::k100, 0));
        Assert::AreEqual (96.5,  Ultima1981Save::ReadFloat (Builder::k96,  0));
        Assert::AreEqual (0.0,   Ultima1981Save::ReadFloat (std::vector<Byte> (5, 0), 0));
    }


    TEST_METHOD (AWholeNumberIsWrittenAsApplesoftStoresIt)
    {
        struct Number
        {
            int64_t              value;
            std::array<Byte, 5>  bytes;
        };

        static constexpr Number  s_kNumbers[] =
        {
            { 0,          { 0x00, 0x00, 0x00, 0x00, 0x00 } },
            { 1,          { 0x81, 0x00, 0x00, 0x00, 0x00 } },
            { 10,         { 0x84, 0x20, 0x00, 0x00, 0x00 } },
            { 100,        { 0x87, 0x48, 0x00, 0x00, 0x00 } },
            { 1000,       { 0x8A, 0x7A, 0x00, 0x00, 0x00 } },
            { 99999,      { 0x91, 0x43, 0x4F, 0x80, 0x00 } },
            { 4294967295, { 0xA0, 0x7F, 0xFF, 0xFF, 0xFF } },
            { -1,         { 0x81, 0x80, 0x00, 0x00, 0x00 } },
            { -100,       { 0x87, 0xC8, 0x00, 0x00, 0x00 } },
        };

        for (const Number & number : s_kNumbers)
        {
            std::array<Byte, 5>  bytes = { 0xEE, 0xEE, 0xEE, 0xEE, 0xEE };

            AssertSucceeded  (Ultima1981Save::WriteFloat (bytes, 0, number.value));
            Assert::IsTrue   (bytes == number.bytes, std::to_wstring (number.value).c_str());
            Assert::AreEqual ((double) number.value, Ultima1981Save::ReadFloat (bytes, 0));
        }
    }


    TEST_METHOD (AWrittenFloatChangesOnlyItsFiveBytes)
    {
        std::vector<Byte>  bytes    (9, 0xEE);
        std::vector<Byte>  expected = { 0xEE, 0xEE, 0x87, 0x48, 0x00, 0x00, 0x00, 0xEE, 0xEE };

        AssertSucceeded (Ultima1981Save::WriteFloat (bytes, 2, 100));
        Assert::IsTrue  (bytes == expected);
    }


    TEST_METHOD (AFloatThatCannotBeStoredIsNotWritten)
    {
        const std::vector<Byte>  before (5, 0xEE);
        std::vector<Byte>        bytes  = before;

        for (int64_t value : { 4294967296LL, -4294967296LL, INT64_MAX, INT64_MIN })
        {
            Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_ARITHMETIC_OVERFLOW), Ultima1981Save::WriteFloat (bytes, 0, value));
            Assert::IsTrue   (bytes == before);
        }

        for (size_t at : { (size_t) 1, (size_t) 5, SIZE_MAX })
        {
            Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF), Ultima1981Save::WriteFloat (bytes, at, 1));
            Assert::IsTrue   (bytes == before);
        }
    }


    TEST_METHOD (TheCharacterIsParsed)
    {
        Ultima1981Save::Character  c;

        Assert::IsTrue   (Ultima1981Save::TryParse (Builder::MakeDisk(), c));
        Assert::AreEqual (std::wstring (L"CASSO"), c.name);
        Assert::AreEqual (std::wstring (L"Dwarf"), Ultima1981Save::GetRaceName (c.race));
        Assert::AreEqual (std::wstring (L"Thief"), Ultima1981Save::GetClassName (c.characterClass));
        Assert::AreEqual (100, c.hitPoints);
        Assert::AreEqual (18,  c.stamina);
        Assert::AreEqual (15,  c.intelligence);
        Assert::AreEqual (100, c.gold);
        Assert::AreEqual (96,  c.food);
        Assert::AreEqual (40,  c.x);
        Assert::AreEqual (34,  c.y);
        Assert::AreEqual (1,   c.continent);
        Assert::AreEqual ((size_t) 1, c.inventory.size());
        Assert::AreEqual (std::wstring (L"Dagger"), c.inventory[0].first);
        Assert::AreEqual (2, c.inventory[0].second);
    }


    TEST_METHOD (ADosDiskWithoutTheVariablesIsNotFound)
    {
        Assert::IsFalse (Ultima1981Save::IsFound (RepairFixtures::MakeDos33()));
    }


    TEST_METHOD (TheSaveTableFindsAPlayerDisk)
    {
        std::vector<Byte>             disk  = Builder::MakeDisk();
        const DiskSaveTable::Entry  * entry = DiskSaveTable::Find (disk);
        DecodedFile                   decoded;
        std::wstring                  text;

        Assert::IsNotNull (entry);
        AssertSucceeded (entry->decode (disk, {}, decoded));

        for (const Paragraph & paragraph : decoded.paragraphs)
        {
            for (const Run & run : paragraph.runs)
            {
                text += run.text;
            }
        }

        Assert::IsTrue (text.find (L"Ultima (1981)") != std::wstring::npos);
        Assert::IsTrue (text.find (L"Dwarf Thief") != std::wstring::npos);
        Assert::IsTrue (text.find (L"Food 96") != std::wstring::npos);
        Assert::IsTrue (text.find (L"The Lands of the Feudal Lords") != std::wstring::npos);
    }


    TEST_METHOD (TheContinentIsDrawnFromItsTerrainFile)
    {
        std::vector<Byte>  disk = Builder::MakeDisk();
        DecodedFile        decoded;
        std::wstring       error;
        const Paragraph  * map  = nullptr;

        AssertSucceeded (Ultima1981Save::Decode (disk, {}, decoded, error));

        for (const Paragraph & paragraph : decoded.paragraphs)
        {
            map = paragraph.picture.empty() ? map : &paragraph;
        }

        Assert::IsNotNull (map);
        Assert::IsTrue   (map->pingX >= 0);
        Assert::AreEqual (std::wstring (L"Town"), map->tips[0].lines.back().second);
        Assert::AreEqual (std::wstring (L"Grass"), map->tips[1].lines.back().second);
    }


    TEST_METHOD (TheRecordHasThePlaceOfEachNumber)
    {
        std::vector<Byte>               disk     = Builder::MakeDisk();
        std::vector<size_t>             places;
        std::vector<Byte>               record;
        const std::pair<size_t, double> kNumbers[] = { { 0 * Ultima1981Save::kNumberBytes,                             100.0 },
                                                       { 3 * Ultima1981Save::kNumberBytes,                             18.0  },
                                                       { 9 * Ultima1981Save::kNumberBytes,                             4.0   },
                                                       { Ultima1981Save::kFoodAt,                                      96.5  },
                                                       { Ultima1981Save::kExperienceAt,                                1.0   },
                                                       { Ultima1981Save::kXAt,                                         40.0  },
                                                       { Ultima1981Save::kYAt,                                         34.0  },
                                                       { Ultima1981Save::kContinentAt,                                 1.0   },
                                                       { Ultima1981Save::kWeaponsAt + Ultima1981Save::kNumberBytes,    2.0   } };

        Assert::IsTrue   (Ultima1981Save::TryFindRecord (disk, places));
        Assert::AreEqual (Ultima1981Save::kRecordBytes, places.size());

        for (size_t place : places)
        {
            record.push_back (place == UltimaFields::kNoPlace ? (Byte) 0 : disk[place]);
        }

        for (const auto & [at, value] : kNumbers)
        {
            Assert::AreNotEqual (UltimaFields::kNoPlace, places[at]);
            Assert::AreEqual    (value, Ultima1981Save::ReadFloat (record, at));
        }

        //  The disk has three of PW's elements, and no AR or SP.
        Assert::AreEqual (UltimaFields::kNoPlace, places[Ultima1981Save::kWeaponsAt + 3 * Ultima1981Save::kNumberBytes]);
        Assert::AreEqual (UltimaFields::kNoPlace, places[Ultima1981Save::kArmorAt]);
        Assert::AreEqual (UltimaFields::kNoPlace, places[Ultima1981Save::kSpellsAt]);
    }


    TEST_METHOD (ADiskWithNoCharacterHasNoRecord)
    {
        std::vector<size_t>  places;

        Assert::IsFalse (Ultima1981Save::TryFindRecord (RepairFixtures::MakeDos33(), places));
    }


    TEST_METHOD (TheRecordHasTheReadiedItemsAndTheTime)
    {
        std::vector<Byte>               disk       = Builder::MakeFullDisk();
        std::vector<size_t>             places;
        const std::pair<size_t, double> kNumbers[] = { { Ultima1981Save::kSpellAt,                                  3.0    },
                                                       { Ultima1981Save::kWeaponAt,                                 1.0    },
                                                       { Ultima1981Save::kArmorWornAt,                              1.0    },
                                                       { Ultima1981Save::kTransportAt,                              4.0    },
                                                       { Ultima1981Save::kSpellsAt + 3 * Ultima1981Save::kNumberBytes, 3.0 },
                                                       { Ultima1981Save::kTimeAt,                                   2500.0 } };



        Assert::IsTrue (Ultima1981Save::TryFindRecord (disk, places));

        for (const auto & [at, value] : kNumbers)
        {
            Assert::AreEqual (value, Ultima1981Save::ReadFloat (UltimaSavedGame::ReadBytes (disk, places), at));
        }

        Assert::AreEqual (UltimaFields::kNoPlace, places[Ultima1981Save::kGemsAt]);
    }


    TEST_METHOD (TheGemsAreAddedAfterTheOtherVariables)
    {
        std::vector<Byte>    disk   = Builder::MakeFullDisk();
        std::vector<Byte>    edited = disk;
        std::vector<size_t>  before;
        std::vector<size_t>  after;



        Assert::IsTrue  (Ultima1981Save::TryFindRecord (disk, before));
        Assert::IsTrue  (Ultima1981Save::CanAddGems (disk));
        AssertSucceeded (Ultima1981Save::AddGems (edited, after));

        for (size_t at = 0; at < Ultima1981Save::kRecordBytes; at++)
        {
            Byte  value = before[at] == UltimaFields::kNoPlace ? (Byte) 0 : disk[before[at]];

            Assert::AreNotEqual (UltimaFields::kNoPlace, after[at]);
            Assert::AreEqual    (value, edited[after[at]]);
        }

        //  The arrays moved up by the four variables, and so did their pointers.
        Assert::AreEqual (before[Ultima1981Save::kFoodAt], after[Ultima1981Save::kFoodAt]);
        Assert::AreEqual ((size_t) 28, (size_t) edited[kFileAt + 6] - disk[kFileAt + 6]);
        Assert::AreEqual ((size_t) 28, (size_t) ((edited[kFileAt + 8] | edited[kFileAt + 9] << 8) - (disk[kFileAt + 8] | disk[kFileAt + 9] << 8)));
    }


    TEST_METHOD (OnlyTheMissingGemsAreAdded)
    {
        std::vector<Byte>    disk = Builder::MakeFullDisk();
        std::vector<Byte>    once;
        std::vector<size_t>  places;



        AssertSucceeded (Ultima1981Save::AddGems (disk, places));
        once = disk;
        AssertSucceeded (Ultima1981Save::AddGems (disk, places));
        Assert::IsTrue  (once == disk);
    }


    TEST_METHOD (GemsAreNotAddedToASaveWithDifferentPointers)
    {
        std::vector<Byte>  disk = Builder::MakeFullDisk();



        Assert::IsFalse (Ultima1981Save::CanAddGems (Builder::MakeDisk()));
        disk[kFileAt + 8]++;
        Assert::IsFalse (Ultima1981Save::CanAddGems (disk));
    }


    TEST_METHOD (GemsAreNotAddedWithoutTheFilesSectorList)
    {
        std::vector<Byte>  disk = Builder::MakeFullDisk();



        disk[(26 * 16 + 12) * 256 + 13]--;
        Assert::IsFalse (Ultima1981Save::CanAddGems (disk));
    }


    TEST_METHOD (TheReadiedItemsHaveNamesFromNone)
    {
        Assert::AreEqual (std::wstring (L"Hands"),        Ultima1981Save::GetWeaponName    (0));
        Assert::AreEqual (std::wstring (L"Reflect suit"), Ultima1981Save::GetArmorName     (5));
        Assert::AreEqual (std::wstring (L"Prayer"),       Ultima1981Save::GetSpellName     (0));
        Assert::AreEqual (std::wstring (L"Air car"),      Ultima1981Save::GetTransportName (5));
        Assert::AreEqual (std::wstring (L"11"),           Ultima1981Save::GetTransportName (11));
    }
};
