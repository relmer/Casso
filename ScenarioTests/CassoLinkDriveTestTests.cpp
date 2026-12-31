#include "Pch.h"

#include "CassoLink/Diagnostics/DriveTestRunRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveTestScenarioTests
//
//  The format and verify runs over all 35 tracks: one pass in under three
//  minutes of the //c's time, and two passes followed by a final pass that
//  writes a ProDOS volume. A whole disk takes longer than a machine test may.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkDriveTestScenarioTests), public DriveTestRunRig
{
public:

    TEST_METHOD (Verify_CleanDisk_PassesEveryTrack_InUnderThreeMinutes)
    {
        ProgramRig  rig (std::vector<Byte> {});
        VerifyRun   run;



        MountFixture (rig, kNormalFixture);
        RunVerify (rig, 0, kLastTrack, kPatternIdentity, run);

        AssertEveryTrackPasses (run, 0, kLastTrack);
        Assert::IsTrue (run.elapsedMs < kPassLimitMs, std::format (L"one pass took {:.0f} ms", run.elapsedMs).c_str());

        rig.machine.GetRunner().RunCycles (kSpinDownCycles);
        Assert::IsFalse (rig.machine.GetRefs().diskController->GetLines().IsMotorOn(), L"the motor is off at the end");
    }


    //  A full run of two passes with the neighbor check, the second at the
    //  midpoint, then a final pass that writes an empty ProDOS
    //  volume, which ProDosVolume opens with the name and no files. The
    //  emulated time of the two pattern passes is logged.
    TEST_METHOD (Verify_TwoPassesAndLeaveProDos_OpensAsAnEmptyVolume)
    {
        ProgramRig         rig (std::vector<Byte> {});
        DiskId             id      = MakeTestId (6);
        DiskId             read;
        VerifyRun          first;
        VerifyRun          second;
        VerifyRun          leave;
        std::vector<Byte>  request;
        std::vector<Byte>  image;
        std::vector<Byte>  sectors;
        VolumeListing      listing;



        MountFixture (rig, kNormalFixture);

        TrackVerifyTest::BuildRequest (1, 0, kLastTrack, 1, kPatternRandom | kNeighborCheck, TrackVerifyTest::GetPassFlags (1, 2), id, request);
        RunVerifyRequest (rig, request, false, first);
        AssertEveryTrackPasses (first, 0, kLastTrack);

        TrackVerifyTest::BuildRequest (1, 0, kLastTrack, 2, kPatternRandom | kNeighborCheck, TrackVerifyTest::GetPassFlags (2, 2), id, request);
        RunVerifyRequest (rig, request, true, second);
        AssertEveryTrackPasses (second, 0, kLastTrack);

        Logger::WriteMessage (std::format ("two passes with the neighbor check: {:.0f} ms and {:.0f} ms, {:.0f} ms in all\n",
                                           first.elapsedMs, second.elapsedMs, first.elapsedMs + second.elapsedMs).c_str());

        AssertSucceeded (TrackVerifyTest::BuildEmptyVolume (VerifyLeaveFormat::ProDos, "SCRATCH", 0, id, image));
        RunLeavePass (rig, 3, id, image, leave);
        AssertEveryTrackPasses (leave, 0, kLastTrack);

        Logger::WriteMessage (std::format ("leaving the disk formatted: {:.0f} ms\n", leave.elapsedMs).c_str());

        ReadVolume (rig, sectors, read);
        Assert::IsTrue (read == id, L"the run's ID");

        AssertSucceeded (ProDosVolume (sectors).Enumerate (listing));
        Assert::AreEqual (std::string ("SCRATCH"), listing.volumeName);
        Assert::IsTrue (listing.entries.empty(), L"no files");
        Assert::IsTrue (listing.damage.empty(), L"a clean read");
    }
};
