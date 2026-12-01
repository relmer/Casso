#include "Pch.h"

#include "Core/NumberFormat.h"
#include "Ui/DiskInspector/Blocks/BlockStripCells.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripCells::BuildFileRows
//
//  Each part of the file is as long as the longer image's, so the rows
//  stay aligned: the key block, then for each fork its index blocks and
//  its data blocks, with a gap before the second fork.
//
////////////////////////////////////////////////////////////////////////////////

vector<BlockStripCells::Row> BlockStripCells::BuildFileRows (const FileBlockList & a, uint32_t firstA, const FileBlockList * b, uint32_t firstB)
{
    vector<const FileBlockList *>  lists  = { &a };
    vector<uint32_t>               firsts = { firstA };
    vector<Row>                    rows;
    bool                           hasKey = a.GetKeyBlock() != BlockMap::kNoBlock;
    size_t                         index  = 0;
    size_t                         length = 0;



    if (b != nullptr)
    {
        lists.push_back  (b);
        firsts.push_back (firstB);
        hasKey = hasKey || b->GetKeyBlock() != BlockMap::kNoBlock;
    }

    rows.resize (lists.size());

    for (size_t r = 0; r < lists.size() && hasKey; r++)
    {
        uint32_t  key = lists[r]->GetKeyBlock();

        rows[r].push_back ({ key == BlockMap::kNoBlock ? BlockStripSlot::kNoBlock : firsts[r] + key });
    }

    for (size_t fork = 0; fork < FileBlockList::kForkCount; fork++)
    {
        index  = 0;
        length = 0;

        for (const FileBlockList * list : lists)
        {
            index  = std::max (index, list->GetFork (fork).indexBlocks.size());
            length = std::max (length, list->GetFork (fork).blocks.size());
        }

        if (index + length == 0)
        {
            continue;
        }

        for (size_t r = 0; r < lists.size(); r++)
        {
            if (fork > 0 && !rows[r].empty())
            {
                BlockStripSlot  gap;

                gap.isGap = true;
                rows[r].push_back (gap);
            }

            AddFork (lists[r]->GetFork (fork), firsts[r], length, index, rows[r]);
        }
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripCells::AddFork
//
//  `indexes` index slots, then `length` data slots, each empty past the
//  fork's end.
//
////////////////////////////////////////////////////////////////////////////////

void BlockStripCells::AddFork (const FileFork & fork, uint32_t first, size_t length, size_t indexes, Row & ioRow)
{
    BlockStripSlot  slot;
    size_t          i    = 0;



    for (i = 0; i < indexes; i++)
    {
        slot       = BlockStripSlot();
        slot.block = i < fork.indexBlocks.size() ? first + fork.indexBlocks[i] : BlockStripSlot::kNoBlock;
        ioRow.push_back (slot);
    }

    for (i = 0; i < length; i++)
    {
        slot          = BlockStripSlot();
        slot.isSparse = i < fork.blocks.size() && fork.blocks[i] == FileFork::kSparse;
        slot.block    = i < fork.blocks.size() && !slot.isSparse ? first + fork.blocks[i] : BlockStripSlot::kNoBlock;
        ioRow.push_back (slot);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripCells::BuildRun
//
////////////////////////////////////////////////////////////////////////////////

BlockStripCells::Row BlockStripCells::BuildRun (const vector<uint32_t> & blocks)
{
    Row  row;



    for (uint32_t block : blocks)
    {
        row.push_back ({ block });
    }

    return row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripCells::FindLooseRun
//
////////////////////////////////////////////////////////////////////////////////

vector<uint32_t> BlockStripCells::FindLooseRun (const BlockMap & map, uint32_t block)
{
    vector<uint32_t>  run;
    uint32_t          first = block;
    uint32_t          end   = block;



    auto  isLoose = [&map] (uint32_t at) { return at < map.GetBlockCount() && map.blocks[at].owners.empty() && map.blocks[at].structure == BlockStructure::None; };

    if (!isLoose (block))
    {
        return run;
    }

    while (first > 0 && isLoose (first - 1))
    {
        first--;
    }

    while (isLoose (end))
    {
        end++;
    }

    for (uint32_t at = first; at < end; at++)
    {
        run.push_back (at);
    }

    return run;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripCells::Fit
//
//  The slots in view are a share of them, at least one. A cell covers as
//  many slots as it takes to fit the view's slots in cells at least
//  `minCellPx` wide.
//
////////////////////////////////////////////////////////////////////////////////

BlockStripCells::View BlockStripCells::Fit (size_t slots, int widthPx, int minCellPx, int maxCellPx, double start, double span)
{
    View    view;
    size_t  inView = 0;
    size_t  fit    = 0;



    if (slots == 0 || widthPx <= 0)
    {
        return view;
    }

    inView       = std::clamp ((size_t) std::llround (std::clamp (span, 0.0, 1.0) * (double) slots), (size_t) 1, slots);
    view.first   = std::min ((size_t) std::llround (std::clamp (start, 0.0, 1.0) * (double) slots), slots - inView);
    fit          = std::max ((size_t) 1, (size_t) (widthPx / std::max (1, minCellPx)));
    view.perCell = (inView + fit - 1) / fit;
    view.cells   = (inView + view.perCell - 1) / view.perCell;
    view.cellPx  = std::clamp (widthPx / (int) view.cells, 1, std::max (1, maxCellPx));

    return view;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripCells::GetCellRect
//
////////////////////////////////////////////////////////////////////////////////

RECT BlockStripCells::GetCellRect (const View & view, const RECT & area, size_t rows, size_t row, size_t cell)
{
    int  rowH = rows == 0 ? 0 : (int) (area.bottom - area.top) / (int) rows;
    int  x    = area.left + (int) cell * view.cellPx;
    int  y    = area.top + (int) row * rowH;



    return { x, y, x + view.cellPx, y + rowH };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripCells::HitTest
//
////////////////////////////////////////////////////////////////////////////////

int64_t BlockStripCells::HitTest (const View & view, const RECT & area, size_t rows, POINT point, size_t & outRow)
{
    int     rowH = rows == 0 ? 0 : (int) (area.bottom - area.top) / (int) rows;
    size_t  cell = 0;



    if (rowH <= 0 || view.cellPx <= 0 || point.x < area.left || point.y < area.top)
    {
        return -1;
    }

    cell   = (size_t) ((point.x - area.left) / view.cellPx);
    outRow = (size_t) ((point.y - area.top) / rowH);

    if (cell >= view.cells || outRow >= rows)
    {
        return -1;
    }

    return (int64_t) (view.first + cell * view.perCell);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripCells::OrderAOverB
//
////////////////////////////////////////////////////////////////////////////////

void BlockStripCells::OrderAOverB (vector<Row> & ioRows, bool isActiveB)
{
    if (isActiveB && ioRows.size() == 2)
    {
        std::swap (ioRows[0], ioRows[1]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripCells::FormatCaption
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockStripCells::FormatCaption (const std::wstring & name, const Row & row, const FitsFn & fits)
{
    vector<std::wstring>  runs;
    std::wstring          caption;
    std::wstring          kept;
    size_t                count = 0;
    uint32_t              first = 0;
    uint32_t              last  = 0;



    auto  endRun = [&] ()
    {
        runs.push_back (first == last ? NumberFormat::FormatInteger (first) : NumberFormat::FormatInteger (first) + L"-" + NumberFormat::FormatInteger (last));
    };

    for (const BlockStripSlot & slot : row)
    {
        if (slot.block == BlockStripSlot::kNoBlock)
        {
            continue;
        }

        if (count > 0 && slot.block == last + 1)
        {
            last = slot.block;
        }
        else
        {
            if (count > 0)
            {
                endRun();
            }

            first = slot.block;
            last  = slot.block;
        }

        count++;
    }

    if (count > 0)
    {
        endRun();
    }

    caption = name + L": " + NumberFormat::FormatInteger (count) + (count == 1 ? L" block" : L" blocks");

    for (size_t i = 0; i < runs.size(); i++)
    {
        kept = caption + L", " + runs[i];

        if (fits && !fits (i + 1 < runs.size() ? kept + L", " + s_kchEllipsis : kept))
        {
            return caption + L", " + s_kchEllipsis;
        }

        caption = std::move (kept);
    }

    return caption;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripCells::FormatTip
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockStripCells::FormatTip (const Row & row, size_t slot)
{
    size_t  number = 0;
    size_t  count  = 0;



    if (slot >= row.size() || row[slot].block == BlockStripSlot::kNoBlock)
    {
        return std::wstring();
    }

    for (size_t at = 0; at < row.size(); at++)
    {
        if (row[at].block != BlockStripSlot::kNoBlock)
        {
            count++;
            number = at == slot ? count : number;
        }
    }

    return L"Block " + NumberFormat::FormatInteger (row[slot].block) + L", " + NumberFormat::FormatInteger (number) + L" of " + NumberFormat::FormatInteger (count);
}
