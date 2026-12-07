#include "Pch.h"

#include "EhmTestHelper.h"
#include "FixtureProvider.h"
#include "Core/TextEncoding.h"
#include "CassoExplorer/Model/DiskOperations.h"
#include "Devices/Disk/Archives/ContainerDiskFileIo.h"
#include "Devices/Disk/Archives/ContainerPath.h"
#include "Devices/Disk/Archives/GzipFile.h"
#include "Devices/Disk/FilePath.h"
#include "Devices/Disk/MemoryBlockStore.h"
#include "Devices/Disk/Partitions/PartitionAccess.h"
#include "Devices/Disk/Partitions/PartitionLayout.h"
#include "Machines/Apple2/Common/Dos33Geometry.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/IVolume.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Seams/RawDevice/Win32RawDevice.h"
#include "Seams/Win32DiskFileIo.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionTests
//
//  CiderPress II's partitioned disks, compared with the volumes and free
//  space its catalog lists for each. The disks come from
//  scripts/FetchCiderPressTestFiles.ps1; each test is skipped when its disk
//  is absent.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PartitionTests)
{
public:

    static constexpr const char *  kRoot = "CiderPress";

    static bool OpenImage (const std::string & image, std::vector<Byte> & outBytes)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  bytes;
        std::string        name;
        std::string        error;
        HRESULT            hrOpen = S_OK;



        hrOpen = fixtures.OpenFixture (std::string (kRoot) + "/" + image, bytes);

        if (FAILED (hrOpen))
        {
            Logger::WriteMessage (std::format ("SKIPPED: {} is not on this machine; run scripts/FetchCiderPressTestFiles.ps1\n", image).c_str());
            return false;
        }

        if (GzipFile::IsGzip (bytes))
        {
            AssertSucceeded (GzipFile::Expand (bytes, outBytes, name, error), TextEncoding::Utf8ToWide (error).c_str());
        }
        else
        {
            outBytes = std::move (bytes);
        }

        return true;
    }

    //  The free units of every partition, in the order of the list.
    static void ExpectPartitions (const std::string            & image,
                                  PartitionLayoutKind            layout,
                                  VolumeKind                     kind,
                                  const std::vector<uint32_t>  & freeUnits)
    {
        std::vector<Byte>       bytes;
        std::vector<Partition>  partitions;
        PartitionLayoutKind     found = PartitionLayoutKind::None;
        std::string             listed;
        size_t                  i     = 0;



        if (!OpenImage (image, bytes))
        {
            return;
        }

        MemoryBlockStore  store (std::move (bytes));

        AssertSucceeded (PartitionLayout::Detect (store, found, partitions));

        for (i = 0; i < partitions.size(); i++)
        {
            std::vector<Byte>         sectors;
            std::unique_ptr<IVolume>  volume;
            VolumeListing             listing;

            AssertSucceeded (PartitionLayout::ReadPartition (store, partitions[i], sectors));

            volume = VolumeImage::CreateVolume (partitions[i].volumeKind, sectors);

            if (volume != nullptr)
            {
                AssertSucceeded (volume->Enumerate (listing));
            }

            listed += std::format ("{}: block {} count {} kind {} free {}\n",
                                   partitions[i].index,
                                   partitions[i].firstBlock,
                                   partitions[i].blockCount,
                                   (int) partitions[i].volumeKind,
                                   listing.freeUnits);

            if (i < freeUnits.size())
            {
                Assert::IsTrue (partitions[i].volumeKind == kind, TextEncoding::Utf8ToWide (listed).c_str());
                Assert::IsFalse (partitions[i].damaged);
                Assert::AreEqual (freeUnits[i], listing.freeUnits, TextEncoding::Utf8ToWide (listed).c_str());
            }
        }

        Logger::WriteMessage (listed.c_str());

        Assert::IsTrue (found == layout, TextEncoding::Utf8ToWide (listed).c_str());
        Assert::AreEqual (freeUnits.size(), partitions.size(), TextEncoding::Utf8ToWide (listed).c_str());
    }


    TEST_METHOD (MicroDrive120Mb_HasTenProDosVolumes)
    {
        ExpectPartitions ("microdrive/HD120MB.po.gz",
                          PartitionLayoutKind::MicroDrive,
                          VolumeKind::ProDos,
                          { 40944, 40944, 20469, 20469, 20469, 20469, 20469, 18421, 18165, 16549 });
    }


    TEST_METHOD (AmDosSample_HasTwoDosVolumes)
    {
        ExpectPartitions ("dos800/AmDOS-sample.po.gz", PartitionLayoutKind::AmDos, VolumeKind::Dos33, { 1513, 1534 });
    }


    TEST_METHOD (UniDosSample_HasTwoDosVolumes)
    {
        ExpectPartitions ("dos800/UniDOS-sample.po.gz", PartitionLayoutKind::UniDos, VolumeKind::Dos33, { 1502, 1534 });
    }


    TEST_METHOD (OzDosSample_HasTwoDosVolumesInHalfBlocks)
    {
        ExpectPartitions ("dos800/OzDOS-sample.po.gz", PartitionLayoutKind::OzDos, VolumeKind::Dos33, { 1534, 1534 });
    }


    TEST_METHOD (OzDosHalf_IsOneVolumeAndNotPartitioned)
    {
        ExpectPartitions ("dos800/OzDOS-half.do.gz", PartitionLayoutKind::None, VolumeKind::Dos33, {});
    }


    TEST_METHOD (DosMaster140x5_HasFiveDosVolumes)
    {
        ExpectPartitions ("dos.master/dm-140x5.po.gz", PartitionLayoutKind::DosMaster, VolumeKind::Dos33, { 526, 526, 526, 526, 526 });
    }


    TEST_METHOD (DosMaster160x5Plus_HasFiveDosVolumes)
    {
        ExpectPartitions ("dos.master/dm-160x5+.po.gz", PartitionLayoutKind::DosMaster, VolumeKind::Dos33, { 494, 606, 606, 606, 606 });
    }


    TEST_METHOD (DosMaster400x2Plus_HasTwoDosVolumes)
    {
        ExpectPartitions ("dos.master/dm-400x2+.po.gz", PartitionLayoutKind::DosMaster, VolumeKind::Dos33, { 1422, 1534 });
    }


    //  A DOS 3.3 volume and a ProDOS volume on one 140K disk. The free space
    //  and files are those of CiderPress II's catalog.
    TEST_METHOD (DosProDosHybrid_HasBothVolumes)
    {
        static constexpr const char *  kImage = "hybrid/dos-prodos.do";



        std::vector<Byte>         bytes;
        std::vector<Byte>         sectors;
        std::vector<VolumeKind>   kinds;
        std::unique_ptr<IVolume>  volume;
        SectorDecodeReport        report;
        VolumeListing             dosListing;
        VolumeListing             proDosListing;
        FilePayload               hello;



        if (!OpenImage (kImage, bytes))
        {
            return;
        }

        AssertSucceeded (VolumeImage::Load (bytes, kImage, sectors, report));

        VolumeImage::DetectFilesystems (sectors, kinds);

        Assert::AreEqual (size_t (2), kinds.size());
        Assert::IsTrue (kinds[0] == VolumeKind::Dos33);
        Assert::IsTrue (kinds[1] == VolumeKind::ProDos);

        volume = VolumeImage::CreateVolume (VolumeKind::Dos33, sectors);
        AssertSucceeded (volume->Enumerate (dosListing));
        AssertSucceeded (volume->Read (FilePath::Parse ("HELLO"), hello));

        volume = VolumeImage::CreateVolume (VolumeKind::ProDos, sectors);
        AssertSucceeded (volume->Enumerate (proDosListing));

        Assert::AreEqual (size_t (1), dosListing.entries.size());
        Assert::AreEqual (270u, dosListing.freeUnits);
        Assert::AreEqual (size_t (39), hello.bytes.size());
        Assert::AreEqual (size_t (4), proDosListing.entries.size());
        Assert::AreEqual (58u, proDosListing.freeUnits);
    }


    TEST_METHOD (DosProDosHybrid_FileWrittenToEachVolume_FilesOfTheOtherAreIntact)
    {
        static constexpr const char *  kImage = "hybrid/dos-prodos.do";



        std::vector<Byte>         bytes;
        std::vector<Byte>         sectors;
        std::vector<Byte>         withDos;
        std::vector<Byte>         withBoth;
        std::unique_ptr<IVolume>  volume;
        SectorDecodeReport        report;
        VolumeListing             listing;
        FilePayload               payload;
        FilePayload               before;
        FilePayload               after;



        if (!OpenImage (kImage, bytes))
        {
            return;
        }

        AssertSucceeded (VolumeImage::Load (bytes, kImage, sectors, report));

        payload.loadAddress    = 0x2000;
        payload.hasLoadAddress = true;
        payload.bytes.assign (20000, 0xA5);

        payload.type = Dos33Volume::kTypeBinary;
        volume       = VolumeImage::CreateVolume (VolumeKind::Dos33, sectors);
        AssertSucceeded (volume->Write (FilePath::Parse ("CASSO"), payload, withDos));

        payload.type = ProDosVolume::kTypeBinary;
        volume       = VolumeImage::CreateVolume (VolumeKind::ProDos, withDos);
        AssertSucceeded (volume->Write (FilePath::Parse ("CASSO"), payload, withBoth));

        volume = VolumeImage::CreateVolume (VolumeKind::ProDos, sectors);
        AssertSucceeded (volume->Enumerate (listing));

        for (const FileEntry & entry : listing.entries)
        {
            std::unique_ptr<IVolume>  edited = VolumeImage::CreateVolume (VolumeKind::ProDos, withBoth);

            AssertSucceeded (volume->Read (FilePath::Parse (entry.name), before));
            AssertSucceeded (edited->Read (FilePath::Parse (entry.name), after));

            Assert::IsTrue (before.bytes == after.bytes, TextEncoding::Utf8ToWide (entry.name).c_str());
        }

        volume = VolumeImage::CreateVolume (VolumeKind::Dos33, sectors);
        AssertSucceeded (volume->Read (FilePath::Parse ("HELLO"), before));

        volume = VolumeImage::CreateVolume (VolumeKind::Dos33, withBoth);
        AssertSucceeded (volume->Read (FilePath::Parse ("HELLO"), after));
        Assert::IsTrue (before.bytes == after.bytes);

        AssertSucceeded (volume->Read (FilePath::Parse ("CASSO"), after));
        Assert::IsTrue (payload.bytes == after.bytes);

        volume = VolumeImage::CreateVolume (VolumeKind::ProDos, withBoth);
        AssertSucceeded (volume->Read (FilePath::Parse ("CASSO"), after));
        Assert::IsTrue (payload.bytes == after.bytes);
    }


    //  A copy of a Sider reference image made by
    //  scripts/MakeSiderReferenceImages.ps1, in a new folder under the
    //  temporary folder, or empty when the image is absent. The copy has the
    //  extension given, .sider by default, and Casso Explorer opens it as a
    //  block image.
    static std::string  CopySiderImage (const char * file, const std::filesystem::path & folder, const char * extension = ".sider")
    {
        std::filesystem::path  reference = std::filesystem::path (__FILE__).parent_path() / "Fixtures" / "Sider" / file;
        std::filesystem::path  copy      = folder / std::filesystem::path (file).replace_extension (extension);



        if (!std::filesystem::exists (reference))
        {
            Logger::WriteMessage (std::format ("SKIPPED: {} is not on this machine; run scripts/MakeSiderReferenceImages.ps1\n", reference.string()).c_str());
            return std::string();
        }

        std::filesystem::remove_all (folder);
        std::filesystem::create_directories (folder);
        std::filesystem::copy_file (reference, copy);
        std::filesystem::permissions (copy, std::filesystem::perms::owner_write, std::filesystem::perm_options::add);

        return copy.string();
    }


    //  A file's path in one partition of an image, as Casso Explorer's tree
    //  opens it.
    static std::string  MakePartitionPath (const std::string & image, const PartitionEntry & entry)
    {
        return image + ContainerPath::kPathSeparator + entry.step;
    }


    //  Every partition of a Sider image lists through Casso Explorer's disk
    //  operations, and DOS 3.3 volume 1 lists the installer's utilities.
    static void  ExpectSiderListed (const char * file, const char * extension = ".sider")
    {
        std::filesystem::path        folder = std::filesystem::temp_directory_path() / std::format ("CassoSiderListed-{}{}", file, extension);
        std::string                  image  = CopySiderImage (file, folder, extension);
        std::vector<Byte>            bytes;
        std::vector<PartitionEntry>  entries;
        PartitionLayoutKind          kind   = PartitionLayoutKind::None;
        Win32DiskFileIo              disk;
        std::string                  listed;



        if (image.empty())
        {
            return;
        }

        ContainerDiskFileIo  io (disk);
        DiskOperations       ops (io);

        AssertSucceeded (disk.ReadAllBytes (image, bytes));
        AssertSucceeded (PartitionAccess::List (bytes, image, kind, entries));

        Assert::IsTrue (kind == PartitionLayoutKind::Sider);
        Assert::IsFalse (entries.empty());

        for (const PartitionEntry & entry : entries)
        {
            VolumeListing           listing;
            VolumeKind              found  = VolumeKind::Unknown;
            DiskOperations::Result  result = ops.List (MakePartitionPath (image, entry), listing, found);

            listed += std::format ("{}: kind {} files {}\n", PartitionAccess::GetLabel (entry, true), (int) found, listing.entries.size());

            Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (result.message + "\n" + listed).c_str());
            Assert::IsTrue (found == entry.partition.volumeKind, TextEncoding::NarrowToWide (listed).c_str());

            if (entry.partition.index == 1)
            {
                Assert::IsTrue (found == VolumeKind::Dos33, TextEncoding::NarrowToWide (listed).c_str());
                Assert::IsFalse (listing.entries.empty(), L"DOS 3.3 volume 1 has the installer's utilities");
            }
        }

        Logger::WriteMessage (listed.c_str());

        std::filesystem::remove_all (folder);
    }


    //  A file written into one partition of the copy reads back identical.
    static void  ExpectWriteReadsBack (DiskOperations & ops, const std::string & partition, const std::string & name, const FilePayload & payload)
    {
        DiskOperations::Result  result;
        FilePayload             back;



        result = ops.WritePayload (partition, name, payload);
        Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (result.message).c_str());

        result = ops.Read (partition, name, back);
        Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (result.message).c_str());
        Assert::IsTrue (payload.bytes == back.bytes, TextEncoding::NarrowToWide (std::format ("{} {}: {} bytes read back", partition, name, back.bytes.size())).c_str());
    }


    TEST_METHOD (SiderDefaultImage_EveryPartitionIsListed)
    {
        ExpectSiderListed ("default.raw");
    }


    TEST_METHOD (SiderDefault10MbImage_EveryPartitionIsListed)
    {
        ExpectSiderListed ("default-10mb.raw");
    }


    TEST_METHOD (SiderVariantImage_EveryPartitionIsListed)
    {
        ExpectSiderListed ("variant.raw");
    }


    //  A .hdv that is a Sider drive opens as one, by its content.
    TEST_METHOD (SiderDefaultImageAsHdv_EveryPartitionIsListed)
    {
        ExpectSiderListed ("default.raw", ".hdv");
    }


    //  A file is written to a large DOS 3.3 volume, a CP/M volume, /HARD1 and
    //  a Pascal unit of a copy of the default image, as a drop in Casso
    //  Explorer writes it. Each reads back identical after all are written.
    TEST_METHOD (SiderDefaultImage_FileWrittenToEachKindOfPartition_ReadsBackIdentical)
    {
        std::filesystem::path        folder      = std::filesystem::temp_directory_path() / "CassoSiderWritten";
        std::string                  image       = CopySiderImage ("default.raw", folder);
        std::vector<Byte>            bytes;
        std::vector<PartitionEntry>  entries;
        PartitionLayoutKind          kind        = PartitionLayoutKind::None;
        Win32DiskFileIo              disk;
        FilePayload                  payload;
        bool                         wroteDos    = false;
        bool                         wroteProDos = false;
        bool                         wroteCpm    = false;
        bool                         wrotePascal = false;
        int                          readBack    = 0;
        size_t                       i           = 0;



        if (image.empty())
        {
            return;
        }

        ContainerDiskFileIo  io (disk);
        DiskOperations       ops (io);

        AssertSucceeded (disk.ReadAllBytes (image, bytes));
        AssertSucceeded (PartitionAccess::List (bytes, image, kind, entries));

        //  A CP/M file's length is a multiple of 128 bytes.
        payload.bytes.resize (20480);

        for (i = 0; i < payload.bytes.size(); i++)
        {
            payload.bytes[i] = (Byte) (i * 7 + i / 256);
        }

        for (const PartitionEntry & entry : entries)
        {
            const Partition &  partition = entry.partition;
            std::string        path      = MakePartitionPath (image, entry);
            bool               isLarge   = partition.volumeKind == VolumeKind::Dos33 && partition.blockCount > PascalVolume::kUnitCount;
            bool               isHard1   = partition.volumeKind == VolumeKind::ProDos && entry.volumeName == "HARD1";

            if (isLarge && !wroteDos)
            {
                payload.type           = Dos33Volume::kTypeBinary;
                payload.loadAddress    = 0x2000;
                payload.hasLoadAddress = true;
                ExpectWriteReadsBack (ops, path, "CASSO", payload);
                wroteDos = true;
            }
            else if (isHard1)
            {
                payload.type           = ProDosVolume::kTypeBinary;
                payload.loadAddress    = 0x2000;
                payload.hasLoadAddress = true;
                ExpectWriteReadsBack (ops, path, "CASSO", payload);
                wroteProDos = true;
            }
            else if (partition.volumeKind == VolumeKind::Cpm && !wroteCpm)
            {
                payload.type           = 0;
                payload.hasLoadAddress = false;
                ExpectWriteReadsBack (ops, path, "CASSO.BIN", payload);
                wroteCpm = true;
            }
            else if (partition.volumeKind == VolumeKind::Pascal && !wrotePascal)
            {
                payload.type           = PascalVolume::kKindData;
                payload.hasLoadAddress = false;
                ExpectWriteReadsBack (ops, path, "CASSO.DATA", payload);
                wrotePascal = true;
            }
        }

        Assert::IsTrue (wroteDos && wroteProDos && wroteCpm && wrotePascal, L"the image has a large DOS 3.3 volume, /HARD1, a CP/M volume and a Pascal unit");

        //  Each file is read again from the image once every write is done,
        //  so a write to one partition that overwrote another is caught.
        for (const PartitionEntry & entry : entries)
        {
            DiskOperations          reread (io);
            DiskOperations::Result  result;
            FilePayload             back;
            std::string             path   = MakePartitionPath (image, entry);
            std::string             name   = (entry.partition.volumeKind == VolumeKind::Cpm)    ? "CASSO.BIN"
                                           : (entry.partition.volumeKind == VolumeKind::Pascal) ? "CASSO.DATA"
                                                                                                 : "CASSO";

            result = reread.Read (path, name, back);

            if (result.Succeeded())
            {
                Assert::IsTrue (payload.bytes == back.bytes, TextEncoding::NarrowToWide (path).c_str());
                readBack++;
            }
        }

        Assert::AreEqual (4, readBack);

        std::filesystem::remove_all (folder);
    }


    //  A 400K DOS 3.3 volume of the default image, copied out as an image
    //  file, lists as a DOS 3.3 volume with the files the partition lists. A
    //  140K DOS 3.3 image written to small volume 2 then lists its catalog
    //  there.
    TEST_METHOD (SiderDefaultImage_DosVolumeExtractedAndFloppyWritten_ListTheirFiles)
    {
        static constexpr uint32_t  kLargeBlocks  = 800;
        static constexpr size_t    kFloppyBytes  = 143360;
        static constexpr Byte      kFloppyVolume = 100;
        static constexpr int       kTracks       = 35;
        static constexpr int       kSectors      = 16;

        std::filesystem::path        folder    = std::filesystem::temp_directory_path() / "CassoSiderImages";
        std::string                  image     = CopySiderImage ("default.raw", folder);
        std::string                  extracted = (folder / "large.do").string();
        std::string                  floppy    = (folder / "floppy.do").string();
        std::vector<Byte>            bytes;
        std::vector<Byte>            partition;
        std::vector<Byte>            written;
        std::vector<Byte>            floppyBytes (kFloppyBytes, 0);
        std::vector<PartitionEntry>  entries;
        PartitionLayoutKind          kind      = PartitionLayoutKind::None;
        Win32DiskFileIo              disk;
        std::string                  error;
        VolumeListing                inSider;
        VolumeListing                inImage;
        VolumeListing                inVolume2;
        VolumeKind                   found     = VolumeKind::Unknown;
        const PartitionEntry       * large     = nullptr;
        DiskOperations::Result       result;



        if (image.empty())
        {
            return;
        }

        ContainerDiskFileIo  io (disk);
        DiskOperations       ops (io);

        AssertSucceeded (disk.ReadAllBytes (image, bytes));
        AssertSucceeded (PartitionAccess::List (bytes, image, kind, entries));

        for (const PartitionEntry & entry : entries)
        {
            if (large == nullptr && entry.partition.volumeKind == VolumeKind::Dos33 && entry.partition.blockCount == kLargeBlocks)
            {
                large = &entry;
            }
        }

        Assert::IsNotNull (large, L"the default image has a large DOS 3.3 volume");

        //  Extracted as Casso Explorer's copy to an image file reads it.
        AssertSucceeded (io.ReadAllBytes (MakePartitionPath (image, *large), partition));
        AssertSucceeded (disk.WriteAllBytes (extracted, partition));

        result = ops.List (MakePartitionPath (image, *large), inSider, found);
        Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (result.message).c_str());

        result = ops.List (extracted, inImage, found);
        Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (result.message).c_str());
        Assert::IsTrue (found == VolumeKind::Dos33, L"the extracted image opens as a DOS 3.3 volume");
        Assert::AreEqual (inSider.entries.size(), inImage.entries.size());

        for (size_t i = 0; i < inSider.entries.size(); i++)
        {
            Assert::AreEqual (inSider.entries[i].name, inImage.entries[i].name);
        }

        //  A 140K image written to small volume 2.
        AssertSucceeded (Dos33Skeleton::Write (floppyBytes, kFloppyVolume, Dos33Geometry::Make (kTracks, kSectors)));
        AssertSucceeded (disk.WriteAllBytes (floppy, floppyBytes));
        AssertSucceeded (PartitionAccess::ConvertImage (entries[1].partition, floppyBytes, floppy, written, error), TextEncoding::NarrowToWide (error).c_str());
        AssertSucceeded (io.WriteAllBytes (MakePartitionPath (image, entries[1]), written));

        result = ops.List (MakePartitionPath (image, entries[1]), inVolume2, found);
        Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (result.message).c_str());
        Assert::IsTrue (found == VolumeKind::Dos33);
        Assert::IsTrue (inVolume2.hasVolumeNumber && inVolume2.volumeNumber == kFloppyVolume, L"volume 2 lists the written image's catalog");

        std::filesystem::remove_all (folder);
    }


    //  The drives of this PC, queried through handles with no access. No
    //  drive is read or written: a fixed drive fails to open before any
    //  access is requested.
    TEST_METHOD (PhysicalDrives_FixedDriveIsDeniedAndEveryDriveHasASize)
    {
        Win32RawDevice              device;
        std::vector<PhysicalDrive>  drives;
        PhysicalDrive               opened;
        bool                        anyFixed = false;



        AssertSucceeded (device.ListDrives (drives));
        Assert::IsFalse (drives.empty());

        for (const PhysicalDrive & drive : drives)
        {
            Assert::IsTrue (drive.bytes > 0);

            if (!drive.removable)
            {
                Assert::AreEqual (E_ACCESSDENIED, device.Open (drive.number, opened));
                anyFixed = true;
            }
        }

        Assert::IsTrue (anyFixed);
    }
};