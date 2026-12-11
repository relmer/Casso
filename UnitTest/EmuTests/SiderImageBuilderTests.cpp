#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../HResultAssert.h"
#include "SiderImageBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SiderImageBuilderTests
//
//  The drives SiderImageBuilder lays out from DefaultDrive and VariantDrive,
//  compared with the bytes of the two reference drives the format document
//  was written from: sector 1 at every offset the document lists, the text in
//  sector 0, and where the volumes start.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SiderImageBuilderTests)
{
public:

    //  A run of the reference drive's sector 1.
    struct TableRange
    {
        size_t        offset;
        vector<Byte>  bytes;
    };


    static constexpr size_t  kSectorBytes      = SiderImageBuilder::kSectorBytes;
    static constexpr size_t  kDriveSectors     = 78336;
    static constexpr size_t  kDriveBlocks      = 39168;
    static constexpr size_t  kSmallVolumeStart = 1024;
    static constexpr size_t  kVtocSector       = 272;
    static constexpr size_t  kVtocVolumeNumber = 6;
    static constexpr size_t  kVtocTrackCount   = 0x34;
    static constexpr size_t  kVtocSectorCount  = 0x35;
    static constexpr size_t  kUnwrittenSector  = 2;
    static constexpr size_t  kSectorsPerBlock  = 2;
    static constexpr size_t  kTableSector      = 1;

    //  The ProDOS volume directory header in block 2.
    static constexpr size_t  kProDosFirstEntry     = 0x04;
    static constexpr size_t  kHeaderOffTypeName    = 0x00;
    static constexpr size_t  kHeaderOffName        = 0x01;
    static constexpr size_t  kHeaderOffTotalBlocks = 0x25;


    //  Sector 1 of the default reference drive, at the offsets the format
    //  document lists.
    static const vector<TableRange> & GetDefaultRanges()
    {
        static const vector<TableRange>  ranges =
        {
            { 0x00, { 0x11, 0xB4, 0x10 } },
            { 0x04, { 0x17, 0x01 } },
            { 0x18, { 0xB7, 0x02, 0x64, 0x04, 0x02, 0x64, 0x02, 0x64, 0x0B, 0x07 } },
            { 0x29, { 0x40, 0x00, 0x04, 0x0F, 0x00, 0x5F, 0x02, 0xFF, 0x01, 0xFF, 0x00, 0x00, 0x00, 0x76, 0x02,
                      0x40, 0x00, 0x04, 0x0F, 0x00, 0x5F, 0x02, 0xFF, 0x01, 0xFF, 0x00, 0x00, 0x00, 0x0E, 0x03, 0x00, 0x00 } },
            { 0x50, { 0x09, 0x3C, 0x07, 0xCA, 0x07 } },
            { 0x64, { 0xB0, 0x31, 0xAF, 0x32, 0x30, 0xAF, 0x38, 0x36, 0xB0, 0x31, 0xAF, 0x32, 0x30, 0xAF, 0x38, 0x36 } },
            { 0x82, { 0x40, 0x00, 0x04, 0x0F, 0x00, 0x5F, 0x02, 0xFF, 0x01, 0xFF, 0x00, 0x00, 0x00, 0xA6, 0x03,
                      0x40, 0x00, 0x04, 0x0F, 0x00, 0x67, 0x02, 0xFF, 0x01, 0xFF, 0x00, 0x00, 0x00, 0x3E, 0x04, 0x00, 0x00 } },
            { 0xA3, { 0xD9, 0x04, 0x10, 0x13, 0x00, 0x0A, 0x06, 0x10, 0x13, 0x00 } },
            { 0xAD, { 0x0B, 0x58, 0x08, 0xE6, 0x08 } },
            { 0xFF, { 0x18 } },
        };

        return ranges;
    }


    //  Sector 1 of the variant reference drive.
    static const vector<TableRange> & GetVariantRanges()
    {
        static const vector<TableRange>  ranges =
        {
            { 0x00, { 0x11, 0xB4, 0x10 } },
            { 0x04, { 0x11, 0x01 } },
            { 0x18, { 0xB7, 0x02, 0x64, 0x04, 0x02, 0x64, 0x02, 0x64, 0x0B, 0x07 } },
            { 0x29, { 0x40, 0x00, 0x04, 0x0F, 0x00, 0x5F, 0x02, 0xFF, 0x01, 0xFF, 0x00, 0x00, 0x00, 0x4A, 0x01,
                      0x40, 0x00, 0x04, 0x0F, 0x00, 0x5F, 0x02, 0xFF, 0x01, 0xFF, 0x00, 0x00, 0x00, 0xE2, 0x01, 0x00, 0x00 } },
            { 0x50, { 0x09, 0xE6, 0x04, 0x74, 0x05 } },
            { 0x64, { 0xB0, 0x31, 0xAF, 0x32, 0x30, 0xAF, 0x38, 0x36, 0xB0, 0x31, 0xAF, 0x32, 0x30, 0xAF, 0x38, 0x36 } },
            { 0x82, { 0x40, 0x00, 0x04, 0x0F, 0x00, 0x5F, 0x02, 0xFF, 0x01, 0xFF, 0x00, 0x00, 0x00, 0x7A, 0x02,
                      0x40, 0x00, 0x05, 0x1F, 0x01, 0x8B, 0x03, 0xFF, 0x01, 0xF0, 0x00, 0x00, 0x00, 0x12, 0x03, 0x00, 0x00 } },
            { 0xA3, { 0xD9, 0x04, 0x60, 0x00, 0x00, 0xDF, 0x04, 0x60, 0x00, 0x00 } },
            { 0xAD, { 0x0B, 0x02, 0x06, 0x90, 0x06 } },
            { 0xFF, { 0x18 } },
        };

        return ranges;
    }


    static vector<Byte> BuildBytes (const SiderDriveDescription & drive)
    {
        vector<Byte>  bytes;

        AssertSucceeded (SiderImageBuilder::Build (drive, bytes));

        return bytes;
    }


    static Word GetWordAt (const vector<Byte> & bytes, size_t at)
    {
        return (Word) (bytes[at] | (bytes[at + 1] << 8));
    }


    static void AssertRanges (const vector<Byte> & bytes, const vector<TableRange> & ranges)
    {
        size_t  table = SiderImageBuilder::GetSectorOffset (kTableSector);

        Assert::IsFalse (ranges.empty());

        for (const TableRange & range : ranges)
        {
            Assert::IsFalse (range.bytes.empty());

            for (size_t i = 0; i < range.bytes.size(); i++)
            {
                std::wstring  where = L"sector 1 offset " + std::to_wstring (range.offset + i);

                Assert::AreEqual ((int) range.bytes[i], (int) bytes[table + range.offset + i], where.c_str());
            }
        }
    }


    TEST_METHOD (DefaultDrive_HasTheTwentyMegabyteSize)
    {
        vector<Byte>  bytes = BuildBytes (SiderImageBuilder::DefaultDrive());

        Assert::AreEqual (kDriveSectors * kSectorBytes, bytes.size());
        Assert::AreEqual (kDriveSectors, SiderImageBuilder::GetSectorCount (SiderImageBuilder::DefaultDrive()));
    }


    TEST_METHOD (DefaultDrive_AsStore_HasTheTwentyMegabyteBlockCount)
    {
        std::unique_ptr<MemoryBlockStore>  store;

        AssertSucceeded (SiderImageBuilder::BuildStore (SiderImageBuilder::DefaultDrive(), store));

        Assert::AreEqual ((uint32_t) kDriveBlocks, store->GetBlockCount());
    }


    TEST_METHOD (DefaultDrive_Sector1_MatchesTheReferenceTable)
    {
        AssertRanges (BuildBytes (SiderImageBuilder::DefaultDrive()), GetDefaultRanges());
    }


    TEST_METHOD (VariantDrive_Sector1_MatchesTheReferenceTable)
    {
        AssertRanges (BuildBytes (SiderImageBuilder::VariantDrive()), GetVariantRanges());
    }


    TEST_METHOD (DefaultDrive_Sector1_UnusedBytesAreFF)
    {
        vector<Byte>  bytes = BuildBytes (SiderImageBuilder::DefaultDrive());
        size_t        table = SiderImageBuilder::GetSectorOffset (kTableSector);

        Assert::AreEqual (0xFF, (int) bytes[table + 0x03]);
        Assert::AreEqual (0xFF, (int) bytes[table + 0x06]);
        Assert::AreEqual (0xFF, (int) bytes[table + 0xFE]);
    }


    TEST_METHOD (DefaultDrive_Sector0_HasTheVendorText)
    {
        vector<Byte>  bytes = BuildBytes (SiderImageBuilder::DefaultDrive());
        std::string   text (bytes.begin() + (ptrdiff_t) SiderImageBuilder::kBootTextOffset,
                            bytes.begin() + (ptrdiff_t) SiderImageBuilder::kBootTextOffset + (ptrdiff_t) strlen ("FIRST CLASS PERIPHERIALS"));

        Assert::AreEqual (std::string ("FIRST CLASS PERIPHERIALS"), text);
    }


    TEST_METHOD (DefaultDrive_UnwrittenSector_HasTheFormatterFill)
    {
        vector<Byte>  bytes = BuildBytes (SiderImageBuilder::DefaultDrive());
        size_t        at    = SiderImageBuilder::GetSectorOffset (kUnwrittenSector);

        for (size_t i = 0; i < kSectorBytes; i++)
        {
            Assert::AreEqual (0x6C, (int) bytes[at + i]);
        }
    }


    TEST_METHOD (DefaultDrive_SmallVolume1_HasADos33VtocWithNumber254)
    {
        vector<Byte>  bytes = BuildBytes (SiderImageBuilder::DefaultDrive());
        size_t        vtoc  = SiderImageBuilder::GetSectorOffset (kSmallVolumeStart + kVtocSector);

        Assert::AreEqual (0x11, (int) bytes[vtoc + 1]);
        Assert::AreEqual (3,    (int) bytes[vtoc + 3]);
        Assert::AreEqual (254,  (int) bytes[vtoc + kVtocVolumeNumber]);
        Assert::AreEqual (35,   (int) bytes[vtoc + kVtocTrackCount]);
        Assert::AreEqual (16,   (int) bytes[vtoc + kVtocSectorCount]);
    }


    TEST_METHOD (DefaultDrive_SmallVolume2_HasVolumeNumber2AtItsStart)
    {
        vector<Byte>  bytes = BuildBytes (SiderImageBuilder::DefaultDrive());
        size_t        vtoc  = SiderImageBuilder::GetSectorOffset (kSmallVolumeStart + 560 + kVtocSector);

        Assert::AreEqual (0x11, (int) bytes[vtoc + 1]);
        Assert::AreEqual (2,    (int) bytes[vtoc + kVtocVolumeNumber]);
    }


    TEST_METHOD (DefaultDrive_FirstLargeVolume_Has50TracksOf32SectorsAfterTheSmallOnes)
    {
        vector<Byte>  bytes = BuildBytes (SiderImageBuilder::DefaultDrive());
        size_t        start = kSmallVolumeStart + 17 * 560;
        size_t        vtoc  = SiderImageBuilder::GetSectorOffset (start + 17 * 32);

        Assert::AreEqual (start, SiderImageBuilder::GetDosVolumeSector (SiderImageBuilder::DefaultDrive(), 18));
        Assert::AreEqual (0x11, (int) bytes[vtoc + 1]);
        Assert::AreEqual (18,   (int) bytes[vtoc + kVtocVolumeNumber]);
        Assert::AreEqual (50,   (int) bytes[vtoc + kVtocTrackCount]);
        Assert::AreEqual (32,   (int) bytes[vtoc + kVtocSectorCount]);
    }


    TEST_METHOD (DefaultDrive_CpmVolumeA_HasEmptyDirectoryBytesAtItsFirstTrack)
    {
        vector<Byte>  bytes = BuildBytes (SiderImageBuilder::DefaultDrive());
        size_t        at    = SiderImageBuilder::GetSectorOffset (SiderImageBuilder::GetTrackSector (0x276));

        Assert::AreEqual (0xE5, (int) bytes[at]);
        Assert::AreEqual (0xE5, (int) bytes[at + 512 * 32 - 1]);
    }


    TEST_METHOD (VariantDrive_AllSmallVolumes_EndBeforeTheFirstCpmTrack)
    {
        SiderDriveDescription  drive = SiderImageBuilder::VariantDrive();
        size_t                 end   = kSmallVolumeStart + 17 * 560;

        Assert::IsTrue (end <= SiderImageBuilder::GetTrackSector (drive.cpm[0].off));
        Assert::IsTrue (SiderImageBuilder::GetTrackSector (drive.cpm[0].off) - end < SiderImageBuilder::kSectorsPerTrack);
    }


    TEST_METHOD (DefaultDrive_ProDosDrives_HaveTheirDirectoryHeaderInBlock2)
    {
        SiderDriveDescription  drive = SiderImageBuilder::DefaultDrive();
        vector<Byte>           bytes = BuildBytes (drive);

        for (size_t i = 0; i < SiderDriveDescription::kProDosCount; i++)
        {
            size_t       sector = SiderImageBuilder::GetTrackSector (drive.prodosFirstTrack[i]) + 4;
            size_t       header = SiderImageBuilder::GetSectorOffset (sector) + kProDosFirstEntry;
            std::string  name ((const char *) &bytes[header + kHeaderOffName], 5);

            Assert::AreEqual (0xF5, (int) bytes[header + kHeaderOffTypeName]);
            Assert::AreEqual (std::string ("HARD") + std::to_string (i + 1), name);
            Assert::AreEqual ((Word) drive.prodosBlocks[i], GetWordAt (bytes, header + kHeaderOffTotalBlocks));
        }
    }


    TEST_METHOD (VariantDrive_ProDosDrives_HaveTheirBlockCount)
    {
        SiderDriveDescription  drive = SiderImageBuilder::VariantDrive();
        vector<Byte>           bytes = BuildBytes (drive);

        for (size_t i = 0; i < SiderDriveDescription::kProDosCount; i++)
        {
            size_t  header = SiderImageBuilder::GetSectorOffset (SiderImageBuilder::GetTrackSector (drive.prodosFirstTrack[i]) + 4) + kProDosFirstEntry;

            Assert::AreEqual ((Word) 96, GetWordAt (bytes, header + kHeaderOffTotalBlocks));
        }
    }


    TEST_METHOD (DefaultDrive_ProDosDrive1_ReadsBackThroughTheStoreAtItsBlock)
    {
        SiderDriveDescription              drive = SiderImageBuilder::DefaultDrive();
        std::unique_ptr<MemoryBlockStore>  store;
        vector<Byte>                       block (IBlockStore::kBlockBytes, 0);
        uint32_t                           first = (uint32_t) (SiderImageBuilder::GetTrackSector (drive.prodosFirstTrack[0]) / kSectorsPerBlock) + 2;

        AssertSucceeded (SiderImageBuilder::BuildStore (drive, store));
        AssertSucceeded (store->ReadBlocks (first, 1, block));

        Assert::AreEqual (0xF5, (int) block[kProDosFirstEntry + kHeaderOffTypeName]);
    }


    TEST_METHOD (DefaultDrive_PascalUnits_HaveNameAndSizeInBlock2)
    {
        SiderDriveDescription  drive = SiderImageBuilder::DefaultDrive();
        vector<Byte>           bytes = BuildBytes (drive);

        for (size_t i = 0; i < SiderDriveDescription::kPascalCount; i++)
        {
            size_t       directory = SiderImageBuilder::GetSectorOffset (SiderImageBuilder::GetTrackSector (drive.pascalFirstTrack[i]) + 4);
            std::string  name ((const char *) &bytes[directory + 7], 5);

            Assert::AreEqual (5, (int) bytes[directory + 6]);
            Assert::AreEqual (std::string ("HARD") + std::to_string (i + 1), name);
            Assert::AreEqual ((Word) drive.pascalBlocks[i], GetWordAt (bytes, directory + 14));
        }
    }


    TEST_METHOD (VariantDrive_PascalUnit12_HasItsSizeInBlock2)
    {
        SiderDriveDescription  drive     = SiderImageBuilder::VariantDrive();
        vector<Byte>           bytes     = BuildBytes (drive);
        size_t                 directory = SiderImageBuilder::GetSectorOffset (SiderImageBuilder::GetTrackSector (drive.pascalFirstTrack[3]) + 4);

        Assert::AreEqual ((Word) 11872, GetWordAt (bytes, directory + 14));
    }


    TEST_METHOD (Build_DriveWithNoPascalUnits_LeavesTheirTracksFilled)
    {
        SiderDriveDescription  drive;
        vector<Byte>           bytes;
        size_t                 table = SiderImageBuilder::GetSectorOffset (kTableSector);

        AssertSucceeded (SiderImageBuilder::Build (drive, bytes));

        Assert::AreEqual (0xFF, (int) bytes[table + SiderImageBuilder::kPascalOffsets[0]]);
        Assert::AreEqual (0xFF, (int) bytes[table + SiderImageBuilder::kPascalOffsets[0] + 1]);
        Assert::AreEqual (0,    (int) bytes[table + SiderImageBuilder::kOffSmallVolumes]);
    }
};
