#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../Inspector/RepairFixtures.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "Core/Prng.h"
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
//  Each cell is a test: it reads sectors, writes some, and reads them back,
//  each as one operation of the session, and checks that no request was sent
//  again. The file operations are tests of one cell, and a whole disk is read
//  by the scenarios of CassoLinkFastGuestTests. The other tests have a fault on
//  the line, a late reply, and keys on an idle link.
//
//  The tests of a machine share one rig, with the program running and the link
//  ready, as a rig takes longer to start than a cell to run. After a test the
//  line has no delay and the Apple runs at 1 MHz. One that fails has its rig dropped, so the next
//  test starts another.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkFastGuestMatrixTests)
{
public:

    static constexpr double        kHalfSpeed    = 50.0;
    static constexpr double        kFullSpeed    = 100.0;
    static constexpr uint64_t      kGapMs        = 150;
    static constexpr uint64_t      kIdleMs       = 1500;
    static constexpr DWORD         kSilentMs     = 1000;
    static constexpr Byte          kFilesTrack   = 17;
    static constexpr Byte          kScratchTrack = 18;     // next to the catalog's, so a seek is short
    static constexpr size_t        kSectorBytes  = CassoLinkHost::kSectorSize;
    static constexpr size_t        kFileBytes    = 300;
    static constexpr Byte          kFileSeed     = 5;
    static constexpr const char *  kIIe          = "Apple2eEnhanced";
    static constexpr const char *  kIIc          = "Apple2c";
    static constexpr const char *  kGsParts      = "Apple2eGs";
    static constexpr const char *  kCopied       = "COPIED";
    static constexpr const char *  kFiles        = " files";      // the rig the file operations have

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

    using Rigs = std::map<std::string, std::unique_ptr<VirtualTimeRig>>;

    static Rigs &  GetRigs()
    {
        static Rigs  s_rigs;



        return s_rigs;
    }

    //  A machine's shared rig, started the first time and after a failure. Its
    //  first write and read are done here, as they have lines in the trace that
    //  later ones don't. The file operations have a rig apart, `use`, as they
    //  change the disk the other tests compare with.
    static VirtualTimeRig &  GetRig (const char * machineId, const char * use = "")
    {
        std::unique_ptr<VirtualTimeRig>  & rig = GetRigs()[std::string (machineId) + use];



        if (rig == nullptr)
        {
            rig = std::make_unique<VirtualTimeRig> (MakeOptions (machineId));
            AssertThat (*rig, rig->isReady, "the link is ready");
            AssertThat (*rig, !rig->IsGs() || rig->line.GetPortBaud() == LinkProgram::kIIgsBaud, "a IIgs's port is at 230,400 baud");

            rig->line.SetSpeed (kFullSpeed);
            ReadSectors (*rig, "the first read", 0, 0, kScratchTrack, { 3 }, WriteSectors (*rig, "the first write", 0, 0, { 3 }, 0));
            rig->line.SetSpeed (1.0);
        }

        return *rig;
    }

    //  A test's use of a shared rig: its first line of the trace, and the rig's
    //  line put back at the end, or the rig dropped when the test failed.
    struct Use
    {
        std::string       key;
        VirtualTimeRig  & rig;
        size_t            from   = 0;
        bool              isDone = false;

        explicit Use (const char * machineId, const char * use = "") : key (std::string (machineId) + use), rig (GetRig (machineId, use)), from (rig.sink.lines.size()) {}

        ~Use()
        {
            rig.line.SetDelays (0, 0);
            rig.line.SetSpeed (1.0);

            if (!isDone)
            {
                GetRigs().erase (key);
            }
        }
    };

    //  One request, or a few, as an operation of the session, and then `gapMs`.
    static void  RunWork (VirtualTimeRig & rig, const std::string & what, size_t from, DWORD gapMs, const std::function<HRESULT (CassoLinkHost & host)> & work)
    {
        bool  isDone = rig.Await (rig.session->RunSiderReport ([&work] (CassoLinkHost & host, LinkOperation &, const std::function<void (int)> &, const std::function<bool()> &) { return work (host); }), gapMs);



        AssertThat (rig, isDone, what, from);
    }

    static void  ReadSectors (VirtualTimeRig & rig, const std::string & what, size_t from, DWORD gapMs, Byte track, const std::vector<Byte> & sectors, const std::vector<Byte> & expected)
    {
        std::vector<Byte>  data;



        RunWork (rig, what, from, gapMs, [&data, &sectors, track] (CassoLinkHost & host)
        {
            CassoLinkStatus  status;
            HRESULT          hr = host.ReadSectors (1, track, sectors, data, status);



            CHR (hr);
            hr = CassoLinkSession::FromStatusError (status.error);
            CHR (hr);

        Error:
            return hr;
        });

        AssertThat (rig, data == expected, what + ": the data", from);
    }

    //  `sectors` of the scratch track written with pseudo-random bytes from
    //  `seed`, which are returned.
    static std::vector<Byte>  WriteSectors (VirtualTimeRig & rig, const std::string & what, size_t from, DWORD gapMs, const std::vector<Byte> & sectors, uint64_t seed)
    {
        std::vector<Byte>  data (sectors.size() * kSectorBytes);
        Prng               random (seed);



        for (Byte & each : data)
        {
            each = random.NextByte();
        }

        RunWork (rig, what, from, gapMs, [&data, &sectors] (CassoLinkHost & host)
        {
            CassoLinkStatus  status;
            HRESULT          hr = host.WriteSectors (1, kScratchTrack, sectors, data, status);



            CHR (hr);
            hr = CassoLinkSession::FromStatusError (status.error);
            CHR (hr);

        Error:
            return hr;
        });

        return data;
    }

    //  The cell's operations on the machine's shared rig. The seed changes the
    //  bytes written, so a read back can't find an earlier cell's.
    static void  RunCell (const Cell & cell, uint64_t seed)
    {
        const std::vector<Byte>  kRead    = { 0, 1, 2 };
        const std::vector<Byte>  kWritten = { 3, 9 };

        Use                use (cell.machineId);
        VirtualTimeRig   & rig  = use.rig;
        std::string        what = Describe (cell);
        std::vector<Byte>  written;



        rig.line.SetDelays (cell.replyMs, cell.splitMs);
        rig.line.SetSpeed  (cell.speed.multiple, cell.speed.followsFloppy);

        ReadSectors (rig, what + ": read", use.from, cell.gapMs, kFilesTrack, kRead, VirtualTimeRig::GetSectors (rig.options.disk, kFilesTrack, kRead));
        written = WriteSectors (rig, what + ": write", use.from, cell.gapMs, kWritten, seed);

        //  A PC as late as the program's measure of a silent one can be silent
        //  between its replies, so it has no idle time. What it wrote is found
        //  on the disk, as a read back has more of those replies.
        if (cell.replyMs >= kSilentMs)
        {
            AssertThat (rig, VirtualTimeRig::GetSectors (rig.ReadMachineDisk(), kScratchTrack, kWritten) == written, what + ": the sectors on the disk", use.from);
        }
        else
        {
            ReadSectors (rig, what + ": read back", use.from, cell.gapMs, kScratchTrack, kWritten, written);

            //  Longer than that measure, and shorter than the time to the first
            //  resync of an idle link.
            rig.RunFor (kIdleMs);
            AssertThat (rig, rig.line.IsPcThere(), what + ": the PC isn't silent on an idle link", use.from);
        }

        AssertThat (rig, rig.sink.CountLines (use.from, "* Resent") == 0, what + ": no request is sent again on a line with no fault", use.from);

        use.isDone = true;
    }

    static constexpr Speed  kSpeeds[] =
    {
        { "1x",                             1.0,        false },
        { "50x",                            kHalfSpeed, false },
        { "100x",                           kFullSpeed, false },
        { "100x while the drive is in use", kFullSpeed, true  },
    };

    enum SpeedAt { k1x, k50x, k100x, kFloppy100x };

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
        options.start     = VirtualTimeRig::Start::Load;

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

    //  A fault on the next packet of `command`, in a read or a write of sectors.
    //  Each fault ends in one request sent again, and with a resync ahead of it,
    //  except for a sector damaged with its length intact, which the program
    //  sends a NAK for.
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

    static constexpr FaultCase  kRequestStart   = { "the start byte of a request lost",    CassoLinkCodec::kReadSectors,   "pc:drop@0"   };
    static constexpr FaultCase  kRequestLength  = { "a length byte of a request damaged",  CassoLinkCodec::kReadSectors,   "pc:flip@1"   };
    static constexpr FaultCase  kRequestCommand = { "the command byte of a request lost",  CassoLinkCodec::kReadSectors,   "pc:drop@3"   };
    static constexpr FaultCase  kRequestDamaged = { "a payload byte of a request damaged", CassoLinkCodec::kReadSectors,   "pc:flip@6"   };
    static constexpr FaultCase  kRequestCut     = { "a payload byte of a request lost",    CassoLinkCodec::kReadSectors,   "pc:drop@6"   };
    static constexpr FaultCase  kWriteCut       = { "a payload byte of a write lost",      CassoLinkCodec::kWriteSectors,  "pc:drop@6",   true };
    static constexpr FaultCase  kSectorDamaged  = { "a byte of a sector damaged",          CassoLinkCodec::kSectorNibbles, "pc:flip@100", true, false, 0, 1 };
    static constexpr FaultCase  kSectorCut      = { "a byte of a sector lost",             CassoLinkCodec::kSectorNibbles, "pc:drop@100", true };
    static constexpr FaultCase  kSectorStart    = { "the start byte of a sector lost",     CassoLinkCodec::kSectorNibbles, "pc:drop@0",   true };

    static void  RunFault (const char * machineId, double multiple, const FaultCase & fault)
    {
        static constexpr DWORD   kFaultGapMs = 150;
        const std::vector<Byte>  kFirst      = { 0 };
        const std::vector<Byte>  kSectors    = { 0, 5 };

        Use                use (machineId);
        VirtualTimeRig   & rig     = use.rig;
        std::string        what    = std::format ("{} ({}) at {}x", fault.what, fault.fault, multiple);
        int                applied = rig.line.GetFaultsApplied();
        std::vector<Byte>  written;



        rig.line.SetSpeed (multiple);
        rig.line.Damage (fault.command, fault.fault);

        if (fault.isWrite)
        {
            written = WriteSectors (rig, what, use.from, kFaultGapMs, kSectors, std::hash<std::string>() (what));
        }
        else
        {
            ReadSectors (rig, what, use.from, kFaultGapMs, kFilesTrack, kFirst, VirtualTimeRig::GetSectors (rig.options.disk, kFilesTrack, kFirst));
        }

        AssertThat (rig, rig.line.GetFaultsApplied() == applied + 1,                             what + ": applied", use.from);
        AssertThat (rig, (rig.sink.CountLines (use.from, "> Resync") != 0) == fault.isResynced,  what + ": resyncs", use.from);
        AssertThat (rig, rig.sink.CountLines (use.from, "* Resent a request") == fault.resends,  what + ": requests sent again", use.from);
        AssertThat (rig, rig.sink.CountLines (use.from, "* Resent track") == fault.naks,         what + ": sectors sent again", use.from);

        if (fault.isWrite)
        {
            ReadSectors (rig, what + ": read back", use.from, kFaultGapMs, kScratchTrack, kSectors, written);
        }

        use.isDone = true;
    }

    //  File operations of the session with a late reply and split writes at 100
    //  times 1 MHz, or at 2.8 MHz on the machine with a IIgs's clock.
    static void  SetFastAndLate (VirtualTimeRig & rig)
    {
        static constexpr DWORD  kLateMs  = 100;
        static constexpr DWORD  kSplitMs = 20;



        rig.line.SetDelays (kLateMs, kSplitMs);
        rig.line.SetSpeed (rig.IsGs() ? 1.0 : kFullSpeed);
    }

    //  The first and the last track whole, with a late reply and split writes.
    static void  RunTracks (const char * machineId)
    {
        Use                use (machineId);
        std::vector<Byte>  sectors (NibbleFormat::kSectorsPerTrack);



        std::iota (sectors.begin(), sectors.end(), (Byte) 0);
        SetFastAndLate (use.rig);

        for (Byte track : { (Byte) 0, (Byte) (NibbleFormat::kTrackCount - 1) })
        {
            ReadSectors (use.rig, std::format ("track {}", track), use.from, 0, track, sectors, VirtualTimeRig::GetSectors (use.rig.options.disk, track, sectors));
        }

        AssertThat (use.rig, use.rig.sink.CountLines (use.from, "* Resent") == 0, "nothing is sent again", use.from);
        use.isDone = true;
    }

    static void  RunCatalog (const char * machineId)
    {
        Use   use (machineId);
        auto  catalog = std::shared_ptr<LinkOperation>();



        SetFastAndLate (use.rig);
        catalog = use.rig.session->Enumerate (1, FilePath());
        AssertThat (use.rig, use.rig.Await (catalog, kGapMs) && !catalog->listing.entries.empty(), "the catalog is read", use.from);
        use.isDone = true;
    }

    static void  RunFile (const char * machineId)
    {
        Use          use (machineId, kFiles);
        FilePayload  copied = MakeBinary();
        auto         back   = std::shared_ptr<LinkOperation>();



        SetFastAndLate (use.rig);
        AssertThat (use.rig, use.rig.Await (use.rig.session->WriteFile (1, FilePath::Parse (kCopied), copied), kGapMs), "the file is written", use.from);

        back = use.rig.session->ReadFile (1, FilePath::Parse (kCopied));
        AssertThat (use.rig, use.rig.Await (back, kGapMs) && back->file.bytes == copied.bytes, "the file is read back", use.from);
        AssertThat (use.rig, use.rig.Await (use.rig.session->Delete (1, FilePath::Parse (kCopied)), kGapMs), "the file is deleted", use.from);
        AssertThat (use.rig, use.rig.sink.CountLines (use.from, "* Resent") == 0, "nothing is sent again", use.from);
        use.isDone = true;
    }

    //  A reply read by the PC only after its timeout and a resync is used, and
    //  the request isn't sent again.
    static void  RunLateReply (const char * machineId, double multiple)
    {
        static constexpr DWORD   kLateMs = CassoLinkHost::kReplyMs + CassoLinkHost::kResyncMs / 2;
        const std::vector<Byte>  kFirst  = { 0 };

        Use               use (machineId);
        VirtualTimeRig  & rig     = use.rig;
        int               applied = rig.line.GetFaultsApplied();



        rig.line.SetSpeed (multiple);
        rig.line.DelayReply (CassoLinkCodec::kReadSectors, kLateMs);

        ReadSectors (rig, "the late reply", use.from, 0, kFilesTrack, kFirst, VirtualTimeRig::GetSectors (rig.options.disk, kFilesTrack, kFirst));

        AssertThat (rig, rig.line.GetFaultsApplied() == applied + 1, "the reply is delayed", use.from);
        AssertThat (rig, rig.sink.CountLines (use.from, "> Resync") != 0, "a resync", use.from);
        AssertThat (rig, rig.sink.CountLines (use.from, "* Resent") == 0, "nothing is sent again", use.from);
        AssertThat (rig, rig.sink.CountLines (use.from, "> Read sectors") == 1, "one request", use.from);

        use.isDone = true;
    }

    //  F on an idle link starts a Full Send, and V and Q during it change the
    //  verified reads and end it. The link has been quiet for long enough to
    //  have had its idle resyncs.
    static void  RunIdleKeys (const char * machineId, double multiple)
    {
        static constexpr uint64_t  kQuietMs  = 3000;
        static constexpr uint64_t  kKeyMs    = 1000;
        static constexpr uint64_t  kEndMs    = 60 * 1000;
        static constexpr uint64_t  kPromptMs = 500;

        Use                             use (machineId);
        VirtualTimeRig                & rig  = use.rig;
        std::shared_ptr<LinkOperation>  send;
        size_t                          from = use.from;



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

        use.isDone = true;
    }

    //  A trace line without the hour and minute of a history line, which are
    //  the PC's.
    static std::string  RemoveTime (const std::string & text)
    {
        static constexpr const char *  kHistory = "> History line at";



        return text.starts_with (kHistory) ? kHistory + text.substr (text.find ('"')) : text;
    }

    //  The packets and activity of a read and a write with every poll of the
    //  Apple's waits run are those of the same with the polls passed over, so
    //  passing them over doesn't change a result.
    static void  RunWithEveryPoll (const char * machineId)
    {
        static constexpr double  kMultiple = 5.0;
        static constexpr DWORD   kReplyMs  = 60;
        static constexpr DWORD   kPollGap  = 60;
        const std::vector<Byte>  kSectors  = { 3 };

        Use                       use (machineId);
        VirtualTimeRig          & rig = use.rig;
        std::vector<std::string>  lines[2];



        rig.line.SetSpeed (kMultiple);
        rig.line.SetDelays (kReplyMs, 0);

        //  A read first, so neither run has the end of an idle time in it.
        ReadSectors (rig, "the read ahead of both", use.from, kPollGap, kScratchTrack, kSectors, VirtualTimeRig::GetSectors (rig.ReadMachineDisk(), kScratchTrack, kSectors));

        for (bool skips : { true, false })
        {
            size_t             from = rig.sink.lines.size();
            std::vector<Byte>  written;



            rig.line.SetSkipsPolls (skips);

            written = WriteSectors (rig, "the write", from, kPollGap, kSectors, 1);
            ReadSectors (rig, "the read back", from, kPollGap, kScratchTrack, kSectors, written);
            lines[skips].assign (rig.sink.lines.begin() + (ptrdiff_t) from, rig.sink.lines.end());
        }

        rig.line.SetSkipsPolls (true);

        for (size_t i = 0; i < (std::min) (lines[0].size(), lines[1].size()); i++)
        {
            Assert::AreEqual (RemoveTime (lines[0][i]), RemoveTime (lines[1][i]), std::format (L"line {} of the trace", i).c_str());
        }

        AssertThat (rig, lines[0].size() == lines[1].size() && !lines[0].empty(), "the lines of the trace", use.from);

        use.isDone = true;
    }



    //  The rigs are started here, so no test's time has a start in it.
    TEST_CLASS_INITIALIZE (StartRigs)
    {
        for (const char * machineId : { kIIc, kIIe, kGsParts })
        {
            GetRig (machineId);
            GetRig (machineId, kFiles);
        }
    }

    TEST_CLASS_CLEANUP (StopRigs) { GetRigs().clear(); }



#define LINK_CELL(suffix, machine, reply, split, gap, speed) \
    TEST_METHOD (Matrix_Reply##reply##_Split##split##_Gap##gap##_At##speed##_##suffix) { RunCell (Cell { machine, reply, split, gap, kSpeeds[k##speed] }, __COUNTER__ + 1); }

#define LINK_CELLS_AT_SPEEDS(suffix, machine, reply, split, gap) \
    LINK_CELL (suffix, machine, reply, split, gap, 1x)           \
    LINK_CELL (suffix, machine, reply, split, gap, 50x)          \
    LINK_CELL (suffix, machine, reply, split, gap, 100x)         \
    LINK_CELL (suffix, machine, reply, split, gap, Floppy100x)

#define LINK_CELLS_AT_REPLY(suffix, machine, reply)              \
    LINK_CELLS_AT_SPEEDS (suffix, machine, reply, 0, 150)        \
    LINK_CELLS_AT_SPEEDS (suffix, machine, reply, 0, 1000)       \
    LINK_CELLS_AT_SPEEDS (suffix, machine, reply, 20, 150)       \
    LINK_CELLS_AT_SPEEDS (suffix, machine, reply, 20, 1000)

    LINK_CELLS_AT_REPLY (Apple2c, kIIc, 0)
    LINK_CELLS_AT_REPLY (Apple2c, kIIc, 100)
    LINK_CELLS_AT_REPLY (Apple2c, kIIc, 200)
    LINK_CELLS_AT_REPLY (Apple2c, kIIc, 1000)
    LINK_CELLS_AT_REPLY (Apple2eEnhanced, kIIe, 0)
    LINK_CELLS_AT_REPLY (Apple2eEnhanced, kIIe, 100)
    LINK_CELLS_AT_REPLY (Apple2eEnhanced, kIIe, 200)
    LINK_CELLS_AT_REPLY (Apple2eEnhanced, kIIe, 1000)

    //  At its normal speed alone, 2.8 MHz.
    LINK_CELL (Apple2eGs, kGsParts, 0,    0,  150, 1x)
    LINK_CELL (Apple2eGs, kGsParts, 0,    20, 150, 1x)
    LINK_CELL (Apple2eGs, kGsParts, 100,  0,  150, 1x)
    LINK_CELL (Apple2eGs, kGsParts, 1000, 20, 150, 1x)

#undef LINK_CELLS_AT_REPLY
#undef LINK_CELLS_AT_SPEEDS
#undef LINK_CELL

    TEST_METHOD (EveryPollRun_HasTheSameTrace)                { RunWithEveryPoll (kIIc); }

    TEST_METHOD (WholeTracks_AreRead_OnAnApple2c)                   { RunTracks (kIIc); }
    TEST_METHOD (WholeTracks_AreRead_OnAnApple2eEnhanced)           { RunTracks (kIIe); }
    TEST_METHOD (WholeTracks_AreRead_OnAnApple2eGs)                 { RunTracks (kGsParts); }
    TEST_METHOD (ACatalog_IsRead_OnAnApple2c)                       { RunCatalog (kIIc); }
    TEST_METHOD (ACatalog_IsRead_OnAnApple2eEnhanced)               { RunCatalog (kIIe); }
    TEST_METHOD (ACatalog_IsRead_OnAnApple2eGs)                     { RunCatalog (kGsParts); }
    TEST_METHOD (AFile_IsWrittenReadAndDeleted_OnAnApple2c)         { RunFile (kIIc); }
    TEST_METHOD (AFile_IsWrittenReadAndDeleted_OnAnApple2eEnhanced) { RunFile (kIIe); }
    TEST_METHOD (AFile_IsWrittenReadAndDeleted_OnAnApple2eGs)       { RunFile (kGsParts); }

    TEST_METHOD (Load_SendsEachPageOnce_OnAnApple2c)          { RunLoad (kIIc); }
    TEST_METHOD (Load_SendsEachPageOnce_OnAnApple2eEnhanced)  { RunLoad (kIIe); }



#define LINK_FAULT(fault)                                                                               \
    TEST_METHOD (Fault_##fault##_At1x_OnAnApple2eGs)         { RunFault (kGsParts, 1.0,    k##fault); } \
    TEST_METHOD (Fault_##fault##_At1x_OnAnApple2c)           { RunFault (kIIc, 1.0,        k##fault); } \
    TEST_METHOD (Fault_##fault##_At100x_OnAnApple2c)         { RunFault (kIIc, kFullSpeed, k##fault); } \
    TEST_METHOD (Fault_##fault##_At1x_OnAnApple2eEnhanced)   { RunFault (kIIe, 1.0,        k##fault); } \
    TEST_METHOD (Fault_##fault##_At100x_OnAnApple2eEnhanced) { RunFault (kIIe, kFullSpeed, k##fault); }

    LINK_FAULT (RequestStart)
    LINK_FAULT (RequestLength)
    LINK_FAULT (RequestCommand)
    LINK_FAULT (RequestDamaged)
    LINK_FAULT (RequestCut)
    LINK_FAULT (WriteCut)
    LINK_FAULT (SectorDamaged)
    LINK_FAULT (SectorCut)
    LINK_FAULT (SectorStart)

#undef LINK_FAULT

    TEST_METHOD (ALateReply_IsUsed_At1x_OnAnApple2eGs)                    { RunLateReply (kGsParts, 1.0); }
    TEST_METHOD (ALateReply_IsUsed_At1x_OnAnApple2c)                      { RunLateReply (kIIc, 1.0); }
    TEST_METHOD (ALateReply_IsUsed_At100x_OnAnApple2c)                    { RunLateReply (kIIc, kFullSpeed); }
    TEST_METHOD (ALateReply_IsUsed_At1x_OnAnApple2eEnhanced)              { RunLateReply (kIIe, 1.0); }
    TEST_METHOD (ALateReply_IsUsed_At100x_OnAnApple2eEnhanced)            { RunLateReply (kIIe, kFullSpeed); }
    TEST_METHOD (KeysOnAnIdleLink_AreSentAtOnce_At1x_OnAnApple2eGs)       { RunIdleKeys (kGsParts, 1.0); }
    TEST_METHOD (KeysOnAnIdleLink_AreSentAtOnce_At1x_OnAnApple2c)         { RunIdleKeys (kIIc, 1.0); }
    TEST_METHOD (KeysOnAnIdleLink_AreSentAtOnce_At100x_OnAnApple2c)       { RunIdleKeys (kIIc, kFullSpeed); }
    TEST_METHOD (KeysOnAnIdleLink_AreSentAtOnce_At1x_OnAnApple2eEnhanced)   { RunIdleKeys (kIIe, 1.0); }
    TEST_METHOD (KeysOnAnIdleLink_AreSentAtOnce_At100x_OnAnApple2eEnhanced) { RunIdleKeys (kIIe, kFullSpeed); }
};
