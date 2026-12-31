#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "../ProgramRig.h"
#include "DiskRunFixtures.h"
#include "DriveTestRunRig.h"
#include "CassoExplorer/Model/DriveRunBuilder.h"
#include "CassoExplorer/Model/DriveSpeedFeed.h"
#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoExplorer/Model/DriveTestPrompt.h"
#include "CassoExplorer/Model/DriveTestRuns.h"
#include "CassoLink/Diagnostics/TestDiskId.h"
#include "Machines/Apple2/Common/DriveFaultModel.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosisMachineTests
//
//  The format and verify run by an emulated //c on a disk with a bad spot
//  and in a drive that misreads at random: the cause of the failures, and
//  the verdict with the runs of a second disk and another drive, which are
//  built in memory.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskDiagnosisMachineTests)
{
public:

    using Fixture = DiskRunFixtures;

    static constexpr const char  * kV             = Fixture::kDriveV;
    static constexpr const char  * kW             = Fixture::kDriveW;
    static constexpr const char  * kA             = Fixture::kDiskA;
    static constexpr const char  * kB             = Fixture::kDiskB;
    static constexpr int           kSpotTrack     = 1;
    static constexpr size_t        kEarlyInSector = 700;   // cells after an address field, in the sector's first half
    static constexpr size_t        kLateInSector  = 1'950;   // in the second half
    static constexpr size_t        kSpotBits      = 400;
    static constexpr int64_t       kSectorCells   = 3'200;
    static constexpr int           kFaultTrack    = 0;
    static constexpr double        kFaultRate     = 8.0e-5;
    static constexpr int           kOnePass       = 0;   // an index into kPassChoices
    static constexpr int           kTwoPasses     = 1;
    static constexpr int           kThreePasses   = 2;


    //  A //c with faults in its disk or its drive. Each run is added to the
    //  drive's saved runs. The faults start with the first reply of the test,
    //  after the disk check. A spot that the check read would make it retry a
    //  sector, which changes the angle the first format starts from.
    struct Rig
    {
        ProgramRig       rig;
        DriveTestPrompt  prompt;
        Fixture          saved;
        DiskId           formatId = DriveTestRunRig::MakeTestId (1);


        Rig() : rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0))
        {
            rig.machine.GetRefs().diskController->SetDriveLag (false);

            //  The disk is unformatted, and each run's disk is a new one.
            prompt.SetOnRequest ([this] () { AnswerPrompts(); });
        }


        void  AnswerPrompts()
        {
            DriveTestPrompt::Request  request;



            while (prompt.TryTakeRequest (request))
            {
                prompt.Answer (true);
            }
        }


        //  A format and verify of tracks `firstTrack` to `lastTrack`, with
        //  the drive's and the disk's faults. Returns the run's cause.
        FailureCause  Run (const char * driveId, const char * diskId, const DriveFaultModel & faults, int firstTrack, int lastTrack, int passIndex)
        {
            DriveTestRuns::VerifySpec  spec;
            DriveTestRuns::Ending      ending;
            DriveSpeedFeed             feed;
            DriveTestPageModel         model;
            TestDiskId                 disk;
            DiskCheckResult            check;
            std::vector<Byte>          noRequest;
            DiagnosticRun              run;
            VerifyFindings             findings;
            bool                       isFaulty = false;
            DriveTestRuns::ReportFn    onReply  = [&] (int)
            {
                if (!isFaulty)
                {
                    rig.machine.GetRefs().diskController->SetDriveFaults (0, faults);
                    isFaulty = true;
                }
            };



            //  A new ID is random, and a request with escaped bytes in its ID
            //  or its CRC takes longer to send. With some IDs, the format then
            //  starts a frame later, at another angle. Every run here has one
            //  ID.
            check.hasDiskId = true;
            check.diskId    = formatId;
            Assert::IsTrue (disk.Choose (check, CassoLinkCodec::kDriveTestCheck, noRequest, prompt, nullptr), L"the disk's ID is set");

            model.SetDriveMap     (1);
            model.SelectIndex     (0);
            model.SetSlot         ((Byte) ProgramRig::kSlot);
            model.SelectPassIndex (passIndex);
            model.StartVerify();

            spec.passes            = model.GetPasses();
            spec.firstTrack        = firstTrack;
            spec.lastTrack         = lastTrack;
            spec.isFirstPassDirect = true;

            AssertSucceeded (DriveTestRuns::RunVerifyPasses (*rig.host, spec, disk, prompt, feed, onReply, [] () { return false; }, ending));
            Assert::IsFalse (ending.isDone, L"every pass ends with no error");

            for (const VerifyTrack & track : feed.TakeTracks())
            {
                if (!track.isPhase)
                {
                    model.AddTrackResults (track.pass, track.track, track.results);
                }
            }

            model.Finish    (S_OK, ending.status);
            model.SetDiskId (diskId);

            //  The added run has the id and the time, and its reports are
            //  replaced by the machine's.
            saved.Add (driveId, diskId);

            AssertSucceeded (DriveRunBuilder::Build (model, DriveTestKind::Verify, saved.runs[driveId].back().timestamp, run));
            Assert::AreEqual (std::string (diskId), run.diskId, L"the run's disk");

            saved.runs[driveId].back().reports = run.reports;

            Assert::AreEqual<size_t> (1, run.reports.size(), L"the saved report");
            TrackVerifyTest::DecodeFindings (run.reports[0].results, findings);

            return findings.cause;
        }


        DiskVerdict  GetDisk  (const char * diskId)  const { return saved.Compare().GetDiskVerdict (diskId).verdict; }
        DiskVerdict  GetDrive (const char * driveId) const { return saved.Compare().GetDriveVerdict (driveId).verdict; }
    };


    static DriveFaultModel  MakeSpot (size_t startBit)
    {
        DriveFaultModel  faults;



        faults.AddBadSpot ({ kSpotTrack * 4, startBit, kSpotBits });
        return faults;
    }


    //  A cell `after` cells past the start of a sector that a machine's first
    //  format writes. Each new machine formats the track from the same angle,
    //  so the cell is in the same sector on the next one's first pass. The
    //  sector isn't sector 0: the long gap where the format starts is before
    //  it, and the second pass would write that gap over the spot.
    static size_t  FindSpotBit (size_t after)
    {
        Rig                          rig;
        DriveTestRunRig::FieldCells  address;
        DriveTestRunRig::FieldCells  data;
        int64_t                      start = -1;



        rig.Run (kV, kA, DriveFaultModel(), kSpotTrack, kSpotTrack, kOnePass);

        DriveTestRunRig::ReadFieldCells (rig.rig, kSpotTrack, address, data);

        for (size_t sector = 1; sector < address.size(); sector++)
        {
            int64_t  cell    = address[sector];
            bool     isInner = cell > kSectorCells && cell < (TrackVerifyTest::kSectorsPerTrack - 2) * kSectorCells;



            start = (start < 0 && isInner) ? cell : start;
        }

        Assert::IsTrue (start >= 0, L"a sector that isn't across the start of the track");

        return (size_t) start + after;
    }


    //  The second pass formats the track half a sector later, so the spot is
    //  under the sector before it.
    TEST_METHOD (BadSpot_FailsAtItsPlace_AndIsTheDisk)
    {
        Rig  rig;



        Assert::IsTrue (rig.Run (kV, kA, MakeSpot (FindSpotBit (kEarlyInSector)), kSpotTrack, kSpotTrack, kTwoPasses) == FailureCause::BadSpot, L"the run's cause");
        Assert::IsTrue (rig.GetDisk (kA) == DiskVerdict::Undetermined, L"after one disk");

        rig.saved.Add (kV, kB);

        Assert::IsTrue (rig.GetDisk (kA) == DiskVerdict::LikelyBad, L"after a second disk passes");
        Assert::IsTrue (rig.GetDrive (kV) == DiskVerdict::None, L"the drive");
    }


    //  A small spot in the second half of a sector is under the same sector
    //  number on both passes, so the run alone can't settle its cause. The
    //  second disk does.
    TEST_METHOD (BadSpot_UnderOneSectorNumber_IsTheDiskAfterASecondDisk)
    {
        Rig  rig;



        Assert::IsTrue (rig.Run (kV, kA, MakeSpot (FindSpotBit (kLateInSector)), kSpotTrack, kSpotTrack, kTwoPasses) == FailureCause::Undetermined, L"the run's cause");

        rig.saved.Add (kV, kB);

        Assert::IsTrue (rig.GetDisk (kA) == DiskVerdict::LikelyBad, L"after a second disk passes");
    }


    //  The second run formats the track from another angle, so the sector
    //  numbers can differ.
    TEST_METHOD (BadSpot_AfterAnotherFormat_IsInTheSamePlaces)
    {
        Rig     rig;
        size_t  spot = FindSpotBit (kEarlyInSector);



        rig.Run (kV, kA, MakeSpot (spot), kSpotTrack, kSpotTrack, kOnePass);
        rig.saved.Add (kV, kB);
        rig.Run (kV, kA, MakeSpot (spot), kSpotTrack, kSpotTrack, kOnePass);

        Assert::AreEqual<size_t> (2, rig.saved.Compare().GetFailures (kV, kA).size(), L"both runs fail");
        Assert::IsTrue (rig.GetDisk (kA) == DiskVerdict::Bad, L"the confirming run");
        Assert::IsTrue (rig.GetDrive (kV) == DiskVerdict::None, L"the drive");
    }


    TEST_METHOD (IntermittentReads_Wander_AndAreTheDrive)
    {
        Rig              rig;
        DriveFaultModel  faults;



        faults.SetReadFault (kFaultTrack * 4, (kFaultTrack + 1) * 4 + 2, kFaultRate);

        Assert::IsTrue (rig.Run (kV, kA, faults, kFaultTrack, kFaultTrack + 1, kThreePasses) == FailureCause::Drive, L"the run's cause");

        rig.saved.Add (kV, kB, { { 9, 2 } }, FailureCause::Drive);

        Assert::IsTrue (rig.GetDrive (kV) == DiskVerdict::LikelyBad, L"after a second disk fails the same way");
        Assert::IsTrue (rig.GetDisk (kA) == DiskVerdict::None, L"the disk");

        rig.saved.Add (kW, kA);

        Assert::IsTrue (rig.GetDrive (kV) == DiskVerdict::Bad, L"after the disk passes in another drive");
    }
};
