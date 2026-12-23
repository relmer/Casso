#include "Pch.h"

#include "CaptureBootHelper.h"
#include "EhmTestHelper.h"
#include "FixtureProvider.h"
#include "GuestSession.h"
#include "TestMachine.h"
#include "CassoLink/CaptureTestTracks.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/ProgramPreload.h"
#include "CassoLink/ProgramRig.h"
#include "CassoLink/Session/CassoLinkCapture.h"
#include "Core/TextEncoding.h"
#include "DiskCheck/BootCheck.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/TrackLayoutWriter.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCaptureScenarioTests
//
//  A WOZ mounted in an emulated //c and captured raw over the link, every
//  quarter-track position: each whole and half track the source has data at
//  reads the same in the capture, as a rotation of the source's stream.
//  Casso's drive steps by half tracks, so the odd quarter tracks a real drive
//  steps to with two phases on aren't compared. The disks are
//  CiderPress II's samples, fetched by scripts/FetchCiderPressTestFiles.ps1.
//  Two captures of synthetic tracks take more than a second in a Debug build.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkCaptureScenarioTests)
{
public:

    static bool  IsRotationOf (const std::vector<uint8_t> & captured, const std::vector<uint8_t> & track)
    {
        size_t  n = track.size();



        for (size_t start = 0; captured.size() == n && start < n; start++)
        {
            size_t  at = 0;

            while (at < n && track[(start + at) % n] == captured[at])
            {
                at++;
            }

            if (at == n)
            {
                return true;
            }
        }

        return false;
    }

    //  Captures the fixture and compares each quarter track; returns the
    //  positions that differ, and the capture in outResult.
    static std::vector<int>  CaptureAndCompare (const char * fixture, CassoLinkCapture::Result & outResult)
    {
        FixtureProvider            fixtures;
        std::vector<Byte>          source;
        std::vector<Byte>          module;
        DiskImage                  original;
        DiskImage                  captured;
        CassoLinkCapture::Result   result;
        std::vector<int>           differ;
        std::string                log;



        AssertSucceeded (fixtures.OpenFixture (fixture, source));

        ProgramRig  rig (std::vector<Byte> (143360, 0));

        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (ProgramRig::kSlot, 0, "", DiskFormat::Woz, source));
        AssertSucceeded (WozLoader::Load (source, original));

        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (CassoLinkCapture::Capture (*rig.host, 1, module, "2026-11-11T00:00:00Z", {}, result));
        AssertSucceeded (WozLoader::Load (result.woz, captured));

        for (int quarter = 0; quarter <= CassoLinkCapture::kLastPosition; quarter += 2)
        {
            std::vector<uint8_t>  fromSource = CaptureBootHelper::GetBits (original, quarter);
            std::vector<uint8_t>  got        = CaptureBootHelper::GetBits (captured, quarter);

            if (!fromSource.empty() && !IsRotationOf (got, fromSource))
            {
                differ.push_back (quarter);
                log += std::format ("quarter {}: source {} bits, capture {} bits\n", quarter, fromSource.size(), got.size());
            }
        }

        {
            std::vector<Byte>   fromSource;
            std::vector<Byte>   got;
            SectorDecodeReport  sourceReport;
            SectorDecodeReport  captureReport;

            AssertSucceeded (VolumeImage::Load (source, "source.woz", fromSource, sourceReport));
            AssertSucceeded (VolumeImage::Load (result.woz, "capture.woz", got, captureReport));

            Assert::IsTrue (fromSource == got, L"The capture decodes to the source's sectors");
            Assert::AreEqual (sourceReport.GetUnrecoveredCount(), captureReport.GetUnrecoveredCount(), L"and has every sector the source has");
        }

        log += std::format ("{} reads, {} streams, {} weak, {} unstable, {} positions differ in bits\n", result.reads, result.streams.size(), result.weak.size(), result.unstable.size(), differ.size());
        Logger::WriteMessage (log.c_str());

        outResult = std::move (result);

        return differ;
    }


    //  The saved reads of a DOS 3.2.1 master a real //c captured, in
    //  Downloads. They have Apple's software, so they aren't committed; the
    //  test fails on a machine without them.
    static std::vector<Byte>  LoadDos321Reads()
    {
        char                 * profile = nullptr;
        size_t                 length  = 0;
        std::filesystem::path  path;
        std::vector<Byte>      file;



        if (_dupenv_s (&profile, &length, "USERPROFILE") == 0 && profile != nullptr)
        {
            path = std::filesystem::path (profile) / L"Downloads" / L"Casso Full Send" / L"DOS 3.2.1 Master (13-sector).reads";
        }

        free (profile);

        {
            std::ifstream  in (path, std::ios::binary);

            file.assign (std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>());
        }

        Assert::IsFalse (file.empty(), (L"The saved reads are at " + path.wstring()).c_str());

        return file;
    }


    //  A DOS 3.2.1 master's saved reads, with each plain track's cut to its
    //  whole reads, as in a new capture, make an image with every sector of
    //  the disk from about a fifth of the reads. The track that isn't
    //  plain, 20, has an address field of an earlier format before sector 0.
    TEST_METHOD (Dos321SavedReads_PlainTracksFromThreeReads_HaveEverySector)
    {
        static constexpr int     kTracks     = 35;
        static constexpr size_t  kSavedReads = 625;
        static constexpr size_t  kMostReads  = 121;

        FixtureProvider                          fixtures;
        std::vector<Byte>                        disk;
        std::vector<Byte>                        sectors;
        std::vector<CassoLinkCapture::Position>  positions;
        CassoLinkCapture::Result                 result;
        SectorDecodeReport                       report;
        std::string                              log;
        size_t                                   saved = 0;
        size_t                                   reads = 0;



        AssertSucceeded (fixtures.OpenFixture ("CiderPress/dos32/3.2.1-master.d13", disk));
        AssertSucceeded (CassoLinkCapture::ParseReads (LoadDos321Reads(), positions));
        Assert::AreEqual ((size_t) kTracks, positions.size(), L"A position a track");

        for (CassoLinkCapture::Position & position : positions)
        {
            saved += position.reads.size();

            if (CassoLinkCapture::IsPlainTrack (position))
            {
                position.reads.resize  (CassoLinkCapture::kWholeReads);
                position.delays.resize (CassoLinkCapture::kWholeReads);
            }
            else
            {
                log += std::format ("track {} isn't plain: {} reads\n", position.position / 4, position.reads.size());
            }

            reads += position.reads.size();
        }

        Logger::WriteMessage ((log + std::format ("{} saved reads, {} with plain tracks cut\n", saved, reads)).c_str());

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, (kTracks - 1) * 4, "2026-12-21T00:00:00Z", 2, result));
        AssertSucceeded (VolumeImage::Load (result.woz, "capture.woz", sectors, report));

        Assert::AreEqual (kSavedReads, saved, L"The capture's reads");
        Assert::AreEqual (0, report.GetUnrecoveredCount(), L"Every sector decodes");
        Assert::IsTrue   (sectors == disk, L"To the disk's bytes");
        Assert::IsTrue   (reads <= kMostReads, std::format (L"{} reads", reads).c_str());
    }


    //  A DOS 3.3 track on a WOZ built in memory, captured by the Apple's
    //  program, is the disk's track bit for bit, from another angle. Every gap
    //  byte is a 10-bit sync byte, as the capture writes each one.
    TEST_METHOD (AnEmulatedWozsTrack_IsCapturedBitForBit)
    {
        static constexpr int  kGapSyncs = 22;
        static constexpr int  kNibbles  = (TrackLayoutWriter::kFieldNibbles + kGapSyncs) * NibbleFormat::kSectorsPerTrack;
        static constexpr int  kBits     = (TrackLayoutWriter::kFieldBits + kGapSyncs * 10) * NibbleFormat::kSectorsPerTrack;

        ProgramRig                rig ({});
        std::vector<Byte>         sectors (NibbleFormat::kImageByteSize);
        std::vector<TrackLayout>  layouts (NibbleFormat::kTrackCount, { .nibbles = kNibbles, .bits = kBits });
        std::vector<Byte>         source;
        std::vector<Byte>         module;
        std::vector<uint8_t>      disk;
        std::vector<uint8_t>      got;
        DiskImage                 original;
        DiskImage                 captured;
        CassoLinkCapture::Result  result;



        for (size_t i = 0; i < sectors.size(); i++)
        {
            sectors[i] = (Byte) (i * 7 + i / 256);
        }

        AssertSucceeded (TrackLayoutWriter::BuildWoz (sectors, layouts, source));
        AssertSucceeded (WozLoader::Load (source, original));
        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (ProgramRig::kSlot, 0, "", DiskFormat::Woz, source));
        ProgramPreload::Load (rig.machine, *rig.pcEnd);

        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (CassoLinkCapture::Capture (*rig.host, 1, module, "2026-11-11T00:00:00Z", {}, result, 0));
        AssertSucceeded (WozLoader::Load (result.woz, captured));

        disk = CaptureBootHelper::GetBits (original, 0);
        got  = CaptureBootHelper::GetBits (captured, 0);
        Assert::IsTrue (IsRotationOf (got, disk), std::format (L"track 0: {} bits on the disk, {} in the capture", disk.size(), got.size()).c_str());
    }


    //  A clean track of bytes with no address fields, and that stream at the
    //  half track after it too, as a track written wide is, or one arc of a
    //  spiral that the whole track's head also reads: the half track is read
    //  kWholeReads times, not once, and has a stream apart from track 0's in
    //  the capture. Track 1 is a DOS 3.3 track, which three reads settle.
    TEST_METHOD (HalfTrack_WithTheWholeTracksStream_IsReadAgain_AndHasAStream)
    {
        static constexpr int     kLastTrack = 1;
        static constexpr int     kHalfTrack = 2;
        static constexpr size_t  kSyncBytes = 64;
        static constexpr size_t  kDataBytes = 6200;

        ProgramRig                rig ({});
        std::vector<Byte>         module;
        std::vector<Byte>         source;
        std::vector<uint8_t>      bits;
        std::vector<uint8_t>      after;
        DiskImage                 captured;
        CassoLinkCapture::Result  result;
        uint32_t                  seed  = 12345;
        size_t                    reads = 0;



        for (size_t each = 0; each < kSyncBytes; each++)
        {
            CaptureTestTracks::PutByte (bits, 0xFF, 2);
        }

        CaptureTestTracks::PutBytes (bits, kDataBytes, seed);
        AssertSucceeded (TrackLayoutWriter::BuildTrack (std::vector<Byte> (NibbleFormat::kImageByteSize, 0), 1, { .nibbles = TrackLayoutWriter::kDefaultNibbles, .bits = TrackLayoutWriter::kDefaultBits }, after));

        AssertSucceeded (WozLoader::BuildSyntheticV21 ({ CaptureTestTracks::MakeTrack (bits, { 0, 1, kHalfTrack }), CaptureTestTracks::MakeTrack (after, { 3, 4, 5 }) }, source));
        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (ProgramRig::kSlot, 0, "", DiskFormat::Woz, source));
        ProgramPreload::Load (rig.machine, *rig.pcEnd);

        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (CassoLinkCapture::Capture (*rig.host, 1, module, "2026-12-19T00:00:00Z", {}, result, kLastTrack));
        AssertSucceeded (WozLoader::Load (result.woz, captured));

        for (const CassoLinkCapture::Position & position : result.positions)
        {
            reads = position.position == kHalfTrack ? position.reads.size() : reads;
        }

        Assert::IsTrue (reads >= (size_t) CassoLinkCapture::kWholeReads,                               L"The half track is read as often as a whole track");
        Assert::IsTrue (captured.ResolveQuarterTrack (kHalfTrack) >= 0,                                L"and has a stream");
        Assert::IsTrue (captured.ResolveQuarterTrack (kHalfTrack) != captured.ResolveQuarterTrack (0), L"apart from track 0's");
    }


    //  The captures of whole disks run in Release only. Unoptimized, they take
    //  most of an hour, and the capture code is the same in both builds.
#ifdef NDEBUG

    //  A ][+ with the 13-sector boot ROM on its Disk II card.
    static HRESULT  BuildThirteenFromFixtures (const std::string & machineId, BootCheck::Built & outBuilt, std::string & outError)
    {
        std::string                   suffix  = BootCheck::kThirteen;
        std::shared_ptr<TestMachine>  machine;



        if (!machineId.ends_with (suffix))
        {
            return E_FAIL;
        }

        machine = std::make_shared<TestMachine> (machineId.substr (0, machineId.size() - suffix.size()), [] (MachineConfig & config)
        {
            FixtureProvider  fixtures;

            for (SlotConfig & slot : config.slots)
            {
                if (slot.slot == BootProbe::kDiskSlot)
                {
                    slot.rom             = BootCheck::kRom13;
                    slot.resolvedRomPath = (fs::path (fixtures.GetRoot()) / BootCheck::kRom13).string();
                }
            }
        });

        outError.clear();

        outBuilt.builder = &machine->GetBuilder();
        outBuilt.host    = machine;

        return S_OK;
    }


    //  A 13-sector disk's tracks are plain, so each is read kWholeReads times
    //  and no more, and the capture boots.
    TEST_METHOD (Dos32Master_IsCapturedTrackForTrack)
    {
        static constexpr int  kTracks = 35;

        CassoLinkCapture::Result   result;
        BootReport                 report;
        std::string                machine;
        std::vector<std::string>   missing;
        std::vector<int>           differ = CaptureAndCompare ("CiderPress/woz/dos32master_2.woz", result);



        Assert::IsTrue   (differ.size() <= (size_t) kTracks, L"At most each whole track differs, by a sync bit");
        Assert::AreEqual (kTracks * CassoLinkCapture::kWholeReads, (int) result.reads, L"Each track is read as a plain one");

        AssertSucceeded (BootCheck::Run (result.woz, DiskFormat::Woz, "Apple ][+", {}, BuildThirteenFromFixtures, report, machine, missing));
        Assert::IsTrue (report.verdict == BootVerdict::Booted, TextEncoding::NarrowToWide (report.reason).c_str());
    }


    TEST_METHOD (RdosGame_IsCapturedTrackForTrack)
    {
        CassoLinkCapture::Result  result;
        std::vector<int>          differ = CaptureAndCompare ("CiderPress/rdos/rdos3-rss-save.woz", result);



        Assert::IsTrue (differ.size() <= 35, L"At most each whole track differs, by a sync bit");
    }


    //  The address an instruction at `pc` reads or writes, for the absolute,
    //  absolute indexed and (zp),Y modes, or 0 for any other mode.
    static Word  GetOperandAddress (MemoryBus & bus, const EmuCpu & cpu, Word pc)
    {
        Byte  op   = bus.ReadByte (pc);
        Word  base = (Word) (bus.ReadByte ((Word) (pc + 1)) | (bus.ReadByte ((Word) (pc + 2)) << 8));
        Byte  zp   = bus.ReadByte ((Word) (pc + 1));



        switch (op)
        {
            case 0x0D: case 0x2D: case 0x4D: case 0x6D: case 0x8D: case 0xAD: case 0xCD: case 0xED:
            case 0x0C: case 0x2C: case 0x8C: case 0xAC: case 0xCC: case 0xEC: case 0x9C:
            case 0x0E: case 0x2E: case 0x4E: case 0x6E: case 0x8E: case 0xAE: case 0xCE: case 0xEE:
                return base;

            case 0x1D: case 0x3D: case 0x5D: case 0x7D: case 0x9D: case 0xBD: case 0xDD: case 0xFD:
            case 0x3C: case 0xBC: case 0x1E: case 0x3E: case 0x5E: case 0x7E: case 0xDE: case 0xFE: case 0x9E:
                return (Word) (base + cpu.GetX());

            case 0x19: case 0x39: case 0x59: case 0x79: case 0x99: case 0xB9: case 0xD9: case 0xF9: case 0xBE:
                return (Word) (base + cpu.GetY());

            case 0x11: case 0x31: case 0x51: case 0x71: case 0x91: case 0xB1: case 0xD1: case 0xF1:
                return (Word) ((bus.ReadByte (zp) | (bus.ReadByte ((Byte) (zp + 1)) << 8)) + cpu.GetY());

            case 0x01: case 0x21: case 0x41: case 0x61: case 0x81: case 0xA1: case 0xC1: case 0xE1:
                return (Word) (bus.ReadByte ((Byte) (zp + cpu.GetX())) | (bus.ReadByte ((Byte) (zp + cpu.GetX() + 1)) << 8));

            case 0x12: case 0x32: case 0x52: case 0x72: case 0x92: case 0xB2: case 0xD2: case 0xF2:
                return (Word) (bus.ReadByte (zp) | (bus.ReadByte ((Byte) (zp + 1)) << 8));

            default:
                return 0;
        }
    }


    //  The disk image in CASSO_TRACE_WOZ booted for kBudget cycles on the
    //  machine in CASSO_TRACE_MACHINE, a //e when it isn't set, with a log of
    //  the drive's use written to CASSO_TRACE_DIR\trace.txt: each head move
    //  and phase change, the motor, and for each stop of the head its time
    //  there, the disk's angle, and the first bytes read. The SUMMARY line
    //  has the head's arrivals at track 0, which a disk that reboots repeats,
    //  and the text screen's first byte. Run only when the first two are set.
    TEST_METHOD (OnDemand_AnImage_LoaderDriveTrace_IsLogged)
    {
        static constexpr uint64_t  kBudget   = 60'000'000;
        static constexpr size_t    kKeep     = 16;

        struct Stop
        {
            int                qt          = 0;
            uint64_t           arrived     = 0;
            uint64_t           firstRead   = 0;
            uint64_t           firstValid  = 0;
            double             angleRead   = -1.0;
            size_t             bits        = 0;
            uint64_t           reads       = 0;
            Byte               phasesRead  = 0;
            std::vector<Byte>  bytes;
        };

        wchar_t            image[MAX_PATH]  = {};
        wchar_t            folder[MAX_PATH] = {};
        char               model[64]        = "Apple2e";
        int                recalibrations   = 0;
        std::vector<Byte>  bytes;
        Stop               stop;
        Byte               phases           = 0;
        bool               q7               = false;
        bool               motor            = false;



        if (GetEnvironmentVariableW (L"CASSO_TRACE_WOZ", image, MAX_PATH) == 0 || GetEnvironmentVariableW (L"CASSO_TRACE_DIR", folder, MAX_PATH) == 0)
        {
            Logger::WriteMessage ("CASSO_TRACE_WOZ or CASSO_TRACE_DIR isn't set; nothing to trace.\n");
            return;
        }

        {
            std::ifstream  in (image, std::ios::binary);

            bytes.assign (std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>());
        }

        Assert::IsFalse (bytes.empty(), L"The image file has bytes");

        GetEnvironmentVariableA ("CASSO_TRACE_MACHINE", model, sizeof (model));

        TestMachine        machine (model);
        Disk2Controller  & disk  = *machine.GetRefs().diskController;
        Disk2Lines       & lines = disk.GetLines();
        EmuCpu           & cpu   = *machine.GetCpu();
        MemoryBus        & bus   = machine.GetMemoryBus();
        std::ofstream      log   (std::filesystem::path (folder) / L"trace.txt", std::ios::binary | std::ios::trunc);

        machine.PowerCycle();
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, std::filesystem::path (image).string(), DiskFormat::Woz, bytes));
        GuestSession::StartFromPowerOn (machine);

        auto  closeStop = [&] (uint64_t now)
        {
            std::string  text;



            for (Byte b : stop.bytes)
            {
                text += std::format ("{:02X} ", b);
            }

            log << std::format ("STOP qt={} ({:.2f}) arrived={} stayed={} reads={} firstRead=+{} firstValid=+{} angleAtRead={:.4f} angleAtArrival={:.4f} bits={} phasesAtRead={:04b} bytes={}\n",
                stop.qt, stop.qt / 4.0, stop.arrived, now - stop.arrived, stop.reads,
                stop.reads != 0 ? stop.firstRead - stop.arrived : 0, stop.firstValid != 0 ? stop.firstValid - stop.arrived : 0,
                stop.angleRead,
                stop.bits != 0 ? std::fmod (stop.angleRead - (double) (stop.firstRead - stop.arrived) / 4.0 / (double) stop.bits + 4.0, 1.0) : -1.0,
                stop.bits, stop.phasesRead, text);
        };

        stop.qt = lines.GetQuarterTrack();

        while (cpu.GetTotalCycles() < kBudget)
        {
            Word      pc     = cpu.GetPC();
            Byte      op     = bus.ReadByte (pc);
            Word      addr   = GetOperandAddress (bus, cpu, pc);
            int       before = lines.GetQuarterTrack();
            bool      isIo   = (addr & 0xFFF0) == 0xC0E0;
            int       sw     = addr & 0x0F;
            uint64_t  now    = 0;

            machine.GetRunner().StepOne();

            now = cpu.GetTotalCycles();

            if (!isIo)
            {
                sw = -1;
            }

            if (sw >= 0 && sw < 8)
            {
                phases = (sw & 1) != 0 ? (Byte) (phases | (1 << (sw >> 1))) : (Byte) (phases & ~(1 << (sw >> 1)));
                log << std::format ("PHASE {} {} at {} phases={:04b} pc={:04X}\n", sw >> 1, (sw & 1) != 0 ? "on" : "off", now, phases, pc);
            }
            else if (sw == 8 || sw == 9)
            {
                if (motor != (sw == 9))
                {
                    log << std::format ("MOTOR {} at {} pc={:04X}\n", sw == 9 ? "on" : "off", now, pc);
                }

                motor = sw == 9;
            }
            else if (sw == 0x0E || sw == 0x0F)
            {
                q7 = sw == 0x0F;
            }
            else if (sw == 0x0C && !q7)
            {
                Byte  value = op == 0xBD || op == 0xAD || op == 0xB9 || op == 0xB1 ? cpu.GetA() : op == 0xAE || op == 0xBE ? cpu.GetX() : op == 0xAC || op == 0xBC ? cpu.GetY() : 0;



                if (stop.reads == 0)
                {
                    stop.firstRead  = now;
                    stop.angleRead  = disk.GetDrive (0).GetEngine().GetAngle();
                    stop.bits       = disk.GetDrive (0).GetEngine().GetCurrentTrackBits();
                    stop.phasesRead = phases;
                }

                stop.reads++;

                if ((value & 0x80) != 0 && stop.bytes.size() < kKeep)
                {
                    stop.firstValid = stop.bytes.empty() ? now : stop.firstValid;
                    stop.bytes.push_back (value);
                }
            }

            if (lines.GetQuarterTrack() != before)
            {
                closeStop (now);
                log << std::format ("MOVE {} -> {} at {} phases={:04b} pc={:04X} op={:02X} {:02X} {:02X} x={:02X} y={:02X}\n", before, lines.GetQuarterTrack(), now, phases, pc,
                                    op, bus.ReadByte ((Word) (pc + 1)), bus.ReadByte ((Word) (pc + 2)), cpu.GetX(), cpu.GetY());
                recalibrations += lines.GetQuarterTrack() == 0 ? 1 : 0;
                stop            = Stop {};
                stop.qt         = lines.GetQuarterTrack();
                stop.arrived    = now;
            }
        }

        closeStop (cpu.GetTotalCycles());
        log << std::format ("END pc={:04X} qt={} motor={}\n", cpu.GetPC(), lines.GetQuarterTrack(), lines.IsMotorOn());
        log << std::format ("SUMMARY machine={} arrivalsAtTrack0={} text0400={:02X}\n", model, recalibrations, bus.ReadByte (0x0400));

        for (int qt = 0; qt <= Disk2Drive::kMaxQuarterTrack; qt++)
        {
            if (disk.GetDrive (0).GetVisitCount (qt) != 0)
            {
                log << std::format ("VISITS qt={} count={}\n", qt, disk.GetDrive (0).GetVisitCount (qt));
            }
        }
    }

#endif
};
