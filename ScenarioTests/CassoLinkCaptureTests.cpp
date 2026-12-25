#include "Pch.h"

#include "CaptureBootHelper.h"
#include "EhmTestHelper.h"
#include "FixtureProvider.h"
#include "GuestSession.h"
#include "TestMachine.h"
#include "CassoLink/Session/CassoLinkCapture.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCaptureScenarioTests
//
//  Apple's DOS 3.2 and an RDOS disk, on WOZ images of real disks, captured
//  raw over the link from an emulated //c, and a real //c's saved reads of
//  DOS 3.2.1. The disks are CiderPress II's samples, fetched by
//  scripts/FetchCiderPressTestFiles.ps1. A capture is a few tracks, and the
//  others are the image's.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkCaptureScenarioTests)
{
public:

    //  The fixture with tracks `first` to `last` from a capture has the
    //  sectors the fixture has. Returns the WOZ with the captured tracks.
    static std::vector<Byte>  CaptureAndCompare (const char * fixture, int first, int last, CaptureBootHelper::Tracks & outTracks)
    {
        FixtureProvider     fixtures;
        std::vector<Byte>   source;
        std::vector<Byte>   woz;
        std::vector<Byte>   expected;
        std::vector<Byte>   got;
        DiskImage           original;
        SectorDecodeReport  sourceReport;
        SectorDecodeReport  captureReport;
        int                 sectors       = 0;



        AssertSucceeded (fixtures.OpenFixture (fixture, source), L"Run scripts/FetchCiderPressTestFiles.ps1");
        AssertSucceeded (WozLoader::Load (source, original));

        CaptureBootHelper::CaptureTracks (original, first, last, 0, outTracks);

        for (int track = first; track <= last; track++)
        {
            Assert::IsTrue (outTracks.streams.contains ((track - first) * CaptureBootHelper::kQuarters), std::format (L"track {} is in the capture", track).c_str());
        }

        woz = CaptureBootHelper::ReplaceTracks (original, outTracks);

        AssertSucceeded (VolumeImage::Load (source, "source.woz", expected, sourceReport));
        AssertSucceeded (VolumeImage::Load (woz, "capture.woz", got, captureReport));

        for (int track = first; track <= last; track++)
        {
            sectors += std::popcount (sourceReport.GetCoverage (track));
            Assert::AreEqual ((int) sourceReport.GetCoverage (track), (int) captureReport.GetCoverage (track), std::format (L"track {} has every sector the disk has", track).c_str());
        }

        Assert::IsTrue (sectors > 0,     L"The tracks captured have sectors");
        Assert::IsTrue (expected == got, L"The capture decodes to the disk's sectors");

        return woz;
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
    //  the disk from about a fifth of the reads. Checked on the boot tracks,
    //  the catalog's track 17, the last track, and track 20, which isn't
    //  plain: it has an address field of an earlier format before sector 0.
    TEST_METHOD (Dos321SavedReads_PlainTracksFromThreeReads_HaveEverySector)
    {
        static constexpr int     kDiskTracks = 35;
        static constexpr int     kTracks[]   = { 0, 1, 2, 17, 20, 34 };
        static constexpr int     kNotPlain   = 20;
        static constexpr size_t  kSavedReads = 625;
        static constexpr size_t  kTrackBytes = ThirteenSectorCodec::kSectorsPerTrack * ThirteenSectorCodec::kSectorByteSize;

        FixtureProvider                          fixtures;
        std::vector<Byte>                        disk;
        std::vector<Byte>                        sectors;
        std::vector<CassoLinkCapture::Position>  saved;
        std::vector<CassoLinkCapture::Position>  positions;
        CassoLinkCapture::Result                 result;
        DiskImage                                image;
        SectorDecodeReport                       report;
        size_t                                   reads = 0;



        AssertSucceeded (fixtures.OpenFixture ("CiderPress/dos32/3.2.1-master.d13", disk), L"Run scripts/FetchCiderPressTestFiles.ps1");
        AssertSucceeded (CassoLinkCapture::ParseReads (LoadDos321Reads(), saved));
        Assert::AreEqual ((size_t) kDiskTracks, saved.size(), L"A position a track");

        for (const CassoLinkCapture::Position & position : saved)
        {
            reads += position.reads.size();
        }

        Assert::AreEqual (kSavedReads, reads, L"The capture's reads");

        for (int track : kTracks)
        {
            CassoLinkCapture::Position  position = saved[(size_t) track];
            bool                        isPlain  = CassoLinkCapture::IsPlainTrack (position);

            Assert::AreEqual (track != kNotPlain, isPlain, std::format (L"track {} is plain", track).c_str());

            if (isPlain)
            {
                position.reads.resize  (CassoLinkCapture::kWholeReads);
                position.delays.resize (CassoLinkCapture::kWholeReads);
            }

            positions.push_back (std::move (position));
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, (kDiskTracks - 1) * 4, "2026-12-21T00:00:00Z", 2, result));
        AssertSucceeded (WozLoader::Load (result.woz, image));

        ThirteenSectorCodec::Denibblize (image, sectors, report);

        for (int track : kTracks)
        {
            size_t  at = (size_t) track * kTrackBytes;

            Assert::AreEqual ((int) ThirteenSectorCodec::kAllSectors, (int) (report.GetCoverage (track) & ThirteenSectorCodec::kAllSectors), std::format (L"every sector of track {} decodes", track).c_str());
            Assert::IsTrue   (std::equal (disk.begin() + (ptrdiff_t) at, disk.begin() + (ptrdiff_t) (at + kTrackBytes), sectors.begin() + (ptrdiff_t) at), std::format (L"track {} has the disk's bytes", track).c_str());
        }
    }


    //  A ][+ with the 13-sector boot ROM on its Disk II card.
    static void  UseThirteenSectorRom (MachineConfig & config)
    {
        FixtureProvider  fixtures;



        for (SlotConfig & slot : config.slots)
        {
            if (slot.slot == BootProbe::kDiskSlot)
            {
                slot.rom             = BootCheck::kRom13;
                slot.resolvedRomPath = (std::filesystem::path (fixtures.GetRoot()) / BootCheck::kRom13).string();
            }
        }
    }


    //  A 13-sector disk's tracks are plain, so each is read kWholeReads times
    //  and no more. The boot tracks are captured, and the disk boots with
    //  them.
    TEST_METHOD (Dos32Master_BootTracksAreCapturedAsPlain_AndBoot)
    {
        static constexpr int  kLast = 2;

        CaptureBootHelper::Tracks  tracks;
        std::vector<Byte>          woz = CaptureAndCompare ("CiderPress/woz/dos32master_2.woz", 0, kLast, tracks);
        TestMachine                machine ("Apple2Plus", UseThirteenSectorRom);



        Assert::AreEqual ((kLast + 1) * CassoLinkCapture::kWholeReads, tracks.reads, L"Each track is read as a plain one");
        Assert::IsTrue   (CaptureBootHelper::Boot (woz, machine) == BootVerdict::Booted, L"The disk boots with the captured tracks");
    }


    //  RDOS's address fields begin D4 AA B7.
    TEST_METHOD (RdosGame_ATrackIsCapturedWithEverySector)
    {
        static constexpr int  kTrack = 1;

        CaptureBootHelper::Tracks  tracks;



        CaptureAndCompare ("CiderPress/rdos/rdos3-rss-save.woz", kTrack, kTrack, tracks);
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
    //  and the text screen's first byte. Fails when either of the first two isn't set.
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



        Assert::IsTrue (GetEnvironmentVariableW (L"CASSO_TRACE_WOZ", image,  MAX_PATH) != 0, L"Set CASSO_TRACE_WOZ to the image to trace");
        Assert::IsTrue (GetEnvironmentVariableW (L"CASSO_TRACE_DIR", folder, MAX_PATH) != 0, L"Set CASSO_TRACE_DIR to the folder for trace.txt");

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
};
