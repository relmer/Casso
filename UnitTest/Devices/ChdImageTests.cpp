#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../EmuTests/SiderImageBuilder.h"
#include "ChdTestData.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "Devices/Disk/Archives/ContainerPath.h"
#include "Devices/Disk/BlockVolumeOpener.h"
#include "Devices/Disk/Chd/ChdImage.h"
#include "Devices/Disk/Chd/Sha1Digest.h"
#include "Devices/Disk/Chd/ChdDiskFile.h"
#include "Devices/Disk/Partitions/PartitionAccess.h"
#include "Devices/Disk/Partitions/SiderLayout.h"
#include "Core/TextEncoding.h"
#include "Shell/StorageCardWiring.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Update/Deflate.h"
#include "Update/ZipArchive.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImageTests
//
//  MAME CHD files of version 5: one made by chdman for each codec, a compressed
//  map with copies of a hunk, damaged and declined files, files Casso writes,
//  and Sider drives in CHD files.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ChdImageTests)
{
public:

    static constexpr size_t    kOffVersion          = 12;
    static constexpr size_t    kOffCodec0           = 16;
    static constexpr size_t    kOffParentSha1       = 104;
    static constexpr size_t    kHunkDataStart       = ChdImage::kHeaderBytes;
    static constexpr uint32_t  kHunkBytes           = 4096;
    static constexpr uint32_t  kUnitBytes           = 256;
    static constexpr size_t    kTenMegabyteBytes    = 10'027'008;
    static constexpr size_t    kTwentyMegabyteBytes = 20'054'016;


    template <size_t N>
    static vector<Byte> ToVector (const std::array<Byte, N> & bytes)
    {
        return vector<Byte> (bytes.begin(), bytes.end());
    }


    //  The data read from a CHD file, checked against the source's size and
    //  SHA-1.
    template <size_t N>
    static void AssertReads (const std::array<Byte, N> & file, size_t dataBytes, const std::array<Byte, Sha1Digest::kDigestBytes> & sha1)
    {
        vector<Byte>         data;
        vector<ChdMetadata>  metadata;
        std::string          error;

        AssertSucceeded (ChdImage::Read (file, data, metadata, error));

        Assert::AreEqual (dataBytes, data.size());
        Assert::IsTrue (Sha1Digest::Compute (data) == sha1);
    }


    //  The error from reading a CHD file that fails.
    static std::string ReadError (const vector<Byte> & file)
    {
        vector<Byte>         data;
        vector<ChdMetadata>  metadata;
        std::string          error;

        HRESULT              hr = ChdImage::Read (file, data, metadata, error);

        Assert::IsTrue (FAILED (hr));
        Assert::IsTrue (data.empty() || !error.empty());

        return error;
    }


    static constexpr uint32_t  kLegacyHunkBytes = 512;
    static constexpr uint32_t  kLegacyUnitBytes = 512;
    static constexpr size_t    kLegacyHunks     = 4;
    static constexpr size_t    kLegacyMetaBytes = 16 + 33;


    static void PutBig (vector<Byte> & bytes, size_t at, uint64_t value, size_t count)
    {
        for (size_t i = 0; i < count; i++)
        {
            bytes[at + i] = (Byte) (value >> ((count - 1 - i) * 8));
        }
    }


    //  Four hunks: text that compresses, bytes that don't, 8 bytes repeated,
    //  and a copy of the first.
    static vector<Byte> LegacyData()
    {
        vector<Byte>  data (kLegacyHunks * kLegacyHunkBytes, 0);

        for (size_t i = 0; i < kLegacyHunkBytes; i++)
        {
            data[i]                        = (Byte) ("CASSO "[i % 6]);
            data[kLegacyHunkBytes + i]     = (Byte) ((i * 2654435761u) >> 13);
            data[kLegacyHunkBytes * 2 + i] = (Byte) (0x10 + i % 8);
            data[kLegacyHunkBytes * 3 + i] = data[i];
        }

        return data;
    }


    //  A CHD file of version 3 or 4, made here from the format of MAME's
    //  chd.cpp, since chdman writes only version 5: the header, a map of
    //  16-byte entries (compressed, raw, mini, copy), the hunks, and a
    //  `GDDD` entry of 512-byte sectors.
    static vector<Byte> BuildLegacy (uint32_t version, const vector<Byte> & data)
    {
        static constexpr char  kGeometry[] = "CYLS:4,HEADS:1,SECS:1,BPS:512";

        size_t        header  = (version == 3) ? 120 : 108;
        size_t        hunkAt  = (version == 3) ? 76 : 44;
        size_t        mapAt   = header;
        vector<Byte>  file (header + kLegacyHunks * 16, 0);
        vector<Byte>  packed;
        size_t        metaAt  = 0;

        std::copy_n ("MComprHD", 8, file.begin());
        PutBig (file, 8,  header, 4);
        PutBig (file, 12, version, 4);
        PutBig (file, 20, 1, 4);
        PutBig (file, 24, kLegacyHunks, 4);
        PutBig (file, 28, data.size(), 8);
        PutBig (file, hunkAt, kLegacyHunkBytes, 4);

        for (size_t i = 0; i < kLegacyHunks; i++)
        {
            std::span<const Byte>  hunk (data.data() + i * kLegacyHunkBytes, kLegacyHunkBytes);
            size_t                 entry = mapAt + i * 16;

            PutBig (file, entry + 8, ZipArchive::ComputeCrc32 (hunk), 4);

            if (i == 0)
            {
                Deflate::Compress (hunk, packed, Deflate::kBest);
                PutBig (file, entry, file.size(), 8);
                PutBig (file, entry + 12, packed.size(), 2);
                file[entry + 15] = 1;
                file.insert (file.end(), packed.begin(), packed.end());
            }
            else if (i == 1)
            {
                PutBig (file, entry, file.size(), 8);
                file[entry + 15] = 2;
                file.insert (file.end(), hunk.begin(), hunk.end());
            }
            else if (i == 2)
            {
                for (size_t b = 0; b < 8; b++)
                {
                    file[entry + b] = hunk[b];
                }

                file[entry + 15] = 3;
            }
            else
            {
                PutBig (file, entry, 0, 8);
                file[entry + 15] = 4;
            }
        }

        metaAt = file.size();
        PutBig (file, 36, metaAt, 8);
        file.resize (metaAt + kLegacyMetaBytes, 0);
        std::copy_n ("GDDD", 4, file.begin() + (ptrdiff_t) metaAt);
        file[metaAt + 4] = 1;
        PutBig (file, metaAt + 5, sizeof (kGeometry), 3);
        std::copy_n (kGeometry, sizeof (kGeometry), file.begin() + (ptrdiff_t) (metaAt + 16));

        return file;
    }


    static vector<Byte> SiderDrive()
    {
        vector<Byte>  bytes;

        AssertSucceeded (SiderImageBuilder::Build (SiderImageBuilder::DefaultDrive(), bytes));

        return bytes;
    }


    TEST_METHOD (Sha1_MatchesTheStandardVectors)
    {
        static constexpr std::array<Byte, 20>  kAbc   = { 0xA9, 0x99, 0x3E, 0x36, 0x47, 0x06, 0x81, 0x6A, 0xBA, 0x3E,
                                                          0x25, 0x71, 0x78, 0x50, 0xC2, 0x6C, 0x9C, 0xD0, 0xD8, 0x9D };
        static constexpr std::array<Byte, 20>  kEmpty = { 0xDA, 0x39, 0xA3, 0xEE, 0x5E, 0x6B, 0x4B, 0x0D, 0x32, 0x55,
                                                          0xBF, 0xEF, 0x95, 0x60, 0x18, 0x90, 0xAF, 0xD8, 0x07, 0x09 };
        static constexpr char                  kText[] = "abc";

        std::span<const Byte>  abc ((const Byte *) kText, sizeof (kText) - 1);

        Assert::IsTrue (Sha1Digest::Compute (abc) == kAbc);
        Assert::IsTrue (Sha1Digest::Compute ({}) == kEmpty);
    }


    TEST_METHOD (Read_ZlibHunks)
    {
        AssertReads (ChdTestData::kTextZlib, ChdTestData::kTextZlibDataBytes, ChdTestData::kTextZlibSha1);
    }


    TEST_METHOD (Read_LzmaHunks)
    {
        AssertReads (ChdTestData::kTextLzma, ChdTestData::kTextLzmaDataBytes, ChdTestData::kTextLzmaSha1);
    }


    TEST_METHOD (Read_HuffmanHunks)
    {
        AssertReads (ChdTestData::kSkewHuff, ChdTestData::kSkewHuffDataBytes, ChdTestData::kSkewHuffSha1);
    }


    TEST_METHOD (Read_FlacHunks)
    {
        AssertReads (ChdTestData::kSineFlac,  ChdTestData::kSineFlacDataBytes,  ChdTestData::kSineFlacSha1);
        AssertReads (ChdTestData::kNoiseFlac, ChdTestData::kNoiseFlacDataBytes, ChdTestData::kNoiseFlacSha1);
        AssertReads (ChdTestData::kRampFlac,  ChdTestData::kRampFlacDataBytes,  ChdTestData::kRampFlacSha1);
    }


    TEST_METHOD (Read_ZstdHunks)
    {
        AssertReads (ChdTestData::kTextZstd,  ChdTestData::kTextZstdDataBytes,  ChdTestData::kTextZstdSha1);
        AssertReads (ChdTestData::kSkewZstd,  ChdTestData::kSkewZstdDataBytes,  ChdTestData::kSkewZstdSha1);
        AssertReads (ChdTestData::kWordsZstd, ChdTestData::kWordsZstdDataBytes, ChdTestData::kWordsZstdSha1);
        AssertReads (ChdTestData::kMapZstd,   ChdTestData::kMapZstdDataBytes,   ChdTestData::kMapZstdSha1);
    }


    TEST_METHOD (Read_CompressedMapWithCopiesOfAHunk)
    {
        AssertReads (ChdTestData::kMapZlib, ChdTestData::kMapZlibDataBytes, ChdTestData::kMapZlibSha1);
    }


    TEST_METHOD (Read_DamagedHunkIsAnError)
    {
        for (vector<Byte> file : { ToVector (ChdTestData::kTextZlib), ToVector (ChdTestData::kTextLzma),
                                   ToVector (ChdTestData::kSkewHuff), ToVector (ChdTestData::kRampFlac),
                                   ToVector (ChdTestData::kWordsZstd) })
        {
            file[kHunkDataStart + 8] ^= 0x5A;

            Assert::IsFalse (ReadError (file).empty());
        }
    }


    TEST_METHOD (Read_TruncatedFileIsAnError)
    {
        vector<Byte>  file = ToVector (ChdTestData::kMapZlib);

        file.resize (file.size() / 2);

        Assert::IsFalse (ReadError (file).empty());
    }


    TEST_METHOD (Read_DeclinesAnotherVersion)
    {
        vector<Byte>  file = ToVector (ChdTestData::kTextZlib);

        file[kOffVersion + 3] = 2;

        Assert::AreEqual (std::string ("Casso supports CHD v3 to v5. This file is v2."), ReadError (file));
    }


    TEST_METHOD (Read_DeclinesADifferenceFile)
    {
        vector<Byte>  file = ToVector (ChdTestData::kTextZlib);

        file[kOffParentSha1] = 1;

        Assert::AreEqual (std::string ("The CHD file is a difference file with a parent CHD. Casso opens only CHD files with no parent."), ReadError (file));
    }


    TEST_METHOD (Read_DeclinesAnUnknownCodec)
    {
        vector<Byte>  file = ToVector (ChdTestData::kTextZlib);

        std::copy_n ("abcd", 4, file.begin() + kOffCodec0);

        Assert::AreEqual (std::string ("The CHD file uses the abcd compression codec, which Casso doesn't read."), ReadError (file));
    }


    TEST_METHOD (Read_DeclinesCdRomAndLaserDiscFiles)
    {
        vector<Byte>  file = ToVector (ChdTestData::kTextZlib);

        for (const char * codec : { "cdzl", "cdzs", "cdlz", "cdfl" })
        {
            std::copy_n (codec, 4, file.begin() + kOffCodec0);

            Assert::AreEqual (std::string ("This CHD file is a CD-ROM image. Casso opens CHD files of hard disks only."), ReadError (file));
        }

        std::copy_n ("avhu", 4, file.begin() + kOffCodec0);

        Assert::AreEqual (std::string ("This CHD file is a LaserDisc image. Casso opens CHD files of hard disks only."), ReadError (file));
    }


    TEST_METHOD (Read_DeclinesADiskOver4Gb)
    {
        static constexpr uint64_t  kLogical    = 6'657'199'309;
        static constexpr size_t    kOffLogical = 32;

        vector<Byte>  file = ToVector (ChdTestData::kTextZlib);

        for (size_t i = 0; i < sizeof (uint64_t); i++)
        {
            file[kOffLogical + i] = (Byte) (kLogical >> ((sizeof (uint64_t) - 1 - i) * 8));
        }

        Assert::AreEqual (std::string ("The disk in this CHD file is 6.2 GB. Casso opens disks up to 4 GB."), ReadError (file));
    }


    TEST_METHOD (Read_Version3And4)
    {
        for (uint32_t version : { 3u, 4u })
        {
            vector<Byte>         data = LegacyData();
            vector<Byte>         file = BuildLegacy (version, data);
            vector<Byte>         read;
            vector<ChdMetadata>  metadata;
            std::string          error;
            ChdDiskInfo          info;

            AssertSucceeded (ChdImage::Read (file, read, metadata, error));
            Assert::IsTrue (read == data);
            Assert::AreEqual ((uint64_t) data.size(), ChdImage::GetLogicalBytes (file));

            AssertSucceeded (ChdDiskFile::ReadInfo (file, info, error));
            Assert::AreEqual (kLegacyUnitBytes, info.unitBytes);
        }
    }


    TEST_METHOD (Read_Version4DamagedHunkFailsItsCrc32)
    {
        vector<Byte>  file = BuildLegacy (4, LegacyData());

        file[file.size() - kLegacyMetaBytes - 1] ^= 0x01;

        Assert::IsFalse (ReadError (file).empty());
    }


    TEST_METHOD (Read_Version3LaserDiscIsDeclined)
    {
        static constexpr size_t  kOffCompression = 20;

        vector<Byte>  file = BuildLegacy (3, LegacyData());

        file[kOffCompression + 3] = 3;

        Assert::AreEqual (std::string ("This CHD file is a LaserDisc image. Casso opens CHD files of hard disks only."), ReadError (file));
    }


    TEST_METHOD (Read_DeclinesAFileThatIsNotChd)
    {
        vector<Byte>  file (ChdImage::kHeaderBytes, 0);

        Assert::AreEqual (std::string ("The file isn't a CHD file."), ReadError (file));
    }


    TEST_METHOD (Write_ReadsBackWithItsMetadata)
    {
        vector<Byte>         data (kHunkBytes * 5, 0);
        vector<Byte>         file;
        vector<Byte>         read;
        vector<ChdMetadata>  metadata;
        vector<ChdMetadata>  readMetadata;
        ChdGeometry          geometry;
        ChdGeometry          readGeometry;
        std::string          error;

        //  A hunk of text, a copy of it, a hunk that doesn't compress, and
        //  hunks of zeros.
        for (size_t i = 0; i < kHunkBytes; i++)
        {
            data[i]              = (Byte) ("SIDER "[i % 6]);
            data[kHunkBytes + i] = data[i];
            data[kHunkBytes * 2 + i] = (Byte) ((i * 2654435761u) >> 13);
        }

        geometry.cylinders   = 612;
        geometry.heads       = 4;
        geometry.sectors     = 32;
        geometry.sectorBytes = 256;
        metadata.push_back (ChdImage::MakeGeometry (geometry));

        ChdImage::Write (data, metadata, kHunkBytes, kUnitBytes, file);

        Assert::IsTrue (file.size() < data.size());

        AssertSucceeded (ChdImage::Read (file, read, readMetadata, error));
        Assert::IsTrue (read == data);
        Assert::AreEqual ((size_t) 1, readMetadata.size());
        Assert::AreEqual (ChdImage::kHardDiskTag, readMetadata[0].tag);
        Assert::IsTrue (ChdImage::TryGetGeometry (readMetadata, readGeometry));
        Assert::AreEqual (612u, readGeometry.cylinders);
        Assert::AreEqual (4u, readGeometry.heads);
        Assert::AreEqual (32u, readGeometry.sectors);
        Assert::AreEqual (256u, readGeometry.sectorBytes);
    }


    TEST_METHOD (Write_ChangedByteMakesTheHunkCrcFail)
    {
        vector<Byte>         data (kHunkBytes * 2, 0x6C);
        vector<Byte>         file;
        vector<ChdMetadata>  metadata;

        ChdImage::Write (data, metadata, kHunkBytes, kUnitBytes, file);

        file[kHunkDataStart] ^= 0xFF;

        Assert::IsFalse (ReadError (file).empty());
    }


    TEST_METHOD (Crc16_MatchesCcittFalse)
    {
        static constexpr char  kText[] = "123456789";

        Assert::AreEqual ((uint16_t) 0x29B1, ChdImage::ComputeCrc16 (std::span<const Byte> ((const Byte *) kText, sizeof (kText) - 1)));
    }


    TEST_METHOD (SiderChd_PacksAndUnpacksADrive)
    {
        vector<Byte>  drive = SiderDrive();
        vector<Byte>  chd;
        vector<Byte>  unpacked;
        std::string   error;

        AssertSucceeded (ChdDiskFile::Pack ({}, drive, chd, error));
        Assert::IsTrue (ChdImage::IsChd (chd));
        Assert::AreEqual ((uint64_t) drive.size(), ChdImage::GetLogicalBytes (chd));

        AssertSucceeded (ChdDiskFile::Unpack (chd, unpacked, error));
        Assert::IsTrue (unpacked == drive);
    }


    TEST_METHOD (SiderChd_DeclinesAnotherGeometry)
    {
        vector<Byte>         data (kTwentyMegabyteBytes, 0);
        vector<Byte>         chd;
        vector<Byte>         unpacked;
        vector<ChdMetadata>  metadata;
        ChdGeometry          geometry;
        std::string          error;

        geometry.cylinders   = 306;
        geometry.heads       = 8;
        geometry.sectors     = 32;
        geometry.sectorBytes = 256;
        metadata.push_back (ChdImage::MakeGeometry (geometry));

        ChdImage::Write (data, metadata, kHunkBytes, kUnitBytes, chd);

        HRESULT  hr = ChdDiskFile::CheckSider (chd, error);

        Assert::IsTrue (FAILED (hr));
        Assert::AreEqual (std::string (ChdDiskFile::kNotSider), error);
    }


    TEST_METHOD (SiderChd_WithNoGeometryNeedsAPartitionTable)
    {
        vector<Byte>         data (kTenMegabyteBytes, 0);
        vector<Byte>         chd;
        vector<Byte>         unpacked;
        vector<ChdMetadata>  metadata;
        std::string          error;

        ChdImage::Write (data, metadata, kHunkBytes, kUnitBytes, chd);

        HRESULT  hr = ChdDiskFile::CheckSider (chd, error);

        Assert::IsTrue (FAILED (hr));
        Assert::AreEqual (std::string (ChdDiskFile::kNotSider), error);

        AssertSucceeded (ChdDiskFile::Unpack (chd, unpacked, error));
        Assert::IsTrue (unpacked == data);
    }


    TEST_METHOD (SiderChd_PassesTheSiderCheck)
    {
        HRESULT       hr    = S_OK;
        vector<Byte>  chd;
        std::string   error;

        AssertSucceeded (ChdDiskFile::Pack ({}, SiderDrive(), chd, error));
        AssertSucceeded (ChdDiskFile::CheckSider (chd, error));
        hr = ChdDiskFile::CheckBlocks (chd, error);
        Assert::IsTrue (FAILED (hr));
        Assert::AreEqual (std::string ("The disk in this CHD file has 256-byte sectors. This drive takes disks of 512-byte sectors."), error);
    }


    TEST_METHOD (BlockChd_PacksWith512ByteSectorsAndOpensAsProDos)
    {
        static constexpr size_t  kBlocks = 1600;

        HRESULT  hr = S_OK;
        vector<Byte>            disk (kBlocks * 512, 0);
        vector<Byte>            chd;
        vector<Byte>            unpacked;
        ChdDiskInfo             info;
        std::string             error;

        AssertSucceeded (ProDosSkeleton::Write (disk, "BLOCKS"));
        AssertSucceeded (ChdDiskFile::Pack ({}, disk, chd, error));
        AssertSucceeded (ChdDiskFile::ReadInfo (chd, info, error));

        Assert::AreEqual (512u, info.unitBytes);
        Assert::IsTrue (info.hasGeometry);
        Assert::AreEqual (512u, info.geometry.sectorBytes);

        AssertSucceeded (ChdDiskFile::CheckBlocks (chd, error));
        hr = ChdDiskFile::CheckSider (chd, error);
        Assert::IsTrue (FAILED (hr));
        Assert::AreEqual (std::string (ChdDiskFile::kNotSider), error);

        AssertSucceeded (ChdDiskFile::Unpack (chd, unpacked, error));
        Assert::IsTrue (unpacked == disk);
    }


    TEST_METHOD (SiderChd_ListsTheSamePartitionsAsTheRawDrive)
    {
        vector<Byte>            drive      = SiderDrive();
        vector<Byte>            chd;
        vector<PartitionEntry>  rawEntries;
        vector<PartitionEntry>  chdEntries;
        PartitionLayoutKind     rawKind    = PartitionLayoutKind::None;
        PartitionLayoutKind     chdKind    = PartitionLayoutKind::None;
        std::string             error;

        AssertSucceeded (ChdDiskFile::Pack ({}, drive, chd, error));

        AssertSucceeded (PartitionAccess::List (drive, "drive.sider", rawKind, rawEntries));
        AssertSucceeded (PartitionAccess::List (chd,   "drive.chd",   chdKind, chdEntries));

        Assert::IsTrue (chdKind == PartitionLayoutKind::Sider);
        Assert::AreEqual (rawEntries.size(), chdEntries.size());

        for (size_t i = 0; i < rawEntries.size(); i++)
        {
            Assert::AreEqual (rawEntries[i].step, chdEntries[i].step);
        }
    }


    TEST_METHOD (DriveCheck_SiderCardAndBlockDrivesTakeTheirOwnDisks)
    {
        HRESULT         hr     = S_OK;
        FakeDiskFileIo  io;
        vector<Byte>    sider;
        vector<Byte>    blocks;
        vector<Byte>    disk (1600 * 512, 0);
        std::string     error;
        std::wstring    message;

        AssertSucceeded (ChdDiskFile::Pack ({}, SiderDrive(), sider, error));
        AssertSucceeded (ChdDiskFile::Pack ({}, disk, blocks, error));

        io.files["C:\\Disks\\sider.chd"]  = sider;
        io.files["C:\\Disks\\blocks.chd"] = blocks;

        AssertSucceeded (StorageCardWiring::CheckChdImage (io, "C:\\Disks\\sider.chd",  true,  message));
        AssertSucceeded (StorageCardWiring::CheckChdImage (io, "C:\\Disks\\blocks.chd", false, message));
        AssertSucceeded (StorageCardWiring::CheckChdImage (io, "C:\\Disks\\drive.hdv",  false, message));

        hr = StorageCardWiring::CheckChdImage (io, "C:\\Disks\\blocks.chd", true, message);

        Assert::IsTrue (FAILED (hr));
        Assert::AreEqual (TextEncoding::NarrowToWide (ChdDiskFile::kNotSider), message);

        hr = StorageCardWiring::CheckChdImage (io, "C:\\Disks\\sider.chd", false, message);

        Assert::IsTrue (FAILED (hr));
        Assert::AreEqual (std::wstring (L"The disk in this CHD file has 256-byte sectors. This drive takes disks of 512-byte sectors."), message);
    }


    TEST_METHOD (SiderHdv_ListsPartitionsByContent)
    {
        vector<Byte>            drive = SiderDrive();
        vector<PartitionEntry>  entries;
        PartitionLayoutKind     kind  = PartitionLayoutKind::None;

        AssertSucceeded (PartitionAccess::List (drive, "drive.hdv", kind, entries));

        Assert::IsTrue (kind == PartitionLayoutKind::Sider);
        Assert::IsFalse (entries.empty());
    }


    TEST_METHOD (SiderHdv_IsNotOpenedAsOneVolume)
    {
        FakeDiskFileIo                io;
        std::unique_ptr<IBlockStore>  store;
        std::unique_ptr<IVolume>      volume;
        VolumeKind                    kind   = VolumeKind::Unknown;
        vector<Byte>                  drive  = SiderDrive();

        io.files["C:\\Disks\\drive.hdv"]  = drive;
        io.stamps["C:\\Disks\\drive.hdv"] = FileStamp { drive.size(), 100 };

        Assert::IsFalse (BlockVolumeOpener::TryOpen (io, "C:\\Disks\\drive.hdv", VolumeKind::Unknown, store, volume, kind));
    }


    TEST_METHOD (ContainerPath_PutsADriveStepAfterAChdFile)
    {
        ContainerPath  path = ContainerPath::Parse ("C:\\Disks\\drive.chd|#3.po");

        Assert::AreEqual ((size_t) 3, path.steps.size());
        Assert::IsTrue (path.steps[1].kind == ContainerStep::Kind::Chd);
        Assert::IsTrue (path.steps[2].kind == ContainerStep::Kind::Partition);
        Assert::AreEqual (std::string ("C:\\Disks\\drive.chd|#3.po"), path.ToString());
    }
};
