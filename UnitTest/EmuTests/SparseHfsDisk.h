#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Devices/Disk/BlockBuffer.h"
#include "Devices/Disk/BlockImage.h"
#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Common/HfsBTree.h"
#include "Machines/Apple2/Common/HfsWriter.h"
#include "SparseBlockStore.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SparseHfsDisk
//
//  An empty HFS volume of any size on a SparseBlockStore, and files written
//  to it. HfsWriter::Format makes a volume as one buffer of its full size, so
//  a 1 GB volume takes 1 GB of memory and seconds to fill. The blocks written
//  here are the ones Format writes: the master directory block and its copy,
//  the volume bitmap, and the extents and catalog trees.
//
////////////////////////////////////////////////////////////////////////////////

class SparseHfsDisk
{
public:

    static constexpr size_t  kMdbOffset = 1024;
    static constexpr size_t  kSector    = 512;



    static std::unique_ptr<SparseBlockStore> Make (uint32_t sectors, const std::string & name, uint32_t created)
    {
        std::unique_ptr<SparseBlockStore>  store      = std::make_unique<SparseBlockStore> (sectors);
        uint32_t                           perBlock   = HfsWriter::GetAllocationSectors (sectors);
        uint32_t                           bitmap     = ((sectors - kReservedSectors) / perBlock + kBitsPerSector - 1) / kBitsPerSector;
        uint32_t                           blocks     = (sectors - kReservedSectors - bitmap) / perBlock;
        uint32_t                           treeBlocks = std::max<uint32_t> (4, sectors / 128 / perBlock);
        uint32_t                           treeBytes  = treeBlocks * perBlock * (uint32_t) kSector;
        uint32_t                           firstBlock = kBitmapStart + bitmap;
        std::vector<Byte>                  mdb        = MakeMdb (name, created, perBlock, blocks, firstBlock, treeBlocks);
        std::vector<Byte>                  used (bitmap * kSector, 0);
        std::vector<Byte>                  extents;
        std::vector<Byte>                  catalog;



        for (uint32_t block = 0; block < 2 * treeBlocks; block++)
        {
            used[block / 8] |= (Byte) (0x80 >> (block % 8));
        }

        AssertSucceeded (HfsBTree::Build (HfsBTree::Kind::Extents, {}, treeBytes / (uint32_t) HfsBTree::kNodeBytes, extents));
        AssertSucceeded (HfsBTree::Build (HfsBTree::Kind::Catalog, MakeRootRecords (name, created), treeBytes / (uint32_t) HfsBTree::kNodeBytes, catalog));

        AssertSucceeded (store->WriteBlocks ((uint32_t) (kMdbOffset / kSector), mdb));
        AssertSucceeded (store->WriteBlocks (sectors - 2, mdb));
        AssertSucceeded (store->WriteBlocks (kBitmapStart, used));
        AssertSucceeded (store->WriteBlocks (firstBlock, extents));
        AssertSucceeded (store->WriteBlocks (firstBlock + treeBlocks * perBlock, catalog));

        return store;
    }



    static void AddFiles (IBlockStore & store, const std::vector<std::pair<std::string, FilePayload>> & files)
    {
        BlockImage   image  (store);
        BlockBuffer  buffer (image);



        for (const auto & [path, payload] : files)
        {
            AssertSucceeded (HfsWriter::Write (buffer, FilePath::Parse (path), payload));
        }

        for (const auto & [block, bytes] : buffer.GetTouchedBlocks())
        {
            AssertSucceeded (store.WriteBlocks (block, bytes));
        }
    }


private:

    static constexpr uint32_t  kReservedSectors = 5;       // two boot sectors, two master directory blocks and the last sector
    static constexpr uint32_t  kBitmapStart     = 3;
    static constexpr uint32_t  kBitsPerSector   = 4096;
    static constexpr uint32_t  kRootParentId    = 1;
    static constexpr uint32_t  kRootId          = 2;
    static constexpr uint32_t  kFirstUserId     = 16;
    static constexpr size_t    kDirectoryBytes  = 70;
    static constexpr size_t    kThreadBytes     = 46;



    static std::vector<Byte> MakeMdb (const std::string & name, uint32_t created, uint32_t perBlock, uint32_t blocks, uint32_t firstBlock, uint32_t treeBlocks)
    {
        std::vector<Byte>  mdb (kSector, 0);
        uint32_t           blockBytes = perBlock * (uint32_t) kSector;
        uint32_t           treeBytes  = treeBlocks * blockBytes;



        HfsBTree::PutWord (mdb, 0,   0x4244);                       // signature
        HfsBTree::PutLong (mdb, 2,   created);
        HfsBTree::PutLong (mdb, 6,   created);                      // modified
        HfsBTree::PutWord (mdb, 10,  0x0100);                       // unmounted
        HfsBTree::PutWord (mdb, 14,  kBitmapStart);
        HfsBTree::PutWord (mdb, 18,  blocks);
        HfsBTree::PutLong (mdb, 20,  blockBytes);
        HfsBTree::PutLong (mdb, 24,  blockBytes * 4);               // clump
        HfsBTree::PutWord (mdb, 28,  firstBlock);
        HfsBTree::PutLong (mdb, 30,  kFirstUserId);
        HfsBTree::PutWord (mdb, 34,  blocks - 2 * treeBlocks);      // free
        HfsBTree::PutLong (mdb, 74,  treeBytes);                    // extents clump
        HfsBTree::PutLong (mdb, 78,  treeBytes);                    // catalog clump
        HfsBTree::PutLong (mdb, 130, treeBytes);                    // extents file
        HfsBTree::PutWord (mdb, 136, treeBlocks);
        HfsBTree::PutLong (mdb, 146, treeBytes);                    // catalog file
        HfsBTree::PutWord (mdb, 150, treeBlocks);
        HfsBTree::PutWord (mdb, 152, treeBlocks);

        PutName (mdb, 36, name);

        return mdb;
    }



    //  The root directory's record and its thread, in the order of their keys.
    static std::vector<HfsBTree::Record> MakeRootRecords (const std::string & name, uint32_t created)
    {
        std::vector<Byte>  root   (kDirectoryBytes, 0);
        std::vector<Byte>  thread (kThreadBytes, 0);



        root[0] = 1;                                                // a directory
        HfsBTree::PutLong (root, 6,  kRootId);
        HfsBTree::PutLong (root, 10, created);
        HfsBTree::PutLong (root, 14, created);

        thread[0] = 3;                                              // a directory's thread
        HfsBTree::PutLong (thread, 10, kRootParentId);
        PutName (thread, 14, name);

        return
        {
            HfsBTree::Record { MakeKey (kRootParentId, name), root },
            HfsBTree::Record { MakeKey (kRootId, ""),         thread },
        };
    }



    //  Its length, a reserved byte, the parent ID and the name.
    static std::vector<Byte> MakeKey (uint32_t parent, const std::string & name)
    {
        std::vector<Byte>  key (7 + name.size(), 0);



        key[0] = (Byte) (6 + name.size());
        HfsBTree::PutLong (key, 2, parent);
        PutName (key, 6, name);

        return key;
    }



    static void PutName (std::vector<Byte> & ioBytes, size_t at, const std::string & name)
    {
        ioBytes[at] = (Byte) name.size();
        std::copy (name.begin(), name.end(), ioBytes.begin() + (ptrdiff_t) (at + 1));
    }
};
