#pragma once

#include "Pch.h"

struct ExplorerContext;
struct Location;
class  DiskPicture;
class  DriveTestHomeList;
class  ReleaseNotesView;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomePage
//
//  The page of the Drive Test node, drawn in the list's place: what Casso Drive
//  Test is for, a picture of a disk being read, buttons to open the window, take
//  its tour, and read how the tests work, and the drives with saved results. The
//  page scrolls when it is taller than the pane.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestHomePage
{
public:
    explicit DriveTestHomePage (ExplorerContext & context);

    enum class Stop { Open, Tour, Help, Drives, Count, None = -1 };

    static constexpr int      kPaddingDip      = 24;
    static constexpr int      kPageWidthDip    = 760;
    static constexpr int      kPictureDip      = 180;
    static constexpr int      kSectionGapDip   = 24;
    static constexpr int      kButtonGapDip    = 8;
    static constexpr int      kButtonHeightDip = 32;
    static constexpr int      kOpenHeightDip   = 44;
    static constexpr int      kButtonWidthDip  = 230;
    static constexpr int      kHeadingDip      = 28;
    static constexpr float    kHeadingFontDip  = 16.0f;
    static constexpr int      kLineStepDip     = 32;
    static constexpr int64_t  kSettleMs        = 500;

    static constexpr const wchar_t *  kOpenLabel    = L"Open Casso Drive Test";
    static constexpr const wchar_t *  kTourLabel    = L"Take the tour";
    static constexpr const wchar_t *  kHelpLabel    = L"How the tests work";
    static constexpr const wchar_t *  kDrivesLabel  = L"Tested drives";
    static constexpr const wchar_t *  kNoDrivesText = L"Drives are listed here after their first test.";
    static constexpr const char    *  kAbout        =
        "Casso Drive Test checks the 5.25-inch drives of a connected Apple II and the disks in them. It measures the drive's "
        "speed, checks that the head moves to every track, and writes and reads back every sector. It can also check a disk "
        "for errors without erasing it. Results are saved for each drive and disk, so you can see how they change over time.\n"
        "\n"
        "You need a CassoLink connection to an Apple II with a 5.25-inch drive. Some tests erase the disk in the drive, so "
        "have a scratch disk ready. 3.5-inch drives can't be tested yet.";

    static bool  IsDriveTest (const Location & location);

    void  Create     ();
    void  Layout     (const RECT & rect);
    void  SetVisible (bool isVisible);
    bool  IsVisible  () const { return m_isVisible; }

    //  Loads the saved results again, for a visible page.
    void  Reload     ();

    //  Returns true while the page is being measured, so the window paints again.
    bool  Tick       (int64_t nowMs);

    //  The buttons and the list of drives are stops inside the list pane.
    void  HandleFocusEntered (bool isForward);
    bool  HandleTabKey       (const DxuiKeyEvent & ev);
    bool  HandleKey          (const DxuiKeyEvent & ev);
    Stop  GetFocusedStop     () const { return m_stop; }

    DriveTestHomeList  & GetDrives () { return *m_drives; }

private:
    void  Place           ();
    void  PlaceCentered   (IDxuiControl & control, int centerX, int top, int widthPx, int heightPx);
    void  FillPicture     ();
    void  FocusStop       (Stop stop);
    bool  HasStop         (Stop stop) const;
    Stop  GetNextStop     (Stop from, bool isForward) const;

    IDxuiControl  * GetStopControl (Stop stop) const;

    ExplorerContext    & m_context;
    DxuiScrollPanel    * m_scroll      = nullptr;
    ReleaseNotesView   * m_about       = nullptr;
    DiskPicture        * m_picture     = nullptr;
    DxuiButton         * m_open        = nullptr;
    DxuiButton         * m_tour        = nullptr;
    DxuiButton         * m_help        = nullptr;
    DxuiLabel          * m_heading     = nullptr;
    DxuiLabel          * m_noDrives    = nullptr;
    DriveTestHomeList  * m_drives      = nullptr;
    RECT                 m_rect        = {};
    Stop                 m_stop        = Stop::None;
    int                  m_placedPx    = 0;
    int64_t              m_settleUntil = -1;   // the time to stop measuring the page; -1 until the next tick
    bool                 m_isVisible   = false;
};





