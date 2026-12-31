#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DriveSuite.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSegments
//
//  The full suite's progress: a segment for each step, in the order of the
//  plan, filled in the color of its state. A step waiting to run is empty, the
//  one running is the accent color, and a step that ended is the color of its
//  result. A segment whose color changes fades to it.
//
////////////////////////////////////////////////////////////////////////////////

class DriveSuiteSegments : public IDxuiControl
{
public:
    static constexpr float  kGapDip    = 3.0f;
    static constexpr float  kRadiusDip = 2.0f;

    void  SetStates (const std::vector<DriveSuiteStepState> & states) { m_states = states; }

    void  Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

    static uint32_t  GetColor     (DriveSuiteStepState state, const IDxuiTheme & theme);

    //  The colors of a step's dot and of its result in words, on the page's
    //  background.
    static uint32_t  GetDotColor  (DriveSuiteStepState state, const IDxuiTheme & theme);
    static uint32_t  GetTextColor (DriveSuiteStepState state, const IDxuiTheme & theme);

private:
    DxuiDpiScaler                     m_scaler;
    std::vector<DriveSuiteStepState>  m_states;
    DxuiColorFade                     m_fade;
};
