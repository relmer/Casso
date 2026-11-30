#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/InspectorTables.h"

class BlockInspectorModel;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceItem
//
//  One block of the Differences list: its number, the first file it is in,
//  its role on the map or the image it is only in, and how its bytes differ.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockDifferenceItem
{
    uint32_t      block = 0;
    std::wstring  file;
    std::wstring  kind;
    std::wstring  details;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText
//
//  The rows of block mode's Differences list, built outside the view so they
//  can be tested: a row for each block that is different, in block order, a
//  filter pill for each kind with its count, and a sort by any column.
//
////////////////////////////////////////////////////////////////////////////////

class BlockDifferenceText
{
public:
    enum Column { kBlock, kFile, kKind, kDetails, kColumnCount };

    static vector<std::wstring>  GetColumns ();

    //  The blocks that are different, in block order; none while not
    //  comparing.
    static vector<BlockDifferenceItem>  BuildItems (const BlockInspectorModel & model);

    //  Each kind of the items with its count, in order of the kinds' text.
    static vector<std::pair<std::wstring, int>>  CountKinds (const vector<BlockDifferenceItem> & items);

    //  A kind's pill, as "2 volume bitmap".
    static std::wstring  FormatKind (const std::wstring & kind, int count);

    //  A row for each item whose kind isn't hidden, sorted by a column, or in
    //  block order for -1. Each row's `finding` is its item's index.
    static vector<TableRow>  BuildRows (const vector<BlockDifferenceItem> & items, const std::set<std::wstring> & hidden, int sortColumn, bool isDescending);
};
