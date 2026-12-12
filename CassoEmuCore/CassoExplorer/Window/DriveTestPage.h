#pragma once

#include "Pch.h"

#include "CassoExplorer/Actions/LinkCompletionGuard.h"
#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoExplorer/Window/Panes/Preview/PreviewView.h"

class CassoLinkHost;
class DriveSpeedFeed;
class DriveSpeedGauge;
class DxuiStripChart;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage
//
//  The preview pane's page for a linked Apple's Drive test item: a
//  drive picker, then a section for each test, one under another. The speed
//  section has the latest reading, a gauge and a strip chart of the last
//  minute with the 299 to 301 RPM band, and Start and Stop. A run on one
//  Apple goes on while the page is switched to another.
//
//  The picker, Start, and Stop are stops of their own inside the preview
//  pane, in DriveTestPageModel's order: Tab moves between those that are
//  visible and enabled, Enter and Space click a button, and the arrow keys
//  move the picker's selection or between the buttons.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestPage : public PreviewView
{
public:
    DriveTestPage (ExplorerPreviewManager & manager, ExplorerContext & context);
    ~DriveTestPage() override;

    static constexpr int    kPaddingDip         = 16;
    static constexpr int    kSectionGapDip      = 24;
    static constexpr int    kRowGapDip          = 8;
    static constexpr int    kLabelHeightDip     = 20;
    static constexpr int    kHeadingHeightDip   = 24;
    static constexpr int    kRpmHeightDip       = 40;
    static constexpr int    kGaugeHeightDip     = 28;
    static constexpr int    kChartHeightDip     = 120;
    static constexpr int    kButtonHeightDip    = 28;
    static constexpr int    kButtonWidthDip     = 96;
    static constexpr int    kPickerWidthDip     = 200;
    static constexpr int    kDriveLabelWidthDip = 48;
    static constexpr int    kPageWidthDip       = 640;
    static constexpr float  kRpmFontDip         = 28.0f;
    static constexpr float  kHeadingFontDip     = 15.0f;

    void  Create    () override;
    void  Configure () override {}
    void  Layout    (const RECT & content) override;
    void  Hide      () override;

    //  The page for the link whose root id is `linkId`, shown or hidden.
    void  Update    (const std::wstring & linkId, bool visible);
    bool  IsShowing () const { return m_isVisible; }

    //  The runs' readings and ends taken from the link's thread, and the
    //  controls set from the shown Apple's model.
    void  Refresh();

    void            HandleFocusEntered (bool forward);
    bool            HandleTabKey       (const DxuiKeyEvent & ev);
    bool            HandleKey          (const DxuiKeyEvent & ev);
    IDxuiControl  * GetFocusedControl  () const;

    //  The speed test's work on the link's thread: each reading added to the
    //  feed, and a report posted to the window, until the Status that ends it.
    static HRESULT  RunSpeedTest (CassoLinkHost & host, int drive, DriveSpeedFeed & feed, const std::function<void (int percent)> & report);

private:
    struct Run
    {
        DriveTestPageModel               model;
        std::shared_ptr<DriveSpeedFeed>  feed;
    };

    using Stop = DriveTestPageModel::Stop;

    Run  & GetRun       ();
    void   SetVisible   (bool visible);
    void   ApplyModel   ();
    void   Start        ();
    void   StopTest     ();
    void   FocusStop    (Stop stop);
    void   ClickStop    (Stop stop);
    int    LayoutSpeed  (int left, int right, int top);

    std::map<std::string, Run>   m_runs;
    std::string                  m_link;
    LinkCompletionGuard          m_guard;
    RECT                         m_content      = {};
    Stop                         m_focused      = Stop::Count;
    bool                         m_isVisible    = false;

    DxuiLabel             * m_driveLabel    = nullptr;
    DxuiSegmentedControl  * m_drives        = nullptr;
    DxuiLabel             * m_speedHeading  = nullptr;
    DxuiLabel             * m_rpm           = nullptr;
    DriveSpeedGauge       * m_gauge         = nullptr;
    DxuiStripChart        * m_chart         = nullptr;
    DxuiButton            * m_start         = nullptr;
    DxuiButton            * m_stop          = nullptr;
    DxuiLabel             * m_state         = nullptr;
    DxuiLabel             * m_summary       = nullptr;
};
