#pragma once

#include "Pch.h"

#include "CassoExplorer/Actions/LinkCompletionGuard.h"
#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoExplorer/Window/DriveTestPromptPresenter.h"
#include "CassoExplorer/Window/IDriveTestHost.h"
#include "CassoExplorer/Window/IDriveTestPane.h"
#include "CassoLink/Diagnostics/TestDiskId.h"

class CassoLinkHost;
class DriveSpeedFeed;
class DriveSpeedGauge;
class DriveAlignmentChart;
class DriveStepperMap;
class DriveTestPrompt;
class DriveVerifyGrid;
class DriveScanMap;
class DriveSpeedChart;
struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage
//
//  The drive test window's page for a linked Apple: a drive picker, then a section for each test, one under another, in a
//  panel that scrolls when they run past the pane. The speed section has
//  the latest reading, a gauge and a strip chart of the last minute with
//  the 299.5 to 300.5 RPM band, and Start and Stop. The verify
//  section under it has the passes, the pattern, the neighbor-track check,
//  Verify and Stop, the grid of sectors, the sectors passed,
//  and the list of failures. Verify starts with a disk check on the Apple,
//  and a disk with data is erased only when the user confirms, with Cancel as
//  the default button. The stepper section under it has Start and Stop, its
//  state, a map of the positions with the quarters and tracks labeled, and
//  once it ends, a dot and a word for its health and its findings. It starts
//  with the same disk check. The alignment section under it has a line of
//  instructions, Start and Stop, its state, a dot, a word, and a line for
//  each of its three findings once it ends, and a chart of the reads for
//  each test track. It writes nothing, so it starts with no disk check. The
//  scan section has Scan and Stop, its state, a heat map of
//  the positions,
//  a quarter track a row and a track a column, the selected position's
//  counts, and the findings. The capture section has a track and quarter
//  picker, Capture, Save, and its state.
//
//  Each control is a stop in the page, in
//  DriveTestPageModel's order: Tab moves between those that are visible and
//  enabled, Enter and Space click a button or toggle the check box, and the
//  arrow keys move a picker's selection or between the buttons. The heat
//  map and the track list take their keys while they have focus.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestPage : public IDriveTestPane
{
public:
    DriveTestPage (ExplorerContext & context, IDriveTestHost & host);
    ~DriveTestPage();

    static constexpr int    kPaddingDip          = 16;
    static constexpr int    kSectionGapDip       = 24;
    static constexpr int    kRowGapDip           = 8;
    static constexpr int    kLabelHeightDip      = 20;
    static constexpr int    kNoticeLines         = 2;
    static constexpr int    kHeadingHeightDip    = 24;
    static constexpr int    kRpmHeightDip        = 40;
    static constexpr int    kGaugeHeightDip      = 40;
    static constexpr int    kChartHeightDip      = 120;
    static constexpr int    kButtonHeightDip     = 28;
    static constexpr int    kButtonWidthDip      = 96;
    static constexpr int    kPickerWidthDip      = 200;
    static constexpr int    kDriveLabelWidthDip  = 48;
    static constexpr int    kPageWidthDip        = 640;
    static constexpr int    kOptionLabelWidthDip = 72;
    static constexpr int    kPassPickerWidthDip  = 200;
    static constexpr int    kPatternWidthDip     = 400;
    static constexpr int    kCheckboxWidthDip    = 320;
    static constexpr int    kGridHeightDip       = 240;
    static constexpr int    kHeatMapHeightDip    = 88;
    static constexpr int    kStepperMapHeightDip = 104;
    static constexpr int    kDotGapDip           = 8;
    static constexpr int    kWordWidthDip        = 64;
    static constexpr size_t kLongLineChars       = 70;
    static constexpr int    kTrackPickerWidthDip = 140;
    static constexpr int    kQuarterWidthDip     = 320;
    static constexpr float  kRpmFontDip          = 28.0f;
    static constexpr float  kHeadingFontDip      = 15.0f;
    static constexpr float  kFieldFontDip        = 12.0f;
    static constexpr int    kLeaveComboWidthDip  = 160;
    static constexpr int    kLeaveLabelWidthDip  = 112;
    static constexpr int    kLeaveFieldWidthDip  = 160;

    void  Create    ();
    void  Layout    (const RECT & content) override;
    void  Hide      () override;

    //  The page for the link whose root id is `linkId`, shown or hidden.
    void  Update    (const std::wstring & linkId, bool visible);
    bool  IsShowing () const override { return m_isVisible; }
    bool  HasFocus  () const { return m_focused != Stop::Count; }

    //  Whether a test runs on the link, shown or not.
    bool  IsRunning (const std::string & link) const;

    //  Whether the page is shown with a test running, whose time counts up.
    bool  IsTiming    () { return m_isVisible && GetRun().model.IsActive(); }
    void  UpdateTimes ();

    //  The drive picker set to `drive`, when the drive is one of the page's
    //  and no test is running.
    void  SelectDrive (int drive);

    //  The verify's or the stepper test's "Leave the disk formatted as" set
    //  to `format`, when no test is running.
    void  SelectLeaveFormat (DriveTestKind kind, VerifyLeaveFormat format);

    //  A page driven from a window with its own drive tree: the drive picker is
    //  not shown or visited, so the drive is whichever SelectDrive set.
    void  SetPickerShown (bool isShown);

    //  The diagnosis of the verify that ended on the link, displayed after
    //  its findings until the next test starts.
    void  SetDiagnosisText (const std::string & link, const std::wstring & text);

    //  A run that ended, failed, or was canceled is passed to this function
    //  once, with the link it ran on and the model that has its results. The
    //  window saves it.
    using RunEndedFn = std::function<void (const std::string & link, DriveTestKind kind, const DriveTestPageModel & model)>;

    void  SetOnRunEnded (RunEndedFn fn) { m_onRunEnded = std::move (fn); }

    //  The function that finds the last disk of a drive on a link, for the
    //  prompt of a disk whose ID can't be read.
    void  SetGetLastDisk (LastDiskFn fn) { m_getLastDisk = std::move (fn); }

    //  The lines of a label's text; 0 for no text.
    static int  GetLineCount (const DxuiLabel & label);

    //  The sections the window opens a page to.
    enum class Section { Speed, Verify, Stepper, Alignment, Capture, Count };

    //  The page scrolled so the section's heading is at the top.
    void  ShowSection (Section section);

    //  Each picker's selection moved toward its choice.
    void  Tick (int64_t nowMs);

    //  The runs' readings and ends taken from the link's thread, and the
    //  controls set from the shown Apple's model.
    void  Refresh();

    void            HandleFocusEntered (bool forward) override;
    bool            HandleTabKey       (const DxuiKeyEvent & ev) override;
    bool            HandleKey          (const DxuiKeyEvent & ev) override;
    IDxuiControl  * GetFocusedControl  () const override;
    bool            IsEditing          () const override;
    void            ClearFocus         () override;
    void            FocusAtPoint       (POINT) override {}
    void            ApplyPending       () override {}

private:
    struct Run
    {
        DriveTestPageModel                model;
        std::shared_ptr<DriveSpeedFeed>   feed;
        std::shared_ptr<DriveTestPrompt>  prompt;
    };

    using Stop = DriveTestPageModel::Stop;

    //  "Leave the disk formatted as" of the verify or the stepper test.
    struct LeaveControls
    {
        DxuiLabel      * label      = nullptr;
        DxuiComboBox   * format     = nullptr;
        DxuiLabel      * fieldLabel = nullptr;
        DxuiTextInput  * field      = nullptr;
        DxuiLabel      * error      = nullptr;
    };

    Run  & GetRun               ();
    void   SetVisible           (bool visible);
    void   ApplyModel           ();
    void   Start                ();
    void   StopTest             ();
    void   CreateScanAndCapture ();
    void   CreateStepper        ();
    void   CreateAlignment      ();
    void   CreateLeave          (DriveTestKind kind, LeaveControls & outControls);
    int    LayoutLeave          (const LeaveControls & controls, int left, int right, int top);
    bool   ApplyLeave           (const LeaveControls & controls, DriveTestKind kind, bool isFieldFocused);

    const LeaveControls  & GetLeaveControls (Stop stop) const;
    void                   StartVerify      ();
    void                   StartStepper     ();
    void                   StartAlignment   ();
    void                   StartScan        ();
    void                   StartCapture     ();
    void                   SaveCapture      ();
    void                   SaveEndedRun     (const std::string & link, Run & run);
    void                   ShowPrompts      (DriveTestPrompt & prompt, const std::wstring & title);
    void                   SubmitRun        (const std::function<HRESULT (CassoLinkHost & host, const std::function<void (int)> & report, const std::function<bool()> & isCanceled)> & work);
    void                   ApplyScan        ();
    void                   ApplyStepper     ();
    std::wstring           AddTime          (const std::wstring & text, DriveTestKind kind);
    bool                   ApplyAlignment   ();
    void                   FocusStop        (Stop stop);
    void                   ClickStop        (Stop stop);
    int                    LayoutSpeed      (int left, int right, int top);
    int                    LayoutVerify     (int left, int right, int top);
    int                    LayoutStepper    (int left, int right, int top);
    int                    LayoutAlignment  (int left, int right, int top);
    int                    LayoutCapture    (int left, int right, int top);
    bool                   MovePick         (bool isBack);

    static Stop  GetButtonRow (Stop stop);

    using SectionTops = std::array<int, (size_t) Section::Count>;
    using AlignHealth = std::array<DriveHealth, AlignmentResult::kFindingCount>;
    using AlignDots   = std::array<DxuiStatusDot *, AlignmentResult::kFindingCount>;
    using AlignLabels = std::array<DxuiLabel *, AlignmentResult::kFindingCount>;

    ExplorerContext                 & m_context;
    IDriveTestHost                  & m_host;
    std::map<std::string, Run>        m_runs;
    std::string                       m_link;
    LinkCompletionGuard               m_guard;
    RECT                              m_content       = {};
    SectionTops                       m_sectionTops   = {};
    Stop                              m_focused       = Stop::Count;
    bool                              m_isVisible     = false;
    bool                              m_isPickerShown = true;
    DriveTestPromptPresenter          m_presenter;
    DriveHealth                       m_stepHealth    = DriveHealth::Untested;
    RunEndedFn                        m_onRunEnded;
    LastDiskFn                        m_getLastDisk;
    AlignHealth                       m_alignHealth   = {};
    int                               m_alignShown    = 0;

    DxuiScrollPanel       * m_panel          = nullptr;
    DxuiLabel             * m_driveLabel     = nullptr;
    DxuiSegmentedControl  * m_drives         = nullptr;
    DxuiLabel             * m_speedHeading   = nullptr;
    DxuiLabel             * m_rpm            = nullptr;
    DriveSpeedGauge       * m_gauge          = nullptr;
    DriveSpeedChart       * m_chart          = nullptr;
    DxuiButton            * m_start          = nullptr;
    DxuiButton            * m_stop           = nullptr;
    DxuiLabel             * m_state          = nullptr;
    DxuiLabel             * m_speedNotice    = nullptr;
    DxuiLabel             * m_summary        = nullptr;
    DxuiLabel             * m_verifyHeading  = nullptr;
    DxuiLabel             * m_passesLabel    = nullptr;
    DxuiSegmentedControl  * m_passes         = nullptr;
    DxuiLabel             * m_patternLabel   = nullptr;
    DxuiSegmentedControl  * m_pattern        = nullptr;
    DxuiCheckbox          * m_neighbor       = nullptr;
    DxuiButton            * m_verify         = nullptr;
    DxuiButton            * m_verifyStop     = nullptr;
    DriveVerifyGrid       * m_grid           = nullptr;
    DxuiLabel             * m_verifySummary  = nullptr;
    DxuiLabel             * m_failures       = nullptr;
    DxuiLabel             * m_verifyState    = nullptr;
    DxuiLabel             * m_stepperHeading = nullptr;
    DxuiButton            * m_stepperStart   = nullptr;
    DxuiButton            * m_stepperStop    = nullptr;
    DxuiLabel             * m_stepperState   = nullptr;
    DriveStepperMap       * m_stepperMap     = nullptr;
    DxuiStatusDot         * m_stepperDot     = nullptr;
    DxuiLabel             * m_stepperWord    = nullptr;
    DxuiLabel             * m_stepFindings   = nullptr;
    DxuiLabel             * m_alignHeading   = nullptr;
    DxuiLabel             * m_alignHelp      = nullptr;
    DxuiButton            * m_alignStart     = nullptr;
    DxuiButton            * m_alignStop      = nullptr;
    DxuiLabel             * m_alignState     = nullptr;
    AlignDots               m_alignDots      = {};
    AlignLabels             m_alignWords     = {};
    AlignLabels             m_alignTexts     = {};
    DriveAlignmentChart   * m_alignChart     = nullptr;
    DxuiLabel             * m_scanHeading    = nullptr;
    DxuiButton            * m_scan           = nullptr;
    DxuiButton            * m_scanStop       = nullptr;
    DxuiLabel             * m_scanState      = nullptr;
    DriveScanMap          * m_heatMap        = nullptr;
    DxuiLabel             * m_readout        = nullptr;
    DxuiLabel             * m_findings       = nullptr;
    DxuiLabel             * m_captureHeading = nullptr;
    DxuiLabel             * m_trackLabel     = nullptr;
    DxuiComboBox          * m_captureTrack   = nullptr;
    DxuiSegmentedControl  * m_captureQuarter = nullptr;
    DxuiButton            * m_capture        = nullptr;
    DxuiButton            * m_captureSave    = nullptr;
    DxuiLabel             * m_captureState   = nullptr;
    LeaveControls           m_verifyLeave;
    LeaveControls           m_stepperLeave;
};
