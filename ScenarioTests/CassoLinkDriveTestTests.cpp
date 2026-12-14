#include "Pch.h"

#include "EhmTestHelper.h"
#include "FixtureProvider.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/ProgramRig.h"
#include "CassoLink/SteppedByteStream.h"
#include "CassoLink/Diagnostics/DiskCheckGate.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/FakeDiskCheck.h"
#include "CassoLink/Diagnostics/QuarterTrackScan.h"
#include "CassoLink/Diagnostics/TrackCaptureTest.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"
#include "Core/MachineConfig.h"
#include "Devices/Disk/DiskFieldFormat.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/Inspector/FieldLocator.h"
#include "Devices/Disk/Inspector/LatchFramer.h"
#include "Devices/Disk/Inspector/TrackCopy.h"
#include "Machines/Apple2/Common/Denibblizer.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/VolumeTypes.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveTestScenarioTests
//
//  The drive test module run in an emulated //c over the link, through the
//  real host, against the WOZ fixtures in UnitTest/Fixtures/CassoLink/
//  DriveTest; and on a //e with a Super Serial Card and a Disk II card. The
//  line is also dropped partway through a test and the PC connects again. A WOZ track's bit count sets the revolution time at 4 cycles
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
    static constexpr size_t        kPatternOffset    = 4;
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


    //  Runs `command` with `request` as the drive test page does: a verify
    //  that writes goes through the disk check, with every confirmation
    //  answered yes, and a write-protected disk's outcome is its Status
    //  error. Any other test runs with no check.
    static HRESULT  RunTest (ProgramRig & rig, Byte command, std::span<const Byte> request, const std::function<void (const CassoLinkPacket &)> & reply, CassoLinkStatus & outStatus)
    {
        std::vector<std::string>  log;
        FakeDiskCheckPrompt       prompt (log);
        DiskCheckOutcome          outcome = DiskCheckOutcome::CheckFailed;
        HRESULT                   hr      = S_OK;



        if (command != CassoLinkCodec::kDriveTestVerify || (request[kPatternOffset] & kReadOnly) != 0)
        {
            return rig.host->RunDriveTest (command, request, reply, outStatus);
        }

        prompt.answer = true;

        hr = rig.host->RunCheckedDriveTest (request[0], command, request, prompt, false, reply, outStatus, outcome);

        if (SUCCEEDED (hr) && outcome == DiskCheckOutcome::WriteProtected)
        {
            outStatus.error = CassoLinkHost::kErrorWriteProtected;
        }

        return hr;
    }


    static void  RunVerify (ProgramRig & rig, int first, int last, Byte pattern, VerifyRun & outRun)
    {
        const Byte  request[] = { 1, (Byte) first, (Byte) last, 1, pattern };



        RunVerifyRequest (rig, request, false, outRun);
    }


    //  Runs CMDDTVERIFY with `request`: through the disk check as RunTest
    //  does, or straight to the Apple when isDirect is set, as a later pass
    //  of the page's run goes. The tracks and the time are added to outRun.
    static void  RunVerifyRequest (ProgramRig & rig, std::span<const Byte> request, bool isDirect, VerifyRun & outRun)
    {
        uint64_t  start = 0;
        HRESULT   hr    = S_OK;

        std::function<void (const CassoLinkPacket &)>  onReply;



        rig.stream->CloseAfter (rig.stream->GetCycles() + kVerifyCycles);
        start = rig.stream->GetCycles();

        onReply = [&] (const CassoLinkPacket & packet)
        {
            int                                                          track = 0;
            std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack>  results;



            if (packet.command == CassoLinkCodec::kDriveTestPhase)
            {
                return;
            }

            Assert::AreEqual<int> (CassoLinkCodec::kDriveTestTrack, packet.command, L"each reply is a track's results or a phase");
            AssertSucceeded (TrackVerifyTest::DecodeTrack (packet.payload, track, results));

            outRun.tracks[track] = results;

            for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
            {
                if (results[(size_t) sector] != VerifyResult::Pass)
                {
                    Logger::WriteMessage (std::format ("    track {} sector {}: result {}\n", track, sector, (int) results[(size_t) sector]).c_str());
                }
            }
        };

        hr = isDirect ? rig.host->RunDriveTest (CassoLinkCodec::kDriveTestVerify, request, onReply, outRun.status)
                      : RunTest (rig, CassoLinkCodec::kDriveTestVerify, request, onReply, outRun.status);

        outRun.elapsedMs = (double) (rig.stream->GetCycles() - start) / CassoLinkHost::kCpuCyclesPerMs;

        Logger::WriteMessage (std::format ("verify {}-{} pattern ${:02X}{}: hr {:08X}, {} tracks, {:.0f} ms, status error {}\n", request[1], request[2], request[kPatternOffset],
                                           isDirect ? " direct" : "", (uint32_t) hr, outRun.tracks.size(), outRun.elapsedMs, outRun.status.error).c_str());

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


    static constexpr int       kIdTrack         = 0;
    static constexpr int       kHalfSectorCells = 1527;   // 6,108 cycles at 4 cycles a bit
    static constexpr int       kHalfSectorSlack = 48;
    static constexpr int       kInPlaceSlack    = 16;
    static constexpr int       kDos33Volume     = 200;


    using FieldCells = std::array<int64_t, TrackVerifyTest::kSectorsPerTrack>;


    //  A request for kIdTrack's pass `pass` with `flags` and `diskId`.
    static std::vector<Byte>  MakeIdRequest (int pass, Byte flags, const DiskId & diskId, Byte pattern = kPatternRandom)
    {
        std::vector<Byte>  request;



        TrackVerifyTest::BuildRequest (1, kIdTrack, kIdTrack, pass, pattern, flags, diskId, request);

        return request;
    }


    static DiskId  MakeTestId (Byte seed)
    {
        DiskId  id;



        for (size_t at = 0; at < id.size(); at++)
        {
            id[at] = (Byte) (seed + at * 3 + 1);
        }

        return id;
    }


    //  The cell each sector's address field and data field start at on
    //  `track`, or -1 for a sector not found.
    static void  ReadFieldCells (ProgramRig & rig, int track, FieldCells & outAddress, FieldCells & outData)
    {
        const DiskImage          * image = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);
        FramedTrack                framed;
        std::vector<LocatedField>  fields;



        outAddress.fill (-1);
        outData.fill (-1);

        LatchFramer::Frame   (*TrackCopy::MakeFromImage (*image, track), framed);
        FieldLocator::Locate (framed, FieldMarks::MakeStandard(), fields);

        for (const LocatedField & field : fields)
        {
            if (field.role != FieldRole::Address || field.pairedField < 0 || field.sector >= TrackVerifyTest::kSectorsPerTrack)
            {
                continue;
            }

            outAddress[field.sector] = field.startCell;
            outData[field.sector]    = fields[(size_t) field.pairedField].startCell;
        }
    }


    //  The cells from `from` to `to` around a track of `cells` cells.
    static int64_t  GetCellsAfter (int64_t from, int64_t to, int64_t cells)
    {
        return ((to - from) % cells + cells) % cells;
    }


    static int64_t  GetCellDistance (int64_t a, int64_t b, int64_t cells)
    {
        return (std::min) (GetCellsAfter (a, b, cells), GetCellsAfter (b, a, cells));
    }


    //  Passes after the first rewrite each data field in place, so every
    //  address field stays at its bit offset and every data field within a
    //  few bits of it.
    TEST_METHOD (Verify_InPlacePasses_KeepEachSectorsBitOffset)
    {
        ProgramRig  rig (std::vector<Byte> {});
        DiskId      id    = MakeTestId (1);
        FieldCells  address1;
        FieldCells  data1;
        FieldCells  address;
        FieldCells  data;
        int64_t     cells = 0;



        MountFixture (rig, kNormalFixture);
        cells = (int64_t) rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->GetTrackBitCount (kIdTrack);

        for (int pass = 1; pass <= 3; pass++)
        {
            VerifyRun  run;



            RunVerifyRequest (rig, MakeIdRequest (pass, pass == 1 ? 0 : TrackVerifyTest::kFlagInPlace, id), pass > 1, run);
            AssertEveryTrackPasses (run, kIdTrack, kIdTrack);

            ReadFieldCells (rig, kIdTrack, address, data);

            if (pass == 1)
            {
                address1 = address;
                data1    = data;
                continue;
            }

            for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
            {
                Assert::IsTrue (address1[sector] >= 0 && data[sector] >= 0, std::format (L"pass {} sector {} is found", pass, sector).c_str());
                Assert::AreEqual (address1[sector], address[sector], std::format (L"pass {} sector {}: the address field", pass, sector).c_str());
                Assert::IsTrue (GetCellDistance (data1[sector], data[sector], cells) <= kInPlaceSlack,
                                std::format (L"pass {} sector {}: the data field moved {} cells", pass, sector, GetCellDistance (data1[sector], data[sector], cells)).c_str());
            }
        }
    }


    //  The midpoint pass formats the track again half a sector later, so
    //  every sector starts half a sector after the first pass's.
    TEST_METHOD (Verify_MidpointPass_MovesEachSectorHalfASector)
    {
        ProgramRig  rig (std::vector<Byte> {});
        DiskId      id    = MakeTestId (2);
        VerifyRun   first;
        VerifyRun   second;
        FieldCells  address1;
        FieldCells  address2;
        FieldCells  data;
        int64_t     cells = 0;
        int64_t     moved = 0;



        MountFixture (rig, kNormalFixture);
        cells = (int64_t) rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->GetTrackBitCount (kIdTrack);

        RunVerifyRequest (rig, MakeIdRequest (1, 0, id), false, first);
        AssertEveryTrackPasses (first, kIdTrack, kIdTrack);
        ReadFieldCells (rig, kIdTrack, address1, data);

        RunVerifyRequest (rig, MakeIdRequest (2, TrackVerifyTest::kFlagMidpoint, id), true, second);
        AssertEveryTrackPasses (second, kIdTrack, kIdTrack);
        ReadFieldCells (rig, kIdTrack, address2, data);

        for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
        {
            Assert::IsTrue (address1[sector] >= 0 && address2[sector] >= 0, std::format (L"sector {} is found", sector).c_str());

            moved = GetCellsAfter (address1[sector], address2[sector], cells);

            Assert::IsTrue (std::abs (moved - kHalfSectorCells) <= kHalfSectorSlack, std::format (L"sector {} moved {} cells", sector, moved).c_str());
        }
    }


    //  A later pass with a disk ID other than the one on the disk, or none,
    //  ends not checked with the Status write-protected and nothing written.
    //  The disk check that the page runs next lets the pass run.
    TEST_METHOD (Verify_LaterPass_WithAnotherOrNoDiskId_WritesNothing_UntilChecked)
    {
        ProgramRig         rig (std::vector<Byte> {});
        VerifyRun          first;
        VerifyRun          checked;
        std::vector<Byte>  before;
        std::vector<Byte>  after;
        std::vector<Byte>  noId  = MakeIdRequest (2, TrackVerifyTest::kFlagInPlace, MakeTestId (3));
        DiskImage        * image = nullptr;



        noId.resize (TrackVerifyTest::kRequestFlags);

        MountFixture (rig, kNormalFixture);
        image = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);

        RunVerifyRequest (rig, MakeIdRequest (1, 0, MakeTestId (3)), false, first);
        AssertEveryTrackPasses (first, kIdTrack, kIdTrack);

        AssertSucceeded (WozLoader::Serialize (*image, before));

        for (const std::vector<Byte> & request : { MakeIdRequest (2, TrackVerifyTest::kFlagInPlace, MakeTestId (4)), noId })
        {
            VerifyRun  refused;



            RunVerifyRequest (rig, request, true, refused);

            Assert::AreEqual<int> (CassoLinkHost::kErrorWriteProtected, refused.status.error, L"the Status is write-protected");
            Assert::IsTrue (refused.tracks.empty(), L"no track is tested");

            AssertSucceeded (WozLoader::Serialize (*image, after));
            Assert::IsTrue (before == after, L"nothing is written to the disk");
        }

        RunVerifyRequest (rig, MakeIdRequest (2, TrackVerifyTest::kFlagInPlace, MakeTestId (4)), false, checked);
        AssertEveryTrackPasses (checked, kIdTrack, kIdTrack);
    }


    //  A later pass with the disk ID the first pass wrote runs straight
    //  away, with no disk check.
    TEST_METHOD (Verify_LaterPass_WithTheDisksId_RunsWithoutACheck)
    {
        ProgramRig  rig (std::vector<Byte> {});
        DiskId      id = MakeTestId (5);
        VerifyRun   first;
        VerifyRun   second;



        MountFixture (rig, kNormalFixture);

        RunVerifyRequest (rig, MakeIdRequest (1, 0, id), false, first);
        AssertEveryTrackPasses (first, kIdTrack, kIdTrack);

        RunVerifyRequest (rig, MakeIdRequest (2, TrackVerifyTest::kFlagInPlace, id), true, second);
        AssertEveryTrackPasses (second, kIdTrack, kIdTrack);
    }


    //  The pass that leaves the disk formatted: `image`'s sectors sent from
    //  the PC as the Apple asks for them, rewritten in place, and read back.
    static void  RunLeavePass (ProgramRig & rig, int pass, const DiskId & diskId, const std::vector<Byte> & image, VerifyRun & outRun)
    {
        std::vector<Byte>  request;



        TrackVerifyTest::BuildRequest (1, 0, kLastTrack, pass, kPatternIdentity, TrackVerifyTest::kFlagDataFromPc | TrackVerifyTest::kFlagInPlace, diskId, request);

        rig.host->SetDriveTestData ([&image] (int track, int sector, std::array<Byte, CassoLinkCodec::kSectorSize> & outData)
        {
            TrackVerifyTest::GetImageSector (image, track, sector, outData);
            return S_OK;
        });

        RunVerifyRequest (rig, request, true, outRun);
        rig.host->SetDriveTestData (nullptr);
    }


    //  The disk in drive 1 as Casso's readers open it, in DOS 3.3 order, and
    //  the ID in its ID sector.
    static void  ReadVolume (ProgramRig & rig, std::vector<Byte> & outSectors, DiskId & outDiskId)
    {
        const DiskImage                                * image = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);
        std::array<Byte, DiskCheckReply::kSectorBytes>   idSector;



        AssertSucceeded (Denibblizer::Denibblize (*image, DiskFormat::Dsk, outSectors));

        TrackVerifyTest::GetImageSector (outSectors, TrackVerifyTest::kDiskIdTrack, TrackVerifyTest::kDiskIdSector, idSector);
        Assert::IsTrue (TrackVerifyTest::TryReadDiskId (idSector, outDiskId), L"the ID sector has an ID");
    }


    //  A full run of two passes with the neighbor check, the second at the
    //  midpoint, then the pass that leaves the disk as an empty ProDOS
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


    //  A format pass, then the pass that leaves the disk as an empty DOS 3.3
    //  data disk, which Dos33Volume opens with the volume number and an empty
    //  catalog.
    TEST_METHOD (Verify_LeaveDos33_OpensAsAnEmptyVolume)
    {
        ProgramRig         rig (std::vector<Byte> {});
        DiskId             id = MakeTestId (7);
        DiskId             read;
        VerifyRun          first;
        VerifyRun          leave;
        std::vector<Byte>  request;
        std::vector<Byte>  image;
        std::vector<Byte>  sectors;
        VolumeListing      listing;



        MountFixture (rig, kNormalFixture);

        TrackVerifyTest::BuildRequest (1, 0, kLastTrack, 1, kPatternIdentity, 0, id, request);
        RunVerifyRequest (rig, request, false, first);
        AssertEveryTrackPasses (first, 0, kLastTrack);

        AssertSucceeded (TrackVerifyTest::BuildEmptyVolume (VerifyLeaveFormat::Dos33, "", kDos33Volume, id, image));
        RunLeavePass (rig, 2, id, image, leave);
        AssertEveryTrackPasses (leave, 0, kLastTrack);

        ReadVolume (rig, sectors, read);
        Assert::IsTrue (read == id, L"the run's ID");

        AssertSucceeded (Dos33Volume (sectors).Enumerate (listing));
        Assert::AreEqual<int> (kDos33Volume, listing.volumeNumber);
        Assert::IsTrue (listing.entries.empty(), L"no files");
        Assert::IsTrue (listing.damage.empty(), L"a clean read");
    }


    static constexpr const char *  kWholeTracksFixture = "CassoLink/DriveTest/dos33-wholetracks.woz";
    static constexpr const char *  kOffCenterFixture   = "CassoLink/DriveTest/dos33-offcenter.woz";
    static constexpr int           kOffCenterTrack     = 17;
    static constexpr int           kOffCenterQuarters  = 1;
    static constexpr uint64_t      kScanCycles         = 400'000'000;   // about 6.5 minutes of the //c's time
    static constexpr double        kScanLimitMs        = 300'000.0;


    struct ScanRun
    {
        std::vector<QuarterTrackSample>   samples;
        QuarterTrackSample                reread;
        std::vector<QuarterTrackFinding>  findings;
        std::vector<Byte>                 resultsArea;
        double                            elapsedMs = 0.0;
        CassoLinkStatus                   status;
    };


    //  Runs CMDDTSCAN over every position, collecting each CMDDTSCANR, then
    //  reads the results area. The image is checked byte for byte against
    //  the image before the scan.
    static void  RunScan (ProgramRig & rig, ScanRun & outRun)
    {
        const Byte         request[] = { 1, 0, (Byte) (QuarterTrackScan::kPositionCount - 1) };
        uint64_t           start     = 0;
        HRESULT            hr        = S_OK;
        std::vector<Byte>  before;
        std::vector<Byte>  after;
        CassoLinkStatus    resultsStatus;



        AssertSucceeded (WozLoader::Serialize (*rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0), before));

        outRun.samples.assign ((size_t) QuarterTrackScan::kPositionCount, QuarterTrackSample {});

        rig.stream->CloseAfter (rig.stream->GetCycles() + kScanCycles);
        start = rig.stream->GetCycles();

        hr = rig.host->RunDriveTest (CassoLinkCodec::kDriveTestScan, request, [&] (const CassoLinkPacket & packet)
        {
            int                              first = 0;
            std::vector<QuarterTrackSample>  group;



            Assert::AreEqual<int> (CassoLinkCodec::kDriveTestScanReading, packet.command, L"each reply is a group of positions");
            AssertSucceeded (QuarterTrackScan::DecodePositions (packet.payload, first, group));

            for (const QuarterTrackSample & sample : group)
            {
                if (sample.position == QuarterTrackScan::kRereadPosition)
                {
                    outRun.reread = sample;
                    continue;
                }

                outRun.samples[(size_t) sample.position] = sample;
            }
        }, outRun.status);

        outRun.elapsedMs = (double) (rig.stream->GetCycles() - start) / CassoLinkHost::kCpuCyclesPerMs;

        Logger::WriteMessage (std::format ("scan: hr {:08X}, {:.0f} ms, status error {}\n", (uint32_t) hr, outRun.elapsedMs, outRun.status.error).c_str());

        for (const QuarterTrackSample & sample : outRun.samples)
        {
            Logger::WriteMessage (std::format ("    {:3}: units {:3} prologues {:2} fields {:2} no sync {} strength {:.2f}\n",
                                               sample.position, sample.nibbleUnits, sample.prologues, sample.goodFields, sample.hasNoSync, sample.strength).c_str());
        }

        AssertSucceeded (hr);
        Assert::AreEqual<int> (0, outRun.status.error, L"the Status has no error");

        for (const QuarterTrackSample & sample : outRun.samples)
        {
            Assert::IsTrue (sample.isScanned, std::format (L"position {} is reported", sample.position).c_str());
        }

        Assert::IsTrue (outRun.reread.isScanned, L"the re-read of track 0 is reported");

        QuarterTrackScan::FindFindings (outRun.samples, outRun.reread, outRun.findings);

        for (const QuarterTrackFinding & finding : outRun.findings)
        {
            Logger::WriteMessage (std::format ("    finding: {}\n", QuarterTrackScan::GetFindingText (finding)).c_str());
        }

        AssertSucceeded (rig.host->ReadDriveTestResults (outRun.resultsArea, resultsStatus));

        AssertSucceeded (WozLoader::Serialize (*rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0), after));
        Assert::IsTrue (before == after, L"the scan writes nothing");
    }


    //  The results area matches the positions sent over the link.
    static void  AssertResultsAreaMatches (const ScanRun & run)
    {
        std::vector<QuarterTrackSample>  samples;
        QuarterTrackSample               reread;



        AssertSucceeded (QuarterTrackScan::DecodeSamples (run.resultsArea, samples, reread));

        Assert::AreEqual<size_t> (run.samples.size(), samples.size(), L"every position is in the results area");

        for (size_t at = 0; at < samples.size(); at++)
        {
            Assert::AreEqual (run.samples[at].strength, samples[at].strength, std::format (L"position {}", at).c_str());
        }

        Assert::AreEqual (run.reread.strength, reread.strength, L"the re-read of track 0");
    }


    TEST_METHOD (Scan_WholeTracks_HasNoFindings_WritesNothing_InUnderFiveMinutes)
    {
        ProgramRig  rig (std::vector<Byte> {});
        ScanRun     run;



        MountFixture (rig, kWholeTracksFixture);
        RunScan (rig, run);

        for (int track = 0; track < QuarterTrackScan::kTrackCount; track++)
        {
            Assert::IsTrue (run.samples[(size_t) (track * QuarterTrackScan::kPositionsPerTrack)].strength >= QuarterTrackScan::kDataStrength,
                            std::format (L"track {} reads as data", track).c_str());
        }

        Assert::IsTrue (run.findings.empty(), L"no findings");
        Assert::IsTrue (run.elapsedMs < kScanLimitMs, std::format (L"the scan took {:.0f} ms", run.elapsedMs).c_str());

        AssertResultsAreaMatches (run);

        rig.machine.RunCycles (kSpinDownCycles);
        Assert::IsFalse (rig.machine.GetRefs().diskController->IsMotorOn(), L"the motor is off at the end");
    }


    TEST_METHOD (Scan_OffCenterFixture_FlagsItsTrack_WritesNothing)
    {
        ProgramRig  rig (std::vector<Byte> {});
        ScanRun     run;



        MountFixture (rig, kOffCenterFixture);
        RunScan (rig, run);

        Assert::AreEqual<size_t> (1, run.findings.size(), L"one finding");
        Assert::AreEqual<int> ((int) QuarterTrackFindingKind::OffCenterTrack, (int) run.findings[0].kind, L"an off-center track");
        Assert::AreEqual (kOffCenterTrack,    run.findings[0].track,          L"the fixture's track");
        Assert::AreEqual (kOffCenterQuarters, run.findings[0].offsetQuarters, L"a quarter track out");
        Assert::IsTrue (run.elapsedMs < kScanLimitMs, std::format (L"the scan took {:.0f} ms", run.elapsedMs).c_str());
    }


    static constexpr int       kCaptureTrack  = 17;
    static constexpr uint64_t  kCaptureCycles = 60'000'000;   // about a minute of the //c's time


    //  The nibbles of a whole track's position as the latch frames them.
    static void  FrameTrack (const DiskImage & image, int track, std::vector<Byte> & outNibbles)
    {
        FramedTrack  framed;
        int          slot = image.GetMappedSlot (track * QuarterTrackScan::kPositionsPerTrack);



        outNibbles.clear();

        Assert::IsTrue (slot >= 0, std::format (L"track {} is mapped", track).c_str());
        LatchFramer::Frame (*TrackCopy::MakeFromImage (image, slot), framed);

        for (const auto & nibble : framed.nibbles)
        {
            outNibbles.push_back (nibble.value);
        }
    }


    //  The capture of a whole track is the fixture's track, from wherever the
    //  read started: the same nibbles in the same order around the track. The
    //  WOZ it builds loads, and its track has every sector's address field.
    TEST_METHOD (Capture_Track_MatchesTheFixturesNibbles_AndOpens)
    {
        ProgramRig                 rig (std::vector<Byte> {});
        TrackCaptureResult         result;
        DiskImage                  captured;
        std::vector<Byte>          expected;
        std::vector<Byte>          actual;
        std::vector<Byte>          twice;
        FramedTrack                framed;
        std::vector<LocatedField>  fields;
        std::set<int>              sectors;
        HRESULT                    hr       = S_OK;
        size_t                     start    = 0;
        bool                       isFound  = false;



        MountFixture (rig, kNormalFixture);
        FrameTrack (*rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0), kCaptureTrack, expected);

        rig.stream->CloseAfter (rig.stream->GetCycles() + kCaptureCycles);

        hr = TrackCaptureTest::Capture (*rig.host, 1, kCaptureTrack * QuarterTrackScan::kPositionsPerTrack, result);
        Logger::WriteMessage (std::format ("capture: hr {:08X}, {} bytes, {} nibbles, {} bits\n", (uint32_t) hr, result.woz.size(), result.nibbleCount, result.bitCount).c_str());
        AssertSucceeded (hr);

        AssertSucceeded (WozLoader::Load (result.woz, captured));
        FrameTrack (captured, kCaptureTrack, actual);

        Logger::WriteMessage (std::format ("fixture {} nibbles, capture {} nibbles\n", expected.size(), actual.size()).c_str());
        Assert::IsFalse (expected.empty(), L"the fixture's track has nibbles");
        Assert::AreEqual (expected.size(), actual.size(), L"as many nibbles as the fixture's track");

        twice = expected;
        twice.insert (twice.end(), expected.begin(), expected.end());

        for (start = 0; start < expected.size() && !isFound; start++)
        {
            isFound = std::equal (actual.begin(), actual.end(), twice.begin() + (ptrdiff_t) start);
        }

        Assert::IsTrue (isFound, L"the capture is the fixture's track, rotated");

        LatchFramer::Frame   (*TrackCopy::MakeFromImage (captured, captured.GetMappedSlot (kCaptureTrack * QuarterTrackScan::kPositionsPerTrack)), framed);
        FieldLocator::Locate (framed, FieldMarks::MakeStandard(), fields);

        for (const LocatedField & field : fields)
        {
            if (field.role == FieldRole::Address && field.pairedField >= 0)
            {
                sectors.insert (field.sector);
            }
        }

        Assert::AreEqual<size_t> ((size_t) TrackVerifyTest::kSectorsPerTrack, sectors.size(), L"every sector's address and data field");
    }


    static constexpr int       kDropLastTrack     = 4;
    static constexpr int       kDropAfterTracks   = 2;
    static constexpr int       kDropLastPosition  = 11;
    static constexpr int       kDropAfterGroups   = 1;
    static constexpr size_t    kDropAfterReadings = 2;
    static constexpr uint64_t  kFinishCycles      = 400'000'000;   // about 6.5 minutes of the //c's time
    static constexpr double    kMotorOffMs        = 4500.0;        // the keepalive in flight, 2 seconds of readings with none, and the drive's 1-second motor-off delay
    static constexpr Byte      kStatusComplete    = 1;
    static constexpr Byte      kStatusNoDrive     = 5;
    static constexpr size_t    kStatusOffset      = 1;


    //  Runs the machine with nothing on the line, a frame at a time, until
    //  the drive's motor is off, up to `mostCycles`. Returns the cycles run.
    static uint64_t  RunUntilMotorOff (ProgramRig & rig, uint64_t mostCycles)
    {
        uint64_t  spent = 0;



        while (rig.machine.GetRefs().diskController->IsMotorOn() && spent < mostCycles)
        {
            rig.machine.RunCycles (SteppedByteStream::kStepCycles);
            spent += SteppedByteStream::kStepCycles;
        }

        return spent;
    }


    //  The module's results area, read through a host on the line as it is.
    static void  ReadResultsArea (ProgramRig & rig, std::vector<Byte> & outArea)
    {
        CassoLinkStatus  status;
        Byte             id      = 0;
        Byte             version = 0;



        rig.stream->CloseAfter (rig.stream->GetCycles() + kMostCycles);

        AssertSucceeded (rig.host->QueryModule (id, version));
        Assert::IsTrue (LinkProgram::IsDiagnosticsModule (id, version), L"a diagnostics module is loaded");

        AssertSucceeded (rig.host->ReadDriveTestResults (outArea, status));
        Assert::AreEqual<int> (0, status.error, L"the results are sent");
    }


    //  Runs `command` with `request`, and drops the line once `dropAfter`
    //  replies have arrived: the PC's end closes at the next step. Each reply
    //  is passed to `reply`.
    static void  RunAndDrop (ProgramRig & rig, Byte command, std::span<const Byte> request, size_t dropAfter, const std::function<void (const CassoLinkPacket &)> & reply = nullptr)
    {
        CassoLinkStatus  status;
        size_t           replies = 0;
        HRESULT          hr      = S_OK;



        rig.stream->CloseAfter (rig.stream->GetCycles() + kFinishCycles);

        hr = RunTest (rig, command, request, [&] (const CassoLinkPacket & packet)
        {
            if (packet.command == CassoLinkCodec::kDriveTestPhase)
            {
                return;
            }

            replies++;

            if (reply)
            {
                reply (packet);
            }

            if (replies == dropAfter)
            {
                rig.stream->CloseAfter (rig.stream->GetCycles());
            }
        }, status);

        Logger::WriteMessage (std::format ("dropped after {} replies: hr {:08X}\n", replies, (uint32_t) hr).c_str());

        Assert::IsTrue (FAILED (hr), L"the run ends with the line");
        Assert::AreEqual (dropAfter, replies, L"the line drops partway through");
    }


    //  Runs `command` with `request` to its Status on a rig with the fixture,
    //  then reads the results area.
    static void  RunToEnd (ProgramRig & rig, Byte command, std::span<const Byte> request, std::vector<Byte> & outArea)
    {
        CassoLinkStatus  status;



        rig.stream->CloseAfter (rig.stream->GetCycles() + kFinishCycles);

        AssertSucceeded (RunTest (rig, command, request, nullptr, status));
        Assert::AreEqual<int> (0, status.error, L"the Status has no error");

        ReadResultsArea (rig, outArea);
    }


    //  The results area of a run whose line drops partway through, read after
    //  the Apple finishes and the PC connects again, matches the area of the
    //  same run with no drop.
    static void  AssertDroppedRunMatches (Byte command, std::span<const Byte> request, size_t dropAfter)
    {
        std::vector<Byte>  whole;
        std::vector<Byte>  dropped;
        uint64_t           spent = 0;



        {
            ProgramRig  rig (std::vector<Byte> {});



            MountFixture (rig, kNormalFixture);
            RunToEnd (rig, command, request, whole);
        }

        {
            ProgramRig  rig (std::vector<Byte> {});



            MountFixture (rig, kNormalFixture);
            RunAndDrop (rig, command, request, dropAfter);

            spent = RunUntilMotorOff (rig, kFinishCycles);
            Logger::WriteMessage (std::format ("the Apple finished {:.0f} ms after the drop\n", (double) spent / CassoLinkHost::kCpuCyclesPerMs).c_str());
            Assert::IsFalse (rig.machine.GetRefs().diskController->IsMotorOn(), L"the Apple finishes the test with no PC");

            rig.Reconnect();
            ReadResultsArea (rig, dropped);
        }

        Assert::AreEqual<int> (kStatusComplete, whole[kStatusOffset],   L"the whole run completes");
        Assert::AreEqual<int> (kStatusComplete, dropped[kStatusOffset], L"the dropped run completes");
        Assert::IsTrue (whole == dropped, L"the dropped run's results match the whole run's");
    }


    TEST_METHOD (Verify_LineDrops_AppleFinishes_ResultsMatchOnReconnect)
    {
        const Byte  request[] = { 1, 0, (Byte) kDropLastTrack, 1, kPatternIdentity };



        AssertDroppedRunMatches (CassoLinkCodec::kDriveTestVerify, request, kDropAfterTracks);
    }


    TEST_METHOD (Scan_LineDrops_AppleFinishes_ResultsMatchOnReconnect)
    {
        const Byte  request[] = { 1, 0, (Byte) kDropLastPosition };



        AssertDroppedRunMatches (CassoLinkCodec::kDriveTestScan, request, kDropAfterGroups);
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
        Assert::IsFalse (rig.machine.GetRefs().diskController->IsMotorOn(), L"the motor is off");
        Assert::IsTrue (spentMs <= kMotorOffMs, std::format (L"the motor was off {:.0f} ms after the drop", spentMs).c_str());

        rig.Reconnect();
        ReadResultsArea (rig, area);
        Assert::AreEqual<int> (DriveSpeedTest::kTestId, area[0], L"the area is the speed test's");
    }


    //  A disk read over the link after a drive test, with no reconnect: every
    //  sector of track 0 reads, and the Status has no error.
    static void  AssertDiskReads (ProgramRig & rig)
    {
        std::vector<Byte>  data;
        std::vector<bool>  read;
        CassoLinkStatus    status;
        std::vector<Byte>  sectors;



        for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
        {
            sectors.push_back ((Byte) sector);
        }

        rig.stream->CloseAfter (rig.stream->GetCycles() + kMostCycles);

        AssertSucceeded (rig.host->ReadSectors (1, 0, sectors, data, read, status));
        Assert::AreEqual<int> (0, status.error, L"the read's Status has no error");
        Assert::IsTrue (std::all_of (read.begin(), read.end(), [] (bool each) { return each; }), L"every sector is read");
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


    //  Stop pressed at any point in the speed test, as the page's Stop sends
    //  Cancel from the UI thread: the speed test on `drive` is started and
    //  Cancel sent `stopStep` frames after the request, whether or not a
    //  reading or keepalive is in flight then. The Apple returns its Status,
    //  the motor turns off after the drive's motor-off delay, and a disk read
    //  from drive 1 works with no reconnect.
    static void  AssertStopAt (ProgramRig & rig, Byte drive, uint64_t stopStep)
    {
        std::vector<Byte>  module;
        const Byte         request[] = { drive };
        CassoLinkStatus    status;
        uint64_t           steps     = 0;
        size_t             readings  = 0;
        HRESULT            hr        = S_OK;



        AssertSucceeded (rig.host->BuildDriveTestModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));

        rig.stream->CloseAfter (rig.stream->GetCycles() + kMostCycles);
        rig.stream->SetStepHook ([&] ()
        {
            if (++steps == stopStep)
            {
                AssertSucceeded (rig.host->Cancel());
            }
        });

        hr = rig.host->RunDriveTest (CassoLinkCodec::kDriveTestSpeed, request, [&] (const CassoLinkPacket &) { readings++; }, status);
        rig.stream->SetStepHook (nullptr);

        Logger::WriteMessage (std::format ("drive {}, Stop at frame {}: {} readings, hr {:08X}, status error {}\n", drive, stopStep, readings, (uint32_t) hr, status.error).c_str());

        Assert::IsTrue (SUCCEEDED (hr) || hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED), L"the test ends with a Status");

        rig.machine.RunCycles (kSpinDownCycles);
        Assert::IsFalse (rig.machine.GetRefs().diskController->IsMotorOn(), L"the motor is off after Stop");

        AssertDiskReads (rig);
    }


    //  Frames from the request to Stop, every kStopStride frames from just
    //  before the first reading through the gaps after the next readings,
    //  which arrive about 60 frames apart.
    static constexpr uint64_t  kFirstStopStep = 150;
    static constexpr uint64_t  kLastStopStep  = 280;
    static constexpr uint64_t  kStopStride    = 3;


    TEST_METHOD (Speed_Apple2c_StopAnywhere_MotorOff_AndDiskReads)
    {
        ProgramRig  rig (std::vector<Byte> {});



        MountFixture (rig, kNormalFixture);

        for (uint64_t stopStep = kFirstStopStep; stopStep < kLastStopStep; stopStep += kStopStride)
        {
            AssertStopAt (rig, 1, stopStep);
        }
    }


    TEST_METHOD (Speed_Apple2c_StopOnAnEmptyDrive_MotorOff_AndDiskReads)
    {
        ProgramRig  rig (std::vector<Byte> {});



        MountFixture (rig, kNormalFixture);

        AssertStopAt (rig, 2, 2);
        AssertStopAt (rig, 2, 10);
    }


    //  A //e with the Super Serial Card in slot 2, turned on with no
    //  firmware: the shim drives its 6551. Slot 6's Disk II card is as
    //  shipped, or taken out.
    static constexpr int  kSerialSlot = 2;

    static void  ConfigureIIe (MachineConfig & config, bool hasDiskCard)
    {
        for (SlotConfig & slot : config.slots)
        {
            if (slot.device == kpszSuperSerialCardDevice)
            {
                slot.slot    = kSerialSlot;
                slot.enabled = true;
                slot.ports.clear();
            }
        }

        std::erase_if (config.slots, [hasDiskCard] (const SlotConfig & slot) { return (slot.slot == kSerialSlot && slot.device != kpszSuperSerialCardDevice) ||
                                                                                       (!hasDiskCard && slot.slot == ProgramRig::kSlot); });
    }


    static constexpr int  kMachineLastTrack    = 2;
    static constexpr int  kMachineLastPosition = 7;


    //  Speed, verify, and scan on the rig's drive 1, each to its end.
    static void  RunEachTest (ProgramRig & rig)
    {
        VerifyRun          verify;
        std::vector<Byte>  area;
        const Byte         scanRequest[] = { 1, 0, (Byte) kMachineLastPosition };



        MountFixture (rig, kNormalFixture);
        AssertSpeed  (rig, kNormalFixture, kNormalRpm);

        RunVerify (rig, 0, kMachineLastTrack, kPatternIdentity, verify);
        AssertEveryTrackPasses (verify, 0, kMachineLastTrack);

        RunToEnd (rig, CassoLinkCodec::kDriveTestScan, scanRequest, area);
        Assert::AreEqual<int> (QuarterTrackScan::kTestId, area[0],             L"the area is the scan's");
        Assert::AreEqual<int> (kStatusComplete,           area[kStatusOffset], L"the scan completes");
        Assert::AreEqual<int> (ProgramRig::kSlot,         area[2],             L"the slot");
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
