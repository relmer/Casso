#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockComparison.h"
#include "Devices/Disk/Inspector/Blocks/BlockMap.h"
#include "Devices/Disk/Inspector/Blocks/FileBlockList.h"

class  IBlockStore;
struct BlockJobProgress;





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeDifferenceKind / VolumePart
//
//  The kind of a comparison's row, and for a Volume row, the structure it is
//  for.
//
////////////////////////////////////////////////////////////////////////////////

enum class VolumeDifferenceKind
{
    Changed,
    OnlyInA,
    OnlyInB,
    Volume,
    FreeSpace,
};


enum class VolumePart
{
    None,
    Header,
    BootBlocks,
    Bitmap,
    Directory,
};





////////////////////////////////////////////////////////////////////////////////
//
//  FieldDifference
//
//  A field whose value differs: its label and A's and B's values. A date
//  is compared only with the Dates option, and a location field, such as a
//  key block or an HFS file's extents, only with the Location option.
//
////////////////////////////////////////////////////////////////////////////////

struct FieldDifference
{
    std::wstring  label;
    std::wstring  a;
    std::wstring  b;
    bool          isDate     = false;
    bool          isLocation = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockPairDifference
//
//  A block that differs: its fork, its number in the file, or in the volume
//  for a volume's block, and the block in each image, kNoBlock for a sparse
//  block or one past a fork's end. `difference` has the bytes that differ.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockPairDifference
{
    static constexpr uint32_t  kNoBlock = BlockMap::kNoBlock;

    size_t           fork   = 0;
    uint32_t         number = 0;
    uint32_t         blockA = kNoBlock;
    uint32_t         blockB = kNoBlock;
    BlockDifference  difference;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DifferenceRow
//
//  One row of a comparison. A Changed file has its path, whether its
//  contents or its entry differ, its blocks that differ and its fields that
//  differ. An Only in A or Only in B row has a file's or a directory's path,
//  and a directory's files are its children. A Volume row has its part and
//  the fields or blocks that differ, and the Free space row has a child for
//  each run of blocks. The Bitmap row has a child for each run of blocks
//  used in one image and free in the other: `usedIn` is 0 for A and 1 for
//  B, and `owner` is the path of the file that uses the run, or its
//  structure's role, or empty. A volume compared by position has a row for
//  each run of side-by-side blocks that differ the same way. `blocksA` and
//  `blocksB` have the blocks the row covers in each image, in the volume's
//  numbers.
//
////////////////////////////////////////////////////////////////////////////////

struct DifferenceRow
{
    VolumeDifferenceKind         kind       = VolumeDifferenceKind::Changed;
    VolumePart                   part       = VolumePart::None;
    std::wstring                 path;
    bool                         isContents = false;
    bool                         isEntry    = false;
    vector<FieldDifference>      fields;
    vector<BlockPairDifference>  blocks;
    vector<DifferenceRow>        children;
    vector<uint32_t>             blocksA;
    vector<uint32_t>             blocksB;
    int                          usedIn     = -1;
    std::wstring                 owner;
};





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeDifferences
//
//  The comparison of one pair of volumes: the volume's index in image A,
//  where it starts in each image, and its rows. A volume whose file system
//  isn't recognized is compared by position, with a Changed row for each
//  block that differs and no path.
//
////////////////////////////////////////////////////////////////////////////////

struct VolumeDifferences
{
    int                    volume       = 0;
    uint32_t               firstA       = 0;
    uint32_t               firstB       = 0;
    bool                   isByPosition = false;
    vector<DifferenceRow>  rows;
};





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparisonOptions / ComparedVolume
//
//  The Dates and Location options, off at first, and one image's volume:
//  its map and its blocks.
//
////////////////////////////////////////////////////////////////////////////////

struct VolumeComparisonOptions
{
    bool  isComparingDates    = false;
    bool  isComparingLocation = false;
};


struct ComparedVolume
{
    const BlockMap  & map;
    IBlockStore     & store;
};





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison
//
//  Two volumes compared in their file systems' terms: files matched by path
//  and compared fork by fork through their block lists, and their entries
//  field by field; the header, the boot blocks and the bitmap; and the free
//  space. Directory blocks and B-tree nodes aren't listed. Pure apart from
//  the blocks it reads.
//
//  Compare lists every difference, dates and location fields included;
//  Filter returns the rows the options select.
//
////////////////////////////////////////////////////////////////////////////////

class VolumeComparison
{
public:
    static constexpr uint32_t  kBlockBytes = 512;

    using Block = std::array<Byte, kBlockBytes>;

    VolumeComparison (const ComparedVolume & a, const ComparedVolume & b, BlockJobProgress * progress = nullptr);

    //  `differsByPosition`, when the caller has it, has a flag for each
    //  block of two volumes of the same size, set when the block differs.
    //  Without it, the volumes' blocks are compared by position first when
    //  they are the same size.
    HRESULT  Compare (VolumeDifferences & outDifferences, const vector<bool> * differsByPosition = nullptr);

    static VolumeDifferences  Filter (const VolumeDifferences & all, const VolumeComparisonOptions & options);

private:
    static constexpr uint32_t  kRunBlocks = 256;

    HRESULT  CompareByPosition  (bool isListing, VolumeDifferences & ioDifferences);
    HRESULT  CompareBootBlocks  (VolumeDifferences & ioDifferences);
    HRESULT  CompareHeaders     (VolumeDifferences & ioDifferences);
    void     CompareBitmaps     (VolumeDifferences & ioDifferences) const;
    HRESULT  CompareDirectories (VolumeDifferences & ioDifferences);
    void     CompareFreeSpace   (VolumeDifferences & ioDifferences) const;
    HRESULT  CompareFiles       (VolumeDifferences & ioDifferences);
    HRESULT  CompareFile        (int fileA, int fileB, DifferenceRow & outRow);
    void     CompareEntries     (const BlockFileEntry & a, const BlockFileEntry & b, DifferenceRow & ioRow) const;
    HRESULT  CompareContents    (const FileBlockList & a, const FileBlockList & b, DifferenceRow & ioRow);
    HRESULT  CompareFork        (size_t fork, const FileFork & a, const FileFork & b, DifferenceRow & ioRow);
    HRESULT  ReadBlock          (const ComparedVolume & volume, uint32_t block, Block & outBytes);
    bool     IsSameByPosition   (uint32_t blockA, uint32_t blockB) const;
    bool     IsSameLayout       (const FileBlockList & a, const FileBlockList & b) const;
    HRESULT  Step               ();

    static DifferenceRow        MakeOnlyRow   (const BlockMap & map, int file, VolumeDifferenceKind kind, const vector<vector<int>> & children, int depth);
    static vector<vector<int>>  GetChildren   (const BlockMap & map);
    static std::wstring         GetMatchKey   (const std::wstring & path);
    static uint32_t             GetHeaderEnd  (BlockFileSystem fileSystem);
    static bool                 IsFree        (const BlockMap & map, uint32_t block);
    static bool                 IsDirectory   (const BlockMap & map, uint32_t block);
    static std::wstring         GetOwner      (const BlockMap & map, uint32_t block);
    static bool                 FilterRow     (DifferenceRow & ioRow, const VolumeComparisonOptions & options);
    static BlockDifference      CompareTail   (uint32_t number, const Block & a, const Block & b, uint32_t start, uint32_t minEof, uint32_t maxEof);
    static void                 TrimToEof     (uint32_t start, uint32_t eof, Block & ioBytes);
    static std::wstring         FormatBlock   (uint32_t block);
    static std::wstring         FormatBlocks  (const vector<uint32_t> & blocks);

    ComparedVolume      m_a;
    ComparedVolume      m_b;
    BlockJobProgress  * m_progress = nullptr;
    vector<bool>        m_differs;
};
