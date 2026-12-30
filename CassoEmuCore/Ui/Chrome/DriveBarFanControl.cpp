#include "Pch.h"

#include "DriveBarFanControl.h"
#include "Core/UnicodeSymbols.h"
#include "DriveWidget.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFanControl::CutName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveBarFanControl::CutName (const std::wstring & name, size_t maxChars)
{
    std::wstring  cut = name;



    if (maxChars > 1 && name.size() > maxChars)
    {
        cut  = name.substr (0, maxChars - 1);
        cut += s_kchEllipsis;
    }

    return cut;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFanControl::Layout
//
//  The shell places the slots through the fan, so only the bounds are
//  stored here.
//
////////////////////////////////////////////////////////////////////////////////

void DriveBarFanControl::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    m_scaler = scaler;
    SetBounds (boundsDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFanControl::Paint
//
//  Each class's box, then its fan drives, cropped above the widget while
//  they slide out from behind it, then the widget, so the widget is in front
//  of them.
//
////////////////////////////////////////////////////////////////////////////////

void DriveBarFanControl::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & dxuiTheme)
{
    HRESULT             hr     = S_OK;
    const CassoTheme  & theme  = static_cast<const CassoTheme &> (dxuiTheme);
    float               radius = (float) m_scaler.ToPx (kPanelRadiusPx);
    RECT                bounds = GetBounds();



    _ASSERTE (dynamic_cast<const CassoTheme *> (&dxuiTheme) != nullptr);

    // Nothing is drawn outside the bounds: a sliding bar's lower part is
    // under the //c's switch strip.
    painter.PushClipRect ((float) bounds.left, (float) bounds.top, (float) (bounds.right - bounds.left), (float) (bounds.bottom - bounds.top));
    hr = text.PushClipRect ((float) bounds.left, (float) bounds.top, (float) (bounds.right - bounds.left), (float) (bounds.bottom - bounds.top));
    IGNORE_RETURN_VALUE (hr, S_OK);

    if (!IsRectEmpty (&m_recorderPanel))
    {
        float  w = (float) (m_recorderPanel.right  - m_recorderPanel.left);
        float  h = (float) (m_recorderPanel.bottom - m_recorderPanel.top);

        painter.FillRoundedRect    ((float) m_recorderPanel.left, (float) m_recorderPanel.top, w, h, radius, theme.dropdownBg);
        painter.OutlineRoundedRect ((float) m_recorderPanel.left, (float) m_recorderPanel.top, w, h, radius, 1.0f, theme.dropdownBorder);
    }

    for (int c = 0; c < m_fan.GetClassCount() && c < (int) m_views.size(); c++)
    {
        RECT   panel   = m_fan.GetPanelRect (c);
        RECT   head    = m_fan.GetSlotRect (c, 0);
        float  w       = (float) (panel.right  - panel.left);
        float  h       = (float) (panel.bottom - panel.top);
        bool   sliding = m_fan.IsClassOpen (c) && m_fan.GetFanProgress() < 1.0f;



        painter.FillRoundedRect    ((float) panel.left, (float) panel.top, w, h, radius, theme.dropdownBg);
        painter.OutlineRoundedRect ((float) panel.left, (float) panel.top, w, h, radius, 1.0f, theme.dropdownBorder);

        if (sliding)
        {
            painter.PushClipRect ((float) panel.left, (float) panel.top, w, (float) (head.top - panel.top));
            hr = text.PushClipRect ((float) panel.left, (float) panel.top, w, (float) (head.top - panel.top));
            IGNORE_RETURN_VALUE (hr, S_OK);
        }

        for (int i = (int) m_views[(size_t) c].size() - 1; i >= 1; i--)
        {
            if (i < m_fan.GetEntryCount (c) && m_fan.IsSlotShown (c, i) && !m_views[(size_t) c][(size_t) i].diskII)
            {
                PaintEntry (painter, text, theme, m_fan.GetSlotRect (c, i), m_views[(size_t) c][(size_t) i],
                            c == m_hoverClass && i == m_hoverEntry);
            }
        }

        if (sliding)
        {
            painter.PopClipRect();
            hr = text.PopClipRect();
            IGNORE_RETURN_VALUE (hr, S_OK);
        }

        if (!m_views[(size_t) c].empty() && !m_views[(size_t) c][0].diskII)
        {
            PaintEntry (painter, text, theme, head, m_views[(size_t) c][0], c == m_hoverClass && m_hoverEntry == 0);
        }

        if (m_fan.GetEntryCount (c) > 1 && !m_fan.IsClassOpen (c))
        {
            PaintArrow (painter, theme, head, panel);
        }
    }

    m_focusOutline.Layout (GetFocusRect(), m_scaler);
    m_focusOutline.Paint  (painter, text, dxuiTheme);

    painter.PopClipRect();
    hr = text.PopClipRect();
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFanControl::GetFocusRect
//
//  A drive in a fan that is sliding open gets its outline once it is clear of
//  the widget it slides out from behind.
//
////////////////////////////////////////////////////////////////////////////////

RECT DriveBarFanControl::GetFocusRect() const
{
    RECT  rc       = {};
    int   c        = m_focusedStop.driveClass;
    int   entry    = m_focusedStop.entry;
    bool  hasView  = c >= 0 && c < (int) m_views.size() && entry >= 0 && entry < (int) m_views[(size_t) c].size();
    bool  isDiskII = hasView && m_views[(size_t) c][(size_t) entry].diskII;



    if (!m_fan.IsStopShown (m_focusedStop))
    {
        return rc;
    }

    if (m_focusedStop.isArrow)
    {
        RECT  slot  = m_fan.GetSlotRect  (c, 0);
        RECT  panel = m_fan.GetPanelRect (c);
        int   half  = m_scaler.ToPx (kArrowHalfPx);
        int   cx    = (slot.right + panel.right) / 2;
        int   cy    = (slot.top + slot.bottom) / 2;

        rc = { cx - half, cy - half, cx + half, cy + half };
    }
    else if (!isDiskII)
    {
        rc = m_fan.GetSlotRect (c, entry);

        if (entry > 0 && rc.bottom > m_fan.GetRowTop())
        {
            rc = {};
        }
    }

    return rc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFanControl::PaintEntry
//
//  The drive's name level with the image's name, its form factor and
//  capacity bottom aligned with the rail, the image's name centered over the
//  band, and the rail lit in the middle while the drive is busy.
//
////////////////////////////////////////////////////////////////////////////////

void DriveBarFanControl::PaintEntry (
    IDxuiPainter             & painter,
    IDxuiTextRenderer        & text,
    const CassoTheme         & theme,
    const RECT               & slot,
    const DriveBarEntryView  & view,
    bool                       hovered)
{
    HRESULT  hr       = S_OK;
    int      bandX    = slot.left + m_scaler.ToPx (m_captionWidthDip + kCaptionGapXPx);
    int      bandW    = m_scaler.ToPx (kBodyWidthPx);
    int      nameH    = m_scaler.ToPx (kNameHeightPx);
    int      railTop  = slot.top + nameH + m_scaler.ToPx (kBarGapPx);
    int      railH    = m_scaler.ToPx (kBarHeightPx);
    int      capH     = m_scaler.ToPx (kCaptionHeightPx);
    float    scale    = m_scaler.ToPxf (1.0f);



    if (hovered)
    {
        painter.FillRect ((float) bandX, (float) slot.top, (float) bandW, (float) (railTop + railH - slot.top), theme.buttonHover);
    }

    painter.FillRect ((float) bandX, (float) railTop, (float) bandW, (float) railH, theme.ledIdle);
    painter.FillRect ((float) bandX, (float) railTop, (float) bandW, (float) railH, DxuiColor::ScaleAlpha (theme.driveLabel, kIdleRailAlpha));

    if (!view.name.empty())
    {
        float    coreHalf = (float) m_scaler.ToPx (DriveWidget::kCompactBarCoreHalfPx);
        float    cx       = (float) bandX + coreHalf + std::clamp (view.head, 0.0f, 1.0f) * ((float) bandW - 2.0f * coreHalf);
        float    cy       = (float) railTop + (float) railH * 0.5f;
        int64_t  nowMs    = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                                std::chrono::steady_clock::now().time_since_epoch()).count();

        DriveWidget::PaintHeadCore (painter, theme, cx, cy, coreHalf, (float) railH, view.busy, view.lastActiveMs, nowMs);
    }

    hr = text.DrawString (view.title.c_str(),
                          (float) slot.left,
                          (float) slot.top,
                          (float) m_scaler.ToPx (m_captionWidthDip),
                          (float) nameH,
                          theme.driveLabel,
                          kCaptionFontDip * scale,
                          DxuiTheme::kBodyFace,
                          DxuiTextRenderer::HAlign::Left,
                          DxuiTextRenderer::VAlign::Center);
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = text.DrawString (view.detail.c_str(),
                          (float) slot.left,
                          (float) (railTop + railH - capH + m_scaler.ToPx (2)),
                          (float) m_scaler.ToPx (m_captionWidthDip),
                          (float) capH,
                          theme.dropdownAccel,
                          kCaptionFontDip * scale,
                          DxuiTheme::kBodyFace,
                          DxuiTextRenderer::HAlign::Left,
                          DxuiTextRenderer::VAlign::Bottom);
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = text.DrawString (view.name.empty() ? L"(empty)" : CutName (view.name, kMaxNameChars).c_str(),
                          (float) bandX,
                          (float) slot.top,
                          (float) bandW,
                          (float) nameH,
                          view.name.empty() ? theme.dropdownAccel : theme.driveLabel,
                          kNameFontDip * scale,
                          DxuiTheme::kBodyFace,
                          DxuiTextRenderer::HAlign::Center,
                          DxuiTextRenderer::VAlign::Center);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFanControl::PaintArrow
//
//  An up arrow in the room at the right of a closed class's box, centered
//  on the widget's height, marking the drives that fan out above it.
//
////////////////////////////////////////////////////////////////////////////////

void DriveBarFanControl::PaintArrow (IDxuiPainter & painter, const CassoTheme & theme, const RECT & slot, const RECT & panel)
{
    float  half  = (float) m_scaler.ToPx (kArrowHalfPx);
    float  cx    = (float) (slot.right + panel.right) * 0.5f;
    float  cy    = (float) (slot.top + slot.bottom) * 0.5f;
    float  thick = std::max (1.0f, m_scaler.ToPxf (1.0f) * 1.5f);



    painter.DrawLine (cx - half, cy + half * 0.5f, cx, cy - half * 0.5f, thick, theme.dropdownAccel);
    painter.DrawLine (cx, cy - half * 0.5f, cx + half, cy + half * 0.5f, thick, theme.dropdownAccel);
}
