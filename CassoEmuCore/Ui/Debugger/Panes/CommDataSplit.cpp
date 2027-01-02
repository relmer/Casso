#include "Pch.h"

#include "Ui/Debugger/Panes/CommDataSplit.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommDataSplit::CommDataSplit
//
////////////////////////////////////////////////////////////////////////////////

CommDataSplit::CommDataSplit (
    DxuiListView  * list,
    DxuiSplitter  * splitter,
    DxuiHexView   * hex,
    int             minListDip) :
    m_list       (list),
    m_splitter   (splitter),
    m_hex        (hex),
    m_minListDip (minListDip)
{
    m_splitter->SetOrientation (DxuiSplitter::Orientation::Horizontal);
    m_splitter->SetLimitsDip   (minListDip, kMinHexDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommDataSplit::SetHexShown
//
////////////////////////////////////////////////////////////////////////////////

void CommDataSplit::SetHexShown (bool isShown)
{
    m_isHexShown = isShown;

    OnVisibilityChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommDataSplit::OnVisibilityChanged
//
////////////////////////////////////////////////////////////////////////////////

void CommDataSplit::OnVisibilityChanged()
{
    m_list->SetVisible     (IsVisible());
    m_splitter->SetVisible (IsVisible() && m_isHexShown);
    m_hex->SetVisible      (IsVisible() && m_isHexShown);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommDataSplit::GetMinimumDip
//
////////////////////////////////////////////////////////////////////////////////

int CommDataSplit::GetMinimumDip() const
{
    return m_minListDip + (m_isHexShown ? DxuiSplitter::kSashDip + kMinHexDip : 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommDataSplit::GetExtentDip
//
////////////////////////////////////////////////////////////////////////////////

int CommDataSplit::GetExtentDip() const
{
    return MulDiv (m_boundsDip.bottom - m_boundsDip.top, (int) DxuiDpiScaler::kBaseDpi, (int) m_scaler.GetDpi());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommDataSplit::OnSplitterMoved
//
////////////////////////////////////////////////////////////////////////////////

void CommDataSplit::OnSplitterMoved (int positionDip)
{
    SetHexDip (GetExtentDip() - DxuiSplitter::kSashDip - positionDip);
    Layout    (RECT (m_boundsDip), m_scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommDataSplit::Layout
//
//  The splitter's bounds are the whole area, and each part is at least its
//  minimum height, the list's first where both don't fit.
//
////////////////////////////////////////////////////////////////////////////////

void CommDataSplit::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    RECT  list = boundsPx;
    RECT  hex  = boundsPx;
    RECT  sash = {};



    SetBounds (boundsPx);
    m_scaler = scaler;

    if (!m_isHexShown)
    {
        m_list->Layout (boundsPx, scaler);
        return;
    }

    m_splitter->Layout         (boundsPx, scaler);
    m_splitter->SetPositionDip (GetExtentDip() - DxuiSplitter::kSashDip - m_hexDip);

    sash        = m_splitter->GetSashRect();
    list.bottom = std::min (sash.top, boundsPx.bottom);
    hex.top     = std::min (sash.bottom, boundsPx.bottom);

    m_list->Layout (list, scaler);
    m_hex->Layout  (hex, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommDataSplit::RouteMouse
//
////////////////////////////////////////////////////////////////////////////////

bool CommDataSplit::RouteMouse (const DxuiMouseEvent & ev, IPaneLayout & layout, IPaneFocus & focus, IPaneTips & tips)
{
    bool  isInside = m_hex->IsVisible() && DxuiDockSite::Contains (m_hex->GetBounds(), ev.positionDip);



    if (m_splitter->IsVisible() && m_splitter->OnMouse (ev))
    {
        return true;
    }

    if (m_hex->IsDragging() && ev.kind != DxuiMouseEventKind::Down)
    {
        (void) m_hex->OnMouse (ev);
        layout.Repaint();
        return true;
    }

    if (!isInside || (ev.kind != DxuiMouseEventKind::Down && ev.kind != DxuiMouseEventKind::Wheel))
    {
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Down)
    {
        tips.HideTooltip();
        focus.FocusControl (m_hex);
    }

    (void) m_hex->OnMouse (ev);
    layout.Repaint();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommDataSplit::AddMenuItems
//
////////////////////////////////////////////////////////////////////////////////

void CommDataSplit::AddMenuItems (POINT clientPx, IPaneLayout & layout, PaneMenuItems & items)
{
    if (!m_hex->IsVisible() || !DxuiDockSite::Contains (m_hex->GetBounds(), clientPx))
    {
        return;
    }

    items.push_back ({ L"Copy",       m_hex->HasSelection()    ? std::function<void()> ([this] { m_hex->CopySelection(); }) : std::function<void()>() });
    items.push_back ({ L"Select all", m_hex->GetRowCount() > 0 ? std::function<void()> ([this, &layout] { m_hex->SelectAll(); layout.Repaint(); }) : std::function<void()>() });
}
