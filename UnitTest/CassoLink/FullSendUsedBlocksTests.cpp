#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CassoLink/FullSend/FullSendLink.h"
#include "CassoLink/FullSend/FullSendManifest.h"
#include "CassoLink/FullSend/FullSendSession.h"
#include "Devices/Disk/BlockImage.h"
#include "Devices/Disk/Inspector/Blocks/BlockMapBuilder.h"
#include "Machines/Apple2/Common/HfsWriter.h"
#include "FullSendRig.h"
#include "FullSendTestDisks.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace FullSendTestDisks;
using namespace FullSendRig;





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendUsedBlocksTests
//
//  A Full Send of a 3.5-inch disk whose free blocks have data in them. A
//  ProDOS or HFS volume's free blocks aren't read, and any disk whose free
//  blocks aren't certain is read whole.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FullSendUsedBlocksTests)
{
public:

    static constexpr uint32_t  kBlocks      = 1600;
    static constexpr uint32_t  kBlockBytes  = FullSendDrive::kBlockBytes;
    static constexpr uint32_t  kDirectory   = 2;
    static constexpr uint32_t  kBitmap      = 6;
    static constexpr size_t    kBitmapAt    = kDirectory * kBlockBytes + 0x27;     // the volume header's pointer to its bitmap
    static constexpr size_t    kTotalAt     = kDirectory * kBlockBytes + 0x29;     // and its blocks
    static constexpr uint32_t  kHfsStart    = 4;                                   // an 800K HFS volume's first allocation block
    static constexpr uint32_t  kHfsBitmap   = 3;
    static constexpr uint32_t  kHfsTail     = 2;
    static constexpr int       kDrive       = 3;

    //  One bit of a free map, the first block in the high bit.
    static bool  GetBit (const Image & image, uint32_t mapBlock, uint32_t bit)
    {
        return (image[mapBlock * kBlockBytes + bit / 8] & (0x80 >> (bit % 8))) != 0;
    }

    static void  FlipBit (Image & image, uint32_t mapBlock, uint32_t bit)
    {
        image[mapBlock * kBlockBytes + bit / 8] ^= (Byte) (0x80 >> (bit % 8));
    }

    static FilePayload  MakeFile (size_t bytes, Byte seed)
    {
        FilePayload  payload;



        payload.type           = ProDosVolume::kTypeBinary;
        payload.loadAddress    = 0x2000;
        payload.hasLoadAddress = true;

        for (size_t i = 0; i < bytes; i++)
        {
            payload.bytes.push_back ((Byte) (seed + i * 13 + i / 256));
        }

        return payload;
    }

    //  Data in each block not in `used`, as after files are deleted.
    static void  FillFree (Image & image, const std::set<uint32_t> & used)
    {
        for (uint32_t block = 0; block < kBlocks; block++)
        {
            if (!used.contains (block))
            {
                std::fill_n (image.begin() + (ptrdiff_t) (block * kBlockBytes), kBlockBytes, (Byte) 0xEE);
            }
        }
    }

    static std::set<uint32_t>  GetUsedProDos (const Image & image)
    {
        std::set<uint32_t>  used;



        for (uint32_t block = 0; block < kBlocks; block++)
        {
            if (!GetBit (image, kBitmap, block))
            {
                used.insert (block);
            }
        }

        return used;
    }

    static std::set<uint32_t>  GetUsedHfs (const Image & image)
    {
        std::set<uint32_t>  used;



        for (uint32_t block = 0; block < kBlocks; block++)
        {
            if (block < kHfsStart || block >= kBlocks - kHfsTail || GetBit (image, kHfsBitmap, block - kHfsStart))
            {
                used.insert (block);
            }
        }

        return used;
    }

    //  An 800K ProDOS volume with a seedling, a sapling, and a file in a
    //  subdirectory.
    static Image  MakeProDos()
    {
        Image  image ((size_t) kBlocks * kBlockBytes, 0);
        Image  next;



        AssertSucceeded (ProDosSkeleton::Write (image, "SMALL"));
        AssertSucceeded (ProDosVolume (image).Write (FilePath::Parse ("NOTE"), MakeFile (300, 1), next));
        AssertSucceeded (ProDosVolume (next).Write (FilePath::Parse ("PICTURE"), MakeFile (6000, 2), image));
        AssertSucceeded (ProDosVolume (image).CreateDirectory (FilePath::Parse ("FOLDER"), next));
        AssertSucceeded (ProDosVolume (next).Write (FilePath::Parse ("FOLDER/INSIDE"), MakeFile (2000, 3), image));

        FillFree (image, GetUsedProDos (image));

        return image;
    }

    static Image  MakeHfs()
    {
        Image  image;



        AssertSucceeded (HfsWriter::Format (image, kBlocks, "System Disk"));
        AssertSucceeded (HfsWriter::Write (image, FilePath::Parse ("Picture"), MakeFile (6000, 2)));

        FillFree (image, GetUsedHfs (image));

        return image;
    }

    //  An image as it is saved with only `used` read.
    static Image  ZeroFree (const Image & image, const std::set<uint32_t> & used)
    {
        Image  zeroed ((size_t) kBlocks * kBlockBytes, 0);



        for (uint32_t block : used)
        {
            std::copy_n (image.begin() + (ptrdiff_t) (block * kBlockBytes), kBlockBytes, zeroed.begin() + (ptrdiff_t) (block * kBlockBytes));
        }

        return zeroed;
    }

    static void  PutIn (Rig & rig, const Image & disk)
    {
        FullSendDrive  drive;



        drive.number = kDrive;
        drive.slot   = 5;
        drive.unit   = 1;
        drive.blocks = kBlocks;

        rig.link.present           = { false, false };
        rig.link.blockDrives       = { drive };
        rig.link.blockDisks        = { { kDrive, disk } };
        rig.link.keys              = { FullSendKey::Quit };
        rig.protection.blocksAs2mg = false;
    }

    static Image  GetSaved (const Rig & rig)
    {
        for (const auto & [path, bytes] : rig.io.files)
        {
            if (path.ends_with (".po"))
            {
                return bytes;
            }
        }

        return Image();
    }

    static bool  HasReport (const Rig & rig, const std::string & text)
    {
        return std::ranges::any_of (rig.link.reports, [&text] (const std::string & line) { return line.contains (text); });
    }

    static void  AssertOnlyUsedAreRead (const Image & disk, const std::set<uint32_t> & used)
    {
        Rig  rig;



        PutIn (rig, disk);
        rig.Run (IFullSendLink::kQuit);

        Assert::IsTrue (used.size() > FullSendDrive::kBootBlocks && used.size() < kBlocks / 10, L"a mostly empty disk");
        Assert::IsTrue (rig.link.blocksRead == used, L"the blocks in use are read, and no other");
        Assert::IsTrue (GetSaved (rig) == ZeroFree (disk, used), L"the image has each block in use, and zeros for the rest");
        Assert::IsTrue (HasReport (rig, std::format ("Reading in-use blocks on the disk in drive 3: {} of 1600.", used.size())));
        Assert::IsFalse (HasReport (rig, "Reading the rest"));

        AssertProgressIsOverTheReads (rig, (uint32_t) used.size());
    }

    //  The progress goes from 0 up to the blocks read, with no step past it.
    static void  AssertProgressIsOverTheReads (const Rig & rig, uint32_t total)
    {
        uint32_t  done = 0;



        Assert::IsFalse (rig.link.blockProgress.empty());

        for (const auto & [before, count, all] : rig.link.blockProgress)
        {
            Assert::AreEqual (done, before);
            Assert::AreEqual (total, all);
            done += count;
        }

        Assert::AreEqual (total, done);
    }

    static void  AssertAllAreRead (const Image & disk, const std::string & report = std::string())
    {
        Rig  rig;



        PutIn (rig, disk);
        rig.Run (IFullSendLink::kQuit);

        Assert::AreEqual ((size_t) kBlocks, rig.link.blocksRead.size(), L"every block is read");
        Assert::IsTrue (GetSaved (rig) == disk, L"the image is the disk");
        Assert::AreEqual (!report.empty(), HasReport (rig, "Reading the rest of the disk in drive 3 too, because " + report));
    }



    TEST_METHOD (ProDos_OnlyTheBlocksInUseAreRead)
    {
        Image  disk = MakeProDos();

        AssertOnlyUsedAreRead (disk, GetUsedProDos (disk));
    }

    TEST_METHOD (Hfs_OnlyTheBlocksInUseAreRead)
    {
        Image  disk = MakeHfs();

        AssertOnlyUsedAreRead (disk, GetUsedHfs (disk));
    }

    TEST_METHOD (ProDos_WithATotalOtherThanTheDisks_IsReadWhole)
    {
        Image  disk = MakeProDos();

        disk[kTotalAt]--;
        AssertAllAreRead (disk);
    }

    TEST_METHOD (ProDos_WithItsBitmapOutsideTheDisk_IsReadWhole)
    {
        Image  disk = MakeProDos();

        disk[kBitmapAt]     = (Byte) (kBlocks & 0xFF);
        disk[kBitmapAt + 1] = (Byte) (kBlocks >> 8);
        AssertAllAreRead (disk);
    }

    TEST_METHOD (ProDos_WithItsBitmapMarkedFree_IsReadWhole)
    {
        Image  disk = MakeProDos();

        FlipBit (disk, kBitmap, kBitmap);
        AssertAllAreRead (disk);
    }

    TEST_METHOD (ProDos_WithItsDirectoryMarkedFree_IsReadWhole)
    {
        Image  disk = MakeProDos();

        FlipBit (disk, kBitmap, kDirectory);
        AssertAllAreRead (disk);
    }

    //  A block of each file, and of the subdirectory, marked free in turn.
    TEST_METHOD (ProDos_WithAFilesBlockMarkedFree_IsReadWhole)
    {
        Image               disk = MakeProDos();
        std::set<uint32_t>  used = GetUsedProDos (disk);
        size_t              each = 0;

        for (uint32_t block : used)
        {
            if (block > kBitmap)
            {
                Image  damaged = disk;

                FlipBit (damaged, kBitmap, block);
                AssertAllAreRead (damaged, "its directory doesn't match its list of free blocks.");
                each++;
            }
        }

        Assert::IsTrue (each != 0);
    }

    TEST_METHOD (ProDos_WithAnUnknownBootLoader_IsReadWhole)
    {
        Image  disk = MakeProDos();

        std::fill_n (disk.begin(), kBlockBytes, (Byte) 0x60);
        AssertAllAreRead (disk, "its boot loader isn't one Casso recognizes.");
    }

    TEST_METHOD (Hfs_WithAFilesBlockMarkedFree_IsReadWhole)
    {
        Image     disk = MakeHfs();
        uint32_t  last = *std::prev (GetUsedHfs (disk).lower_bound (kBlocks - kHfsTail));

        FlipBit (disk, kHfsBitmap, last - kHfsStart);
        AssertAllAreRead (disk, "its directory doesn't match its list of free blocks.");
    }

    TEST_METHOD (Pascal_IsReadWhole)
    {
        static constexpr Byte  kHeader[] = { 0, 0, 6, 0, 0, 0, 4, 'D', 'A', 'T', 'A', 0, 0, 0, kBlocks & 0xFF, kBlocks >> 8, 1, 0 };

        Image  disk ((size_t) kBlocks * kBlockBytes, 0xEE);

        std::ranges::copy (kHeader, disk.begin() + kDirectory * kBlockBytes);
        Assert::IsTrue (BlockMapBuilder::Detect (BlockImage (disk)) == BlockFileSystem::Pascal);
        AssertAllAreRead (disk);
    }

    TEST_METHOD (UnknownFormat_IsReadWhole)
    {
        AssertAllAreRead (Image ((size_t) kBlocks * kBlockBytes, 0xEE));
    }

    TEST_METHOD (UnreadableBitmap_TheDiskIsReadWhole)
    {
        AssertAllButOneAreRead (kBitmap);
    }

    TEST_METHOD (UnreadableBlockInUse_TheDiskIsReadWhole)
    {
        AssertAllButOneAreRead (kBitmap + 1);
    }

    static void  AssertAllButOneAreRead (uint32_t bad)
    {
        Rig    rig;
        Image  expected = MakeProDos();

        PutIn (rig, expected);
        rig.link.badBlocks = { bad };

        auto  session = rig.Run (IFullSendLink::kQuit);

        std::fill_n (expected.begin() + (ptrdiff_t) (bad * kBlockBytes), kBlockBytes, (Byte) 0);

        Assert::AreEqual ((size_t) kBlocks - 1, rig.link.blocksRead.size());
        Assert::IsTrue (GetSaved (rig) == expected);
        Assert::AreEqual (std::to_string (bad), session->GetManifest().GetRows()[0].badBlocks);
        Assert::AreEqual (bad != kBitmap, HasReport (rig, "Reading in-use blocks"), L"without the bitmap, no block is known to be free");
    }

    //  The disk stays in its drive after an image that didn't boot, and Space
    //  reads it again.
    TEST_METHOD (ReadAgainAfterItsImageDidNotBoot_IsReadWhole)
    {
        Rig                 rig;
        Image               disk           = MakeProDos();
        std::set<uint32_t>  used           = GetUsedProDos (disk);
        bool                isFirstPartial = false;

        PutIn (rig, disk);
        rig.link.failEject    = true;
        rig.link.keys         = { FullSendKey::Space, FullSendKey::Quit };
        rig.link.onAwait      = [&rig] (const std::string & file) { rig.status.SetBoot (file, FullSendManifest::kBootDidNotBoot); };
        rig.link.beforeKey[1] = [&] (ScriptedLink & link) { isFirstPartial = link.blocksRead == used; };

        rig.Run (IFullSendLink::kQuit);

        Assert::IsTrue (isFirstPartial, L"the first read is of the blocks in use");
        Assert::AreEqual ((size_t) kBlocks, rig.link.blocksRead.size());
        Assert::IsTrue (std::ranges::any_of (rig.io.files, [&disk] (const auto & file) { return file.second == disk; }));
    }

    TEST_METHOD (DiskTakenOutDuringTheRead_HasNoImage)
    {
        Rig  rig;

        PutIn (rig, MakeProDos());
        rig.link.beforeBlockRead = [] (ScriptedLink & link, uint32_t first) { if (first == kBitmap) { link.blockDisks[kDrive].clear(); } };

        rig.Run (IFullSendLink::kQuit);

        Assert::IsTrue (GetSaved (rig).empty());
    }
};
