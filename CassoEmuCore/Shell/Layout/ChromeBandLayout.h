#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ChromeBandInputs
//
//  Everything the band heights depend on, read off the shell in one place.
//
////////////////////////////////////////////////////////////////////////////////

struct ChromeBandInputs
{
    bool   hasDiskController   = false;   // a machine with no Disk ][ has no drive band
    bool   crtMonitorActive    = false;   // the desk scene models the drives itself
    bool   drivesOnStrip       = false;   // auto-hide: the drives slide up over the picture
    bool   drivesOnBar         = false;   // the desk plan puts drives on the drive bar
    bool   hasDriveRow         = false;   // with the monitor hidden, the desk's drives are in the band
    bool   hasCaseSwitches     = false;   // only the //c has the switch strip
    int    driveBarThicknessDp = 0;
    int    dockRecorderDp      = 0;       // a docked recorder's row height, 0 when it is not docked
    float  chromeSceneScale    = 1.0f;    // the drive band zooms with the scene
    float  driveBarZoom        = 1.0f;    // or, with drives on the bar, with the bar's zoom
    int    toolbarBandDp       = 0;
    int    changeBandPx        = 0;       // already measured against the client width
    int    captureBandPx       = 0;
    bool   showStatusBar       = false;   // the status bar is turned on and the window is not fullscreen
    int    statusBandDp        = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ChromeBandHeightsPx
//
//  One height per band, in pixels, in the order they are docked.
//
////////////////////////////////////////////////////////////////////////////////

struct ChromeBandHeightsPx
{
    int  title    = 0;
    int  nav      = 0;
    int  toolbar  = 0;
    int  change   = 0;
    int  capture  = 0;
    int  switches = 0;
    int  drive    = 0;
    int  status   = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ChromeBandLayout
//
//  How tall each chrome band is, given what the machine has and how the
//  window is being shown.
//
//  The dock lays the bands out from these heights and gives the viewport what
//  is left, so a band that should be gone -- the drive band on a machine with
//  no controller, or under the desk scene where the drives are scene objects
//  -- has to come out as zero here, not merely be painted nothing. This is
//  the arithmetic that used to sit inside the shell's band sync, where the
//  only way to see it was to run the window.
//
////////////////////////////////////////////////////////////////////////////////

class ChromeBandLayout
{
public:

    //  Fixed band metrics, in design pixels. Coupled to the widgets they hold:
    //  a change to a widget's font or padding is a change here too, since
    //  nothing recomputes these from the widget.
    static constexpr int  kTitleBarBandDp = 32;
    static constexpr int  kNavStripBandDp = 32;
    static constexpr int  kSwitchBandDp   = 40;

    //  The drive bar's closed row: the compact drive widget's 36 dp, an 8 dp
    //  gap above it and a 2 dp bottom margin, at a zoom of 100%.
    static constexpr int  kDriveBarRowDp  = 46;

    static int  DriveBandDp      (const ChromeBandInputs & inputs);
    static int  GetDriveBarRowDp (const ChromeBandInputs & inputs);
    static int  SwitchBandDp     (const ChromeBandInputs & inputs);

    static ChromeBandHeightsPx  Compute (const ChromeBandInputs & inputs, const DxuiDpiScaler & scaler);

    static constexpr int  kBottomBandCount = 3;

    //  The bands along the bottom edge, in the order the dock takes them from
    //  that edge: the first is the lowest.
    static void  GetBottomBands (IDxuiControl  & status,
                                 IDxuiControl  & switches,
                                 IDxuiControl  & drive,
                                 IDxuiControl * (& outBands)[kBottomBandCount]);
};
