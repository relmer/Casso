#include "Pch.h"

#include "EhmTestHelper.h"
#include "EmulatorLink.h"
#include "FastGuestRig.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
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
//  The scenarios with a fault on the line, a late reply, and a key on an idle
//  link run with the suite. The rest are on demand only. The pauses, in
//  milliseconds, come from the environment, and the reply and split pauses
//  start once the bootstrap is done:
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

    //  A fault on the next packet of `command`, and a file operation that sends
    //  it. Each fault ends in one request sent again, and with a resync ahead
    //  of it, except for a sector damaged with its length intact, which the
    //  program sends a NAK for.
    struct FaultCase
    {
        const char  * what       = nullptr;
        Byte          command    = 0;
        const char  * fault      = nullptr;
        bool          isWrite    = false;
        bool          isResynced = true;
        size_t        resends    = 1;
        size_t        naks       = 0;
    };

    //  A fault in a request and in a sector sent for a write (US1 scenario 3).
    static void  RunFaults (const char * machineId)
    {
        static constexpr FaultCase  kCases[] =
        {
            { "the start byte of a request lost",       CassoLinkCodec::kReadSectors,   "pc:drop@0"   },
            { "a length byte of a request damaged",     CassoLinkCodec::kReadSectors,   "pc:flip@1"   },
            { "the command byte of a request lost",     CassoLinkCodec::kReadSectors,   "pc:drop@3"   },
            { "a payload byte of a request damaged",    CassoLinkCodec::kReadSectors,   "pc:flip@6"   },
            { "a payload byte of a request lost",       CassoLinkCodec::kReadSectors,   "pc:drop@6"   },
            { "a payload byte of a write lost",         CassoLinkCodec::kWriteSectors,  "pc:drop@6",   true },
            { "a byte of a sector damaged",             CassoLinkCodec::kSectorNibbles, "pc:flip@100", true, false, 0, 1 },
            { "a byte of a sector lost",                CassoLinkCodec::kSectorNibbles, "pc:drop@100", true },
            { "the start byte of a sector lost",        CassoLinkCodec::kSectorNibbles, "pc:drop@0",   true },
        };

        FastGuestRig              rig     (FastGuestRig::Options { machineId });
        FilePayload               written = EmulatorLink::MakeBinary (3000, 5);
        std::vector<std::string>  names;
        size_t                    from    = 0;
        int                       applied = 0;



        written.type = Dos33Volume::kTypeBinary;

        auto  catalog = rig.session->Enumerate (2, FilePath());

        Assert::IsTrue (rig.Await ("catalog", catalog), rig.Widen (rig.Report()).c_str());
        names = EmulatorLink::GetNames (catalog->listing);
        Assert::IsFalse (names.empty(), rig.Widen ("drive 2 has files").c_str());

        for (const FaultCase & each : kCases)
        {
            std::string  what = std::format ("{} ({})", each.what, each.fault);



            from    = rig.sink.GetLineCount();
            applied = rig.streams.faults->applied.load();
            rig.streams.faults->Damage (each.command, each.fault);

            if (each.isWrite)
            {
                Assert::IsTrue (rig.Await (what, rig.session->WriteFile (2, FilePath::Parse ("COPIED"), written)), rig.Widen (rig.Report() + DescribeLines (rig, from)).c_str());
            }
            else
            {
                Assert::IsTrue (rig.Await (what, rig.session->ReadDisk (2, FastGuestRig::kD2Image, false)), rig.Widen (rig.Report() + DescribeLines (rig, from)).c_str());
            }

            Assert::AreEqual (applied + 1, rig.streams.faults->applied.load(), rig.Widen (what + ": applied").c_str());
            Assert::AreEqual (each.isResynced, rig.sink.CountLines (from, "> Resync") != 0, rig.Widen (what + ": resyncs" + DescribeLines (rig, from)).c_str());
            Assert::AreEqual (each.resends, rig.sink.CountLines (from, "* Resent a request"), rig.Widen (what + ": requests sent again" + DescribeLines (rig, from)).c_str());
            Assert::AreEqual (each.naks, rig.sink.CountLines (from, "* Resent track"), rig.Widen (what + ": sectors sent again" + DescribeLines (rig, from)).c_str());

            if (each.isWrite)
            {
                auto  back = rig.session->ReadFile (2, FilePath::Parse ("COPIED"));

                Assert::IsTrue (rig.Await (what + ", read back", back), rig.Widen (rig.Report()).c_str());
                Assert::IsTrue (back->file.bytes == written.bytes, rig.Widen (what + ": the file read back").c_str());
                Assert::IsTrue (rig.Await (what + ", deleted", rig.session->Delete (2, FilePath::Parse ("COPIED"))), rig.Widen (rig.Report()).c_str());
            }
            else
            {
                Assert::IsTrue (rig.fileIo.files[FastGuestRig::kD2Image] == FastGuestRig::ReadFixture(), rig.Widen (what + ": the image is the disk's").c_str());
            }
        }

        rig.Log (rig.Report());
    }

    //  A reply read by the PC only after its timeout and a resync is used, and
    //  the request isn't sent again (US1 scenario 4). A second resync can follow
    //  on an Apple //e: with the motor on through the wait, the emulated drive
    //  runs all of the wait's cycles at the next track's first access, which at
    //  Maximum speed can take longer than the timeout.
    static void  RunLateReply (const char * machineId)
    {
        static constexpr DWORD  kLateMs = CassoLinkHost::kReplyMs + CassoLinkHost::kResyncMs / 2;

        FastGuestRig  rig  (FastGuestRig::Options { machineId });
        size_t        from = rig.sink.GetLineCount();



        rig.streams.faults->DelayReply (CassoLinkCodec::kReadSectors, kLateMs);

        Assert::IsTrue (rig.Await ("read disk", rig.session->ReadDisk (2, FastGuestRig::kD2Image, false)), rig.Widen (rig.Report() + DescribeLines (rig, from)).c_str());
        Assert::AreEqual (1, rig.streams.faults->applied.load(), rig.Widen ("the reply is delayed").c_str());
        Assert::IsTrue (rig.sink.CountLines (from, "> Resync") != 0, rig.Widen ("a resync" + DescribeLines (rig, from)).c_str());
        Assert::AreEqual<size_t> (0, rig.sink.CountLines (from, "* Resent"), rig.Widen ("nothing is sent again" + DescribeLines (rig, from)).c_str());
        Assert::AreEqual<size_t> ((size_t) NibbleFormat::kTrackCount, rig.sink.CountLines (from, "> Read sectors"), rig.Widen ("one request a track" + DescribeLines (rig, from)).c_str());
        Assert::IsTrue (rig.fileIo.files[FastGuestRig::kD2Image] == FastGuestRig::ReadFixture(), rig.Widen ("the image is the disk's").c_str());
    }

    //  F on an idle link starts a Full Send, and V and Q during it change the
    //  verified reads and end it (US1 scenario 5). The link has been quiet for
    //  long enough to have had its idle resyncs.
    static void  RunIdleKeys (const char * machineId)
    {
        static constexpr DWORD  kQuietMs  = 5000;
        static constexpr DWORD  kKeyMs    = 1000;
        static constexpr DWORD  kEndMs    = 60 * 1000;
        static constexpr DWORD  kPromptMs = 500;

        FastGuestRig                    rig  (FastGuestRig::Options { machineId });
        std::shared_ptr<LinkOperation>  send;
        size_t                          from = rig.sink.GetLineCount();



        Sleep (kQuietMs);
        Assert::IsTrue (rig.sink.CountLines (from, "> Resync") != 0, rig.Widen ("an idle link gets a resync" + DescribeLines (rig, from)).c_str());
        Assert::IsTrue (rig.session->GetState() == LinkState::Ready, rig.Widen ("an idle link stays connected" + DescribeLines (rig, from)).c_str());

        from = rig.sink.GetLineCount();
        rig.pressedKey = 'F';
        Assert::IsTrue (rig.sink.WaitForLine (from, "< Key: F", kKeyMs), rig.Widen ("F is sent" + DescribeLines (rig, from)).c_str());

        //  The Full Send's first screen waits for a key; Space starts it.
        Assert::IsTrue (rig.sink.WaitForLine (from, "> Wait for", kEndMs), rig.Widen ("the Full Send starts" + DescribeLines (rig, from)).c_str());
        send = rig.sink.GetLastQueued();
        Assert::IsTrue (send != nullptr, rig.Widen ("F queues a Full Send").c_str());

        //  A key before the prompt is on the screen is dropped.
        Sleep (kPromptMs);
        rig.pressedKey = ' ';
        Assert::IsTrue (rig.sink.WaitForLine (from, "> Read sectors", kEndMs), rig.Widen ("Space starts the reads" + DescribeLines (rig, from)).c_str());

        from = rig.sink.GetLineCount();
        rig.pressedKey = 'V';
        Assert::IsTrue (rig.sink.WaitForLine (from, "< Key: V", kEndMs), rig.Widen ("V is sent" + DescribeLines (rig, from)).c_str());

        rig.pressedKey = 'Q';
        Assert::IsTrue (rig.sink.WaitForLine (from, "< Key: Q", kEndMs), rig.Widen ("Q is sent" + DescribeLines (rig, from)).c_str());
        Assert::IsTrue (rig.sink.WaitForDone (send, kEndMs), rig.Widen ("Q ends the Full Send" + DescribeLines (rig, from)).c_str());
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_CANCELLED), send->result, rig.Widen (send->message).c_str());
        Assert::AreEqual<size_t> (0, rig.sink.CountLines (from, "* Resent"), rig.Widen ("no request is lost to a key" + DescribeLines (rig, from)).c_str());
        Assert::IsTrue (rig.Await ("catalog", rig.session->Enumerate (2, FilePath())), rig.Widen ("the link goes on after the Full Send").c_str());
    }

    //  The link's trace from `from` on, for a failure: the milliseconds and
    //  text of the lines next to each resync and resend, and of the last lines.
    static std::string  DescribeLines (FastGuestRig & rig, size_t from)
    {
        static constexpr size_t  kLastLines = 25;
        static constexpr size_t  kNear      = 6;

        std::lock_guard<std::mutex>       guard (rig.sink.lock);
        const std::vector<std::string>  & lines = rig.sink.lines;
        std::set<size_t>                  shown;
        std::string                       text  = "\n";



        for (size_t i = from; i < lines.size(); i++)
        {
            if (lines[i] == "> Resync" || lines[i].starts_with ("* Resent") || i + kLastLines >= lines.size())
            {
                for (size_t at = i - std::min (i, kNear); at < std::min (i + kNear, lines.size()); at++)
                {
                    shown.insert (at);
                }
            }
        }

        for (size_t i : shown)
        {
            text += std::format ("{} {} {}\n", i, rig.sink.times[i] - rig.sink.times[0], lines[i]);
        }

        return text;
    }



    TEST_METHOD (OnDemand_FastGuest_LoadsEachPageOnce_OnAnApple2eEnhanced)  { LoadPages ("Apple2eEnhanced", false); }
    TEST_METHOD (OnDemand_FastGuest_LoadsEachPageOnce_OnAnApple2c)          { LoadPages ("Apple2c",         false); }
    TEST_METHOD (OnDemand_FastGuest_LoadsEachPageOnce_OnAnApple2cPlus)      { LoadPages ("Apple2cPlus",     false); }
    TEST_METHOD (OnDemand_FastGuest_LoadsEachPageOnce_OverAnUthernet)       { LoadPages ("Apple2eEnhanced", true);  }

    TEST_METHOD (OnDemand_NormalGuest_FullSendSpeed_WithFastFloppies)       { MeasureFullSend ("Apple2eEnhanced", false, true);  }
    TEST_METHOD (OnDemand_NormalGuest_FullSendSpeed_WithNoFastFloppies)     { MeasureFullSend ("Apple2eEnhanced", false, false); }

    TEST_METHOD (OnDemand_FastGuest_LinksOverTcp_OnAnApple2eEnhanced) { RunOperations ("Apple2eEnhanced"); }
    TEST_METHOD (OnDemand_FastGuest_LinksOverTcp_OnAnApple2c)         { RunOperations ("Apple2c"); }

    TEST_METHOD (FastGuest_ADamagedOrLostByte_IsRecovered_OnAnApple2eEnhanced) { RunFaults ("Apple2eEnhanced"); }
    TEST_METHOD (FastGuest_ADamagedOrLostByte_IsRecovered_OnAnApple2c)         { RunFaults ("Apple2c"); }
    TEST_METHOD (FastGuest_ALateReply_IsUsed_OnAnApple2eEnhanced)              { RunLateReply ("Apple2eEnhanced"); }
    TEST_METHOD (FastGuest_ALateReply_IsUsed_OnAnApple2c)                      { RunLateReply ("Apple2c"); }
    TEST_METHOD (FastGuest_KeysOnAnIdleLink_AreSentAtOnce_OnAnApple2eEnhanced) { RunIdleKeys ("Apple2eEnhanced"); }
    TEST_METHOD (FastGuest_KeysOnAnIdleLink_AreSentAtOnce_OnAnApple2c)         { RunIdleKeys ("Apple2c"); }
};
