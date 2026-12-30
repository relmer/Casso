#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoExplorer/Window/DriveCellTips.h"
#include "CassoLink/Diagnostics/StepperTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveStepperMap
//
//  The stepper test's positions as a map: a column for each of the 35 tracks
//  and a row for each quarter, with the quarters labeled on the left and
//  every fifth track across the top. A position stage 1 tested is filled in
//  the color of its health, and a whole track only stage 0 tested in the
//  color of the track's. A position not tested is an outline. A cell fades to
//  its color when it is tested. Each cell has a tooltip with its health and the address fields of its reads.
//
////////////////////////////////////////////////////////////////////////////////

class DriveStepperMap : public IDxuiControl, public IDriveTipCells
{
public:
    static constexpr float  kGapDip         = 1.0f;
    static constexpr float  kRowLabelDip    = 32.0f;
    static constexpr float  kColLabelDip    = 16.0f;
    static constexpr float  kFontDip        = 11.0f;
    static constexpr int    kLabelEvery     = 5;
    static constexpr float  kLegendDip      = 22.0f;
    static constexpr float  kSwatchDip      = 10.0f;
    static constexpr float  kLegendGapDip   = 16.0f;
    static constexpr float  kRadiusDip      = 2.0f;

    DriveStepperMap();

    void  SetRun (const StepperRun & run);

    //  The health of the cell for `quarter` of `track`, as Paint fills it.
    DriveHealth  GetCellHealth (int track, int quarter) const;

    static std::wstring  GetRowLabel (int quarter);

    void  PaintLegend (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) const;

    void  Layout  (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse (const DxuiMouseEvent & ev) override { m_tips.HandleMouse (ev); return false; }
    bool  OnKey   (const DxuiKeyEvent & ev) override   { return m_tips.HandleKey (ev); }

    void  OnFocusChanged (bool isFocused) override { m_tips.HandleFocus (isFocused, IsFocusCueVisible()); }

    std::wstring  GetAccessibleName () const override { return m_tips.GetSelectedText(); }

    DriveCellTips  & GetTips () { return m_tips; }
    DxuiColorFade  & GetFade () { return m_fade; }

    int           GetTipCols () const override;
    int           GetTipRows () const override;
    RECT          GetTipRect (int col, int row) const override;
    std::wstring  GetTipText (int col, int row) const override;

private:
    static std::wstring  FormatReads (const wchar_t * heading, const std::array<StepRead, 3> & reads);

    DxuiDpiScaler  m_scaler;
    StepperRun     m_run;
    DriveCellTips  m_tips { *this };
    DxuiColorFade  m_fade;
};
