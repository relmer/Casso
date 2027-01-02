#include "Pch.h"

#include "DriveTestRunRig.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedMachineTests
//
//  The speed test in an emulated //c over the link: each fixture's speed, Stop
//  at each point, a dropped line, and a //e with a Super Serial Card and a Disk
//  II card, or none.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveSpeedMachineTests), public DriveTestRunRig
{
public:

    static constexpr double  kFormatToleranceRpm = 0.15;
    static constexpr double  kCyclesPerBit       = 4.0;



    TEST_METHOD (Speed_ReadsEachFixturesRpm_AndStopsTheMotor)
    {
        ProgramRig  rig (std::vector<Byte> {});



        AssertSpeed (rig, kSlowFixture,   kSlowRpm);
        AssertSpeed (rig, kNormalFixture, kNormalRpm);
    }


    //  A format doesn't change a drive's speed. A half-sector format ends in the
    //  gap before sector 0, so that gap has sync bytes on both sides of the
    //  place where the write ended. A track of a sector image isn't a whole
    //  number of sync bytes longer than the write, so the two sides don't line
    //  up.
    static void  AssertSpeedAfterFormats (int passes, std::initializer_list<Byte> patterns)
    {
        ProgramRig         rig (std::vector<Byte> {});
        std::vector<Byte>  sectors (NibbleFormat::kImageByteSize);
        std::vector<Byte>  request;
        double             expected = 0.0;



        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (ProgramRig::kSlot, 0, "", DiskFormat::Dsk, sectors));

        expected = DriveSpeedTest::kMsPerMinute * CassoLinkHost::kCpuCyclesPerMs / ((double) rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->GetTrackBitCount (0) * kCyclesPerBit);

        for (Byte pattern : patterns)
        {
            std::wstring  label = std::format (L"pattern {}, {} passes", pattern, passes);
            SpeedResult   speed;



            for (int pass = 1; pass <= passes; pass++)
            {
                VerifyRun  verify;



                TrackVerifyTest::BuildRequest (1, 0, 0, pass, pattern, TrackVerifyTest::GetPassFlags (pass, passes), MakeTestId (8), request);
                RunVerifyRequest (rig, request, pass > 1, verify);
                AssertEveryTrackPasses (verify, 0, 0);
            }

            RunSpeedOnDisk (rig, "after a format", speed);

            for (double rpm : speed.rpms)
            {
                Assert::AreEqual (expected, rpm, kFormatToleranceRpm, label.c_str());
            }
        }
    }


    TEST_METHOD (Speed_AfterAFormat_IsTheDrives)
    {
        AssertSpeedAfterFormats (1, { kPatternIdentity, kPatternDense });
    }


    TEST_METHOD (Speed_AfterAHalfSectorFormat_IsTheDrives)
    {
        AssertSpeedAfterFormats (2, { kPatternDense, kPatternAlternating });
    }


    static void  AssertStopsFrom (uint64_t first, uint64_t end)
    {
        ProgramRig  rig (std::vector<Byte> {});



        MountFixture (rig, kNormalFixture);

        for (uint64_t stopStep = first; stopStep < end; stopStep += kStopStride)
        {
            AssertStopAt (rig, 1, stopStep);
        }
    }


    TEST_METHOD (Speed_Apple2c_StopAtFrames150To168_MotorOff_AndDiskReads)
    {
        AssertStopsFrom (150, 168);
    }


    TEST_METHOD (Speed_Apple2c_StopAtFrames168To186_MotorOff_AndDiskReads)
    {
        AssertStopsFrom (168, 186);
    }


    TEST_METHOD (Speed_Apple2c_StopAtFrames186To204_MotorOff_AndDiskReads)
    {
        AssertStopsFrom (186, 204);
    }


    TEST_METHOD (Speed_Apple2c_StopAtFrames204To219_MotorOff_AndDiskReads)
    {
        AssertStopsFrom (204, 219);
    }


    TEST_METHOD (Speed_Apple2c_StopAtFrames219To234_MotorOff_AndDiskReads)
    {
        AssertStopsFrom (219, 234);
    }


    TEST_METHOD (Speed_Apple2c_StopAtFrames234To246_MotorOff_AndDiskReads)
    {
        AssertStopsFrom (234, 246);
    }


    TEST_METHOD (Speed_Apple2c_StopAtFrames246To258_MotorOff_AndDiskReads)
    {
        AssertStopsFrom (246, 258);
    }


    TEST_METHOD (Speed_Apple2c_StopAtFrames258To270_MotorOff_AndDiskReads)
    {
        AssertStopsFrom (258, 270);
    }


    TEST_METHOD (Speed_Apple2c_StopAtFrames270To280_MotorOff_AndDiskReads)
    {
        AssertStopsFrom (270, 280);
    }


    TEST_METHOD (Speed_Apple2c_StopOnAnEmptyDrive_MotorOff_AndDiskReads)
    {
        ProgramRig  rig (std::vector<Byte> {});



        MountFixture (rig, kNormalFixture);

        AssertStopAt (rig, 2, 2);
        AssertStopAt (rig, 2, 10);
    }


    //  The speed test stops once 2 readings go with no keepalive, about 2
    //  seconds after the last keepalive, which arrives after the drop. The
    //  motor goes off after the drive's 1-second motor-off delay.
    TEST_METHOD (Speed_LineDrops_MotorOffWithinSeconds)
    {
        ProgramRig         rig (std::vector<Byte> {});
        const Byte         request[] = { 1 };
        uint64_t           spent     = 0;
        double             spentMs   = 0.0;
        std::vector<Byte>  area;



        MountFixture (rig, kNormalFixture);
        RunAndDrop (rig, CassoLinkCodec::kDriveTestSpeed, request, kDropAfterReadings);

        spent   = RunUntilMotorOff (rig, kFinishCycles);
        spentMs = (double) spent / CassoLinkHost::kCpuCyclesPerMs;

        Logger::WriteMessage (std::format ("the motor was off {:.0f} ms after the drop\n", spentMs).c_str());
        Assert::IsFalse (rig.machine.GetRefs().diskController->GetLines().IsMotorOn(), L"the motor is off");
        Assert::IsTrue (spentMs <= kMotorOffMs, std::format (L"the motor was off {:.0f} ms after the drop", spentMs).c_str());

        rig.Reconnect();
        AssertSucceeded (rig.host->PromptReady());
        ReadResultsArea (rig, area);
        Assert::AreEqual<int> (DriveSpeedTest::kTestId, area[0], L"the area is the speed test's");
    }


    TEST_METHOD (DiskRead_Works_AfterEachWayATestEnds)
    {
        ProgramRig         rig (std::vector<Byte> {});
        SpeedResult        speed;
        VerifyRun          protectedRun;
        std::vector<Byte>  area;
        const Byte         scanRequest[] = { 1, 0, 3 };



        MountFixture (rig, kNormalFixture);

        //  Canceled.
        RunSpeed (rig, kNormalFixture, speed);
        AssertDiskReads (rig);

        //  Complete.
        RunToEnd (rig, CassoLinkCodec::kDriveTestScan, scanRequest, area);
        AssertDiskReads (rig);

        //  Failed: a write-protected disk.
        rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->SetWriteProtected (true);
        RunVerify (rig, 0, 0, kPatternIdentity, protectedRun);
        Assert::AreEqual<int> (CassoLinkHost::kErrorWriteProtected, protectedRun.status.error, L"the verify fails");
        AssertDiskReads (rig);
    }


    TEST_METHOD (Apple2e_DiskIICard_RunsEachTest)
    {
        ProgramRig  rig ("Apple2e", [] (MachineConfig & config) { ConfigureIIe (config, true); }, kSerialSlot);



        RunEachTest (rig);
    }


    TEST_METHOD (Apple2c_Iwm_RunsEachTest)
    {
        ProgramRig  rig (std::vector<Byte> {});



        RunEachTest (rig);
    }


    TEST_METHOD (Apple2e_NoController_EndsWithStatus5)
    {
        ProgramRig         rig ("Apple2e", [] (MachineConfig & config) { ConfigureIIe (config, false); }, kSerialSlot);
        CassoLinkStatus    status;
        std::vector<Byte>  area;
        const Byte         request[] = { 1 };



        rig.stream->CloseAfter (rig.stream->GetCycles() + kMostCycles);

        AssertSucceeded (rig.host->RunDriveTest (CassoLinkCodec::kDriveTestSpeed, request, nullptr, status));
        Assert::AreEqual<int> (CassoLinkHost::kErrorDrive, status.error, L"the Status is no drive");

        ReadResultsArea (rig, area);
        Assert::AreEqual<int> (kStatusNoDrive, area[kStatusOffset], L"the results area's status is 5");
    }
};
