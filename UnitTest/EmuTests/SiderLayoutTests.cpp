#include "Pch.h"
#include "../EhmTestHelper.h"
#include "Devices/Disk/MemoryBlockStore.h"
#include "Devices/Disk/Partitions/PartitionLayout.h"
#include "SiderImageBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SiderLayoutTests
//
//  Sider drives built in memory by SiderImageBuilder: each recognition step
//  of the format document, the partitions of the default and variant drives,
//  absent table entries, and damaged partitions.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SiderLayoutTests)
{
public:

    static constexpr size_t    kSectorBytes      = SiderImageBuilder::kSectorBytes;
    static constexpr size_t    kBlockBytes       = IBlockStore::kBlockBytes;
    static constexpr uint32_t  kBlocksPerTrack   = 16;
    static constexpr uint32_t  kFirstDosBlock    = 512;
    static constexpr uint32_t  kSmallBlocks      = 280;
    static constexpr uint32_t  kLargeBlocks      = 800;
    static constexpr size_t    kTable            = kSectorBytes;
    static constexpr size_t    kOffSmallVolumes  = 0x00;
    static constexpr size_t    kOffCheckByte     = 0x01;
    static constexpr Byte      kCheckMask        = 0xA5;
    static constexpr size_t    kOffTotalVolumes  = 0x04;
    static constexpr size_t    kOffHeads         = 0x1B;
    static constexpr size_t    kVtocSector       = 1024 + 17 * 16;
    static constexpr size_t    kVtocOffTracks    = 0x34;
    static constexpr size_t    kVtocOffVolume    = 0x06;
    static constexpr size_t    kDefaultCount     = 33;
    static constexpr size_t    kVariantCount     = 27;
    static constexpr uint32_t  kDriveTracks      = 612 * 4;
    static constexpr uint32_t  kAlternateTracks  = 24;

    //  Indexes into the default drive's list.
    static constexpr size_t    kDefaultCpmA      = 23;
    static constexpr size_t    kDefaultProDos1   = 27;
    static constexpr size_t    kDefaultPascal9   = 29;


    static vector<Byte> BuildBytes (const SiderDriveDescription & drive)
    {
        vector<Byte>  bytes;

        AssertSucceeded (SiderImageBuilder::Build (drive, bytes));

        return bytes;
    }


    static PartitionLayoutKind DetectBytes (vector<Byte> && bytes, vector<Partition> & outPartitions)
    {
        MemoryBlockStore     store (std::move (bytes));
        PartitionLayoutKind  kind = PartitionLayoutKind::None;

        AssertSucceeded (PartitionLayout::Detect (store, kind, outPartitions));

        return kind;
    }


    static vector<Partition> DetectDrive (const SiderDriveDescription & drive)
    {
        vector<Partition>  partitions;

        Assert::IsTrue (DetectBytes (BuildBytes (drive), partitions) == PartitionLayoutKind::Sider);

        return partitions;
    }


    static void AssertPartition (const Partition    & partition,
                                 VolumeKind           kind,
                                 const char         * name,
                                 const char         * type,
                                 uint32_t             firstBlock,
                                 uint32_t             blockCount)
    {
        std::wstring  where = std::wstring (L"partition ") + std::to_wstring (partition.index);

        Assert::IsTrue (partition.volumeKind == kind, where.c_str());
        Assert::IsTrue (partition.layout == PartitionLayoutKind::Sider, where.c_str());
        Assert::AreEqual (std::string (name), partition.name, where.c_str());
        Assert::AreEqual (std::string (type), partition.type, where.c_str());
        Assert::AreEqual (kind == VolumeKind::Dos33, partition.dosSectors, where.c_str());
        Assert::AreEqual (firstBlock, partition.firstBlock, where.c_str());
        Assert::AreEqual (blockCount, partition.blockCount, where.c_str());
        Assert::IsFalse (partition.damaged, where.c_str());
    }


    static void AssertNotSider (vector<Byte> && bytes)
    {
        vector<Partition>  partitions;

        Assert::IsTrue (DetectBytes (std::move (bytes), partitions) == PartitionLayoutKind::None);
        Assert::IsTrue (partitions.empty());
    }


    TEST_METHOD (DefaultDrive_IsSider_WithEveryPartitionInOrder)
    {
        vector<Partition>  partitions = DetectDrive (SiderImageBuilder::DefaultDrive());

        Assert::AreEqual (kDefaultCount, partitions.size());

        for (size_t i = 0; i < partitions.size(); i++)
        {
            Assert::AreEqual ((int) i + 1, partitions[i].index);
        }
    }


    TEST_METHOD (DefaultDrive_DosVolumes_SmallThenLarge)
    {
        vector<Partition>  partitions = DetectDrive (SiderImageBuilder::DefaultDrive());

        AssertPartition (partitions[0],  VolumeKind::Dos33, "Volume 1",  "DOS 3.3", kFirstDosBlock, kSmallBlocks);
        AssertPartition (partitions[16], VolumeKind::Dos33, "Volume 17", "DOS 3.3", kFirstDosBlock + 16 * kSmallBlocks, kSmallBlocks);
        AssertPartition (partitions[17], VolumeKind::Dos33, "Volume 18", "DOS 3.3", kFirstDosBlock + 17 * kSmallBlocks, kLargeBlocks);
        AssertPartition (partitions[22], VolumeKind::Dos33, "Volume 23", "DOS 3.3", kFirstDosBlock + 17 * kSmallBlocks + 5 * kLargeBlocks, kLargeBlocks);
    }


    TEST_METHOD (DefaultDrive_VolumeOne_WithVtocNumber254_IsVolume1)
    {
        vector<Byte>       bytes  = BuildBytes (SiderImageBuilder::DefaultDrive());
        vector<Partition>  partitions;

        Assert::AreEqual (254, (int) bytes[kVtocSector * kSectorBytes + kVtocOffVolume]);

        Assert::IsTrue (DetectBytes (std::move (bytes), partitions) == PartitionLayoutKind::Sider);
        Assert::AreEqual (kDefaultCount, partitions.size());

        Assert::AreEqual (std::string ("Volume 1"), partitions[0].name);
    }


    TEST_METHOD (DefaultDrive_CpmVolumes_HaveTheirParameterBlocks)
    {
        vector<Partition>  partitions = DetectDrive (SiderImageBuilder::DefaultDrive());
        const Partition &  a          = partitions[kDefaultCpmA];
        const Partition &  d          = partitions[kDefaultCpmA + 3];

        AssertPartition (a, VolumeKind::Cpm, "A:", "CP/M", 0x276 * kBlocksPerTrack, 608 * 4);
        AssertPartition (partitions[kDefaultCpmA + 1], VolumeKind::Cpm, "B:", "CP/M", 0x30E * kBlocksPerTrack, 608 * 4);
        AssertPartition (partitions[kDefaultCpmA + 2], VolumeKind::Cpm, "C:", "CP/M", 0x3A6 * kBlocksPerTrack, 608 * 4);
        AssertPartition (d, VolumeKind::Cpm, "D:", "CP/M", 0x43E * kBlocksPerTrack, 616 * 4);

        Assert::IsTrue (a.cpm.has_value());
        Assert::AreEqual ((int) 64,     (int) a.cpm->spt);
        Assert::AreEqual ((int) 4,      (int) a.cpm->bsh);
        Assert::AreEqual ((int) 15,     (int) a.cpm->blm);
        Assert::AreEqual ((int) 0x025F, (int) a.cpm->dsm);
        Assert::AreEqual ((int) 0x01FF, (int) a.cpm->drm);
        Assert::AreEqual ((int) 0xFF,   (int) a.cpm->al0);
        Assert::AreEqual ((int) 0x276,  (int) a.cpm->off);
        Assert::AreEqual ((int) 0x0267, (int) d.cpm->dsm);
        Assert::IsFalse (partitions[0].cpm.has_value());
    }


    TEST_METHOD (DefaultDrive_ProDosVolumes_HaveTheirNames)
    {
        vector<Partition>  partitions = DetectDrive (SiderImageBuilder::DefaultDrive());

        AssertPartition (partitions[kDefaultProDos1],     VolumeKind::ProDos, "HARD1", "ProDOS", 0x04D9 * kBlocksPerTrack, 4880);
        AssertPartition (partitions[kDefaultProDos1 + 1], VolumeKind::ProDos, "HARD2", "ProDOS", 0x060A * kBlocksPerTrack, 4880);
    }


    TEST_METHOD (DefaultDrive_PascalUnits_HaveTheSizesInTheirDirectories)
    {
        vector<Partition>  partitions = DetectDrive (SiderImageBuilder::DefaultDrive());

        AssertPartition (partitions[kDefaultPascal9],     VolumeKind::Pascal, "HARD1", "Pascal", 0x073C * kBlocksPerTrack, 2272);
        AssertPartition (partitions[kDefaultPascal9 + 1], VolumeKind::Pascal, "HARD2", "Pascal", 0x07CA * kBlocksPerTrack, 2272);
        AssertPartition (partitions[kDefaultPascal9 + 2], VolumeKind::Pascal, "HARD3", "Pascal", 0x0858 * kBlocksPerTrack, 2272);
        AssertPartition (partitions[kDefaultPascal9 + 3], VolumeKind::Pascal, "HARD4", "Pascal", 0x08E6 * kBlocksPerTrack, 2304);
    }


    TEST_METHOD (VariantDrive_NoLargeVolumes_AndA4KCpmVolume)
    {
        vector<Partition>  partitions = DetectDrive (SiderImageBuilder::VariantDrive());

        Assert::AreEqual (kVariantCount, partitions.size());

        AssertPartition (partitions[16], VolumeKind::Dos33,  "Volume 17", "DOS 3.3", kFirstDosBlock + 16 * kSmallBlocks, kSmallBlocks);
        AssertPartition (partitions[17], VolumeKind::Cpm,    "A:",        "CP/M",    0x14A * kBlocksPerTrack, 608 * 4);
        AssertPartition (partitions[20], VolumeKind::Cpm,    "D:",        "CP/M",    0x312 * kBlocksPerTrack, 908 * 8);
        AssertPartition (partitions[21], VolumeKind::ProDos, "HARD1",     "ProDOS",  0x04D9 * kBlocksPerTrack, 96);
        AssertPartition (partitions[22], VolumeKind::ProDos, "HARD2",     "ProDOS",  0x04DF * kBlocksPerTrack, 96);
        AssertPartition (partitions[26], VolumeKind::Pascal, "HARD4",     "Pascal",  0x0690 * kBlocksPerTrack, 11872);
    }


    TEST_METHOD (AbsentEntries_AreSkipped)
    {
        SiderDriveDescription  drive = SiderImageBuilder::DefaultDrive();
        vector<Partition>      partitions;

        drive.largeDosVolumes     = 0;
        drive.cpm[1].isPresent    = false;
        drive.prodosBlocks[1]     = 0;
        drive.pascalFirstTrack[1] = SiderDriveDescription::kAbsentTrack;

        partitions = DetectDrive (drive);

        Assert::AreEqual ((size_t) (17 + 3 + 1 + 3), partitions.size());

        Assert::AreEqual (std::string ("A:"),    partitions[17].name);
        Assert::AreEqual (std::string ("C:"),    partitions[18].name);
        Assert::AreEqual (std::string ("D:"),    partitions[19].name);
        Assert::AreEqual (std::string ("HARD1"), partitions[20].name);
        Assert::IsTrue (partitions[20].volumeKind == VolumeKind::ProDos);
        Assert::AreEqual (std::string ("HARD1"), partitions[21].name);
        Assert::AreEqual (std::string ("HARD3"), partitions[22].name);
        Assert::IsTrue (partitions[22].volumeKind == VolumeKind::Pascal);
        Assert::AreEqual (24, partitions[23].index);
    }


    TEST_METHOD (PartitionPastTheEnd_IsDamaged_AndCutToTheStore)
    {
        static constexpr uint32_t  kStoreBlocks = 37000;

        vector<Byte>       bytes   = BuildBytes (SiderImageBuilder::DefaultDrive());
        vector<Partition>  partitions;
        uint32_t           unit12  = 0x08E6 * kBlocksPerTrack;

        bytes.resize ((size_t) kStoreBlocks * kBlockBytes);

        Assert::IsTrue (DetectBytes (std::move (bytes), partitions) == PartitionLayoutKind::Sider);
        Assert::AreEqual (kDefaultCount, partitions.size());

        Assert::IsTrue (partitions.back().damaged);
        Assert::AreEqual (unit12, partitions.back().firstBlock);
        Assert::AreEqual (kStoreBlocks - unit12, partitions.back().blockCount);
        Assert::IsFalse (partitions[kDefaultPascal9 + 2].damaged);
    }


    TEST_METHOD (PascalUnit_UnreadableDirectory_IsDamaged_AndExtendsToTheNextUnit)
    {
        vector<Byte>       bytes     = BuildBytes (SiderImageBuilder::DefaultDrive());
        vector<Partition>  partitions;
        size_t             directory = ((size_t) 0x07CA * kBlocksPerTrack + 2) * kBlockBytes;
        size_t             unit10    = kDefaultPascal9 + 1;

        std::fill_n (bytes.begin() + (ptrdiff_t) directory, kBlockBytes, SiderImageBuilder::kFillByte);

        Assert::IsTrue (DetectBytes (std::move (bytes), partitions) == PartitionLayoutKind::Sider);
        Assert::AreEqual (kDefaultCount, partitions.size());

        Assert::IsTrue (partitions[unit10].damaged);
        Assert::IsTrue (partitions[unit10].volumeKind == VolumeKind::Pascal);
        Assert::AreEqual (std::string ("Pascal unit 10"), partitions[unit10].name);
        Assert::AreEqual ((uint32_t) 0x07CA * kBlocksPerTrack, partitions[unit10].firstBlock);
        Assert::AreEqual ((uint32_t) (0x0858 - 0x07CA) * kBlocksPerTrack, partitions[unit10].blockCount);
        Assert::IsFalse (partitions[kDefaultPascal9].damaged);
    }


    TEST_METHOD (LastPascalUnit_UnreadableDirectory_ExtendsToTheAlternateTracks)
    {
        vector<Byte>       bytes     = BuildBytes (SiderImageBuilder::VariantDrive());
        vector<Partition>  partitions;
        uint32_t           unit12    = 0x0690 * kBlocksPerTrack;
        size_t             directory = ((size_t) unit12 + 2) * kBlockBytes;

        std::fill_n (bytes.begin() + (ptrdiff_t) directory, kBlockBytes, SiderImageBuilder::kFillByte);

        Assert::IsTrue (DetectBytes (std::move (bytes), partitions) == PartitionLayoutKind::Sider);
        Assert::AreEqual (kVariantCount, partitions.size());

        Assert::IsTrue (partitions.back().damaged);
        Assert::AreEqual (std::string ("Pascal unit 12"), partitions.back().name);
        Assert::AreEqual ((kDriveTracks - kAlternateTracks) * kBlocksPerTrack - unit12, partitions.back().blockCount);
    }


    TEST_METHOD (Recognize_StoreBelowTheSystemArea_IsNotSider)
    {
        vector<Byte>  bytes = BuildBytes (SiderImageBuilder::DefaultDrive());

        bytes.resize ((size_t) (kFirstDosBlock - 1) * kBlockBytes);

        AssertNotSider (std::move (bytes));
    }


    TEST_METHOD (Recognize_NoBootText_IsNotSider)
    {
        vector<Byte>  bytes = BuildBytes (SiderImageBuilder::DefaultDrive());

        bytes[SiderImageBuilder::kBootTextOffset + 1] = 'X';

        AssertNotSider (std::move (bytes));
    }


    TEST_METHOD (Recognize_TotalBelowSmallVolumes_IsNotSider)
    {
        vector<Byte>  bytes = BuildBytes (SiderImageBuilder::DefaultDrive());

        bytes[kTable + kOffTotalVolumes] = (Byte) (bytes[kTable + kOffSmallVolumes] - 1);

        AssertNotSider (std::move (bytes));
    }


    //  Byte $01 of the table is byte $00 EOR $A5, as the card ROM checks it.
    TEST_METHOD (Recognize_CheckByteMatchingTheSmallVolumeCount_IsSider)
    {
        static constexpr Byte  kSmallVolumes = 5;



        vector<Byte>       bytes = BuildBytes (SiderImageBuilder::DefaultDrive());
        vector<Partition>  partitions;



        bytes[kTable + kOffSmallVolumes] = kSmallVolumes;
        bytes[kTable + kOffCheckByte]    = (Byte) (kSmallVolumes ^ kCheckMask);

        Assert::IsTrue (DetectBytes (std::move (bytes), partitions) == PartitionLayoutKind::Sider);
    }


    TEST_METHOD (Recognize_CheckByteNotMatchingTheSmallVolumeCount_IsNotSider)
    {
        vector<Byte>  bytes = BuildBytes (SiderImageBuilder::DefaultDrive());

        Assert::AreEqual ((int) (bytes[kTable + kOffSmallVolumes] ^ kCheckMask), (int) bytes[kTable + kOffCheckByte], L"the built table has the check byte");

        bytes[kTable + kOffCheckByte] ^= 1;

        AssertNotSider (std::move (bytes));
    }


    TEST_METHOD (Recognize_HeadsOutOfRange_IsNotSider)
    {
        vector<Byte>  none = BuildBytes (SiderImageBuilder::DefaultDrive());
        vector<Byte>  nine = none;

        none[kTable + kOffHeads] = 0;
        nine[kTable + kOffHeads] = 9;

        AssertNotSider (std::move (none));
        AssertNotSider (std::move (nine));
    }


    TEST_METHOD (Recognize_NoDosVtocInVolumeOne_IsNotSider)
    {
        vector<Byte>  bytes = BuildBytes (SiderImageBuilder::DefaultDrive());

        bytes[kVtocSector * kSectorBytes + kVtocOffTracks] = 50;

        AssertNotSider (std::move (bytes));
    }


    TEST_METHOD (GetLayoutName_Sider)
    {
        Assert::AreEqual ("Sider", PartitionLayout::GetLayoutName (PartitionLayoutKind::Sider));
    }
};
