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
