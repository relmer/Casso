#include "Pch.h"

#include "CassoExplorer/Window/DriveSuitePage.h"
#include "CassoExplorer/Model/DriveTestHelp.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "CassoExplorer/Window/DriveAlignmentChart.h"
#include "CassoExplorer/Window/DriveSpeedGauge.h"
#include "CassoExplorer/Window/DriveStepperMap.h"
#include "CassoExplorer/Window/DriveSuiteSegments.h"
#include "CassoExplorer/Window/DriveVerifyGrid.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoLink/CassoLinkSession.h"
#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::DriveSuitePage
//
////////////////////////////////////////////////////////////////////////////////

DriveSuitePage::DriveSuitePage (ExplorerContext & context, IDriveTestHost & host)
    : DriveTestAreaPane (host),
      m_context         (context),
      m_leave           (*this, DriveTestKind::Verify)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::~DriveSuitePage
//
//  A disk check's wait ends unconfirmed, so the link's thread isn't left
//  waiting for an answer.
//
////////////////////////////////////////////////////////////////////////////////

DriveSuitePage::~DriveSuitePage()
{
    if (m_suite.GetPrompt() != nullptr)
    {
        m_suite.GetPrompt()->Abandon();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::Open
//
//  The link, slot, and drive number are in the link's root id. A suite
//  that ended is cleared so the page starts at the options.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::Open (const std::wstring & linkId, DriveSuiteKind kind, const DriveHistory & history)
{
    std::wstring        link;
    int                 slot       = 0;
    int                 drive      = 0;
    CassoLinkSession  * session    = nullptr;
    DriveController     controller = DriveController::DiskII;
    bool                isParsed   = TreeModel::TryParseLinkId (linkId, link, slot, drive);



    m_failure.clear();

    if (isParsed)
    {
        m_link  = TextEncoding::WideToNarrow (link);
        session = (m_context.app.links != nullptr) ? m_context.app.links->GetSession (m_link) : nullptr;

        if (session != nullptr)
        {
            controller = DriveTestPageModel::GetControllerType (session->GetClient(), (Byte) slot);
        }

        if (!IsRunning())
        {
            m_suite.Reset();
            m_suite.SetDrive        (drive, (Byte) slot, controller);
            m_suite.SetKind         (kind);
            m_suite.SetDriveHistory (history.lastGoodRpm, history.isVerified);
        }
    }

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::Start
//
//  The suite runs on the link's thread, through the session's queue. Its
//  completion has no message: the page's state line has how it ended.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveSuitePage::Start()
{
    HRESULT                hr        = S_OK;
    int                    drive     = m_suite.GetDrive();
    DriveSuiteRun::WorkFn  work;
    bool                   isStarted = false;



    if (!m_suite.CanStart() || m_context.app.links == nullptr)
    {
        return false;
    }

    m_failure.clear();
    m_suite.Start();
    BAIL_OUT_IF (!IsRunning(), S_OK);

    work = m_suite.GetWork();

    hr = m_context.app.links->Submit (m_link, [drive, work] (CassoLinkSession & session)
    {
        return session.RunDriveTest (drive, [work] (CassoLinkHost & host, LinkOperation &, const std::function<void (int)> & report, const std::function<bool()> & isCanceled)
        {
            return work (host, report, isCanceled);
        });
    },
    m_guard.Guard ([] (const LinkOperation &) { return std::wstring(); }));

    if (FAILED (hr))
    {
        m_failure = GetKindText (m_suite.GetKind()).startError;

        m_suite.Reset();
    }

    isStarted = SUCCEEDED (hr);

    RequestRebuild();

Error:
    return isStarted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::Stop
//
//  The session's Cancel is sent to the Apple between readings.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::Stop()
{
    CassoLinkSession  * session = nullptr;



    if (!m_suite.CanStop())
    {
        return;
    }

    m_suite.RequestStop();

    session = (m_context.app.links != nullptr) ? m_context.app.links->GetSession (m_link) : nullptr;

    if (session != nullptr)
    {
        session->Cancel();
    }

    ApplyModel();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::Refresh
//
//  Every suite takes its feeds, shown or not. A disk check's messages are
//  displayed, and the end of a suite is passed to the window once. The
//  controls are rebuilt when the suite's state or its steps changed, and
//  set from the model otherwise.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::Refresh()
{
    bool  isEnded = false;



    if (m_suite.GetPrompt() != nullptr && IsRunning())
    {
        m_presenter.Show (m_context, m_host.GetHwnd(), *m_suite.GetPrompt(), GetKindText (m_suite.GetKind()).title);
    }

    isEnded = m_suite.Refresh();

    if (m_isVisible)
    {
        if (m_suite.GetState() != m_builtState)
        {
            RequestRebuild();
        }
        else
        {
            ApplyModel();
        }
    }

    if (isEnded && m_onRunEnded)
    {
        m_onRunEnded (m_link, m_suite);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::UpdateTimes
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::UpdateTimes()
{
    if (m_isVisible && IsRunning() && m_builtState == DriveSuiteRun::State::Running)
    {
        ApplyModel();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::CreateControls
//
//  Before the suite starts, a row for each step it will run. Once it starts, the
//  segments, the tiles, the live results, and a dot for each step, too.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::CreateControls()
{
    static const wchar_t * const          s_captions[kTileCount] = { L"Speed", L"Current track", L"Failed sectors" };
    std::vector<DriveSuiteRun::StepView>  steps                  = m_suite.GetSteps();
    DriveSuiteRun::State                  state                  = m_suite.GetState();
    bool                                  isSetup                = state == DriveSuiteRun::State::Setup;



    m_builtState = state;
    m_builtSteps = steps.size();

    if (!isSetup)
    {
        m_segments = m_panel->CreateChild<DriveSuiteSegments>();
        m_summary  = CreateLabel (L"", DxuiTextRole::Muted);

        for (size_t index = 0; index < kTileCount; index++)
        {
            m_tileCaptions[index] = CreateLabel (s_captions[index], DxuiTextRole::Muted);
            m_tileValues[index]   = CreateLabel (s_kpszEmDash);
            m_tileValues[index]->SetFontSizeDip (kTileFontDip);
            m_tileCaptions[index]->SetVisible (index != 0 || HasSpeed());
            m_tileValues[index]->SetVisible   (index != 0 || HasSpeed());
        }
    }

    m_stepsHeading = CreateSectionHeading (L"Steps");

    for (const DriveSuiteRun::StepView & step : steps)
    {
        StepRow  row;

        row.dot    = isSetup ? nullptr : m_panel->CreateChild<DxuiStatusDot>();
        row.name   = CreateLabel (step.name);
        row.detail = CreateLabel (step.detailText, DxuiTextRole::Muted);
        row.time   = CreateLabel (step.timeText, DxuiTextRole::Muted);
        row.state  = CreateLabel (step.stateText, DxuiTextRole::Muted);

        row.detail->SetVisible (isSetup);
        row.time->SetVisible   (isSetup);

        m_rows.push_back (row);
    }

    if (!isSetup)
    {
        CreateLive();

        AddStop (*m_grid);
        AddStop (*m_stepperMap);
        AddStop (*m_alignChart);
    }

    ApplyModel();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::GetKindText
//
////////////////////////////////////////////////////////////////////////////////

const DriveSuitePage::KindText & DriveSuitePage::GetKindText (DriveSuiteKind kind)
{
    static const KindText  s_kFull =
    {
        L"Full suite",
        L"Checks the disk, formats track 0, measures the speed for 10 seconds, runs the stepper test, "
        L"then runs the read/write test with every pattern. The suite erases the disk, so use a scratch disk. "
        L"At the end, you can insert a commercial disk for the alignment test.",
        L"The suite couldn't be started."
    };
    static const KindText  s_kSurface =
    {
        L"Surface test",
        L"Finds bad spots on a disk. Writes every pattern to the disk, reads each one several times, "
        L"and measures the speed before and after. The surface test erases the disk.",
        L"The surface test couldn't be started."
    };
    static const KindText  s_kQuick =
    {
        L"Quick suite",
        L"A shorter check for after you clean the head or adjust the speed. Measures the speed for 10 seconds, runs the stepper test "
        L"on whole tracks only, then runs the read/write test once with Dense and once with Sparse. "
        L"It doesn't count toward verifying the drive. The suite erases the disk, so use a scratch disk.",
        L"The suite couldn't be started."
    };
    static const KindText  s_kReadWrite =
    {
        L"Read/write test",
        L"Runs the read/write test with two passes of every pattern. The test erases the disk, so use a scratch disk.",
        L"The read/write test couldn't be started."
    };



    return (kind == DriveSuiteKind::Surface) ? s_kSurface
         : (kind == DriveSuiteKind::Quick)   ? s_kQuick
         : (kind == DriveSuiteKind::ReadWrite) ? s_kReadWrite
                                               : s_kFull;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::ClearControls
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::ClearControls()
{
    m_rows.clear();

    m_description = m_warning = m_summary = m_stepsHeading = m_passesLabel = nullptr;

    m_passes   = nullptr;
    m_neighbor = nullptr;
    m_segments = nullptr;

    m_tileCaptions.fill (nullptr);
    m_tileValues.fill   (nullptr);

    m_rpm        = nullptr;
    m_grid       = nullptr;
    m_stepperMap = nullptr;
    m_alignChart = nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::CreateSettings
//
//  The passes of each pattern, the neighbor-track check, and "Leave the
//  disk formatted as", which is the verify's of the options model. Only the
//  full suite has a choice of passes, and the quick suite has no neighbor-track
//  check.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::CreateSettings()
{
    ClearControls();

    if (m_suite.GetState() == DriveSuiteRun::State::Setup)
    {
        m_description = CreateLabel (GetKindText (m_suite.GetKind()).description, DxuiTextRole::Muted);

        if (IsSurface() && !m_suite.IsDriveVerified())
        {
            m_warning = CreateLabel (SurfaceTest::kNotVerifiedText);
        }
    }

    CreateHelpLink (GetHelpSection (m_suite.GetKind()));

    if (HasPasses())
    {
        m_passesLabel = CreateLabel (L"Passes of each pattern");

        m_passes = m_panel->CreateChild<DxuiSegmentedControl>();
        m_passes->SetSegments (DriveTestPageModel::GetPassLabels());
        m_passes->SetOnChange ([this] (int index)
        {
            m_suite.GetOptions().SelectPassIndex (index);
            ApplyModel();
        });

        AddStop (*m_passes);
    }

    if (HasNeighborCheck())
    {
        m_neighbor = m_panel->CreateChild<DxuiCheckbox> (L"Check neighboring tracks for damage");
        m_neighbor->SetOnChange ([this] (bool isChecked)
        {
            m_suite.GetOptions().SetNeighborCheck (isChecked);
            ApplyModel();
        });

        AddStop (*m_neighbor);
    }

    m_leave.Create ([this]() -> DriveTestPageModel & { return m_suite.GetOptions(); }, [this]() { ApplyModel(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::GetHelpSection
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveSuitePage::GetHelpSection (DriveSuiteKind kind)
{
    std::string  section;



    switch (kind)
    {
        case DriveSuiteKind::Full:    section = DriveTestHelp::kFullSuiteSection;                     break;
        case DriveSuiteKind::Quick:   section = DriveTestHelp::kQuickSuiteSection;                    break;
        case DriveSuiteKind::Surface: section = DriveTestHelp::GetTestSection (SurfaceTest::kTestId); break;
        case DriveSuiteKind::ReadWrite: section = DriveTestHelp::GetTestSection (TrackVerifyTest::kTestId); break;
    }

    return section;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::PlaceSettings
//
////////////////////////////////////////////////////////////////////////////////

int DriveSuitePage::PlaceSettings (int left, int right, int top)
{
    if (m_description != nullptr)
    {
        top = PlaceText (*m_description, left, right, top, kIntroGapDip);
    }

    if (m_warning != nullptr)
    {
        top = PlaceText (*m_warning, left, right, top, kIntroGapDip);
    }

    if (m_passes != nullptr)
    {
        top = PlaceSetting (m_passesLabel, *m_passes, m_passes->GetMinWidthPx (m_host.GetScaler()), left, top);
    }

    if (m_neighbor != nullptr)
    {
        top = PlaceSetting (nullptr, *m_neighbor, ToPx (kCheckboxWidthDip), left, top);
    }

    return m_leave.Place (left, right, top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::CreateLive
//
//  The controls of the live results: the speed's reading, the verify's
//  grid, the stepper test's map, and the alignment test's chart. Only the
//  running step's is visible.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::CreateLive()
{
    m_rpm = m_panel->CreateChild<DxuiLabel>();
    m_rpm->SetTextRole    (DxuiTextRole::Body);
    m_rpm->SetFontSizeDip (kRpmFontDip);

    m_grid       = m_panel->CreateChild<DriveVerifyGrid>();
    m_stepperMap = m_panel->CreateChild<DriveStepperMap>();
    m_alignChart = m_panel->CreateChild<DriveAlignmentChart>();

    m_grid->GetTips().SetHost       (m_host.GetPopupHost(), m_panel);
    m_stepperMap->GetTips().SetHost (m_host.GetPopupHost(), m_panel);
    m_alignChart->GetTips().SetHost (m_host.GetPopupHost(), m_panel);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::ApplyModel
//
//  The controls set from the model. A step list that changed length, which
//  a leave format does before the suite starts, is built again.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::ApplyModel()
{
    std::vector<DriveSuiteRun::StepView>  steps  = m_suite.GetSteps();
    std::vector<DriveSuiteStepState>      states;



    if (m_stepsHeading == nullptr)
    {
        return;
    }

    if (steps.size() != m_rows.size())
    {
        RequestRebuild();
        return;
    }

    for (size_t index = 0; index < steps.size(); index++)
    {
        m_rows[index].detail->SetText (steps[index].detailText);
        m_rows[index].time->SetText (steps[index].timeText);
        m_rows[index].state->SetText (steps[index].stateText);
        states.push_back (steps[index].state);

        if (m_rows[index].dot != nullptr)
        {
            m_rows[index].dot->SetColorFn   ([state = steps[index].state] (const IDxuiTheme & theme) { return DriveSuiteSegments::GetDotColor  (state, theme); });
            m_rows[index].state->SetColorFn ([state = steps[index].state] (const IDxuiTheme & theme) { return DriveSuiteSegments::GetTextColor (state, theme); });
        }
    }

    ApplyOptions();

    if (m_segments != nullptr)
    {
        m_segments->SetStates (states);
        m_summary->SetText    (m_suite.GetSummaryText());

        ApplyLive();
        ApplyTiles();
    }

    SetNote   (kErasesNote);
    SetStatus (m_failure.empty() ? m_suite.GetStateText() : m_failure, !m_failure.empty(), m_suite.GetClockText());

    if (IsRunning())
    {
        SetAction (L"Stop", false, m_suite.CanStop(), [this]() { Stop(); });
    }
    else
    {
        SetAction (L"Start", true, m_suite.CanStart(), [this]() { Start(); });
    }

    m_host.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::ApplyOptions
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::ApplyOptions()
{
    const DriveTestPageModel  & options   = m_suite.GetOptions();
    bool                        canChange = !IsRunning();



    if (m_passes != nullptr)
    {
        m_passes->SetSelected (options.GetPassIndex());
        m_passes->SetEnabled  (canChange);
    }

    if (m_neighbor != nullptr)
    {
        m_neighbor->SetChecked (options.IsNeighborCheck());
        m_neighbor->SetEnabled (canChange);
    }

    if (m_leave.Apply (options, canChange))
    {
        LayoutAgain();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::ApplyLive
//
//  The running step's results: the speed's latest reading, the verify's
//  sectors, the stepper test's reads, or the alignment test's. After the
//  suite ends, none is displayed, since the saved run has them.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::ApplyLive()
{
    size_t                      current   = m_suite.GetCurrentStep();
    bool                        isRunning = IsRunning() && current < m_suite.GetPlan().size();
    DriveSuiteStepKind          kind      = isRunning ? m_suite.GetPlan()[current].kind : DriveSuiteStepKind::CheckAndFormat;
    const DriveTestPageModel  * model     = isRunning ? m_suite.GetStepModel ((kind == DriveSuiteStepKind::Leave && current > 0) ? current - 1 : current) : nullptr;
    bool                        isSpeed   = model != nullptr && kind == DriveSuiteStepKind::Speed;
    bool                        isVerify  = model != nullptr && (kind == DriveSuiteStepKind::Verify || kind == DriveSuiteStepKind::Leave);
    bool                        isStep    = model != nullptr && kind == DriveSuiteStepKind::Stepper;
    bool                        isAlign   = model != nullptr && kind == DriveSuiteStepKind::Alignment;
    bool                        isChanged = m_rpm->IsVisible() != isSpeed || m_grid->IsVisible() != isVerify || m_stepperMap->IsVisible() != isStep ||
                                            m_alignChart->IsVisible() != isAlign;



    m_rpm->SetVisible         (isSpeed);
    m_grid->SetVisible        (isVerify);
    m_stepperMap->SetVisible  (isStep);
    m_alignChart->SetVisible  (isAlign);

    if (isChanged)
    {
        LayoutAgain();
    }

    if (!isVerify)
    {
        m_grid->GetTips().Hide();
    }

    if (!isStep)
    {
        m_stepperMap->GetTips().Hide();
    }

    if (isSpeed)
    {
        m_rpm->SetText    (model->GetRpmText());
        m_rpm->SetColorFn (DriveSpeedGauge::GetSpeedColorFn (model->HasReading(), model->GetLatest()));
    }

    if (isVerify)
    {
        m_grid->SetSectors     (model->GetSectors());
        m_grid->SetActiveTrack (model->GetActiveTrack(), model->IsActiveTrackWriting(), model->GetWrittenTracks());
    }

    if (isStep)
    {
        m_stepperMap->SetRun (model->GetStepperRun());
    }

    if (isAlign)
    {
        m_alignChart->SetRun       (model->GetAlignmentRun());
        m_alignChart->SetFocusable (model->HasAlignmentReads());
    }
    else
    {
        m_alignChart->GetTips().Hide();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::ApplyTiles
//
//  The speed step's latest reading, the track the running verify is on, and
//  the sectors that failed in the running verify, or the last one to run.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::ApplyTiles()
{
    const std::vector<DriveSuiteStep>  & plan     = m_suite.GetPlan();
    size_t                               current  = m_suite.GetCurrentStep();
    const DriveTestPageModel           * model    = nullptr;
    std::wstring                         speed    = s_kpszEmDash;
    std::wstring                         track    = s_kpszEmDash;
    std::wstring                         failed   = s_kpszEmDash;
    int                                  failures = 0;
    DxuiLabel::ColorFn                   colorFn;



    if (m_tileValues[0] == nullptr)
    {
        return;
    }

    for (size_t index = 0; index < plan.size(); index++)
    {
        model = m_suite.GetStepModel (index);

        if (model == nullptr || index > current)
        {
            continue;
        }

        if (plan[index].kind == DriveSuiteStepKind::Speed && !model->GetRpmText().empty())
        {
            speed   = model->GetRpmText();
            colorFn = DriveSpeedGauge::GetSpeedColorFn (model->HasReading(), model->GetLatest());
        }

        if (plan[index].kind == DriveSuiteStepKind::Verify || plan[index].kind == DriveSuiteStepKind::Leave)
        {
            failures = 0;

            for (const VerifySector & sector : model->GetSectors())
            {
                failures += (sector.failures > 0) ? 1 : 0;
            }

            failed = std::format (L"{}", failures);
            track  = (model->GetActiveTrack() >= 0) ? std::format (L"{}", model->GetActiveTrack()) : std::wstring (s_kpszEmDash);
        }
    }

    m_tileValues[0]->SetText    (speed);
    m_tileValues[0]->SetColorFn (colorFn);
    m_tileValues[1]->SetText    (track);
    m_tileValues[2]->SetText    (failed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::PlaceControls
//
//  Before the suite starts, the steps in a column with the result, the time, and
//  the state at the right. Once it starts, the segments, the tiles, and the steps
//  beside the live results.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::PlaceControls (int left, int right, int top)
{
    int  gap     = ToPx (kRowGapDip);
    int  rowH    = ToPx (kRowHeightDip);
    int  stateL  = right - ToPx (kStateWidthDip);
    int  timeL   = stateL - gap - ToPx (kTimeWidthDip);
    int  detailL = timeL - gap - ToPx (kDetailWidthDip);



    if (m_segments != nullptr)
    {
        PlaceLive (left, right, PlaceTiles (left, right, PlaceHeader (left, right, top)));
        return;
    }

    m_panel->PlaceChild (*m_stepsHeading, RECT { left, top, right, top + ToPx (kHeadingHeightDip) });
    top += ToPx (kHeadingHeightDip) + gap;

    for (const StepRow & row : m_rows)
    {
        m_panel->PlaceChild (*row.name,   RECT { left, top, detailL - gap, top + rowH });
        m_panel->PlaceChild (*row.detail, RECT { detailL, top, timeL - gap, top + rowH });
        m_panel->PlaceChild (*row.time,   RECT { timeL, top, stateL - gap, top + rowH });
        m_panel->PlaceChild (*row.state,  RECT { stateL, top, right, top + rowH });
        top += rowH;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::PlaceHeader
//
//  The segments and the summary. Returns where the next row goes.
//
////////////////////////////////////////////////////////////////////////////////

int DriveSuitePage::PlaceHeader (int left, int right, int top)
{
    m_panel->PlaceChild (*m_segments, RECT { left, top, right, top + ToPx (kProgressHeightDip) });
    top += ToPx (kProgressHeightDip) + ToPx (kRowGapDip);

    m_panel->PlaceChild (*m_summary, RECT { left, top, right, top + ToPx (kRowHeightDip) });

    return top + ToPx (kRowHeightDip) + ToPx (kRowGapDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::PlaceTiles
//
//  The tiles side by side, each a caption over its value. The read/write test
//  has no speed tile. Returns where the next row goes.
//
////////////////////////////////////////////////////////////////////////////////

int DriveSuitePage::PlaceTiles (int left, int right, int top)
{
    int  gap      = ToPx (kRowGapDip);
    int  captionH = ToPx (kTileCaptionDip);
    int  tileH    = ToPx (kTileHeightDip);
    int  tileW    = (right - left - gap * (kTileCount - 1)) / kTileCount;
    int  x        = left;
    int  first    = HasSpeed() ? 0 : 1;



    for (size_t index = (size_t) first; index < kTileCount; index++)
    {
        m_panel->PlaceChild (*m_tileCaptions[index], RECT { x, top, x + tileW, top + captionH });
        m_panel->PlaceChild (*m_tileValues[index],   RECT { x, top + captionH, x + tileW, top + tileH });
        x += tileW + gap;
    }

    return top + tileH + ToPx (kSectionGapDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::PlaceLive
//
//  The steps in a column at the left, and beside them the live controls at
//  `top`, all in the same place, since only the running step's is shown.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::PlaceLive (int left, int right, int top)
{
    int  gap    = ToPx (kRowGapDip);
    int  rowH   = ToPx (kRowHeightDip);
    int  stepsR = (std::min) (right, left + ToPx (kStepsWidthDip));
    int  stateL = stepsR - ToPx (kStepStateDip);
    int  liveL  = (std::min) (right, stepsR + ToPx (kSectionGapDip));
    int  dotPx  = (int) std::ceil (DxuiStatusDot::GetDiameterPx (m_host.GetScaler()));
    int  nameL  = left + dotPx + ToPx (kDotGapDip);
    int  dotTop = (rowH - dotPx) / 2;
    int  y      = top;



    m_panel->PlaceChild (*m_stepsHeading, RECT { left, y, stepsR, y + ToPx (kHeadingHeightDip) });
    y += ToPx (kHeadingHeightDip) + gap;

    for (const StepRow & row : m_rows)
    {
        m_panel->PlaceChild (*row.dot,   RECT { left, y + dotTop, left + dotPx, y + dotTop + dotPx });
        m_panel->PlaceChild (*row.name,  RECT { nameL, y, stateL - gap, y + rowH });
        m_panel->PlaceChild (*row.state, RECT { stateL, y, stepsR, y + rowH });
        y += rowH;
    }

    m_panel->PlaceChild (*m_rpm,        RECT { liveL, top, right, top + ToPx (kRpmHeightDip) });
    m_panel->PlaceChild (*m_grid,       RECT { liveL, top, right, top + ToPx (kGridHeightDip) });
    m_panel->PlaceChild (*m_stepperMap, RECT { liveL, top, right, top + ToPx (kMapHeightDip) });
    m_panel->PlaceChild (*m_alignChart, RECT { liveL, top, right, top + ToPx ((int) std::ceil (DriveAlignmentChart::GetHeightDip())) });
}
