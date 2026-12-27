#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/FileMap/FileMap.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFileSystem / BlockStructure
//
//  The file systems block mode reads, and the structure a block is part of,
//  which selects how its bytes are annotated. A DOS 3.3 volume inside another
//  is mapped by the sector rather than the block.
//
////////////////////////////////////////////////////////////////////////////////

enum class BlockFileSystem
{
    None,
    ProDos,
    Sos,
    Pascal,
    Hfs,
    Dos33,
    Cpm,
};


enum class BlockStructure
{
    None,
    BootLoader,
    ProDosDirectory,
    ProDosBitmap,
    ProDosIndex,
    ProDosMasterIndex,
    ProDosExtendedKey,
    PascalDirectory,
    HfsBootBlock,
    HfsMasterDirectory,
    HfsAlternateMasterDirectory,
    HfsVolumeBitmap,
    HfsNode,
    Dos33Vtoc,
    Dos33Catalog,
    Dos33TsList,
    CpmDirectory,
    FileData,
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockOwners
//
//  The files that use a block, as a vector<int> is used. Almost every block
//  has one owner, so one is stored inline and a block map of 65,535 blocks
//  isn't 65,535 allocations. Two or more are stored in a vector.
//
////////////////////////////////////////////////////////////////////////////////

class BlockOwners
{
public:
    BlockOwners () = default;
    BlockOwners (std::initializer_list<int> owners) { for (int owner : owners) { push_back (owner); } }

    bool         empty    () const { return m_count == 0; }
    size_t       size     () const { return m_count; }
    int        * data     ()       { return m_count > 1 ? m_many.data() : &m_one; }
    const int  * data     () const { return m_count > 1 ? m_many.data() : &m_one; }
    int        * begin    ()       { return data(); }
    int        * end      ()       { return data() + m_count; }
    const int  * begin    () const { return data(); }
    const int  * end      () const { return data() + m_count; }
    int        & front    ()       { return data()[0]; }
    int          front    () const { return data()[0]; }
    int        & back     ()       { return data()[m_count - 1]; }
    int          back     () const { return data()[m_count - 1]; }
    int        & operator[] (size_t at)       { return data()[at]; }
    int          operator[] (size_t at) const { return data()[at]; }

    void  push_back (int owner);
    void  resize    (size_t count);
    void  clear     () { m_count = 0; m_many.clear(); }

    bool  operator== (const BlockOwners & other) const { return std::equal (begin(), end(), other.begin(), other.end()); }

private:
    int          m_one   = 0;
    size_t       m_count = 0;
    vector<int>  m_many;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapEntry
//
//  One 512-byte block of a volume: its role on the block map, the structure
//  it is part of, and the files that use it, as indexes into BlockMap::files.
//  For an HFS B-tree node, `tree` is the B-tree's file ID and `node` the
//  node's number in it; for a file's data, `node` is the block's number in
//  the file, from 0, and for a file's data or index block, `tree` is
//  nonzero in the file's resource fork.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockMapEntry
{
    static constexpr uint32_t  kDataFork     = 0;
    static constexpr uint32_t  kResourceFork = 1;

    SectorRole      role      = SectorRole::Free;
    BlockStructure  structure = BlockStructure::None;
    BlockOwners     owners;
    uint32_t        tree      = 0;
    uint32_t        node      = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFileEntry
//
//  A file's or a directory's catalog entry, at the index its path has in
//  BlockMap::files: its name, the directory it is in (that directory's
//  index, or -1 for the volume directory), the block its entry is in, and
//  the entry's fields. A field a file system doesn't have is zero, and
//  `date` and `time` are in ProDOS's form, or Pascal's for a Pascal file.
//  `forkEof` has the data fork's EOF and the resource fork's. `header` is a
//  ProDOS entry's header pointer. `modified` and `finderInfo` are an HFS
//  file's modification date, in seconds since 1904, and its FInfo.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockFileEntry
{
    static constexpr uint32_t  kNoBlock         = UINT32_MAX;
    static constexpr size_t    kForkCount       = 2;
    static constexpr size_t    kFinderInfoBytes = 16;

    std::wstring                          name;
    int                                   parent      = -1;
    bool                                  isDirectory = false;
    Byte                                  storage     = 0;
    Byte                                  type        = 0;
    Byte                                  access      = 0;
    uint32_t                              aux         = 0;
    uint32_t                              eof         = 0;
    std::array<uint32_t, kForkCount>      forkEof     = {};
    uint32_t                              keyBlock    = kNoBlock;
    uint32_t                              header      = kNoBlock;
    uint32_t                              entryBlock  = kNoBlock;
    uint32_t                              blocksUsed  = 0;
    Word                                  date        = 0;
    Word                                  time        = 0;
    uint32_t                              modified    = 0;
    std::array<Byte, kFinderInfoBytes>    finderInfo  = {};
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCount
//
//  A count in the volume's structure that differs from the volume: a
//  directory's file count and its entries, or HFS's free block count and
//  the free blocks in its bitmap. The block the count is in, its offset
//  there, the count on the disk and the count found, the count in words
//  for a repair, and the finding. A free block count is set from the
//  bitmap after the bitmap's repairs, and is big-endian.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockCount
{
    uint32_t      keyBlock    = 0;
    uint32_t      offset      = 0;
    int           recorded    = 0;
    int           actual      = 0;
    bool          isFreeCount = false;
    std::wstring  what;
    std::wstring  finding;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMap
//
//  Every block of a volume, the paths of the files that use them, and for
//  HFS where the allocation blocks start and which block each B-tree node
//  is in. `hasFreeMap` is false for a volume with no free map, such as
//  Pascal's, where a block with no file is simply free. `bootLoader` is the
//  loader in the boot blocks, as "ProDOS loader", or empty for a volume of
//  no known file system. `counts` has each count that differs, and
//  `hasBrokenChains` is true when a file's blocks can't be followed to its
//  end or run off the volume.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockMap
{
    static constexpr uint32_t  kNoBlock = UINT32_MAX;

    BlockFileSystem        fileSystem          = BlockFileSystem::None;
    std::wstring           volumeName;
    std::wstring           bootLoader;
    vector<BlockMapEntry>  blocks;
    vector<std::wstring>   files;
    vector<BlockFileEntry> entries;
    bool                   hasFreeMap          = false;
    bool                   isCatalogComplete   = true;
    bool                   hasBrokenChains     = false;
    vector<BlockCount>     counts;
    uint32_t               allocationStart     = 0;
    uint32_t               blocksPerAllocation = 1;
    vector<uint32_t>       catalogNodes;
    vector<uint32_t>       extentsNodes;

    uint32_t  GetBlockCount () const { return (uint32_t) blocks.size(); }

    //  Every block a file uses, ascending.
    vector<uint32_t>  GetBlocksOf (int file) const;

    //  The same for every file at once, in one pass over the blocks.
    vector<vector<uint32_t>>  GetBlocksOfEach () const;

    //  An entry for each file, its name from its path where the walk read
    //  no entry, so `entries` and `files` are the same length.
    void  CompleteEntries ();

    //  The paths of the files that use a block, one a line, or empty.
    std::wstring      DescribeOwners (uint32_t block) const;

    //  The block an HFS B-tree node is in, or kNoBlock.
    uint32_t          GetNodeBlock (uint32_t tree, uint32_t node) const;

    //  The more notable of two roles, for a block of several units: damage
    //  first, then the volume's structures, then files' data, then free
    //  space.
    static SectorRole  PickRole    (SectorRole a, SectorRole b);
    static int         GetPriority (SectorRole role);

    //  A role's name in the map's pointer text and status line, and for
    //  damage, in its findings.
    static LPCWSTR     GetRoleName (SectorRole role);

    //  "Boot block", "Data" or "Empty", for a block of an image with no
    //  file system, where nothing marks a block used or free.
    static LPCWSTR     GetContentsName (SectorRole role);

    //  A damage role as a finding's sentence, for `count` blocks or sectors,
    //  as "There are 7 blocks in use that are marked free", and for the one block a header
    //  describes, as "This block is in two or more files". Empty for any
    //  other role.
    static std::wstring  FormatRoleFinding  (SectorRole role, size_t count, bool isSectors = false);
    static std::wstring  FormatBlockFinding (SectorRole role);

    //  The first 512-byte block of an HFS allocation block.
    uint32_t          GetAllocationBlock (uint32_t allocationBlock) const { return allocationStart + allocationBlock * blocksPerAllocation; }
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapSummary
//
//  What a preview draws of a volume's map: each block's role and first
//  file, the files' paths, and the paths of a block in several files. It
//  is a small part of the map's size, so a large volume's summary is read
//  far faster than its map.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockMapSummary
{
    BlockFileSystem                                 fileSystem = BlockFileSystem::None;
    std::wstring                                    volumeName;
    vector<SectorRole>                              roles;
    vector<int32_t>                                 owners;   // each block's first file, or -1
    vector<std::wstring>                            files;
    uint32_t                                        fileCount  = 0;   // files, not counting directories
    std::unordered_map<uint32_t, std::wstring>      shared;   // a block's paths, one a line, when several files use it

    uint32_t  GetBlockCount () const { return (uint32_t) roles.size(); }

    static void   Summarize      (const BlockMap & map, BlockMapSummary & outSummary);
    std::wstring  DescribeOwners (uint32_t block) const;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapReporter
//
//  Calls the progress function with the map as walked so far, at most once
//  each kInterval, so a map being built can be drawn as it fills in. With no
//  function, Tick does nothing.
//
////////////////////////////////////////////////////////////////////////////////

using BlockMapProgress = std::function<void (const BlockMap &)>;

class BlockMapReporter
{
public:
    static constexpr std::chrono::milliseconds  kInterval { 250 };

    explicit BlockMapReporter (const BlockMapProgress & progress) : m_progress (progress) {}

    void  Tick (const BlockMap & map);

private:
    const BlockMapProgress                 & m_progress;
    std::chrono::steady_clock::time_point    m_last = std::chrono::steady_clock::now();
};