#include "Pch.h"

#include "DriveRunFixtures.h"
#include "../CassoLink/Diagnostics/DiskRunFixtures.h"
#include "CassoExplorer/Model/DriveCheckHistory.h"
#include "CassoExplorer/Model/DriveHistoryRows.h"
#include "CassoExplorer/Model/DriveRunBuilder.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckHistoryTests
//
//
//  The runs of a check on a drive, the one its health is from, and the reason
//  for each result.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveCheckHistoryTests)
{
public:
    using End  = DriveRunFixtures::End;
    using Runs = DiskRunFixtures;

    static constexpr const char *  kT1 = "2026-12-10T10:00:00Z";
    static constexpr const char *  kT2 = "2026-12-11T10:00:00Z";
    static constexpr const char *  kT3 = "2026-12-12T10:00:00Z";


    static DiagnosticRun  MakeRun (const DriveTestPageModel & model, DriveTestKind kind, const char * timestamp)
    {
        DiagnosticRun  run;



        Assert::AreEqual (S_OK, DriveRunBuilder::Build (model, kind, timestamp, run));

        run.id = timestamp;

        return run;
    }


    static DiagnosticRun  MakeSpeed (double rpm, const char * timestamp, End end = End::Complete)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (DriveRunFixtures::kBothDrives);
        model.SelectIndex (1);
        model.SetSlot     (DriveRunFixtures::kSlot);
        model.Start();

        if (end == End::Complete)
        {
            model.AddReading (1000, rpm);
            model.AddReading (2000, rpm);
        }

        model.Finish (end == End::Complete ? S_OK : HRESULT_FROM_WIN32 (ERROR_CANCELLED), DriveRunFixtures::MakeStatus());

        return MakeRun (model, DriveTestKind::Speed, timestamp);
    }


    static DriveCheckReason  GetReason (const DiagnosticRun & run)
    {
        return DriveCheckReasons::Get (run.reports.front());
    }


    TEST_METHOD (Reason_Speed_HasTheReadingAndTheLimitItPassed)
    {
        Assert::AreEqual (std::wstring (L"299.8 RPM"), GetReason (MakeSpeed (299.8, kT1)).summary);
        Assert::IsTrue   (GetReason (MakeSpeed (299.8, kT1)).nextStep.empty());
        Assert::AreEqual (std::wstring (L"302.1 RPM, which is too fast. The upper limit is 301.5 RPM."), GetReason (MakeSpeed (302.1, kT1)).summary);
        Assert::AreEqual (std::wstring (L"290.0 RPM, which is too slow. The lower limit is 298.5 RPM."), GetReason (MakeSpeed (290.0, kT1)).summary);
        Assert::AreEqual (std::wstring (L"Run the speed test and adjust the drive's speed to between 299.5 and 300.5 RPM."), GetReason (MakeSpeed (302.1, kT1)).nextStep);
    }


    TEST_METHOD (Reason_SpeedDetails_HaveTheRangeAndTheOffsetFromItsMidpoint)
    {
        std::wstring  range = L"Recommended: 299.5 to 300.5 RPM, midpoint 300.0 RPM.\n";



        Assert::AreEqual (range + L"This drive is 0.10% slower than the midpoint.", GetReason (MakeSpeed (299.7, kT1)).details);
        Assert::AreEqual (range + L"This drive is 0.70% faster than the midpoint.", GetReason (MakeSpeed (302.1, kT1)).details);
        Assert::AreEqual (range + L"This drive's speed is at the midpoint.",        GetReason (MakeSpeed (300.0, kT1)).details);
    }


    TEST_METHOD (Reason_Alignment_HasTheOffsetTheDirectionAndTheLimit)
    {
        DriveCheckReason  inward  = GetReason (MakeRun (DriveRunFixtures::MakeAlignment (End::Complete, 0.6, 0.6),   DriveTestKind::Alignment, kT1));
        DriveCheckReason  outward = GetReason (MakeRun (DriveRunFixtures::MakeAlignment (End::Complete, -0.8, -0.8), DriveTestKind::Alignment, kT1));
        DriveCheckReason  good    = GetReason (MakeRun (DriveRunFixtures::MakeAlignment (End::Complete),             DriveTestKind::Alignment, kT1));



        Assert::IsTrue   (inward.summary.starts_with (L"The head is about 0."), inward.summary.c_str());
        Assert::IsTrue   (inward.summary.ends_with (L" quarter tracks too far inward. The limit is 0.5."), inward.summary.c_str());
        Assert::IsTrue   (outward.summary.ends_with (L" quarter tracks too far outward. The limit is 0.5."), outward.summary.c_str());
        Assert::AreEqual (std::wstring (DriveCheckReasons::kOtherDrive), inward.nextStep);
        Assert::IsTrue   (good.nextStep.empty());
    }


    TEST_METHOD (Reason_AnAlignmentDiskThatCantBeUsed_IsNoResultWithTheCause)
    {
        DriveCheckHistory  history;



        history.Set (DriveCheck::Alignment, { MakeRun (DriveRunFixtures::MakeUnusableAlignment(), DriveTestKind::Alignment, kT1) }, DiskDiagnosis());

        Assert::AreEqual<size_t> (1, history.GetRuns().size());
        Assert::IsTrue (DriveHealth::Untested == history.GetHealth());
        Assert::IsFalse (history.GetRuns()[0].isCounted);
        Assert::IsTrue (history.GetRuns()[0].reason.summary.starts_with (L"This disk can't be used for the alignment test."));
    }


    TEST_METHOD (Reason_Verify_HasTheFailedSectorsAndTheirTracks)
    {
        Runs  runs;



        runs.Add (Runs::kDriveV, Runs::kDiskA, { { 30, 1 }, { 31, 2 }, { 34, 3 } });
        runs.Add (Runs::kDriveV, Runs::kDiskA);

        Assert::AreEqual (std::wstring (L"3 of 560 sectors failed, on tracks 30 to 31 and 34."), GetReason (runs.runs[Runs::kDriveV][0]).summary);
        Assert::AreEqual (std::wstring (L"All 560 sectors passed."), GetReason (runs.runs[Runs::kDriveV][1]).summary);
    }


    //  The canceled run is newer than the one the health is from.
    TEST_METHOD (Set_ListsTheNewestFirst_AndMarksTheCurrentResult)
    {
        DriveCheckHistory  history;



        history.Set (DriveCheck::Speed, { MakeSpeed (302.1, kT1), MakeSpeed (300.0, kT2), MakeSpeed (0.0, kT3, End::Canceled) }, DiskDiagnosis());

        Assert::AreEqual<size_t> (3, history.GetRuns().size());
        Assert::AreEqual (std::string (kT3), history.GetRuns()[0].timestamp);
        Assert::AreEqual (std::wstring (L"Canceled"), history.GetRuns()[0].reason.summary);
        Assert::IsFalse (history.GetRuns()[0].isCurrent);
        Assert::IsTrue  (history.GetRuns()[1].isCurrent);
        Assert::IsFalse (history.GetRuns()[2].isCurrent);
        Assert::IsTrue  (DriveHealth::Good == history.GetHealth());
        Assert::AreEqual (std::wstring (L"1 of the last 2 runs had a warning or failed."), history.GetRecentText());
    }


    TEST_METHOD (GetRecentText_RunsThatAgree_IsEmpty)
    {
        DriveCheckHistory  history;



        history.Set (DriveCheck::Speed, { MakeSpeed (302.1, kT1), MakeSpeed (302.2, kT2) }, DiskDiagnosis());
        Assert::IsTrue (history.GetRecentText().empty());

        history.Set (DriveCheck::Speed, { MakeSpeed (300.0, kT1), MakeSpeed (300.0, kT2) }, DiskDiagnosis());
        Assert::IsTrue (history.GetRecentText().empty());
    }


    //  The health is the one the tree and the tiles have.
    TEST_METHOD (Set_ADiskAtFault_IsListedAndNotCounted)
    {
        Runs                   runs;
        DriveCheckHistory      history;
        DiagnosticCatalogData  catalog;
        DiskDiagnosis          diagnosis;



        runs.Add (Runs::kDriveV, Runs::kDiskA, { { 17, 4 } });
        runs.Add (Runs::kDriveV, Runs::kDiskB);
        runs.Add (Runs::kDriveV, Runs::kDiskA, { { 17, 4 } });

        catalog.disks.push_back ({ Runs::kDiskA, "Scratch disk 1", false });
        diagnosis = runs.Compare();

        history.Set (DriveCheck::FormatAndVerify, runs.runs[Runs::kDriveV], diagnosis);

        Assert::AreEqual<size_t> (3, history.GetRuns().size());
        Assert::IsTrue  (history.GetRuns()[0].isDiskFault);
        Assert::IsFalse (history.GetRuns()[0].isCounted);
        Assert::IsTrue  (history.GetRuns()[1].isCurrent);
        Assert::IsTrue  (DriveTestTreeModel::GetLatestTestHealth (TrackVerifyTest::kTestId, runs.runs[Runs::kDriveV], diagnosis) == history.GetHealth());

        std::vector<DriveHistoryRow>  rows = DriveHistoryRows::Build (history, catalog);

        Assert::AreEqual (std::wstring (L"Warning"), rows[0].resultText);
        Assert::AreEqual (std::wstring (L"Scratch disk 1"), rows[0].diskText);
        Assert::AreEqual (std::wstring (L"Not counted, because the disk was the cause. 1 of 560 sectors failed, on track 17."), rows[0].reasonText);
        Assert::AreEqual (std::wstring (L"Current result. All 560 sectors passed."), rows[1].reasonText);
    }
};
