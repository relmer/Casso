#include "Pch.h"

#include "Shell/Layout/ChromeBandLayout.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ChromeBandLayoutTests
//
//  The chrome bands against synthetic machine state.
//
//  Which bands exist is a fact about the machine and the way it is shown: a
//  ][+ with no controller has no drives to make a band for, the //c alone has
//  case switches, and under the desk scene the drives leave the chrome for
//  the scene. Each of those is a height that must be zero, asserted here from
//  inputs rather than from a window.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ChromeBandLayoutTests)
{
public:

    TEST_METHOD (AMachineWithoutAControllerHasNoDriveBand)
    {
        ChromeBandInputs  inputs = Typical();

        inputs.hasDiskController = false;

        Assert::AreEqual (0, ChromeBandLayout::DriveBandDp (inputs));
        Assert::AreEqual (0, ChromeBandLayout::Compute (inputs, At (96)).drive,
                          L"the viewport takes the room the widgets would have had");
    }


    TEST_METHOD (UnderTheDeskSceneTheDrivesLeaveTheChrome)
    {
        ChromeBandInputs  inputs = Typical();

        inputs.crtMonitorActive = true;

        Assert::AreEqual (0, ChromeBandLayout::DriveBandDp (inputs),
                          L"the drives are scene objects there, and a band would double them");
    }


    TEST_METHOD (UnderTheDeskScene_DrivesOnTheBar_GetABandAtTheWindowScale)
    {
        ChromeBandInputs  inputs = Typical();

        inputs.crtMonitorActive    = true;
        inputs.drivesOnBar         = true;
        inputs.hasDiskController   = false;
        inputs.driveBarThicknessDp = 180;
        inputs.chromeSceneScale    = 0.4f;

        Assert::AreEqual (ChromeBandLayout::kDriveBarRowDp, ChromeBandLayout::DriveBandDp (inputs),
                          L"hard disks alone get the bar, at the window's scale, not the zoomed-out scene's");
    }


    TEST_METHOD (CompactTheme_DrivesOnTheBar_GetABandWithNoDiskController)
    {
        ChromeBandInputs  inputs = Typical();

        inputs.crtMonitorActive    = false;
        inputs.drivesOnBar         = true;
        inputs.hasDiskController   = false;
        inputs.driveBarThicknessDp = 180;

        Assert::AreEqual (ChromeBandLayout::kDriveBarRowDp, ChromeBandLayout::DriveBandDp (inputs),
                          L"a //c Plus's drives on the bar get a band without a Disk ][ controller");
    }


    TEST_METHOD (WithAutoHideOnTheDriveBandCollapses)
    {
        ChromeBandInputs  inputs = Typical();

        Assert::AreNotEqual (0, ChromeBandLayout::DriveBandDp (inputs), L"the typical machine has a band to collapse");

        inputs.drivesOnStrip = true;

        Assert::AreEqual (0, ChromeBandLayout::DriveBandDp (inputs));
        Assert::AreEqual (0, ChromeBandLayout::Compute (inputs, At (96)).drive,
                          L"the drives slide up over the picture, so they reserve no room");
    }


    TEST_METHOD (TheDriveBandZoomsWithTheScene)
    {
        ChromeBandInputs  inputs = Typical();

        inputs.driveBarThicknessDp = 180;

        inputs.chromeSceneScale = 1.0f;
        Assert::AreEqual (180, ChromeBandLayout::DriveBandDp (inputs));

        inputs.chromeSceneScale = 0.5f;
        Assert::AreEqual (90, ChromeBandLayout::DriveBandDp (inputs), L"half the scene, half the band");

        inputs.chromeSceneScale = 0.75f;
        Assert::AreEqual (135, ChromeBandLayout::DriveBandDp (inputs), L"rounded, not truncated");
    }


    TEST_METHOD (OnlyAMachineWithCaseSwitchesHasASwitchBand)
    {
        ChromeBandInputs  inputs = Typical();

        inputs.hasCaseSwitches = false;
        Assert::AreEqual (0, ChromeBandLayout::SwitchBandDp (inputs), L"a //e has nothing to put there");

        inputs.hasCaseSwitches = true;
        Assert::AreEqual (ChromeBandLayout::kSwitchBandDp, ChromeBandLayout::SwitchBandDp (inputs),
                          L"the //c strip");
    }


    TEST_METHOD (EveryBandScalesWithTheDpiExceptTheTwoAlreadyInPixels)
    {
        ChromeBandInputs     inputs = Typical();
        ChromeBandHeightsPx  at96   = ChromeBandLayout::Compute (inputs, At (96));
        ChromeBandHeightsPx  at192  = ChromeBandLayout::Compute (inputs, At (192));

        Assert::AreEqual (ChromeBandLayout::kTitleBarBandDp, at96.title);
        Assert::AreEqual (2 * at96.title,    at192.title,    L"title");
        Assert::AreEqual (2 * at96.nav,      at192.nav,      L"nav");
        Assert::AreEqual (2 * at96.toolbar,  at192.toolbar,  L"toolbar");
        Assert::AreEqual (2 * at96.drive,    at192.drive,    L"drive");
        Assert::AreEqual (2 * at96.switches, at192.switches, L"switches");

        //  The notice bands were measured against the client width by the
        //  caller, in pixels already; scaling them again would double them.
        Assert::AreEqual (inputs.changeBandPx,  at192.change,  L"change band is passed through");
        Assert::AreEqual (inputs.captureBandPx, at192.capture, L"and so is the capture band");
    }


    TEST_METHOD (TheSwitchBarDocksBelowTheDrivesAndAboveTheStatusBar)
    {
        DxuiSurface     status;
        DxuiSurface     switches;
        DxuiSurface     drive;
        IDxuiControl  * bands[ChromeBandLayout::kBottomBandCount] = {};

        ChromeBandLayout::GetBottomBands (status, switches, drive, bands);

        Assert::IsTrue (bands[0] == &status,   L"the status bar is at the very bottom");
        Assert::IsTrue (bands[1] == &switches, L"the //c strip is directly above it");
        Assert::IsTrue (bands[2] == &drive,    L"and the drives are above the strip");
    }


    TEST_METHOD (StatusBand_ScalesWithTheDpi_ZeroWhenOff)
    {
        ChromeBandInputs  inputs = Typical();

        inputs.showStatusBar = true;
        inputs.statusBandDp  = 24;

        Assert::AreEqual (24, ChromeBandLayout::Compute (inputs, At (96)).status);
        Assert::AreEqual (48, ChromeBandLayout::Compute (inputs, At (192)).status);

        inputs.showStatusBar = false;

        Assert::AreEqual (0, ChromeBandLayout::Compute (inputs, At (96)).status, L"the picture takes the room");
    }


private:

    //  A //c under a flat theme with a change notice up: every band present.
    static ChromeBandInputs Typical()
    {
        ChromeBandInputs  inputs;

        inputs.hasDiskController   = true;
        inputs.crtMonitorActive    = false;
        inputs.hasCaseSwitches     = true;
        inputs.driveBarThicknessDp = 180;
        inputs.chromeSceneScale    = 1.0f;
        inputs.toolbarBandDp       = 44;
        inputs.changeBandPx        = 37;
        inputs.captureBandPx       = 0;

        return inputs;
    }


    static DxuiDpiScaler At (UINT dpi)
    {
        DxuiDpiScaler  scaler;

        scaler.SetDpi (dpi);

        return scaler;
    }


    TEST_METHOD (DrivesOnTheBar_BandGrowsWithTheBarZoom)
    {
        ChromeBandInputs  inputs = Typical();

        inputs.crtMonitorActive    = true;
        inputs.drivesOnBar         = true;
        inputs.driveBarThicknessDp = 180;
        inputs.driveBarZoom        = 1.5f;

        Assert::AreEqual (69, ChromeBandLayout::DriveBandDp (inputs), L"the band is as tall as the zoomed closed row");
    }
};
