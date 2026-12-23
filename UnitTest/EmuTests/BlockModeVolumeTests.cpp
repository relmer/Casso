#include "Pch.h"

#include "../EhmTestHelper.h"
#include "BlockVolumeBuilder.h"
#include "FakeDiskFileIo.h"
#include "PartitionCard.h"
#include "ProDosVolumeFixtures.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/BlockBuffer.h"
#include "Devices/Disk/BlockImage.h"
#include "Devices/Disk/FilePath.h"
#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Devices/Disk/Inspector/Blocks/BlockRepair.h"
#include "Machines/Apple2/Common/Dos33Geometry.h"
#include "Machines/Apple2/Common/HfsVolume.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/VolumeIntegrityReport.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockModeVolumeTests
//
//  The disk inspector's block mode over ProDOS, HFS, partitioned and 800K
//  DOS images built in memory: every block the volume's integrity pass
//  counts as used has a structure on the map, every block with a structure
//  has fields, every file in the catalog is on the map, and a step to a
//  block of a 32 MB volume or a card's partition reads a few blocks.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockModeVolumeTests)
{
public:

    static constexpr size_t        kBlockBytes    = 512;
    static constexpr size_t        kHalfBytes     = 256;
    static constexpr uint32_t      kDiskBlocks    = 1600;
    static constexpr uint32_t      kFloppyBlocks  = 280;
    static constexpr int           kDosTracks     = 50;
    static constexpr int           kDosSectors    = 32;
    static constexpr int64_t       kTime          = 1'700'000'000;
    static constexpr const char *  kImage         = "image.po";

    //  A step to a block reads the run of blocks around it.
    static constexpr uint64_t      kMaxStepBytes  = BlockInspectorModel::kReadAheadBlocks * kBlockBytes;
    static constexpr uint32_t      kSteps         = 50;
    static constexpr uint32_t      kStepBlocks    = 7919;



    static void OpenModel (std::vector<Byte> bytes, FakeDiskFileIo & io, BlockInspectorModel & model)
    {
        std::unique_ptr<BlockImageFile>  file;
        std::wstring                     error;



        io.stamps[kImage] = { bytes.size(), kTime };
        io.files[kImage]  = std::move (bytes);

        AssertSucceeded (BlockImageFile::Open (io, kImage, file, error));
        AssertSucceeded (model.Open (std::move (file)));
    }



    //  Every block that isn't free has fields.
    static void CheckEveryUsedBlockAnnotated (BlockInspectorModel & model)
    {
        BlockInspectorModel::Block  bytes   = {};
        vector<BlockField>          fields;
        SectorRole                  role    = SectorRole::Free;
        size_t                      checked = 0;
        uint32_t                    block   = 0;



        for (block = 0; block < model.GetBlockCount(); block++)
        {
            role = model.GetRole (block);

            if (role == SectorRole::Free || role == SectorRole::AllocatedUnowned)
            {
                continue;
            }

            AssertSucceeded (model.ReadBlock (block, bytes));
            model.GetFields (block, bytes, fields);

            Assert::IsFalse (fields.empty(), std::format (L"block {} has no fields", block).c_str());
            checked++;
        }

        Assert::IsTrue (checked > 0);
    }



    //  Compares the map's structures with the volume's integrity report: a unit
    //  the report counts as used has a structure on the map, and one it
    //  doesn't, doesn't. A unit is a block, or for HFS an allocation block.
    static void CheckMapAgreesWithReport (const BlockMap & map, const VolumeIntegrityReport & report)
    {
        uint32_t  block    = 0;
        uint32_t  unit     = 0;
        size_t    claimed  = 0;
        bool      isMapped = false;



        Assert::IsTrue (report.GetUnitCount() > 0);

        for (block = 0; block < map.GetBlockCount(); block++)
        {
            if (map.fileSystem == BlockFileSystem::Hfs && block < map.allocationStart)
            {
                continue;
            }

            unit = map.fileSystem == BlockFileSystem::Hfs ? (block - map.allocationStart) / map.blocksPerAllocation : block;

            if (unit >= report.GetUnitCount())
            {
                continue;
            }

            isMapped = map.blocks[block].structure != BlockStructure::None;
            claimed += isMapped ? 1 : 0;

            Assert::AreEqual (report.IsClaimed (unit), isMapped, std::format (L"block {}, unit {}", block, unit).c_str());
        }

        Assert::IsTrue (claimed > 0);
    }



    static void CheckFilesOnMap (const BlockMap & map, const VolumeListing & listing, size_t files)
    {
        Assert::AreEqual (files, listing.entries.size());

        for (const FileEntry & entry : listing.entries)
        {
            std::wstring  name = TextEncoding::Utf8ToWide (entry.name);
            bool          isOn = std::any_of (map.files.begin(), map.files.end(), [&] (const std::wstring & path) { return path == name || path.ends_with (L"/" + name); });

            Assert::IsTrue (isOn, (L"file on the map: " + name).c_str());
        }
    }



    //  A 32-bit value of an Apple Partition Map, its high byte first.
    static void PutBigLong (vector<Byte> & bytes, size_t at, uint32_t value)
    {
        for (int i = 0; i < 4; i++)
        {
            bytes[at + i] = (Byte) (value >> (24 - 8 * i));
        }
    }



    //  A file written, and then its second data block made sparse: its index
    //  entry is 0, the block is free, and the entry's block count is one
    //  less.
    static void WriteSparseFile (vector<Byte> & ioImage, LPCSTR name)
    {
        constexpr size_t  kFileBlocks = 5;

        VolumeListing  listing;
        int            slot     = 0;
        size_t         entry    = 0;
        size_t         index    = 0;
        uint32_t       sparse   = 0;



        BlockVolumeBuilder::WriteProDos (ioImage, name, BlockVolumeBuilder::MakePayload (kFileBlocks * kBlockBytes, 1));
        AssertSucceeded (ProDosVolume (ioImage).Enumerate (listing));

        slot  = (int) listing.entries.size();
        entry = ProDosVolumeFixtures::kDirKeyBlock * kBlockBytes + ProDosVolumeFixtures::EntryOffset (slot);
        index = (size_t) (ioImage[entry + ProDosVolumeFixtures::kEntOffKeyPointer] | (ioImage[entry + ProDosVolumeFixtures::kEntOffKeyPointer + 1] << 8)) * kBlockBytes;

        sparse = ioImage[index + 1] | (ioImage[index + ProDosVolumeFixtures::kPointersPerIndex + 1] << 8);
        Assert::AreNotEqual (0u, sparse);

        ioImage[index + 1]                                           = 0;
        ioImage[index + ProDosVolumeFixtures::kPointersPerIndex + 1] = 0;
        ioImage[entry + ProDosVolumeFixtures::kEntOffBlocksUsed]--;

        ioImage[ProDosSkeleton::GetBitmapByteOffset (ioImage, sparse)] |= (Byte) (0x80 >> (sparse & 7));
    }



    //  A ProDOS volume with DOS Master's 140K DOS volumes at its end, in
    //  blocks the bitmap marks used and no file has.
    static vector<Byte> MakeDosMaster (uint32_t dosVolumes)
    {
        vector<Byte>  bytes = PartitionCard::MakeProDos (kDiskBlocks, "MASTER");
        vector<Byte>  dos   = PartitionCard::MakeDos (35, 16);
        uint32_t      first = kDiskBlocks - dosVolumes * kFloppyBlocks;
        uint32_t      block = 0;



        for (block = first; block < kDiskBlocks; block++)
        {
            bytes[ProDosSkeleton::GetBitmapByteOffset (bytes, block)] &= (Byte) ~(0x80 >> (block & 7));
        }

        for (block = first; block < kDiskBlocks; block += kFloppyBlocks)
        {
            PartitionCard::Place (bytes, block, dos);
        }

        return bytes;
    }



    //  An Apple Partition Map with one ProDOS partition: a driver descriptor,
    //  the map's entry for itself, and the partition's.
    static vector<Byte> MakePartitionMapDisk (const vector<Byte> & volume)
    {
        constexpr uint32_t  kFirst   = 64;
        constexpr uint32_t  kEntries = 2;

        uint32_t      blocks = (uint32_t) (volume.size() / kBlockBytes);
        vector<Byte>  disk ((size_t) (kFirst + blocks) * kBlockBytes, 0);

        auto  putText = [&disk] (size_t at, const char * text) { std::copy (text, text + strlen (text), disk.begin() + (ptrdiff_t) at); };



        disk[0] = 'E';
        disk[1] = 'R';
        disk[2] = 0x02;
        PutBigLong (disk, 4, kFirst + blocks);

        for (uint32_t entry = 1; entry <= kEntries; entry++)
        {
            putText (entry * kBlockBytes, "PM");
            PutBigLong (disk, entry * kBlockBytes + 4, kEntries);
        }

        PutBigLong (disk, kBlockBytes + 8, 1);
        PutBigLong (disk, kBlockBytes + 12, kFirst - 1);
        putText (kBlockBytes + 16, "Apple");
        putText (kBlockBytes + 48, "Apple_partition_map");

        PutBigLong (disk, 2 * kBlockBytes + 8, kFirst);
        PutBigLong (disk, 2 * kBlockBytes + 12, blocks);
        putText (2 * kBlockBytes + 16, "Master");
        putText (2 * kBlockBytes + 48, "Apple_PRODOS");

        PartitionCard::Place (disk, kFirst, volume);

        return disk;
    }



    //  Two DOS volumes on an 800K disk in OzDOS's layout, one in each half
    //  of every block.
    static vector<Byte> MakeOzDosDisk()
    {
        vector<Byte>  volume = PartitionCard::MakeDos (kDosTracks, kDosSectors);
        vector<Byte>  bytes ((size_t) kDiskBlocks * kBlockBytes, 0);



        for (size_t block = 0; block < kDiskBlocks; block++)
        {
            for (size_t half = 0; half < 2; half++)
            {
                std::copy_n (volume.begin() + (ptrdiff_t) (block * kHalfBytes), kHalfBytes, bytes.begin() + (ptrdiff_t) (block * kBlockBytes + half * kHalfBytes));
            }
        }

        return bytes;
    }



    //  UniDOS's layout with the first volume's catalog on sector 15, as
    //  AmDOS has it.
    static vector<Byte> MakeAmDosDisk()
    {
        vector<Byte>   bytes    = PartitionCard::MakeUniDosDisk();
        Dos33Geometry  geometry = Dos33Geometry::Make (kDosTracks, kDosSectors);



        bytes[geometry.GetSectorOffset (Dos33Geometry::kVtocTrack, 0) + Dos33Geometry::kVtocOffCatalogSector] = 15;

        return bytes;
    }



    //  Steps spread over the image, each one everything the window reads for
    //  the block, read a run of blocks and never the whole file.
    static void CheckStepsReadAFewBlocks (BlockInspectorModel & model, FakeDiskFileIo & io)
    {
        BlockInspectorModel::Block  bytes      = {};
        vector<BlockField>          fields;
        uint64_t                    before     = 0;
        uint64_t                    most       = 0;
        int                         wholeReads = io.wholeReads;



        for (uint32_t i = 0; i < kSteps; i++)
        {
            uint32_t  block = (uint32_t) (((uint64_t) i * kStepBlocks) % model.GetBlockCount());

            before = io.bytesReadAt;

            model.SelectBlock (block);
            AssertSucceeded (model.ReadBlock (block, bytes));
            model.GetFields (block, bytes, fields);
            (void) model.GetRole (block);

            most = std::max (most, io.bytesReadAt - before);
        }

        Assert::IsTrue   (most > 0, L"the steps read the file");
        Assert::IsTrue   (most <= kMaxStepBytes, std::format (L"a step read {} bytes", most).c_str());
        Assert::AreEqual (wholeReads, io.wholeReads);
    }



    TEST_METHOD (ProDosSparseFile_MapAgreesWithTheCatalog)
    {
        vector<Byte>           bytes  = BlockVolumeBuilder::MakeProDos ({});
        FakeDiskFileIo         io;
        BlockInspectorModel    model;
        uint32_t               inner  = 0;
        VolumeIntegrityReport  report;
        VolumeListing          listing;



        WriteSparseFile (bytes, "SPARSE");
        OpenModel (bytes, io, model);

        AssertSucceeded (ProDosVolume (bytes).BuildIntegrityReport (report));
        AssertSucceeded (ProDosVolume (bytes).Enumerate (listing));

        CheckMapAgreesWithReport (*model.FindMap (0, inner), report);
        CheckFilesOnMap (*model.FindMap (0, inner), listing, 3);
        CheckEveryUsedBlockAnnotated (model);
        Assert::IsTrue (BlockRepair::GetVerdict (*model.FindMap (0, inner)) == FileSystemVerdict::Ok, L"a sparse block isn't damage");
    }



    TEST_METHOD (Hfs_MapAgreesWithTheCatalog)
    {
        vector<Byte>           bytes  = BlockVolumeBuilder::MakeHfs ({});
        FakeDiskFileIo         io;
        BlockInspectorModel    model;
        uint32_t               inner  = 0;
        VolumeIntegrityReport  report;
        VolumeListing          listing;
        const BlockMap       * map    = nullptr;



        OpenModel (bytes, io, model);

        map = model.FindMap (0, inner);

        Assert::IsTrue (map->fileSystem == BlockFileSystem::Hfs);

        AssertSucceeded (HfsVolume (bytes).BuildIntegrityReport (report));
        AssertSucceeded (HfsVolume (bytes).Enumerate (listing));

        CheckMapAgreesWithReport (*map, report);
        CheckFilesOnMap (*map, listing, 2);
        CheckEveryUsedBlockAnnotated (model);
    }



    //  The card's third partition has no file system, so its band has no
    //  volume.
    TEST_METHOD (Card_HasABandForEachPartitionAndAVolumeForEachFileSystem)
    {
        vector<Byte>         card    = PartitionCard::MakeCard();
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        size_t               volumes = 0;



        card.resize ((size_t) PartitionCard::kCardBlocks * kBlockBytes);
        OpenModel (card, io, model);

        Assert::AreEqual ((size_t) 3, model.GetBands().size());

        for (const BlockBand & band : model.GetBands())
        {
            volumes += band.volume >= 0 ? 1 : 0;
        }

        Assert::AreEqual (PartitionCard::kFirstStart,   model.GetBands()[0].first);
        Assert::AreEqual (PartitionCard::kSecondStart,  model.GetBands()[1].first);
        Assert::AreEqual (PartitionCard::kSecondBlocks, model.GetBands()[1].count);
        Assert::AreEqual ((size_t) 2, volumes);

        CheckEveryUsedBlockAnnotated (model);
    }



    //  The DOS volumes are found in a ProDOS volume that is the whole image
    //  and in one that is a partition of a hard disk.
    TEST_METHOD (DosMasterAndPartitionMap_ListTheProDosVolumeAroundTheDosVolumes)
    {
        constexpr uint32_t  kDosVolumes = 3;

        vector<Byte>  master   = MakeDosMaster (kDosVolumes);
        vector<Byte>  images[] = { master, MakePartitionMapDisk (master) };



        for (const vector<Byte> & image : images)
        {
            FakeDiskFileIo       io;
            BlockInspectorModel  model;
            uint32_t             dos    = 0;
            size_t               nested = 0;

            OpenModel (image, io, model);

            Assert::IsTrue (model.GetVolumeMap (0).fileSystem == BlockFileSystem::ProDos);
            Assert::IsTrue (BlockRepair::GetVerdict (model.GetVolumeMap (0)) == FileSystemVerdict::Ok, L"the DOS volumes' blocks are in use, not in no file");

            for (int volume = 0; volume < model.GetVolumeCount(); volume++)
            {
                dos += model.GetVolumeMap (volume).fileSystem == BlockFileSystem::Dos33 ? 1 : 0;
            }

            Assert::AreEqual (kDosVolumes, dos);

            //  The partitions at the top don't overlap: a volume inside a
            //  partition is nested in it.
            for (const BlockBand & a : model.GetBands())
            {
                nested += a.isNested ? 1 : 0;

                for (const BlockBand & b : model.GetBands())
                {
                    bool  isDrawn   = !a.isNested && !b.isNested && &a != &b;
                    bool  isOverlap = a.first < b.first + b.count && b.first < a.first + a.count;

                    Assert::IsFalse (isDrawn && isOverlap, std::format (L"{} overlaps {}", a.label, b.label).c_str());
                }
            }

            Assert::AreEqual ((size_t) kDosVolumes, nested);
        }
    }



    TEST_METHOD (Dos800K_HasTwoSectorVolumesWithTheirVtocs)
    {
        const std::pair<LPCWSTR, vector<Byte>>  images[] =
        {
            { L"UniDOS", PartitionCard::MakeUniDosDisk() },
            { L"AmDOS",  MakeAmDosDisk()                 },
            { L"OzDOS",  MakeOzDosDisk()                 },
        };



        for (const auto & [name, image] : images)
        {
            FakeDiskFileIo              io;
            BlockInspectorModel         model;
            BlockInspectorModel::Block  block = {};
            vector<BlockField>          fields;
            size_t                      vtocs = 0;
            uint32_t                    at    = 0;

            OpenModel (image, io, model);

            Assert::AreEqual ((size_t) 2, model.GetBands().size(), name);

            for (at = 0; at < model.GetBlockCount(); at++)
            {
                AssertSucceeded (model.ReadBlock (at, block));
                model.GetFields (at, block, fields);

                vtocs += (size_t) std::count_if (fields.begin(), fields.end(), [] (const BlockField & field) { return field.label.ends_with (L"VTOC: tracks") && field.value == L"$32"; });
            }

            Assert::AreEqual ((size_t) 2, vtocs, name);
            CheckEveryUsedBlockAnnotated (model);
        }
    }



    TEST_METHOD (Card_AStepToAPartitionsBlockReadsAFewBlocks)
    {
        vector<Byte>         card  = PartitionCard::MakeCard();
        FakeDiskFileIo       io;
        BlockInspectorModel  model;



        card.resize ((size_t) PartitionCard::kCardBlocks * kBlockBytes);
        OpenModel (card, io, model);

        Assert::IsTrue (model.GetBands().size() > 1);

        CheckStepsReadAFewBlocks (model, io);
    }



    TEST_METHOD (ProDos32Mb_AStepReadsAFewBlocks)
    {
        constexpr size_t  k32MBBlocks = 65535;
        constexpr size_t  kFileBytes  = 200'000;

        vector<Byte>         bytes (k32MBBlocks * kBlockBytes, 0);
        FakeDiskFileIo       io;
        BlockInspectorModel  model;



        AssertSucceeded (ProDosSkeleton::Write (bytes, "BIG"));

        {
            BlockImage   image (bytes);
            BlockBuffer  written;

            AssertSucceeded (ProDosVolume (image).Write (FilePath::Parse ("FILE"), BlockVolumeBuilder::MakePayload (kFileBytes, 1), written));

            for (const auto & [block, data] : written.GetTouchedBlocks())
            {
                std::copy (data.begin(), data.end(), bytes.begin() + (ptrdiff_t) (block * kBlockBytes));
            }
        }

        OpenModel (std::move (bytes), io, model);
        CheckStepsReadAFewBlocks (model, io);
    }
};
