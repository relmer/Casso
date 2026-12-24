#pragma once

#include "Pch.h"

#include "CassoLink/FullSend/FullSendStatus.h"

class IDxuiTheme;
class DxuiTooltip;





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel
//
//  The Full Send window's content, top to bottom: what the session is doing
//  or waits for, a row for each drive with its state, its disk's title and
//  its times, a map of its tracks and a progress bar, the latest activity
//  lines, and the disks done, newest first, with the session's totals.
//  In a raw capture a track's cell in the map has a stripe for each of its
//  quarter tracks that was read. The map is magnified around the pointer,
//  and the track under the pointer has a tip under the pointer.
//
////////////////////////////////////////////////////////////////////////////////

class FullSendPanel : public DxuiPanel
{
public:
    struct View
    {
        std::wstring      connection;
        std::wstring      machine;      // the Apple's model, as Apple //c (ROM 3); empty when it isn't known
        FullSendSnapshot  snapshot;

        //  A single disk job's drive, as the job window draws it: its drive
        //  across the whole width, the legend and the activity, without the
        //  session's state line, totals or disks done.
        bool              isJob = false;

        //  Each drive's heading, as the tree has it; empty for "Drive 1" and on.
        std::array<std::wstring, FullSendScreen::kDrives>  driveNames;
    };

    static constexpr float  kHeadingDip     = 26.0f;
    static constexpr float  kLineDip        = 20.0f;
    static constexpr float  kSectionGapDip  = 12.0f;
    static constexpr float  kRunGapDip      = 5.0f;    // between the runs of a drive's heading
    static constexpr float  kDriveGapDip    = 14.0f;   // between drives' rows
    static constexpr float  kDriveGapMaxDip = 24.0f;   // and as wide as they grow with room to spare
    static constexpr float  kMapCellDip     = 14.0f;
    static constexpr float  kBarDip         = 3.0f;
    static constexpr float  kSwatchDip      = 10.0f;
    static constexpr int    kLegendWidthDip = 200;     // the legend's popup
    static constexpr int    kLegendPadDip   = 8;
    static constexpr float  kFontDip        = 12.0f;
    static constexpr float  kHeadingFontDip = 14.0f;
    static constexpr int    kDiskRows       = 6;
    static constexpr int    kMinDiskRows    = 2;
    static constexpr int    kActivityRows   = 6;
    static constexpr int    kActivityMax    = 10;      // the activity's rows with room to spare
    static constexpr float  kThumbDip       = 4.0f;    // a list's scroll thumb
    static constexpr float  kThumbGutterDip = 8.0f;    // and the gutter at the list's right it's drawn in

    //  The disks done list's file and file system columns, as fractions of its width
    //  when a raw capture's times widen the status column.
    static constexpr float  kTimedFileFraction   = 0.22f;
    static constexpr float  kTimedSystemFraction = 0.10f;

    //  A map cell's largest size, under the pointer, and the range in tracks
    //  either side over which cells are magnified.
    static constexpr float  kMagnifyMax          = 3.0f;
    static constexpr float  kMagnifyReachTracks  = 3.5f;

    //  The progress bar's green, and the brighter green its growing end
    //  brightens to over kBarGlowDip.
    static constexpr uint32_t  kBarArgb     = 0xFF26A641;
    static constexpr uint32_t  kBarTipArgb  = 0xFFAFF5B4;
    static constexpr float     kBarGlowDip  = 48.0f;

    static constexpr const wchar_t *  s_kpszFont = L"Segoe UI";

    //  The marks' colors, which don't change with the theme.
    static uint32_t      GetColor           (FullSendTrackMark mark, const IDxuiTheme & theme);
    static uint32_t      GetColor           (FullSendPositionMark mark, const IDxuiTheme & theme);
    static bool          TryGetQuarterColor (FullSendPositionMark mark, int quarter, uint32_t & outColor);

    //  A track's tip's color marks: its cell's color on the first line, and
    //  each quarter track's stripe on its line, as DescribeTrack lists them.
    static std::vector<DxuiTooltipSwatch>  GetTrackSwatches (const FullSendDriveStatus & drive, int track, const IDxuiTheme & theme);

    //  What the session is doing or what it waits for, as a sentence. The
    //  machine is the Apple's model, without its ROM in parentheses; with
    //  none, the sentence has the Apple.
    static std::wstring  DescribeActivity (const FullSendSnapshot & snapshot, const std::wstring & machine = std::wstring());

    //  A drive's state, as Sending, with verification; its times, as 0:21 elapsed,
    //  about 0:14 left; and where its raw capture is.
    static std::wstring  DescribeDrive    (const FullSendDriveStatus & drive);
    static void          DescribeHeading  (const FullSendDriveStatus & drive, std::wstring & outBefore, std::wstring & outTitle, std::wstring & outAfter);
    static std::wstring  DescribeTimes    (const FullSendDriveStatus & drive);
    static std::wstring  DescribeBlocks   (const FullSendDriveStatus & drive);
    static std::wstring  DescribeCapture  (const FullSendDriveStatus & drive);

    static std::wstring  DescribeTotals   (const FullSendTotals & totals);
    static std::wstring  DescribeStatus   (const FullSendRow & row);
    static std::wstring  DescribeDone     (const FullSendDoneDisk & disk);

    //  A raw capture's time on the disk and on the line, after a middle dot;
    //  empty with no time on the line.
    static std::wstring  DescribeCaptureTime (double diskSeconds, double lineSeconds);

    //  The status bar's line for a session in progress: its connection, the
    //  drive, its disk, the percentage, the time left and the disks done.
    //  Empty with none.
    static std::wstring  DescribeSummary  (const FullSendSnapshot & snapshot, const std::wstring & connection = std::wstring());

    //  A map cell's tip: its track, as 12 or 12.25, and what its mark means.
    //  The position is in quarter tracks.
    static std::wstring  DescribeCell     (const FullSendDriveStatus & drive, int position);

    //  A track's tip: its cell, and in a raw capture each quarter track read,
    //  one to a line.
    static std::wstring  DescribeTrack    (const FullSendDriveStatus & drive, int track);

    //  Seconds as 1:05, or 1:02:05 from an hour.
    static std::wstring  FormatSeconds    (double seconds);

    //  The activity lines as text, each after its time, one to a line.
    static std::wstring  FormatActivity   (const FullSendSnapshot & snapshot);

    //  A folder's manifest as the disks done, newest first, for the window
    //  with no session. False for bytes that aren't a manifest.
    static bool          MakeManifestView (std::span<const Byte> manifest, FullSendSnapshot & outSnapshot);

    void  SetView    (View view);

    //  The top of the dialog's buttons, in pixels: the activity list ends
    //  above it.
    void  SetFloor   (LONG floorPx) { m_floorPx = floorPx; }

    //  The tip a map cell under the pointer has.
    void  SetTooltip (DxuiTooltip * tooltip) { m_tooltip = tooltip; }

    //  A double-click on a disk's row, by its file; and the context menu's
    //  rows for a disk's row, by its file, or for the activity list, by an
    //  empty one. The Menu key and Shift+F10 open the activity list's menu.
    using DiskFn = std::function<void (const std::string & file)>;
    using MenuFn = std::function<std::vector<DxuiPopupMenuItem> (const std::string & file)>;

    void  SetOnOpenDisk (DiskFn open) { m_onOpen = std::move (open); }
    void  SetMenu       (MenuFn menu) { m_menu   = std::move (menu); }

    //  The file of the disk's row under a point, as last painted; false for
    //  none, or for a duplicate's row, which has no image.
    bool  TryGetDiskAt   (POINT pointPx, std::string & outFile) const;
    bool  IsOverActivity (POINT pointPx) const;

    //  The drive, counted from 1, and track of the map column under a point,
    //  as last painted. A column has the track's cell and its quarter tracks.
    bool  TryGetTrackAt  (POINT pointPx, int & outDrive, int & outTrack, RECT * outBounds = nullptr) const;

    //  Whether a map's magnification is easing in or out, so the window is
    //  drawn each frame until it settles.
    bool  IsMagnifying   (int64_t nowMs) const { return m_magnifier.IsEasing (nowMs); }

    //  The legend the dialog's Legend button opens, one mark to a line, at a
    //  point in the popup it is drawn in, and its size.
    float  PaintLegend        (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, float left, float top) const;
    int    GetLegendHeightDip (const IDxuiTheme & theme) const { return (int) (GetLegendEntries (theme).size() * kLineDip) + kLegendPadDip * 2; }

    bool  OnMouse           (const DxuiMouseEvent & ev) override;
    bool  TryGetContextMenu (const DxuiContextMenuRequest & request, std::vector<DxuiPopupMenuItem> & outItems, POINT & outAt) override;

    void  Layout  (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

private:
    float  GetDriveHeight (const FullSendDriveStatus & drive) const;
    float  PaintDrive     (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, int number, const FullSendDriveStatus & drive, float left, float top, float width) const;
    float  PaintDisks     (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, float top) const;
    float  PaintActivity  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, float top) const;
    void   PaintThumb     (IDxuiPainter & painter, const IDxuiTheme & theme, const RECT & area, size_t first, size_t shown, size_t total) const;
    float  PaintHeading   (IDxuiTextRenderer & text, const IDxuiTheme & theme, int number, const FullSendDriveStatus & drive, float left, float top, float width) const;
    float  DrawRun        (IDxuiTextRenderer & text, const std::wstring & run, float left, float top, float width, uint32_t color, DxuiFontWeight weight) const;
    struct LegendEntry
    {
        uint32_t         color;
        const wchar_t  * label;
        bool             noData = false;
    };

    std::vector<LegendEntry>  GetLegendEntries (const IDxuiTheme & theme) const;

    void   DrawLine      (IDxuiTextRenderer & text, const std::wstring & line, float left, float top, float width, uint32_t color, bool heading = false, DxuiTextHAlign align = DxuiTextHAlign::Left) const;
    void   PaintBar      (IDxuiPainter & painter, const IDxuiTheme & theme, const FullSendDriveStatus & drive, float left, float top, float width, bool isGrowing) const;
    void   PaintProgress (IDxuiPainter & painter, float left, float top, float width, float height, bool isGrowing) const;

    //  A map cell as it was last painted: its drive's index and its position
    //  in quarter tracks.
    struct Cell
    {
        RECT  bounds   = {};
        int   drive    = 0;
        int   position = 0;
    };

    //  A drive's map at rest, as it was last painted: its cells' left, top,
    //  pitch, width and height, and the top and width of its drive's
    //  heading and title above it.
    struct Map
    {
        bool   isPainted = false;
        float  left      = 0.0f;
        float  top       = 0.0f;
        float  pitch     = 0.0f;
        float  cellW     = 0.0f;
        float  cellH     = 0.0f;
        float  header    = 0.0f;
        float  width     = 0.0f;
    };

    using                 Maps        = std::array<Map, FullSendScreen::kDrives>;
    static constexpr int  kFullDrives = 4;   // drives shown; past this, the ones used most recently

    using MapItems = std::array<DxuiMagnifiedItem, FullSendDriveStatus::kTracks>;
    using MapSpans = std::array<DxuiMagnifiedSpan, FullSendDriveStatus::kTracks>;

    void   AddCell           (float left, float top, float width, float height, int number, int position) const;
    bool   HandleClick       (const DxuiMouseEvent & ev);
    bool   HandleWheel       (const DxuiMouseEvent & ev);
    void   UpdateTip         (int drive, int track, POINT pointPx, int64_t nowMs);
    int    FindMapAt         (POINT pointPx) const;
    void   LayMap            (int drive, float pointer, float strength, MapSpans & outSpans) const;
    void   UpdateCover       (float strength) const;
    void   PaintCells        (IDxuiPainter & painter, const IDxuiTheme & theme, const FullSendDriveStatus & drive, const Map & map, const MapSpans & spans) const;

    static bool      IsBusy       (const FullSendDriveStatus & drive);
    static void      MakeMapItems (const Map & map, MapItems & outItems);
    static uint32_t  GetCellColor (const FullSendDriveStatus & drive, int track, const IDxuiTheme & theme);
    static void      PaintNoData  (IDxuiPainter & painter, const IDxuiTheme & theme, float left, float top, float width, float height);

    //  A disk's row as it was last painted.
    struct Row
    {
        RECT         bounds = {};
        std::string  file;
    };

    View                       m_view;
    DxuiDpiScaler              m_scaler;
    DxuiTooltip              * m_tooltip     = nullptr;
    mutable std::vector<Cell>  m_cells;
    mutable std::vector<Row>   m_rows;
    mutable RECT               m_activity    = {};
    mutable RECT               m_disksArea   = {};
    mutable int                m_diskRows    = kDiskRows;       // the disks done rows that fit below the activity
    mutable int                m_lineRows    = kActivityRows;   // the activity's rows, more with room to spare
    LONG                       m_floorPx     = 0;           // the top of the dialog's buttons; 0 for none
    size_t                     m_diskScroll  = 0;           // the disks done scrolled past, from the newest
    size_t                     m_lineScroll  = 0;           // the activity lines scrolled past, from the newest
    mutable Maps               m_maps        = {};
    mutable const IDxuiTheme * m_theme       = nullptr;     // as last painted with, for the tip's color marks
    mutable RECT               m_cover       = {};          // what a magnified map covers, from its drive's heading down; empty with none
    DxuiMagnifiedRow           m_magnifier;
    int                        m_hotDrive    = -1;          // the drive whose map is magnified, from 0
    float                      m_pointerX    = 0.0f;
    DiskFn                     m_onOpen;
    MenuFn                     m_menu;
    std::string                m_lastClicked;
    int64_t                    m_lastClickMs = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDialog
//
//  The Full Send window: a connection's session, drawn from its status on
//  each tick. Each connection with a session has a window. End session cancels the session after a confirmation, Open
//  folder opens the Full Send folder, and Close hides the window while the
//  session goes on.
//
////////////////////////////////////////////////////////////////////////////////

class FullSendDialog : public DxuiDialogWindow
{
public:
    static constexpr int   kWidthDip  = 840;
    static constexpr int   kHeightDip = 670;   // the most that fits a 1080p screen at 150%, above the taskbar
    static constexpr int   kEndId     = 1001;
    static constexpr int   kFolderId  = 1002;
    static constexpr UINT  kTickMs    = 250;
    static constexpr UINT  kTipTickMs = 50;     // the tooltip's timer; the view is drawn again every kTickMs
    static constexpr UINT  kFrameMs   = 16;     // the timer while a map's magnification eases in or out

    using SnapshotFn = std::function<bool (FullSendPanel::View & outView)>;
    using ActionFn   = std::function<void()>;

    //  The actions on a disk's row: a double-click selects its image in the
    //  folder, and its menu has Open, Inspect disk image, Disk properties and
    //  Repair disk image.
    enum class DiskAction { Select, Open, Inspect, Properties, Repair, Report };

    using DiskActionFn = std::function<void (const std::string & file, DiskAction action)>;
    using MovedFn      = std::function<void (POINT topLeftPx)>;
    using CanRepairFn  = std::function<bool (const std::string & file)>;
    using RawCaptureFn = std::function<void (int drive)>;

    //  The snapshot function returns false when no connection has a session
    //  to draw, and the view it was given is drawn as it is.
    void  Configure (const IDxuiTheme * theme, SnapshotFn snapshot, ActionFn endSession, ActionFn openFolder);

    //  Whether a session is in progress, so End session applies.
    static bool  IsRunning (const FullSendSnapshot & snapshot);

    //  Whether a drive's disk is being checked or read, so that disk isn't
    //  saved if the session ends.
    static bool  IsReadingDisk (const FullSendSnapshot & snapshot);

    //  At position, the window's top left on the screen, when it is on a
    //  monitor; centered on the owner otherwise. The title is Full Send and
    //  the connection's name, or Full Send for none.
    static std::unique_ptr<FullSendDialog>  Open (HWND owner, const IDxuiTheme * theme, bool activate, SnapshotFn snapshot, ActionFn endSession, ActionFn openFolder,
                                                  const POINT * position = nullptr, const std::wstring & connection = std::wstring());

    void  SetDiskAction (DiskActionFn action) { m_diskAction = std::move (action); }
    void  SetOnMoved    (MovedFn moved)       { m_onMoved = std::move (moved); }

    //  Whether the inspector can repair a row's image, called when the menu
    //  of a row whose file system is bad or suspect opens.
    void  SetCanRepair  (CanRepairFn canRepair) { m_canRepair = std::move (canRepair); }

    //  A raw capture of a drive's disk at the session's next pause, for a disk
    //  that failed or looked blank, offered on the activity list's menu while
    //  a session runs.
    void  SetRawCapture (RawCaptureFn capture) { m_rawCapture = std::move (capture); }

    //  The menu of a disk's row, or of the activity list for an empty file.
    std::vector<DxuiPopupMenuItem>  MakeMenu (const std::string & file);

    //  Whether a row's menu offers Repair disk image, when the inspector can
    //  repair its image: a bad or suspect file system.
    static bool  IsRepairOffered (const FullSendRow & row);

    FullSendPanel  * GetPanel () const { return m_panel; }

protected:
    void  OnCreate     () override;
    void  OnDialogTick () override;

    //  The panel, whose menu the Menu key and Shift+F10 open; the buttons
    //  have none.
    IDxuiControl *  GetKeyboardControl () const override { return m_panel; }

public:
    void  Layout       (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;

protected:

private:
    void  Refresh          ();
    void  NoteMoved        ();
    void  ShowLegend       (bool isPinned);
    void  HideLegend       ();
    void  TrackLegendHover ();
    void  AddCommand       (std::vector<DxuiPopupMenuItem> & items, const wchar_t * label, std::function<void()> dispatch);

    const IDxuiTheme                           * m_theme          = nullptr;
    SnapshotFn                                   m_snapshot;
    ActionFn                                     m_endSession;
    ActionFn                                     m_openFolder;
    FullSendPanel::View                          m_view;
    FullSendPanel                              * m_panel          = nullptr;
    DxuiButton                                 * m_endButton      = nullptr;
    DxuiIconButton                             * m_legendButton   = nullptr;
    DxuiPopupHost                              * m_legendPopup    = nullptr;
    bool                                         m_isLegendPinned = false;
    DxuiTooltip                                  m_tooltip;
    UINT                                         m_tickMs         = kTipTickMs;
    int64_t                                      m_refreshedMs    = 0;
    DiskActionFn                                 m_diskAction;
    MovedFn                                      m_onMoved;
    CanRepairFn                                  m_canRepair;
    RawCaptureFn                                 m_rawCapture;
    POINT                                        m_lastTopLeft    = { LONG_MIN, LONG_MIN };
    std::vector<std::shared_ptr<DxuiCommand>>    m_menuCommands;   // the open menu's commands
};
