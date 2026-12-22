#include "Pch.h"

#include "EhmTestHelper.h"
#include "EmulatorLink.h"
#include "FastGuestRig.h"
#include "CassoLink/CassoLinkCodec.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFastGuestTests
//
//  The link as it runs between Casso Explorer and a Casso at Maximum speed:
//  the Apple runs on a separate thread as fast as the PC allows, its serial
//  port listening on loopback TCP, and the session connects to it, so the two
//  run on separate clocks. The PC pauses between operations and, optionally,
//  before each reply, and can split each write in two, as a slow PC or a
//  socket may.
//
//  On demand only. The pauses, in milliseconds, come from the environment,
//  and the reply and split pauses start once the bootstrap is done:
//
//      CASSO_FAST_GUEST_GAP_MS     between operations (default 150)
//      CASSO_FAST_GUEST_REPLY_MS   before each write that follows a read
//      CASSO_FAST_GUEST_SPLIT_MS   between the halves of each write
//      CASSO_FAST_GUEST_LOG        a file each run's timings are appended to
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkFastGuestTests)
{
public:

    static constexpr DWORD         kFullSendMs = 8 * 60 * 1000;
    static constexpr DWORD         kPollMs     = 50;
    static constexpr const char *  kFolder     = "C:\\Box";

    //  Drive 2's catalog, a file read, a file written and read back, and the
    //  whole disk read, each operation waited on and logged.
    static void  RunOperations (const char * machineId)
    {
        FastGuestRig              rig    (FastGuestRig::Options { machineId });
        FilePayload               copied = EmulatorLink::MakeBinary (3000, 5);
        std::vector<std::string>  names;
        bool                      passed = true;
        std::string               report;



        copied.type = Dos33Volume::kTypeBinary;

        auto  catalog = rig.session->Enumerate (2, FilePath());

        passed = rig.Await ("catalog", catalog) && passed;
        names  = EmulatorLink::GetNames (catalog->listing);

        if (!names.empty())
        {
            passed = rig.Await ("get", rig.session->ReadFile (2, FilePath::Parse (names[0]))) && passed;
        }

        passed = rig.Await ("put", rig.session->WriteFile (2, FilePath::Parse ("COPIED"), copied)) && passed;

        auto  back = rig.session->ReadFile (2, FilePath::Parse ("COPIED"));

        passed = rig.Await ("get back", back) && passed;
        passed = passed && back->file.bytes == copied.bytes;
        passed = rig.Await ("delete", rig.session->Delete (2, FilePath::Parse ("COPIED"))) && passed;
        passed = rig.Await ("read disk", rig.session->ReadDisk (2, FastGuestRig::kD2Image, false)) && passed;
        passed = passed && rig.fileIo.files.contains (FastGuestRig::kD2Image);

        report = rig.Report();
        rig.Log (report);
        Assert::IsTrue (passed, TextEncoding::NarrowToWide (report).c_str());
    }

    //  A //c Plus's internal drive is a 3.5-inch drive, so it has a volume in
    //  it, and its 5.25-inch disk is in the drive on the disk port. The rig's
    //  Uthernet II needs a volume too.
    static FastGuestRig::Options  MakeOptions (const char * machineId, bool isPaced, bool isUthernet)
    {
        static constexpr size_t  kVolumeBytes = 1600 * 512;

        FastGuestRig::Options  options { machineId, isPaced, isUthernet };



        if (isUthernet || std::string (machineId) == "Apple2cPlus")
        {
            options.volume.assign (kVolumeBytes, 0);
            AssertSucceeded (ProDosSkeleton::Write (options.volume, "RIG"));
            options.disk = FastGuestRig::ReadFixture();
        }

        return options;
    }

    //  The program's load with the machine at Maximum speed: after Load
    //  program, each page is one write, in order, and no page is sent twice,
    //  so the shim stored each one on the first attempt.
    static void  LoadPages (const char * machineId, bool isUthernet)
    {
        static constexpr size_t  kLoadBytes  = 7;     // Load program, whose payload is the page count
        static constexpr size_t  kCountAt    = 5;
        static constexpr size_t  kCommandAt  = 3;
        static constexpr size_t  kPageAt     = 5;     // the page number, in the track field
        static constexpr size_t  kPageBytes  = 266;   // the envelope, the page number twice, 256 bytes, the CRC, and the check byte

        FastGuestRig                          rig     (MakeOptions (machineId, false, isUthernet));
        std::vector<FastGuestRig::LineWrite>  writes  = rig.streams.log->GetWrites();
        size_t                                loads   = 0;
        size_t                                first   = 0;
        size_t                                pages   = 0;
        size_t                                sent    = 0;
        double                                seconds = 0.0;



        for (size_t i = 0; i < writes.size(); i++)
        {
            if (writes[i].count == kLoadBytes && writes[i].head[kCommandAt] == CassoLinkCodec::kLoadProgram)
            {
                loads++;
                first = i + 1;
                pages = writes[i].head[kCountAt];
            }

            sent += (writes[i].count == kPageBytes && writes[i].head[kCommandAt] == CassoLinkCodec::kSectorData) ? 1 : 0;
        }

        Assert::AreEqual<size_t> (1, loads, rig.Widen ("the program is loaded once").c_str());
        Assert::IsTrue (pages != 0 && first + pages <= writes.size(), rig.Widen ("each page is sent").c_str());

        for (size_t page = 0; page < pages; page++)
        {
            const FastGuestRig::LineWrite  & write = writes[first + page];



            Assert::AreEqual<size_t> (kPageBytes, write.count, rig.Widen (std::format ("page {} is one write", page)).c_str());
            Assert::AreEqual<size_t> (page, write.head[kPageAt], rig.Widen (std::format ("page {} is sent once", page)).c_str());
        }

        Assert::AreEqual (pages, sent, rig.Widen ("no page is sent again").c_str());

        seconds = (double) std::max<ULONGLONG> (writes[first + pages - 1].ms - writes[first].ms, 1) / 1000.0;

        rig.Log (std::format ("{}{}: {} pages, each one write and one attempt, in {:.0f} ms at x{:.1f}\n",
                              machineId, isUthernet ? " over an Uthernet II" : "", pages, seconds * 1000.0,
                              (double) (writes[first + pages - 1].cycles - writes[first].cycles) / ((double) rig.machine.GetConfig().clockSpeed * seconds)));
    }

    //  A Full Send of the disks in drives 1 and 2, with the machine at Normal
    //  speed and Casso's fast floppies on or off: the machine's speed over the
    //  send, and the share of its cycles that ran at Maximum speed.
    static void  MeasureFullSend (const char * machineId, bool isUthernet, bool hasFastFloppy)
    {
        FastGuestRig::Options           options    = MakeOptions (machineId, true, isUthernet);
        std::shared_ptr<LinkOperation>  send;
        FullSendSnapshot                snapshot;
        ULONGLONG                       began      = 0;
        ULONGLONG                       elapsed    = 0;
        uint64_t                        fromCycles = 0;
        uint64_t                        fromTurbo  = 0;
        uint64_t                        ran        = 0;
        double                          speed      = 0.0;
        size_t                          disks      = 0;



        options.hasFastFloppy = hasFastFloppy;

        FastGuestRig  rig (options);

        disks = isUthernet ? 1 : 2;
        send  = rig.session->FullSend (kFolder, "", "");
        rig.session->PressFullSendKey (CassoLinkCodec::kKeySpace);

        began      = GetTickCount64();
        fromCycles = rig.cycles.load();
        fromTurbo  = rig.turboCycles.load();

        do
        {
            Sleep (kPollMs);
            snapshot = rig.session->GetFullSendStatus().GetSnapshot();
        }
        while (snapshot.disks.size() < disks && GetTickCount64() - began < kFullSendMs && !rig.sink.WaitForDone (send, 0));

        elapsed = GetTickCount64() - began;
        speed   = rig.GetSpeedMultiple (began, fromCycles);
        ran     = rig.cycles.load() - fromCycles;

        rig.Log (std::format ("{}{}: Full Send of {} disks at Normal speed, fast floppies {}: {} ms at x{:.2f}, {:.0f}% of the cycles at Maximum speed\n",
                              machineId, isUthernet ? " over an Uthernet II" : "", snapshot.disks.size(), hasFastFloppy ? "on" : "off", elapsed, speed,
                              100.0 * (double) (rig.turboCycles.load() - fromTurbo) / (double) ran));

        Assert::IsTrue (snapshot.disks.size() >= disks, rig.Widen ("each drive's disk is sent").c_str());

        rig.session->PressFullSendKey (CassoLinkCodec::kKeyQuit);
        Assert::IsTrue (rig.sink.WaitForDone (send, kFullSendMs), rig.Widen ("Q ends the Full Send").c_str());
    }

    TEST_METHOD (OnDemand_FastGuest_LoadsEachPageOnce_OnAnApple2eEnhanced)  { LoadPages ("Apple2eEnhanced", false); }
    TEST_METHOD (OnDemand_FastGuest_LoadsEachPageOnce_OnAnApple2c)          { LoadPages ("Apple2c",         false); }
    TEST_METHOD (OnDemand_FastGuest_LoadsEachPageOnce_OnAnApple2cPlus)      { LoadPages ("Apple2cPlus",     false); }
    TEST_METHOD (OnDemand_FastGuest_LoadsEachPageOnce_OverAnUthernet)       { LoadPages ("Apple2eEnhanced", true);  }

    TEST_METHOD (OnDemand_NormalGuest_FullSendSpeed_WithFastFloppies)       { MeasureFullSend ("Apple2eEnhanced", false, true);  }
    TEST_METHOD (OnDemand_NormalGuest_FullSendSpeed_WithNoFastFloppies)     { MeasureFullSend ("Apple2eEnhanced", false, false); }

    TEST_METHOD (OnDemand_FastGuest_LinksOverTcp_OnAnApple2eEnhanced) { RunOperations ("Apple2eEnhanced"); }
    TEST_METHOD (OnDemand_FastGuest_LinksOverTcp_OnAnApple2c)         { RunOperations ("Apple2c"); }
};
