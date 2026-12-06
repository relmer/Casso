#include "Pch.h"

#include "DxuiCaptionBar.h"
#include "Core/DxuiTextElide.h"
#include "Render/IDxuiPainter.h"
#include "Render/IDxuiTextRenderer.h"
#include "Theme/IDxuiTheme.h"
#include "Core/DxuiThread.h"
#include "Window/DxuiSystemButton.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiCaptionBar
//
//  Constructor — defers entirely to DxuiPanel; host-owned rendering is
//  opt-in via ConfigureButtons.
//
////////////////////////////////////////////////////////////////////////////////

DxuiCaptionBar::DxuiCaptionBar()
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigureButtons
//
//  Builds the owned min / max / close DxuiSystemButton children for the
//  requested layout and switches the bar into self-rendering mode
//  (gradient + icon + title). Idempotent enough for construction-time
//  use; not intended to be toggled at runtime.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiCaptionBar::ConfigureButtons (Buttons buttons)
{
    DXUI_ASSERT_UI_THREAD();

    // Drop the OLD buttons out of the child list before replacing them. The
    // unique_ptr assignments below destroy whatever is there, while the panel
    // keeps NON-OWNING pointers from Adopt -- so without this a second call
    // leaves the list pointing at freed controls and the next Layout walks
    // into one. Adopt's own contract says as much; this is that contract
    // being kept, so re-configuring is merely wasteful rather than fatal.
    {
        HRESULT  hrRemove = S_OK;

        for (DxuiSystemButton * btn : { m_minBtn.get(), m_maxBtn.get(), m_closeBtn.get() })
        {
            if (btn != nullptr)
            {
                hrRemove = RemoveAdopted (*btn);
                IGNORE_RETURN_VALUE (hrRemove, S_OK);
            }
        }
    }

    m_buttons       = buttons;
    m_renderCaption = true;
    m_minBtn.reset();
    m_maxBtn.reset();
    m_closeBtn.reset();

    if (buttons == Buttons::MinMaxClose)
    {
        m_minBtn = std::make_unique<DxuiSystemButton> (DxuiSystemButtonKind::Min);
        Adopt (*m_minBtn);
    }

    if (buttons == Buttons::MinMaxClose || buttons == Buttons::MaxClose)
    {
        m_maxBtn = std::make_unique<DxuiSystemButton> (DxuiSystemButtonKind::Max);
        Adopt (*m_maxBtn);
    }

    if (buttons != Buttons::None)
    {
        m_closeBtn = std::make_unique<DxuiSystemButton> (DxuiSystemButtonKind::Close);
        Adopt (*m_closeBtn);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSystemHwnd
//
//  Hands the owning window's HWND to every system button so each can
//  dispatch its standard Win32 system command on click.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiCaptionBar::SetSystemHwnd (HWND hwnd)
{
    DXUI_ASSERT_UI_THREAD();

    if (m_minBtn)   { m_minBtn->SetHwnd (hwnd);   }
    if (m_maxBtn)   { m_maxBtn->SetHwnd (hwnd);   }
    if (m_closeBtn) { m_closeBtn->SetHwnd (hwnd); }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTitle
//
////////////////////////////////////////////////////////////////////////////////

void DxuiCaptionBar::SetTitle (const std::wstring & title, size_t markAt)
{
    SetTitle (title, markAt <= title.size() ? std::vector<size_t> { markAt } : std::vector<size_t>());
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTitle
//
//  Positions past the title's end are dropped.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiCaptionBar::SetTitle (const std::wstring & title, const std::vector<size_t> & marks)
{
    DXUI_ASSERT_UI_THREAD();

    m_title = title;
    m_marks.clear();

    for (size_t at : marks)
    {
        if (at <= title.size())
        {
            m_marks.push_back (at);
        }
    }

    std::sort (m_marks.begin(), m_marks.end());
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTitleChips
//
////////////////////////////////////////////////////////////////////////////////

void DxuiCaptionBar::SetTitleChips (std::vector<DxuiTitleChip> chips)
{
    DXUI_ASSERT_UI_THREAD();

    m_chips = std::move (chips);
    m_chipRectsPx.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetAppIcon
//
////////////////////////////////////////////////////////////////////////////////

void DxuiCaptionBar::SetAppIcon (std::vector<uint32_t> bgraPremul, int widthPx, int heightPx)
{
    DXUI_ASSERT_UI_THREAD();

    m_iconPixels = std::move (bgraPremul);
    m_iconW      = widthPx;
    m_iconH      = heightPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetMaximized
//
////////////////////////////////////////////////////////////////////////////////

void DxuiCaptionBar::SetMaximized (bool maximized)
{
    DXUI_ASSERT_UI_THREAD();

    m_maximized = maximized;
    if (m_maxBtn)
    {
        m_maxBtn->SetMaximized (maximized);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetAccessory
//
//  Adopts the consumer's control into the caption so it paints over the
//  gradient and takes part in hit classification. The previous one, if any,
//  is released first; the caption never owns either.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiCaptionBar::SetAccessory (IDxuiControl * accessory)
{
    HRESULT  hrRemove = S_OK;



    DXUI_ASSERT_UI_THREAD();

    if (m_accessory != nullptr)
    {
        hrRemove = RemoveAdopted (*m_accessory);
        IGNORE_RETURN_VALUE (hrRemove, S_OK);
    }

    m_accessory = accessory;

    if (m_accessory != nullptr)
    {
        Adopt (*m_accessory);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPreferredHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int DxuiCaptionBar::GetPreferredHeightPx (const DxuiDpiScaler & scaler) const
{
    return scaler.ToPx (kCaptionHeightDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPreferredHeightDip
//
////////////////////////////////////////////////////////////////////////////////

int DxuiCaptionBar::GetPreferredHeightDip() const
{
    return kCaptionHeightDip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetHeightPxForDpi
//
////////////////////////////////////////////////////////////////////////////////

int DxuiCaptionBar::GetHeightPxForDpi (UINT dpi)
{
    constexpr int      kBaseDpi          = 96;



    return MulDiv (kCaptionHeightDip, (int) dpi, kBaseDpi);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Layout
//
//  Captures the scaler and right-aligns the system buttons in DIP
//  space (each button is one fixed-width column at full caption
//  height). DxuiPanel::Layout only recurses into child panels, so the
//  non-panel buttons must be laid out explicitly here.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiCaptionBar::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    int   right  = 0;
    int   top    = 0;
    int   bottom = 0;
    RECT  rc     = {};



    DXUI_ASSERT_UI_THREAD();

    DxuiPanel::Layout (boundsDip, scaler);
    m_scaler = scaler;

    right  = boundsDip.right;
    top    = boundsDip.top;
    bottom = boundsDip.bottom;

    if (m_closeBtn)
    {
        rc = { right - kButtonWidthDip, top, right, bottom };
        m_closeBtn->Layout (rc, scaler);
        right -= kButtonWidthDip;
    }

    if (m_maxBtn)
    {
        rc = { right - kButtonWidthDip, top, right, bottom };
        m_maxBtn->Layout (rc, scaler);
        right -= kButtonWidthDip;
    }

    if (m_minBtn)
    {
        rc = { right - kButtonWidthDip, top, right, bottom };
        m_minBtn->Layout (rc, scaler);
        right -= kButtonWidthDip;
    }

    if (m_accessory != nullptr)
    {
        rc = { right - m_accessoryWidthDip, top, right, bottom };
        m_accessory->Layout (rc, scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTooltipAt
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * DxuiCaptionBar::GetTooltipAt (POINT clientPx, RECT & anchorPx) const
{
    int  chip = GetTitleChipAt (clientPx);



    if (chip >= 0)
    {
        anchorPx = m_chipRectsPx[(size_t) chip];

        return m_chips[(size_t) chip].tip.empty() ? nullptr : m_chips[(size_t) chip].tip.c_str();
    }

    if (!m_titleCut || !PtInRect (&m_titleRectPx, clientPx))
    {
        return nullptr;
    }

    anchorPx = m_titleRectPx;

    return m_title.c_str();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTitleChipAt
//
////////////////////////////////////////////////////////////////////////////////

int DxuiCaptionBar::GetTitleChipAt (POINT clientPx) const
{
    int     found = -1;
    size_t  i     = 0;



    for (i = 0; found < 0 && i < m_chipRectsPx.size() && i < m_chips.size(); i++)
    {
        if (PtInRect (&m_chipRectsPx[i], clientPx))
        {
            found = (int) i;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Paint
//
//  Host-owned mode: gradient fill + app icon + title text, then the
//  base panel walk paints the system-button children on top. Plain-
//  container mode (m_renderCaption == false) paints only the children
//  so a plain-container caller's layout is unchanged.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiCaptionBar::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    constexpr float    kTitleFontDip     = 14.0f;



    RECT          b             = {};
    float         xPx           = 0.0f;
    float         yPx           = 0.0f;
    float         wPx           = 0.0f;
    float         hPx           = 0.0f;
    float         iconPadPx     = 0.0f;
    float         iconSizePx    = 0.0f;
    float         textLeftPx    = 0.0f;
    float         textOffsetPx  = 0.0f;
    float         titleWidthPx  = 0.0f;
    float         fontPx        = 0.0f;
    float         buttonStripPx = 0.0f;
    float         chipsPx       = 0.0f;
    float         drawnPx       = 0.0f;
    int           buttonCount   = 0;

    std::vector<float>  chipWidthsPx;



    DXUI_ASSERT_UI_THREAD();

    m_chipRectsPx.clear();

    if (!m_renderCaption)
    {
        m_titleCut = false;
        DxuiPanel::Paint (painter, text, theme);
        return;
    }

    b   = GetBounds();
    xPx = (float) m_scaler.ToPx (b.left);
    yPx = (float) m_scaler.ToPx (b.top);
    wPx = (float) m_scaler.ToPx (b.right - b.left);
    hPx = (float) m_scaler.ToPx (b.bottom - b.top);

    painter.FillGradientRect (xPx, yPx, wPx, hPx, theme.TitleBarTop(), theme.TitleBarBottom());

    iconPadPx    = hPx * s_kIconPadFraction;
    iconSizePx   = hPx - iconPadPx * 2.0f;
    textOffsetPx = m_scaler.ToPxf (s_kTitlePadDip);

    if (iconSizePx > 0.0f && !m_iconPixels.empty() && m_iconW > 0 && m_iconH > 0)
    {
        HRESULT  hrIcon = text.DrawIconBitmap (m_iconPixels.data(),
                                               m_iconW, m_iconH,
                                               xPx + textOffsetPx,
                                               yPx + iconPadPx,
                                               iconSizePx, iconSizePx);
        IGNORE_RETURN_VALUE (hrIcon, S_OK);
        textOffsetPx = m_scaler.ToPxf (s_kTitlePadDip) + iconSizePx + iconPadPx;
    }

    buttonCount   = (m_minBtn ? 1 : 0) + (m_maxBtn ? 1 : 0) + (m_closeBtn ? 1 : 0);
    buttonStripPx = (float) buttonCount * m_scaler.ToPxf ((float) kButtonWidthDip);
    buttonStripPx += (m_accessory != nullptr && m_accessory->IsVisible()) ? m_scaler.ToPxf ((float) m_accessoryWidthDip) : 0.0f;

    textLeftPx   = xPx + textOffsetPx;
    titleWidthPx = wPx - textOffsetPx - buttonStripPx - m_scaler.ToPxf (s_kTitlePadDip);
    if (titleWidthPx < 0.0f)
    {
        titleWidthPx = 0.0f;
    }

    fontPx  = m_scaler.ToPxf (kTitleFontDip);
    chipsPx = FitChips (text, titleWidthPx - m_scaler.ToPxf (s_kMinTitleDip), chipWidthsPx);
    drawnPx = PaintTitle (painter, text, theme, RECT { std::lround (textLeftPx), std::lround (yPx), std::lround (textLeftPx + titleWidthPx - chipsPx), std::lround (yPx + hPx) }, fontPx);

    PaintChips (painter, text, theme, textLeftPx + drawnPx, yPx, hPx, fontPx, chipWidthsPx);

    DxuiPanel::Paint (painter, text, theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintTitle
//
//  One line, as Windows draws a caption. Each unsaved-changes dot in
//  m_marks always has its room, with a gap before it and one after it. A
//  title too long for the rest is cut in the middle with an ellipsis: the
//  text before the first dot first, then each later piece in turn until
//  the title fits. Returns the width drawn, where the chips start.
//
////////////////////////////////////////////////////////////////////////////////

float DxuiCaptionBar::PaintTitle (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const RECT & areaPx, float fontPx)
{
    constexpr float  kDotFraction = 0.45f;
    constexpr float  kGapFraction = 0.35f;



    float                      leftPx   = (float) areaPx.left;
    float                      topPx    = (float) areaPx.top;
    float                      widthPx  = (float) (areaPx.right - areaPx.left);
    float                      heightPx = (float) (areaPx.bottom - areaPx.top);
    float                      dotPx    = fontPx * kDotFraction;
    float                      gapPx    = fontPx * kGapFraction;
    float                      markPx   = gapPx + dotPx + gapPx;
    float                      roomPx   = std::max (0.0f, widthPx - markPx * (float) m_marks.size());
    float                      totalPx  = 0.0f;
    float                      x        = leftPx;
    size_t                     start    = 0;
    std::vector<std::wstring>  pieces;
    std::vector<float>         widths;
    std::wstring               shown;
    HRESULT                    hr       = S_OK;



    //  The pieces of the title between the dots, before the first and after
    //  the last.
    for (size_t at : m_marks)
    {
        pieces.push_back (m_title.substr (start, at - start));
        start = at;
    }

    pieces.push_back (m_title.substr (start));

    for (const std::wstring & piece : pieces)
    {
        widths.push_back (MeasureTitle (text, piece, fontPx));
        totalPx += widths.back();
    }

    for (size_t i = 0; i < pieces.size() && totalPx > roomPx; i++)
    {
        totalPx  -= widths[i];
        pieces[i] = FitTitle (text, pieces[i], fontPx, std::max (0.0f, roomPx - totalPx));
        widths[i] = MeasureTitle (text, pieces[i], fontPx);
        totalPx  += widths[i];
    }

    for (const std::wstring & piece : pieces)
    {
        shown += piece;
    }

    m_titleCut    = shown != m_title;
    m_titleRectPx = areaPx;

    for (size_t i = 0; i < pieces.size(); i++)
    {
        hr = text.DrawString (pieces[i].c_str(), x, topPx, std::max (0.0f, leftPx + widthPx - x), heightPx, theme.CaptionForeground(), fontPx, kTitleFamily, DxuiTextHAlign::Left, DxuiTextVAlign::Center);
        IGNORE_RETURN_VALUE (hr, S_OK);

        x += widths[i];

        if (i < m_marks.size())
        {
            painter.FillCircle (x + gapPx + dotPx / 2.0f, topPx + heightPx / 2.0f, dotPx / 2.0f, theme.ErrorForeground());
            x += markPx;
        }
    }

    return std::min (widthPx, x - leftPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FitChips
//
//  The width of each chip that fits in the room, in order. Chips are left
//  out from the last until the rest fit. Returns the width they take with
//  the gap before each.
//
////////////////////////////////////////////////////////////////////////////////

float DxuiCaptionBar::FitChips (IDxuiTextRenderer & text, float roomPx, std::vector<float> & outWidthsPx) const
{
    float  padPx   = m_scaler.ToPxf (s_kChipPadDip);
    float  gapPx   = m_scaler.ToPxf (s_kChipGapDip);
    float  fontPx  = m_scaler.ToPxf (s_kChipTextDip);
    float  totalPx = 0.0f;



    outWidthsPx.clear();

    for (const DxuiTitleChip & chip : m_chips)
    {
        outWidthsPx.push_back (MeasureTitle (text, chip.text, fontPx) + padPx * 2.0f);
        totalPx += gapPx + outWidthsPx.back();
    }

    while (!outWidthsPx.empty() && totalPx > roomPx)
    {
        totalPx -= gapPx + outWidthsPx.back();
        outWidthsPx.pop_back();
    }

    return outWidthsPx.empty() ? 0.0f : totalPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetChipTopPx
//
//  The chip's top in the caption: the chip's text is centered in the chip,
//  and the chip is placed so that text's baseline is on the baseline of the
//  title, which is centered in the caption. A chip that would cross the
//  caption's edge is moved inside it, and with no font metrics the chip is
//  centered.
//
////////////////////////////////////////////////////////////////////////////////

float DxuiCaptionBar::GetChipTopPx (IDxuiTextRenderer & text, float topPx, float heightPx, float titleFontPx, float chipPx, float chipFontPx)
{
    HRESULT  hr             = S_OK;
    float    titleLinePx    = 0.0f;
    float    titleBasePx    = 0.0f;
    float    chipLinePx     = 0.0f;
    float    chipBasePx     = 0.0f;
    float    baselinePx     = 0.0f;
    float    chipTopPx      = topPx + (heightPx - chipPx) / 2.0f;



    hr = text.GetLineMetrics (titleFontPx, kTitleFamily, DxuiFontWeight::Normal, titleLinePx, titleBasePx);
    CHR (hr);

    hr = text.GetLineMetrics (chipFontPx, kTitleFamily, DxuiFontWeight::Normal, chipLinePx, chipBasePx);
    CHR (hr);

    baselinePx = topPx + (heightPx - titleLinePx) / 2.0f + titleBasePx;
    chipTopPx  = baselinePx - chipBasePx - (chipPx - chipLinePx) / 2.0f;
    chipTopPx  = std::clamp (chipTopPx, topPx, std::max (topPx, topPx + heightPx - chipPx));

Error:
    return chipTopPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintChips
//
//  Each chip that fits, after the gap that follows the title: a rounded
//  button fill, outlined and lettered in the accent for an Info chip, as
//  the disk inspector's status bar draws its chips. The chips sit where
//  their text's baseline is on the title's baseline, inside the caption.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiCaptionBar::PaintChips (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, float leftPx, float topPx, float heightPx, float titleFontPx, const std::vector<float> & widthsPx)
{
    float     gapPx   = m_scaler.ToPxf (s_kChipGapDip);
    float     chipPx  = m_scaler.ToPxf (s_kChipHeightDip);
    float     fontPx  = m_scaler.ToPxf (s_kChipTextDip);
    float     xPx     = leftPx;
    float     yPx     = GetChipTopPx (text, topPx, heightPx, titleFontPx, chipPx, fontPx);
    bool      isInfo  = false;
    uint32_t  ink     = 0;
    uint32_t  outline = 0;
    HRESULT   hr      = S_OK;
    size_t    i       = 0;



    for (i = 0; i < widthsPx.size() && i < m_chips.size(); i++)
    {
        isInfo  = m_chips[i].kind == DxuiTitleChipKind::Info;
        ink     = isInfo ? theme.Accent() : theme.CaptionForeground();
        outline = isInfo ? ink : theme.ButtonBorder();
        xPx    += gapPx;

        painter.FillRoundedRect    (xPx, yPx, widthsPx[i], chipPx, chipPx / 2.0f, theme.ButtonIdle());
        painter.OutlineRoundedRect (xPx, yPx, widthsPx[i], chipPx, chipPx / 2.0f, m_scaler.ToPxf (1.0f), outline);

        hr = text.DrawString (m_chips[i].text.c_str(), xPx, yPx, widthsPx[i], chipPx, ink, fontPx, kTitleFamily, DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        IGNORE_RETURN_VALUE (hr, S_OK);

        m_chipRectsPx.push_back (RECT { std::lround (xPx), std::lround (yPx), std::lround (xPx + widthsPx[i]), std::lround (yPx + chipPx) });
        xPx += widthsPx[i];
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MeasureTitle
//
////////////////////////////////////////////////////////////////////////////////

float DxuiCaptionBar::MeasureTitle (IDxuiTextRenderer & text, const std::wstring & value, float fontPx)
{
    float    widthPx  = 0.0f;
    float    heightPx = 0.0f;
    HRESULT  hr       = S_OK;



    if (!value.empty())
    {
        hr = text.MeasureString (value.c_str(), fontPx, kTitleFamily, widthPx, heightPx);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    return widthPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FitTitle
//
//  Part of the title cut in the middle to the room, or only the ellipsis
//  when the room is narrower than that.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiCaptionBar::FitTitle (IDxuiTextRenderer & text, const std::wstring & value, float fontPx, float roomPx)
{
    static constexpr wchar_t  kEllipsis[] = L"\x2026";



    std::wstring  fitted = value;



    if (!value.empty() && MeasureTitle (text, value, fontPx) > roomPx)
    {
        fitted = (roomPx <= MeasureTitle (text, kEllipsis, fontPx)) ? std::wstring (kEllipsis)
                                                                    : DxuiTextElide::ToWidth (text, value, fontPx, kTitleFamily, roomPx, DxuiElide::Middle);
    }

    return fitted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClassifyHit
//
//  Front-to-back walk of children: the topmost child whose bounds
//  contain the point gets to classify. Blank caption area (no child
//  consumed it) falls through to DxuiHitTestKind::Caption.
//
////////////////////////////////////////////////////////////////////////////////

DxuiHitTestKind DxuiCaptionBar::ClassifyHit (POINT clientDip) const
{
    IDxuiControl *   child      = nullptr;
    DxuiHitTestKind  kind       = DxuiHitTestKind::Caption;
    DxuiHitTestKind  childKind  = DxuiHitTestKind::None;
    RECT             rc         = {};
    size_t           n          = 0;
    size_t           i          = 0;
    bool             classified = false;



    if (IsOverIcon (clientDip))
    {
        return DxuiHitTestKind::SystemMenu;
    }

    n = GetChildCount();

    // Reverse order so visually-topmost children win. A child that reports
    // None declines the point and the walk continues past it, which is how a
    // transparent region inside a child's bounds still reads as Caption.
    //
    // `classified` rather than testing `kind`: a child may legitimately
    // answer Caption, and that has to STOP the walk like any other answer.
    for (i = n; !classified && i > 0; --i)
    {
        child = GetChild (i - 1);

        if (child != nullptr && child->IsVisible())
        {
            rc = child->GetBounds();

            if (clientDip.x >= rc.left && clientDip.x < rc.right &&
                clientDip.y >= rc.top  && clientDip.y < rc.bottom)
            {
                childKind  = child->ClassifyHit (clientDip);
                classified = (childKind != DxuiHitTestKind::None);

                if (classified)
                {
                    kind = childKind;
                }
            }
        }
    }

    return kind;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsOverIcon
//
//  The icon as Paint places it, when the caption is drawn here.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiCaptionBar::IsOverIcon (POINT clientDip) const
{
    RECT   b    = GetBounds();
    float  h    = (float) (b.bottom - b.top);
    float  pad  = h * s_kIconPadFraction;
    float  left = (float) b.left + s_kTitlePadDip;
    float  size = h - pad * 2.0f;



    if (!m_renderCaption || m_iconPixels.empty() || size <= 0.0f)
    {
        return false;
    }

    return clientDip.x >= left && clientDip.x < left + size && clientDip.y >= b.top && clientDip.y < b.bottom;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetReservedWidthDip
//
//  What the caption keeps for everything but the title and the accessory:
//  the system buttons, and the icon with the padding around it. A consumer
//  sizing its accessory subtracts this from the caption width.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiCaptionBar::GetReservedWidthDip() const
{
    constexpr int  kIconAndPadDip = 56;



    int  buttons = (m_minBtn ? 1 : 0) + (m_maxBtn ? 1 : 0) + (m_closeBtn ? 1 : 0);



    return buttons * kButtonWidthDip + kIconAndPadDip;
}