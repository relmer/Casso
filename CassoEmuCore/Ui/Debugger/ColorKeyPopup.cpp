#include "Pch.h"

#include "Core/UnicodeSymbols.h"
#include "Ui/Debugger/ColorKeyPopup.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ColorKeyPopup::MakeRows
//
//  A text color's swatch is a sample of text and a row fill's a sample on
//  the fill, as the legend dialog drew them; every other shape is drawn as
//  an image once, here.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<ColorKeyPopup::Row> ColorKeyPopup::MakeRows (ColorLegend::Pane pane, const ColorLegend::Palette & palette)
{
    std::vector<Row>  rows;



    for (const ColorLegend::Entry & entry : ColorLegend::GetEntriesFor (pane))
    {
        Row  row;

        row.swatch   = entry.swatch;
        row.argb     = ColorLegend::GetArgb (entry.meaning, palette);
        row.fromArgb = ColorLegend::GetFaintest (entry.meaning, row.argb, palette);
        row.stops    = ColorLegend::GetRampStops (entry.meaning, palette);
        row.text     = ColorLegend::GetText (entry.meaning);

        if (entry.swatch != ColorLegend::Swatch::Row && entry.swatch != ColorLegend::Swatch::Text && entry.swatch != ColorLegend::Swatch::Italic &&
            entry.swatch != ColorLegend::Swatch::Marker && entry.swatch != ColorLegend::Swatch::Ramp)
        {
            row.icon = ColorLegend::MakeSwatchIcon (entry.swatch, row.argb);
        }

        rows.push_back (std::move (row));
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorKeyPopup::Show
//
//  Placed below the button, or above it where below would leave the screen,
//  as a tip is: no activation, and the pointer passes through to the button
//  under it. A key already up moves and is drawn again in place.
//
////////////////////////////////////////////////////////////////////////////////

void ColorKeyPopup::Show (
    DxuiHwndSource              * host,
    const RECT                  & anchor,
    ColorLegend::Pane             pane,
    const ColorLegend::Palette  & palette,
    const IDxuiTheme            & theme,
    bool                          hold)
{
    constexpr float            kBorderScale = 0.5f;   // the border at half the fill's brightness
    HRESULT                    hr           = S_OK;
    POINT                      topLeft      = { anchor.left,  anchor.top    };
    POINT                      botRight     = { anchor.right, anchor.bottom };
    HWND                       owner        = nullptr;
    RECT                       screen       = {};
    bool                       hasHost      = host != nullptr;



    if (m_popup != nullptr && m_host != host)
    {
        Hide();
    }

    m_host       = host;
    m_anchor     = anchor;
    m_pane       = pane;
    m_isHeld     = hold;
    m_isShown    = true;
    m_rows       = MakeRows (pane, palette);
    m_note       = (ColorLegend::GetPaneNote (pane) != nullptr) ? ColorLegend::GetPaneNote (pane) : L"";
    m_background = theme.ContentBackground();
    m_border     = DxuiColor::Darken (m_background, kBorderScale);
    m_foreground = theme.Foreground();

    //  A window with no popup host, as in a test, keeps the key's state
    //  without a balloon to draw it in.
    BAIL_OUT_IF (!hasHost, S_OK);

    m_scaler.SetDpi (host->GetScaler().GetDpi());

    owner = host->GetHwnd();

    if (owner != nullptr)
    {
        ClientToScreen (owner, &topLeft);
        ClientToScreen (owner, &botRight);
    }

    screen = { topLeft.x, topLeft.y, botRight.x, botRight.y };

    if (m_popup != nullptr)
    {
        hr = m_popup->MoveTo (screen, MeasureDip (m_scaler.GetDpi()));
    }
    else
    {
        hr = Raise (owner, screen);
    }

    CHR (hr);

Error:
    if (FAILED (hr))
    {
        Hide();
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorKeyPopup::Raise
//
//  A balloon from the host's pool, sized to the rows and shown against the
//  anchor.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ColorKeyPopup::Raise (HWND owner, const RECT & screen)
{
    HRESULT                    hr     = S_OK;
    DxuiPopupHost::ShowParams  params;



    m_popup = m_host->AcquirePopup();
    CBR (m_popup != nullptr);

    params.ownerHwnd        = owner;
    params.anchorRectScreen = screen;
    params.placement        = DxuiPopupPlacement::Below;
    params.flipIfOffscreen  = true;
    params.dismiss          = DxuiPopupDismiss::Manual;
    params.input            = DxuiPopupInput::PassThrough;
    params.shadow           = true;
    params.sizeDip          = MeasureDip (m_scaler.GetDpi());
    params.backgroundArgb   = m_background;
    params.renderContent    = [this] (IDxuiPainter & p, IDxuiTextRenderer & t) { Render (p, t); };
    params.onClosed         = [this] () { m_popup = nullptr; m_isShown = false; };

    hr = m_popup->Show (std::move (params));
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorKeyPopup::Hide
//
////////////////////////////////////////////////////////////////////////////////

void ColorKeyPopup::Hide()
{
    DxuiPopupHost  * popup = m_popup;



    //  Cleared first, so the popup's closing callback finds nothing to undo.
    m_popup   = nullptr;
    m_isShown = false;
    m_isHeld  = false;

    if (popup != nullptr && m_host != nullptr)
    {
        m_host->ReleasePopup (popup);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorKeyPopup::GetRect
//
//  Where the balloon was placed, in its owner's client pixels, or, with no
//  balloon to place it in (a window with no popup host, as in a test), below
//  the anchor at the size it measures. Empty while no key is shown, or when
//  the placed rect cannot be read in the owner's pixels.
//
////////////////////////////////////////////////////////////////////////////////

RECT ColorKeyPopup::GetRect() const
{
    HRESULT  hr       = S_OK;
    RECT     rect     = {};
    SIZE     sizeDip  = {};
    POINT    topLeft  = {};
    POINT    botRight = {};
    HWND     owner    = (m_host != nullptr) ? m_host->GetHwnd() : nullptr;
    bool     isPlaced = m_popup != nullptr;
    bool     isMapped = false;



    BAIL_OUT_IF (!m_isShown, S_OK);

    if (!isPlaced)
    {
        sizeDip = MeasureDip (m_scaler.GetDpi());
        rect    = { m_anchor.left, m_anchor.bottom, m_anchor.left + m_scaler.ToPx ((int) sizeDip.cx), m_anchor.bottom + m_scaler.ToPx ((int) sizeDip.cy) };
    }

    BAIL_OUT_IF (!isPlaced, S_OK);

    rect     = m_popup->GetPlacedRectScreenPx();
    topLeft  = { rect.left,  rect.top    };
    botRight = { rect.right, rect.bottom };

    BAIL_OUT_IF (owner == nullptr, S_OK);

    isMapped = ScreenToClient (owner, &topLeft) != FALSE && ScreenToClient (owner, &botRight) != FALSE;
    CBRAF (isMapped, rect = RECT {});

    rect = { topLeft.x, topLeft.y, botRight.x, botRight.y };

Error:
    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorKeyPopup::MeasureDip
//
//  The widest meaning beside a swatch, and a row for each, inside the
//  padding. Measured in the pixels it is drawn in, on the popup's own
//  renderer, or estimated where there is none (a test).
//
////////////////////////////////////////////////////////////////////////////////

SIZE ColorKeyPopup::MeasureDip (UINT dpi) const
{
    constexpr float  kEstCharWidthEm = 0.6f;
    HRESULT          hr              = S_OK;
    float            fontPx          = m_scaler.ToPxf (kFontDip);
    float            widest          = 0.0f;
    float            widthPx         = 0.0f;
    float            heightPx        = 0.0f;
    UINT             scale           = (dpi == 0) ? (UINT) DxuiDpiScaler::kBaseDpi : dpi;



    for (const Row & row : m_rows)
    {
        float  w = 0.0f;
        float  h = 0.0f;

        hr = (m_popup != nullptr) ? m_popup->MeasureText (row.text.c_str(), fontPx, DxuiTheme::kBodyFace, w, h) : E_FAIL;

        if (FAILED (hr) || w <= 0.0f)
        {
            w = (float) row.text.size() * fontPx * kEstCharWidthEm;
        }

        widest = std::max (widest, std::min (w, m_scaler.ToPxf ((float) kMaxTextDip)));
    }

    widthPx  = m_rows.empty() ? 0.0f : m_scaler.ToPxf ((float) (kPadDip * 2 + kGapDip) + GetSwatchColumnDip()) + std::ceil (widest);
    heightPx = m_scaler.ToPxf ((float) (kPadDip * 2)) + m_scaler.ToPxf ((float) kRowDip) * (float) m_rows.size();

    if (!m_note.empty())
    {
        SIZE  note = MeasureNoteDip();

        widthPx   = std::max (widthPx, m_scaler.ToPxf ((float) (kPadDip * 2 + note.cx)));
        heightPx += m_scaler.ToPxf ((float) (note.cy + (m_rows.empty() ? 0 : kGapDip)));
    }

    return SIZE { (LONG) std::ceil (widthPx  * (float) DxuiDpiScaler::kBaseDpi / (float) scale),
                  (LONG) std::ceil (heightPx * (float) DxuiDpiScaler::kBaseDpi / (float) scale) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorKeyPopup::MeasureNoteDip
//
//  The note wrapped at kMaxTextDip, or estimated where there is no popup to
//  measure it (a test).
//
////////////////////////////////////////////////////////////////////////////////

SIZE ColorKeyPopup::MeasureNoteDip() const
{
    constexpr float  kEstCharWidthEm = 0.5f;
    HRESULT          hr              = E_FAIL;
    float            width           = 0.0f;
    float            height          = 0.0f;
    float            lines           = 0.0f;



    if (m_popup != nullptr)
    {
        hr = m_popup->MeasureTextWrapped (m_note.c_str(), kFontDip, DxuiTheme::kBodyFace, (float) kMaxTextDip, width, height);
    }

    if (FAILED (hr) || height <= 0.0f)
    {
        lines  = std::ceil ((float) m_note.size() * kFontDip * kEstCharWidthEm / (float) kMaxTextDip);
        width  = (float) kMaxTextDip;
        height = lines * (float) kRowDip;
    }

    return SIZE { (LONG) std::ceil (width), (LONG) std::ceil (height) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorKeyPopup::GetSwatchColumnDip
//
//  A key with a heat color is as wide as a tip's line scale before its text,
//  so its Ramp swatches are the length the heat column heading's are.
//
////////////////////////////////////////////////////////////////////////////////

float ColorKeyPopup::GetSwatchColumnDip() const
{
    bool  hasRamp = std::ranges::any_of (m_rows, [] (const Row & row) { return row.swatch == ColorLegend::Swatch::Ramp; });



    return hasRamp ? (std::max) ((float) kSwatchDip, DxuiTooltip::kLineScaleWidthDip) : (float) kSwatchDip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorKeyPopup::PaintRamp
//
//  In thin slices through the row's stops, faintest on the left to full on
//  the right, outlined in the key's border color, as a tip draws a scale.
//
////////////////////////////////////////////////////////////////////////////////

void ColorKeyPopup::PaintRamp (IDxuiPainter & painter, const Row & row, float left, float top, float width, float height) const
{
    constexpr int          kSlices = 64;
    float                  slice   = width / (float) kSlices;
    std::vector<uint32_t>  stops   = row.stops.empty() ? std::vector<uint32_t> { row.fromArgb, row.argb } : row.stops;



    for (int i = 0; i < kSlices; i++)
    {
        painter.FillRect (left + slice * (float) i, top, slice + 0.5f, height,
                          DxuiTooltip::GetGradientColor (stops, ((float) i + 0.5f) / (float) kSlices) | 0xFF000000u);
    }

    painter.OutlineRect (left, top, width, height, 1.0f, m_border);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorKeyPopup::Render
//
//  Popup-local pixels. Each row is its swatch, centered on the row, then its
//  meaning; the border is drawn over the host's clear to the background.
//
////////////////////////////////////////////////////////////////////////////////

void ColorKeyPopup::Render (IDxuiPainter & painter, IDxuiTextRenderer & text) const
{
    constexpr const wchar_t  * kSample   = L"Ab";
    constexpr float            kSampleEm = 0.75f;
    HRESULT                    hr        = S_OK;
    RECT                       placed    = {};
    float                      pad       = m_scaler.ToPxf ((float) kPadDip);
    float                      swatch    = m_scaler.ToPxf ((float) kSwatchDip);
    float                      gap       = m_scaler.ToPxf ((float) kGapDip);
    float                      rowPx     = m_scaler.ToPxf ((float) kRowDip);
    float                      fontPx    = m_scaler.ToPxf (kFontDip);
    float                      width     = 0.0f;
    float                      height    = 0.0f;
    float                      noteH     = 0.0f;



    if (m_popup == nullptr)
    {
        return;
    }

    placed = m_popup->GetPlacedRectScreenPx();
    width  = (float) (placed.right  - placed.left);
    height = (float) (placed.bottom - placed.top);

    painter.OutlineRoundedRect (0.0f, 0.0f, width, height, m_scaler.ToPxf (DxuiTheme::kOverlayCornerRadiusDip), 1.0f, m_border);

    //  The note is above the rows, wrapped to the popup's width.
    if (!m_note.empty())
    {
        noteH = m_scaler.ToPxf ((float) MeasureNoteDip().cy);
        hr    = text.DrawString (m_note.c_str(), pad, pad, width - pad * 2.0f, noteH, m_foreground, fontPx, DxuiTheme::kBodyFace,
                                 DxuiTextHAlign::Left, DxuiTextVAlign::Top);
        IGNORE_RETURN_VALUE (hr, S_OK);
        noteH += m_rows.empty() ? 0.0f : gap;
    }

    for (size_t i = 0; i < m_rows.size(); i++)
    {
        const Row  & row  = m_rows[i];
        float        top  = pad + noteH + rowPx * (float) i;
        float        boxY = top + (rowPx - swatch) / 2.0f;
        float        left = pad + m_scaler.ToPxf (GetSwatchColumnDip()) + gap;

        switch (row.swatch)
        {
        case ColorLegend::Swatch::Ramp:
            PaintRamp (painter, row, pad, boxY, m_scaler.ToPxf (DxuiTooltip::kLineScaleWidthDip), swatch);
            break;

        case ColorLegend::Swatch::Row:
            hr = text.FillRect (pad, boxY, swatch, swatch, row.argb);
            IGNORE_RETURN_VALUE (hr, S_OK);
            hr = text.DrawString (kSample, pad, boxY, swatch, swatch, m_foreground, fontPx * kSampleEm, DxuiTheme::kBodyFace,
                                  DxuiTextHAlign::Center, DxuiTextVAlign::Center);
            break;

        case ColorLegend::Swatch::Text:
            hr = text.DrawString (kSample, pad, boxY, swatch, swatch, row.argb, fontPx * kSampleEm, DxuiTheme::kBodyFace,
                                  DxuiTextHAlign::Center, DxuiTextVAlign::Center);
            break;

        case ColorLegend::Swatch::Italic:
            hr = text.DrawString (kSample, pad, boxY, swatch, swatch, m_foreground, fontPx * kSampleEm, DxuiTheme::kBodyFace,
                                  DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::Italic);
            break;

        case ColorLegend::Swatch::Marker:
            hr = text.DrawString (s_kpszTriangleRight, pad, boxY, swatch, swatch, row.argb, fontPx, DxuiTheme::kBodyFace,
                                  DxuiTextHAlign::Center, DxuiTextVAlign::Center);
            break;

        default:
            hr = (row.icon != nullptr) ? text.DrawIconBitmap (row.icon->bgraPremul.data(), row.icon->width, row.icon->height, pad, boxY, swatch, swatch) : S_OK;
            break;
        }

        IGNORE_RETURN_VALUE (hr, S_OK);

        hr = text.DrawString (row.text.c_str(), left, top, width - left - pad, rowPx, m_foreground, fontPx, DxuiTheme::kBodyFace,
                              DxuiTextHAlign::Left, DxuiTextVAlign::Center);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}
