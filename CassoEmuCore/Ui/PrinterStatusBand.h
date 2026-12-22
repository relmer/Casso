#pragma once

#include "Pch.h"

#include "Devices/Printer/PrinterStatusModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterStatusBand
//
//  The printer window's band along the bottom: a status light, the printer's
//  state, a hint that is elided when the window is narrow, the page the print
//  head is on, and the window's zoom. The band is a DxuiStatusBar. The light
//  is drawn over the bar's first field in the color PrinterStatusLed returns for the
//  state, matching the main toolbar. The zoom is a
//  DxuiZoomControl over the bar's last field.
//
////////////////////////////////////////////////////////////////////////////////

class PrinterStatusBand
{
public:
    using ZoomFn = std::function<void (double zoom)>;
    using StepFn = std::function<double (double zoom, int steps)>;

    // The zoom control is a child of `parent`, created after the window's
    // other children so its slider is drawn over them. A zoom chosen on it
    // calls `onZoom`.
    void  Create (DxuiPanel & parent, double minZoom, double maxZoom, ZoomFn onZoom, StepFn onStep);

    void  SetStatus   (PrinterStatus status);
    void  SetRowsUsed (int rowsUsed);
    void  SetZoom     (double zoom);

    // Opens and closes the zoom's panel by where the cursor is in `owner`'s
    // client area; true while the panel moves.
    bool  Tick (HWND owner, int64_t nowMs);

    int   GetHeightPx (const DxuiDpiScaler & scaler) const;
    void  Layout      (const RECT & area, const DxuiDpiScaler & scaler);
    void  Paint       (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme);

    // The keyboard focus ring around the zoom button, drawn after the
    // window's children.
    void  PaintFocus  (IDxuiPainter & painter, const IDxuiTheme & theme, bool isFocused) const;

    bool  IsOverZoom     (POINT pointPx) const;
    bool  IsZoomDragging () const;

private:
    enum Field : size_t
    {
        kFieldLight,
        kFieldState,
        kFieldHint,
        kFieldPage,
        kFieldZoom
    };

    static constexpr int    kLightDip       = 22;
    static constexpr int    kStateDip       = 112;
    static constexpr int    kPageDip        = 72;
    static constexpr int    kZoomPadDip     = 6;
    static constexpr float  kLightRadiusDip = 3.0f;
    static constexpr float  kHaloScale      = 1.8f;

    void  PaintLight (IDxuiPainter & painter, const RECT & cell) const;

    DxuiZoomControl  * m_zoomControl = nullptr;
    DxuiStatusBar      m_bar;
    DxuiDpiScaler      m_scaler;
    RECT               m_bandPx      = {};
    PrinterStatus      m_status      = PrinterStatus::Idle;
    uint32_t           m_idleArgb    = 0;
};
