#include "Pch.h"
#include "../EhmTestHelper.h"
#include "BlockVolumeBuilder.h"
#include "Devices/Disk/Inspector/Blocks/FileBlockList.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FileBlockListTests
//
//  A file's blocks in file order, by fork, from the block map of a volume
//  built in memory: ProDOS's seedling, sapling, tree and extended files and
//  a sparse block, Pascal's one run, and HFS's data and resource forks.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FileBlockListTests)
{
public:

    static constexpr size_t    kBlockBytes    = BlockVolumeBuilder::kBlockBytes;
    static constexpr size_t    kSapBytes      = 70'000;
    static constexpr size_t    kTreeBytes     = 200'000;
    static constexpr uint32_t  kExtendedKey   = 1500;
    static constexpr size_t    kResourceBytes = 1200;
    static constexpr Byte      kSeed          = 0x20;

    //  True when each data block's first byte is the file's seed plus the
    //  block's number in the file, as BlockVolumeBuilder writes it.
    static void AssertInFileOrder (const vector<Byte> & image, const FileFork & fork, Byte seed)
    {
        for (size_t i = 0; i < fork.blocks.size(); i++)
        {
            Assert::AreNotEqual (FileFork::kSparse, fork.blocks[i]);
            Assert::AreEqual ((Byte) (seed + i), image[fork.blocks[i] * kBlockBytes], L"the block's number in the file");
        }
    }


    static vector<Byte> MakeProDosWith (LPCSTR path, size_t bytes)
    {
        vector<Byte>  image = BlockVolumeBuilder::Make (TestFileSystem::ProDos);



        BlockVolumeBuilder::WriteProDos (image, path, BlockVolumeBuilder::MakePayload (bytes, kSeed));

        return image;
    }


    TEST_METHOD (ProDos_ASeedlingIsOneBlock)
    {
        vector<Byte>   image = BlockVolumeBuilder::Make (TestFileSystem::ProDos);
        BlockMap       map   = BlockVolumeBuilder::Map (image);
        FileBlockList  list  = FileBlockList::Make (map, BlockVolumeBuilder::FindFile (map, L"ALPHA"));



        Assert::AreEqual ((size_t) 1, list.GetFork (0).blocks.size());
        Assert::IsTrue   (list.GetFork (0).indexBlocks.empty());
        Assert::AreEqual ((uint32_t) BlockVolumeBuilder::kAlphaBytes, list.GetFork (0).eof);
        Assert::IsTrue   (list.GetFork (1).blocks.empty(), L"no resource fork");
        Assert::AreEqual (BlockMap::kNoBlock, list.GetKeyBlock());
    }


    TEST_METHOD (ProDos_ASaplingHasItsIndexBlockAndItsBlocksInOrder)
    {
        vector<Byte>   image = MakeProDosWith ("SAP", kSapBytes);
        BlockMap       map   = BlockVolumeBuilder::Map (image);
        FileBlockList  list  = FileBlockList::Make (map, BlockVolumeBuilder::FindFile (map, L"SAP"));



        Assert::AreEqual ((kSapBytes + kBlockBytes - 1) / kBlockBytes, list.GetFork (0).blocks.size());
        Assert::AreEqual ((size_t) 1, list.GetFork (0).indexBlocks.size());
        AssertInFileOrder (image, list.GetFork (0), kSeed);

        Assert::AreEqual (list.GetFork (0).indexBlocks[0], list.GetBlocks().front(), L"the index block comes first");
    }


    TEST_METHOD (ProDos_ATreeHasItsMasterIndexFirstThenItsIndexBlocks)
    {
        vector<Byte>       image = MakeProDosWith ("TREE", kTreeBytes);
        BlockMap           map   = BlockVolumeBuilder::Map (image);
        FileBlockList      list  = FileBlockList::Make (map, BlockVolumeBuilder::FindFile (map, L"TREE"));
        const FileFork   & fork  = list.GetFork (0);



        Assert::AreEqual ((kTreeBytes + kBlockBytes - 1) / kBlockBytes, fork.blocks.size());
        Assert::AreEqual ((size_t) 3, fork.indexBlocks.size(), L"a master index and two index blocks");
        Assert::IsTrue   (map.blocks[fork.indexBlocks[0]].structure == BlockStructure::ProDosMasterIndex);
        Assert::IsTrue   (map.blocks[fork.indexBlocks[1]].structure == BlockStructure::ProDosIndex);
        AssertInFileOrder (image, fork, kSeed);
    }


    TEST_METHOD (ProDos_AZeroPointerIsASparseBlock)
    {
        constexpr uint32_t  kHole = 3;

        vector<Byte>      image = MakeProDosWith ("SAP", kSapBytes);
        BlockMap          map   = BlockVolumeBuilder::Map (image);
        FileBlockList     list  = FileBlockList::Make (map, BlockVolumeBuilder::FindFile (map, L"SAP"));
        uint32_t          index = list.GetFork (0).indexBlocks[0];
        uint32_t          hole  = list.GetFork (0).blocks[kHole];
        vector<uint32_t>  blocks;



        image[index * kBlockBytes + kHole]                   = 0;
        image[index * kBlockBytes + kBlockBytes / 2 + kHole] = 0;

        map  = BlockVolumeBuilder::Map (image);
        list = FileBlockList::Make (map, BlockVolumeBuilder::FindFile (map, L"SAP"));

        Assert::AreEqual (FileFork::kSparse, list.GetFork (0).blocks[kHole]);
        Assert::AreEqual ((kSapBytes + kBlockBytes - 1) / kBlockBytes, list.GetFork (0).blocks.size(), L"the fork has a place for the sparse block");

        blocks = list.GetBlocks();

        Assert::IsTrue (std::find (blocks.begin(), blocks.end(), hole) == blocks.end(), L"a sparse block isn't among the blocks");
    }


    TEST_METHOD (ProDos_AnExtendedFileHasItsKeyBlockAndTwoForks)
    {
        vector<Byte>   image = BlockVolumeBuilder::Make (TestFileSystem::ProDos);
        BlockMap       map;
        FileBlockList  list;



        BlockVolumeBuilder::AddExtended (image, "FORKS", kExtendedKey, BlockVolumeBuilder::kAlphaBytes, kResourceBytes, kSeed);

        map  = BlockVolumeBuilder::Map (image);
        list = FileBlockList::Make (map, BlockVolumeBuilder::FindFile (map, L"FORKS"));

        Assert::AreEqual (kExtendedKey, list.GetKeyBlock());
        Assert::AreEqual ((uint32_t) BlockVolumeBuilder::kAlphaBytes, list.GetFork (0).eof);
        Assert::AreEqual ((uint32_t) kResourceBytes, list.GetFork (1).eof);

        Assert::AreEqual ((size_t) 1, list.GetFork (0).blocks.size());
        Assert::AreEqual (kExtendedKey + 1, list.GetFork (0).blocks[0]);

        Assert::AreEqual ((size_t) 1, list.GetFork (1).indexBlocks.size());
        Assert::AreEqual (kExtendedKey + 2, list.GetFork (1).indexBlocks[0]);
        AssertInFileOrder (image, list.GetFork (1), kSeed + 1);

        Assert::AreEqual (kExtendedKey, list.GetBlocks().front(), L"the key block comes first");
    }


    TEST_METHOD (ProDos_AnExtendedFilesResourceForkIsMarked)
    {
        vector<Byte>  image = BlockVolumeBuilder::Make (TestFileSystem::ProDos);
        BlockMap      map;



        BlockVolumeBuilder::AddExtended (image, "FORKS", kExtendedKey, BlockVolumeBuilder::kAlphaBytes, kResourceBytes, kSeed);

        map = BlockVolumeBuilder::Map (image);

        Assert::AreEqual (BlockMapEntry::kDataFork, map.blocks[kExtendedKey + 1].tree, L"the data fork's block");
        Assert::AreNotEqual (BlockMapEntry::kDataFork, map.blocks[kExtendedKey + 2].tree, L"the resource fork's index block");
        Assert::AreNotEqual (BlockMapEntry::kDataFork, map.blocks[kExtendedKey + 3].tree, L"the resource fork's data block");
        Assert::AreEqual (1u, map.blocks[kExtendedKey + 4].node, L"the resource fork's second block");
    }


    TEST_METHOD (Pascal_AFileIsOneRun)
    {
        vector<Byte>   image = BlockVolumeBuilder::Make (TestFileSystem::Pascal);
        BlockMap       map   = BlockVolumeBuilder::Map (image);
        FileBlockList  list  = FileBlockList::Make (map, BlockVolumeBuilder::FindFile (map, L"BETA"));



        Assert::AreEqual ((uint32_t) TestVolumeSpec().betaBytes, list.GetFork (0).eof);
        Assert::AreEqual ((size_t) 6, list.GetFork (0).blocks.size());
        Assert::IsTrue   (list.GetFork (0).indexBlocks.empty());
        AssertInFileOrder (image, list.GetFork (0), BlockVolumeBuilder::kBetaSeed);

        for (size_t i = 1; i < list.GetFork (0).blocks.size(); i++)
        {
            Assert::AreEqual (list.GetFork (0).blocks[i - 1] + 1, list.GetFork (0).blocks[i], L"one run");
        }
    }


    TEST_METHOD (Hfs_AFileHasItsDataAndResourceForks)
    {
        constexpr Byte  kForkSeed = 0x60;

        vector<Byte>   image   = BlockVolumeBuilder::Make (TestFileSystem::Hfs);
        FilePayload    payload = BlockVolumeBuilder::MakePayload (BlockVolumeBuilder::kAlphaBytes, kSeed);
        BlockMap       map;
        FileBlockList  list;



        payload.resourceFork    = BlockVolumeBuilder::MakePayload (kResourceBytes, kForkSeed).bytes;
        payload.hasResourceFork = true;

        AssertSucceeded (HfsWriter::Write (image, FilePath::Parse ("FORKS"), payload));

        map  = BlockVolumeBuilder::Map (image);
        list = FileBlockList::Make (map, BlockVolumeBuilder::FindFile (map, L"FORKS"));

        Assert::AreEqual ((uint32_t) BlockVolumeBuilder::kAlphaBytes, list.GetFork (0).eof);
        Assert::AreEqual ((uint32_t) kResourceBytes, list.GetFork (1).eof);
        AssertInFileOrder (image, list.GetFork (0), kSeed);
        AssertInFileOrder (image, list.GetFork (1), kForkSeed);
        Assert::AreEqual (BlockMap::kNoBlock, list.GetKeyBlock());
    }


    TEST_METHOD (Hfs_AFileInSeveralExtentsIsInFileOrder)
    {
        constexpr size_t  kFillerBytes = 100 * kBlockBytes;
        constexpr size_t  kBigBytes    = 150 * kBlockBytes;
        constexpr int     kMaxFiles    = 64;

        vector<Byte>   image   = BlockVolumeBuilder::Make (TestFileSystem::Hfs);
        BlockMap       map;
        FileBlockList  list;
        DeleteOutcome  outcome = {};
        HRESULT        hr      = S_OK;
        int            files   = 0;
        size_t         runs    = 1;



        //  Fill the volume, then free two files apart, so a file larger than
        //  any free run is written into the largest runs.
        while (SUCCEEDED (hr) && files < kMaxFiles)
        {
            hr = HfsWriter::Write (image, FilePath::Parse (std::format ("F{}", files)), BlockVolumeBuilder::MakePayload (kFillerBytes, 0));
            files++;
        }

        Assert::IsTrue (FAILED (hr), L"the volume is full");

        AssertSucceeded (HfsWriter::Delete (image, FilePath::Parse ("F0"), outcome));
        AssertSucceeded (HfsWriter::Delete (image, FilePath::Parse ("F2"), outcome));
        AssertSucceeded (HfsWriter::Write (image, FilePath::Parse ("BIG"), BlockVolumeBuilder::MakePayload (kBigBytes, kSeed)));

        map  = BlockVolumeBuilder::Map (image);
        list = FileBlockList::Make (map, BlockVolumeBuilder::FindFile (map, L"BIG"));

        AssertInFileOrder (image, list.GetFork (0), kSeed);

        for (size_t i = 1; i < list.GetFork (0).blocks.size(); i++)
        {
            runs += list.GetFork (0).blocks[i] != list.GetFork (0).blocks[i - 1] + 1 ? 1 : 0;
        }

        Assert::IsTrue (runs > 1, L"the file is in more than one extent");
    }
};
