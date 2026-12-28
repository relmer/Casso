#include "Pch.h"
#include "DriveRunFixtures.h"
#include "CassoExplorer/Model/DriveSpeedFeed.h"
#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoExplorer/Window/DriveSpeedGauge.h"
#include "CassoExplorer/Window/DriveTipCharts.h"
#include "CassoExplorer/Window/DriveVerifyGrid.h"
#include "CassoLink/CassoLinkClient.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "../Dxui/MockDxuiPainter.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "../Dxui/MockDxuiTheme.h"
#include "../UiTests/InMemoryFileSystem.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModelTests
//
//  The drive test page's model alone: its drives from a drive map, the
//  speed test's states and their text, the Status messages, the verify's
//  options, sector results, and text, and the order Tab moves through the
//  controls, each test's report, and the results read on connect. Also the
//  feed between the link's thread and the window's, the gauge's scale, and
//  the verify grid.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveTestPageModelTests)
{
public:
    using Stop = DriveTestPageModel::Stop;

    static constexpr Byte  kBothDrives  = 0x03;
    static constexpr Byte  kDrive2Only  = 0x02;
    static constexpr Byte  kNoDrives    = 0x00;

    static CassoLinkStatus  MakeStatus (Byte error, Byte done = 0)
    {
        CassoLinkStatus  status;



        status.error = error;
        status.done  = done;
        return status;
    }

    static DriveTestPageModel  MakeRunning()
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        model.Start();
        model.AddReading (0, 300.0);
        return model;
    }


    TEST_METHOD (SetDriveMap_ListsEachDriveInTheMap)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        Assert::AreEqual ((size_t) 2, model.GetDrives().size());
        Assert::AreEqual (1, model.GetSelectedDrive());

        model.SetDriveMap (kDrive2Only);
        Assert::AreEqual ((size_t) 1, model.GetDrives().size());
        Assert::AreEqual (2, model.GetSelectedDrive());

        model.SetDriveMap (kNoDrives);
        Assert::AreEqual (0, model.GetSelectedDrive());
        Assert::IsFalse  (model.CanStart(), L"no drive, no Start");
    }


    TEST_METHOD (SetDriveMap_KeepsThePickOnItsDrive)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        model.SelectIndex (1);
        model.SetDriveMap (kBothDrives);

        Assert::AreEqual (2, model.GetSelectedDrive());
    }


    TEST_METHOD (SelectIndex_OfAnotherDrive_ClearsTheResults)
    {
        DriveTestPageModel  model;
        DriveTestPageModel  fresh;
        DriveTestKind       kind  = DriveTestKind::Speed;



        model.SetDriveMap (kBothDrives);
        fresh.SetDriveMap (kBothDrives);
        fresh.SelectIndex (1);

        model.StartCapture();
        model.FinishCapture (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), TrackCaptureResult {});
        Assert::IsTrue (model.GetState() == DriveTestState::Failed);

        model.SelectIndex (1);
        Assert::IsTrue (model.GetState() == DriveTestState::Failed, L"an end that is not saved yet");

        model.SelectIndex (0);
        Assert::IsTrue (model.TryTakeEndedRun (kind));
        model.SelectIndex (0);
        Assert::IsTrue (model.GetState() == DriveTestState::Failed, L"a pick of the same drive");

        model.SelectIndex (1);
        Assert::IsTrue   (model.GetState() == DriveTestState::Idle);
        Assert::AreEqual (fresh.GetCaptureStateText(), model.GetCaptureStateText());
        Assert::AreEqual (fresh.GetStateText(),        model.GetStateText());
        Assert::IsTrue   (model.GetTimeText (DriveTestKind::Capture).empty());
    }


    TEST_METHOD (Start_LoadsTheModule_ThenAReadingRuns)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        Assert::IsTrue (model.GetState() == DriveTestState::Idle);
        Assert::AreEqual (std::wstring (L"-- RPM"), model.GetRpmText());

        model.Start();
        Assert::IsTrue  (model.GetState() == DriveTestState::LoadingModule);
        Assert::IsFalse (model.CanStart());
        Assert::IsTrue  (model.CanStop());

        model.AddReading (1000, 299.94);
        Assert::IsTrue   (model.GetState() == DriveTestState::Running);
        Assert::AreEqual (std::wstring (L"299.9 RPM"), model.GetRpmText());
        Assert::IsTrue   (model.IsOnTarget());
        Assert::IsFalse  (model.GetSummaryText().empty());
    }


    TEST_METHOD (Start_ClearsTheLastRunsReadings)
    {
        DriveTestPageModel  model = MakeRunning();



        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));
        model.Start();

        Assert::IsFalse (model.HasReading());
    }


    TEST_METHOD (Reading_OutsideTheBand_IsOffTarget)
    {
        DriveTestPageModel  model = MakeRunning();



        model.AddReading (1000, 295.0);

        Assert::IsFalse (model.IsOnTarget());
    }


    //  The target is 300 RPM, half an RPM either way, and the text has the
    //  same range as the gauge.
    TEST_METHOD (Target_IsHalfAnRpmEitherSideOf300_AndTheTextHasIt)
    {
        DriveTestPageModel  model = MakeRunning();



        model.AddReading (1000, 299.4);
        Assert::IsFalse (model.IsOnTarget(), L"299.4");

        model.AddReading (2000, 299.5);
        Assert::IsTrue  (model.IsOnTarget(), L"299.5");

        model.AddReading (3000, 300.5);
        Assert::IsTrue  (model.IsOnTarget(), L"300.5");

        model.AddReading (4000, 300.6);
        Assert::IsFalse (model.IsOnTarget(), L"300.6");

        Assert::AreEqual (std::wstring (L"Adjust the speed until the reading stays between 299.5 and 300.5 RPM."), model.GetStateText());
    }


    TEST_METHOD (Stop_ThenStatus_IsCanceled)
    {
        DriveTestPageModel  model = MakeRunning();



        model.RequestStop();
        Assert::IsFalse (model.CanStop(), L"Stop is pressed once");
        Assert::AreEqual (std::wstring (L"Stopping..."), model.GetStateText());

        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));
        Assert::IsTrue (model.GetState() == DriveTestState::Canceled);
        Assert::IsTrue (model.CanStart());
    }


    TEST_METHOD (SpeedNotice_CountsDown_AndTheButtonIsStopOnceThereIsAResult)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);

        Assert::IsTrue (model.GetSpeedNotice().empty());
        Assert::AreEqual (std::wstring (L"Stop"), model.GetStopLabel());

        model.Start();

        Assert::AreEqual (std::wstring (L"Waiting for the first reading..."), model.GetSpeedNotice());
        Assert::AreEqual (std::wstring (L"Cancel"), model.GetStopLabel());

        model.AddReading (5000, 290.0);
        Assert::AreEqual (std::wstring (L"Measuring the speed: 10 seconds left"), model.GetSpeedNotice());

        model.AddReading (8000, 290.0);
        Assert::AreEqual (std::wstring (L"Measuring the speed: 7 seconds left"), model.GetSpeedNotice());

        model.AddReading (14500, 300.0);
        Assert::AreEqual (std::wstring (L"Measuring the speed: 1 second left"), model.GetSpeedNotice());
        Assert::AreEqual (std::wstring (L"Cancel"), model.GetStopLabel());

        model.AddReading (15500, 300.0);
        Assert::AreEqual (std::wstring (L"Test complete. You can stop at any time, or keep adjusting the speed. The result is the average of the last 10 seconds."), model.GetSpeedNotice());
        Assert::AreEqual (std::wstring (L"Stop"), model.GetStopLabel());

        model.RequestStop();
        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));

        Assert::IsTrue (model.GetSpeedNotice().empty());
        Assert::AreEqual (std::wstring (L"Test complete. The result is 296.7 RPM, the average of the last 10 seconds."), model.GetStateText());
    }


    TEST_METHOD (Speed_StoppedBeforeAResult_IsStopped)
    {
        DriveTestPageModel  model = MakeRunning();



        model.AddReading (1000, 300.0);
        model.AddReading (4000, 300.0);
        model.RequestStop();
        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));

        Assert::AreEqual (std::wstring (L"Stopped."), model.GetStateText());
        Assert::AreEqual (std::wstring (L"Stop"), model.GetStopLabel());
    }


    TEST_METHOD (CancelResult_IsCanceled)
    {
        DriveTestPageModel  model = MakeRunning();



        model.Finish (HRESULT_FROM_WIN32 (ERROR_CANCELLED), MakeStatus (CassoLinkHost::kErrorNone));

        Assert::IsTrue (model.GetState() == DriveTestState::Canceled);
    }


    TEST_METHOD (StatusWithNoError_WithoutStop_IsComplete)
    {
        DriveTestPageModel  model = MakeRunning();



        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));

        Assert::IsTrue (model.GetState() == DriveTestState::Complete);
    }


    TEST_METHOD (NotFound_WithNoNibble_IsNoDisk)
    {
        DriveTestPageModel  model = MakeRunning();



        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNotFound, 0));

        Assert::IsTrue   (model.GetState() == DriveTestState::Failed);
        Assert::AreEqual (std::wstring (L"No disk in the drive."), model.GetStateText());
    }


    TEST_METHOD (NotFound_WithNibbles_IsUnformatted)
    {
        DriveTestPageModel  model = MakeRunning();



        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNotFound, 1));

        Assert::AreEqual (std::wstring (L"The disk isn't formatted."), model.GetStateText());
    }


    TEST_METHOD (DriveError_AndLinkFailure_AreFailed)
    {
        DriveTestPageModel  model = MakeRunning();



        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorDrive));
        Assert::IsTrue  (model.GetState() == DriveTestState::Failed);
        Assert::IsFalse (model.GetStateText().empty());

        model = MakeRunning();
        model.Finish (HRESULT_FROM_WIN32 (ERROR_TIMEOUT), MakeStatus (CassoLinkHost::kErrorNone));
        Assert::IsTrue  (model.GetState() == DriveTestState::Failed);
    }


    TEST_METHOD (EveryState_HasText)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        Assert::IsFalse (model.GetStateText().empty(), L"Idle");

        model.Start();
        Assert::IsFalse (model.GetStateText().empty(), L"Loading module");

        model.AddReading (0, 300.0);
        Assert::IsFalse (model.GetStateText().empty(), L"Running");

        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));
        Assert::IsFalse (model.GetStateText().empty(), L"Complete");
    }


    TEST_METHOD (ReadingAfterTheEnd_IsDropped)
    {
        DriveTestPageModel  model = MakeRunning();



        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));
        model.AddReading (2000, 310.0);

        Assert::AreEqual (300.0, model.GetLatest());
    }


    TEST_METHOD (Pick_DoesNotChange_WhileATestRuns)
    {
        DriveTestPageModel  model = MakeRunning();



        model.SelectIndex (1);

        Assert::AreEqual (1, model.GetSelectedDrive());
        Assert::IsFalse  (model.CanPick());
    }


    TEST_METHOD (Tab_PickerAndScanHidden_GoesStartThenVerifyThenCapture)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        model.SetPickerShown (false);
        model.SetScanShown   (false);

        Assert::IsTrue (model.GetEntryStop (true)               == Stop::Start);
        Assert::IsFalse (model.IsStopAvailable (Stop::DrivePicker));
        Assert::IsFalse (model.IsStopAvailable (Stop::Scan));
        Assert::IsFalse (model.IsStopAvailable (Stop::HeatMap));
        Assert::IsTrue (model.GetTabStop (Stop::Verify, false)  == Stop::StepperLeave, L"the walk goes from the verify section to the stepper section");
        Assert::IsTrue (model.GetTabStop (Stop::StepperStart, false) == Stop::AlignStart, L"the stepper's Stop is disabled, so the walk goes on to the alignment section");
        Assert::IsTrue (model.GetTabStop (Stop::AlignStart, false)   == Stop::CaptureTrack, L"the alignment's Stop is disabled, so the walk goes on to the capture section");
        Assert::IsTrue (model.GetEntryStop (false)              == Stop::Capture);
    }

    TEST_METHOD (Tab_Idle_GoesPickerThenStart)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);

        Assert::IsTrue (model.GetEntryStop (true)                   == Stop::DrivePicker);
        Assert::IsTrue (model.GetTabStop (Stop::DrivePicker, false) == Stop::Start);
        Assert::IsTrue (model.GetTabStop (Stop::Start, false)       == Stop::Passes, L"Stop is disabled, so the walk goes on to the verify");
        Assert::IsTrue (model.GetTabStop (Stop::Verify, false)      == Stop::StepperLeave, L"the verify's Stop is disabled, so the walk goes on to the stepper test");
        Assert::IsTrue (model.GetTabStop (Stop::StepperStart, false) == Stop::AlignStart, L"the stepper's Stop is disabled, so the walk goes on to the alignment section");
        Assert::IsTrue (model.GetTabStop (Stop::AlignStart, false)   == Stop::Scan, L"the alignment's Stop is disabled, so the walk goes on to the scan");
        Assert::IsTrue (model.GetTabStop (Stop::Scan, false)        == Stop::HeatMap, L"the scan's Stop is disabled");
        Assert::IsTrue (model.GetTabStop (Stop::Capture, false)     == Stop::Count, L"Save is disabled with no capture, so Tab moves out of the page");
        Assert::IsTrue (model.GetEntryStop (false)                  == Stop::Capture);
        Assert::IsTrue (model.GetTabStop (Stop::DrivePicker, true)  == Stop::Count);
    }


    TEST_METHOD (Focus_AsATestRuns_StaysInItsSection)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        Assert::IsTrue (model.GetFocusStop (Stop::Start) == Stop::Start, L"an enabled button has the focus until it changes");
        Assert::IsTrue (model.GetFocusStop (Stop::Count) == Stop::Count, L"no focus");

        model.Start();
        model.AddReading (0, 300.0);
        Assert::IsTrue (model.GetFocusStop (Stop::Start)  == Stop::Stop, L"a test started, so Start is disabled");
        Assert::IsTrue (model.GetFocusStop (Stop::Passes) == Stop::Stop, L"a control of another section is disabled while a test runs");

        model.RequestStop();
        Assert::IsTrue (model.GetFocusStop (Stop::Stop) == Stop::Stop, L"stopping: Start isn't enabled yet");

        model.Finish (S_OK, MakeStatus (0));
        Assert::IsTrue (model.GetFocusStop (Stop::Stop) == Stop::Start, L"ended, and the focus doesn't go to the chart or another section");

        model.StartVerify();
        Assert::IsTrue (model.GetFocusStop (Stop::Verify)     == Stop::VerifyStop);
        Assert::IsTrue (model.GetFocusStop (Stop::SpeedChart) == Stop::SpeedChart, L"the chart has its readings");
    }


    TEST_METHOD (Tab_Running_GoesToStopAndTheHeatMap)
    {
        DriveTestPageModel  model = MakeRunning();



        Assert::IsTrue (model.GetEntryStop (true)  == Stop::Stop);
        Assert::IsTrue (model.GetEntryStop (false) == Stop::HeatMap);
        Assert::IsTrue (model.GetTabStop (Stop::Stop, false)       == Stop::SpeedChart, L"the chart is a stop once it has a reading");
        Assert::IsTrue (model.GetTabStop (Stop::SpeedChart, false) == Stop::HeatMap, L"the heat map is a stop while a test runs");
        Assert::IsTrue (model.GetTabStop (Stop::HeatMap, false) == Stop::Count);
    }


    TEST_METHOD (GetTimeText_CountsFromTheStart_AndStopsAtTheEnd)
    {
        DriveTestPageModel        model;
        std::shared_ptr<int64_t>  now = std::make_shared<int64_t> (1000);



        model.SetNow ([now] () { return *now; });
        model.SetDriveMap (kDrive2Only);

        Assert::IsTrue (model.GetTimeText (DriveTestKind::Verify).empty(), L"no test has run");

        model.StartVerify();
        *now = 66000;
        Assert::AreEqual (std::wstring (L"Time 1:05"), model.GetTimeText (DriveTestKind::Verify));
        Assert::IsTrue (model.GetTimeText (DriveTestKind::Speed).empty(), L"another test has no time");

        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));
        *now = 99000;
        Assert::AreEqual (std::wstring (L"Time 1:05"), model.GetTimeText (DriveTestKind::Verify));
    }


    TEST_METHOD (Tab_OneDrive_SkipsThePicker)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kDrive2Only);

        Assert::IsTrue (model.GetEntryStop (true) == Stop::Start);
    }


    TEST_METHOD (Feed_ReadingsAreTakenOnce_BeforeTheEnd)
    {
        DriveSpeedFeed             feed;
        std::vector<SpeedReading>  taken;
        HRESULT                    hr     = E_FAIL;
        CassoLinkStatus            status;



        feed.AddReading (10, 299.5);
        feed.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));

        Assert::IsFalse (feed.TryTakeEnd (hr, status), L"a reading is waiting");

        taken = feed.TakeReadings();
        Assert::AreEqual ((size_t) 1, taken.size());
        Assert::IsTrue   (feed.TakeReadings().empty());

        Assert::IsTrue  (feed.TryTakeEnd (hr, status));
        Assert::AreEqual (S_OK, hr);
        Assert::IsFalse (feed.TryTakeEnd (hr, status), L"the end is taken once");
    }


    TEST_METHOD (Gauge_PlacesValuesOnItsScale_Clamped)
    {
        DriveSpeedGauge  gauge;



        gauge.SetRange (290.0, 310.0);

        Assert::AreEqual (0.0f,   gauge.GetValueX (290.0, 0.0f, 200.0f));
        Assert::AreEqual (100.0f, gauge.GetValueX (300.0, 0.0f, 200.0f));
        Assert::AreEqual (200.0f, gauge.GetValueX (320.0, 0.0f, 200.0f));
        Assert::AreEqual (0.0f,   gauge.GetValueX (250.0, 0.0f, 200.0f));
    }


    static constexpr float  kGaugeWidth = 1000.0f;


    static uint32_t  GetGaugeColor (const DriveSpeedGauge & gauge, const MockDxuiPainter & painter, double speed)
    {
        float     x    = gauge.GetValueX (speed, DriveSpeedGauge::kInsetDip, kGaugeWidth);
        uint32_t  argb = 0;



        for (const RecordedPaintCall & call : painter.Calls())
        {
            if (call.kind == RecordedPaintKind::FillRect && call.width > DriveSpeedGauge::kNeedleWidthDip && x >= call.x && x < call.x + call.width)
            {
                argb = call.argb;
            }
        }

        return argb;
    }


    static uint32_t  GetBandColor (double speed, int percent, const IDxuiTheme & theme)
    {
        return DriveTestTreeModel::Fade (DriveTestTreeModel::GetHealthColor (DriveTestTreeModel::GetSpeedHealth (speed), theme), theme.ControlBackground(), percent);
    }


    static void  PaintGauge (DriveSpeedGauge & gauge, MockDxuiPainter & painter, const IDxuiTheme & theme)
    {
        MockDxuiTextRenderer  text;
        DxuiDpiScaler         scaler;



        gauge.SetRange (290.0, 310.0);
        gauge.Layout   (RECT { 0, 0, (LONG) (kGaugeWidth + 2.0f * DriveSpeedGauge::kInsetDip), 24 }, scaler);
        gauge.Paint    (painter, text, theme);
    }


    TEST_METHOD (Gauge_WithNoReading_HasEverySpeedDimInTheColorOfItsHealth)
    {
        DriveSpeedGauge  gauge;
        MockDxuiPainter  painter;
        MockDxuiTheme    theme;



        PaintGauge (gauge, painter, theme);

        for (double speed : { 291.0, 297.2, 297.4, 298.4, 298.6, 300.0, 301.4, 301.6, 302.7, 302.9, 309.0 })
        {
            Assert::AreEqual (GetBandColor (speed, DriveSpeedGauge::kDimPercent, theme), GetGaugeColor (gauge, painter, speed), std::format (L"{:.1f} RPM", speed).c_str());
        }
    }


    //  Yellow and red are on both sides of green, and only the side with the
    //  reading is lit.
    //  The glow is rounded rectangles in the needle's color, wider than it and
    //  centered on it, drawn before it.
    TEST_METHOD (Gauge_TheNeedleHasAGlowBehindIt)
    {
        DriveSpeedGauge  gauge;
        MockDxuiPainter  painter;
        MockDxuiTheme    theme;
        float            needleX   = 0.0f;
        bool             hasGlow   = false;
        bool             hasNeedle = false;



        gauge.SetRange (290.0, 310.0);
        gauge.SetValue (300.0);
        PaintGauge (gauge, painter, theme);

        needleX = gauge.GetValueX (300.0, DriveSpeedGauge::kInsetDip, kGaugeWidth);

        for (const RecordedPaintCall & call : painter.Calls())
        {
            bool  isCentered = std::abs (call.x + call.width / 2.0f - needleX) < 0.01f;



            if (call.kind == RecordedPaintKind::FillRoundedRect && isCentered && call.height > DriveSpeedGauge::kNeedleDip
                && (call.argb & 0x00FFFFFFu) == (theme.Foreground() & 0x00FFFFFFu))
            {
                hasGlow = true;
                Assert::IsFalse (hasNeedle, L"the glow is under the needle");
            }

            hasNeedle = hasNeedle || (call.kind == RecordedPaintKind::FillRect && isCentered && call.width == DriveSpeedGauge::kNeedleWidthDip);
        }

        Assert::IsTrue (hasGlow);
        Assert::IsTrue (hasNeedle);
    }


    TEST_METHOD (Gauge_LightsOnlyTheBandTheReadingIsIn)
    {
        constexpr double  kSpeeds[] = { 295.0, 298.0, 300.0, 302.0, 305.0 };



        for (double reading : kSpeeds)
        {
            DriveSpeedGauge  gauge;
            MockDxuiPainter  painter;
            MockDxuiTheme    theme;



            gauge.SetValue (reading);
            PaintGauge (gauge, painter, theme);

            for (double speed : kSpeeds)
            {
                uint32_t  lit = DriveSpeedGauge::GetGlowColor (DriveTestTreeModel::GetSpeedHealth (speed), theme);
                uint32_t  dim = GetBandColor (speed, DriveSpeedGauge::kDimPercent, theme);

                Assert::AreEqual (speed == reading ? lit : dim, GetGaugeColor (gauge, painter, speed), std::format (L"{:.1f} RPM with a reading of {:.1f}", speed, reading).c_str());
            }
        }
    }


    TEST_METHOD (SpeedChart_AReadingInTheSameBand_CausesNoRepaint)
    {
        DriveSpeedChart       chart;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;



        chart.SetReading (true, 300.0);
        chart.Paint (painter, text, theme);
        chart.SetReading (true, 300.2);
        Assert::IsFalse (chart.IsInvalidated(), L"both are green");

        chart.SetReading (true, 302.0);
        Assert::IsTrue (chart.IsInvalidated(), L"302 is yellow");
    }


    //  Track 0 is read, then track 1. Track 0's cells go from the read color
    //  to the passed color over the fade, and track 1's light up sooner.
    TEST_METHOD (Grid_FadesACellToItsNextColor)
    {
        DriveVerifyGrid            grid;
        MockDxuiPainter            painter;
        MockDxuiTextRenderer       text;
        MockDxuiTheme              theme;
        DxuiDpiScaler              scaler;
        std::vector<VerifySector>  sectors (TrackVerifyTest::kSectorCount);
        int64_t                    now     = 1000;
        uint32_t                   read    = DriveTestTreeModel::GetReadColor (theme);
        uint32_t                   passed  = DriveTestTreeModel::GetHealthColor (DriveHealth::Good, theme);



        auto  getColor = [&] (int track)
        {
            RECT      cell = grid.GetTipRect (track, 0);
            uint32_t  argb = 0;



            painter.Reset();
            grid.Paint (painter, text, theme);

            for (const RecordedPaintCall & call : painter.Calls())
            {
                if (call.kind == RecordedPaintKind::FillRoundedRect && call.x == (float) cell.left && call.y == (float) cell.top)
                {
                    argb = call.argb;
                }
            }

            return argb;
        };

        for (int index = 0; index < TrackVerifyTest::kSectorCount; index++)
        {
            sectors[(size_t) index].track  = index / TrackVerifyTest::kSectorsPerTrack;
            sectors[(size_t) index].sector = index % TrackVerifyTest::kSectorsPerTrack;
            sectors[(size_t) index].result = (index < TrackVerifyTest::kSectorsPerTrack) ? VerifyResult::Pass : VerifyResult::NotTested;
        }

        grid.GetFade().SetAnimated (true);
        grid.GetFade().SetNowFn    ([&now] () { return now; });
        grid.Layout (RECT { 0, 0, 800, 500 }, scaler);
        grid.SetSectors (sectors);
        grid.SetActiveTrack (0, false, 0);
        Assert::AreEqual (read, getColor (0), L"the first color is at once");

        grid.SetActiveTrack (1, false, 0);
        Assert::AreEqual (read, getColor (0), L"the fade starts at the color on screen");

        now += DriveVerifyGrid::kActiveFadeMs;
        Assert::AreEqual    (read,   getColor (1), L"track 1 is lit");
        Assert::AreNotEqual (passed, getColor (0), L"track 0 is partway through its fade");

        now += DxuiColorFade::kFadeMs;
        Assert::AreEqual (passed, getColor (0));
    }


    TEST_METHOD (SpeedText_IsInTheColorOfItsHealth_AndPlainWithNoReading)
    {
        MockDxuiTheme  theme;
        uint32_t       good = DriveTestTreeModel::Fade (DriveTestTreeModel::GetReadColor (theme), theme.Foreground(), DriveSpeedGauge::kTextPercent);



        Assert::AreEqual (good,                                                             DriveSpeedGauge::GetSpeedColorFn (true, 300.0) (theme));
        Assert::AreEqual (DriveTestTreeModel::GetHealthColor (DriveHealth::Warning, theme), DriveSpeedGauge::GetSpeedColorFn (true, 302.0) (theme));
        Assert::AreEqual (DriveTestTreeModel::GetHealthColor (DriveHealth::Bad,     theme), DriveSpeedGauge::GetSpeedColorFn (true, 295.0) (theme));
        Assert::IsFalse  ((bool) DriveSpeedGauge::GetSpeedColorFn (false, 0.0));
    }


    static std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack>  MakeTrack (VerifyResult first = VerifyResult::Pass)
    {
        std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack>  results;



        results.fill (VerifyResult::Pass);
        results[0] = first;
        return results;
    }


    static DriveTestPageModel  MakeVerifying()
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        model.StartVerify();
        return model;
    }


    TEST_METHOD (VerifyOptions_Default_ToTrackIdentity_OnePass_NoNeighborCheck)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);

        Assert::AreEqual (0,     model.GetPattern());
        Assert::AreEqual (1,     model.GetPasses());
        Assert::IsFalse  (model.IsNeighborCheck());
        Assert::AreEqual<int> (0, model.GetPatternByte());
    }


    TEST_METHOD (PatternByte_HasThePattern_AndBit7ForTheNeighborCheck)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        model.SelectPattern (3);
        model.SetNeighborCheck (true);
        model.SelectPassIndex (4);

        Assert::AreEqual<int> (0x83, model.GetPatternByte());
        Assert::AreEqual (10, model.GetPasses());
    }


    TEST_METHOD (VerifyOptions_DoNotChange_WhileATestRuns)
    {
        DriveTestPageModel  model = MakeVerifying();



        model.SelectPattern (2);
        model.SetNeighborCheck (true);
        model.SelectPassIndex (1);

        Assert::AreEqual (0, model.GetPattern());
        Assert::IsFalse  (model.IsNeighborCheck());
        Assert::AreEqual (1, model.GetPasses());
        Assert::IsFalse  (model.CanSetOptions());
    }


    TEST_METHOD (StartVerify_SetsEverySectorNotTested)
    {
        DriveTestPageModel  model = MakeVerifying();



        Assert::IsTrue (model.GetKind()  == DriveTestKind::Verify);
        Assert::IsTrue (model.GetState() == DriveTestState::LoadingModule);
        Assert::AreEqual ((size_t) TrackVerifyTest::kSectorCount, model.GetSectors().size());
        Assert::IsTrue (std::all_of (model.GetSectors().begin(), model.GetSectors().end(), [] (const VerifySector & s) { return s.result == VerifyResult::NotTested; }));
        Assert::IsTrue (model.GetVerifySummaryText().empty(), L"no summary before a sector is tested");
    }


    TEST_METHOD (TrackResults_SetTheLatest_AndCountFailuresAcrossPasses)
    {
        DriveTestPageModel  model = MakeVerifying();
        VerifySector        first;



        model.AddTrackResults (1, 5, MakeTrack (VerifyResult::BadDataChecksum));
        Assert::IsTrue (model.GetState() == DriveTestState::Running);

        model.AddTrackResults (2, 5, MakeTrack (VerifyResult::Pass));

        first = model.GetSectors()[5 * TrackVerifyTest::kSectorsPerTrack];
        Assert::IsTrue   (first.result == VerifyResult::Pass, L"the latest pass passed");
        Assert::AreEqual (1, first.failures, L"the first pass's failure is counted");
        Assert::AreEqual (std::wstring (L"16 of 16 sectors passed. 1 failure across all passes."), model.GetVerifySummaryText());
        Assert::IsTrue   (model.GetFailureListText().empty(), L"no sector fails on its latest pass");
    }


    TEST_METHOD (TrackReread_CountsOneFailureAPass_AndKeepsAnEarlierFailure)
    {
        static constexpr size_t  kAt = 5 * TrackVerifyTest::kSectorsPerTrack;

        DriveTestPageModel  model = MakeVerifying();



        model.AddTrackResults (1, 5, MakeTrack (VerifyResult::Pass));
        model.AddTrackReread  (1, 5, MakeTrack (VerifyResult::BadDataChecksum));
        model.AddTrackReread  (1, 5, MakeTrack (VerifyResult::Missing));
        model.AddTrackReread  (1, 5, MakeTrack (VerifyResult::Pass));

        Assert::IsTrue   (model.GetSectors()[kAt].result == VerifyResult::BadDataChecksum, L"the first failure stays");
        Assert::AreEqual (1, model.GetSectors()[kAt].failures);
        Assert::IsTrue   (model.GetPassResults()[0][kAt] == VerifyResult::BadDataChecksum);

        model.AddTrackReread (99, 5, MakeTrack (VerifyResult::Missing));
        model.AddTrackReread (1, 35, MakeTrack (VerifyResult::Missing));

        Assert::AreEqual (1, model.GetSectors()[kAt].failures, L"a pass or a track out of range adds nothing");
    }


    TEST_METHOD (FailureList_HasALineForEachFailingSector_UpToItsLimit)
    {
        DriveTestPageModel  model = MakeVerifying();
        std::wstring        text;



        model.AddTrackResults (1, 3, MakeTrack (VerifyResult::Missing));
        Assert::AreEqual (std::wstring (L"Track 3, sector 0: missing"), model.GetFailureListText());

        for (int track = 4; track < 4 + DriveTestPageModel::kMaxFailureLines + 2; track++)
        {
            model.AddTrackResults (1, track, MakeTrack (VerifyResult::NeighborDamage));
        }

        text = model.GetFailureListText();
        Assert::AreEqual ((size_t) DriveTestPageModel::kMaxFailureLines, (size_t) std::count (text.begin(), text.end(), L'\n'), L"the limit's lines, then the rest's count");
        Assert::IsTrue (text.ends_with (L"and 3 more"));
    }


    TEST_METHOD (TrackResults_AfterTheEnd_OrOutOfRange_AreDropped)
    {
        DriveTestPageModel  model = MakeVerifying();



        model.AddTrackResults (1, 35, MakeTrack (VerifyResult::Missing));
        model.AddTrackResults (1, -1, MakeTrack (VerifyResult::Missing));
        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));
        model.AddTrackResults (1, 0, MakeTrack (VerifyResult::Missing));

        Assert::IsTrue (model.GetFailureListText().empty());
        Assert::IsTrue (model.GetState() == DriveTestState::Complete);
    }


    TEST_METHOD (WriteProtected_FailsTheVerify_WithItsMessage)
    {
        DriveTestPageModel  model = MakeVerifying();



        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorWriteProtected));

        Assert::IsTrue (model.GetState() == DriveTestState::Failed);
        Assert::IsTrue (model.GetVerifyStateText().find (L"write-protected") != std::wstring::npos);
        Assert::AreEqual (std::wstring (L"Put a formatted disk in the drive, then press Start."), model.GetStateText(), L"the speed section's text is its idle text");
    }


    TEST_METHOD (Confirm_NamesTheDrive_AndThatTheDiskIsErased)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kDrive2Only);

        Assert::IsTrue (model.GetConfirmText().find (L"drive 2") != std::wstring::npos);
        Assert::IsTrue (model.GetConfirmText().find (L"erases") != std::wstring::npos);
    }


    TEST_METHOD (Tab_VerifyRunning_GoesToItsStopAndTheHeatMap)
    {
        DriveTestPageModel  model = MakeVerifying();



        Assert::IsTrue (model.GetEntryStop (true)  == Stop::VerifyStop);
        Assert::IsTrue (model.GetEntryStop (false) == Stop::HeatMap);
        Assert::IsFalse (model.IsStopAvailable (Stop::ScanStop), L"the scan's Stop is for the scan");
        Assert::IsFalse (model.IsStopAvailable (Stop::Stop), L"the speed test's Stop is for the speed test");
    }


    TEST_METHOD (Tab_Idle_WalksTheVerifyControlsInOrder)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);

        Assert::IsTrue (model.GetTabStop (Stop::Passes, false)        == Stop::Pattern);
        Assert::IsTrue (model.GetTabStop (Stop::Pattern, false)       == Stop::NeighborCheck);
        Assert::IsTrue (model.GetTabStop (Stop::NeighborCheck, false) == Stop::VerifyLeave);
        Assert::IsTrue (model.GetTabStop (Stop::VerifyLeave, false)   == Stop::Verify, L"Don't format has no field");
        Assert::IsTrue (model.GetTabStop (Stop::Passes, true)         == Stop::Start);
    }


    TEST_METHOD (Feed_TracksAreTakenOnce_BeforeTheEnd)
    {
        DriveSpeedFeed   feed;
        VerifyTrack      track;
        HRESULT          hr     = E_FAIL;
        CassoLinkStatus  status;



        track.pass  = 1;
        track.track = 7;
        feed.AddTrack (track);
        feed.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));

        Assert::IsFalse (feed.TryTakeEnd (hr, status), L"a track is waiting");
        Assert::AreEqual ((size_t) 1, feed.TakeTracks().size());
        Assert::IsTrue  (feed.TakeTracks().empty());
        Assert::IsTrue  (feed.TryTakeEnd (hr, status));
    }


    TEST_METHOD (Grid_IsNotTested_UntilItHasSectors)
    {
        DriveVerifyGrid            grid;
        std::vector<VerifySector>  sectors (1);



        Assert::IsTrue (grid.GetResult (0, 0) == VerifyResult::NotTested);

        sectors[0].track  = 34;
        sectors[0].sector = 15;
        sectors[0].result = VerifyResult::DataMismatch;
        grid.SetSectors (sectors);

        Assert::IsTrue (grid.GetResult (34, 15) == VerifyResult::DataMismatch);
        Assert::IsTrue (grid.GetResult (0, 0)   == VerifyResult::NotTested);
        Assert::IsTrue (grid.GetResult (35, 0)  == VerifyResult::NotTested, L"out of range");
    }


    static QuarterTrackSample  MakeSample (int position, float strength)
    {
        QuarterTrackSample  sample;



        sample.position    = position;
        sample.nibbleUnits = QuarterTrackScan::kFullNibbleUnits;
        sample.prologues   = QuarterTrackScan::kFullPrologues;
        sample.goodFields  = QuarterTrackScan::kFullGoodFields;
        sample.isScanned   = true;
        sample.strength    = strength;
        return sample;
    }


    //  Every whole track full, every other position empty, and the re-read
    //  of track 0 full, with track `offTrack` moved to its + 0.25 position
    //  when it is 0 or more.
    static std::vector<QuarterTrackSample>  MakeScan (int offTrack)
    {
        std::vector<QuarterTrackSample>  samples;
        int                              data = 0;



        for (int position = 0; position < QuarterTrackScan::kPositionCount; position++)
        {
            data = position / QuarterTrackScan::kPositionsPerTrack == offTrack ? offTrack * QuarterTrackScan::kPositionsPerTrack + 1 : position - position % QuarterTrackScan::kPositionsPerTrack;
            samples.push_back (MakeSample (position, position == data ? 1.0f : 0.0f));
        }

        samples.push_back (MakeSample (QuarterTrackScan::kRereadPosition, 1.0f));
        return samples;
    }


    static DriveTestPageModel  MakeScanning()
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        model.StartScan();
        return model;
    }


    TEST_METHOD (Scan_Samples_MoveLoadingToRunning_AndSetTheirPositions)
    {
        DriveTestPageModel               model   = MakeScanning();
        std::vector<QuarterTrackSample>  samples = { MakeSample (4, 1.0f), MakeSample (5, 0.0f) };



        Assert::IsTrue (model.GetState() == DriveTestState::LoadingModule);
        Assert::IsTrue (model.CanStopScan());
        Assert::IsFalse (model.CanStopVerify());

        model.AddScanSamples (samples);

        Assert::IsTrue (model.GetState() == DriveTestState::Running);
        Assert::IsTrue  (model.GetScanSamples()[4].isScanned);
        Assert::IsTrue  (model.GetScanSamples()[5].isScanned);
        Assert::IsFalse (model.GetScanSamples()[6].isScanned);
        Assert::AreEqual (std::wstring (L"2 of 140 positions read."), model.GetScanStateText());
    }


    TEST_METHOD (Scan_AfterEveryPosition_ReadsTrack0Again)
    {
        DriveTestPageModel               model   = MakeScanning();
        std::vector<QuarterTrackSample>  samples = MakeScan (-1);



        samples.pop_back();
        model.AddScanSamples (samples);

        Assert::AreEqual (std::wstring (L"Reading track 0 again..."), model.GetScanStateText());
    }


    TEST_METHOD (Scan_Complete_ListsTheOffCenterTrack)
    {
        DriveTestPageModel  model = MakeScanning();



        model.AddScanSamples (MakeScan (17));
        Assert::IsTrue (model.GetFindingsText().empty(), L"no findings until the scan ends");

        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));

        Assert::AreEqual (std::wstring (L"Track 17 is centered at track 17.25"), model.GetFindingsText());
    }


    TEST_METHOD (Scan_CompleteOnACenteredDisk_SaysSo)
    {
        DriveTestPageModel  model = MakeScanning();



        model.AddScanSamples (MakeScan (-1));
        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));

        Assert::AreEqual (std::wstring (L"Every track is centered, and track 0 read the same at the end."), model.GetFindingsText());
    }


    TEST_METHOD (Scan_SamplesAfterTheEnd_AreDropped)
    {
        DriveTestPageModel               model   = MakeScanning();
        std::vector<QuarterTrackSample>  samples = { MakeSample (8, 1.0f) };



        model.Finish (HRESULT_FROM_WIN32 (ERROR_CANCELLED), MakeStatus (CassoLinkHost::kErrorNone));
        model.AddScanSamples (samples);

        Assert::IsFalse (model.GetScanSamples()[8].isScanned);
        Assert::AreEqual (std::wstring (L"Stopped."), model.GetScanStateText());
    }


    TEST_METHOD (Scan_Readout_GivesTheSelectedPositionsCounts)
    {
        DriveTestPageModel               model   = MakeScanning();
        std::vector<QuarterTrackSample>  samples = { MakeSample (69, 1.0f) };



        model.SelectPosition (69);
        Assert::AreEqual (std::wstring (L"Track 17.25: not scanned"), model.GetReadoutText());

        model.AddScanSamples (samples);
        Assert::AreEqual (std::wstring (L"Track 17.25: 100% strength, 16 address fields, 16 with a good checksum"), model.GetReadoutText());

        model.SelectPosition (QuarterTrackScan::kPositionCount);
        Assert::AreEqual (69, model.GetSelectedPosition(), L"a position past the last is ignored");
    }


    TEST_METHOD (Scan_HeatMapCells_AreQuartersByTracks)
    {
        Assert::AreEqual (69, DriveTestPageModel::GetPosition (1, 17));
        Assert::AreEqual (1,  DriveTestPageModel::GetPositionRow (69));
        Assert::AreEqual (17, DriveTestPageModel::GetPositionColumn (69));
    }


    TEST_METHOD (Tab_Scanning_GoesToTheScansStopAndTheHeatMap)
    {
        DriveTestPageModel  model = MakeScanning();



        Assert::IsTrue (model.GetEntryStop (true)                == Stop::ScanStop);
        Assert::IsTrue (model.GetTabStop (Stop::ScanStop, false) == Stop::HeatMap);
        Assert::IsFalse (model.IsStopAvailable (Stop::CaptureTrack), L"the capture's options are fixed while a test runs");
    }


    TEST_METHOD (Capture_Position_IsTheTrackAndQuarter)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        model.SelectCaptureTrack   (17);
        model.SelectCaptureQuarter (1);
        Assert::AreEqual (69, model.GetCapturePosition());

        model.SelectCaptureTrack   (QuarterTrackScan::kTrackCount);
        model.SelectCaptureQuarter (QuarterTrackScan::kPositionsPerTrack);
        Assert::AreEqual (69, model.GetCapturePosition(), L"out of range is ignored");
    }


    TEST_METHOD (Capture_Finish_KeepsTheImage_AndEnablesSave)
    {
        DriveTestPageModel  model;
        TrackCaptureResult  result;



        model.SetDriveMap (kBothDrives);
        model.StartCapture();
        Assert::IsFalse (model.CanSave());
        Assert::IsFalse (model.IsStopAvailable (Stop::CaptureSave));

        result.position    = 68;
        result.woz         = { 'W', 'O', 'Z', '2' };
        result.nibbleCount = 6400;
        result.bitCount    = 51024;
        model.FinishCapture (S_OK, result);

        Assert::IsTrue (model.GetState() == DriveTestState::Complete);
        Assert::IsTrue (model.CanSave());
        Assert::IsTrue (model.IsStopAvailable (Stop::CaptureSave));
        Assert::AreEqual (std::wstring (L"Track 17.00 captured: 6400 nibbles, 51024 bits."), model.GetCaptureStateText());
        Assert::AreEqual (std::wstring (L"Track 17.00.woz"), model.GetCaptureFileName());
    }


    TEST_METHOD (Capture_NoRevolution_FailsWithAMessage)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        model.StartCapture();
        model.FinishCapture (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), TrackCaptureResult {});

        Assert::IsTrue (model.GetState() == DriveTestState::Failed);
        Assert::IsFalse (model.CanSave());
        Assert::IsTrue (model.GetCaptureStateText().find (L"No repeating track") == 0);
    }


    TEST_METHOD (Feed_SamplesAndCapture_AreTakenBeforeTheEnd)
    {
        DriveSpeedFeed                   feed;
        std::vector<QuarterTrackSample>  samples = { MakeSample (0, 1.0f) };
        TrackCaptureResult               capture;
        HRESULT                          hr      = S_OK;
        CassoLinkStatus                  status;



        capture.position = 3;
        feed.AddSamples (samples);
        feed.SetCapture (capture);
        feed.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));

        Assert::IsFalse (feed.TryTakeEnd (hr, status), L"a sample is waiting");
        Assert::AreEqual ((size_t) 1, feed.TakeSamples().size());
        Assert::IsTrue  (feed.TryTakeEnd (hr, status));
        Assert::AreEqual (3, feed.TakeCapture().position);
        Assert::AreEqual (0, feed.TakeCapture().position, L"taken once");
    }


    static constexpr Byte             kSlot5        = 5;
    static constexpr Byte             kSlot6        = 6;
    static constexpr Byte             kDrive1       = 1;
    static constexpr Byte             kComplete     = 1;
    static constexpr Byte             kRunning      = 0;
    static constexpr int              kFailedTrack  = 5;
    static constexpr int              kFailedSector = 3;
    static constexpr Byte             kStepFields   = 16;
    static constexpr const char     * kTimestamp    = "2026-12-11T10:20:30Z";
    static constexpr const wchar_t  * kReportPath   = L"C:\\Reports\\drive.cassodiag";

    //  A results area for `testId` with its header: the status, slot 6, and
    //  drive 1. A verify's has every sector passed but kFailedSector of
    //  kFailedTrack, missing once; a scan's has every position read.
    static std::vector<Byte>  MakeArea (Byte testId, Byte status = kComplete)
    {
        std::vector<Byte>  area;
        size_t             size = DriveSpeedTest::kResultsHeaderSize;



        if (testId == TrackVerifyTest::kTestId)
        {
            size = TrackVerifyTest::kResultsAreaSize;
        }
        else if (testId == QuarterTrackScan::kTestId)
        {
            size = QuarterTrackScan::kResultsAreaFullSize;
        }

        area.assign (size, 0);
        area[0] = testId;
        area[1] = status;
        area[2] = kSlot6;
        area[3] = kDrive1;
        area[4] = 1;

        if (testId == TrackVerifyTest::kTestId)
        {
            area[TrackVerifyTest::kResultsHeaderSize + kFailedTrack * TrackVerifyTest::kSectorsPerTrack + kFailedSector]                                  = (Byte) VerifyResult::Missing;
            area[TrackVerifyTest::kResultsHeaderSize + TrackVerifyTest::kSectorCount + kFailedTrack * TrackVerifyTest::kSectorsPerTrack + kFailedSector] = 1;
        }

        if (testId == QuarterTrackScan::kTestId)
        {
            for (size_t at = QuarterTrackScan::kResultsHeaderSize; at < size; at += QuarterTrackScan::kBytesPerPosition)
            {
                area[at]     = (Byte) QuarterTrackScan::kFullNibbleUnits;
                area[at + 1] = (Byte) QuarterTrackScan::kFullPrologues;
                area[at + 2] = (Byte) QuarterTrackScan::kFullGoodFields;
            }
        }

        return area;
    }


    TEST_METHOD (Report_SavesTheDateSlotDriveTypeAndResults)
    {
        DriveTestPageModel  model;
        InMemoryFileSystem  fs;
        DiagnosticReport    loaded;
        std::vector<Byte>   area = MakeArea (TrackVerifyTest::kTestId);
        HRESULT             hr   = S_OK;



        model.SetDriveMap    (kBothDrives);
        model.SetController  (DriveController::Iwm);
        model.SetResultsArea (area);

        Assert::IsTrue (model.CanSaveReport (DriveTestKind::Verify));
        hr = model.SaveReport (DriveTestKind::Verify, kTimestamp, fs, kReportPath);
        Assert::IsTrue (SUCCEEDED (hr), L"saving the report");
        hr = loaded.Load (fs, kReportPath);
        Assert::IsTrue (SUCCEEDED (hr), L"loading the report");

        Assert::AreEqual (std::string (kTimestamp), loaded.timestamp);
        Assert::AreEqual<int> (TrackVerifyTest::kTestId, loaded.testId);
        Assert::AreEqual<int> (kSlot6,  loaded.drive.slot);
        Assert::AreEqual<int> (kDrive1, loaded.drive.drive);
        Assert::IsTrue (loaded.drive.controller == DriveController::Iwm, L"the drive type");
        Assert::IsTrue (loaded.status == DiagnosticStatus::Complete);
        Assert::IsTrue (loaded.results == area, L"the results area");
        Assert::IsFalse (loaded.summary.empty(), L"the verify's summary");
    }


    TEST_METHOD (Report_Speed_SummarizesTheReadings)
    {
        DriveTestPageModel  model = MakeRunning();
        DiagnosticReport    report;
        HRESULT             hr    = S_OK;



        model.AddReading (1000, 301.0);
        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));
        model.SetResultsArea (MakeArea (DriveSpeedTest::kTestId));

        hr = model.BuildReport (DriveTestKind::Speed, kTimestamp, report);
        Assert::IsTrue (SUCCEEDED (hr));
        Assert::IsTrue (report.summary.find ("Mean 300.5") != std::string::npos, L"the readings' mean");
        Assert::IsTrue (report.drive.controller == DriveController::DiskII, L"a Disk II unless set");
    }


    TEST_METHOD (Report_NotAvailable_WithNoAreaOrWhileATestRuns)
    {
        DriveTestPageModel  model;
        DiagnosticReport    report;
        HRESULT             hr = S_OK;



        model.SetDriveMap (kBothDrives);
        Assert::IsFalse (model.CanSaveReport (DriveTestKind::Scan), L"no run yet");
        hr = model.BuildReport (DriveTestKind::Scan, kTimestamp, report);
        Assert::IsTrue  (FAILED (hr));

        model.SetResultsArea (MakeArea (QuarterTrackScan::kTestId));
        Assert::IsTrue (model.CanSaveReport (DriveTestKind::Scan));
        Assert::IsFalse (model.CanSaveReport (DriveTestKind::Verify), L"each test has a separate area");

        model.Start();
        Assert::IsFalse (model.CanSaveReport (DriveTestKind::Scan), L"not while a test runs");
    }


    TEST_METHOD (Report_FileName_HasTheDriveAndTheTest)
    {
        DriveTestPageModel  model;



        model.SetResultsArea (MakeArea (TrackVerifyTest::kTestId));
        Assert::AreEqual (std::wstring (L"Drive 1 verify.cassodiag"), model.GetReportFileName (DriveTestKind::Verify));
    }


    TEST_METHOD (TabWalk_AfterTheSpeedRunEnds_SkipsStopToThePassesPicker)
    {
        DriveTestPageModel  model = MakeRunning();



        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));

        Assert::IsTrue (model.GetTabStop (Stop::Start,  false)     == Stop::SpeedChart, L"Stop is disabled once the run ends");
        Assert::IsTrue (model.GetTabStop (Stop::SpeedChart, false) == Stop::Passes);
        Assert::IsTrue (model.GetTabStop (Stop::Passes, true)      == Stop::SpeedChart);
    }


    TEST_METHOD (FormatTimestamp_IsIso8601Utc)
    {
        SYSTEMTIME  utc = {};



        utc.wYear   = 2026;
        utc.wMonth  = 12;
        utc.wDay    = 11;
        utc.wHour   = 10;
        utc.wMinute = 20;
        utc.wSecond = 30;

        Assert::AreEqual (std::string (kTimestamp), DriveTestPageModel::FormatTimestamp (utc));
        Assert::IsTrue (DiagnosticReport::IsValidTimestamp (DriveTestPageModel::FormatTimestamp (utc)));
    }


    TEST_METHOD (GetControllerType_IwmOnlyForSlot6OfAIIcOrAIIgs)
    {
        CassoLinkClient  iic;
        CassoLinkClient  iigs;
        CassoLinkClient  iie;
        CassoLinkClient  shim;



        iic.hasRomId  = true;
        iic.romId     = { 0x06, 0x00, 0x00, 0x00, 0x00 };
        iigs.hasRomId = true;
        iigs.romId    = { 0x06, 0xE0, 0x00, 0x00, 0x01 };
        iie.hasRomId  = true;
        iie.romId     = { 0x06, 0xE0, 0x00, 0x00, 0x00 };

        Assert::IsTrue (DriveTestPageModel::GetControllerType (iic,  kSlot6) == DriveController::Iwm);
        Assert::IsTrue (DriveTestPageModel::GetControllerType (iigs, kSlot6) == DriveController::Iwm);
        Assert::IsTrue (DriveTestPageModel::GetControllerType (iie,  kSlot6) == DriveController::DiskII);
        Assert::IsTrue (DriveTestPageModel::GetControllerType (iic,  kSlot5) == DriveController::DiskII, L"a card in another slot");
        Assert::IsTrue (DriveTestPageModel::GetControllerType (shim, kSlot6) == DriveController::DiskII, L"no ROM bytes");
    }


    TEST_METHOD (StoredResults_Verify_ShownAsACompletedRun_Once)
    {
        DriveTestPageModel  model;
        std::vector<Byte>   area = MakeArea (TrackVerifyTest::kTestId);
        VerifyTotals        totals;



        model.SetDriveMap (kBothDrives);

        Assert::IsTrue (model.ApplyStoredResults (area));
        Assert::IsTrue (model.GetKind()  == DriveTestKind::Verify);
        Assert::IsTrue (model.GetState() == DriveTestState::Complete);
        Assert::IsTrue (model.CanSaveReport (DriveTestKind::Verify));

        TrackVerifyTest::ComputeTotals (model.GetSectors(), totals);
        Assert::AreEqual (TrackVerifyTest::kSectorCount - 1, totals.sectorsPassed);
        Assert::AreEqual (1, totals.missing);
        Assert::IsTrue (model.GetFailureListText().find (L"Track 5, sector 3: missing") == 0);

        Assert::IsFalse (model.ApplyStoredResults (area), L"the same area again");
    }


    TEST_METHOD (StoredResults_Scan_ShownAsACompletedRun)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);

        Assert::IsTrue (model.ApplyStoredResults (MakeArea (QuarterTrackScan::kTestId)));
        Assert::IsTrue (model.GetKind()  == DriveTestKind::Scan);
        Assert::IsTrue (model.GetState() == DriveTestState::Complete);
        Assert::IsTrue (std::all_of (model.GetScanSamples().begin(), model.GetScanSamples().end(), [] (const QuarterTrackSample & sample) { return sample.isScanned; }));
        Assert::AreEqual (std::wstring (L"The scan ended."), model.GetScanStateText());
    }


    TEST_METHOD (StoredResults_NotShown_WhileRunning_ForSpeed_OrUnfinished)
    {
        DriveTestPageModel  model = MakeRunning();



        Assert::IsFalse (model.ApplyStoredResults (MakeArea (TrackVerifyTest::kTestId)), L"a test runs");

        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));
        Assert::IsFalse (model.ApplyStoredResults (MakeArea (TrackVerifyTest::kTestId, kRunning)), L"the Apple didn't finish it");
        Assert::IsFalse (model.ApplyStoredResults (MakeArea (DriveSpeedTest::kTestId)),            L"a speed test has no readings to display");
        Assert::IsTrue  (model.CanSaveReport (DriveTestKind::Speed),                                L"its area is stored for the report");
        Assert::IsTrue  (model.GetKind() == DriveTestKind::Speed);
    }


    //  A run that ended since the connect isn't replaced by the area read on
    //  that connect.
    TEST_METHOD (StoredResults_SameAreaAfterALaterRun_IsNotShownAgain)
    {
        DriveTestPageModel  model;
        std::vector<Byte>   stored = MakeArea (TrackVerifyTest::kTestId);
        std::vector<Byte>   later  = MakeArea (TrackVerifyTest::kTestId, (Byte) DiagnosticStatus::Canceled);



        model.SetDriveMap (kBothDrives);
        Assert::IsTrue (model.ApplyStoredResults (stored));

        model.StartVerify();
        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));
        model.SetResultsArea (later);

        Assert::IsFalse (model.ApplyStoredResults (stored));
        Assert::IsTrue (model.GetSectors()[(size_t) (kFailedTrack * TrackVerifyTest::kSectorsPerTrack + kFailedSector)].result == VerifyResult::NotTested, L"the later run's grid");
    }


    TEST_METHOD (Feed_Results_AreTakenOnce)
    {
        DriveSpeedFeed  feed;



        feed.SetResults (MakeArea (DriveSpeedTest::kTestId));

        Assert::AreEqual (DriveSpeedTest::kResultsHeaderSize, feed.TakeResults().size());
        Assert::IsTrue (feed.TakeResults().empty(), L"taken once");
    }


    //  A stepper test's reply of a track read well at each place, or of a
    //  position read well from above and below.
    static std::vector<Byte>  MakeStepTrack (Byte track)
    {
        Byte  at = (Byte) (track * StepperTest::kPositionsPerTrack);



        return { track, kStepFields, at, kStepFields, at, kStepFields, at };
    }

    static std::vector<Byte>  MakeStepPosition (Byte position)
    {
        return { position, kStepFields, position, kStepFields, position, kStepFields, position,
                           kStepFields, position, kStepFields, position, kStepFields, position };
    }


    TEST_METHOD (Stepper_Start_LoadsThenRunsWithEachReply)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        model.StartStepper();

        Assert::IsTrue (model.GetKind() == DriveTestKind::Stepper);
        Assert::IsTrue (model.GetState() == DriveTestState::LoadingModule);
        Assert::IsTrue (model.CanStopStepper());
        Assert::IsFalse (model.CanStopVerify(), L"the verify's Stop is for the verify");

        model.AddStepReplies ({ MakeStepTrack (3) });

        Assert::IsTrue (model.GetState() == DriveTestState::Running);
        Assert::IsTrue (model.GetStepperRun().tracks[3].isTested);
        Assert::AreEqual (std::wstring (L"Whole tracks: 1 of 35 read."), model.GetStepperStateText());

        model.AddStepReplies ({ MakeStepPosition (12) });

        Assert::AreEqual (std::wstring (L"Quarter tracks: 1 of 140 read."), model.GetStepperStateText());
        Assert::IsTrue (model.GetStepperFindingsText().empty(), L"no findings until the test ends");
    }


    TEST_METHOD (Stepper_ARunWithGoodReads_IsHealthy)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        model.StartStepper();
        model.AddStepReplies ({ MakeStepTrack (3), MakeStepPosition (12) });
        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));

        Assert::AreEqual (std::wstring (L"The stepper test ended."), model.GetStepperStateText());
        Assert::AreEqual (std::wstring (L"Every step lands correctly."), model.GetStepperFindingsText());
        Assert::AreEqual (std::wstring (L"1 track and 1 position tested."), DriveTestPageModel::FormatStepperSummary (model.GetStepperRun()));
        Assert::IsTrue (DriveTestTreeModel::GetStepperHealth (model.GetStepperRun()) == DriveHealth::Good);
    }


    TEST_METHOD (Stepper_APositionReadAsItsNeighbor_IsAFinding)
    {
        DriveTestPageModel  model;
        std::vector<Byte>   reply = MakeStepPosition (12);



        reply[1 + StepResult::kAt * StepperTest::kReadSize + 1] = 13;

        model.SetDriveMap (kBothDrives);
        model.StartStepper();
        model.AddStepReplies ({ reply });
        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));

        Assert::IsFalse (model.GetStepperFindingsText().empty());
        Assert::AreNotEqual (std::wstring (L"Every step lands correctly."), model.GetStepperFindingsText());
        Assert::IsTrue (DriveTestTreeModel::GetStepperHealth (model.GetStepperRun()) != DriveHealth::Good);
    }


    TEST_METHOD (Stepper_RepliesAfterTheEnd_AreDropped)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        model.StartStepper();
        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));
        model.AddStepReplies ({ MakeStepTrack (3) });

        Assert::IsFalse (model.GetStepperRun().tracks[3].isTested);
        Assert::IsTrue (model.GetStepperFindingsText().empty(), L"nothing tested, so no findings");
    }


    TEST_METHOD (Stepper_Running_TabGoesToItsStop)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        model.StartStepper();

        Assert::IsTrue (model.GetEntryStop (true) == Stop::StepperStop);
        Assert::IsFalse (model.IsStopAvailable (Stop::StepperStart));
        Assert::IsFalse (model.IsStopAvailable (Stop::VerifyStop));
    }


    TEST_METHOD (Stepper_PromptTitle_IsTheWritingTest)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        model.StartVerify();
        Assert::AreEqual (std::wstring (L"Format and verify"), model.GetPromptTitle());

        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));
        model.StartStepper();
        Assert::AreEqual (std::wstring (L"Stepper test"), model.GetPromptTitle());
    }


    TEST_METHOD (Stepper_StoredResults_AreApplied_AndReported)
    {
        DriveTestPageModel  model;
        StepperRun          run;
        std::vector<Byte>   area;
        DiagnosticReport    report;
        HRESULT             hr = S_OK;



        StepperTest::InitRun (run);
        hr = StepperTest::DecodeReply (MakeStepPosition (12), run);
        Assert::IsTrue (SUCCEEDED (hr));

        StepperTest::BuildResults (run, kComplete, kSlot6, kDrive1, area);

        model.SetDriveMap (kBothDrives);
        Assert::IsTrue (model.ApplyStoredResults (area));
        Assert::IsTrue (model.GetKind() == DriveTestKind::Stepper);
        Assert::IsTrue (model.GetStepperRun().positions[12].isTested);
        Assert::IsTrue (model.CanSaveReport (DriveTestKind::Stepper));

        hr = model.BuildReport (DriveTestKind::Stepper, kTimestamp, report);
        Assert::IsTrue (SUCCEEDED (hr));
        Assert::AreEqual (StepperTest::kTestId, report.testId);
        Assert::IsTrue (model.GetReportFileName (DriveTestKind::Stepper).find (L"stepper") != std::wstring::npos);
    }


    TEST_METHOD (Alignment_Start_LoadsThenRunsWithEachReply)
    {
        DriveTestPageModel              model;
        std::vector<std::vector<Byte>>  replies = AlignmentFixtures::MakeReplies (AlignmentFixtures::MakeRun (0.0, 0.0));



        model.SetDriveMap (kBothDrives);
        model.StartAlignment();

        Assert::IsTrue (model.GetKind() == DriveTestKind::Alignment);
        Assert::IsTrue (model.GetState() == DriveTestState::LoadingModule);
        Assert::IsTrue (model.CanStopAlignment());
        Assert::IsFalse (model.CanStartAlignment());
        Assert::AreEqual (std::wstring (L"Loading the drive test on the Apple..."), model.GetAlignmentStateText());

        model.AddStepReplies ({ replies[0] });

        Assert::IsTrue (model.GetState() == DriveTestState::Running);
        Assert::IsTrue (model.GetAlignmentRun().tracks[0].isTested);
        Assert::IsFalse (model.GetAlignmentRun().tracks[1].isTested);
        Assert::AreEqual (std::wstring (L"Tracks read: 1 of 8."), model.GetAlignmentStateText());
        Assert::IsFalse (model.GetAlignmentLines()[0].isShown, L"no finding until the test ends");
    }


    TEST_METHOD (Alignment_ACenteredRun_HasThreeGreenLines)
    {
        DriveTestPageModel  model = DriveRunFixtures::MakeAlignment (DriveRunFixtures::End::Complete);
        auto                lines = model.GetAlignmentLines();



        Assert::AreEqual (std::wstring (L"The alignment test ended."), model.GetAlignmentStateText());

        for (const DriveTestPageModel::AlignmentLine & line : lines)
        {
            Assert::IsTrue (line.isShown);
            Assert::IsTrue (line.level == AlignLevel::Green);
            Assert::IsFalse (line.text.empty());
        }

        Assert::AreEqual (std::wstring (L"Head is centered"), lines[0].text);
        Assert::AreEqual (std::wstring (L"Stepper lands the same from both directions"), lines[1].text);
        Assert::AreEqual (std::wstring (L"Track 0 reads the same every time"), lines[2].text);
    }


    TEST_METHOD (Alignment_AnOffCenterRun_HasANonGreenCenteringLine)
    {
        DriveTestPageModel  model = DriveRunFixtures::MakeAlignment (DriveRunFixtures::End::Complete, 2.0, 2.0);
        auto                lines = model.GetAlignmentLines();



        Assert::IsTrue (lines[0].level != AlignLevel::Green);
        Assert::IsTrue (lines[0].text.find (L"off center") != std::wstring::npos);
    }


    TEST_METHOD (Alignment_WithNoDisk_HasAMessageForAnUnformattedDiskToo)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        model.StartAlignment();
        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNotFound, 0));

        Assert::AreEqual (std::wstring (L"No disk in the drive, or the disk is unformatted."), model.GetFailureText());
    }


    TEST_METHOD (Alignment_ADiskItCantUse_HasOneRedLineWithTheReason)
    {
        DriveTestPageModel  model = DriveRunFixtures::MakeUnusableAlignment();
        auto                lines = model.GetAlignmentLines();



        Assert::IsTrue (lines[0].isShown);
        Assert::IsTrue (lines[0].level == AlignLevel::Red);
        Assert::IsTrue (lines[0].text.find (L"can't be used for the alignment test") != std::wstring::npos);
        Assert::IsFalse (lines[1].isShown);
        Assert::IsFalse (lines[2].isShown);
    }


    TEST_METHOD (Alignment_ACanceledRun_HasNoFindingLines)
    {
        DriveTestPageModel  model = DriveRunFixtures::MakeAlignment (DriveRunFixtures::End::Canceled);



        Assert::AreEqual (std::wstring (L"Stopped."), model.GetAlignmentStateText());
        Assert::IsFalse (model.GetAlignmentLines()[0].isShown);
    }


    TEST_METHOD (Alignment_RepliesAfterTheEnd_AreDropped)
    {
        DriveTestPageModel              model;
        std::vector<std::vector<Byte>>  replies = AlignmentFixtures::MakeReplies (AlignmentFixtures::MakeRun (0.0, 0.0));



        model.SetDriveMap (kBothDrives);
        model.StartAlignment();
        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNone));
        model.AddStepReplies ({ replies[0] });

        Assert::IsFalse (model.GetAlignmentRun().tracks[0].isTested);
    }


    TEST_METHOD (Alignment_Running_TabGoesToItsStop_AndTheStartIsOutOfTheWalk)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        model.StartAlignment();

        Assert::IsTrue (model.GetEntryStop (true) == Stop::AlignStop);
        Assert::IsFalse (model.IsStopAvailable (Stop::AlignStart));
        Assert::IsTrue (model.IsStopAvailable (Stop::AlignStop));
    }


    TEST_METHOD (Alignment_IdleTab_VisitsStartThenTheNextSection)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        model.SetPickerShown (false);
        model.SetScanShown   (false);

        Assert::IsTrue (model.IsStopAvailable (Stop::AlignStart));
        Assert::IsFalse (model.IsStopAvailable (Stop::AlignStop));
        Assert::IsTrue (model.GetTabStop (Stop::StepperStart, false) == Stop::AlignStart);
        Assert::IsTrue (model.GetTabStop (Stop::AlignStart, false)   == Stop::CaptureTrack);
        Assert::IsTrue (model.GetTabStop (Stop::CaptureTrack, true)  == Stop::AlignStart);
    }


    TEST_METHOD (Alignment_PromptTitle_AndTestId_AndReportFileName)
    {
        DriveTestPageModel  model = DriveRunFixtures::MakeAlignment (DriveRunFixtures::End::Complete);
        DiagnosticReport    report;
        std::vector<Byte>   area;



        AlignmentTest::BuildResults (AlignmentFixtures::MakeRun (0.0, 0.0), kComplete, kSlot6, kDrive1, area);
        model.SetResultsArea (area);

        Assert::AreEqual (std::wstring (L"Alignment test"), model.GetPromptTitle());
        Assert::AreEqual (S_OK, model.BuildReport (DriveTestKind::Alignment, kTimestamp, report));
        Assert::AreEqual (AlignmentTest::kTestId, report.testId);
        Assert::IsTrue (model.GetReportFileName (DriveTestKind::Alignment).find (L"alignment") != std::wstring::npos);
    }


    TEST_METHOD (Alignment_StoredResults_AreApplied)
    {
        DriveTestPageModel  model;
        std::vector<Byte>   area;



        AlignmentTest::BuildResults (AlignmentFixtures::MakeRun (0.0, 0.0), kComplete, kSlot6, kDrive1, area);

        model.SetDriveMap (kBothDrives);

        Assert::IsTrue (model.ApplyStoredResults (area));
        Assert::IsTrue (model.GetKind() == DriveTestKind::Alignment);
        Assert::IsTrue (model.GetAlignmentRun().tracks[0].isTested);
        Assert::IsTrue (model.GetAlignmentLines()[0].isShown);
    }


    TEST_METHOD (Alignment_Instruction_SaysWhatDiskToUse)
    {
        std::wstring  text = DriveTestPageModel::GetAlignmentInstructionText();



        Assert::IsTrue (text.find (L"commercial disk without copy protection") != std::wstring::npos);
        Assert::IsTrue (text.find (L"writes nothing") != std::wstring::npos);
    }


    TEST_METHOD (Leave_ProDosName_ValidatesAndGatesVerify)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);
        model.SelectLeaveFormat (DriveTestKind::Verify, (int) VerifyLeaveFormat::ProDos);

        Assert::IsTrue (model.IsLeaveValid (DriveTestKind::Verify), L"BLANK is a ProDOS name");
        Assert::IsTrue (model.IsStopAvailable (Stop::VerifyVolume), L"the name field is a stop");
        Assert::IsTrue (model.GetTabStop (Stop::VerifyLeave, false) == Stop::VerifyVolume);

        model.SetLeaveText (DriveTestKind::Verify, L"1DISK");

        Assert::IsFalse (model.GetLeaveError (DriveTestKind::Verify).empty(), L"a name starting with a digit");
        Assert::IsFalse (model.CanStartVerify());
        Assert::IsFalse (model.IsStopAvailable (Stop::Verify));
        Assert::IsTrue  (model.CanStartStepper(), L"the stepper test's options are its own");
        Assert::IsTrue  (model.GetLeave (DriveTestKind::Verify).leaveFormat == VerifyLeaveFormat::None, L"options a run can't use");
    }


    TEST_METHOD (Leave_Dos33Number_IsOneTo254)
    {
        DriveTestPageModel  model;
        VerifyFindings      leave;



        model.SetDriveMap (kBothDrives);
        model.SelectLeaveFormat (DriveTestKind::Stepper, (int) VerifyLeaveFormat::Dos33);

        Assert::AreEqual (std::wstring (L"Volume number"), model.GetLeaveFieldLabel (DriveTestKind::Stepper));

        for (const wchar_t * bad : { L"0", L"255", L"", L"1x" })
        {
            model.SetLeaveText (DriveTestKind::Stepper, bad);
            Assert::IsFalse (model.IsLeaveValid (DriveTestKind::Stepper), bad);
        }

        model.SetLeaveText (DriveTestKind::Stepper, L"200");
        leave = model.GetLeave (DriveTestKind::Stepper);

        Assert::IsTrue (leave.leaveFormat == VerifyLeaveFormat::Dos33);
        Assert::AreEqual (200, leave.volumeNumber);
        Assert::IsTrue (model.IsStopAvailable (Stop::StepperVolume));
    }


    TEST_METHOD (Verify_KeepsEachHalf_TheOxideFinding_AndTheFormatLeft)
    {
        DriveTestPageModel  model    = DriveRunFixtures::MakeShedding();
        VerifyFindings      findings = model.GetVerifyFindings (DriveTestKind::Verify);
        VerifyTotals        first;
        VerifyTotals        second;



        TrackVerifyTest::ComputeTotals (model.GetHalfSectors (1), first);
        TrackVerifyTest::ComputeTotals (model.GetHalfSectors (2), second);

        Assert::IsTrue (model.HasSecondHalf());
        Assert::AreEqual (first.sectorsTested, first.sectorsPassed, L"the first pass passed");
        Assert::AreEqual (second.sectorsTested - 2 * DriveRunFixtures::kSheddingStep, second.sectorsPassed, L"the last pass's failures");
        Assert::IsTrue (findings.isOxideShedding);
        Assert::IsTrue (findings.formatOutcome == VerifyFormatOutcome::Ready);
        Assert::IsTrue (model.GetVerifySummaryText().find (L"left formatted as ProDOS, volume /BLANK") != std::wstring::npos);
        Assert::IsTrue (model.GetVerifySummaryText().find (L"oxide") != std::wstring::npos);
    }


    TEST_METHOD (FailureCause_HasALineForEachCause_AndNoneForACleanRun)
    {
        VerifyFindings  findings;



        Assert::IsTrue (DriveTestPageModel::FormatFailureCause (findings).empty());

        findings.cause      = FailureCause::BadSpot;
        findings.spotCount  = 1;
        findings.spotTrack  = 12;
        findings.spotSector = 5;
        Assert::AreEqual (std::wstring (L"Likely cause: a bad spot on the disk (track 12, sector 5)."), DriveTestPageModel::FormatFailureCause (findings));

        findings.spotCount = 3;
        Assert::AreEqual (std::wstring (L"Likely cause: bad spots on the disk (track 12, sector 5, and 2 more)."), DriveTestPageModel::FormatFailureCause (findings));

        findings.cause = FailureCause::Drive;
        Assert::AreEqual (std::wstring (L"Likely cause: the drive."), DriveTestPageModel::FormatFailureCause (findings));

        findings.cause = FailureCause::OffCenterDisk;
        Assert::IsTrue (DriveTestPageModel::FormatFailureCause (findings).find (L"sat off center") != std::wstring::npos);

        findings.cause = FailureCause::Undetermined;
        Assert::IsTrue (DriveTestPageModel::FormatFailureCause (findings).find (L"Cause not determined.") == 0);
        Assert::IsTrue (DriveTestPageModel::FormatVerifyFindings (findings).find (L"Cause not determined.") == 0, L"the cause is the first line");
    }


    TEST_METHOD (Verify_LeavePassWithAFailure_IsFailed)
    {
        DriveTestPageModel                                           model;
        std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack>  results;



        results.fill (VerifyResult::Pass);

        model.SetDriveMap (kBothDrives);
        model.SelectLeaveFormat (DriveTestKind::Verify, (int) VerifyLeaveFormat::Dos33);
        model.StartVerify();

        for (int track = 0; track < TrackVerifyTest::kTrackCount; track++)
        {
            results[0] = (track == 9) ? VerifyResult::Missing : VerifyResult::Pass;
            model.AddTrackResults (DriveTestPageModel::kLeavePass, track, results);
        }

        Assert::IsTrue (model.GetVerifyFindings (DriveTestKind::Verify).formatOutcome == VerifyFormatOutcome::Failed);
        Assert::IsTrue (model.GetVerifyStateText().find (L"Leaving the disk formatted as DOS 3.3") == 0);
    }
};
