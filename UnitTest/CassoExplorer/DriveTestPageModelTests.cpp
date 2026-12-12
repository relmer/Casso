#include "Pch.h"
#include "CassoExplorer/Model/DriveSpeedFeed.h"
#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoExplorer/Window/DriveSpeedGauge.h"
#include "CassoLink/CassoLinkHost.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModelTests
//
//  The drive test page's model alone: its drives from a drive map, the
//  speed test's states and their text, the Status messages, and the order
//  Tab moves through the picker, Start, and Stop. Also the feed between the
//  link's thread and the window's, and the gauge's scale.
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
        Assert::AreEqual (std::wstring (L"No disk in the drive"), model.GetStateText());
    }


    TEST_METHOD (NotFound_WithNibbles_IsUnformatted)
    {
        DriveTestPageModel  model = MakeRunning();



        model.Finish (S_OK, MakeStatus (CassoLinkHost::kErrorNotFound, 1));

        Assert::AreEqual (std::wstring (L"The disk isn't formatted"), model.GetStateText());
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


    TEST_METHOD (Tab_Idle_GoesPickerThenStart)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (kBothDrives);

        Assert::IsTrue (model.GetEntryStop (true)                   == Stop::DrivePicker);
        Assert::IsTrue (model.GetTabStop (Stop::DrivePicker, false) == Stop::Start);
        Assert::IsTrue (model.GetTabStop (Stop::Start, false)       == Stop::Count, L"Stop is disabled, so the walk leaves the page");
        Assert::IsTrue (model.GetEntryStop (false)                  == Stop::Start);
        Assert::IsTrue (model.GetTabStop (Stop::DrivePicker, true)  == Stop::Count);
    }


    TEST_METHOD (Tab_Running_GoesToStopAlone)
    {
        DriveTestPageModel  model = MakeRunning();



        Assert::IsTrue (model.GetEntryStop (true)  == Stop::Stop);
        Assert::IsTrue (model.GetEntryStop (false) == Stop::Stop);
        Assert::IsTrue (model.GetTabStop (Stop::Stop, false) == Stop::Count);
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
};
