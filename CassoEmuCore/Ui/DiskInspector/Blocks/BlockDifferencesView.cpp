#include "Pch.h"

#include "Core/UnicodeSymbols.h"
#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Ui/DiskInspector/Blocks/BlockDifferencesView.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::BlockDifferencesView
//
////////////////////////////////////////////////////////////////////////////////

BlockDifferencesView::BlockDifferencesView (InspectorViewContext & context, BlockInspectorModel & model) :
    InspectorTableView (context),
    m_model            (model)
{
    SetColumns    (BlockDifferenceText::GetColumns (m_names));
    SetOnSelect   ([this] (const TableRow & row) { Choose (row.finding, true); });
    SetOnActivate ([this] (const TableRow & row) { Toggle (row.finding); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::Refresh
//
//  A kind that is no longer listed is dropped from the filter, so it isn't
//  hidden if it is listed again. Every row is open when the list is first
//  built; after that, the rows the user closed and the selected row stay as
//  they were, found again by their keys.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDifferencesView::Refresh()
{
    std::set<VolumeDifferenceKind>  hidden;
    std::wstring                    selected = m_selected >= 0 && (size_t) m_selected < m_items.size() ? m_items[(size_t) m_selected].key : std::wstring();
    SideNames                       names    = BlockHeaderText::GetSideNames (m_model);



    if (names.a != m_names.a || names.b != m_names.b)
    {
        m_names = names;
        SetColumns (BlockDifferenceText::GetColumns (m_names));
    }

    m_kinds = BlockDifferenceText::CountKinds (m_model.GetVolumeDifferences());

    for (const auto & [kind, count] : m_kinds)
    {
        if (m_hidden.contains (kind))
        {
            hidden.insert (kind);
        }
    }

    //  A new comparison starts with every row open.
    m_collapsed = m_model.IsComparing() ? BlockDifferenceText::GetCollapsedKeys (m_collapsed, m_items) : std::set<std::wstring>();

    m_hidden   = std::move (hidden);
    m_items    = BlockDifferenceText::BuildItems (m_model.GetVolumeDifferences(), m_hidden, m_names);
    m_steps    = BlockDifferenceText::GetSteps (m_items);
    m_selected = BlockDifferenceText::FindKey (m_items, selected);

    BlockDifferenceText::ExpandAllBut (m_collapsed, m_items);

    ShowRows();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::ShowRows
//
//  The items under open items, each name indented by its depth after an
//  arrow, as Contents draws them. Each row's `finding` is its item.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDifferencesView::ShowRows()
{
    vector<TableRow>  rows;
    vector<bool>      isShown (m_items.size(), false);
    int               selected = m_selected;



    m_rows.clear();

    for (size_t i = 0; i < m_items.size(); i++)
    {
        const BlockDifferenceItem  & item = m_items[i];
        TableRow                     row;

        isShown[i] = item.parent < 0 || (isShown[(size_t) item.parent] && m_items[(size_t) item.parent].isExpanded);

        if (!isShown[i])
        {
            continue;
        }

        row.cells    = item.cells;
        row.finding  = (int) i;
        row.cells[BlockDifferenceText::kName] = std::wstring ((size_t) item.depth * kIndentSpaces, L' ')
                                              + (item.children.empty() ? std::wstring (L" ") : std::wstring (item.isExpanded ? s_kpszSmallTriangleDown : s_kpszSmallTriangleRight))
                                              + L" " + item.cells[BlockDifferenceText::kName];

        m_rows.push_back ((int) i);
        rows.push_back (std::move (row));
    }

    m_isChoosing = true;
    SetRows (std::move (rows));
    SelectRowWhere ([selected] (const TableRow & row) { return row.finding == selected; });
    FitColumnsToContent();
    m_isChoosing = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::Choose
//
//  An item selected; with `isCalled`, the pair function is called with it.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDifferencesView::Choose (int item, bool isCalled)
{
    if (m_isChoosing || item < 0 || (size_t) item >= m_items.size())
    {
        return;
    }

    m_selected = item;

    if (isCalled && m_onPair)
    {
        m_onPair (m_items[(size_t) item]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::Reveal
//
//  The items above an item opened, and its row selected and in view.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDifferencesView::Reveal (int item)
{
    for (int at = m_items[(size_t) item].parent; at >= 0; at = m_items[(size_t) at].parent)
    {
        m_items[(size_t) at].isExpanded = true;
    }

    m_selected = item;
    ShowRows();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::SelectFirst
//
////////////////////////////////////////////////////////////////////////////////

void BlockDifferencesView::SelectFirst()
{
    if (m_items.empty())
    {
        return;
    }

    Reveal (0);
    Choose (0, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::Step
//
//  From the selected item to the next or the previous step in list order;
//  with none selected, to the first or the last.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDifferencesView::Step (bool isForward)
{
    int  target = -1;



    for (int step : m_steps)
    {
        if (isForward && step > m_selected && target < 0)
        {
            target = step;
        }
        else if (!isForward && (m_selected < 0 || step < m_selected))
        {
            target = step;
        }
    }

    if (target < 0)
    {
        return;
    }

    Reveal (target);
    Choose (target, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::FormatPosition
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockDifferencesView::FormatPosition() const
{
    auto  found = std::find (m_steps.begin(), m_steps.end(), m_selected);



    return BlockDifferenceText::FormatPosition (found == m_steps.end() ? -1 : (int) (found - m_steps.begin()), m_steps.size());
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::Toggle
//
////////////////////////////////////////////////////////////////////////////////

void BlockDifferencesView::Toggle (int item)
{
    if (item < 0 || (size_t) item >= m_items.size() || m_items[(size_t) item].children.empty())
    {
        return;
    }

    m_items[(size_t) item].isExpanded = !m_items[(size_t) item].isExpanded;
    ShowRows();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::OnArrowKey
//
//  Right opens the selected item, or selects its first child; Left closes
//  it, or selects its parent.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockDifferencesView::OnArrowKey (const DxuiKeyEvent & ev)
{
    const BlockDifferenceItem  * it = m_selected >= 0 && (size_t) m_selected < m_items.size() ? &m_items[(size_t) m_selected] : nullptr;



    if (ev.kind != DxuiKeyEventKind::Down || ev.alt || ev.ctrl || it == nullptr || (ev.vk != VK_LEFT && ev.vk != VK_RIGHT))
    {
        return false;
    }

    if (ev.vk == VK_RIGHT && !it->isExpanded && !it->children.empty())
    {
        Toggle (m_selected);
    }
    else if (ev.vk == VK_RIGHT && it->isExpanded && !it->children.empty())
    {
        int  child = it->children[0];

        Reveal (child);
        Choose (child, true);
    }
    else if (ev.vk == VK_LEFT && it->isExpanded)
    {
        Toggle (m_selected);
    }
    else if (ev.vk == VK_LEFT && it->parent >= 0)
    {
        int  parent = it->parent;

        Reveal (parent);
        Choose (parent, true);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::OnKey
//
////////////////////////////////////////////////////////////////////////////////

bool BlockDifferencesView::OnKey (const DxuiKeyEvent & ev)
{
    return OnArrowKey (ev) || InspectorTableView::OnKey (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::OnPress
//
//  A press on a row's arrow opens or closes the row. The arrow is after
//  the row's indent at the start of its name.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockDifferencesView::OnPress (const DxuiMouseEvent & ev)
{
    const DxuiListView  & list   = GetList();
    RECT                  bounds = list.GetBounds();
    RECT                  cell   = {};
    int                   row    = -1;
    int                   item   = -1;
    float                 font   = 0.0f;
    float                 indent = 0.0f;
    float                 arrow  = 0.0f;
    float                 h      = 0.0f;
    float                 x      = 0.0f;
    std::wstring          lead;



    if (ev.kind != DxuiMouseEventKind::Down || ev.button != DxuiMouseButton::Left || m_text == nullptr || PtInRect (&bounds, ev.positionDip) == FALSE)
    {
        return false;
    }

    row = list.HitTestRow (ev.positionDip.x - bounds.left, ev.positionDip.y - bounds.top);

    if (row < 0 || (size_t) row >= m_rows.size() || !list.GetCellTextRectPx (row, BlockDifferenceText::kName, cell))
    {
        return false;
    }

    item = m_rows[(size_t) row];

    if (m_items[(size_t) item].children.empty())
    {
        return false;
    }

    font = list.GetFontDip() * (float) list.GetDpi() / (float) USER_DEFAULT_SCREEN_DPI;
    lead = std::wstring ((size_t) m_items[(size_t) item].depth * kIndentSpaces, L' ');

    m_text->MeasureString (lead.c_str(), font, DxuiTheme::GetUiFace(), indent, h);
    m_text->MeasureString ((std::wstring (s_kpszSmallTriangleRight) + L"  ").c_str(), font, DxuiTheme::GetUiFace(), arrow, h);

    x = (float) (ev.positionDip.x - bounds.left - cell.left);

    if (x < indent || x > indent + arrow)
    {
        return false;
    }

    Toggle (item);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::OnMouse
//
//  A click on a kind turns it off or on; a click on Dates or Location turns
//  the option off or on. The panel passes every event to each child, so an
//  event outside the view is left for the other controls.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockDifferencesView::OnMouse (const DxuiMouseEvent & ev)
{
    bool  isHandled = false;
    int   id        = 0;
    RECT  bounds    = GetBounds();



    if (ev.kind != DxuiMouseEventKind::Up && ev.kind != DxuiMouseEventKind::Leave && !PtInRect (&bounds, ev.positionDip))
    {
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left)
    {
        if (m_pills.TryHitFilter (ev.positionDip, id) && id >= 0 && id < (int) m_kinds.size())
        {
            if (!m_hidden.erase (m_kinds[(size_t) id].first))
            {
                m_hidden.insert (m_kinds[(size_t) id].first);
            }

            isHandled = true;
            Refresh();
        }
        else if (m_pills.TryHitOption (ev.positionDip, id) && (id == kDatesOption || id == kLocationOption))
        {
            if (id == kDatesOption)
            {
                m_model.SetIgnoringDates (!m_model.IsIgnoringDates());
            }
            else
            {
                m_model.SetComparingLocation (!m_model.IsComparingLocation());
            }

            isHandled = true;
            Refresh();

            if (m_onOptionsChanged)
            {
                m_onOptionsChanged();
            }
        }
        else
        {
            isHandled = OnPress (ev);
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
    m_text = &text;

    FlowPills (text);

    m_pills.Paint (painter, text, theme, m_scaler, top, L"The images are identical");
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::FlowPills
//
//  A pill for each kind, its id the kind's index, then the Dates and
//  Location options. When the rows take a different height, the list is
//  laid out again below them.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDifferencesView::FlowPills (IDxuiTextRenderer & text)
{
    vector<InspectorPillRows::Pill>  filters;
    int                              height = 0;



    for (size_t i = 0; i < m_kinds.size(); i++)
    {
        filters.push_back ({ (int) i, BlockDifferenceText::FormatPill (m_kinds[i].first, m_kinds[i].second, m_names), !m_hidden.contains (m_kinds[i].first) });
    }

    m_pills.SetFilterLabel (L"Differences:");
    m_pills.SetOneLine     (true);
    m_pills.SetPills       (std::move (filters), { { kDatesOption, L"Dates", !m_model.IsIgnoringDates() }, { kLocationOption, L"Location", m_model.IsComparingLocation() } });
    height = m_pills.Flow (text, m_boundsDip, m_scaler);

    if (height != m_topHeightPx)
    {
        m_topHeightPx = height;
        InspectorTableView::Layout (m_boundsDip, m_scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView::Paint
//
//  A border in the theme's border color around the list.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDifferencesView::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT  list = m_list.GetBounds();



    InspectorTableView::Paint (painter, text, theme);

    if (IsRectEmpty (&list))
    {
        return;
    }

    painter.OutlineRect ((float) list.left, (float) list.top, (float) (list.right - list.left), (float) (list.bottom - list.top), std::max (1.0f, m_scaler.ToPxf (1.0f)), theme.Border());
}
