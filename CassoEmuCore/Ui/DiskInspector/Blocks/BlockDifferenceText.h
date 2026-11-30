#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/VolumeComparison.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceItem
//
//  One row of the Differences tree: a comparison's row, one of its fields,
//  or one of its blocks. A row of a kind has the volume's rows' text; a
//  field row has the field's label and the two images' values; a block row
//  has how its bytes differ. `blockA` and `blockB` are the image's blocks
//  the row selects, in each image's numbers, kNoBlock for none.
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

    static vector<std::wstring>  GetColumns ();

    //  A kind's name, as "Only in A".
    static std::wstring  GetKindName (VolumeDifferenceKind kind);

    //  How many top rows of each kind the volumes have, in the kinds'
    //  order, for each kind there is.
    static vector<KindCount>  CountKinds (const vector<VolumeDifferences> & volumes);

    //  A kind's pill, as "3 changed".
    static std::wstring  FormatKind (VolumeDifferenceKind kind, int count);

    //  The infobar's totals, as "3 changed, 1 only in B", or "The images are
    //  identical".
    static std::wstring  FormatTotals (const vector<KindCount> & counts);

    static vector<BlockDifferenceItem>  BuildItems (const vector<VolumeDifferences> & volumes, const std::set<VolumeDifferenceKind> & hidden);

    //  The items that are fields or blocks, or rows of blocks, in list order.
    static vector<int>  GetSteps (const vector<BlockDifferenceItem> & items);

    //  "2 of 5 differences", or "5 differences" with none selected.
    static std::wstring  FormatPosition (int step, size_t count);

private:
    static void          AddRow       (const VolumeDifferences & volume, const DifferenceRow & row, int parent, int depth, vector<BlockDifferenceItem> & ioItems);
    static std::wstring  GetRowName   (const DifferenceRow & row);
    static std::wstring  GetRowDetail (const DifferenceRow & row);
    static uint32_t      ToImage      (uint32_t first, uint32_t block);
};
