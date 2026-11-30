#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Ui/DiskInspector/Blocks/BlockDifferencesView.h"





static constexpr int      s_kDatesOption = 0;
static constexpr LPCWSTR  s_kpszDates    = L"Dates";





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::BlockDifferencesView
//
////////////////////////////////////////////////////////////////////////////////

BlockDifferencesView::BlockDifferencesView (InspectorViewContext & context, BlockInspectorModel & model) :
    InspectorTableView (context),
    m_model            (model)
{
    SetColumns (BlockDifferenceText::GetColumns());
    SetOnSort  ([this] (int column) { OnSort (column); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::Refresh
//
//  A kind that is no longer listed is dropped from the filter, so it isn't
//  hidden if it is listed again.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDifferencesView::Refresh()
{
    std::set<std::wstring>  hidden;



    m_items = BlockDifferenceText::BuildItems (m_model);
    m_kinds = BlockDifferenceText::CountKinds (m_items);

    for (const auto & [kind, count] : m_kinds)
    {
        if (m_hidden.contains (kind))
        {
            hidden.insert (kind);
        }
    }

    m_hidden = std::move (hidden);

    SetRows (BlockDifferenceText::BuildRows (m_items, m_hidden, m_sortColumn, m_isDescending));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::TryGetBlock
//
////////////////////////////////////////////////////////////////////////////////

bool BlockDifferencesView::TryGetBlock (const TableRow & row, uint32_t & outBlock) const
{
    if (row.finding < 0 || row.finding >= (int) m_items.size())
    {
        return false;
    }

    outBlock = m_items[(size_t) row.finding].block;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::SelectBlock
//
////////////////////////////////////////////////////////////////////////////////

void BlockDifferencesView::SelectBlock (uint32_t block)
{
    SelectRowWhere ([this, block] (const TableRow & row)
    {
        uint32_t  at = 0;



        return TryGetBlock (row, at) && at == block;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::OnMouse
//
//  A click on a kind toggles it in the filter; a click on Dates turns the
//  option on or off.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockDifferencesView::OnMouse (const DxuiMouseEvent & ev)
{
    bool          isHandled = false;
    int           id        = 0;
    std::wstring  kind;
    RECT          bounds    = GetBounds();



    //  The panel passes every event to each child, so a press, a wheel turn
    //  or a move outside the list is left for the controls there, such as
    //  the toolbar.
    if (ev.kind != DxuiMouseEventKind::Up && ev.kind != DxuiMouseEventKind::Leave && !PtInRect (&bounds, ev.positionDip))
    {
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left)
    {
        if (m_pills.TryHitFilter (ev.positionDip, id) && id >= 0 && id < (int) m_kinds.size())
        {
            kind = m_kinds[(size_t) id].first;

            if (!m_hidden.erase (kind))
            {
                m_hidden.insert (kind);
            }

            isHandled = true;
            Refresh();
        }
        else if (m_pills.TryHitOption (ev.positionDip, id) && id == s_kDatesOption)
        {
            m_model.SetIgnoringDates (!m_model.IsIgnoringDates());
            isHandled = true;
            Refresh();

            if (m_onIgnoreChanged)
            {
                m_onIgnoreChanged();
            }
        }
    }

    if (!isHandled)
    {
        isHandled = InspectorTableView::OnMouse (ev);
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::GetTopHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int BlockDifferencesView::GetTopHeightPx() const
{
    return (m_topHeightPx > 0) ? m_topHeightPx : m_scaler.ToPx (2 * InspectorPillRows::kRowDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::PaintTop
//
////////////////////////////////////////////////////////////////////////////////

void BlockDifferencesView::PaintTop (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const RECT & top)
{
    FlowPills (text);

    m_pills.Paint (painter, text, theme, m_scaler, top, L"No blocks differ");
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::OnSort
//
//  A second click on the same column reverses it.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDifferencesView::OnSort (int column)
{
    m_isDescending = (column == m_sortColumn) ? !m_isDescending : false;
    m_sortColumn   = column;

    SetSortIndicator (m_sortColumn, m_isDescending);
    Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::FlowPills
//
//  A pill for each kind, its id the kind's index, and the Dates option. When
//  the rows take a different height, the list is laid out again below them.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDifferencesView::FlowPills (IDxuiTextRenderer & text)
{
    vector<InspectorPillRows::Pill>  filters;
    int                              height = 0;



    for (size_t i = 0; i < m_kinds.size(); i++)
    {
        filters.push_back ({ (int) i, BlockDifferenceText::FormatKind (m_kinds[i].first, m_kinds[i].second), !m_hidden.contains (m_kinds[i].first) });
    }

    m_pills.SetPills (std::move (filters), { { s_kDatesOption, s_kpszDates, m_model.IsIgnoringDates() } });
    height = m_pills.Flow (text, m_boundsDip, m_scaler);

    if (height != m_topHeightPx)
    {
        m_topHeightPx = height;
        InspectorTableView::Layout (m_boundsDip, m_scaler);
    }
}
