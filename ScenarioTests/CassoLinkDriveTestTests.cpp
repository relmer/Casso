#include "Pch.h"

#include "EhmTestHelper.h"
#include "FixtureProvider.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/ProgramRig.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"
#include "Devices/Disk/DiskFieldFormat.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/Inspector/FieldLocator.h"
#include "Devices/Disk/Inspector/LatchFramer.h"
#include "Devices/Disk/Inspector/TrackCopy.h"
#include "Machines/Apple2/Common/WozLoader.h"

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


    static constexpr const char *  kFaultFixture     = "CassoLink/DriveTest/dos33-faults.woz";
    static constexpr Byte          kPatternIdentity  = 0;
    static constexpr Byte          kPatternDense     = 1;
    static constexpr Byte          kPatternSparse    = 2;
    static constexpr Byte          kPatternRandom    = 3;
    static constexpr Byte          kNeighborCheck    = 0x80;
    static constexpr Byte          kReadOnly         = 0x40;
    static constexpr int           kLastTrack        = 34;
    static constexpr uint64_t      kVerifyCycles     = 400'000'000;   // about 6.5 minutes of the //c's time
    static constexpr double        kPassLimitMs      = 180'000.0;
    static constexpr int           kPatternTrack     = 17;


    struct VerifyRun
    {
        std::map<int, std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack>>  tracks;
        double                                                                     elapsedMs = 0.0;
        CassoLinkStatus                                                            status;
    };


    //  Mounts the fixture in drive 1 and runs CMDDTVERIFY over the tracks
    //  with the pattern byte, collecting each CMDDTTRACK.
    static void  MountFixture (ProgramRig & rig, const char * fixture)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  woz;



        AssertSucceeded (fixtures.OpenFixture (fixture, woz));
        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (ProgramRig::kSlot, 0, "", DiskFormat::Woz, woz));
    }


    static void  RunVerify (ProgramRig & rig, int first, int last, Byte pattern, VerifyRun & outRun)
    {
        const Byte  request[] = { 1, (Byte) first, (Byte) last, 1, pattern };
        uint64_t    start     = 0;
        HRESULT     hr        = S_OK;



        rig.stream->CloseAfter (rig.stream->GetCycles() + kVerifyCycles);
        start = rig.stream->GetCycles();

        hr = rig.host->RunDriveTest (CassoLinkCodec::kDriveTestVerify, request, [&] (const CassoLinkPacket & packet)
        {
            int                                                          track = 0;
            std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack>  results;



            Assert::AreEqual<int> (CassoLinkCodec::kDriveTestTrack, packet.command, L"each reply is a track's results");
            AssertSucceeded (TrackVerifyTest::DecodeTrack (packet.payload, track, results));

            outRun.tracks[track] = results;

            for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
            {
                if (results[(size_t) sector] != VerifyResult::Pass)
                {
                    Logger::WriteMessage (std::format ("    track {} sector {}: result {}\n", track, sector, (int) results[(size_t) sector]).c_str());
                }
            }
        }, outRun.status);

        outRun.elapsedMs = (double) (rig.stream->GetCycles() - start) / CassoLinkHost::kCpuCyclesPerMs;

        Logger::WriteMessage (std::format ("verify {}-{} pattern ${:02X}: hr {:08X}, {} tracks, {:.0f} ms, status error {}\n", first, last, pattern, (uint32_t) hr, outRun.tracks.size(), outRun.elapsedMs, outRun.status.error).c_str());

        AssertSucceeded (hr);
    }


    static void  AssertEveryTrackPasses (const VerifyRun & run, int first, int last)
    {
        Assert::AreEqual<size_t> ((size_t) (last - first + 1), run.tracks.size(), L"every track is reported");
        Assert::AreEqual<int> (0, run.status.error, L"the Status has no error");

        for (const auto & [track, results] : run.tracks)
        {
            for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
            {
                Assert::AreEqual<int> ((int) VerifyResult::Pass, (int) results[(size_t) sector], std::format (L"track {} sector {}", track, sector).c_str());
            }
        }
    }


    TEST_METHOD (Verify_CleanDisk_PassesEveryTrack_InUnderThreeMinutes)
    {
        ProgramRig  rig (std::vector<Byte> {});
        VerifyRun   run;



        MountFixture (rig, kNormalFixture);
        RunVerify (rig, 0, kLastTrack, kPatternIdentity, run);

        AssertEveryTrackPasses (run, 0, kLastTrack);
        Assert::IsTrue (run.elapsedMs < kPassLimitMs, std::format (L"one pass took {:.0f} ms", run.elapsedMs).c_str());

        rig.machine.RunCycles (kSpinDownCycles);
        Assert::IsFalse (rig.machine.GetRefs().diskController->IsMotorOn(), L"the motor is off at the end");
    }


    //  Read only, so the fixture's faults are read as they are, not
    //  overwritten by the format.
    TEST_METHOD (Verify_ReadOnly_OnTheFaultFixture_ReportsExactlyItsFaults)
    {
        ProgramRig         rig (std::vector<Byte> {});
        VerifyRun          run;
        std::vector<Byte>  before;
        std::vector<Byte>  after;
        int                failures = 0;



        MountFixture (rig, kFaultFixture);
        AssertSucceeded (WozLoader::Serialize (*rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0), before));

        RunVerify (rig, 0, kLastTrack, kReadOnly, run);

        Assert::AreEqual<size_t> ((size_t) kLastTrack + 1, run.tracks.size(), L"every track is reported");

        for (const auto & [track, results] : run.tracks)
        {
            for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
            {
                VerifyResult  fault = VerifyResult::Pass;



                if (track == 5 && sector == 3)
                {
                    fault = VerifyResult::Missing;
                }
                else if (track == 12 && sector == 7)
                {
                    fault = VerifyResult::BadAddressChecksum;
                }
                else if (track == 20 && sector == 11)
                {
                    fault = VerifyResult::BadDataChecksum;
                }

                failures += (results[(size_t) sector] != VerifyResult::Pass) ? 1 : 0;

                Assert::AreEqual<int> ((int) fault, (int) results[(size_t) sector], std::format (L"track {} sector {}", track, sector).c_str());
            }
        }

        Assert::AreEqual (3, failures, L"exactly the fixture's three faults");

        AssertSucceeded (WozLoader::Serialize (*rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0), after));
        Assert::IsTrue (before == after, L"a read-only run writes nothing");
    }


    TEST_METHOD (Verify_WriteProtectedDisk_EndsBeforeWriting)
    {
        ProgramRig         rig (std::vector<Byte> {});
        VerifyRun          run;
        std::vector<Byte>  before;
        std::vector<Byte>  after;
        DiskImage        * image = nullptr;



        MountFixture (rig, kNormalFixture);
        image = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);
        image->SetWriteProtected (true);
        AssertSucceeded (WozLoader::Serialize (*image, before));

        RunVerify (rig, 0, kLastTrack, kPatternIdentity, run);

        Assert::AreEqual<int> (CassoLinkHost::kErrorWriteProtected, run.status.error, L"the Status is write-protected");
        Assert::IsTrue (run.tracks.empty(), L"no track is tested");

        AssertSucceeded (WozLoader::Serialize (*image, after));
        Assert::IsTrue (before == after, L"nothing is written to the disk");
    }


    //  The data fields of kPatternTrack as written to the WOZ, in disk bytes.
    static void  ReadDataFields (ProgramRig & rig, std::vector<std::vector<Byte>> & outFields)
    {
        const DiskImage          * image = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);
        FramedTrack                framed;
        std::vector<LocatedField>  fields;



        outFields.assign (TrackVerifyTest::kSectorsPerTrack, {});

        LatchFramer::Frame   (*TrackCopy::MakeFromImage (*image, kPatternTrack), framed);
        FieldLocator::Locate (framed, FieldMarks::MakeStandard(), fields);

        for (const LocatedField & field : fields)
        {
            const LocatedField  * data = nullptr;



            if (field.role != FieldRole::Address || field.pairedField < 0 || field.sector >= TrackVerifyTest::kSectorsPerTrack)
            {
                continue;
            }

            data = &fields[(size_t) field.pairedField];

            for (int i = 0; i < DiskFieldFormat::kBodyLength62; i++)
            {
                outFields[field.sector].push_back (framed.nibbles[(size_t) (data->bodyNibble + i) % framed.nibbles.size()].value);
            }
        }
    }


    //  Each pattern writes kPatternTrack with the disk bytes of research
    //  R3a, and reads back: dense is $FF, sparse is $96, $9A, $B2 and $A6,
    //  random has most of the 64 disk bytes, and track identity begins
    //  with the track and the sector.
    TEST_METHOD (Verify_EachPattern_WritesItsDiskBytes_AndReadsBack)
    {
        ProgramRig                      rig (std::vector<Byte> {});
        std::vector<std::vector<Byte>>  fields;
        const std::set<Byte>            sparse = { 0x96, 0x9A, 0xB2, 0xA6 };



        MountFixture (rig, kNormalFixture);

        for (Byte pattern : { kPatternIdentity, kPatternDense, kPatternSparse, kPatternRandom })
        {
            VerifyRun  run;



            RunVerify (rig, kPatternTrack, kPatternTrack, pattern, run);
            AssertEveryTrackPasses (run, kPatternTrack, kPatternTrack);

            ReadDataFields (rig, fields);

            for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
            {
                const std::vector<Byte> &  field    = fields[(size_t) sector];
                std::set<Byte>             distinct (field.begin(), field.end());



                Assert::AreEqual<size_t> ((size_t) DiskFieldFormat::kBodyLength62, field.size(), std::format (L"pattern {} sector {}: its data field", pattern, sector).c_str());

                switch (pattern)
                {
                case kPatternDense:
                    Assert::IsTrue (std::all_of (field.begin(), field.end(), [] (Byte b) { return b == 0xFF; }), std::format (L"dense sector {}", sector).c_str());
                    break;

                case kPatternSparse:
                    Assert::IsTrue (std::all_of (field.begin(), field.end(), [&sparse] (Byte b) { return sparse.contains (b); }), std::format (L"sparse sector {}", sector).c_str());
                    break;

                case kPatternRandom:
                    Assert::IsTrue (distinct.size() >= 48, std::format (L"random sector {}: {} distinct bytes", sector, distinct.size()).c_str());
                    break;

                default:
                    Assert::AreEqual<int> (DiskFieldFormat::TranslateValue (DiskFieldKind::Sixteen, (Byte) kPatternTrack), field[0], std::format (L"identity sector {}: the track", sector).c_str());
                    Assert::AreEqual<int> (DiskFieldFormat::TranslateValue (DiskFieldKind::Sixteen, (Byte) sector),        field[1], std::format (L"identity sector {}: the sector", sector).c_str());
                    break;
                }
            }
        }
    }


    TEST_METHOD (Verify_NeighborCheck_PassesOnACleanDisk)
    {
        ProgramRig  rig (std::vector<Byte> {});
        VerifyRun   run;



        MountFixture (rig, kNormalFixture);
        RunVerify (rig, 0, 4, kPatternRandom | kNeighborCheck, run);

        AssertEveryTrackPasses (run, 0, 4);
    }
};
