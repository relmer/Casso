#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Ui/DiskInspector/Blocks/BlockContentsView.h"
#include "Ui/DiskInspector/Blocks/BlockMapView.h"
#include "Ui/DiskInspector/Blocks/BlockSelector.h"
#include "Ui/DiskInspector/InspectorMarquee.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelector::Init
//
////////////////////////////////////////////////////////////////////////////////

void BlockSelector::Init (BlockInspectorModel * model, BlockContentsView * contents, BlockMapView * map, const IBlockJobs * jobs, RefreshFn refresh)
{
    m_model    = model;
    m_contents = contents;
    m_map      = map;
    m_jobs     = jobs;
    m_refresh  = std::move (refresh);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelector::IsReady
//
//  An open image, and no job queued or running.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockSelector::IsReady() const
{
    return m_model != nullptr && m_model->IsOpen() && (m_jobs == nullptr || !m_jobs->IsBusy());
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelector::Start
//
////////////////////////////////////////////////////////////////////////////////

void BlockSelector::Start()
{
    const vector<int>  & rows = m_contents->GetTree().GetRows();
    int                  item = rows.empty() ? -1 : rows[0];



    m_contents->SelectItem    (item);
    m_contents->HighlightItem (item);
    m_history.Reset ({ m_model->GetBlock(), item });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelector::Select
//
//  The selection made current, its row's blocks highlighted on the map,
//  and its block drawn once loaded.
//
////////////////////////////////////////////////////////////////////////////////

void BlockSelector::Select (const BlockSelection & selection, bool isRecorded)
{
    if (isRecorded)
    {
        m_history.Go (selection);
    }
    else
    {
        m_history.Replace (selection);
    }

    m_model->ReplaceBlock (selection.block);

    if (m_highlight.empty())
    {
        m_contents->HighlightItem (selection.item);
    }
    else
    {
        m_model->HighlightBlocks (m_highlight);
    }

    m_map->Refresh();

    //  A new highlight chosen anywhere but on the map starts a flight to
    //  it, as a sector chosen off the platter does. A block clicked on the
    //  map starts one too when its row covers several blocks, such as the
    //  volume directory's for block 2.
    if (m_isMapSelecting && !m_map->HasSeveralHighlighted())
    {
        m_map->StopFlight();
    }
    else
    {
        m_map->StartFlight (InspectorMarquee::GetClockMs());
    }

    if (m_refresh)
    {
        m_refresh();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelector::SelectItem
//
////////////////////////////////////////////////////////////////////////////////

void BlockSelector::SelectItem (int item)
{
    uint32_t  block = 0;



    if (!IsReady() || !m_contents->GetTree().IsItem (item))
    {
        return;
    }

    block = m_contents->GetTree().GetFirstBlock (item);
    block = block < m_model->GetBlockCount() ? block : m_model->GetBlock();

    if (m_contents->GetSelectedItem() != item)
    {
        m_contents->SelectItem (item);
    }

    Select ({ block, item }, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelector::SelectBlock
//
////////////////////////////////////////////////////////////////////////////////

void BlockSelector::SelectBlock (uint32_t block)
{
    if (!IsReady() || block >= m_model->GetBlockCount())
    {
        return;
    }

    Select ({ block, m_contents->SelectForBlock (block) }, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelector::SelectMapBlock
//
////////////////////////////////////////////////////////////////////////////////

void BlockSelector::SelectMapBlock (uint32_t block)
{
    m_isMapSelecting = true;
    SelectBlock (block);
    m_isMapSelecting = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelector::FollowBlock
//
//  The block scrolled to in the hex view becomes the current block. The
//  selection is left as it is: its row, its highlighted blocks and the
//  history entry. The map stays where it is. The caller updates the rest
//  of the panel, as a scroll changes less than a selection.
//
////////////////////////////////////////////////////////////////////////////////

void BlockSelector::FollowBlock (uint32_t block)
{
    if (!IsReady() || block >= m_model->GetBlockCount() || block == m_model->GetBlock())
    {
        return;
    }

    m_model->ReplaceBlock (block);
    m_map->Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelector::SelectModelBlock
//
////////////////////////////////////////////////////////////////////////////////

void BlockSelector::SelectModelBlock()
{
    if (IsReady())
    {
        Select ({ m_model->GetBlock(), m_contents->SelectForBlock (m_model->GetBlock()) }, true);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelector::SelectBlocks
//
////////////////////////////////////////////////////////////////////////////////

void BlockSelector::SelectBlocks (const vector<uint32_t> & blocks)
{
    if (!IsReady() || blocks.empty() || blocks[0] >= m_model->GetBlockCount())
    {
        return;
    }

    m_highlight = blocks;
    Select ({ blocks[0], m_contents->SelectForBlock (blocks[0]) }, true);
    m_highlight.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelector::SelectPathPart
//
////////////////////////////////////////////////////////////////////////////////

void BlockSelector::SelectPathPart (size_t index)
{
    vector<int>  path = m_contents->GetTree().GetPath (GetCurrentItem());



    if (index < path.size())
    {
        SelectItem (path[index]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelector::Step
//
//  The next or the previous block replaces the current one, with the row
//  it is part of, without going in the Back history.
//
////////////////////////////////////////////////////////////////////////////////

void BlockSelector::Step (int64_t delta)
{
    if (!IsReady())
    {
        return;
    }

    m_model->StepBlock (delta);
    Select ({ m_model->GetBlock(), m_contents->SelectForBlock (m_model->GetBlock()) }, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelector::GoBack
//
////////////////////////////////////////////////////////////////////////////////

void BlockSelector::GoBack()
{
    if (IsReady() && m_history.GoBack())
    {
        ShowSelection();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelector::GoForward
//
////////////////////////////////////////////////////////////////////////////////

void BlockSelector::GoForward()
{
    if (IsReady() && m_history.GoForward())
    {
        ShowSelection();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelector::ShowSelection
//
//  The history's current selection drawn again. An item forgotten since
//  is found from the block.
//
////////////////////////////////////////////////////////////////////////////////

void BlockSelector::ShowSelection()
{
    BlockSelection  selection = m_history.GetCurrent();



    if (m_contents->GetTree().IsItem (selection.item))
    {
        m_contents->SelectItem (selection.item);
    }
    else
    {
        selection.item = m_contents->SelectForBlock (selection.block);
    }

    Select (selection, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelector::HasCard
//
////////////////////////////////////////////////////////////////////////////////

bool BlockSelector::HasCard() const
{
    return m_contents != nullptr && m_contents->GetTree().HasCard();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelector::GetCurrentVolume
//
//  The current row's volume, or the current block's.
//
////////////////////////////////////////////////////////////////////////////////

int BlockSelector::GetCurrentVolume() const
{
    int  item = GetCurrentItem();



    if (m_contents != nullptr && m_contents->GetTree().IsItem (item) && m_contents->GetTree().GetItem (item).volume >= 0)
    {
        return m_contents->GetTree().GetItem (item).volume;
    }

    return m_model != nullptr && m_model->IsOpen() ? m_model->FindVolume (m_model->GetBlock()) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelector::IsAtLevel
//
//  The card's row is the Card level, a volume's row the Volume level, and
//  any other row the Block level.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockSelector::IsAtLevel (BlockLevel level) const
{
    int                       item = GetCurrentItem();
    BlockContentsItem::Kind   kind = BlockContentsItem::Kind::Part;
    BlockLevel                at   = BlockLevel::Block;



    if (m_contents != nullptr && m_contents->GetTree().IsItem (item))
    {
        kind = m_contents->GetTree().GetItem (item).kind;
    }

    if (kind == BlockContentsItem::Kind::Card)
    {
        at = BlockLevel::Card;
    }
    else if (kind == BlockContentsItem::Kind::Volume)
    {
        at = BlockLevel::Volume;
    }

    return at == level;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelector::ShowLevel
//
//  The View menu's levels: the card's row, the current volume's row, or
//  the current block's row.
//
////////////////////////////////////////////////////////////////////////////////

void BlockSelector::ShowLevel (BlockLevel level)
{
    const BlockContentsTree  & tree   = m_contents->GetTree();
    int                        volume = GetCurrentVolume();



    if (level == BlockLevel::Block)
    {
        SelectBlock (m_model->GetBlock());
        return;
    }

    for (size_t item = 0; item < tree.GetItemCount(); item++)
    {
        const BlockContentsItem  & it = tree.GetItem ((int) item);

        if ((level == BlockLevel::Card && it.kind == BlockContentsItem::Kind::Card) || (level == BlockLevel::Volume && it.kind == BlockContentsItem::Kind::Volume && it.volume == volume))
        {
            SelectItem ((int) item);
            return;
        }
    }
}
