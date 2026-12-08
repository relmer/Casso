#include "Pch.h"

#include "Widgets/DxuiProgressBar.h"

#include "Render/IDxuiPainter.h"
#include "Theme/DxuiTheme.h"
#include "Theme/IDxuiTheme.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiProgressBar::SetState
//
//  Entering Indeterminate restarts the animation at the next tick.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiProgressBar::SetState (State state)
{
    if (state == State::Indeterminate && m_state != State::Indeterminate)
    {
        m_startMs = -1;
    }

    m_state = state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiProgressBar::SetProgress
//
//  Clamps the value to [0, 1]. A NaN reads as 0.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiProgressBar::SetProgress (float zeroToOne)
{
    if (!(zeroToOne > 0.0f))
    {
        zeroToOne = 0.0f;
    }

    m_progress = std::min (zeroToOne, 1.0f);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiProgressBar::GetBlockSpan
//
//  The block travels from fully left of the track to fully right of it in
//  kSweepMs, then starts over. The span returned is the part inside the
//  track, so its width is 0 at the ends of a pass.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiProgressBar::GetBlockSpan (
    float     trackLeft,
    float     trackWidth,
    int64_t   elapsedMs,
    float   & outLeft,
    float   & outWidth)
{
    float  blockW = trackWidth * kBlockFraction;
    float  t      = 0.0f;
    float  left   = 0.0f;
    float  right  = 0.0f;



    if (elapsedMs < 0)
    {
        elapsedMs = 0;
    }

    t     = (float) (elapsedMs % kSweepMs) / (float) kSweepMs;
    left  = trackLeft - blockW + t * (trackWidth + blockW);
    right = left + blockW;

    left  = std::max (left,  trackLeft);
    right = std::min (right, trackLeft + trackWidth);

    outLeft  = left;
    outWidth = std::max (0.0f, right - left);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiProgressBar::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DxuiProgressBar::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiProgressBar::Tick
//
//  Records the time for the indeterminate animation. The first tick in that
//  state starts it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiProgressBar::Tick (int64_t nowMs)
{
    m_nowMs = nowMs;

    if (m_state == State::Indeterminate && m_startMs < 0)
    {
        m_startMs = nowMs;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiProgressBar::Paint
//
//  The track in the theme's divider color, then the fill or the moving
//  block over it, with the control corner radius held to half the height.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiProgressBar::Paint (IDxuiPainter & painter, IDxuiTextRenderer & /*text*/, const IDxuiTheme & theme)
{
    constexpr float  kHalf    = 0.5f;
    RECT             bounds   = GetBounds();
    float            x        = (float) bounds.left;
    float            y        = (float) bounds.top;
    float            w        = (float) (bounds.right  - bounds.left);
    float            h        = (float) (bounds.bottom - bounds.top);
    float            radius   = std::min (m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip), h * kHalf);
    float            fillX    = x;
    float            fillW    = 0.0f;
    uint32_t         fillArgb = theme.Accent();



    if (m_state == State::Idle || !IsVisible() || w <= 0.0f || h <= 0.0f)
    {
        return;
    }

    painter.FillRoundedRect (x, y, w, h, radius, theme.Divider());

    switch (m_state)
    {
    case State::Indeterminate:
        GetBlockSpan (x, w, m_startMs < 0 ? 0 : m_nowMs - m_startMs, fillX, fillW);
        break;

    case State::Failed:
        fillW    = w * m_progress;
        fillArgb = theme.ErrorForeground();
        break;

    default:
        fillW = w * m_progress;
        break;
    }

    if (fillW > 0.0f)
    {
        painter.FillRoundedRect (fillX, y, fillW, h, std::min (radius, fillW * kHalf), fillArgb);
    }
}
