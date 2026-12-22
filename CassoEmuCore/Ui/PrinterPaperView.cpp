#include "Pch.h"

#include "PrinterPaperView.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPaperView::SetImage
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPaperView::SetImage (std::vector<uint32_t> && bgra, int srcW, int srcH)
{
    if (srcW <= 0 || srcH <= 0)
    {
        Clear();
        return;
    }

    m_bgra      = std::move (bgra);
    m_srcW      = srcW;
    m_srcH      = srcH;
    m_flatDirty = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPaperView::Clear
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPaperView::Clear()
{
    m_bgra.clear();
    m_flat.clear();
    m_srcW      = 0;
    m_srcH      = 0;
    m_flatDirty = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPaperView::Layout
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPaperView::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    m_bounds = boundsDip;
    m_scaler = scaler;

    SetBounds (boundsDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPaperView::GetPlacement
//
////////////////////////////////////////////////////////////////////////////////

PrinterFanfoldLayout::FlatPlacement PrinterPaperView::GetPlacement() const
{
    return PrinterFanfoldLayout::PlaceFlat (m_bounds, m_scaler.ToPxf (kMarginDip), m_srcW, m_srcH, m_zoom, m_panX);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPaperView::Paint
//
//  The theme's backdrop, then the paper clipped to the view, with a soft
//  shadow down each edge. An empty view is the backdrop alone.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPaperView::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    constexpr uint32_t  kArgbShadow = 0x55000000;   // soft shadow down the paper's edges
    constexpr float     kShadowDip  = 3.0f;



    HRESULT                               hr       = S_OK;
    uint32_t                              backdrop = theme.Background();
    float                                 x        = (float) m_bounds.left;
    float                                 y        = (float) m_bounds.top;
    float                                 w        = (float) (m_bounds.right  - m_bounds.left);
    float                                 h        = (float) (m_bounds.bottom - m_bounds.top);
    float                                 shadowW  = m_scaler.ToPxf (kShadowDip);
    PrinterFanfoldLayout::FlatPlacement   place;



    BAIL_OUT_IF (w <= 0.0f || h <= 0.0f, S_OK);

    painter.FillRect (x, y, w, h, backdrop);

    BAIL_OUT_IF (!HasImage(), S_OK);

    place = GetPlacement();

    BAIL_OUT_IF (place.w <= 0.0f || place.h <= 0.0f, S_OK);

    if (m_flatDirty || m_flatBackdrop != backdrop)
    {
        PrinterFanfoldLayout::FlattenOnto (m_bgra, backdrop, m_flat);

        m_flatBackdrop = backdrop;
        m_flatDirty    = false;
    }

    painter.PushClipRect (x, y, w, h);
    painter.FillRect     (place.x - shadowW, place.y, shadowW, place.h, kArgbShadow);
    painter.FillRect     (place.x + place.w, place.y, shadowW, place.h, kArgbShadow);
    painter.PopClipRect();

    hr = text.PushClipRect (x, y, w, h);
    CHRA (hr);

    hr = text.DrawFramebuffer (m_flat.data(), m_srcW, m_srcH, place.x, place.y, place.w, place.h);
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = text.PopClipRect();
    CHRA (hr);

Error:
    return;
}





