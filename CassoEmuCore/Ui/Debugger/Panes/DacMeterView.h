#pragma once

#include "Pch.h"
#include "Debugger/DiagnosticsSnapshot.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DacMeterView
//
//  A DAC's level and its last levels. The meter is a row with the name and
//  a bar filled in proportion to the level, with its value at the bar's
//  left. Under it the waveform steps through the recent levels, the latest
//  at the right edge, with the top of the box the highest level.
//
//  Bounds are pixels, like every Dxui control; the view scales only its own
//  metrics.
//
////////////////////////////////////////////////////////////////////////////////

class DacMeterView : public IDxuiControl
{
public:
    static constexpr int  kRowDip   = 12;
    static constexpr int  kGapDip   = 4;
    static constexpr int  kLabelDip = 84;
    static constexpr int  kWaveDip  = 40;
    static constexpr int  kTextDip  = 18;     // a line of the pane's text, descenders included

    void                        SetTrace (const DiagnosticsDacTrace & trace) { m_trace = trace; }
    const DiagnosticsDacTrace & GetTrace () const                            { return m_trace; }

    int                         GetPreferredHeightPx (const DxuiDpiScaler & scaler) const;

    //  A level as a fraction of the DAC's range, 0 to 1.
    static float                GetFraction          (Byte level);

    //  The filled width of the meter's bar, in pixels.
    float                       GetFillWidth         () const;

    //  The waveform's box and the top of a level in it, in pixels.
    RECT                        GetWaveRect          () const;
    float                       GetLevelY            (Byte level) const;

    //  The value under the pointer's column of the waveform, or false off it.
    bool                        TryGetTipAt          (POINT point, std::wstring & text) const;

    void                Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Custom; }
    std::wstring        GetAccessibleName () const override { return L"DAC meter"; }

private:
    DiagnosticsDacTrace  m_trace;
    DxuiDpiScaler        m_scaler;
};
