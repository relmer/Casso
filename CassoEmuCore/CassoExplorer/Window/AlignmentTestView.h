#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/DriveTestView.h"

class DriveAlignmentChart;





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTestView
//
//  The alignment test: a line for each finding, with a dot and a word for its
//  health, and the charts of the reads.
//
////////////////////////////////////////////////////////////////////////////////

class AlignmentTestView : public DriveTestView
{
public:
    using DriveTestView::DriveTestView;

    void  CreateResults () override;
    void  PlaceResults  (int left, int right, int top) override;
    bool  Apply         (const DriveTestPageModel & model) override;

private:
    struct Line
    {
        DriveHealth      health = {};
        DxuiStatusDot  * dot    = nullptr;
        DxuiLabel      * word   = nullptr;
        DxuiLabel      * text   = nullptr;
    };

    std::array<Line, AlignmentResult::kFindingCount>    m_lines = {};
    DriveAlignmentChart                               * m_chart = nullptr;
};
