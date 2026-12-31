#pragma once

#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "../../EmuTests/FixtureProvider.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "../ProgramRig.h"
#include "../SteppedByteStream.h"
#include "CassoLink/Diagnostics/DiskCheckGate.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "FakeDiskCheck.h"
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





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestRunRig
//
//  The drive test module run in an emulated //c over the link, through the
//  real host, against the WOZ fixtures in UnitTest/Fixtures/CassoLink/
//  DriveTest. A WOZ track's bit count sets the revolution time at 4 cycles a
//  bit, so the 52,243-bit disk turns at 293.0 RPM and the 51,024-bit disk at
//  300.0 RPM.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveTestRunRig
{
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;
    using Logger = Microsoft::VisualStudio::CppUnitTestFramework::Logger;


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
        MountFixture (rig, fixture);
        RunSpeedOnDisk (rig, fixture, outResult);
    }


    //  RunSpeed on the disk that is in drive 1.
    static void  RunSpeedOnDisk (ProgramRig & rig, const char * label, SpeedResult & outResult)
    {
        std::vector<Byte>  module;
        const Byte         request[] = { 1 };
        uint64_t           start     = 0;
        HRESULT            hr        = S_OK;
        double             rpm       = 0.0;



        //  The drive lag reads every disk about 0.2% slow, 0.6 RPM, which
        //  the fixtures' speeds don't include.
        rig.machine.GetRefs().diskController->SetDriveLag (false);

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

        Logger::WriteMessage (std::format ("{}: hr {:08X}, {} readings, first after {:.0f} ms, status error {}\n", label, (uint32_t) hr, outResult.rpms.size(), outResult.firstReadingMs, outResult.status.error).c_str());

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

        rig.machine.GetRunner().RunCycles (kSpinDownCycles);
        Assert::IsFalse (rig.machine.GetRefs().diskController->GetLines().IsMotorOn(), L"the motor is off after Stop");
    }


    static constexpr const char *  kFaultFixture     = "CassoLink/DriveTest/dos33-faults.woz";
    static constexpr Byte      kPatternIdentity    = 0;
    static constexpr Byte      kPatternDense       = 1;
    static constexpr Byte      kPatternSparse      = 2;
    static constexpr Byte      kPatternRandom      = 3;
    static constexpr Byte      kPatternAlternating = 4;
    static constexpr Byte      kNeighborCheck      = 0x80;
    static constexpr Byte      kReadOnly           = 0x40;
    static constexpr size_t    kPatternOffset      = 4;
    static constexpr int       kLastTrack          = 34;
    static constexpr uint64_t  kVerifyCycles       = 400'000'000;   // about 6.5 minutes of the //c's time
    static constexpr double    kPassLimitMs        = 180'000.0;
    static constexpr int       kPatternTrack       = 17;


    struct VerifyRun
    {
        std::map<int, std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack>>  tracks;
        double                                                                     elapsedMs   = 0.0;
        int                                                                        otherFields = 0;
        CassoLinkStatus                                                            status;
        std::function<void (int track, int phase)>                                 onPhase;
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
    //  that writes goes through the disk check, with yes for every
    //  confirmation, and the outcome on a write-protected disk is the Status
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
                if (outRun.onPhase && packet.payload.size() == TrackVerifyTest::kPhasePayloadSize)
                {
                    outRun.onPhase (packet.payload[0], packet.payload[1]);
                }

                return;
            }

            Assert::AreEqual<int> (CassoLinkCodec::kDriveTestTrack, packet.command, L"each reply is a track's results or a phase");
            AssertSucceeded (TrackVerifyTest::DecodeTrack (packet.payload, track, results));

            outRun.tracks[track]  = results;
            outRun.otherFields   += TrackVerifyTest::GetOtherTrackFields (packet.payload);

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


    //  A neighbor-track check of one track, with a bit of one sector's data
    //  field prologue changed at the check's first read. The bit is put back
    //  at the first retry when isRestored is set. The sector is about half a
    //  turn past the head, as the Apple has read a frame's worth of the track
    //  by the time its message is read here.
    static void  AssertNeighborResult (bool isRestored, VerifyResult expected)
    {
        static constexpr int     kPrologueBit = 2;      // $D5 becomes $F5
        static constexpr size_t  kBitsPerByte = 8;
        static constexpr int     kRetries     = 2;

        ProgramRig   rig (std::vector<Byte> {});
        VerifyRun    run;
        FieldCells   address;
        FieldCells   data;
        int          reads         = 0;
        int          damagedSector = -1;
        size_t       bit           = 0;



        MountFixture (rig, kNormalFixture);

        run.onPhase = [&] (int track, int phase)
        {
            bool  isChanged = false;



            if (track != kIdTrack || phase != TrackVerifyTest::kPhaseNeighbor)
            {
                return;
            }

            reads++;

            if (reads == 1)
            {
                ReadFieldCells (rig, kIdTrack, address, data);
                damagedSector = FindSectorHalfATurnOn (rig, kIdTrack, data);
                isChanged     = damagedSector >= 0;
                Assert::IsTrue (isChanged, L"the data field is found");
                bit = (size_t) data[(size_t) damagedSector] + kPrologueBit;
            }

            if (reads == 1 || (reads == 2 && isRestored))
            {
                rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->GetTrackBitsForWrite (kIdTrack)[bit / kBitsPerByte] ^= (Byte) (0x80 >> (bit % kBitsPerByte));
            }
        };

        RunVerify (rig, kIdTrack, kIdTrack + 1, kPatternRandom | kNeighborCheck, run);

        Assert::AreEqual (isRestored ? 2 : 1 + kRetries, reads, L"the read after the neighbor's write, and the retries");

        for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
        {
            VerifyResult  result = run.tracks.at (kIdTrack)[(size_t) sector];



            Assert::AreEqual<int> ((int) (sector == damagedSector ? expected : VerifyResult::Pass), (int) TrackVerifyTest::GetKind (result), std::format (L"sector {}", sector).c_str());
            Assert::AreEqual<int> ((int) (sector == damagedSector ? VerifyResult::NoDataField : VerifyResult::Pass), (int) TrackVerifyTest::GetReadError (result), std::format (L"sector {}: the failed read", sector).c_str());
        }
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


    static constexpr int       kIdTrack         = 0;
    static constexpr int       kHalfSectorCells = 1547;   // 6,188 cycles at 4 cycles a bit
    static constexpr int       kHalfSectorSlack = 48;
    static constexpr int       kInPlaceSlack    = 16;
    static constexpr int       kFormatDataCells = 182;    // 728 cycles from an address field's D5 to its data field's
    static constexpr int       kSectorCells     = 3094;   // 12,376 cycles from one sector's address field to the next
    static constexpr int       kMinInPlaceCells = 178;    // the rewritten data field's D5: 713 cycles, and up to 6 more
    static constexpr int       kMaxInPlaceCells = 181;    // for the read that finds the address field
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

            Assert::IsTrue (fields[(size_t) field.pairedField].isEpilogueStandard && fields[(size_t) field.pairedField].hasEpilogueTail,
                            std::format (L"sector {}: the whole data epilogue is on the disk", field.sector).c_str());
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


    //  The sector whose data field is the first one half a turn or more after
    //  the head, or -1 when no data field is found.
    static int  FindSectorHalfATurnOn (ProgramRig & rig, int track, const FieldCells & data)
    {
        int64_t  cells   = (int64_t) rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->GetTrackBitCount (track);
        int64_t  head    = (int64_t) rig.machine.GetRefs().diskController->GetDrive (0).GetEngine().GetBitPosition();
        int64_t  nearest = cells;
        int      found   = -1;



        for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
        {
            int64_t  after = GetCellsAfter (head, data[(size_t) sector], cells);



            if (data[(size_t) sector] >= 0 && after >= cells / 2 && after < nearest)
            {
                nearest = after;
                found   = sector;
            }
        }

        return found;
    }


    //  The final format pass: `image`'s sectors sent from the PC at the
    //  Apple's requests, rewritten in place, and read back.
    static void  RunLeavePass (ProgramRig & rig, int pass, const DiskId & diskId, const std::vector<Byte> & image, VerifyRun & outRun, int first = 0, int last = kLastTrack)
    {
        std::vector<Byte>  request;



        TrackVerifyTest::BuildRequest (1, first, last, pass, kPatternIdentity, TrackVerifyTest::kFlagDataFromPc | TrackVerifyTest::kFlagInPlace, diskId, request);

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


    static constexpr int       kDropLastTrack     = 1;
    static constexpr int       kDropAfterTracks   = 1;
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



        while (rig.machine.GetRefs().diskController->GetLines().IsMotorOn() && spent < mostCycles)
        {
            rig.machine.GetRunner().RunCycles (SteppedByteStream::kStepCycles);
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
    //  same run with no drop, on wholeRig. That can be the same rig for a test
    //  whose results don't depend on where the disk is in its revolution.
    static void  AssertDroppedRunMatches (ProgramRig & rig, ProgramRig & wholeRig, Byte command, std::span<const Byte> request, size_t dropAfter)
    {
        std::vector<Byte>  whole;
        std::vector<Byte>  dropped;
        uint64_t           spent = 0;



        MountFixture (rig, kNormalFixture);
        RunAndDrop (rig, command, request, dropAfter);

        spent = RunUntilMotorOff (rig, kFinishCycles);
        Logger::WriteMessage (std::format ("the Apple finished {:.0f} ms after the drop\n", (double) spent / CassoLinkHost::kCpuCyclesPerMs).c_str());
        Assert::IsFalse (rig.machine.GetRefs().diskController->GetLines().IsMotorOn(), L"the Apple finishes the test with no PC");

        rig.Reconnect();
        AssertSucceeded (rig.host->PromptReady());
        ReadResultsArea (rig, dropped);

        MountFixture (wholeRig, kNormalFixture);
        RunToEnd (wholeRig, command, request, whole);

        Assert::AreEqual<int> (kStatusComplete, whole[kStatusOffset],   L"the whole run completes");
        Assert::AreEqual<int> (kStatusComplete, dropped[kStatusOffset], L"the dropped run completes");
        Assert::IsTrue (whole == dropped, L"the dropped run's results match the whole run's");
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

        rig.machine.GetRunner().RunCycles (kSpinDownCycles);
        Assert::IsFalse (rig.machine.GetRefs().diskController->GetLines().IsMotorOn(), L"the motor is off after Stop");

        AssertDiskReads (rig);
    }


    //  Frames from the request to Stop, every kStopStride frames from just
    //  before the first reading through the gaps after the next readings,
    //  which arrive about 60 frames apart.
    static constexpr uint64_t  kFirstStopStep = 150;
    static constexpr uint64_t  kLastStopStep  = 280;
    static constexpr uint64_t  kStopStride    = 3;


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
};
