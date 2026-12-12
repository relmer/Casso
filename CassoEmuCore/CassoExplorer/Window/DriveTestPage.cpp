#include "Pch.h"

#include "CassoExplorer/Window/DriveTestPage.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/DriveSpeedFeed.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "CassoExplorer/Window/DriveSpeedGauge.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IExplorerWindow.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/CassoLinkSession.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::DriveTestPage
//
////////////////////////////////////////////////////////////////////////////////

DriveTestPage::DriveTestPage (ExplorerPreviewManager & manager, ExplorerContext & context)
    : PreviewView (manager, context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::~DriveTestPage
//
////////////////////////////////////////////////////////////////////////////////

DriveTestPage::~DriveTestPage() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::Create
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::Create()
{
    m_driveLabel = m_context.window.CreateChild<DxuiLabel>();
    m_driveLabel->SetText     (L"Drive");
    m_driveLabel->SetTextRole (DxuiTextRole::Body);

    m_drives = m_context.window.CreateChild<DxuiSegmentedControl>();
    m_drives->SetOnChange ([this] (int index)
    {
        GetRun().model.SelectIndex (index);
        ApplyModel();
    });

    m_speedHeading = m_context.window.CreateChild<DxuiLabel>();
    m_speedHeading->SetText        (L"Speed");
    m_speedHeading->SetTextRole    (DxuiTextRole::Heading);
    m_speedHeading->SetFontSizeDip (kHeadingFontDip);
    m_speedHeading->SetFontWeight  (DxuiFontWeight::SemiBold);

    m_rpm = m_context.window.CreateChild<DxuiLabel>();
    m_rpm->SetTextRole    (DxuiTextRole::Body);
    m_rpm->SetFontSizeDip (kRpmFontDip);

    m_gauge = m_context.window.CreateChild<DriveSpeedGauge>();
    m_gauge->SetRange      (DriveTestPageModel::kGaugeLowRpm, DriveTestPageModel::kGaugeHighRpm);
    m_gauge->SetTargetBand (DriveTestPageModel::kTargetLowRpm, DriveTestPageModel::kTargetHighRpm);

    m_chart = m_context.window.CreateChild<DxuiStripChart>();
    m_chart->SetWindowMs   (DriveSpeedRun::kWindowMs);
    m_chart->SetValueRange (DriveTestPageModel::kGaugeLowRpm, DriveTestPageModel::kGaugeHighRpm);
    m_chart->SetTargetBand (DriveTestPageModel::kTargetLowRpm, DriveTestPageModel::kTargetHighRpm);

    m_start = m_context.window.CreateChild<DxuiButton> (L"Start");
    m_start->SetVariant (DxuiButton::Variant::Primary);
    m_start->SetOnClick ([this]() { Start(); });

    m_stop = m_context.window.CreateChild<DxuiButton> (L"Stop");
    m_stop->SetOnClick ([this]() { StopTest(); });

    m_state = m_context.window.CreateChild<DxuiLabel>();
    m_state->SetTextRole (DxuiTextRole::Body);

    m_summary = m_context.window.CreateChild<DxuiLabel>();
    m_summary->SetTextRole (DxuiTextRole::Muted);

    SetVisible (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::Layout
//
//  One column, no wider than kPageWidthDip: the drive picker, then each
//  test's section under the last.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::Layout (const RECT & content)
{
    const DxuiDpiScaler  & scaler  = m_context.scaler;
    int                    pad     = scaler.ToPx (kPaddingDip);
    int                    left    = content.left + pad;
    int                    right   = (std::max) (left, (std::min) ((int) content.right - pad, left + scaler.ToPx (kPageWidthDip)));
    int                    top     = content.top + pad;
    int                    labelW  = scaler.ToPx (kDriveLabelWidthDip);
    int                    pickerH = scaler.ToPx (kButtonHeightDip);



    m_content = content;

    m_driveLabel->Layout (RECT { left, top, left + labelW, top + pickerH }, scaler);
    m_drives->Layout     (RECT { left + labelW, top, left + labelW + scaler.ToPx (kPickerWidthDip), top + pickerH }, scaler);
    top += pickerH + scaler.ToPx (kSectionGapDip);

    top = LayoutSpeed (left, right, top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::LayoutSpeed
//
//  The speed section from `top` down; returns where the next section goes.
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestPage::LayoutSpeed (int left, int right, int top)
{
    const DxuiDpiScaler  & scaler  = m_context.scaler;
    int                    gap     = scaler.ToPx (kRowGapDip);
    int                    labelH  = scaler.ToPx (kLabelHeightDip);
    int                    buttonW = scaler.ToPx (kButtonWidthDip);
    int                    buttonH = scaler.ToPx (kButtonHeightDip);



    m_speedHeading->Layout (RECT { left, top, right, top + scaler.ToPx (kHeadingHeightDip) }, scaler);
    top += scaler.ToPx (kHeadingHeightDip) + gap;

    m_rpm->Layout (RECT { left, top, right, top + scaler.ToPx (kRpmHeightDip) }, scaler);
    top += scaler.ToPx (kRpmHeightDip) + gap;

    m_gauge->Layout (RECT { left, top, right, top + scaler.ToPx (kGaugeHeightDip) }, scaler);
    top += scaler.ToPx (kGaugeHeightDip) + gap;

    m_chart->Layout (RECT { left, top, right, top + scaler.ToPx (kChartHeightDip) }, scaler);
    top += scaler.ToPx (kChartHeightDip) + gap;

    m_summary->Layout (RECT { left, top, right, top + labelH }, scaler);
    top += labelH + gap;

    m_start->Layout (RECT { left, top, left + buttonW, top + buttonH }, scaler);
    m_stop->Layout  (RECT { left + buttonW + gap, top, left + 2 * buttonW + gap, top + buttonH }, scaler);
    top += buttonH + gap;

    m_state->Layout (RECT { left, top, right, top + labelH }, scaler);
    top += labelH + scaler.ToPx (kSectionGapDip);

    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::Hide
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::Hide()
{
    SetVisible (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::Update
//
//  The drive map is read again each time, so a drive that appears or goes
//  away while the page is visible is picked up.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::Update (const std::wstring & linkId, bool visible)
{
    std::wstring         link;
    int                  slot    = 0;
    int                  drive   = 0;
    CassoLinkSession   * session = nullptr;
    std::string          name;



    if (visible && TreeModel::TryParseLinkId (linkId, link, slot, drive))
    {
        name = TextEncoding::WideToNarrow (link);

        if (name != m_link)
        {
            m_link = name;
            m_chart->Clear();

            for (const SpeedReading & reading : GetRun().model.GetRun().GetReadings())
            {
                m_chart->Add (reading.timeMs, reading.rpm);
            }
        }

        session = (m_context.app.links != nullptr) ? m_context.app.links->GetSession (m_link) : nullptr;
        GetRun().model.SetDriveMap (session != nullptr ? session->GetDriveMap() : (Byte) 0);
    }

    SetVisible (visible && !m_link.empty());
    Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::Refresh
//
//  Every Apple's run takes its feed, so a run ends while another Apple's
//  page is shown; the shown Apple's readings go on the chart as well.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::Refresh()
{
    HRESULT          hr = S_OK;
    CassoLinkStatus  status;



    for (auto & [name, run] : m_runs)
    {
        if (run.feed == nullptr)
        {
            continue;
        }

        for (const SpeedReading & reading : run.feed->TakeReadings())
        {
            run.model.AddReading (reading.timeMs, reading.rpm);

            if (name == m_link)
            {
                m_chart->Add (reading.timeMs, reading.rpm);
            }
        }

        if (run.feed->TryTakeEnd (hr, status))
        {
            run.model.Finish (hr, status);
            run.feed.reset();
        }
    }

    ApplyModel();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::GetRun
//
////////////////////////////////////////////////////////////////////////////////

DriveTestPage::Run & DriveTestPage::GetRun()
{
    return m_runs[m_link];
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::SetVisible
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::SetVisible (bool visible)
{
    IDxuiControl  * controls[] = { m_driveLabel, m_drives, m_speedHeading, m_rpm, m_gauge, m_chart, m_start, m_stop, m_state, m_summary };



    m_isVisible = visible;

    if (!visible)
    {
        FocusStop (Stop::Count);
    }

    for (IDxuiControl * control : controls)
    {
        control->SetVisible (visible);
    }

    if (visible)
    {
        Layout (m_content);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::ApplyModel
//
//  The controls set from the shown Apple's model. A focused control that is
//  hidden or disabled passes focus to the next stop, or the one before it.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::ApplyModel()
{
    const DriveTestPageModel  & model = GetRun().model;
    std::vector<std::wstring>   labels;
    Stop                        next  = Stop::Count;



    for (int drive : model.GetDrives())
    {
        labels.push_back (std::format (L"Drive {}", drive));
    }

    if (labels != m_drives->GetSegments())
    {
        m_drives->SetSegments (labels);
    }

    m_drives->SetSelected    (model.GetSelectedIndex());
    m_drives->SetVisible     (m_isVisible && !labels.empty());
    m_driveLabel->SetVisible (m_isVisible && !labels.empty());

    for (int index = 0; index < (int) labels.size(); index++)
    {
        m_drives->SetSegmentEnabled (index, !model.IsActive() || index == model.GetSelectedIndex());
    }

    m_rpm->SetText       (model.GetRpmText());
    m_summary->SetText   (model.GetSummaryText());
    m_state->SetText     (model.GetStateText());
    m_state->SetTextRole (model.GetState() == DriveTestState::Failed ? DxuiTextRole::Error : DxuiTextRole::Body);

    if (model.HasReading())
    {
        m_gauge->SetValue (model.GetLatest());
    }
    else
    {
        m_gauge->ClearValue();
    }

    m_start->SetEnabled (model.CanStart());
    m_stop->SetEnabled  (model.CanStop());

    if (m_focused != Stop::Count && !model.IsStopAvailable (m_focused))
    {
        next = model.GetTabStop (m_focused, false);
        FocusStop (next != Stop::Count ? next : model.GetTabStop (m_focused, true));
    }

    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::Start
//
//  The test runs on the link's thread, through the session's queue. Its
//  completion has no message: the page's state line has how the run ended.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::Start()
{
    HRESULT                          hr    = S_OK;
    Run                            & run   = GetRun();
    int                              drive = run.model.GetSelectedDrive();
    std::shared_ptr<DriveSpeedFeed>  feed  = std::make_shared<DriveSpeedFeed>();



    BAIL_OUT_IF (!run.model.CanStart() || m_context.app.links == nullptr, S_OK);

    run.model.Start();
    run.feed = feed;
    m_chart->Clear();

    hr = m_context.app.links->Submit (m_link, [drive, feed] (CassoLinkSession & session)
    {
        return session.RunDriveTest (drive, [drive, feed] (CassoLinkHost & host, LinkOperation &, const std::function<void (int)> & report, const std::function<bool()> &)
        {
            return RunSpeedTest (host, drive, *feed, report);
        });
    },
    m_guard.Guard ([] (const LinkOperation &) { return std::wstring(); }));

    if (FAILED (hr))
    {
        run.model.Fail (L"The drive test couldn't be started.");
        run.feed.reset();
    }

Error:
    ApplyModel();
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::StopTest
//
//  The session's Cancel reaches the Apple between readings.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::StopTest()
{
    CassoLinkSession  * session = nullptr;



    if (!GetRun().model.CanStop())
    {
        return;
    }

    GetRun().model.RequestStop();
    session = (m_context.app.links != nullptr) ? m_context.app.links->GetSession (m_link) : nullptr;

    if (session != nullptr)
    {
        session->Cancel();
    }

    ApplyModel();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::RunSpeedTest
//
//  A reading's time is the PC's clock as it arrives. Each report posts a
//  message to the window, which refreshes the page.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestPage::RunSpeedTest (CassoLinkHost & host, int drive, DriveSpeedFeed & feed, const std::function<void (int percent)> & report)
{
    HRESULT          hr        = S_OK;
    CassoLinkStatus  status;
    const Byte       request[] = { (Byte) drive };



    hr = host.RunDriveTest (CassoLinkCodec::kDriveTestSpeed, request, [&feed, &report] (const CassoLinkPacket & packet)
    {
        HRESULT  hrReading = S_OK;
        double   rpm       = 0.0;



        if (packet.command != CassoLinkCodec::kDriveTestSpeedReading)
        {
            return;
        }

        hrReading = DriveSpeedTest::DecodeReading (packet.payload, rpm);

        if (SUCCEEDED (hrReading))
        {
            feed.AddReading ((int64_t) GetTickCount64(), rpm);
            report (0);
        }
    }, status);

    feed.Finish (hr, status);
    report (0);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::HandleFocusEntered
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::HandleFocusEntered (bool forward)
{
    if (m_isVisible)
    {
        FocusStop (GetRun().model.GetEntryStop (forward));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::HandleTabKey
//
//  False once the walk passes the first or last stop, so the walk moves on
//  to the next pane.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPage::HandleTabKey (const DxuiKeyEvent & ev)
{
    if (!m_isVisible || m_focused == Stop::Count)
    {
        return false;
    }

    FocusStop (GetRun().model.GetTabStop (m_focused, ev.shift));

    return m_focused != Stop::Count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::HandleKey
//
//  Enter and Space click the focused button. On the picker, the arrow keys
//  pick the drive before or after; on a button, they move to the other
//  button when it is enabled.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPage::HandleKey (const DxuiKeyEvent & ev)
{
    DriveTestPageModel  & model     = GetRun().model;
    bool                  isBack    = ev.vk == VK_LEFT || ev.vk == VK_UP;
    bool                  isArrow   = isBack || ev.vk == VK_RIGHT || ev.vk == VK_DOWN;
    bool                  isHandled = false;
    Stop                  next      = Stop::Count;



    if (!m_isVisible || m_focused == Stop::Count || ev.kind != DxuiKeyEventKind::Down || ev.ctrl || ev.alt)
    {
        return false;
    }

    if (ev.vk == VK_RETURN || ev.vk == VK_SPACE)
    {
        ClickStop (m_focused);
        isHandled = true;
    }
    else if (isArrow && m_focused == Stop::DrivePicker)
    {
        model.SelectIndex (model.GetSelectedIndex() + (isBack ? -1 : 1));
        ApplyModel();
        isHandled = true;
    }
    else if (isArrow)
    {
        next = model.GetTabStop (m_focused, isBack);

        if (next == Stop::Start || next == Stop::Stop)
        {
            FocusStop (next);
        }

        isHandled = true;
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::GetFocusedControl
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * DriveTestPage::GetFocusedControl() const
{
    return m_focused == Stop::DrivePicker ? (IDxuiControl *) m_drives
         : m_focused == Stop::Stop        ? (IDxuiControl *) m_stop
                                          : (IDxuiControl *) m_start;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::FocusStop
//
//  Stop::Count takes focus off every control.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::FocusStop (Stop stop)
{
    m_focused = stop;

    m_start->SetFocusCueVisible (true);
    m_stop->SetFocusCueVisible  (true);

    m_drives->SetFocused (stop == Stop::DrivePicker);
    m_start->SetFocused  (stop == Stop::Start);
    m_stop->SetFocused   (stop == Stop::Stop);

    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::ClickStop
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::ClickStop (Stop stop)
{
    if (stop == Stop::Start)
    {
        m_start->Click();
    }
    else if (stop == Stop::Stop)
    {
        m_stop->Click();
    }
}





