#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../Inspector/RepairFixtures.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "VirtualTimeRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFastGuestMatrixTests
//
//  The link between Casso Explorer and an Apple that runs faster than its
//  clock, with the PC and the Apple on one virtual clock (VirtualTimeRig). A
//  cell of the matrix is an Apple, the PC's delay before each reply, its
//  pause between the halves of each write, the gap between operations, and
//  the Apple's speed: 1 MHz, a multiple of it, or a multiple only while the
//  floppy drive is in use, as with fast floppies.
//
//  Each cell reads a catalog, writes a file, reads it back, deletes it, and
//  reads the whole disk, and every result is checked. The other tests have a
//  fault on the line, a late reply, and keys on an idle link.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkFastGuestMatrixTests)
{
public:

    static constexpr double        kHalfSpeed  = 50.0;
    static constexpr double        kFullSpeed  = 100.0;
    static constexpr uint64_t      kGapMs      = 150;
    static constexpr uint64_t      kIdleMs     = 1500;
    static constexpr DWORD         kSilentMs   = 1000;
    static constexpr size_t        kMaxThreads = 16;
    static constexpr size_t        kFileBytes  = 3000;
    static constexpr Byte          kFileSeed   = 5;
    static constexpr const char *  kIIe        = "Apple2eEnhanced";
    static constexpr const char *  kIIc        = "Apple2c";
    static constexpr const char *  kCopied     = "COPIED";

    struct Speed
    {
        const char  * text          = nullptr;
        double        multiple      = 1.0;
        bool          followsFloppy = false;
    };

    struct Cell
    {
        const char  * machineId = nullptr;
        DWORD         replyMs   = 0;
        DWORD         splitMs   = 0;
        DWORD         gapMs     = 0;
        Speed         speed;
    };

    static VirtualTimeRig::Options  MakeOptions (const char * machineId)
    {
        VirtualTimeRig::Options  options;



        options.machineId = machineId;
        options.disk      = RepairFixtures::MakeDos33();

        return options;
    }

    static FilePayload  MakeBinary()
    {
        FilePayload  payload;



        payload.bytes.resize (kFileBytes);

        for (size_t i = 0; i < kFileBytes; i++)
        {
            payload.bytes[i] = (Byte) (kFileSeed + i * 13);
        }

        payload.type           = Dos33Volume::kTypeBinary;
        payload.loadAddress    = 0x2000;
        payload.hasLoadAddress = true;

        return payload;
    }

    static std::string  Describe (const Cell & cell)
    {
        return std::format ("{}, reply {} ms, split {} ms, gap {} ms, {}", cell.machineId, cell.replyMs, cell.splitMs, cell.gapMs, cell.speed.text);
    }

    //  A failure's text, with the operation's result and the trace.
    static std::string  DescribeFailure (const VirtualTimeRig & rig, const std::string & what, const LinkOperation & operation)
    {
        return std::format ("{}: {:08X} {}{}", what, (uint32_t) operation.result, operation.message, rig.Describe (0));
    }

    //  The cell's operations. The text is empty when each has succeeded with
    //  the right result.
    static std::string  RunCell (const Cell & cell, bool skipsPolls = true, std::vector<std::string> * outLines = nullptr)
    {
        VirtualTimeRig::Options  options = MakeOptions (cell.machineId);
        FilePayload              copied  = MakeBinary();



        options.skipsPolls = skipsPolls;

        VirtualTimeRig  rig (std::move (options));

        if (!rig.isReady)
        {
            return "the link isn't ready" + rig.Describe (0);
        }

        rig.line.SetDelays (cell.replyMs, cell.splitMs);
        rig.line.SetSpeed  (cell.speed.multiple, cell.speed.followsFloppy);

        auto  catalog = rig.session->Enumerate (1, FilePath());

        if (!rig.Await (catalog, cell.gapMs) || catalog->listing.entries.empty())
        {
            return DescribeFailure (rig, "catalog", *catalog);
        }

        auto  put = rig.session->WriteFile (1, FilePath::Parse (kCopied), copied);

        if (!rig.Await (put, cell.gapMs))
        {
            return DescribeFailure (rig, "file write", *put);
        }

        auto  back = rig.session->ReadFile (1, FilePath::Parse (kCopied));

        if (!rig.Await (back, cell.gapMs) || back->file.bytes != copied.bytes)
        {
            return DescribeFailure (rig, "read back", *back);
        }

        auto  removal = rig.session->Delete (1, FilePath::Parse (kCopied));

        if (!rig.Await (removal, cell.gapMs))
        {
            return DescribeFailure (rig, "delete", *removal);
        }

        auto  read = rig.session->ReadDisk (1, VirtualTimeRig::kDiskImage, true);

        if (!rig.Await (read, cell.gapMs) || !read->unreadable.empty() || !read->marks.empty() || rig.fileIo.files[VirtualTimeRig::kDiskImage] != rig.ReadMachineDisk())
        {
            return DescribeFailure (rig, std::format ("disk read, {} sectors unreadable, {} marked", read->unreadable.size(), read->marks.size()), *read);
        }

        //  Longer than the program's measure of a silent PC, and shorter than
        //  the time to the first resync of an idle link. A PC as late as that
        //  measure can be silent between its replies.
        rig.RunFor (kIdleMs);

        if (cell.replyMs < kSilentMs && !rig.line.IsPcThere())
        {
            return DescribeFailure (rig, "the PC reported silent on an idle link", *read);
        }

        if (rig.sink.CountLines (0, "* Resent") != 0)
        {
            return DescribeFailure (rig, "a request sent again on a line with no fault", *read);
        }

        if (outLines != nullptr)
        {
            *outLines = rig.sink.lines;
        }

        return std::string();
    }

    //  Every cell of a machine and reply delay. Each cell has a separate
    //  machine and clock, so they run at the same time on several threads.
    static void  RunCells (const char * machineId, DWORD replyMs)
    {
        static constexpr Speed  kSpeeds[] =
        {
            { "1x",                             1.0,        false },
            { "50x",                            kHalfSpeed, false },
            { "100x",                           kFullSpeed, false },
            { "100x while the drive is in use", kFullSpeed, true  },
        };

        std::vector<Cell>          cells;
        std::vector<std::string>   failures;
        std::vector<std::jthread>  threads;
        std::atomic<size_t>        next  = 0;
        size_t                     count = std::clamp<size_t> (std::thread::hardware_concurrency(), 1, kMaxThreads);
        std::string                text;
        std::string                first;



        for (DWORD splitMs : { 0, 20 })
        {
            for (DWORD gapMs : { 150, 1000 })
            {
                for (const Speed & speed : kSpeeds)
                {
                    cells.push_back (Cell { machineId, replyMs, splitMs, gapMs, speed });
                }
            }
        }

        failures.resize (cells.size());

        for (size_t i = 0; i < count; i++)
        {
            threads.emplace_back ([&cells, &failures, &next] ()
            {
                for (size_t at = next++; at < cells.size(); at = next++)
                {
                    failures[at] = RunCell (cells[at]);
                }
            });
        }

        threads.clear();

        for (size_t i = 0; i < cells.size(); i++)
        {
            if (!failures[i].empty())
            {
                text  += "FAILED CELL " + Describe (cells[i]) + ": " + failures[i].substr (0, failures[i].find ('\n')) + "\n";
                first  = first.empty() ? failures[i] : first;
            }
        }

        //  Each failed cell, then the first one's trace.
        text += first;

        Assert::IsTrue (text.empty(), TextEncoding::NarrowToWide (text).c_str());
    }

    static void  AssertThat (const VirtualTimeRig & rig, bool condition, const std::string & what, size_t from = 0)
    {
        Assert::IsTrue (condition, TextEncoding::NarrowToWide (condition ? what : rig.options.machineId + ": " + what + rig.Describe (from)).c_str());
    }

    //  The program's load with the Apple at 100 MHz: each page is one write,
    //  in order, and is sent once.
    static void  RunLoad (const char * machineId)
    {
        static constexpr size_t  kLoadBytes = 7;     // Load program, whose payload is the page count
        static constexpr size_t  kCountAt   = 5;
        static constexpr size_t  kCommandAt = 3;
        static constexpr size_t  kPageAt    = 5;     // the page number, in the track field
        static constexpr size_t  kPageBytes = 266;   // the envelope, the page number twice, 256 bytes, the CRC, and the check byte

        VirtualTimeRig::Options  options = MakeOptions (machineId);
        size_t                   loads   = 0;
        size_t                   pages   = 0;
        size_t                   sent    = 0;



        options.loadSpeed = kFullSpeed;

        VirtualTimeRig  rig (std::move (options));

        AssertThat (rig, rig.isReady, "the link is ready");

        for (const VirtualTimeLine::LineWrite & write : rig.line.GetWrites())
        {
            if (write.count == kLoadBytes && write.head[kCommandAt] == CassoLinkCodec::kLoadProgram)
            {
                loads++;
                pages = write.head[kCountAt];
            }

            if (write.count == kPageBytes && write.head[kCommandAt] == CassoLinkCodec::kSectorData)
            {
                AssertThat (rig, write.head[kPageAt] == sent, std::format ("page {} is sent once, in order", sent));
                sent++;
            }
        }

        AssertThat (rig, loads == 1, "the program is loaded once");
        AssertThat (rig, pages != 0 && sent == pages, "each page is one write");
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

    //  A fault in a request and in a sector sent for a write.
    static void  RunFaults (const char * machineId, double multiple)
    {
        static constexpr FaultCase  kCases[] =
        {
            { "the start byte of a request lost",    CassoLinkCodec::kReadSectors,   "pc:drop@0"   },
            { "a length byte of a request damaged",  CassoLinkCodec::kReadSectors,   "pc:flip@1"   },
            { "the command byte of a request lost",  CassoLinkCodec::kReadSectors,   "pc:drop@3"   },
            { "a payload byte of a request damaged", CassoLinkCodec::kReadSectors,   "pc:flip@6"   },
            { "a payload byte of a request lost",    CassoLinkCodec::kReadSectors,   "pc:drop@6"   },
            { "a payload byte of a write lost",      CassoLinkCodec::kWriteSectors,  "pc:drop@6",   true },
            { "a byte of a sector damaged",          CassoLinkCodec::kSectorNibbles, "pc:flip@100", true, false, 0, 1 },
            { "a byte of a sector lost",             CassoLinkCodec::kSectorNibbles, "pc:drop@100", true },
            { "the start byte of a sector lost",     CassoLinkCodec::kSectorNibbles, "pc:drop@0",   true },
        };

        VirtualTimeRig  rig     (MakeOptions (machineId));
        FilePayload     written = MakeBinary();
        size_t          from    = 0;
        int             applied = 0;



        AssertThat (rig, rig.isReady, "the link is ready");
        rig.line.SetSpeed (multiple);
        AssertThat (rig, rig.Await (rig.session->Enumerate (1, FilePath()), kGapMs), "the catalog is read");

        for (const FaultCase & each : kCases)
        {
            std::string  what = std::format ("{} ({})", each.what, each.fault);



            from    = rig.sink.lines.size();
            applied = rig.line.GetFaultsApplied();
            rig.line.Damage (each.command, each.fault);

            if (each.isWrite)
            {
                AssertThat (rig, rig.Await (rig.session->WriteFile (1, FilePath::Parse (kCopied), written), kGapMs), what + ": the file is written", from);
            }
            else
            {
                AssertThat (rig, rig.Await (rig.session->ReadDisk (1, VirtualTimeRig::kDiskImage, false), kGapMs), what + ": the disk is read", from);
            }

            AssertThat (rig, rig.line.GetFaultsApplied() == applied + 1,                                 what + ": applied", from);
            AssertThat (rig, (rig.sink.CountLines (from, "> Resync") != 0) == each.isResynced,           what + ": resyncs", from);
            AssertThat (rig, rig.sink.CountLines (from, "* Resent a request") == each.resends,           what + ": requests sent again", from);
            AssertThat (rig, rig.sink.CountLines (from, "* Resent track") == each.naks,                  what + ": sectors sent again", from);

            if (each.isWrite)
            {
                auto  back = rig.session->ReadFile (1, FilePath::Parse (kCopied));

                AssertThat (rig, rig.Await (back, kGapMs) && back->file.bytes == written.bytes,                    what + ": the file is read back", from);
                AssertThat (rig, rig.Await (rig.session->Delete (1, FilePath::Parse (kCopied)), kGapMs),           what + ": the file is deleted", from);
            }
            else
            {
                AssertThat (rig, rig.fileIo.files[VirtualTimeRig::kDiskImage] == rig.options.disk, what + ": the image is the disk's", from);
            }
        }
    }

    //  A reply read by the PC only after its timeout and a resync is used, and
    //  the request isn't sent again.
    static void  RunLateReply (const char * machineId, double multiple)
    {
        static constexpr DWORD  kLateMs = CassoLinkHost::kReplyMs + CassoLinkHost::kResyncMs / 2;

        VirtualTimeRig  rig  (MakeOptions (machineId));
        size_t          from = rig.sink.lines.size();



        AssertThat (rig, rig.isReady, "the link is ready");
        rig.line.SetSpeed (multiple);
        rig.line.DelayReply (CassoLinkCodec::kReadSectors, kLateMs);

        AssertThat (rig, rig.Await (rig.session->ReadDisk (1, VirtualTimeRig::kDiskImage, false)), "the disk is read", from);
        AssertThat (rig, rig.line.GetFaultsApplied() == 1, "the reply is delayed", from);
        AssertThat (rig, rig.sink.CountLines (from, "> Resync") != 0, "a resync", from);
        AssertThat (rig, rig.sink.CountLines (from, "* Resent") == 0, "nothing is sent again", from);
        AssertThat (rig, rig.sink.CountLines (from, "> Read sectors") == (size_t) NibbleFormat::kTrackCount, "one request a track", from);
        AssertThat (rig, rig.fileIo.files[VirtualTimeRig::kDiskImage] == rig.options.disk, "the image is the disk's", from);
    }

    //  F on an idle link starts a Full Send, and V and Q during it change the
    //  verified reads and end it. The link has been quiet for long enough to
    //  have had its idle resyncs.
    static void  RunIdleKeys (const char * machineId, double multiple)
    {
        static constexpr uint64_t  kQuietMs  = 5000;
        static constexpr uint64_t  kKeyMs    = 1000;
        static constexpr uint64_t  kEndMs    = 60 * 1000;
        static constexpr uint64_t  kPromptMs = 500;

        VirtualTimeRig                  rig  (MakeOptions (machineId));
        std::shared_ptr<LinkOperation>  send;
        size_t                          from = rig.sink.lines.size();



        AssertThat (rig, rig.isReady, "the link is ready");
        rig.line.SetSpeed (multiple);
        rig.RunFor (kQuietMs);
        AssertThat (rig, rig.sink.CountLines (from, "> Resync") != 0, "an idle link gets a resync", from);
        AssertThat (rig, rig.session->GetState() == LinkState::Ready, "an idle link stays connected", from);

        from = rig.sink.lines.size();
        rig.Press ('F');
        AssertThat (rig, rig.WaitForLine (from, "< Key: F", kKeyMs), "F is sent", from);

        //  The Full Send's first screen waits for a key; Space starts it.
        AssertThat (rig, rig.WaitForLine (from, "> Wait for", kEndMs), "the Full Send starts", from);
        AssertThat (rig, !rig.sink.queued.empty(), "F queues a Full Send", from);
        send = rig.sink.queued.back();

        //  A key before the prompt is on the screen is dropped.
        rig.RunFor (kPromptMs);
        rig.Press (' ');
        AssertThat (rig, rig.WaitForLine (from, "> Read sectors", kEndMs), "Space starts the reads", from);

        from = rig.sink.lines.size();
        rig.Press ('V');
        AssertThat (rig, rig.WaitForLine (from, "< Key: V", kEndMs), "V is sent", from);

        rig.Press ('Q');
        AssertThat (rig, rig.WaitForLine (from, "< Key: Q", kEndMs), "Q is sent", from);
        rig.Await (send);
        AssertThat (rig, send->result == HRESULT_FROM_WIN32 (ERROR_CANCELLED), "Q ends the Full Send: " + send->message, from);
        AssertThat (rig, rig.sink.CountLines (from, "* Resent") == 0, "no request is lost to a key", from);
        AssertThat (rig, rig.Await (rig.session->Enumerate (1, FilePath())), "the link goes on after the Full Send", from);
    }

    //  A trace line without the hour and minute of a history line, which are
    //  the PC's.
    static std::string  RemoveTime (const std::string & text)
    {
        static constexpr const char *  kHistory = "> History line at";



        return text.starts_with (kHistory) ? kHistory + text.substr (text.find ('"')) : text;
    }

    //  The packets and activity of a cell with every poll of the Apple's waits
    //  run are those of the cell with the polls passed over, so passing them
    //  over doesn't change a result.
    static void  RunWithEveryPoll (const char * machineId)
    {
        Cell                      cell = { machineId, 200, 20, 150, Speed { "5x", 5.0, false } };
        std::vector<std::string>  passed;
        std::vector<std::string>  run;
        std::string               failure;



        failure = RunCell (cell, true, &passed) + RunCell (cell, false, &run);

        Assert::IsTrue (failure.empty(), TextEncoding::NarrowToWide (failure).c_str());
        Assert::AreEqual (passed.size(), run.size(), L"the lines of the trace");

        for (size_t i = 0; i < run.size(); i++)
        {
            Assert::AreEqual (RemoveTime (run[i]), RemoveTime (passed[i]), std::format (L"line {} of the trace", i).c_str());
        }
    }



    TEST_METHOD (Matrix_ReplyAtOnce_OnAnApple2c)              { RunCells (kIIc, 0); }
    TEST_METHOD (Matrix_ReplyAfter100Ms_OnAnApple2c)          { RunCells (kIIc, 100); }
    TEST_METHOD (Matrix_ReplyAfter200Ms_OnAnApple2c)          { RunCells (kIIc, 200); }
    TEST_METHOD (Matrix_ReplyAfter1000Ms_OnAnApple2c)         { RunCells (kIIc, 1000); }
    TEST_METHOD (Matrix_ReplyAtOnce_OnAnApple2eEnhanced)      { RunCells (kIIe, 0); }
    TEST_METHOD (Matrix_ReplyAfter100Ms_OnAnApple2eEnhanced)  { RunCells (kIIe, 100); }
    TEST_METHOD (Matrix_ReplyAfter200Ms_OnAnApple2eEnhanced)  { RunCells (kIIe, 200); }
    TEST_METHOD (Matrix_ReplyAfter1000Ms_OnAnApple2eEnhanced) { RunCells (kIIe, 1000); }

    TEST_METHOD (Matrix_IsTheSameWithEveryPollRun)            { RunWithEveryPoll (kIIc); }

    TEST_METHOD (Load_SendsEachPageOnce_OnAnApple2c)          { RunLoad (kIIc); }
    TEST_METHOD (Load_SendsEachPageOnce_OnAnApple2eEnhanced)  { RunLoad (kIIe); }

    TEST_METHOD (ADamagedOrLostByte_IsRecovered_OnAnApple2c)         { RunFaults (kIIc, 1.0); RunFaults (kIIc, kFullSpeed); }
    TEST_METHOD (ADamagedOrLostByte_IsRecovered_OnAnApple2eEnhanced) { RunFaults (kIIe, 1.0); RunFaults (kIIe, kFullSpeed); }
    TEST_METHOD (ALateReply_IsUsed_OnAnApple2c)                      { RunLateReply (kIIc, 1.0); RunLateReply (kIIc, kFullSpeed); }
    TEST_METHOD (ALateReply_IsUsed_OnAnApple2eEnhanced)              { RunLateReply (kIIe, 1.0); RunLateReply (kIIe, kFullSpeed); }
    TEST_METHOD (KeysOnAnIdleLink_AreSentAtOnce_OnAnApple2c)         { RunIdleKeys (kIIc, 1.0); RunIdleKeys (kIIc, kFullSpeed); }
    TEST_METHOD (KeysOnAnIdleLink_AreSentAtOnce_OnAnApple2eEnhanced) { RunIdleKeys (kIIe, 1.0); RunIdleKeys (kIIe, kFullSpeed); }
};