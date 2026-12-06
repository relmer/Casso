#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/VolumeComparison.h"
#include "Devices/Disk/Inspector/DiskComparison.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceItem
//
//  One row of the Differences tree: a comparison's row, one of its fields,
//  or one of its blocks. A row of a kind has the volume's rows' text; a
//  field row has the field's label and the two images' values; a block row
//  has how its bytes differ. `blockA` and `blockB` are the image's blocks
//  the row selects, in each image's numbers, kNoBlock for none. key is the
//  same for the same row after the tree is built again, as after a filter
//  changes: its parent's key, its kind and its name.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockDifferenceItem
{
    enum class Type { Row, Field, Block };

    static constexpr uint32_t  kNoBlock = BlockMap::kNoBlock;

    Type                  type       = Type::Row;
    VolumeDifferenceKind  kind       = VolumeDifferenceKind::Changed;
    vector<std::wstring>  cells;
    int                   parent     = -1;
    int                   depth      = 0;
    vector<int>           children;
    bool                  isExpanded = false;
    bool                  isRun      = false;     // a row of blocks, as a run of free space, with nothing under it
    uint32_t              blockA     = kNoBlock;
    uint32_t              blockB     = kNoBlock;
    vector<uint32_t>      runA;     // a run's blocks in each image's numbers
    vector<uint32_t>      runB;
    std::wstring          key;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText
//
//  The Differences tree of block mode, built outside the view so it can be
//  tested: an item for each row of each volume's comparison whose kind isn't
//  hidden, each followed by its fields, its blocks and its children, in list
//  order; a pill for each kind with its count; the infobar's totals; and
//  the steps that Previous and Next go through. Pure.
//
////////////////////////////////////////////////////////////////////////////////

class BlockDifferenceText
{
public:
    enum Column { kName, kDetails, kA, kB, kColumnCount };

    using KindCount = std::pair<VolumeDifferenceKind, int>;

    //  The value columns have the two images' labels.
    static vector<std::wstring>  GetColumns (const SideNames & names);

    //  A kind's name, as "Only in before.po".
    static std::wstring  GetKindName (VolumeDifferenceKind kind, const SideNames & names);

    //  How many top rows of each kind the volumes have, in the kinds'
    //  order, for each kind there is.
    static vector<KindCount>  CountKinds (const vector<VolumeDifferences> & volumes);

    //  A kind in the totals, as "3 changed", and its pill, as "Changed (3)".
    static std::wstring  FormatKind (VolumeDifferenceKind kind, int count, const SideNames & names);
    static std::wstring  FormatPill (VolumeDifferenceKind kind, int count, const SideNames & names);

    //  The infobar's totals, as "3 changed, 1 only in after.po", or "The
    //  images are identical".
    static std::wstring  FormatTotals (const vector<KindCount> & counts, const SideNames & names);

    //  The infobar's sentence, as "4 differences: 2 files changed, 1 only in
    //  after.po, 1 in the volume's structures (the bitmap)", or "The images
    //  are identical"; and the tooltip of its icon, on how images are
    //  compared.
    static std::wstring  FormatSummary (const vector<VolumeDifferences> & volumes, const SideNames & names);
    static std::wstring  GetMethodTip  ();

    //  "Block 7", or "Blocks 128-135" for side-by-side blocks.
    static std::wstring  FormatRun (const vector<uint32_t> & blocks);

    static vector<BlockDifferenceItem>  BuildItems (const vector<VolumeDifferences> & volumes, const std::set<VolumeDifferenceKind> & hidden, const SideNames & names);

    //  The keys of the closed items, and every item with children opened
    //  except those, so a tree is fully open when first built and a tree
    //  built again has the same rows closed. A key in the earlier set whose
    //  row the filter hides stays in the set, so the row is closed when it
    //  is listed again. FindKey returns the item with a key, or -1.
    static std::set<std::wstring>  GetCollapsedKeys (const std::set<std::wstring> & earlier, const vector<BlockDifferenceItem> & items);
    static void                    ExpandAllBut     (const std::set<std::wstring> & keys, vector<BlockDifferenceItem> & ioItems);
    static int                     FindKey          (const vector<BlockDifferenceItem> & items, const std::wstring & key);

    //  The items that are fields or blocks, or rows of blocks, in list order.
    static vector<int>  GetSteps (const vector<BlockDifferenceItem> & items);

    //  "2 of 5 differences", or "5 differences" with none selected.
    static std::wstring  FormatPosition (int step, size_t count);

    //  Why an image's block is marked as differing, for the block's label, as
    //  "Marked as used but not part of any file", with the kind of the
    //  difference. Empty for a block that doesn't differ, and outKind isn't
    //  set.
    static std::wstring  DescribeBlock (const vector<VolumeDifferences> & volumes, uint32_t block, bool isB, const SideNames & names, VolumeDifferenceKind & outKind);

private:
    static void          AddRow        (const VolumeDifferences & volume, const DifferenceRow & row, int parent, int depth, const SideNames & names, vector<BlockDifferenceItem> & ioItems);
    static std::wstring  GetRowName    (const DifferenceRow & row);
    static std::wstring  GetRowDetail  (const DifferenceRow & row, const SideNames & names);
    static std::wstring  MakeKey       (const vector<BlockDifferenceItem> & items, int parent, wchar_t type, VolumeDifferenceKind kind, const std::wstring & name);
    static uint32_t      ToImage       (uint32_t first, uint32_t block);
    static bool          IsPositionRun (const DifferenceRow & row);

    static const DifferenceRow *  FindBlockRow   (const DifferenceRow & row, uint32_t block, bool isB);
    static std::wstring           GetBlockReason (const DifferenceRow & row, bool isB, const SideNames & names);
};
