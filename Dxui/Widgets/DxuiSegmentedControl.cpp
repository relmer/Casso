#include "Pch.h"
#include "Theme/DxuiTheme.h"

#include "DxuiSegmentedControl.h"

#include "Core/DxuiAnimation.h"
#include "Core/DxuiSystemSettings.h"
#include "Theme/DxuiColor.h"





static constexpr float  s_kPillInsetDip = 2.0f;
static constexpr float  s_kSegmentPadDip = 14.0f;   // a label's clearance from its segment's ends
static constexpr float  s_kRingGapDip   = 2.0f;
static constexpr float  s_kRingDip      = 1.0f;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::DxuiSegmentedControl
//
////////////////////////////////////////////////////////////////////////////////

DxuiSegmentedControl::DxuiSegmentedControl()
{
    m_focusable         = true;
    m_animationsEnabled = DxuiSystemSettings::Instance().AreAnimationsEnabled();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::MeasureSegments
//
//  Each segment's width at its label: the label, its badge and gap, and a pad
//  on both sides between the text and the pill's rounded ends.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiSegmentedControl::MeasureSegments()
{
    m_naturalDip.assign (m_labels.size(), 0.0f);
    m_totalDip = 0.0f;

    for (size_t i = 0; i < m_labels.size(); i++)
    {
        float    widthDip = 0.0f;
        HRESULT  hr       = DxuiTextRenderer::MeasureLineDip (m_labels[i].c_str(), kLabelFontDip, DxuiTheme::kBodyFace, DxuiFontWeight::Normal, widthDip);

        IGNORE_RETURN_VALUE (hr, S_OK);

        if (!m_badges[i].empty())
        {
            widthDip += s_kBadgeGapDip + s_kBadgeDip;
        }

        m_naturalDip[i] = widthDip + 2.0f * s_kSegmentPadDip;
        m_totalDip     += m_naturalDip[i];
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::GetMinWidthPx
//
//  Every segment at its label's width, and the inset on both sides.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiSegmentedControl::GetMinWidthPx (const DxuiDpiScaler & scaler) const
{
    return (int) std::ceil (scaler.ToPxf (m_totalDip + 2.0f * s_kPillInsetDip));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::SetSegments
//
////////////////////////////////////////////////////////////////////////////////

void DxuiSegmentedControl::SetSegments (std::vector<std::wstring> labels)
{
    m_labels    = std::move (labels);
    m_isSegmentEnabled.assign (m_labels.size(), true);
    m_badges.assign (m_labels.size(), std::wstring());
    m_badgeSeverities.assign (m_labels.size(), DxuiSeverity::Info);
    m_selected  = m_labels.empty() ? -1 : 0;
    m_hover     = -1;
    m_pressed   = -1;
    m_pillPos   = 0.0f;
    m_isSliding = false;

    MeasureSegments();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::SetSegmentEnabled
//
////////////////////////////////////////////////////////////////////////////////

void DxuiSegmentedControl::SetSegmentEnabled (int index, bool isEnabled)
{
    if (index >= 0 && index < static_cast<int> (m_isSegmentEnabled.size()))
    {
        m_isSegmentEnabled[static_cast<size_t> (index)] = isEnabled;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::IsSegmentEnabled
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiSegmentedControl::IsSegmentEnabled (int index) const
{
    return index >= 0 && index < static_cast<int> (m_isSegmentEnabled.size()) && m_isSegmentEnabled[static_cast<size_t> (index)];
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::FindEnabled
//
//  The first enabled segment from `from` on in the direction of `step`, or
//  -1 when none is.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiSegmentedControl::FindEnabled (int from, int step) const
{
    int  found = -1;



    for (int i = from; found < 0 && i >= 0 && i < static_cast<int> (m_labels.size()); i += step)
    {
        found = IsSegmentEnabled (i) ? i : -1;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::SetSelected
//
//  Clamped to the segments. The change callback is not raised: the host
//  made the change.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiSegmentedControl::SetSelected (int index, bool isAnimated)
{
    int  count = static_cast<int> (m_labels.size());



    if (count > 0)
    {
        index = std::clamp (index, 0, count - 1);

        if (index != m_selected)
        {
            m_selected = index;

            if (isAnimated)
            {
                StartSlide();
            }
            else
            {
                m_pillPos   = static_cast<float> (index);
                m_isSliding = false;
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::StartSlide
//
//  The slide starts from wherever the pill is, so a second click during a
//  slide turns the pill around rather than jumping it. Its clock starts at
//  the next Tick, since input handlers have no frame time.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiSegmentedControl::StartSlide()
{
    if (m_animationsEnabled)
    {
        m_slideFrom    = m_pillPos;
        m_slideStartMs = -1;
        m_isSliding    = m_pillPos != static_cast<float> (m_selected);
    }
    else
    {
        m_pillPos   = static_cast<float> (m_selected);
        m_isSliding = false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::Tick
//
////////////////////////////////////////////////////////////////////////////////

void DxuiSegmentedControl::Tick (int64_t nowMs)
{
    float  t = 0.0f;



    if (m_isSliding)
    {
        DxuiFrameRequest::NoteNow();

        if (m_slideStartMs < 0)
        {
            m_slideStartMs = nowMs;
        }

        t = static_cast<float> (nowMs - m_slideStartMs) / static_cast<float> (kSlideMs);

        if (t >= 1.0f)
        {
            m_pillPos   = static_cast<float> (m_selected);
            m_isSliding = false;
        }
        else
        {
            m_pillPos = m_slideFrom + (static_cast<float> (m_selected) - m_slideFrom) * DxuiAnimation::ApplyEase (DxuiTweenEase::EaseInOut, std::max (t, 0.0f));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::GetSegmentWidth
//
//  In pixels. The segments split the capsule inside the pill's inset evenly
//  when the widest label fits in its share. Otherwise each has its label's
//  width and an even share of what is left, or less than its label's width in
//  a control narrower than GetMinWidthPx.
//
////////////////////////////////////////////////////////////////////////////////

float DxuiSegmentedControl::GetSegmentWidth (size_t index) const
{
    float  count  = static_cast<float> (m_naturalDip.size());
    float  inner  = (std::max) (0.0f, static_cast<float> (m_boundsDip.right - m_boundsDip.left) - 2.0f * m_scaler.ToPxf (s_kPillInsetDip));
    float  total  = m_scaler.ToPxf (m_totalDip);
    float  widest = 0.0f;
    float  width  = 0.0f;



    if (index >= m_naturalDip.size())
    {
        return 0.0f;
    }

    widest = m_scaler.ToPxf (*std::max_element (m_naturalDip.begin(), m_naturalDip.end()));
    width  = m_scaler.ToPxf (m_naturalDip[index]);

    if (widest <= inner / count)
    {
        width = inner / count;
    }
    else if (total <= inner)
    {
        width += (inner - total) / count;
    }
    else
    {
        width *= inner / total;
    }

    return width;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::GetSegmentSpan
//
////////////////////////////////////////////////////////////////////////////////

DxuiSegmentedControl::Span DxuiSegmentedControl::GetSegmentSpan (float position) const
{
    size_t  first    = static_cast<size_t> ((std::max) (0.0f, std::floor (position)));
    float   fraction = (std::max) (0.0f, position - static_cast<float> (first));
    float   next     = GetSegmentWidth (first + 1);
    Span    span;



    span.left  = static_cast<float> (m_boundsDip.left) + m_scaler.ToPxf (s_kPillInsetDip);
    span.width = GetSegmentWidth (first);

    for (size_t i = 0; i < first; i++)
    {
        span.left += GetSegmentWidth (i);
    }

    if (fraction > 0.0f)
    {
        span.left  += span.width * fraction;
        span.width += (next - span.width) * fraction;
    }

    return span;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::HitTest
//
//  The segment under a point, enabled or not, or -1. A disabled control is
//  transparent to the mouse.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiSegmentedControl::HitTest (int x, int y) const
{
    int  hit = -1;



    if (m_enabled && GetSegmentWidth (0) > 0.0f &&
        x >= m_boundsDip.left && x < m_boundsDip.right && y >= m_boundsDip.top && y < m_boundsDip.bottom)
    {
        for (hit = 0; hit + 1 < static_cast<int> (m_labels.size()); hit++)
        {
            if (static_cast<float> (x) < GetSegmentSpan (static_cast<float> (hit + 1)).left)
            {
                break;
            }
        }
    }

    return hit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::SetMouseHover
//
////////////////////////////////////////////////////////////////////////////////

void DxuiSegmentedControl::SetMouseHover (int x, int y)
{
    m_hover = HitTest (x, y);

    if (m_pressed >= 0 && m_pressed != m_hover)
    {
        m_pressed = -1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::OnLButtonDown
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiSegmentedControl::OnLButtonDown (int x, int y)
{
    int  hit = HitTest (x, y);



    if (IsSegmentEnabled (hit))
    {
        m_pressed = hit;
    }

    return hit >= 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::OnLButtonUp
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiSegmentedControl::OnLButtonUp (int x, int y)
{
    int   hit      = HitTest (x, y);
    bool  consumed = m_pressed >= 0 && hit == m_pressed;



    m_pressed = -1;

    if (consumed)
    {
        Commit (hit);
    }

    return consumed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::OnKey
//
//  Left and Right move to the next enabled segment and stop at the ends, as
//  a radio group's arrows do across two choices; Home and End go to the
//  enabled segments nearest the ends.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiSegmentedControl::OnKey (WPARAM vk)
{
    int   count   = static_cast<int> (m_labels.size());
    int   next    = m_selected;
    bool  handled = m_enabled && m_focused && count > 0;



    if (handled)
    {
        switch (vk)
        {
            case VK_LEFT:  next = FindEnabled (m_selected - 1, -1); break;
            case VK_RIGHT: next = FindEnabled (m_selected + 1, 1);  break;
            case VK_HOME:  next = FindEnabled (0, 1);               break;
            case VK_END:   next = FindEnabled (count - 1, -1);      break;
            default:       handled = false;                         break;
        }
    }

    if (handled && next >= 0)
    {
        Commit (next);
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::Commit
//
////////////////////////////////////////////////////////////////////////////////

void DxuiSegmentedControl::Commit (int newIndex)
{
    if (newIndex != m_selected)
    {
        m_selected = newIndex;
        StartSlide();

        if (m_change)
        {
            m_change (newIndex);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DxuiSegmentedControl::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsDip);
    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::Paint
//
//  The capsule, a hover fill in an unselected segment, the pill at its
//  position, then the labels over both: the selected one in the body color
//  and the rest muted.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiSegmentedControl::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    constexpr float  s_kPressedScale = 0.85f;



    HRESULT  hr      = S_OK;
    float    left    = static_cast<float> (m_boundsDip.left);
    float    top     = static_cast<float> (m_boundsDip.top);
    float    width   = static_cast<float> (m_boundsDip.right  - m_boundsDip.left);
    float    height  = static_cast<float> (m_boundsDip.bottom - m_boundsDip.top);
    float    inset   = m_scaler.ToPxf (s_kPillInsetDip);
    Span     span;
    float    inner   = height - 2.0f * inset;
    float    ringGap = m_scaler.ToPxf (s_kRingGapDip);
    float    fontPx  = m_scaler.ToPxf (kLabelFontDip);
    int      i       = 0;



    if (width > 0.0f && height > 0.0f && GetSegmentWidth (0) > 0.0f)
    {
        painter.FillRoundedRect    (left, top, width, height, height / 2.0f, theme.BackgroundElevated());
        painter.OutlineRoundedRect (left, top, width, height, height / 2.0f, m_scaler.ToPxf (s_kRingDip), theme.ButtonBorder());

        if (m_hover >= 0 && m_hover != m_selected && m_enabled && IsSegmentEnabled (m_hover))
        {
            span = GetSegmentSpan (static_cast<float> (m_hover));
            painter.FillRoundedRect (span.left, top + inset, span.width, inner, inner / 2.0f,
                                     m_pressed == m_hover ? DxuiColor::Darken (theme.HoverBackground(), s_kPressedScale) : theme.HoverBackground());
        }

        if (m_selected >= 0)
        {
            span = GetSegmentSpan (m_pillPos);
            painter.FillRoundedRect (span.left, top + inset, span.width, inner, inner / 2.0f,
                                     m_enabled ? theme.SelectionBackground() : theme.ButtonIdle());
        }

        for (i = 0; i < static_cast<int> (m_labels.size()); i++)
        {
            uint32_t  color = (!m_enabled || !IsSegmentEnabled (i)) ? theme.ForegroundDisabled()
                            : (i == m_selected || i == m_hover) ? theme.Foreground()
                            : theme.ForegroundMuted();

            span = GetSegmentSpan (static_cast<float> (i));

            if (i < static_cast<int> (m_badges.size()) && !m_badges[static_cast<size_t> (i)].empty())
            {
                PaintBadgedLabel (painter, text, theme, i, span.left, top, span.width, height, color, fontPx);
                continue;
            }

            hr = text.DrawString (m_labels[static_cast<size_t> (i)].c_str(),
                                  span.left, top,
                                  span.width, height,
                                  color, fontPx, DxuiTheme::kBodyFace,
                                  DxuiTextHAlign::Center, DxuiTextVAlign::Center);
            IGNORE_RETURN_VALUE (hr, S_OK);
        }

        if (m_focused && IsFocusCueVisible())
        {
            painter.OutlineRoundedRect (left - ringGap, top - ringGap, width + 2.0f * ringGap, height + 2.0f * ringGap,
                                        height / 2.0f + ringGap, m_scaler.ToPxf (s_kRingDip), theme.FocusRing());
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::PaintBadgedLabel
//
//  The label, a gap, and the count badge, centered together in the segment.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiSegmentedControl::PaintBadgedLabel (
    IDxuiPainter       & painter,
    IDxuiTextRenderer  & text,
    const IDxuiTheme   & theme,
    int                  index,
    float                left,
    float                top,
    float                width,
    float                height,
    uint32_t             color,
    float                fontPx)
{
    HRESULT               hr      = S_OK;
    const std::wstring  & label   = m_labels[static_cast<size_t> (index)];
    const std::wstring  & count   = m_badges[static_cast<size_t> (index)];
    float                 badgeH  = m_scaler.ToPxf (s_kBadgeDip);
    float                 gap     = m_scaler.ToPxf (s_kBadgeGapDip);
    float                 labelW  = 0.0f;
    float                 labelH  = 0.0f;
    float                 badgeW  = DxuiSeverityBadge::GetCountWidth (text, count, badgeH);
    float                 start   = 0.0f;



    text.MeasureString (label.c_str(), fontPx, DxuiTheme::kBodyFace, labelW, labelH);
    start = left + (std::max) (0.0f, (width - labelW - gap - badgeW) / 2.0f);

    hr = text.DrawString (label.c_str(), start, top, labelW + 1.0f, height, color, fontPx, DxuiTheme::kBodyFace, DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    IGNORE_RETURN_VALUE (hr, S_OK);

    DxuiSeverityBadge::DrawCount (painter, text, m_badgeSeverities[static_cast<size_t> (index)], count, start + labelW + gap, top + height / 2.0f, badgeH, theme, m_badgeErrorArgb);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::SetBadge
//
////////////////////////////////////////////////////////////////////////////////

void DxuiSegmentedControl::SetBadge (int index, const std::wstring & count, DxuiSeverity severity, uint32_t errorArgb)
{
    if (index >= 0 && index < static_cast<int> (m_badges.size()))
    {
        m_badges[static_cast<size_t> (index)]          = count;
        m_badgeSeverities[static_cast<size_t> (index)] = severity;
        m_badgeErrorArgb                               = errorArgb;

        MeasureSegments();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::OnMouse
//
//  A move is handled only when it changes the hovered or armed segment, so
//  the window repaints at once without swallowing moves other controls use.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiSegmentedControl::OnMouse (const DxuiMouseEvent & ev)
{
    int   prevHover   = m_hover;
    int   prevPressed = m_pressed;
    bool  isLeft      = ev.button == DxuiMouseButton::Left;
    bool  handled     = false;



    switch (ev.kind)
    {
        case DxuiMouseEventKind::Move:
            SetMouseHover (ev.positionDip.x, ev.positionDip.y);
            handled = m_hover != prevHover || m_pressed != prevPressed;
            break;

        case DxuiMouseEventKind::Down:
            handled = isLeft && OnLButtonDown (ev.positionDip.x, ev.positionDip.y);
            break;

        case DxuiMouseEventKind::Up:
            handled = isLeft && OnLButtonUp (ev.positionDip.x, ev.positionDip.y);
            break;

        default:
            break;
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::OnKey
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiSegmentedControl::OnKey (const DxuiKeyEvent & ev)
{
    return ev.kind == DxuiKeyEventKind::Down && OnKey (ev.vk);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl::GetAccessibleName
//
//  The selected segment's label.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiSegmentedControl::GetAccessibleName() const
{
    return (m_selected >= 0) ? m_labels[static_cast<size_t> (m_selected)] : std::wstring();
}
