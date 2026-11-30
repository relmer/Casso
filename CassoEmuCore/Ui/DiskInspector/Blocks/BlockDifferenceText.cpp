#include "Pch.h"

#include "Core/NumberFormat.h"
#include "Ui/DiskInspector/Blocks/BlockContentsTree.h"
#include "Ui/DiskInspector/Blocks/BlockDifferenceText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::GetColumns
//
////////////////////////////////////////////////////////////////////////////////

vector<std::wstring> BlockDifferenceText::GetColumns()
{
    return { L"Difference", L"Details", L"A", L"B" };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::GetKindName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockDifferenceText::GetKindName (VolumeDifferenceKind kind)
{
    switch (kind)
    {
        case VolumeDifferenceKind::Changed:   return L"Changed";
        case VolumeDifferenceKind::OnlyInA:   return L"Only in A";
        case VolumeDifferenceKind::OnlyInB:   return L"Only in B";
        case VolumeDifferenceKind::Volume:    return L"Volume";
        case VolumeDifferenceKind::FreeSpace: return L"Free space";
    }

    return std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::CountKinds
//
////////////////////////////////////////////////////////////////////////////////

vector<BlockDifferenceText::KindCount> BlockDifferenceText::CountKinds (const vector<VolumeDifferences> & volumes)
{
    std::map<VolumeDifferenceKind, int>  counts;
    vector<KindCount>                    result;



    for (const VolumeDifferences & volume : volumes)
    {
        for (const DifferenceRow & row : volume.rows)
        {
            counts[row.kind]++;
        }
    }

    for (const auto & [kind, count] : counts)
    {
        result.push_back ({ kind, count });
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::FormatKind
//
//  The kind's name in lowercase after the count, with "A" and "B" as they
//  are.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockDifferenceText::FormatKind (VolumeDifferenceKind kind, int count)
{
    std::wstring  name = GetKindName (kind);



    if (!name.empty())
    {
        name[0] = (wchar_t) towlower (name[0]);
    }

    return NumberFormat::FormatInteger (count) + L" " + name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::FormatTotals
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockDifferenceText::FormatTotals (const vector<KindCount> & counts)
{
    std::wstring  text;



    for (const auto & [kind, count] : counts)
    {
        text += (text.empty() ? L"" : L", ") + FormatKind (kind, count);
    }

    return text.empty() ? std::wstring (L"The images are identical") : text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::BuildItems
//
////////////////////////////////////////////////////////////////////////////////

vector<BlockDifferenceItem> BlockDifferenceText::BuildItems (const vector<VolumeDifferences> & volumes, const std::set<VolumeDifferenceKind> & hidden)
{
    vector<BlockDifferenceItem>  items;



    for (const VolumeDifferences & volume : volumes)
    {
        for (const DifferenceRow & row : volume.rows)
        {
            if (!hidden.contains (row.kind))
            {
                AddRow (volume, row, -1, 0, items);
            }
        }
    }

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::AddRow
//
//  A row, then its fields, then its blocks, then its children. A row
//  selects the first block it covers in each image; a field, its row's.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDifferenceText::AddRow (const VolumeDifferences & volume, const DifferenceRow & row, int parent, int depth, vector<BlockDifferenceItem> & ioItems)
{
    BlockDifferenceItem  item;
    int                  index = (int) ioItems.size();



    item.type   = BlockDifferenceItem::Type::Row;
    item.kind   = row.kind;
    item.parent = parent;
    item.depth  = depth;
    item.cells  = { GetRowName (row), GetRowDetail (row), std::wstring(), std::wstring() };
    item.blockA = row.blocksA.empty() ? BlockDifferenceItem::kNoBlock : ToImage (volume.firstA, row.blocksA[0]);
    item.blockB = row.blocksB.empty() ? BlockDifferenceItem::kNoBlock : ToImage (volume.firstB, row.blocksB[0]);
    item.isRun  = row.path.empty() && row.part == VolumePart::None && row.children.empty() && row.fields.empty() && row.blocks.empty();

    ioItems.push_back (std::move (item));

    if (parent >= 0)
    {
        ioItems[(size_t) parent].children.push_back (index);
    }

    for (const FieldDifference & field : row.fields)
    {
        BlockDifferenceItem  child;

        child.type   = BlockDifferenceItem::Type::Field;
        child.kind   = row.kind;
        child.parent = index;
        child.depth  = depth + 1;
        child.cells  = { field.label, std::wstring(), field.a, field.b };
        child.blockA = ioItems[(size_t) index].blockA;
        child.blockB = ioItems[(size_t) index].blockB;

        ioItems[(size_t) index].children.push_back ((int) ioItems.size());
        ioItems.push_back (std::move (child));
    }

    for (const BlockPairDifference & pair : row.blocks)
    {
        BlockDifferenceItem  child;
        std::wstring         name = L"Block " + NumberFormat::FormatInteger (pair.number);

        child.type   = BlockDifferenceItem::Type::Block;
        child.kind   = row.kind;
        child.parent = index;
        child.depth  = depth + 1;
        child.cells  = { pair.fork > 0 ? name + L" of the resource fork" : name, BlockComparison::FormatDetails (pair.difference),
                         pair.blockA == BlockPairDifference::kNoBlock ? std::wstring() : NumberFormat::FormatInteger (ToImage (volume.firstA, pair.blockA)),
                         pair.blockB == BlockPairDifference::kNoBlock ? std::wstring() : NumberFormat::FormatInteger (ToImage (volume.firstB, pair.blockB)) };
        child.blockA = pair.blockA == BlockPairDifference::kNoBlock ? BlockDifferenceItem::kNoBlock : ToImage (volume.firstA, pair.blockA);
        child.blockB = pair.blockB == BlockPairDifference::kNoBlock ? BlockDifferenceItem::kNoBlock : ToImage (volume.firstB, pair.blockB);

        ioItems[(size_t) index].children.push_back ((int) ioItems.size());
        ioItems.push_back (std::move (child));
    }

    for (const DifferenceRow & child : row.children)
    {
        AddRow (volume, child, index, depth + 1, ioItems);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::GetRowName
//
//  A file's or a directory's path, a volume structure's name, or for a
//  row with neither, as a run of free blocks, the blocks it covers.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockDifferenceText::GetRowName (const DifferenceRow & row)
{
    if (!row.path.empty())
    {
        return row.path;
    }

    switch (row.part)
    {
        case VolumePart::Header:     return L"Header";
        case VolumePart::BootBlocks: return L"Boot blocks";
        case VolumePart::Bitmap:     return L"Bitmap";
        case VolumePart::None:       break;
    }

    if (row.kind == VolumeDifferenceKind::FreeSpace && !row.children.empty())
    {
        return L"Free space";
    }

    return BlockContentsTree::DescribeBlocks (row.blocksA.empty() ? row.blocksB : row.blocksA);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::GetRowDetail
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockDifferenceText::GetRowDetail (const DifferenceRow & row)
{
    switch (row.kind)
    {
        case VolumeDifferenceKind::Changed:
            return row.isContents && row.isEntry ? L"Contents and entry" : row.isContents ? L"Contents" : row.isEntry ? L"Entry" : std::wstring();

        case VolumeDifferenceKind::OnlyInA:
        case VolumeDifferenceKind::OnlyInB:
            return GetKindName (row.kind);

        default:
            break;
    }

    return std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::ToImage
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BlockDifferenceText::ToImage (uint32_t first, uint32_t block)
{
    return block == BlockMap::kNoBlock ? BlockMap::kNoBlock : first + block;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::GetSteps
//
////////////////////////////////////////////////////////////////////////////////

vector<int> BlockDifferenceText::GetSteps (const vector<BlockDifferenceItem> & items)
{
    vector<int>  steps;



    for (size_t i = 0; i < items.size(); i++)
    {
        if (items[i].type != BlockDifferenceItem::Type::Row || items[i].isRun)
        {
            steps.push_back ((int) i);
        }
    }

    return steps;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::FormatPosition
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockDifferenceText::FormatPosition (int step, size_t count)
{
    std::wstring  total = BlockComparison::FormatCount (count);



    if (step < 0 || (size_t) step >= count)
    {
        return total;
    }

    return NumberFormat::FormatInteger (step + 1) + L" of " + total;
}
