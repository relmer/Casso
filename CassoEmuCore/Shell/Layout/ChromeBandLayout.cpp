#include "Pch.h"

#include "Shell/Layout/ChromeBandLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBandDp
//
//  A machine with no Disk ][ controller has no drive widgets, so the band
//  collapses and the viewport grows into the room they would have taken.
//  Under the desk scene there is no bottom band, the drives being scene
//  objects. In any theme, drives on the drive bar get the band, such as a
//  //c Plus's drives in a compact theme, which has no Disk ][ controller.
//  The bar is drawn at the window's scale rather than the scene's: the scene
//  zooms out to fit the desk, and a bar zoomed with it was too small to
//  read. The bar is zoomed separately instead, with Ctrl+wheel over it, and
//  the band grows with it. The band is the closed row's height, and an open
//  class fans out over the picture.
//  With auto-hide on, the drives slide up over the picture from the bottom
//  edge, so the band collapses too. A recorder in the dock makes the row as
//  tall as the recorder. Otherwise the band zooms with the scene so it hugs the
//  scaled widgets instead of leaving dead space around them.
//  With the monitor hidden, the desk's drives are drawn in the band, and a
//  machine with others on the bar has room for both, one above the other.
//
////////////////////////////////////////////////////////////////////////////////

int ChromeBandLayout::DriveBandDp (const ChromeBandInputs & inputs)
{
    int   dp       = 0;
    bool  hasBar   = inputs.drivesOnBar;
    bool  hasDrive = hasBar ? inputs.hasDriveRow : inputs.hasDiskController && !inputs.crtMonitorActive;



    if (hasBar && !inputs.drivesOnStrip)
    {
        dp = GetDriveBarRowDp (inputs);
    }

    if (hasDrive && !inputs.drivesOnStrip)
    {
        dp += (int) lroundf ((float) inputs.driveBarThicknessDp * inputs.chromeSceneScale);
    }

    return dp;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDriveBarRowDp
//
////////////////////////////////////////////////////////////////////////////////

int ChromeBandLayout::GetDriveBarRowDp (const ChromeBandInputs & inputs)
{
    return (int) lroundf ((float) std::max (kDriveBarRowDp, inputs.dockRecorderDp) * inputs.driveBarZoom);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SwitchBandDp
//
//  The //c switch strip only exists on the //c; everywhere else the band
//  collapses to zero height so the dock leaves the viewport unchanged.
//
////////////////////////////////////////////////////////////////////////////////

int ChromeBandLayout::SwitchBandDp (const ChromeBandInputs & inputs)
{
    return inputs.hasCaseSwitches ? kSwitchBandDp : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Compute
//
//  The two notice bands arrive in pixels: they are measured against the
//  client width, which is what the band will be given, and the shell has that
//  and this does not.
//
////////////////////////////////////////////////////////////////////////////////

ChromeBandHeightsPx ChromeBandLayout::Compute (const ChromeBandInputs & inputs, const DxuiDpiScaler & scaler)
{
    ChromeBandHeightsPx  px;



    px.title    = scaler.ToPx (kTitleBarBandDp);
    px.nav      = scaler.ToPx (kNavStripBandDp);
    px.toolbar  = scaler.ToPx (inputs.toolbarBandDp);
    px.change   = inputs.changeBandPx;
    px.capture  = inputs.captureBandPx;
    px.drive    = scaler.ToPx (DriveBandDp (inputs));
    px.switches = scaler.ToPx (SwitchBandDp (inputs));
    px.status   = inputs.showStatusBar ? scaler.ToPx (inputs.statusBandDp) : 0;

    return px;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetBottomBands
//
//  The status bar is at the very bottom of the window. The //c switch strip is
//  directly above it, and the drive band is above the strip.
//
////////////////////////////////////////////////////////////////////////////////

void ChromeBandLayout::GetBottomBands (
    IDxuiControl  & status,
    IDxuiControl  & switches,
    IDxuiControl  & drive,
    IDxuiControl * (& outBands)[kBottomBandCount])
{
    outBands[0] = &status;
    outBands[1] = &switches;
    outBands[2] = &drive;
}
