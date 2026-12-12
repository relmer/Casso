#include "Pch.h"

#include "EhmTestHelper.h"
#include "FixtureProvider.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/ProgramRig.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveTestScenarioTests
//
//  The drive test module run in an emulated //c over the link, through the
//  real host, against the WOZ fixtures in UnitTest/Fixtures/CassoLink/
//  DriveTest. A WOZ track's bit count sets the revolution time at 4 cycles
//  a bit, so the 52,243-bit disk turns at 293.0 RPM and the 51,024-bit disk
//  at 300.0 RPM.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkDriveTestScenarioTests)
{
public:
    static constexpr const char *  kSlowFixture   = "CassoLink/DriveTest/dos33-52243.woz";
    static constexpr const char *  kNormalFixture = "CassoLink/DriveTest/dos33-51024.woz";

    static constexpr double    kSlowRpm          = 293.0;
    static constexpr double    kNormalRpm        = 300.0;
    static constexpr double    kToleranceRpm     = 0.5;
    static constexpr size_t    kReadingsToTake   = 3;
    static constexpr double    kFirstReadingMs   = 3000.0;
    static constexpr uint64_t  kSpinDownCycles   = 1'500'000;   // longer than the drive's 1-second motor-off delay
    static constexpr uint64_t  kMostCycles       = 30'000'000;  // about 30 seconds of the //c's time


    struct SpeedResult
    {
        std::vector<double>  rpms;
        double               firstReadingMs = 0.0;
        CassoLinkStatus      status;
    };


    //  Mounts the fixture in drive 1, loads the module, then runs the speed
    //  test until kReadingsToTake readings arrive and cancels it. The time
    //  to the first reading is counted in the machine's cycles from the
    //  request, with the module already loaded.
    static void  RunSpeed (ProgramRig & rig, const char * fixture, SpeedResult & outResult)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  woz;
        std::vector<Byte>  module;
        const Byte         request[] = { 1 };
        uint64_t           start     = 0;
        HRESULT            hr        = S_OK;
        double             rpm       = 0.0;



        AssertSucceeded (fixtures.OpenFixture (fixture, woz));

        //  The drive lag reads every disk about 0.2% slow, 0.6 RPM, which
        //  the fixtures' speeds don't include.
        rig.machine.GetRefs().diskController->SetDriveLag (false);

        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (ProgramRig::kSlot, 0, "", DiskFormat::Woz, woz));

        AssertSucceeded (rig.host->BuildDriveTestModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));

        rig.stream->CloseAfter (rig.stream->GetCycles() + kMostCycles);
        start = rig.stream->GetCycles();

        hr = rig.host->RunDriveTest (CassoLinkCodec::kDriveTestSpeed, request, [&] (const CassoLinkPacket & packet)
        {
            if (packet.command != CassoLinkCodec::kDriveTestSpeedReading)
            {
                return;
            }

            AssertSucceeded (DriveSpeedTest::DecodeReading (packet.payload, rpm));

            if (outResult.rpms.empty())
            {
                outResult.firstReadingMs = (double) (rig.stream->GetCycles() - start) / CassoLinkHost::kCpuCyclesPerMs;
            }

            outResult.rpms.push_back (rpm);

            if (outResult.rpms.size() == kReadingsToTake)
            {
                AssertSucceeded (rig.host->Cancel());
            }
        }, outResult.status);

        Logger::WriteMessage (std::format ("{}: hr {:08X}, {} readings, first after {:.0f} ms, status error {}\n", fixture, (uint32_t) hr, outResult.rpms.size(), outResult.firstReadingMs, outResult.status.error).c_str());

        for (double each : outResult.rpms)
        {
            Logger::WriteMessage (std::format ("    {:.3f} RPM\n", each).c_str());
        }

        Assert::IsTrue (SUCCEEDED (hr) || hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED), L"the test ends with a Status");
        Assert::IsTrue (outResult.rpms.size() >= kReadingsToTake, L"the readings arrive");
    }


    static void  AssertSpeed (ProgramRig & rig, const char * fixture, double expectedRpm)
    {
        SpeedResult  result;



        RunSpeed (rig, fixture, result);

        Assert::IsTrue (result.firstReadingMs <= kFirstReadingMs, L"the first reading arrives within 3 seconds");

        for (double rpm : result.rpms)
        {
            Assert::AreEqual (expectedRpm, rpm, kToleranceRpm, L"each reading is within 0.5 RPM");
        }

        rig.machine.RunCycles (kSpinDownCycles);
        Assert::IsFalse (rig.machine.GetRefs().diskController->IsMotorOn(), L"the motor is off after Stop");
    }


    TEST_METHOD (Speed_ReadsEachFixturesRpm_AndStopsTheMotor)
    {
        ProgramRig  rig (std::vector<Byte> {});



        AssertSpeed (rig, kSlowFixture,   kSlowRpm);
        AssertSpeed (rig, kNormalFixture, kNormalRpm);
    }
};
