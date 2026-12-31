#include "Pch.h"

#include "Ui/DiskInspector/InspectorTableView.h"
#include "Devices/Disk/Inspector/InspectorClipboard.h"





static constexpr float  s_kEmptyPadDip = 8.0f;
static constexpr std::wstring_view  s_kHeadingIndent = L"    ";
static constexpr std::wstring_view  s_kRowIndent     = L"      ";
static constexpr LPCWSTR            s_kpszEmpty      = L"(Empty)";





////////////////////////////////////////////////////////////////////////////////
//
//  IsGroupRow
//
//  A heading in view: its value is empty and its title has the heading's indent.
//
////////////////////////////////////////////////////////////////////////////////

static bool IsGroupRow (const TableRow & row)
{
    return row.cells.size() > 1 && row.cells[1].empty() && row.cells[0].starts_with (s_kHeadingIndent) && !row.cells[0].starts_with (s_kRowIndent);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::InspectorTableView
//
//  A selection made by code (SelectRowWhere) does not call the select
//  function, so following the window's selection never loops back to it.
//
////////////////////////////////////////////////////////////////////////////////

InspectorTableView::InspectorTableView (InspectorViewContext & context) :
    InspectorView (context)
{
    m_list.SetParent (this);
    m_list.SetShowHeader (true);
    m_list.SetPreciseAutoFit (true);
    m_list.SetAlwaysShowSelection (true);
    m_list.SetHorizontalScrollEnabled (true);
    m_list.SetOnSelectionChanged ([this] (int row)
    {
        if (m_isGrouped && !m_isSelecting && row >= 0 && row < static_cast<int> (m_rows.size()) && IsGroupRow (m_rows[row]))
        {
            m_toggle = m_rows[row].cells[0].substr (s_kHeadingIndent.size());
        }
        else if (!m_isSelecting && m_select && row >= 0 && row < static_cast<int> (m_rows.size()))
        {
            m_select (GetRowToSelect (row));
        }
    });
    m_list.SetOnHeaderFilter ([this] (int column, RECT chevron)
    {
        RECT  bounds = m_list.GetBounds();

        ShowFilterMenu (column, RECT { bounds.left + chevron.left, bounds.top + chevron.top, bounds.left + chevron.right, bounds.top + chevron.bottom });
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::SetOnActivate
//
//  A double-click or Enter on a row, even one already selected.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTableView::SetOnActivate (SelectFn activate)
{
    m_list.SetActivateOnDoubleClick (true);
    m_list.SetOnActivateRow ([this, activate = std::move (activate)] (int row)
    {
        if (activate && row >= 0 && row < static_cast<int> (m_rows.size()) && !(m_isGrouped && IsGroupRow (m_rows[row])))
        {
            activate (m_rows[row]);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::SetColumns
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTableView::SetColumns (const vector<std::wstring> & titles, int trailingDip)
{
    vector<DxuiListView::Column>  columns;



    if (titles.size() != m_titles.size())
    {
        m_filters.clear();
    }

    m_titles = titles;

    for (const std::wstring & title : titles)
    {
        DxuiListView::Column  column;

        column.title    = title;
        column.elide    = DxuiElide::Tail;
        column.widthDip = (m_isSeverityDrawn && static_cast<int> (columns.size()) == m_iconColumn) ? kSeverityColumnDip : 0;
        columns.push_back (column);
    }

    if (trailingDip > 0 && columns.size() > 1)
    {
        columns.back().widthDip            = trailingDip;
        columns[columns.size() - 2].stretch = true;
    }
    else
    {
        columns.back().stretch = true;
    }

    m_list.SetColumns (std::move (columns));
    m_list.ResetAutoFit();
    UpdateFilterMarks();
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::SetColumns
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTableView::SetColumns (const vector<std::wstring> & titles, const vector<int> & widthsDip, size_t stretch)
{
    vector<DxuiListView::Column>  columns;



    if (titles.size() != m_titles.size())
    {
        m_filters.clear();
    }

    m_titles = titles;

    for (size_t c = 0; c < titles.size(); c++)
    {
        DxuiListView::Column  column;

        column.title    = titles[c];
        column.elide    = (c == stretch) ? DxuiElide::None : DxuiElide::Tail;
        column.widthDip = (c < widthsDip.size()) ? widthsDip[c] : 0;
        column.stretch  = c == stretch;
        columns.push_back (column);
    }

    m_list.SetColumns (std::move (columns));
    m_list.ResetAutoFit();
    UpdateFilterMarks();
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::SetRows
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTableView::SetRows (vector<TableRow> rows)
{
    m_allRows = std::move (rows);
    ShowRows();
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::FitColumnsToContent
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTableView::FitColumnsToContent()
{
    for (size_t column = 0; column + 1 < m_titles.size(); column++)
    {
        m_list.AutoFitColumnToContent (column);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::ShowRows
//
//  The rows in view: all of them, or with groups, each group's heading with
//  a chevron and, unless it is collapsed, its rows indented.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTableView::ShowRows()
{
    vector<vector<DxuiListView::Cell>>  cells;
    bool                                isOpen = true;



    m_rows.clear();
    m_sourceIndex.clear();
    UpdateFilterMarks();

    for (size_t i = 0; i < m_allRows.size(); i++)
    {
        const TableRow  & row = m_allRows[i];

        if (!m_isGrouped)
        {
            if (IsShownByFilters (row))
            {
                m_rows.push_back (row);
                m_sourceIndex.push_back (i);
            }
        }
        else if (row.cells.size() > 1 && !row.cells[0].empty() && row.cells[1].empty())
        {
            isOpen = !m_collapsed.contains (row.cells[0]);
            m_rows.push_back (row);
            m_rows.back().cells[0] = std::wstring (s_kHeadingIndent) + row.cells[0];
            m_sourceIndex.push_back (i);
        }
        else if (isOpen)
        {
            m_rows.push_back (row);
            m_rows.back().cells[0] = std::wstring (s_kRowIndent) + row.cells[0];
            m_sourceIndex.push_back (i);
        }
    }

    for (const TableRow & row : m_rows)
    {
        vector<DxuiListView::Cell>  line;

        for (const std::wstring & text : row.cells)
        {
            DxuiListView::Cell  cell;

            cell.text     = (static_cast<int> (line.size()) == m_iconColumn) ? std::wstring() : text;
            cell.isStrong  = m_isGrouped && IsGroupRow (row);
            cell.isHeading = cell.isStrong && &text == &row.cells[0];
            cell.isOpen    = cell.isHeading && !m_collapsed.contains (row.cells[0].substr (s_kHeadingIndent.size()));

            if (line.empty())
            {
                cell.treeDepth = row.treeDepth;
                cell.twisty    = !row.isExpandable ? DxuiListView::Cell::Twisty::None
                               : row.isExpanded    ? DxuiListView::Cell::Twisty::Expanded
                                                   : DxuiListView::Cell::Twisty::Collapsed;
            }

            //  While comparing, values that differ between the images are in
            //  the difference color.
            cell.argb = (row.isDifferent && !line.empty()) ? (m_context.palette.colors.difference | 0xFF000000u) : 0;

            //  A value the analysis found wrong is in the error color.
            cell.argb = (line.size() < 32 && (row.badCells & (1u << line.size())) != 0) ? (m_context.palette.GetStateColor (SectorState::BadAddress) | 0xFF000000u) : cell.argb;

            //  A path is cut from its start, so the file's name at its end
            //  is visible.
            cell.elide = (text.size() > 2 && (text[1] == L':' || text.starts_with (L"\\\\"))) ? DxuiElide::PathHead : DxuiElide::None;
            line.push_back (cell);
        }

        cells.push_back (std::move (line));
    }

    m_list.SetRows (std::move (cells));
    m_list.UpdateAutoFitFromRows();
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::ApplyToggle
//
//  Collapses or expands the group whose heading was clicked, once the list is
//  done with the click.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTableView::ApplyToggle()
{
    if (!m_toggle.empty())
    {
        if (!m_collapsed.erase (m_toggle))
        {
            m_collapsed.insert (m_toggle);
        }

        m_toggle.clear();

        m_isSelecting = true;
        m_list.SetSelectedRow (-1);
        m_isSelecting = false;

        ShowRows();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::SetOnSort
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTableView::SetOnSort (SortFn sort)
{
    m_list.SetOnSortColumn (std::move (sort));
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::SelectRowWhere
//
//  Selects and scrolls to the first row that matches, or clears the
//  selection when none does.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTableView::SelectRowWhere (const std::function<bool (const TableRow & row)> & isMatch)
{
    int  found = -1;
    int  i     = 0;



    for (i = 0; i < static_cast<int> (m_rows.size()) && found < 0; i++)
    {
        found = isMatch (m_rows[i]) ? i : -1;
    }

    if (found != m_list.GetSelectedRow())
    {
        m_isSelecting = true;
        m_list.SetSelectedRow (found);
        m_isSelecting = false;

        if (found >= 0)
        {
            m_list.EnsureVisible (found);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::Layout
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTableView::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    RECT  list = boundsDip;



    InspectorView::Layout (boundsDip, scaler);

    list.top = std::min (list.bottom, list.top + GetTopHeightPx());
    m_list.Layout (list, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::Paint
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTableView::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT  top = m_boundsDip;



    top.bottom = top.top + GetTopHeightPx();

    if (top.bottom > top.top)
    {
        PaintTop (painter, text, theme, top);
    }

    m_list.SetTheme (&theme);
    m_list.Paint (painter, text, theme);

    for (int row = m_list.GetTopRow(); m_isSeverityDrawn && row < static_cast<int> (m_rows.size()); row++)
    {
        RECT  rect = GetBadgeRect (row, static_cast<size_t> (m_iconColumn));

        if (rect.right > rect.left && m_rows[static_cast<size_t> (row)].severity >= 0)
        {
            DxuiSeverityBadge::Draw (painter, static_cast<DxuiSeverity> (m_rows[static_cast<size_t> (row)].severity), static_cast<float> (rect.left), static_cast<float> (rect.top),
                                     static_cast<float> (rect.right - rect.left), theme, m_context.palette.colors.sectorBad);
        }
    }

    //  An empty list has its line where its first row would be.
    if (m_rows.empty() && !m_emptyText.empty())
    {
        RECT   list = m_list.GetBounds();
        float  pad  = m_scaler.ToPxf (s_kEmptyPadDip);
        float  top  = static_cast<float> (list.top + m_list.GetHeaderHeightPx()) + pad;

        text.DrawString (m_emptyText.c_str(), static_cast<float> (list.left) + pad, top, static_cast<float> (list.right - list.left) - 2 * pad,
                         static_cast<float> (list.bottom) - top, theme.ForegroundMuted(), m_scaler.ToPxf (kTextDip), DxuiTheme::kBodyFace,
                         DxuiTextHAlign::Left, DxuiTextVAlign::Top, DxuiFontWeight::Normal, true);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool InspectorTableView::OnMouse (const DxuiMouseEvent & ev)
{
    bool  isHandled = m_list.AsControl().OnMouse (ev);



    if (ev.kind == DxuiMouseEventKind::Up)
    {
        ApplyToggle();
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::SetOnContextMenu
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTableView::SetOnContextMenu (MenuFn fn)
{
    m_list.SetOnContextMenu ([fn] (int) { return fn(); });

    InspectorView::SetOnContextMenu (std::move (fn));
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::TryGetContextMenu
//
//  The list's menu, or the view's over its caption and header.
//
////////////////////////////////////////////////////////////////////////////////

bool InspectorTableView::TryGetContextMenu (const DxuiContextMenuRequest & request, std::vector<DxuiPopupMenuItem> & outItems, POINT & outAt)
{
    return m_list.AsControl().TryGetContextMenu (request, outItems, outAt) || InspectorView::TryGetContextMenu (request, outItems, outAt);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::GetCursorForPoint
//
//  The list is a member, not a child, so the window's walk over its
//  children doesn't include it.
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR InspectorTableView::GetCursorForPoint (POINT clientPx) const
{
    return static_cast<const IDxuiControl &> (m_list).GetCursorForPoint (clientPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::GetTooltip
//
//  A cell its column cut short, in full.
//
////////////////////////////////////////////////////////////////////////////////

bool InspectorTableView::GetTooltip (POINT pointPx, std::wstring & outText, RECT & outAnchorPx) const
{
    RECT  list  = m_list.GetBounds();
    bool  isCut = m_list.GetClippedCellText (pointPx.x - list.left, pointPx.y - list.top, outText);



    if (isCut)
    {
        outAnchorPx = { pointPx.x, pointPx.y, pointPx.x + 1, pointPx.y + 1 };
    }

    return isCut;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::OnKey
//
////////////////////////////////////////////////////////////////////////////////

bool InspectorTableView::OnKey (const DxuiKeyEvent & ev)
{
    bool  isHandled = m_list.OnKey (ev);



    ApplyToggle();

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::GetTopHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int InspectorTableView::GetTopHeightPx() const
{
    return m_caption.empty() ? 0 : m_scaler.ToPx (kCaptionDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::GetBadgeRect
//
//  Centered in the row's whole cell, not the text's part of it, which starts
//  past the column's padding.
//
////////////////////////////////////////////////////////////////////////////////

RECT InspectorTableView::GetBadgeRect (int row, size_t column) const
{
    RECT  cell   = {};
    RECT  list   = m_list.GetBounds();
    int   sizePx = m_scaler.ToPx (kSeverityIconDip);
    int   left   = 0;
    int   top    = 0;



    if (row < 0 || row >= static_cast<int> (m_rows.size()) || !m_list.GetCellRectPx (row, static_cast<int> (column), cell))
    {
        return RECT {};
    }

    left = list.left + (cell.left + cell.right - sizePx) / 2;
    top  = list.top + (cell.top + cell.bottom - sizePx) / 2;

    if (top < list.top + m_list.GetHeaderHeightPx() || top + sizePx > list.bottom)
    {
        return RECT {};
    }

    return RECT { left, top, left + sizePx, top + sizePx };
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::PaintTop
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTableView::PaintTop (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const RECT & top)
{
    (void) painter;

    text.DrawString (m_caption.c_str(), static_cast<float> (top.left), static_cast<float> (top.top), static_cast<float> (top.right - top.left),
                     static_cast<float> (top.bottom - top.top), theme.ForegroundMuted(), m_scaler.ToPxf (kSmallDip), DxuiTheme::kBodyFace,
                     DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::GetSelectedText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorTableView::GetSelectedText() const
{
    int                            row  = m_list.GetSelectedRow();
    vector<vector<std::wstring>>   rows;



    if (row >= 0 && row < static_cast<int> (m_rows.size()))
    {
        rows.push_back (m_rows[row].cells);
    }

    return rows.empty() ? std::wstring() : InspectorClipboard::FormatTable (m_titles, rows);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::IsFilterable
//
////////////////////////////////////////////////////////////////////////////////

bool InspectorTableView::IsFilterable (size_t column) const
{
    //  A severity column's heading is empty, so it goes by "Severity".
    bool  isSeverity = m_isSeverityDrawn && static_cast<int> (column) == m_iconColumn;



    if (m_isGrouped || column >= m_titles.size())
    {
        return false;
    }

    return m_filterTitles.contains (isSeverity ? std::wstring (L"Severity") : m_titles[column]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::IsShownByFilters
//
//  A row is shown when, in every filtered column, its value is one of the
//  checked ones.
//
////////////////////////////////////////////////////////////////////////////////

bool InspectorTableView::IsShownByFilters (const TableRow & row) const
{
    for (const auto & [column, checked] : m_filters)
    {
        const std::wstring &  value = column < row.cells.size() ? row.cells[column] : std::wstring();

        if (!checked.empty() && !checked.contains (value))
        {
            return false;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::UpdateFilterMarks
//
//  A chevron on each filterable column's header, drawn as filtered while
//  any of its values is checked.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTableView::UpdateFilterMarks()
{
    for (size_t c = 0; c < m_titles.size(); c++)
    {
        bool  isFiltered = m_filters.contains (c) && !m_filters.at (c).empty();

        m_list.SetColumnFilter (c, IsFilterable (c), isFiltered);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView::ShowFilterMenu
//
//  The column's values, in logical order, each checked while the list shows
//  only rows that have it. A check filters the list at once and leaves the
//  menu open, as Casso Explorer's does. Clear filter comes first, so a long
//  list doesn't push it out of view; the menu scrolls past the monitor's
//  height.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTableView::ShowFilterMenu (int column, RECT chevron)
{
    std::vector<DxuiPopupMenuItem>  items;
    std::set<std::wstring>          unique;
    vector<std::wstring>            values;
    DxuiHwndSource                * host   = DxuiHwndSource::FromHwnd (m_context.hwnd);
    size_t                          c      = static_cast<size_t> (column);
    HWND                            hwnd   = m_context.hwnd;



    if (column < 0 || !IsFilterable (c) || host == nullptr)
    {
        return;
    }

    for (const TableRow & row : m_allRows)
    {
        unique.insert (c < row.cells.size() ? row.cells[c] : std::wstring());
    }

    values.assign (unique.begin(), unique.end());
    std::sort (values.begin(), values.end(), [] (const std::wstring & a, const std::wstring & b) { return StrCmpLogicalW (a.c_str(), b.c_str()) < 0; });

    if (m_filters.contains (c) && !m_filters.at (c).empty())
    {
        std::shared_ptr<DxuiCommand>  clear = std::make_shared<DxuiCommand>();

        clear->label    = L"&Clear filter";
        clear->dispatch = [this, c, hwnd]()
        {
            m_filters.erase (c);
            ShowRows();
            InvalidateRect (hwnd, nullptr, FALSE);
        };

        items.push_back (DxuiPopupMenuItem::ForCommand (clear));
        items.push_back (DxuiPopupMenuItem::ForSeparator());
    }

    for (const std::wstring & value : values)
    {
        std::shared_ptr<DxuiCommand>  command = std::make_shared<DxuiCommand>();
        std::wstring                  label   = value.empty() ? std::wstring (s_kpszEmpty) : value;

        //  An ampersand in a value is text, not a mnemonic.
        for (size_t at = label.find (L'&'); at != std::wstring::npos; at = label.find (L'&', at + 2))
        {
            label.insert (at, 1, L'&');
        }

        command->label         = label;
        command->keepsMenuOpen = true;
        command->checkBox      = true;
        command->isChecked     = [this, c, value]() { return m_filters.contains (c) && m_filters.at (c).contains (value); };
        command->dispatch      = [this, c, value, hwnd]()
        {
            std::set<std::wstring>  & checked = m_filters[c];

            if (!checked.erase (value))
            {
                checked.insert (value);
            }

            if (checked.empty())
            {
                m_filters.erase (c);
            }

            ShowRows();
            InvalidateRect (hwnd, nullptr, FALSE);
        };

        items.push_back (DxuiPopupMenuItem::ForCommand (command));
    }

    m_list.SetOpenFilterColumn (column);
    DxuiContextMenu::ShowUnder (*host, chevron, std::move (items), [this, hwnd] (bool)
    {
        m_list.SetOpenFilterColumn (-1);
        InvalidateRect (hwnd, nullptr, FALSE);
    });
}
