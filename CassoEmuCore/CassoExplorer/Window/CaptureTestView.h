#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/DriveTestView.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureTestView
//
//  A raw track capture: the track and quarter to read, and the button that saves
//  the captured track.
//
////////////////////////////////////////////////////////////////////////////////

class CaptureTestView : public DriveTestView
{
public:
    using DriveTestView::DriveTestView;

    static constexpr int  kTrackWidthDip = 140;

    void  CreateSettings () override;
    int   PlaceSettings  (int left, int right, int top) override;
    void  CreateResults  () override;
    void  PlaceResults   (int left, int right, int top) override;
    bool  Apply          (const DriveTestPageModel & model) override;

private:
    DxuiLabel             * m_label   = nullptr;
    DxuiComboBox          * m_track   = nullptr;
    DxuiSegmentedControl  * m_quarter = nullptr;
    DxuiButton            * m_save    = nullptr;
    DxuiLabel             * m_detail  = nullptr;
};
