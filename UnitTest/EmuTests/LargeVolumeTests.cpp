#include "Pch.h"
#include "../EhmTestHelper.h"
#include "FakeDiskFileIo.h"
#include "ProDosVolumeFixtures.h"
#include "Woz35Builder.h"
#include "CassoExplorer/Model/DiskOperations.h"
#include "Machines/Apple2/Common/HfsWriter.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Machines/Apple2/Common/VolumeIntegrityReport.h"
#include "Devices/Disk/Containers/TwoImgContainer.h"
#include "Devices/Disk/Containers/DiskCopy42Container.h"
#include "Devices/Disk/Containers/ImageContainer.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageSession.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  LargeVolumeTests
//
//  ProDOS volumes larger than a floppy, in block order, and the 2IMG and Disk
//  Copy 4.2 containers, over buffers built in the test.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (LargeVolumeTests)
{
public:

    static constexpr size_t  kBlockBytes   = 512;
    static constexpr size_t  k800KBlocks   = 1600;
    static constexpr size_t  k32MBBlocks   = 65536;
    static constexpr size_t  kFileBytes    = 70'000;
    static constexpr Byte    kFill         = 0x5A;

    static vector<Byte> MakeVolume (size_t blocks)
    {
        vector<Byte>  buffer (blocks * kBlockBytes, 0xEE);

        AssertSucceeded (ProDosSkeleton::Write (buffer, "BIG"));

        return buffer;
    }

    static FilePayload MakePayload (size_t bytes = kFileBytes)
    {
        FilePayload  payload;



        payload.bytes.assign (bytes, kFill);
        payload.type           = ProDosVolume::kTypeBinary;
        payload.loadAddress    = 0x2000;
        payload.hasLoadAddress = true;

        return payload;
    }


    TEST_METHOD (Write_FormatsAn800KVolume)
    {
        vector<Byte>   buffer = MakeVolume (k800KBlocks);
        ProDosVolume   volume (buffer);
        VolumeListing  listing;



        AssertSucceeded (volume.Enumerate (listing));

        Assert::AreEqual (std::string ("BIG"), listing.volumeName);
        Assert::AreEqual ((uint32_t) k800KBlocks, listing.totalUnits);
        Assert::AreEqual ((uint32_t) (k800KBlocks - 7), listing.freeUnits);
        Assert::IsTrue (VolumeImage::DetectFilesystem (buffer) == VolumeKind::ProDos);
    }


    TEST_METHOD (Write_FormatsA32MBVolumeWithABitmapOfSixteenBlocks)
    {
        constexpr uint32_t  kBitmapBlocks = 16;

        vector<Byte>   buffer = MakeVolume (k32MBBlocks);
        ProDosVolume   volume (buffer);
        VolumeListing  listing;



        AssertSucceeded (volume.Enumerate (listing));

        Assert::AreEqual ((uint32_t) ProDosSkeleton::kMaxBlocks, listing.totalUnits);
        Assert::AreEqual ((uint32_t) ProDosSkeleton::kMaxBlocks - 6 - kBitmapBlocks, listing.freeUnits);
    }


    TEST_METHOD (Write_ReadsBackAFileOnAn800KVolume)
    {
        vector<Byte>           buffer = MakeVolume (k800KBlocks);
        ProDosVolume           volume (buffer);
        vector<Byte>           written;
        FilePayload            read;
        VolumeIntegrityReport  report;



        AssertSucceeded (volume.Write (FilePath::Parse ("DATA"), MakePayload(), written));

        ProDosVolume  after (written);

        AssertSucceeded (after.Read (FilePath::Parse ("DATA"), read));
        Assert::AreEqual (kFileBytes, read.bytes.size());
        Assert::IsTrue (std::all_of (read.bytes.begin(), read.bytes.end(), [] (Byte b) { return b == kFill; }));

        AssertSucceeded (after.BuildIntegrityReport (report));
        Assert::IsTrue (report.IsClean());
    }


    TEST_METHOD (Write_AllocatesPastTheFirstBitmapBlock)
    {
        constexpr size_t  kFiles     = 10;
        constexpr size_t  kLargeFile = 300'000;

        vector<Byte>   buffer = MakeVolume (10'000);
        VolumeListing  listing;
        size_t         i      = 0;



        for (i = 0; i < kFiles; i++)
        {
            ProDosVolume  volume (buffer);
            vector<Byte>  written;

            AssertSucceeded (volume.Write (FilePath::Parse (std::format ("F{}", i)), MakePayload (kLargeFile), written));
            buffer = std::move (written);
        }

        ProDosVolume  after (buffer);

        AssertSucceeded (after.Enumerate (listing));
        Assert::AreEqual (kFiles, listing.entries.size());
        Assert::IsTrue (listing.freeUnits < 10'000u - 4096u);
    }


    TEST_METHOD (BlockOffset_IsLinearOutsideTheFloppySize)
    {
        Assert::AreEqual ((size_t) (5 * kBlockBytes + 3), ProDosSkeleton::GetBlockByteOffset (k800KBlocks * kBlockBytes, 5, 3));
        Assert::AreEqual (ProDosSkeleton::GetBlockByteOffset (5, 3),
                          ProDosSkeleton::GetBlockByteOffset (NibbleFormat::kImageByteSize, 5, 3));
    }


    TEST_METHOD (TwoImg_RoundTripsItsHeader)
    {
        TwoImgHeader  header;
        TwoImgHeader  parsed;
        vector<Byte>  payload (k800KBlocks * kBlockBytes, kFill);
        vector<Byte>  file;
        vector<Byte>  readBack;
        std::string   error;



        header.comment     = "A comment";
        header.creatorData = { 1, 2, 3 };
        header.flags       = TwoImgHeader::kFlagLocked;

        TwoImgContainer::Build (header, payload, file);

        AssertSucceeded (TwoImgContainer::Parse (file, parsed, readBack, error));
        Assert::IsTrue (readBack == payload);
        Assert::AreEqual (std::string ("A comment"), parsed.comment);
        Assert::IsTrue (parsed.creatorData == header.creatorData);
        Assert::AreEqual (TwoImgHeader::kFlagLocked, parsed.flags);
        Assert::AreEqual ((uint32_t) k800KBlocks, parsed.blockCount);
    }


    TEST_METHOD (TwoImg_RefusesDataPastTheEnd)
    {
        TwoImgHeader  header;
        vector<Byte>  payload (kBlockBytes * 8, 0);
        vector<Byte>  file;
        vector<Byte>  readBack;
        std::string   error;



        TwoImgContainer::Build (header, payload, file);
        file.resize (file.size() - 1);

        AssertFailed (TwoImgContainer::Parse (file, header, readBack, error));
        Assert::IsFalse (error.empty());
    }


    TEST_METHOD (DiskCopy42_ChecksumsMatchAndRoundTrip)
    {
        DiskCopy42Header  header;
        DiskCopy42Header  parsed;
        vector<Byte>      data (k800KBlocks * kBlockBytes, 0);
        vector<Byte>      file;
        vector<Byte>      readBack;
        std::string       error;



        data[0]      = 0x12;
        data[1]      = 0x34;
        header.name  = "-not a Macintosh disk-";
        header.tags.assign (k800KBlocks * 12, 0x01);

        DiskCopy42Container::Build (header, data, file);

        Assert::IsTrue (DiskCopy42Container::IsDiskCopy42 (file));
        AssertSucceeded (DiskCopy42Container::Parse (file, parsed, readBack, error));
        Assert::IsFalse (parsed.isDataChecksumBad);
        Assert::IsTrue (readBack == data);
        Assert::AreEqual (header.name, parsed.name);
        Assert::IsTrue (parsed.tags == header.tags);
    }


    TEST_METHOD (DiskCopy42_ChecksumRotatesAfterEachWord)
    {
        vector<Byte>  bytes = { 0x00, 0x01, 0x00, 0x01 };

        //  1, rotated right to $80000000; plus 1, rotated to $C0000000.
        Assert::AreEqual ((uint32_t) 0xC0000000, DiskCopy42Container::ComputeChecksum (bytes));
    }


    TEST_METHOD (DiskCopy42_ABadChecksumIsReported)
    {
        DiskCopy42Header  header;
        vector<Byte>      data (k800KBlocks * kBlockBytes, 0);
        vector<Byte>      file;
        vector<Byte>      readBack;
        vector<Byte>      saved;
        std::string       error;



        DiskCopy42Container::Build (header, data, file);
        file[DiskCopy42Container::kHeaderSize + 100] ^= 0xFF;

        AssertSucceeded (DiskCopy42Container::Parse (file, header, readBack, error));
        Assert::IsTrue (header.isDataChecksumBad);

        AssertFailed (VolumeImage::Save (file, "disk.dc42", readBack, saved, error));
        Assert::IsFalse (error.empty());
    }


    TEST_METHOD (ContainerKind_FollowsExtensionAndSize)
    {
        Assert::IsTrue (ImageContainer::GetKind ("a.hdv", 1) == ImageContainerKind::Blocks);
        Assert::IsTrue (ImageContainer::GetKind ("a.sider", 1) == ImageContainerKind::Blocks);
        Assert::IsTrue (ImageContainer::GetKind ("a.SIDER", 10027008) == ImageContainerKind::Blocks);
        Assert::IsTrue (ImageContainer::IsListedExtension ("sider"));
        Assert::IsTrue (ImageContainer::GetKind ("a.PO", k800KBlocks * kBlockBytes) == ImageContainerKind::Blocks);
        Assert::IsTrue (ImageContainer::GetKind ("a.po", NibbleFormat::kImageByteSize) == ImageContainerKind::None);
        Assert::IsTrue (ImageContainer::GetKind ("a.2mg", 1) == ImageContainerKind::TwoImg);
        Assert::IsTrue (ImageContainer::GetKind ("a.dc42", 1) == ImageContainerKind::DiskCopy42);
        Assert::IsTrue (ImageContainer::GetKind ("a.woz", 1) == ImageContainerKind::None);
    }


    //  A ProDOS partition smaller than a floppy, such as a Sider drive's
    //  96-block ProDOS drive, is raw blocks; a .po file of that size isn't.
    TEST_METHOD (ContainerKind_SmallProDosPartitionIsBlocks)
    {
        constexpr size_t  kSmallBytes = 96 * kBlockBytes;



        Assert::IsTrue (ImageContainer::GetKind ("d.sider|#13.po", kSmallBytes) == ImageContainerKind::Blocks);
        Assert::IsTrue (ImageContainer::GetKind ("#13.po", kSmallBytes) == ImageContainerKind::Blocks);
        Assert::IsTrue (ImageContainer::GetKind ("#13.po", NibbleFormat::kImageByteSize) == ImageContainerKind::None);
        Assert::IsTrue (ImageContainer::GetKind ("#13.po", 0) == ImageContainerKind::None);
        Assert::IsTrue (ImageContainer::GetKind ("#2.do", kSmallBytes) == ImageContainerKind::None);
        Assert::IsTrue (ImageContainer::GetKind ("a.po", kSmallBytes) == ImageContainerKind::None);
    }


    TEST_METHOD (Load_And_Save_KeepAHardDiskImageInBlockOrder)
    {
        vector<Byte>        file = MakeVolume (k800KBlocks);
        vector<Byte>        sectors;
        vector<Byte>        saved;
        SectorDecodeReport  report;
        std::string         reason;



        AssertSucceeded (VolumeImage::Load (file, "disk.hdv", sectors, report));
        Assert::IsTrue (sectors == file);

        AssertSucceeded (VolumeImage::Save (file, "disk.hdv", sectors, saved, reason));
        Assert::IsTrue (saved == file);
    }


    TEST_METHOD (Load_And_Save_KeepATwoImgHeader)
    {
        vector<Byte>        volume = MakeVolume (k800KBlocks);
        TwoImgHeader        header;
        TwoImgHeader        parsed;
        vector<Byte>        file;
        vector<Byte>        sectors;
        vector<Byte>        saved;
        vector<Byte>        payload;
        SectorDecodeReport  report;
        std::string         reason;



        header.comment = "kept";
        TwoImgContainer::Build (header, volume, file);

        AssertSucceeded (VolumeImage::Load (file, "disk.2mg", sectors, report));
        Assert::IsTrue (VolumeImage::DetectFilesystem (sectors) == VolumeKind::ProDos);

        AssertSucceeded (VolumeImage::Save (file, "disk.2mg", sectors, saved, reason));
        AssertSucceeded (TwoImgContainer::Parse (saved, parsed, payload, reason));
        Assert::AreEqual (std::string ("kept"), parsed.comment);
        Assert::IsTrue (payload == volume);
    }


    TEST_METHOD (Load_ReadsA140KTwoImgInProDosOrder)
    {
        vector<Byte>        volume (NibbleFormat::kImageByteSize, 0);
        vector<Byte>        blocks;
        TwoImgHeader        header;
        vector<Byte>        file;
        vector<Byte>        sectors;
        SectorDecodeReport  report;



        AssertSucceeded (ProDosSkeleton::Write (volume, "SMALL"));
        VolumeImage::DosLogicalToProDosFile (volume, blocks);
        TwoImgContainer::Build (header, blocks, file);

        AssertSucceeded (VolumeImage::Load (file, "disk.2mg", sectors, report));
        Assert::IsTrue (sectors == volume);
    }

    //  800K ProDOS volume in a 3.5-inch WOZ image reads as the same blocks a
    //  .po of it has.
    TEST_METHOD (Load_ReadsA35InchWozAsBlocks)
    {
        vector<Byte>        volume = MakeVolume (k800KBlocks);
        vector<Byte>        file   = Woz35Builder::Build (volume);
        vector<Byte>        sectors;
        SectorDecodeReport  report;



        AssertSucceeded (VolumeImage::Load (file, "disk.woz", sectors, report));
        Assert::IsTrue (sectors == volume);
        Assert::IsTrue (VolumeImage::DetectFilesystem (sectors) == VolumeKind::ProDos);
    }


    //  A caller that reads a few 5.25-inch tracks gets a 3.5-inch image whole.
    //  One side of 80 tracks makes the test short, and there are many more than
    //  the two asked for. The blocks are unlike any other test's, so they aren't
    //  in the cache.
    TEST_METHOD (LoadTracks_ReadsA35InchWozWhole)
    {
        constexpr int  kTracks[] = { 0, 1 };

        std::vector<Byte>  blocks (800 * 512, (Byte) 0x5C);
        std::vector<Byte>  woz = Woz35Builder::Build (blocks);
        std::vector<Byte>  sectors;



        AssertSucceeded (VolumeImage::LoadTracks (woz, "disk.woz", kTracks, sectors));
        Assert::IsTrue (sectors == blocks);
    }



    //  A changed block goes into the image, and the tracks without one stay
    //  as they were captured.
    TEST_METHOD (Save_A35InchWoz_ChangesOnlyTheBlocksTrack)
    {
        constexpr size_t  kBlock        = 512;
        constexpr size_t  kChangedBlock = 700;

        std::vector<Byte>   blocks (1600 * kBlock);
        std::vector<Byte>   woz;
        std::vector<Byte>   edited;
        std::vector<Byte>   saved;
        std::vector<Byte>   reread;
        SectorDecodeReport  report;
        std::string         reason;
        DiskImage           before;
        DiskImage           after;
        int                 changed = 0;



        for (size_t i = 0; i < blocks.size(); i++)
        {
            blocks[i] = (Byte) (i * 13 + (i >> 9));
        }

        woz    = Woz35Builder::Build (blocks);
        edited = blocks;
        std::fill_n (edited.begin() + kChangedBlock * kBlock, kBlock, (Byte) 0xE7);

        AssertSucceeded (VolumeImage::Save (woz, "disk.woz", edited, saved, reason));
        AssertSucceeded (VolumeImage::Load (saved, "disk.woz", reread, report));
        Assert::IsTrue  (reread == edited);

        AssertSucceeded (WozLoader::Load (woz,   before));
        AssertSucceeded (WozLoader::Load (saved, after));
        Assert::AreEqual (before.GetTrackCount(), after.GetTrackCount());

        for (int track = 0; track < before.GetTrackCount(); track++)
        {
            Assert::AreEqual (before.GetTrackBitCount (track), after.GetTrackBitCount (track));

            changed += (before.GetTrackBits (track) == after.GetTrackBits (track)) ? 0 : 1;
        }

        Assert::AreEqual (1, changed);
    }



    TEST_METHOD (Load_A35InchWozWithAMissingTrack_Fails)
    {
        constexpr int  kMissingEntry = 41;

        std::vector<Byte>   woz    = Woz35Builder::Build (std::vector<Byte> (1600 * 512, 0), { kMissingEntry });
        std::vector<Byte>   sectors;
        std::vector<Byte>   saved;
        SectorDecodeReport  report;
        std::string         reason;
        HRESULT             hrLoad = S_OK;
        HRESULT             hrSave = S_OK;



        hrLoad = VolumeImage::Load (woz, "disk.woz", sectors, report);
        hrSave = VolumeImage::Save (woz, "disk.woz", std::vector<Byte> (1600 * 512, 1), saved, reason);

        Assert::IsTrue (FAILED (hrLoad));
        Assert::IsTrue (FAILED (hrSave));
        Assert::IsTrue (saved.empty());
        Assert::AreEqual (std::string ("has blocks that don't decode, so it can't be changed"), reason);
    }



    TEST_METHOD (Details_ListTheTwoImgHeader)
    {
        TwoImgHeader  header;
        vector<Byte>  file;
        std::string   text;



        header.comment = "From the archive";
        TwoImgContainer::Build (header, vector<Byte> (k800KBlocks * kBlockBytes, 0), file);

        text = DiskImageSession::DescribeContainerHeader (file);

        Assert::IsTrue (text.find ("2IMG header") != std::string::npos);
        Assert::IsTrue (text.find ("From the archive") != std::string::npos);
        Assert::IsTrue (DiskImageSession::DescribeContainerHeader (vector<Byte> (kBlockBytes, 0)).empty());
    }


    //  A new folder, a file copied into it and read back, and an integrity
    //  check of the volume after. One volume is blank, and the other has a
    //  sparse file.
    TEST_METHOD (Write_AFileInANewFolderOnAn800KVolume_ReadsBackAndTheVolumeChecksClean)
    {
        constexpr const char *  kSparseName = "SPARSE";

        for (bool hasSparse : { false, true })
        {
            vector<Byte>           buffer = MakeVolume (k800KBlocks);
            vector<Byte>           withFolder;
            vector<Byte>           withFile;
            FilePayload            sparse;
            FilePayload            back;
            VolumeIntegrityReport  report;

            if (hasSparse)
            {
                ProDosVolumeFixtures::WriteSparseFile (buffer, kSparseName);
                AssertSucceeded (ProDosVolume (buffer).Read (FilePath::Parse (kSparseName), sparse));
            }

            AssertSucceeded (ProDosVolume (buffer).CreateDirectory (FilePath::Parse ("NEW.FOLDER"), withFolder));
            AssertSucceeded (ProDosVolume (withFolder).Write (FilePath::Parse ("NEW.FOLDER/PROGRAM"), MakePayload(), withFile));

            ProDosVolume  written (withFile);

            AssertSucceeded  (written.Read (FilePath::Parse ("NEW.FOLDER/PROGRAM"), back));
            Assert::IsTrue   (back.bytes == MakePayload().bytes);
            Assert::AreEqual (MakePayload().loadAddress, back.loadAddress);

            AssertSucceeded (written.BuildIntegrityReport (report));
            Assert::IsTrue  (report.IsClean());

            if (hasSparse)
            {
                AssertSucceeded (written.Read (FilePath::Parse (kSparseName), back));
                Assert::IsTrue  (back.bytes == sparse.bytes, L"the sparse file reads the same after the copy");
            }
        }
    }


    //  An HFS volume over 1 MB is listed and read by the block, not as a
    //  whole file.
    TEST_METHOD (HfsPastOneMegabyte_IsListedAndReadByTheBlock)
    {
        constexpr size_t        kBlocks      = 8192;
        constexpr size_t        kLargeBytes  = 131'073;
        constexpr uint64_t      kListedBytes = 512 * 1024;
        constexpr const char *  kPath        = "C:\\big.po";

        FakeDiskFileIo  io;
        DiskOperations  ops (io);
        vector<Byte>    image;
        VolumeListing   listing;
        VolumeKind      kind = VolumeKind::Unknown;
        FilePayload     back;



        AssertSucceeded (HfsWriter::Format (image, kBlocks, "Big"));
        AssertSucceeded (HfsWriter::Write (image, FilePath::Parse ("Large"), MakePayload (kLargeBytes)));

        io.stamps[kPath] = FileStamp { image.size(), 1 };
        io.files[kPath]  = std::move (image);

        AssertSucceeded  (ops.List (kPath, listing, kind).hr);
        Assert::IsTrue   (kind == VolumeKind::Hfs);
        Assert::AreEqual ((size_t) 1, listing.entries.size());
        Assert::AreEqual (0, io.wholeReads);
        Assert::IsTrue   (io.bytesReadAt > 0);
        Assert::IsTrue   (io.bytesReadAt < kListedBytes);

        AssertSucceeded  (ops.Read (kPath, "Large", back, 0).hr);
        Assert::IsTrue   (back.bytes == MakePayload (kLargeBytes).bytes);
        Assert::AreEqual (0, io.wholeReads);
    }
};
