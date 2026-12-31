#include "Pch.h"

#include "CassoExplorer/Window/DriveSuiteSegments.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSegments::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuiteSegments::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSegments::Paint
//
//  The segments are a whole number of pixels wide with equal gaps; the pixels
//  left over go to the last segment.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuiteSegments::Paint (IDxuiPainter & painter, IDxuiTextRenderer & /*text*/, const IDxuiTheme & theme)
{
    RECT   bounds = GetBounds();
    int    count  = (int) m_states.size();
    int    gap    = (std::max) (1, m_scaler.ToPx ((int) kGapDip));
    int    width  = bounds.right - bounds.left;
    int    height = bounds.bottom - bounds.top;
    int    each   = (count > 0) ? (width - gap * (count - 1)) / count : 0;
    float  radius = m_scaler.ToPxf (kRadiusDip);
    int    x      = bounds.left;
    int    w      = 0;



    if (!IsVisible() || each <= 0 || height <= 0)
    {
        return;
    }

    for (int index = 0; index < count; index++)
    {
        w = (index == count - 1) ? (int) bounds.right - x : each;

        painter.FillRoundedRect ((float) x, (float) bounds.top, (float) w, (float) height, radius, m_fade.GetColor ((size_t) index, GetColor (m_states[(size_t) index], theme)));

        if (m_states[(size_t) index] == DriveSuiteStepState::Waiting)
        {
            painter.OutlineRoundedRect ((float) x, (float) bounds.top, (float) w, (float) height, radius, 1.0f, theme.Border());
        }

        x += each + gap;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSegments::GetColor
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DriveSuiteSegments::GetColor (DriveSuiteStepState state, const IDxuiTheme & theme)
{
    uint32_t  argb = theme.ControlBackground();



    switch (state)
    {
        case DriveSuiteStepState::Waiting: argb = theme.ControlBackground();                                       break;
        case DriveSuiteStepState::Running: argb = theme.Accent();                                                  break;
        case DriveSuiteStepState::Passed:  argb = DriveTestTreeModel::GetHealthColor (DriveHealth::Good, theme);    break;
        case DriveSuiteStepState::Warning: argb = DriveTestTreeModel::GetHealthColor (DriveHealth::Warning, theme); break;
        case DriveSuiteStepState::Failed:  argb = DriveTestTreeModel::GetHealthColor (DriveHealth::Bad, theme);     break;
        case DriveSuiteStepState::Skipped: argb = theme.ForegroundDisabled();                                      break;
    }

    return argb;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSegments::GetDotColor
//
//  A waiting step's segment is the background color with an outline. Its dot
//  has no outline, so it is gray.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DriveSuiteSegments::GetDotColor (DriveSuiteStepState state, const IDxuiTheme & theme)
{
    return (state == DriveSuiteStepState::Waiting) ? theme.ForegroundDisabled() : GetColor (state, theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSegments::GetTextColor
//
//  The dot's green is too dark for text, so a step that passed has the
//  brighter green a good speed has.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DriveSuiteSegments::GetTextColor (DriveSuiteStepState state, const IDxuiTheme & theme)
{
    return (state == DriveSuiteStepState::Passed) ? DriveTestTreeModel::GetReadColor (theme) : GetDotColor (state, theme);
}
