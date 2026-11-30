#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Ui/DiskInspector/Blocks/BlockContentsTree.h"
#include "Ui/DiskInspector/Blocks/BlockIssuesView.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockIssuesView::BlockIssuesView
//
////////////////////////////////////////////////////////////////////////////////

BlockIssuesView::BlockIssuesView (InspectorViewContext & context, BlockInspectorModel & model) :
    InspectorTableView (context),
    m_model            (model)
{
    SetColumns   ({ L"Volume", L"Finding", L"Blocks" });
    SetEmptyText (L"No problems found");
    SetOnSelect  ([this] (const TableRow & row)
    {
        if (m_onIssue && row.finding >= 0 && (size_t) row.finding < m_issues.size())
        {
            m_onIssue (m_issues[(size_t) row.finding].blocks);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockIssuesView::BuildIssues
//
//  A kind of damage is one finding, however many blocks it is in.
//
////////////////////////////////////////////////////////////////////////////////

vector<BlockIssue> BlockIssuesView::BuildIssues (const BlockInspectorModel & model)
{
    vector<BlockIssue>                      issues;
    std::map<SectorRole, vector<uint32_t>>  damage;
    uint32_t                                first  = 0;



    if (!model.IsOpen())
    {
        return issues;
    }

    for (int volume = 0; volume < model.GetVolumeCount(); volume++)
    {
        const BlockMap  & map = model.GetVolumeMap (volume);

        first = model.GetVolumeFirst (volume);
        damage.clear();

        for (uint32_t block = 0; block < map.GetBlockCount(); block++)
        {
            SectorRole  role = map.blocks[block].role;

            if (role == SectorRole::AllocatedUnowned || role == SectorRole::OwnedMarkedFree || role == SectorRole::CrossLinked)
            {
                damage[role].push_back (first + block);
            }
        }

        for (const auto & [role, blocks] : damage)
        {
            issues.push_back ({ volume, BlockMap::FormatRoleFinding (role, blocks.size(), model.IsSectorVolume (volume)), blocks });
        }

        for (const BlockCount & count : map.counts)
        {
            issues.push_back ({ volume, count.finding, { first + count.keyBlock } });
        }
    }

    return issues;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockIssuesView::Refresh
//
////////////////////////////////////////////////////////////////////////////////

void BlockIssuesView::Refresh()
{
    vector<TableRow>  rows;
    std::wstring      name;



    if (!m_model.IsOpen() || m_model.GetMapGeneration() == m_generation)
    {
        return;
    }

    m_generation = m_model.GetMapGeneration();
    m_issues     = BuildIssues (m_model);

    for (size_t i = 0; i < m_issues.size(); i++)
    {
        TableRow  row;

        name = m_model.GetVolumeMap (m_issues[i].volume).volumeName;

        row.cells   = { name.empty() ? std::wstring (L"Untitled") : name, m_issues[i].text, BlockContentsTree::DescribeBlocks (m_issues[i].blocks) };
        row.finding = (int) i;

        rows.push_back (std::move (row));
    }

    SetRows (std::move (rows));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockIssuesView::SetRepair
//
//  The row over the findings with Repair... is there only while Repair is
//  available, so the list is laid out again when that changes.
//
////////////////////////////////////////////////////////////////////////////////

void BlockIssuesView::SetRepair (bool canRepair, ActionFn onRepair)
{
    bool  isChanged = canRepair != m_canRepair;



    m_canRepair = canRepair;
    m_onRepair  = std::move (onRepair);

    if (isChanged && m_scaler.GetDpi() != 0)
    {
        Layout (m_boundsDip, m_scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockIssuesView::GetTopHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int BlockIssuesView::GetTopHeightPx() const
{
    return m_canRepair ? m_scaler.ToPx (kRepairRowDip) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockIssuesView::PaintTop
//
//  Repair... as a link at the row's left end.
//
////////////////////////////////////////////////////////////////////////////////

void BlockIssuesView::PaintTop (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const RECT & top)
{
    HRESULT  hr = S_OK;



    (void) painter;

    m_repairRect = { top.left, top.top, std::min ((int) top.right, (int) top.left + m_scaler.ToPx (kRepairDip)), top.bottom };

    if (!m_canRepair)
    {
        m_repairRect = {};
        return;
    }

    hr = text.DrawString (L"Repair...", (float) m_repairRect.left, (float) m_repairRect.top, (float) (m_repairRect.right - m_repairRect.left),
                          (float) (m_repairRect.bottom - m_repairRect.top), theme.Accent(), m_scaler.ToPxf (kFontDip), DxuiTheme::GetUiFace(),
                          DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockIssuesView::OnMouse
//
//  The panel passes every event to each child, so an event outside the
//  view is left for the other controls.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockIssuesView::OnMouse (const DxuiMouseEvent & ev)
{
    RECT  bounds = GetBounds();



    if (ev.kind != DxuiMouseEventKind::Up && ev.kind != DxuiMouseEventKind::Leave && !PtInRect (&bounds, ev.positionDip))
    {
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left && m_canRepair && PtInRect (&m_repairRect, ev.positionDip))
    {
        if (m_onRepair)
        {
            m_onRepair();
        }

        return true;
    }

    return InspectorTableView::OnMouse (ev);
}
