#pragma once

#include "Pch.h"

#include "Ui/PrinterFanfoldLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPaperView
//
//  The printer window's flat paper, drawn in the themes without the 3D
//  printer: the fanfold canvas (premultiplied BGRA, holes transparent) laid
//  over the theme's backdrop, its width filling the view at zoom 1 and its
//  bottom on the view's bottom edge (see PrinterFanfoldLayout::PlaceFlat).
//  The owner scrolls the paper by composing a new canvas, and sets the zoom
//  and the horizontal pan with SetView.
//
//  The canvas is composited over the backdrop only when it or the backdrop
//  changes, and drawn through the framebuffer blit, which uploads it again
//  only when its pixels change.
//
////////////////////////////////////////////////////////////////////////////////

class PrinterPaperView : public IDxuiControl
{
public:
    PrinterPaperView  () = default;
    ~PrinterPaperView () override = default;

    // Take ownership of a premultiplied-BGRA image (srcW x srcH pixels).
    void  SetImage  (std::vector<uint32_t> && bgra, int srcW, int srcH);
    void  Clear     ();
    bool  HasImage  () const { return m_srcW > 0 && m_srcH > 0 && !m_bgra.empty (); }

    // The zoom, 1 = the paper's width fills the view, and the horizontal pan
    // in canvas pixels from the paper's center.
    void  SetView   (float zoom, float panXCanvasPx) { m_zoom = zoom; m_panX = panXCanvasPx; }

    // Where the paper is drawn now, in the view's pixels.
    PrinterFanfoldLayout::FlatPlacement  GetPlacement () const;

    void  Paint  (IDxuiPainter        & painter,
                  IDxuiTextRenderer   & text,
                  const IDxuiTheme    & theme) override;

    void  Layout (const RECT          & boundsDip,
                  const DxuiDpiScaler & scaler) override;

private:
    static constexpr float  kMarginDip = 12.0f;

    std::vector<uint32_t>  m_bgra;
    std::vector<uint32_t>  m_flat;
    uint32_t               m_flatBackdrop = 0;
    bool                   m_flatDirty    = true;
    int                    m_srcW         = 0;
    int                    m_srcH         = 0;
    float                  m_zoom         = 1.0f;
    float                  m_panX         = 0.0f;
    RECT                   m_bounds       = {};
    DxuiDpiScaler          m_scaler;
};
