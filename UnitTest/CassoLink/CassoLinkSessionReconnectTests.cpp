#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FixtureProvider.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/LinkProgram.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "VirtualTimeRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSessionReconnectTests
//
//  A session that connects to a program already running on an emulated Apple,
//  on one virtual clock (VirtualTimeRig): an older program, which is replaced,
//  and the current one after the PC was gone partway through a transfer. The
//  Apple's screen has the lost link on it, and the session connects again.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkSessionReconnectTests)
{
public:

    using Operation = std::shared_ptr<LinkOperation>;
    using Options   = VirtualTimeRig::Options;
    using Start     = VirtualTimeRig::Start;

    static constexpr const char *  kEnhanced     = "Apple2eEnhanced";
    static constexpr const char *  kIIc          = "Apple2c";
    static constexpr const char *  kImage        = "C:\\Box\\d2.dsk";
    static constexpr const char *  kFile         = "HELLO";
    static constexpr int           kDrive        = 2;
    static constexpr Byte          kEscape       = 0x1B;
    static constexpr Byte          kReadRequest  = 1;    // the program's `op` during Read sectors
    static constexpr Byte          kWriteRequest = 2;    // and Write sectors
    static constexpr size_t        kStatusRow    = 0;
    static constexpr size_t        kDriveRow     = 10;
    static constexpr size_t        kHistoryRow   = 14;
    static constexpr size_t        kFirstLogRow  = 15;
    static constexpr size_t        kKeysRow      = 23;
    static constexpr uint64_t      kUsPerSecond  = 1'000'000;
    static constexpr uint64_t      kLimitMs      = 2 * 60 * 1000;



    static Options  MakeOptions (const char * machineId)
    {
        Options  options;



        options.machineId = machineId;
        options.disk2     = VirtualTimeRig::ReadDos33Fixture();
        return options;
    }

    static void  AssertThat (VirtualTimeRig & rig, bool condition, const std::string & what)
    {
        Assert::IsTrue (condition, TextEncoding::NarrowToWide (condition ? what : rig.options.machineId + ": " + what + rig.GetScreen() + rig.Describe (rig.sink.lines.size())).c_str());
    }

    static bool  HasRow (VirtualTimeRig & rig, size_t row, const char * start) { return rig.GetRows()[row].starts_with (start); }

    //  A file on drive 2 read through the session.
    static void  AssertAFileIsRead (VirtualTimeRig & rig)
    {
        Operation    read   = rig.session->ReadFile (kDrive, FilePath::Parse (kFile));
        bool         isRead = rig.Await (read);
        FilePayload  onDisk;



        AssertThat (rig, isRead, std::format ("a file is read: {:08X} {}", (uint32_t) read->result, read->message));
        AssertSucceeded (Dos33Volume (rig.options.disk2).Read (FilePath::Parse (kFile), onDisk));
        AssertThat (rig, !onDisk.bytes.empty() && read->file.bytes == onDisk.bytes, "the file read is the disk's");
    }



    //  The program of Casso v1.34.2, built from its sources.
    static std::vector<Byte>  ReadProgram126()
    {
        FixtureProvider       fixtures;
        std::vector<uint8_t>  program;



        AssertSucceeded (fixtures.OpenFixture ("CassoLink/program-126.bin", program));
        return std::vector<Byte> (program.begin(), program.end());
    }

    //  The running program's Ready, which has its version. An older program's
    //  is on a timer, so it is sent with nothing sent to it.
    static void  AssertReadyHasVersion (VirtualTimeRig & rig, int version)
    {
        static constexpr uint64_t  kReadyUs = 10 * kUsPerSecond;
        static constexpr uint64_t  kStepUs  = kUsPerSecond / 10;

        std::vector<Byte>  received;
        CassoLinkPacket    packet;
        size_t             count    = 0;
        size_t             consumed = 0;
        bool               isWhole  = false;



        for (uint64_t spent = 0; !isWhole && spent < kReadyUs; spent += kStepUs)
        {
            rig.line.Advance (kStepUs);
            received.resize (rig.line.GetReadableCount());

            if (!received.empty())
            {
                AssertSucceeded (rig.line.GetEnd()->Read (received.data(), received.size(), 0, count));
                AssertSucceeded (CassoLinkCodec::Decode (received, consumed, packet, isWhole));
            }
        }

        AssertThat (rig, isWhole && packet.command == CassoLinkCodec::kReady, "the program sends a Ready");
        Assert::AreEqual<int> (version, packet.payload[0], L"the program's version");
    }

    //  An older program running on the Apple is replaced when the session
    //  connects, and until then the PC sends it plain packets.
    static void  RunOlderProgram (const char * machineId)
    {
        static constexpr int     kOlderVersion = 126;
        static constexpr size_t  kCompared     = 64;

        Options            options = MakeOptions (machineId);
        std::vector<Byte>  current;
        std::vector<Byte>  written;
        std::string        errors;



        //  The line passes over only the current program's polls.
        options.start      = Start::Loaded;
        options.program    = ReadProgram126();
        options.skipsPolls = false;

        VirtualTimeRig  rig (std::move (options));

        AssertReadyHasVersion (rig, kOlderVersion);
        rig.line.DropReceived();
        rig.line.RecordTo (&written);

        rig.StartSession (false);
        AssertThat (rig, rig.isReady, "the link is ready");
        Assert::AreEqual<int> (LinkProgram::kProgramVersion, rig.session->GetClient().programVersion, L"the current program is running");
        rig.line.RecordTo (nullptr);
        rig.line.SetSkipsPolls (true);

        //  The first bytes are a Hello and Load program, with nothing else
        //  between packets until the shim's pages.
        AssertSucceeded (LinkProgram::AssembleProgram (current, errors));

        auto  first = std::search (written.begin(), written.end(), current.begin(), current.begin() + (ptrdiff_t) kCompared);

        AssertThat (rig, first != written.end(), "the current program is sent");
        AssertThat (rig, std::none_of (written.begin(), first, [] (Byte b) { return b >= CassoLinkCodec::kStreamEscape && b <= CassoLinkCodec::kStreamCancel; }), "no reserved byte is sent before it");
        AssertAFileIsRead (rig);
    }



    TEST_METHOD (AnOlderProgramRunning_IsReplaced_OnAnApple2eEnhanced) { RunOlderProgram (kEnhanced); }
    TEST_METHOD (AnOlderProgramRunning_IsReplaced_OnAnApple2c)         { RunOlderProgram (kIIc); }



    static Word  GetSymbol (const char * label)
    {
        std::unordered_map<std::string, Word>  symbols;



        AssertSucceeded (LinkProgram::GetProgramSymbols (LinkChip::Acia, symbols));
        return symbols.at (label);
    }

    //  The link idle until the program has measured the time between two
    //  heartbeats, as it has by the time a user starts an operation.
    static void  AwaitMeasure (VirtualTimeRig & rig)
    {
        Word  gapHigh = (Word) (GetSymbol ("gap") + 1);
        bool  isMet   = rig.WaitFor ([&rig, gapHigh] () { return rig.machine.GetMemoryBus().ReadByte (gapHigh) == 0; }, kLimitMs);



        AssertThat (rig, isMet, "the heartbeats are measured");
    }

    //  The PC gone partway through `pending`: from the moment the Apple starts
    //  a request with `op`, past `percent` of the operation, no byte is sent
    //  to it. Then the status row, within two seconds.
    static void  CutDuring (VirtualTimeRig & rig, const Operation & pending, Byte op, int percent)
    {
        static constexpr uint64_t  kStepUs = kUsPerSecond / 10;
        static constexpr uint64_t  kRowUs  = 2 * kUsPerSecond;

        Word  opAt      = GetSymbol ("op");
        Byte  last      = op;
        bool  isPartway = false;
        bool  isQuiet   = false;



        isPartway = rig.line.RunUntil ([&rig, &pending, &last, op, opAt, percent] ()
        {
            Byte  now     = rig.machine.GetMemoryBus().ReadByte (opAt);
            bool  isStart = now == op && last != op;



            last = now;
            return isStart && pending->progress.load() >= percent;
        }, kLimitMs);

        AssertThat (rig, isPartway, "the operation gets partway");
        rig.CutPc();

        for (uint64_t spent = 0; !isQuiet && spent < kRowUs; spent += kStepUs)
        {
            rig.line.Advance (kStepUs);
            isQuiet = HasRow (rig, kStatusRow, "CassoLink: No reply");
        }

        AssertThat (rig, isQuiet, "the status row within two seconds");
    }

    static void  PressEscape (VirtualTimeRig & rig)
    {
        rig.Press (kEscape);
        rig.line.Advance (kUsPerSecond);
    }

    static void  ConnectAgain (VirtualTimeRig & rig)
    {
        rig.ConnectAgain();
        AssertThat (rig, rig.isReady, "the link is ready again");
    }

    static void  AssertConnectedRow (VirtualTimeRig & rig)
    {
        AssertThat (rig, HasRow (rig, kStatusRow, "CassoLink: Connected"), "the status row of a link that is connected");
    }



    //  A read's requests are over when the row changes, so the Apple is
    //  between operations, and Escape there ends CassoLink.
    TEST_METHOD (ThePCGoneDuringARead_IsOnTheApplesScreen_AndConnectsAgain)
    {
        Options  options = MakeOptions (kEnhanced);



        options.atPrompt = true;

        VirtualTimeRig  rig (std::move (options));

        AwaitMeasure (rig);
        CutDuring (rig, rig.session->ReadDisk (kDrive, kImage, false), kReadRequest, 10);

        ConnectAgain (rig);
        AssertAFileIsRead (rig);
        AssertConnectedRow (rig);

        rig.CutPc();
        rig.line.Advance (2 * kUsPerSecond);
        PressEscape (rig);
        AssertThat (rig, rig.IsAtPrompt(), "Escape ends CassoLink");
    }



    //  An image with no sector of zeros, which differs from drive 2's disk in
    //  every sector.
    static std::vector<Byte>  MakeImageToWrite()
    {
        std::vector<Byte>  image (NibbleFormat::kImageByteSize);



        for (size_t i = 0; i < image.size(); i++)
        {
            image[i] = (Byte) (i * 13 + i / NibbleFormat::kSectorByteSize);
        }

        return image;
    }

    //  Escape ends the write, whose next sector never arrives, and the program
    //  runs on. The write is done again up to the track after the one
    //  the first write ended on.
    TEST_METHOD (ThePCGoneDuringAWrite_IsOnTheApplesScreen_AndEscapeEndsIt)
    {
        static constexpr int     kCutPercent  = 5;
        static constexpr int     kDonePercent = 14;
        static constexpr size_t  kDoneBytes   = 5 * NibbleFormat::kSectorsPerTrack * NibbleFormat::kSectorByteSize;

        VirtualTimeRig     rig     (MakeOptions (kEnhanced));
        std::vector<Byte>  image   = MakeImageToWrite();
        std::vector<Byte>  onDisk;
        Operation          write;
        bool               isPast  = false;



        rig.fileIo.files[kImage]  = image;
        rig.fileIo.stamps[kImage] = FileStamp { image.size(), 1 };

        AwaitMeasure (rig);
        CutDuring (rig, rig.session->WriteDisk (kDrive, kImage), kWriteRequest, kCutPercent);
        AssertThat (rig, rig.GetRows()[kDriveRow].find ("Idle") == std::string::npos, "the write is not over");

        PressEscape (rig);
        AssertThat (rig, rig.GetRows()[kDriveRow].find ("Idle") != std::string::npos, "Escape ends the write");
        AssertThat (rig, HasRow (rig, kStatusRow, "CassoLink: No reply"), "the status row after Escape");

        ConnectAgain (rig);
        write  = rig.session->WriteDisk (kDrive, kImage);
        isPast = rig.WaitFor ([&write] () { return write->progress.load() >= kDonePercent; }, kLimitMs);
        AssertThat (rig, isPast, std::format ("the write is done again: {:08X} {}", (uint32_t) write->result, write->message));

        rig.session->Cancel();
        AssertThat (rig, !rig.Await (write), "the write is canceled");
        onDisk = rig.ReadMachineDisk (kDrive);
        AssertThat (rig, std::equal (image.begin(), image.begin() + (ptrdiff_t) kDoneBytes, onDisk.begin()), "the tracks written again have the image's sectors");
        AssertConnectedRow (rig);
    }



    //  The Full Send's screen has its end about five seconds after the PC's
    //  last byte, and Escape returns to the standard screen.
    TEST_METHOD (ThePCGoneDuringAFullSend_IsOnTheApplesScreen_AndEscapeEndsIt)
    {
        Options    options = MakeOptions (kEnhanced);
        Operation  send;



        options.disk = options.disk2;

        VirtualTimeRig  rig (std::move (options));

        AwaitMeasure (rig);
        send = rig.session->FullSend (VirtualTimeRig::kFolder, "", "");
        rig.session->PressFullSendKey (CassoLinkCodec::kKeySpace);
        CutDuring (rig, send, kReadRequest, 5);

        rig.line.Advance (6 * kUsPerSecond);
        AssertThat (rig, HasRow (rig, kFirstLogRow, "Send ended incomplete"), "the Full Send's end");

        PressEscape (rig);
        AssertThat (rig, HasRow (rig, kHistoryRow, "History:"), "the standard screen");
        AssertThat (rig, HasRow (rig, kFirstLogRow, "--:-- Link lost: no reply from the PC"), "the history");
        AssertThat (rig, rig.GetRows()[kKeysRow].find ("F: Full Send") != std::string::npos, "the keys");

        ConnectAgain (rig);
        AssertAFileIsRead (rig);
        AssertConnectedRow (rig);
    }
};
