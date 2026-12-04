#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockAreaButtons.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockAreaButtons::Layout
//
////////////////////////////////////////////////////////////////////////////////

void BlockAreaButtons::Layout (const RECT & hexPx, const RECT & fieldsPx, bool isComparing, int titleTopPx, const DxuiDpiScaler & scaler)
{
    int  size = scaler.ToPx ((int) kSizeDip);



    if (fieldsPx.right - fieldsPx.left >= size && fieldsPx.bottom - fieldsPx.top >= size)
    {
        m_fields.Place (MakeTopRight (fieldsPx, fieldsPx.top, scaler));
    }
    else
    {
        m_fields.Hide();
    }

    if (isComparing && hexPx.right - hexPx.left >= size && hexPx.bottom - titleTopPx >= size)
    {
        m_images.Place (MakeTopRight (hexPx, titleTopPx, scaler));
    }
    else
    {
        m_images.Hide();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockAreaButtons::MakeTopRight
//
////////////////////////////////////////////////////////////////////////////////

RECT BlockAreaButtons::MakeTopRight (const RECT & area, int top, const DxuiDpiScaler & scaler)
{
    int  size  = scaler.ToPx ((int) kSizeDip);
    int  inset = scaler.ToPx ((int) kInsetDip);
    int  right = area.right - inset;



    return { right - size, top + inset, right, top + inset + size };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockAreaButtons::Paint
//
//  Each glyph is the arrangement after a press: with the fields beside the
//  hex views, the fields' glyph is split across, for below.
//
////////////////////////////////////////////////////////////////////////////////

void BlockAreaButtons::Paint (IDxuiPainter & painter, const State & state, const IDxuiTheme & theme, const IDxuiTheme & panelTheme, const DxuiDpiScaler & scaler) const
{
    m_fields.Paint (painter, state.isFieldsBeside, theme.Background(), theme.Foreground(), scaler);
    m_images.Paint (painter, state.isSide, panelTheme.Background(), panelTheme.Foreground(), scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockAreaButtons::GetPress
//
////////////////////////////////////////////////////////////////////////////////

BlockAreaButtons::Press BlockAreaButtons::GetPress (const DxuiMouseEvent & ev) const
{
    if (m_fields.IsPress (ev))
    {
        return Press::Fields;
    }

    return m_images.IsPress (ev) ? Press::Images : Press::None;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockAreaButtons::GetTooltip
//
////////////////////////////////////////////////////////////////////////////////

bool BlockAreaButtons::GetTooltip (POINT pointPx, const State & state, std::wstring & outText, RECT & outAnchorPx) const
{
    if (m_fields.IsHit (pointPx))
    {
        outText     = GetFieldsTip (state.isFieldsBeside);
        outAnchorPx = m_fields.GetRect();
        return true;
    }

    if (m_images.IsHit (pointPx))
    {
        outText     = GetImagesTip (state.isSide);
        outAnchorPx = m_images.GetRect();
        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockAreaButtons::GetFieldsTip
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockAreaButtons::GetFieldsTip (bool isFieldsBeside)
{
    return isFieldsBeside ? L"Move the fields below the hex view" : L"Move the fields beside the hex view";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockAreaButtons::GetImagesTip
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockAreaButtons::GetImagesTip (bool isSide)
{
    return isSide ? L"Show the images stacked" : L"Show the images side by side";
}
