#include "Pch.h"

#include "CassoExplorer/UltimaItemList.h"
#include "Core/NumberFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCountInput::OnFocusChanged
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCountInput::OnFocusChanged (bool focused)
{
    DxuiTextInput::OnFocusChanged (focused);

    if (m_onFocus)
    {
        m_onFocus (focused);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemList::Init
//
////////////////////////////////////////////////////////////////////////////////

void UltimaItemList::Init (const Host & host)
{
    m_host = host;

    m_list.SetTheme               (host.theme);
    m_list.SetOwnerWindow         (host.hwnd);
    m_list.SetColumns             ({ DxuiListView::Column { L"Item", 0, true }, DxuiListView::Column { L"Count", kCountColumnDip, false, DxuiTextHAlign::Right } });
    m_list.SetShowHeader          (true);
    m_list.SetAlwaysShowSelection (true);
    m_list.SetOutlineFocusedRow   (true);
    m_list.SetActivateOnDoubleClick (true);
    m_list.SetKeyboardColumnNav   (true);
    m_list.SetOnSelectionChanged  ([this] (int) { SyncRow(); });

    m_count.SetTheme        (host.theme);
    m_count.SetHwnd         (host.hwnd);
    m_count.SetTextRenderer (host.text);
    m_count.SetOverText     (true);
    m_count.SetOnChange     ([this] (const std::wstring & text) { ReportCount (text); });
    m_count.SetOnFocus      ([this] (bool isFocused) { OnCountFocus (isFocused); });
    m_count.SetVisible      (false);

    Adopt (m_list);
    Adopt (m_count);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemList::FindRow
//
////////////////////////////////////////////////////////////////////////////////

int UltimaItemList::FindRow (const UltimaField & field) const
{
    auto  found = std::ranges::find_if (m_rows, [&field] (const UltimaItemRow & row) { return row.field->id == field.id && row.field->index == field.index; });



    return found == m_rows.end() ? -1 : (int) (found - m_rows.begin());
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemList::SetRows
//
//  Each heading starts a group of the list.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaItemList::SetRows (std::vector<UltimaItemRow> rows)
{
    std::optional<UltimaField>                    selected = IsItemRow (m_row) ? m_rows[(size_t) m_row].field : std::nullopt;
    std::vector<std::vector<DxuiListView::Cell>>  cells;
    int                                           row      = -1;



    m_rows.clear();
    m_groups.clear();

    for (UltimaItemRow & item : rows)
    {
        DxuiListView::Cell  text  { item.text };
        DxuiListView::Cell  count { NumberFormat::GroupDigits (item.count) };

        if (!item.field.has_value())
        {
            m_groups.push_back ({ item.text, (int) m_rows.size() });
            continue;
        }

        text.dim  = item.isMuted;
        count.dim = item.isMuted;
        cells.push_back ({ text, count });
        m_rows.push_back (std::move (item));
    }

    m_list.SetRows   (std::move (cells));
    m_list.SetGroups (m_groups);

    if (m_list.GetFocusedGroup() < 0)
    {
        row = selected.has_value() ? FindRow (*selected) : -1;
        SelectRow (row >= 0 ? row : m_row);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemList::SelectFirst
//
////////////////////////////////////////////////////////////////////////////////

void UltimaItemList::SelectFirst()
{
    SelectRow (0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemList::SelectField
//
////////////////////////////////////////////////////////////////////////////////

void UltimaItemList::SelectField (const UltimaField & field)
{
    int  row = FindRow (field);



    if (row >= 0)
    {
        for (int group = 0; group < (int) m_groups.size() && m_groups[(size_t) group].firstRow <= row; group++)
        {
            bool  isLast = group + 1 == (int) m_groups.size() || m_groups[(size_t) group + 1].firstRow > row;

            if (isLast)
            {
                m_list.SetGroupCollapsed (group, false);
            }
        }

        SelectRow (row);
        m_list.EnsureVisible (row);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemList::SelectRow
//
////////////////////////////////////////////////////////////////////////////////

void UltimaItemList::SelectRow (int row)
{
    m_row = (std::clamp) (row, m_rows.empty() ? -1 : 0, (int) m_rows.size() - 1);
    m_list.SetSelectedRow (m_row);

    LoadCount();
    PlaceCount();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemList::SyncRow
//
//  Keys and clicks in the list change the selection. A group's header
//  can have the focus, and then no item is selected.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaItemList::SyncRow()
{
    int  row = m_list.GetFocusedGroup() >= 0 ? -1 : m_list.GetSelectedRow();



    if (row != m_row)
    {
        m_row = row;
        LoadCount();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemList::LoadCount
//
//  The text stays as typed while the edit has the focus.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaItemList::LoadCount()
{
    if (!IsItemRow (m_row) || m_count.IsFocused())
    {
        return;
    }

    m_isLoading = true;
    m_count.SetText (m_rows[(size_t) m_row].count);
    m_isLoading = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemList::PlaceCount
//
//  Over the selected row's Count cell, and hidden while the row is out of
//  view or a group slides open or closed.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaItemList::PlaceCount()
{
    RECT  bounds = m_list.GetBounds();
    RECT  cell   = {};
    int   inset  = m_scaler.ToPx (kCountInsetDip);
    bool  isIn   = IsItemRow (m_row) && !m_list.IsGroupSliding() && m_list.GetCellRectPx (m_row, kCountColumn, cell);



    if (m_count.IsVisible() != isIn)
    {
        m_count.SetVisible (isIn);
    }

    if (!isIn)
    {
        return;
    }

    m_count.SetSpinRange ((int) m_rows[(size_t) m_row].field->least, (int) m_rows[(size_t) m_row].field->most);
    m_count.SetMaxLength (std::to_wstring (m_rows[(size_t) m_row].field->most).size());

    OffsetRect (&cell, bounds.left, bounds.top);
    m_count.Layout (RECT { cell.right - m_scaler.ToPx (kCountDip), cell.top + inset, cell.right, cell.bottom - inset }, m_scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemList::StartEdit
//
////////////////////////////////////////////////////////////////////////////////

void UltimaItemList::StartEdit()
{
    if (!IsItemRow (m_row))
    {
        return;
    }

    m_list.EnsureVisible (m_row);
    PlaceCount();
    m_host.focus (&m_count);
    m_count.SelectAll();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemList::OnCountFocus
//
////////////////////////////////////////////////////////////////////////////////

void UltimaItemList::OnCountFocus (bool isFocused)
{
    if (isFocused)
    {
        m_textBefore = m_count.GetText();
    }
    else
    {
        if (IsItemRow (m_row) && m_onFinish)
        {
            m_onFinish (UltimaField (*m_rows[(size_t) m_row].field));
        }

        LoadCount();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemList::ReportCount
//
////////////////////////////////////////////////////////////////////////////////

void UltimaItemList::ReportCount (const std::wstring & text)
{
    if (!m_isLoading && IsItemRow (m_row) && m_onCount)
    {
        m_onCount (UltimaField (*m_rows[(size_t) m_row].field), text);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemList::ClearHover
//
////////////////////////////////////////////////////////////////////////////////

void UltimaItemList::ClearHover()
{
    m_list.SetHoveredRow (-1);
    m_count.SetMouseHover (-1, -1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemList::Layout
//
////////////////////////////////////////////////////////////////////////////////

void UltimaItemList::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    LONG  line = (LONG) scaler.ToPx (kBorderDip);
    RECT  list = { boundsPx.left + line, boundsPx.top + line, boundsPx.right - line, boundsPx.bottom - line };



    SetBounds (boundsPx);
    m_scaler = scaler;
    m_list.Layout (list, scaler);
    PlaceCount();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemList::Paint
//
//  The list can scroll with no layout, so the edit is placed again.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaItemList::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT   bounds = GetBounds();
    float  line   = (float) m_scaler.ToPx (kBorderDip);



    SyncRow();
    PlaceCount();
    DxuiPanel::Paint (painter, text, theme);

    painter.OutlineRect ((float) bounds.left, (float) bounds.top, (float) (bounds.right - bounds.left), (float) (bounds.bottom - bounds.top), line, theme.Border());
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemList::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaItemList::OnMouse (const DxuiMouseEvent & ev)
{
    RECT   edit    = m_count.GetBounds();
    POINT  point   = { ev.positionDip.x, ev.positionDip.y };
    bool   isEdit  = m_count.IsVisible() && !m_list.IsInteracting() && (PtInRect (&edit, point) || (m_count.IsFocused() && ev.kind != DxuiMouseEventKind::Down));
    bool   isWheel = ev.kind == DxuiMouseEventKind::Wheel;
    bool   isEnd   = isWheel || (ev.kind == DxuiMouseEventKind::Down && !isEdit);
    bool   isTaken = false;



    if (isEnd && m_count.IsFocused())
    {
        m_host.focus (&m_list);
    }

    if (isEdit && !isWheel)
    {
        if (ev.kind == DxuiMouseEventKind::Down && !m_count.IsFocused())
        {
            m_host.focus (&m_count);
        }

        isTaken = m_count.OnMouse (ev);
    }

    return isTaken || OnListMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemList::OnListMouse
//
//  The list's callback for a double-click is also called for Enter, which is
//  the dialog's OK, so it is set only during a mouse event.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaItemList::OnListMouse (const DxuiMouseEvent & ev)
{
    bool  isTaken = false;



    m_list.SetOnActivateRow ([this] (int) { SyncRow(); StartEdit(); });
    isTaken = m_list.AsControl().OnMouse (ev);
    m_list.SetOnActivateRow (nullptr);

    if (isTaken && ev.kind == DxuiMouseEventKind::Down && !m_count.IsFocused())
    {
        m_host.focus (&m_list);
    }

    return isTaken;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemList::OnDescendantKey
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaItemList::OnDescendantKey (const DxuiKeyEvent & ev)
{
    bool  isPlain = ev.kind == DxuiKeyEventKind::Down && !ev.alt && !ev.ctrl;
    bool  isTaken = false;



    if (isPlain && m_list.IsListFocused())
    {
        isTaken = OnListKey (ev.vk);
    }
    else if (isPlain && m_count.IsFocused() && (ev.vk == VK_RETURN || ev.vk == VK_ESCAPE))
    {
        if (ev.vk == VK_ESCAPE)
        {
            ReportCount (m_textBefore);
        }

        m_host.focus (&m_list);
        isTaken = true;
    }

    return isTaken;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemList::OnListKey
//
//  The keys for the count. The list has the others.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaItemList::OnListKey (WPARAM vk)
{
    SyncRow();

    if (vk == VK_F2)
    {
        StartEdit();
        return IsItemRow (m_row);
    }

    if (vk == VK_DELETE && IsItemRow (m_row))
    {
        ReportCount (L"0");
        OnCountFocus (false);
        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemList::GetCursorForPoint
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR UltimaItemList::GetCursorForPoint (POINT clientPx) const
{
    RECT  edit = m_count.GetBounds();



    if (m_count.IsVisible() && PtInRect (&edit, clientPx))
    {
        return m_count.GetCursorForPoint (clientPx);
    }

    return m_list.AsControl().GetCursorForPoint (clientPx);
}
