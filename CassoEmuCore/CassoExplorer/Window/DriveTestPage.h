#pragma once

#include "Pch.h"

#include "CassoExplorer/Actions/LinkCompletionGuard.h"
#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoExplorer/Window/DriveTestAreaPane.h"
#include "CassoExplorer/Window/DriveTestPromptPresenter.h"
#include "CassoExplorer/Window/DriveTestView.h"
#include "CassoLink/Diagnostics/TestDiskId.h"

class CassoLinkHost;
class DriveSpeedFeed;
class DriveTestPrompt;
struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage
//
//  The drive test window's page for one test of a linked computer's drive. The
//  test's settings are at the top, its results in the middle, and the button that
//  starts and stops it at the bottom. A DriveTestView makes the settings and the
//  results of the test.
//
//  A test that erases the disk starts with a disk check on the computer, and a
//  disk with data is erased only when the user confirms, with Cancel as the
//  default button. A test runs on the link's thread, and goes on while the page
//  is hidden or displays another computer's test.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestPage : public DriveTestAreaPane
{
public:
    DriveTestPage (ExplorerContext & context, IDriveTestHost & host);
    ~DriveTestPage() override;

    static constexpr int    kRpmHeightDip        = 40;
    static constexpr int    kGaugeHeightDip      = 40;
    static constexpr int    kChartHeightDip      = 120;
    static constexpr int    kGridHeightDip       = 240;
    static constexpr int    kStepperMapHeightDip = 104;
    static constexpr int    kWordWidthDip        = 64;
    static constexpr size_t kLongLineChars       = 70;
    static constexpr float  kRpmFontDip          = 28.0f;

    //  The page for the link whose root id is `linkId`, shown or hidden. A test
    //  that runs on the link is the one displayed.
    void  Update (const std::wstring & linkId, bool visible);

    //  Displays a test, with the focus on its first control.
    void           ShowTest (DriveTestKind kind);

    //  Starts the page's test, as its Start button does.
    void           Start    () { StartTest(); }
    DriveTestKind  GetKind  () const { return m_kind; }

    //  The test's title, such as "Read/write test".
    static std::wstring  GetTitle (DriveTestKind kind);

    //  Whether a test runs on the link, shown or not.
    bool  IsRunning (const std::string & link) const;

    //  The test that runs on the link, or the last one that did.
    DriveTestKind  GetRunKind (const std::string & link) const;

    //  Whether the page is shown with a test running, whose time counts up.
    bool  IsTiming    () { return m_isVisible && GetRun().model.IsActive(); }
    void  UpdateTimes ();

    //  Sets the drive to test, when the computer has it and no test is running.
    void  SelectDrive (int drive);

    //  The verify's or the stepper test's "Leave the disk formatted as" set
    //  to `format`, when no test is running.
    void  SelectLeaveFormat (DriveTestKind kind, VerifyLeaveFormat format);

    //  The diagnosis of the verify that ended on the link, displayed after
    //  its findings until the next test starts.
    //  hasCause is for a test with failures, whose checklist SetOnFindCause's
    //  function opens.
    void  SetDiagnosisText (const std::string & link, const std::wstring & text, bool hasCause);
    void  SetOnFindCause   (std::function<void()> fn) { m_onFindCause = std::move (fn); }

    //  A run that ended, failed, or was canceled is passed to this function
    //  once, with the link it ran on and the model that has its results. The
    //  window saves it.
    using RunEndedFn = std::function<void (const std::string & link, DriveTestKind kind, const DriveTestPageModel & model)>;

    void  SetOnRunEnded (RunEndedFn fn) { m_onRunEnded = std::move (fn); }

    //  The link of the drive whose page this is.
    const std::string  & GetLink () const { return m_link; }

    //  The function that picks the disk in the drive, for a disk with no ID.
    void  SetChooseDisk (DriveTestPromptPresenter::ChooseDiskFn fn) { m_presenter.SetChooseDisk (std::move (fn)); }

    //  The runs' readings and ends taken from the link's thread, and the
    //  controls set from the shown computer's model.
    void  Refresh();

protected:
    bool  HasSettings    () const override { return true; }
    void  CreateSettings () override;
    int   PlaceSettings  (int left, int right, int top) override;
    void  CreateControls () override;
    void  PlaceControls  (int left, int right, int top) override;

private:
    struct Run
    {
        DriveTestPageModel                model;
        std::shared_ptr<DriveSpeedFeed>   feed;
        std::shared_ptr<DriveTestPrompt>  prompt;
    };

    using WorkFn = std::function<HRESULT (CassoLinkHost & host, const std::function<void (int)> & report, const std::function<bool()> & isCanceled)>;

    Run  & GetRun       ();
    void   SetKind      (DriveTestKind kind);
    void   ApplyModel   ();
    void   StartTest    ();
    WorkFn BeginRun     (Run & run);
    void   StopTest     ();
    void   SubmitRun    (const WorkFn & work);
    void   TakeFeed     (Run & run);
    void   SaveCapture  ();
    void   SaveEndedRun (const std::string & link, Run & run);
    void   ShowPrompts  (Run & run);

    ExplorerContext                 & m_context;
    std::map<std::string, Run>        m_runs;
    std::string                       m_link;
    LinkCompletionGuard               m_guard;
    DriveTestPromptPresenter          m_presenter;
    RunEndedFn                        m_onRunEnded;
    std::function<void()>             m_onFindCause;
    DriveTestKind                     m_kind  = DriveTestKind::Speed;
    std::unique_ptr<DriveTestView>    m_view;
    DxuiLabel                       * m_intro = nullptr;
};
