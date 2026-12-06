#include "Pch.h"

#include "Core/NumberFormat.h"
#include "Ui/DiskInspector/Blocks/BlockContentsTree.h"
#include "Ui/DiskInspector/Blocks/BlockDifferenceText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::GetColumns
//
////////////////////////////////////////////////////////////////////////////////

vector<std::wstring> BlockDifferenceText::GetColumns (const SideNames & names)
{
    return { L"Difference", L"Details", names.a, names.b };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::GetKindName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockDifferenceText::GetKindName (VolumeDifferenceKind kind, const SideNames & names)
{
    switch (kind)
    {
        case VolumeDifferenceKind::Changed:   return L"Changed";
        case VolumeDifferenceKind::OnlyInA:   return L"Only in " + names.a;
        case VolumeDifferenceKind::OnlyInB:   return L"Only in " + names.b;
        case VolumeDifferenceKind::Volume:    return L"Volume structure";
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
//  The kind's name after the count, its first letter in lowercase and the
//  image's label as it is.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockDifferenceText::FormatKind (VolumeDifferenceKind kind, int count, const SideNames & names)
{
    std::wstring  name = GetKindName (kind, names);



    if (!name.empty())
    {
        name[0] = (wchar_t) towlower (name[0]);
    }

    return NumberFormat::FormatInteger (count) + L" " + name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::FormatPill
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockDifferenceText::FormatPill (VolumeDifferenceKind kind, int count, const SideNames & names)
{
    return GetKindName (kind, names) + L" (" + NumberFormat::FormatInteger (count) + L")";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::FormatTotals
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockDifferenceText::FormatTotals (const vector<KindCount> & counts, const SideNames & names)
{
    std::wstring  text;



    for (const auto & [kind, count] : counts)
    {
        text += (text.empty() ? L"" : L", ") + FormatKind (kind, count, names);
    }

    return text.empty() ? std::wstring (L"The images are identical") : text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::FormatSummary
//
//  The count of top rows, then a phrase for each kind there is: files
//  changed, runs of blocks changed in a volume compared by position, rows
//  only in each image, the volume's structures that differ, and runs of
//  free space.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockDifferenceText::FormatSummary (const vector<VolumeDifferences> & volumes, const SideNames & names)
{
    int                   files     = 0;
    int                   runs      = 0;
    int                   onlyA     = 0;
    int                   onlyB     = 0;
    int                   volumeCnt = 0;
    int                   freeRuns  = 0;
    vector<std::wstring>  parts;
    vector<std::wstring>  phrases;
    std::wstring          text;



    for (const VolumeDifferences & volume : volumes)
    {
        for (const DifferenceRow & row : volume.rows)
        {
            switch (row.kind)
            {
                case VolumeDifferenceKind::Changed:   (IsPositionRun (row) ? runs : files)++;  break;
                case VolumeDifferenceKind::OnlyInA:   onlyA++;                                 break;
                case VolumeDifferenceKind::OnlyInB:   onlyB++;                                 break;
                case VolumeDifferenceKind::FreeSpace: freeRuns += std::max (1, (int) row.children.size());  break;

                case VolumeDifferenceKind::Volume:
                {
                    std::wstring  part = row.part == VolumePart::Header ? L"the header" : row.part == VolumePart::BootBlocks ? L"the boot blocks" : row.part == VolumePart::Bitmap ? L"the bitmap"
                                        : row.part == VolumePart::Directory ? L"the directory" : std::wstring();

                    volumeCnt++;

                    if (!part.empty() && std::find (parts.begin(), parts.end(), part) == parts.end())
                    {
                        parts.push_back (part);
                    }

                    break;
                }
            }
        }
    }

    if (files > 0)
    {
        phrases.push_back (NumberFormat::FormatInteger (files) + (files == 1 ? L" file changed" : L" files changed"));
    }

    if (runs > 0)
    {
        phrases.push_back (NumberFormat::FormatInteger (runs) + (runs == 1 ? L" run of blocks changed" : L" runs of blocks changed"));
    }

    if (onlyA > 0)
    {
        phrases.push_back (NumberFormat::FormatInteger (onlyA) + L" only in " + names.a);
    }

    if (onlyB > 0)
    {
        phrases.push_back (NumberFormat::FormatInteger (onlyB) + L" only in " + names.b);
    }


    if (volumeCnt > 0)
    {
        std::wstring  list;

        for (const std::wstring & part : parts)
        {
            list += (list.empty() ? L"" : L", ") + part;
        }

        phrases.push_back (NumberFormat::FormatInteger (volumeCnt) + L" in the volume's structures" + (list.empty() ? std::wstring() : L" (" + list + L")"));
    }

    if (freeRuns > 0)
    {
        phrases.push_back (NumberFormat::FormatInteger (freeRuns) + (freeRuns == 1 ? L" run of free space" : L" runs of free space"));
    }


    if (phrases.empty())
    {
        return L"The images are identical";
    }

    for (const std::wstring & phrase : phrases)
    {
        text += (text.empty() ? L"" : L", ") + phrase;
    }

    return BlockComparison::FormatCount ((size_t) (files + runs + onlyA + onlyB + volumeCnt + freeRuns)) + L": " + text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::GetMethodTip
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockDifferenceText::GetMethodTip()
{
    return L"Files are matched by path and compared by contents and catalog entry. The header, boot blocks, bitmap and free space are also compared. "
           L"Dates and locations are skipped unless Dates or Location is on.";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::BuildItems
//
////////////////////////////////////////////////////////////////////////////////

vector<BlockDifferenceItem> BlockDifferenceText::BuildItems (const vector<VolumeDifferences> & volumes, const std::set<VolumeDifferenceKind> & hidden, const SideNames & names)
{
    vector<BlockDifferenceItem>  items;



    for (const VolumeDifferences & volume : volumes)
    {
        for (const DifferenceRow & row : volume.rows)
        {
            if (!hidden.contains (row.kind))
            {
                AddRow (volume, row, -1, 0, names, items);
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

void BlockDifferenceText::AddRow (const VolumeDifferences & volume, const DifferenceRow & row, int parent, int depth, const SideNames & names, vector<BlockDifferenceItem> & ioItems)
{
    BlockDifferenceItem  item;
    int                  index = (int) ioItems.size();



    item.type   = BlockDifferenceItem::Type::Row;
    item.kind   = row.kind;
    item.parent = parent;
    item.depth  = depth;
    item.cells  = { GetRowName (row), GetRowDetail (row, names), std::wstring(), std::wstring() };
    item.key    = MakeKey (ioItems, parent, L'R', row.kind, parent < 0 ? std::to_wstring (volume.firstA) + L"|" + item.cells[kName] : item.cells[kName]);
    item.blockA = row.blocksA.empty() ? BlockDifferenceItem::kNoBlock : ToImage (volume.firstA, row.blocksA[0]);
    item.blockB = row.blocksB.empty() ? BlockDifferenceItem::kNoBlock : ToImage (volume.firstB, row.blocksB[0]);
    item.isRun  = IsPositionRun (row) || (row.path.empty() && row.part == VolumePart::None && row.children.empty() && row.fields.empty() && row.blocks.empty());

    if (item.isRun)
    {
        for (uint32_t block : row.blocksA)
        {
            item.runA.push_back (ToImage (volume.firstA, block));
        }

        for (uint32_t block : row.blocksB)
        {
            item.runB.push_back (ToImage (volume.firstB, block));
        }
    }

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
        child.key    = MakeKey (ioItems, index, L'F', row.kind, field.label);

        ioItems[(size_t) index].children.push_back ((int) ioItems.size());
        ioItems.push_back (std::move (child));
    }

    for (const BlockPairDifference & pair : IsPositionRun (row) ? std::span<const BlockPairDifference>() : std::span<const BlockPairDifference> (row.blocks))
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
        child.key    = MakeKey (ioItems, index, L'B', row.kind, child.cells[kName]);

        ioItems[(size_t) index].children.push_back ((int) ioItems.size());
        ioItems.push_back (std::move (child));
    }

    for (const DifferenceRow & child : row.children)
    {
        AddRow (volume, child, index, depth + 1, names, ioItems);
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
        case VolumePart::Directory:  return L"Directory blocks";
        case VolumePart::None:       break;
    }

    if (row.kind == VolumeDifferenceKind::FreeSpace && !row.children.empty())
    {
        return L"Free space";
    }

    return FormatRun (row.blocksA.empty() ? row.blocksB : row.blocksA);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::IsPositionRun
//
//  A row of a volume compared by position: blocks that differ, and no path.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockDifferenceText::IsPositionRun (const DifferenceRow & row)
{
    return row.kind == VolumeDifferenceKind::Changed && row.path.empty() && row.part == VolumePart::None && !row.blocks.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::FormatRun
//
//  "Block 7" for one block, "Blocks 128-135" for side-by-side blocks, and
//  as BlockContentsTree::DescribeBlocks has them otherwise.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockDifferenceText::FormatRun (const vector<uint32_t> & blocks)
{
    if (blocks.size() == 1)
    {
        return L"Block " + NumberFormat::FormatInteger (blocks.front());
    }

    if (blocks.size() > 1 && blocks.back() - blocks.front() + 1 == blocks.size())
    {
        return L"Blocks " + NumberFormat::FormatInteger (blocks.front()) + L"-" + NumberFormat::FormatInteger (blocks.back());
    }

    return BlockContentsTree::DescribeBlocks (blocks);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::GetRowDetail
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockDifferenceText::GetRowDetail (const DifferenceRow & row, const SideNames & names)
{
    const std::wstring  & used = row.usedIn == 0 ? names.a : names.b;
    const std::wstring  & free = row.usedIn == 0 ? names.b : names.a;



    if (row.usedIn >= 0)
    {
        return row.owner.empty() ? L"Marked used, no file uses it, in " + used
                                 : L"Used by " + row.owner + L" in " + used + L", free in " + free;
    }

    if (IsPositionRun (row))
    {
        return row.blocks.size() == 1 ? BlockComparison::FormatDetails (row.blocks.front().difference)
                                      : NumberFormat::FormatInteger (row.blocks.size()) + L" blocks differ";
    }

    switch (row.kind)
    {
        case VolumeDifferenceKind::Changed:
            return row.isContents && row.isEntry ? L"Contents and entry" : row.isContents ? L"Contents" : row.isEntry ? L"Entry" : std::wstring();

        case VolumeDifferenceKind::OnlyInA:
        case VolumeDifferenceKind::OnlyInB:
            return GetKindName (row.kind, names);

        default:
            break;
    }

    return std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::MakeKey
//
//  The parent's key, then the item's type, its kind and its name, so a row
//  keeps its key while other rows come and go around it. A top row's name
//  starts with its volume's first block, as two volumes have rows of the
//  same name.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockDifferenceText::MakeKey (const vector<BlockDifferenceItem> & items, int parent, wchar_t type, VolumeDifferenceKind kind, const std::wstring & name)
{
    std::wstring  key = parent >= 0 ? items[(size_t) parent].key + L"/" : std::wstring();



    return key + type + std::to_wstring ((int) kind) + L":" + name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::GetCollapsedKeys
//
////////////////////////////////////////////////////////////////////////////////

std::set<std::wstring> BlockDifferenceText::GetCollapsedKeys (const std::set<std::wstring> & earlier, const vector<BlockDifferenceItem> & items)
{
    std::set<std::wstring>  keys = earlier;



    for (const BlockDifferenceItem & item : items)
    {
        if (item.children.empty() || item.isExpanded)
        {
            keys.erase (item.key);
        }
        else
        {
            keys.insert (item.key);
        }
    }

    return keys;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::ExpandAllBut
//
////////////////////////////////////////////////////////////////////////////////

void BlockDifferenceText::ExpandAllBut (const std::set<std::wstring> & keys, vector<BlockDifferenceItem> & ioItems)
{
    for (BlockDifferenceItem & item : ioItems)
    {
        item.isExpanded = !item.children.empty() && !keys.contains (item.key);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::FindKey
//
////////////////////////////////////////////////////////////////////////////////

int BlockDifferenceText::FindKey (const vector<BlockDifferenceItem> & items, const std::wstring & key)
{
    for (size_t i = 0; i < items.size() && !key.empty(); i++)
    {
        if (items[i].key == key)
        {
            return (int) i;
        }
    }

    return -1;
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





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::DescribeBlock
//
//  The first row that marks the block, as BlockCellColors::BuildKinds
//  colors the maps: a row before its children, and a row without a path
//  for the same blocks in both images.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockDifferenceText::DescribeBlock (const vector<VolumeDifferences> & volumes, uint32_t block, bool isB, const SideNames & names, VolumeDifferenceKind & outKind)
{
    const DifferenceRow  * found = nullptr;
    uint32_t               first = 0;



    for (const VolumeDifferences & volume : volumes)
    {
        first = isB ? volume.firstB : volume.firstA;

        for (size_t i = 0; found == nullptr && block >= first && i < volume.rows.size(); i++)
        {
            found = FindBlockRow (volume.rows[i], block - first, isB);
        }

        if (found != nullptr)
        {
            outKind = found->kind;
            return GetBlockReason (*found, isB, names);
        }
    }

    return std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::FindBlockRow
//
//  The row or child row that marks a block of the volume, or null.
//
////////////////////////////////////////////////////////////////////////////////

const DifferenceRow * BlockDifferenceText::FindBlockRow (const DifferenceRow & row, uint32_t block, bool isB)
{
    bool                   isBoth = row.path.empty();
    const DifferenceRow  * found  = nullptr;



    for (const vector<uint32_t> * blocks : { &row.blocksA, &row.blocksB })
    {
        if ((isBoth || blocks == (isB ? &row.blocksB : &row.blocksA)) && std::find (blocks->begin(), blocks->end(), block) != blocks->end())
        {
            return &row;
        }
    }

    for (size_t i = 0; found == nullptr && i < row.children.size(); i++)
    {
        found = FindBlockRow (row.children[i], block, isB);
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::GetBlockReason
//
//  A run marked used in one image: "Marked as used but not part of any
//  file", or "Used by PATH, free in B.po", in the image that marks it, and
//  "Free here, ..." in the other. A file's row: what differs in it, or which image has
//  it. A structure's or free space's row: that its blocks differ.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockDifferenceText::GetBlockReason (const DifferenceRow & row, bool isB, const SideNames & names)
{
    bool                  isUsedHere = row.usedIn == (isB ? 1 : 0);
    const std::wstring  & usedName   = row.usedIn == 0 ? names.a : names.b;



    if (row.usedIn >= 0 && row.owner.empty())
    {
        return isUsedHere ? std::wstring (L"Marked as used but not part of any file") : L"Free here, marked as used in " + usedName + L" but not part of any file";
    }

    if (row.usedIn >= 0)
    {
        return isUsedHere ? L"Used by " + row.owner + L", free in " + (row.usedIn == 0 ? names.b : names.a) : L"Free here, used by " + row.owner + L" in " + usedName;
    }

    if (IsPositionRun (row))
    {
        return row.blocks.size() == 1 ? BlockComparison::FormatDetails (row.blocks.front().difference) : std::wstring (L"Contents differ");
    }

    if (row.kind == VolumeDifferenceKind::OnlyInA || row.kind == VolumeDifferenceKind::OnlyInB)
    {
        return row.path + L": " + GetKindName (row.kind, names);
    }

    if (!row.path.empty())
    {
        return row.path + (row.isContents && row.isEntry ? L": contents and entry differ" : row.isEntry ? L": entry differs" : L": contents differ");
    }

    return GetRowName (row) + L" differs";
}