#include "Pch.h"

#include "../EhmTestHelper.h"
#include "FakeDiskFileIo.h"
#include "PartitionCard.h"
#include "SiderImageBuilder.h"
#include "CassoExplorer/Model/DiskOperations.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/Archives/ContainerDiskFileIo.h"
#include "Devices/Disk/Archives/ContainerPath.h"
#include "Devices/Disk/MemoryBlockStore.h"
#include "Devices/Disk/Partitions/PartitionAccess.h"
#include "Devices/Disk/Partitions/PartitionLayout.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/VolumeImage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionVolumeTests
//
//  The volumes in the partitions of Sider drives built in memory: each one
//  lists through Casso Explorer's disk operations, and a file is written to
//  each kind.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PartitionVolumeTests)
{
public:

    static constexpr const char *  kSiderPath = "C:\\Disks\\drive.sider";
    static constexpr const char *  kHdvPath   = "C:\\Disks\\drive.hdv";
    static constexpr const char *  kFileName  = "CASSO";
    static constexpr Word          kLoad      = 0x2000;



    //  The 10 MB drive as the installer's default sizes lay it out, from
    //  docs/file-formats/sider-layout.md.
    static SiderDriveDescription Make10MbDrive()
    {
        SiderDriveDescription  drive;



        drive.heads           = 2;
        drive.alternateTracks = 12;
        drive.smallDosVolumes = 8;
        drive.largeDosVolumes = 3;

        drive.cpm[0] = SiderImageBuilder::MakeCpm (0x012F, 323);
        drive.cpm[1] = SiderImageBuilder::MakeCpm (0x012F, 399);
        drive.cpm[2] = SiderImageBuilder::MakeCpm (0x012F, 475);
        drive.cpm[3] = SiderImageBuilder::MakeCpm (0x012F, 551);

        drive.prodosFirstTrack = { 628, 780 };
        drive.prodosBlocks     = { 2432, 2432 };

        drive.pascalFirstTrack = { 933, 1002, 1071, 1140 };
        drive.pascalBlocks     = { 1104, 1104, 1104, 1136 };

        return drive;
    }



    //  A drive with one partition or two of each kind, small enough to
    //  read whole for every write.
    static SiderDriveDescription MakeSmallDrive()
    {
        SiderDriveDescription  drive;



        drive.cylinders       = 128;
        drive.smallDosVolumes = 1;
        drive.largeDosVolumes = 1;

        drive.cpm[0] = SiderImageBuilder::MakeCpm (0x012F, 110);

        drive.prodosFirstTrack = { 200, 0 };
        drive.prodosBlocks     = { 1600, 0 };

        drive.pascalFirstTrack = { 320, 400, SiderDriveDescription::kAbsentTrack, SiderDriveDescription::kAbsentTrack };
        drive.pascalBlocks     = { 1104, 1104, 0, 0 };

        return drive;
    }



    //  The drive as a file, and its partitions.
    static void SeedDrive (const SiderDriveDescription & drive, const char * path, FakeDiskFileIo & io, std::vector<PartitionEntry> & outEntries)
    {
        std::vector<Byte>    bytes;
        PartitionLayoutKind  kind  = PartitionLayoutKind::None;



        AssertSucceeded (SiderImageBuilder::Build (drive, bytes));
        AssertSucceeded (PartitionAccess::List (bytes, path, kind, outEntries));

        Assert::IsTrue (kind == PartitionLayoutKind::Sider);

        io.stamps[path] = FileStamp { bytes.size(), 100 };
        io.files[path]  = std::move (bytes);
    }



    //  A partition's path in an image, as Casso Explorer's tree opens it.
    static std::string MakePartitionPath (const char * image, const PartitionEntry & entry)
    {
        return std::string (image) + ContainerPath::kPathSeparator + entry.step;
    }



    //  Every partition of a drive lists, as the kind of volume in its
    //  table entry.
    static void CheckEveryPartitionLists (const SiderDriveDescription & drive, const char * path, size_t partitions)
    {
        FakeDiskFileIo               disk;
        ContainerDiskFileIo          io (disk);
        DiskOperations               ops (io);
        std::vector<PartitionEntry>  entries;



        SeedDrive (drive, path, disk, entries);

        Assert::AreEqual (partitions, entries.size());

        for (const PartitionEntry & entry : entries)
        {
            VolumeListing           listing;
            VolumeKind              found  = VolumeKind::Unknown;
            DiskOperations::Result  result = ops.List (MakePartitionPath (path, entry), listing, found);

            Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (entry.step + ": " + result.message).c_str());
            Assert::IsTrue (found == entry.partition.volumeKind, TextEncoding::NarrowToWide (entry.step).c_str());
            Assert::IsTrue (listing.freeUnits > 0, TextEncoding::NarrowToWide (entry.step).c_str());
        }
    }



    //  Half of an OzDOS disk is one DOS volume of 400K, not a partitioned
    //  disk.
    TEST_METHOD (OzDosHalf_IsOneVolumeAndNotPartitioned)
    {
        std::vector<Byte>       half       = PartitionCard::MakeDos (50, 32);
        std::vector<Partition>  partitions;
        PartitionLayoutKind     found      = PartitionLayoutKind::UniDos;
        MemoryBlockStore        store (half);



        AssertSucceeded (PartitionLayout::Detect (store, found, partitions));

        Assert::IsTrue (found == PartitionLayoutKind::None);
        Assert::IsTrue (partitions.empty());
        Assert::IsTrue (VolumeImage::DetectFilesystem (half) == VolumeKind::Dos33);
    }



    TEST_METHOD (Sider10MbDrive_EveryPartitionIsListed)
    {
        CheckEveryPartitionLists (Make10MbDrive(), kSiderPath, 8 + 3 + 4 + 2 + 4);
    }



    TEST_METHOD (SiderVariantDrive_EveryPartitionIsListed)
    {
        CheckEveryPartitionLists (SiderImageBuilder::VariantDrive(), kSiderPath, 17 + 4 + 2 + 4);
    }



    //  A .hdv that is a Sider drive opens as one, by its content.
    TEST_METHOD (SiderDriveAsHdv_EveryPartitionIsListed)
    {
        CheckEveryPartitionLists (MakeSmallDrive(), kHdvPath, 1 + 1 + 1 + 1 + 2);
    }



    //  The files are all read after the last write, so a write to one
    //  partition that changed another fails the test.
    TEST_METHOD (SiderDrive_FileWrittenToEachKindOfPartition_ReadsBackIdentical)
    {
        struct Target
        {
            VolumeKind    kind       = VolumeKind::Unknown;
            const char  * name       = nullptr;
            Byte          type       = 0;
            bool          isLoadable = false;
        };

        struct WrittenFile
        {
            std::string  partition;
            std::string  name;
            FilePayload  payload;
        };

        static constexpr Target  kTargets[] =
        {
            { VolumeKind::Dos33,  kFileName,    Dos33Volume::kTypeBinary,  true  },
            { VolumeKind::Cpm,    "CASSO.BIN",  0,                         false },
            { VolumeKind::ProDos, kFileName,    ProDosVolume::kTypeBinary, true  },
            { VolumeKind::Pascal, "CASSO.DATA", PascalVolume::kKindData,   false },
        };

        constexpr size_t  kPayloadBytes = 5120;                   // a CP/M file's length is a multiple of 128 bytes

        FakeDiskFileIo               disk;
        ContainerDiskFileIo          io (disk);
        DiskOperations               ops (io);
        DiskOperations::Result       result;
        std::vector<PartitionEntry>  entries;
        std::vector<Byte>            before;
        std::vector<WrittenFile>     written;



        SeedDrive (MakeSmallDrive(), kSiderPath, disk, entries);
        before = disk.files[kSiderPath];

        for (const Target & target : kTargets)
        {
            //  The last partition of the kind: the large DOS 3.3 volume,
            //  and the second Pascal unit.
            auto         entry   = std::find_if (entries.rbegin(), entries.rend(), [&target] (const PartitionEntry & each) { return each.partition.volumeKind == target.kind; });
            FilePayload  payload = PartitionCard::MakePayload (kPayloadBytes, (Byte) (0x11 + written.size()));

            Assert::IsTrue (entry != entries.rend(), L"the drive has a partition of the kind");

            payload.type           = target.type;
            payload.loadAddress    = kLoad;
            payload.hasLoadAddress = target.isLoadable;

            written.push_back ({ MakePartitionPath (kSiderPath, *entry), target.name, payload });

            result = ops.WritePayload (written.back().partition, target.name, payload);
            Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (result.message).c_str());
        }

        Assert::AreEqual (std::size (kTargets), written.size());
        Assert::IsTrue   (disk.files[kSiderPath] != before, L"the writes are in the drive's file");

        for (const WrittenFile & file : written)
        {
            DiskOperations  reread (io);
            FilePayload     back;

            result = reread.Read (file.partition, file.name, back);

            Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (result.message).c_str());
            Assert::IsTrue (file.payload.bytes == back.bytes, TextEncoding::NarrowToWide (file.partition).c_str());
        }
    }
};
