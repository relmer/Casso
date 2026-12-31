#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/DriveTestView.h"

class DriveSpeedChart;
class DriveSpeedGauge;





////////////////////////////////////////////////////////////////////////////////
//
//  SpeedTestView
//
//  The speed test: the latest reading, a gauge, a chart of the last minute, the
//  lowest and highest speeds, and once the test has a result, that it can be
//  stopped.
//
////////////////////////////////////////////////////////////////////////////////

class SpeedTestView : public DriveTestView
{
public:
    using DriveTestView::DriveTestView;

    void  CreateResults () override;
    void  PlaceResults  (int left, int right, int top) override;
    bool  Apply         (const DriveTestPageModel & model) override;

private:
    void  AddReadings (const DriveTestPageModel & model);

    DxuiLabel        * m_rpm     = nullptr;
    DriveSpeedGauge  * m_gauge   = nullptr;
    DriveSpeedChart  * m_chart   = nullptr;
    DxuiLabel        * m_summary = nullptr;
    DxuiLabel        * m_notice  = nullptr;
    int64_t            m_lastMs  = -1;
};
