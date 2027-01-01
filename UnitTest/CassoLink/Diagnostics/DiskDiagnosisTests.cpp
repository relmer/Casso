#include "Pch.h"

#include "DiskRunFixtures.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosisTests
//
//  The verdict on a disk or a drive after each run: the likely verdict of a
//  second disk, the run it requests, and the verdict that run confirms.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskDiagnosisTests)
{
public:

    using Fixture = DiskRunFixtures;
    using Places  = std::vector<DiskRunFixtures::Place>;

    static constexpr const char  * kV = Fixture::kDriveV;
    static constexpr const char  * kW = Fixture::kDriveW;
    static constexpr const char  * kA = Fixture::kDiskA;
    static constexpr const char  * kB = Fixture::kDiskB;
    static constexpr const char  * kC = Fixture::kDiskC;
    static constexpr const char  * kD = Fixture::kDiskD;


    static Places  GetSpot()       { return { { 17, 4 }, { 17, 5 } };              }
    static Places  GetSpotTurned() { return { { 17, 11 }, { 17, 12 } };            }
    static Places  GetOther()      { return { { 3, 1 }, { 30, 9 } };               }
    static Places  GetWander()     { return { { 5, 1 }, { 9, 14 }, { 20, 7 } };    }


    static void  AssertVerdict (DiskVerdict expected, const DiagnosisVerdict & verdict, const wchar_t * message)
    {
        Assert::AreEqual ((int) expected, (int) verdict.verdict, message);
    }


    static void  AssertRequest (DiskRequestKind kind, const std::vector<std::string> & diskIds, const DiagnosisVerdict & verdict)
    {
        Assert::AreEqual ((int) kind, (int) verdict.request.kind, L"the kind of run requested");
        Assert::IsTrue (diskIds == verdict.request.diskIds, L"the disks requested");
    }


    TEST_METHOD (OneFailure_IsUndetermined_AndRequestsASecondDisk)
    {
        Fixture        runs;
        std::string    run       = runs.Add (kV, kA, GetSpot());
        DiskDiagnosis  diagnosis = runs.Compare();



        AssertVerdict (DiskVerdict::Undetermined, diagnosis.GetDiskVerdict (kA), L"the disk");
        AssertVerdict (DiskVerdict::Undetermined, diagnosis.GetDriveVerdict (kV), L"the drive");
        AssertRequest (DiskRequestKind::SecondDisk, {}, diagnosis.GetDriveVerdict (kV));
        Assert::IsTrue (diagnosis.GetDriveVerdict (kV).runIds == std::vector<std::string> { run }, L"the run behind it");
    }


    TEST_METHOD (SecondDiskPasses_TheDiskIsLikelyBad)
    {
        Fixture        runs;
        std::string    failed    = runs.Add (kV, kA, GetSpot());
        std::string    passed    = runs.Add (kV, kB);
        DiskDiagnosis  diagnosis = runs.Compare();



        AssertVerdict (DiskVerdict::LikelyBad, diagnosis.GetDiskVerdict (kA), L"the first disk");
        AssertVerdict (DiskVerdict::None, diagnosis.GetDiskVerdict (kB), L"the second disk");
        AssertVerdict (DiskVerdict::None, diagnosis.GetDriveVerdict (kV), L"the drive");
        AssertRequest (DiskRequestKind::SameDisk, { kA }, diagnosis.GetDiskVerdict (kA));
        Assert::IsTrue (diagnosis.GetDiskVerdict (kA).runIds == std::vector<std::string> { failed, passed }, L"the runs behind it");
        Assert::AreEqual (std::string (kA), diagnosis.GetRequestedDisk (kV), L"the disk of the next run");
    }


    //  The spot is at other sector numbers in the second run, since a format
    //  starts sector 0 at another angle.
    TEST_METHOD (LikelyBadDisk_FailsAgainInTheSamePlaces_IsBad)
    {
        Fixture        runs;
        std::string    first     = runs.Add (kV, kA, GetSpot());
        std::string    passed    = runs.Add (kV, kB);
        std::string    again     = runs.Add (kV, kA, GetSpotTurned());
        DiskDiagnosis  diagnosis = runs.Compare();



        AssertVerdict (DiskVerdict::Bad, diagnosis.GetDiskVerdict (kA), L"the disk");
        AssertVerdict (DiskVerdict::None, diagnosis.GetDriveVerdict (kV), L"the drive");
        AssertRequest (DiskRequestKind::None, {}, diagnosis.GetDiskVerdict (kA));
        Assert::IsTrue (diagnosis.GetDiskVerdict (kA).runIds == std::vector<std::string> { first, passed, again }, L"the runs behind it");
    }


    //  Two failures before the second disk don't confirm anything: the
    //  confirming run comes after the likely verdict.
    TEST_METHOD (TwoFailuresThenAPass_IsOnlyLikelyBad)
    {
        Fixture  runs;



        runs.Add (kV, kA, GetSpot());
        runs.Add (kV, kA, GetSpot());
        runs.Add (kV, kB);

        AssertVerdict (DiskVerdict::LikelyBad, runs.Compare().GetDiskVerdict (kA), L"the disk");
    }


    TEST_METHOD (LikelyBadDisk_FailsInOtherPlaces_IsUndetermined)
    {
        Fixture        runs;
        DiskDiagnosis  diagnosis;



        runs.Add (kV, kA, GetSpot());
        runs.Add (kV, kB);
        runs.Add (kV, kA, GetOther());

        diagnosis = runs.Compare();

        AssertVerdict (DiskVerdict::Undetermined, diagnosis.GetDiskVerdict (kA), L"the disk");
        AssertVerdict (DiskVerdict::Undetermined, diagnosis.GetDriveVerdict (kV), L"the drive");
        AssertRequest (DiskRequestKind::OneInOtherDrive, { kA }, diagnosis.GetDiskVerdict (kA));

        runs.Add (kW, kA, GetWander());

        AssertVerdict (DiskVerdict::Bad, runs.Compare().GetDiskVerdict (kA), L"the disk after it fails in another drive too");
    }


    TEST_METHOD (LikelyBadDisk_PassesInAnotherDrive_IsUndetermined)
    {
        Fixture        runs;
        DiskDiagnosis  diagnosis;



        runs.Add (kV, kA, GetSpot());
        runs.Add (kV, kB);
        runs.Add (kW, kA);

        diagnosis = runs.Compare();

        AssertVerdict (DiskVerdict::Undetermined, diagnosis.GetDiskVerdict (kA), L"the disk");
        AssertRequest (DiskRequestKind::SameDisk, { kA }, diagnosis.GetDiskVerdict (kA));

        runs.Add (kV, kA, GetSpot());

        AssertVerdict (DiskVerdict::Bad, runs.Compare().GetDiskVerdict (kA), L"the disk after it fails again in the same places");
    }


    TEST_METHOD (SecondDiskFailsTheSameWay_TheDriveIsLikelyBad)
    {
        Fixture        runs;
        std::string    first     = runs.Add (kV, kA, GetWander(), FailureCause::Drive);
        std::string    second    = runs.Add (kV, kB, GetOther(),  FailureCause::Drive);
        DiskDiagnosis  diagnosis = runs.Compare();



        AssertVerdict (DiskVerdict::LikelyBad, diagnosis.GetDriveVerdict (kV), L"the drive");
        AssertVerdict (DiskVerdict::None, diagnosis.GetDiskVerdict (kA), L"the first disk");
        AssertVerdict (DiskVerdict::None, diagnosis.GetDiskVerdict (kB), L"the second disk");
        AssertRequest (DiskRequestKind::OneInOtherDrive, { kB, kA }, diagnosis.GetDriveVerdict (kV));
        Assert::IsTrue (diagnosis.GetDriveVerdict (kV).runIds == std::vector<std::string> { first, second }, L"the runs behind it");
        Assert::AreEqual (std::string (kB), diagnosis.GetRequestedDisk (kW), L"the disk of the next run in the other drive");
        Assert::IsTrue (diagnosis.GetRequestedDisk (kV).empty(), L"no disk for this drive");
    }


    TEST_METHOD (SameTracksOnTwoDisks_IsTheSameWay)
    {
        Fixture  runs;



        runs.Add (kV, kA, { { 33, 1 }, { 34, 2 } });
        runs.Add (kV, kB, { { 33, 9 }, { 34, 14 } });

        AssertVerdict (DiskVerdict::LikelyBad, runs.Compare().GetDriveVerdict (kV), L"the drive");
    }


    TEST_METHOD (LikelyBadDrive_OneDiskPassesInAnotherDrive_IsBad)
    {
        Fixture        runs;
        std::string    first     = runs.Add (kV, kA, GetWander(), FailureCause::Drive);
        std::string    second    = runs.Add (kV, kB, GetOther(),  FailureCause::Drive);
        std::string    elsewhere = runs.Add (kW, kB);
        DiskDiagnosis  diagnosis = runs.Compare();



        AssertVerdict (DiskVerdict::Bad,  diagnosis.GetDriveVerdict (kV), L"the drive");
        AssertVerdict (DiskVerdict::None, diagnosis.GetDriveVerdict (kW), L"the other drive");
        AssertVerdict (DiskVerdict::None, diagnosis.GetDiskVerdict (kA),  L"a disk that failed in it");
        Assert::IsTrue (diagnosis.GetDriveVerdict (kV).runIds == std::vector<std::string> { first, second, elsewhere }, L"the runs behind it");
    }


    //  A pass in the other drive before the failures isn't the confirming
    //  run.
    TEST_METHOD (LikelyBadDrive_WithAnEarlierPassInAnotherDrive_IsNotConfirmed)
    {
        Fixture  runs;



        runs.Add (kW, kA);
        runs.Add (kV, kA, GetWander(), FailureCause::Drive);
        runs.Add (kV, kB, GetOther(),  FailureCause::Drive);

        AssertVerdict (DiskVerdict::LikelyBad, runs.Compare().GetDriveVerdict (kV), L"the drive");
    }


    TEST_METHOD (LikelyBadDrive_BothDisksFailInAnotherDrive_IsUndetermined)
    {
        Fixture  runs;



        runs.Add (kV, kA, GetWander(), FailureCause::Drive);
        runs.Add (kV, kB, GetOther(),  FailureCause::Drive);
        runs.Add (kW, kA, GetWander(), FailureCause::Drive);
        runs.Add (kW, kB, GetSpot(),   FailureCause::BadSpot);

        AssertVerdict (DiskVerdict::Undetermined, runs.Compare().GetDriveVerdict (kV), L"the drive");
    }


    TEST_METHOD (SecondDiskFailsDifferently_IsUndetermined_UntilBothRunInAnotherDrive)
    {
        Fixture        runs;
        DiskDiagnosis  diagnosis;



        runs.Add (kV, kA, GetSpot(),  FailureCause::BadSpot);
        runs.Add (kV, kB, GetOther(), FailureCause::Drive);

        diagnosis = runs.Compare();

        AssertVerdict (DiskVerdict::Undetermined, diagnosis.GetDriveVerdict (kV), L"the drive");
        AssertVerdict (DiskVerdict::Undetermined, diagnosis.GetDiskVerdict (kA), L"the first disk");
        AssertVerdict (DiskVerdict::Undetermined, diagnosis.GetDiskVerdict (kB), L"the second disk");
        AssertRequest (DiskRequestKind::AllInOtherDrive, { kB, kA }, diagnosis.GetDriveVerdict (kV));

        runs.Add (kW, kB);

        diagnosis = runs.Compare();

        AssertVerdict (DiskVerdict::Undetermined, diagnosis.GetDriveVerdict (kV), L"the drive after one of them");
        AssertRequest (DiskRequestKind::AllInOtherDrive, { kA }, diagnosis.GetDriveVerdict (kV));

        runs.Add (kW, kA, GetSpotTurned(), FailureCause::BadSpot);

        diagnosis = runs.Compare();

        AssertVerdict (DiskVerdict::Bad,  diagnosis.GetDiskVerdict (kA),  L"the disk that fails in both drives");
        AssertVerdict (DiskVerdict::Bad,  diagnosis.GetDriveVerdict (kV), L"the drive that failed a disk that passes in another");
        AssertVerdict (DiskVerdict::None, diagnosis.GetDiskVerdict (kB),  L"the disk that passes in the other drive");
        AssertVerdict (DiskVerdict::None, diagnosis.GetDriveVerdict (kW), L"the other drive");
    }


    TEST_METHOD (DisksThatFailDifferently_AndFailInAnotherDrive_AreBothBad)
    {
        Fixture        runs;
        DiskDiagnosis  diagnosis;



        runs.Add (kV, kA, GetSpot(),  FailureCause::BadSpot);
        runs.Add (kV, kB, GetOther(), FailureCause::BadSpot);
        runs.Add (kW, kA, GetSpot(),  FailureCause::BadSpot);
        runs.Add (kW, kB, GetOther(), FailureCause::BadSpot);

        diagnosis = runs.Compare();

        AssertVerdict (DiskVerdict::Bad,  diagnosis.GetDiskVerdict (kA),  L"the first disk");
        AssertVerdict (DiskVerdict::Bad,  diagnosis.GetDiskVerdict (kB),  L"the second disk");
        AssertVerdict (DiskVerdict::None, diagnosis.GetDriveVerdict (kV), L"the drive");
        AssertVerdict (DiskVerdict::None, diagnosis.GetDriveVerdict (kW), L"the other drive");
    }


    //  A disk that passes between two that fail the same way is evidence for
    //  the drive, so the drive isn't likely bad.
    TEST_METHOD (PassBetweenTwoSameFailures_IsUndetermined)
    {
        Fixture        runs;
        DiskDiagnosis  diagnosis;



        runs.Add (kV, kA, GetWander(), FailureCause::Drive);
        runs.Add (kV, kC);
        runs.Add (kV, kB, GetOther(), FailureCause::Drive);

        diagnosis = runs.Compare();

        AssertVerdict (DiskVerdict::Undetermined, diagnosis.GetDriveVerdict (kV), L"the drive");
        AssertVerdict (DiskVerdict::Undetermined, diagnosis.GetDiskVerdict (kA), L"the first disk");
    }


    TEST_METHOD (BadDisk_StaysBad_AndDoesntCountAgainstTheDrive)
    {
        Fixture        runs;
        DiskDiagnosis  diagnosis;



        runs.Add (kV, kA, GetSpot());
        runs.Add (kV, kB);
        runs.Add (kV, kA, GetSpot());
        runs.Add (kV, kA);
        runs.Add (kV, kC, GetSpot());

        diagnosis = runs.Compare();

        AssertVerdict (DiskVerdict::Bad, diagnosis.GetDiskVerdict (kA), L"the disk after a pass");
        AssertVerdict (DiskVerdict::Undetermined, diagnosis.GetDriveVerdict (kV), L"the drive after another disk fails like it");
        AssertRequest (DiskRequestKind::SecondDisk, {}, diagnosis.GetDriveVerdict (kV));
    }


    //  Three disks fail in one drive at scattered places and pass in another.
    TEST_METHOD (DisksThatFailInOneDriveOnly_TheDriveIsBad_AndNoOtherRunIsRequested)
    {
        Fixture  runs;



        runs.Add (kV, kA, GetWander());
        runs.Add (kV, kB, GetOther());
        runs.Add (kV, kC, GetSpot());

        Assert::AreEqual<size_t> (0, runs.Compare().CountPassedElsewhere (kV));

        runs.Add (kW, kC);
        runs.Add (kW, kA);
        runs.Add (kW, kB);

        AssertVerdict (DiskVerdict::Bad, runs.Compare().GetDriveVerdict (kV), L"the drive");
        AssertRequest (DiskRequestKind::Repair, {}, runs.Compare().GetDriveVerdict (kV));
        AssertVerdict (DiskVerdict::None, runs.Compare().GetDriveVerdict (kW), L"the other drive");
        Assert::AreEqual<size_t> (3, runs.Compare().CountPassedElsewhere (kV));
        Assert::AreEqual<size_t> (0, runs.Compare().CountPassedElsewhere (kW));

        for (const char * diskId : { kA, kB, kC })
        {
            AssertVerdict (DiskVerdict::None, runs.Compare().GetDiskVerdict (diskId), L"the disk");
        }
    }



    TEST_METHOD (BadDrive_StaysBad_UntilTwoDisksPass)
    {
        Fixture  runs;



        runs.Add (kV, kA, GetWander(), FailureCause::Drive);
        runs.Add (kV, kB, GetOther(),  FailureCause::Drive);
        runs.Add (kW, kB);
        runs.Add (kV, kC);

        AssertVerdict (DiskVerdict::Bad, runs.Compare().GetDriveVerdict (kV), L"the drive after one disk passes");
        AssertRequest (DiskRequestKind::Repair, { kC }, runs.Compare().GetDriveVerdict (kV));

        runs.Add (kV, kC);

        AssertVerdict (DiskVerdict::Bad, runs.Compare().GetDriveVerdict (kV), L"the drive after that disk passes again");

        runs.Add (kV, kD);

        Assert::IsTrue ((Byte) runs.Compare().GetDriveVerdict (kV).verdict < (Byte) DiskVerdict::LikelyBad, L"the drive after two disks pass");
    }


    TEST_METHOD (OtherTests_DontChangeAVerdict)
    {
        Fixture           runs;
        DiagnosticRun     speed;
        DiagnosticReport  report;
        DiskDiagnosis     diagnosis;



        runs.Add (kV, kA, GetSpot());

        report.testId = DriveSpeedTest::kTestId;
        report.status = DiagnosticStatus::Complete;

        speed.id        = "speed";
        speed.timestamp = "2026-12-12T23:00:00Z";
        speed.diskId    = kB;
        speed.reports.push_back (report);

        runs.runs[kV].push_back (speed);

        diagnosis = runs.Compare();

        AssertVerdict (DiskVerdict::Undetermined, diagnosis.GetDiskVerdict (kA), L"the disk");
        AssertRequest (DiskRequestKind::SecondDisk, {}, diagnosis.GetDiskVerdict (kA));
        Assert::IsTrue (diagnosis.GetDisksOf (kV) == std::vector<std::string> { kA }, L"the disks compared");
    }


    TEST_METHOD (CanceledRuns_AndRunsWithNoDisk_DontCount)
    {
        Fixture  runs;



        runs.Add (kV, kA, GetSpot());
        runs.Add (kV, kB);
        runs.Add (kV, "");

        runs.runs[kV][1].reports[0].status = DiagnosticStatus::Canceled;

        AssertVerdict (DiskVerdict::Undetermined, runs.Compare().GetDiskVerdict (kA), L"the disk");
    }


    TEST_METHOD (SameDiskPassesNext_IsCleared)
    {
        Fixture        runs;
        std::string    failed    = runs.Add (kV, kA, GetSpot());
        std::string    passed    = runs.Add (kV, kA);
        std::string    later     = runs.Add (kV, kA);
        DiskDiagnosis  diagnosis = runs.Compare();



        Assert::IsTrue  (diagnosis.IsCleared (passed), L"the run that passed next");
        Assert::IsFalse (diagnosis.IsCleared (failed), L"the run that failed");
        Assert::IsFalse (diagnosis.IsCleared (later),  L"a run after a pass");
        AssertVerdict (DiskVerdict::None, diagnosis.GetDiskVerdict (kA), L"the disk");
    }


    TEST_METHOD (SamePlaces_AreAtTheSameAnglesToEachOther)
    {
        std::vector<Word>  spots  ((size_t) TrackVerifyTest::kTrackCount, 0);
        std::vector<Word>  turned ((size_t) TrackVerifyTest::kTrackCount, 0);
        std::vector<Word>  apart  ((size_t) TrackVerifyTest::kTrackCount, 0);



        spots[17]  = (1 << 2)  | (1 << 7);
        turned[17] = (1 << 14) | (1 << 3);
        apart[17]  = (1 << 2)  | (1 << 10);

        Assert::IsTrue  (DiskDiagnosis::IsSamePlaces (spots, turned), L"five sectors apart after another start");
        Assert::IsFalse (DiskDiagnosis::IsSamePlaces (spots, apart),  L"eight sectors apart");
    }
};
