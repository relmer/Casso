#include "Pch.h"

#include "DiskCheck/BlockMapStore.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStoreTests
//
//  A volume map encoded and decoded back, with made-up contents.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockMapStoreTests)
{
public:

    static BlockMap MakeMap()
    {
        BlockMap        map;
        BlockMapEntry   entry;
        BlockFileEntry  file;
        BlockCount      count;



        map.fileSystem          = BlockFileSystem::Hfs;
        map.volumeName          = L"Big Volume";
        map.bootLoader          = L"HFS boot blocks";
        map.hasFreeMap          = true;
        map.isCatalogComplete   = false;
        map.hasBrokenChains     = true;
        map.allocationStart     = 16;
        map.blocksPerAllocation = 4;

        entry.role      = SectorRole::FileData;
        entry.structure = BlockStructure::HfsNode;
        entry.owners    = { 0, 1 };
        entry.tree      = 4;
        entry.node      = 7;

        map.blocks.resize (3);
        map.blocks[1] = entry;

        map.files = { L"SYSTEM", L"SYSTEM:FINDER" };

        file.name        = L"FINDER";
        file.parent      = 0;
        file.isDirectory = false;
        file.storage     = 2;
        file.type        = 0xFC;
        file.aux         = 0x801;
        file.eof         = 12345;
        file.keyBlock    = 40;
        file.entryBlock  = 2;
        file.blocksUsed  = 25;
        file.date        = 0x5A21;
        file.time        = 0x0C1E;

        map.entries = { BlockFileEntry(), file };

        count.keyBlock    = 2;
        count.offset      = 0x25;
        count.recorded    = 5;
        count.actual      = 6;
        count.isFreeCount = true;
        count.what        = L"file count";
        count.finding     = L"The count is wrong";

        map.counts       = { count };
        map.catalogNodes = { 100, 101 };
        map.extentsNodes = { 90 };

        return map;
    }



    TEST_METHOD (Decode_EncodedMap_MatchesOriginal)
    {
        BlockMap           map   = MakeMap();
        BlockMap           read;
        std::vector<Byte>  bytes;



        BlockMapStore::Encode (map, bytes);

        Assert::IsTrue (BlockMapStore::Decode (bytes, read));
        Assert::IsTrue (read.fileSystem == BlockFileSystem::Hfs);
        Assert::AreEqual (map.volumeName, read.volumeName);
        Assert::AreEqual (map.bootLoader, read.bootLoader);
        Assert::IsTrue (read.hasFreeMap && !read.isCatalogComplete && read.hasBrokenChains);
        Assert::AreEqual (16u, read.allocationStart);
        Assert::AreEqual (4u, read.blocksPerAllocation);
        Assert::AreEqual ((size_t) 3, read.blocks.size());
        Assert::IsTrue (read.blocks[1].role == SectorRole::FileData && read.blocks[1].structure == BlockStructure::HfsNode);
        Assert::IsTrue (read.blocks[1].owners == map.blocks[1].owners);
        Assert::AreEqual (7u, read.blocks[1].node);
        Assert::IsTrue (read.files == map.files);
        Assert::AreEqual (map.entries[1].name, read.entries[1].name);
        Assert::AreEqual (12345u, read.entries[1].eof);
        Assert::IsTrue (read.entries[1].date == 0x5A21 && read.entries[1].time == 0x0C1E && read.entries[1].type == 0xFC && read.entries[1].storage == 2);
        Assert::AreEqual (map.counts[0].finding, read.counts[0].finding);
        Assert::AreEqual (6, read.counts[0].actual);
        Assert::IsTrue (read.catalogNodes == map.catalogNodes && read.extentsNodes == map.extentsNodes);
    }



    TEST_METHOD (Decode_CutShort_Fails)
    {
        BlockMap           read;
        std::vector<Byte>  bytes;



        BlockMapStore::Encode (MakeMap(), bytes);
        bytes.resize (bytes.size() - 3);

        Assert::IsFalse (BlockMapStore::Decode (bytes, read));
    }
};
