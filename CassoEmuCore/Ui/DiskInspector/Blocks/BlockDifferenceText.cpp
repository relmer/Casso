#include "Pch.h"

#include "Core/NumberFormat.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/Inspector/Blocks/BlockComparison.h"
#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Devices/Disk/Inspector/DiskComparer.h"
#include "Ui/DiskInspector/Blocks/BlockDifferenceText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::GetColumns
//
////////////////////////////////////////////////////////////////////////////////

vector<std::wstring> BlockDifferenceText::GetColumns()
{
    return { L"Block", L"File", L"Kind", L"Details" };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::BuildItems
//
//  A block past the end of one image is only in the other, under the
//  other's name. Any other block's kind is its role on the map, and its file
//  the first that uses it.
//
////////////////////////////////////////////////////////////////////////////////

vector<BlockDifferenceItem> BlockDifferenceText::BuildItems (const BlockInspectorModel & model)
{
    vector<BlockDifferenceItem>  items;
    SideNames                    names;
    std::wstring                 owners;



    if (!model.IsOpen() || !model.IsComparing())
    {
        return items;
    }

    names = DiskComparer::GetSideNames (TextEncoding::Utf8ToWide (model.GetFile().GetPath()), TextEncoding::Utf8ToWide (model.GetOther()->GetPath()));

    for (const BlockDifference & difference : model.GetDifferences())
    {
        BlockDifferenceItem  item;

        if (!model.IsDifferent (difference.block))
        {
            continue;
        }

        item.block   = difference.block;
        item.details = BlockComparison::FormatDetails (difference);

        if (difference.onlyIn >= 0)
        {
            item.kind = L"Only in " + names.Get (difference.onlyIn);
        }
        else
        {
            owners    = model.GetOwners (difference.block);
            item.file = owners.substr (0, owners.find (L'\n'));
            item.kind = BlockMap::GetRoleName (model.GetRole (difference.block));
        }

        items.push_back (std::move (item));
    }

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::CountKinds
//
////////////////////////////////////////////////////////////////////////////////

vector<std::pair<std::wstring, int>> BlockDifferenceText::CountKinds (const vector<BlockDifferenceItem> & items)
{
    std::map<std::wstring, int>  counts;



    for (const BlockDifferenceItem & item : items)
    {
        counts[item.kind]++;
    }

    return vector<std::pair<std::wstring, int>> (counts.begin(), counts.end());
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::FormatKind
//
//  The kind starts lowercase after its count, as "2 sector changes" does in
//  the track inspector.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockDifferenceText::FormatKind (const std::wstring & kind, int count)
{
    std::wstring  text = kind;



    if (!text.empty())
    {
        text[0] = (wchar_t) towlower (text[0]);
    }

    return NumberFormat::FormatInteger (count) + L" " + text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceText::BuildRows
//
//  The Block column sorts by number; any other by its text without case,
//  then by block.
//
////////////////////////////////////////////////////////////////////////////////

vector<TableRow> BlockDifferenceText::BuildRows (const vector<BlockDifferenceItem> & items, const std::set<std::wstring> & hidden, int sortColumn, bool isDescending)
{
    vector<int>       order;
    vector<TableRow>  rows;



    for (int i = 0; i < (int) items.size(); i++)
    {
        if (!hidden.contains (items[(size_t) i].kind))
        {
            order.push_back (i);
        }
    }

    auto  getText = [&items] (int index, int column) -> const std::wstring &
    {
        const BlockDifferenceItem  & item = items[(size_t) index];

        return column == kFile ? item.file : column == kKind ? item.kind : item.details;
    };

    std::stable_sort (order.begin(), order.end(), [&] (int a, int b)
    {
        int  result = 0;

        if (sortColumn > kBlock && sortColumn < kColumnCount)
        {
            result = _wcsicmp (getText (a, sortColumn).c_str(), getText (b, sortColumn).c_str());
        }

        if (result == 0)
        {
            result = items[(size_t) a].block < items[(size_t) b].block ? -1 : items[(size_t) a].block > items[(size_t) b].block ? 1 : 0;
        }

        return isDescending && sortColumn >= 0 ? result > 0 : result < 0;
    });

    for (int index : order)
    {
        const BlockDifferenceItem  & item = items[(size_t) index];
        TableRow                     row;

        row.cells   = { NumberFormat::FormatInteger (item.block), item.file, item.kind, item.details };
        row.finding = index;
        rows.push_back (std::move (row));
    }

    return rows;
}
