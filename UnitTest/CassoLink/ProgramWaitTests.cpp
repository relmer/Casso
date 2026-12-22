#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FixtureProvider.h"
#include "../EmuTests/TextScreenScraper.h"
#include "CassoLink/CassoLinkCodec.h"
#include "Core/TextEncoding.h"
#include "ProgramLine.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramWaitTests
//
//  The program's waits for a byte: the PC's reserved bytes in and between
//  packets, the Ready after each return to its main loop, and the time between
//  heartbeats, by which it finds that the PC is gone. The program runs on an
//  emulated //c, and the test sends the PC's bytes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ProgramWaitTests)
{
public:

    static constexpr Byte      kReady     = CassoLinkCodec::kReady;
    static constexpr Byte      kStatus    = CassoLinkCodec::kStatus;
    static constexpr Byte      kKey       = CassoLinkCodec::kWaitForKey;
    static constexpr Byte      kAck       = CassoLinkCodec::kAcknowledge;
    static constexpr Byte      kLabel     = CassoLinkCodec::kLabel;
    static constexpr Byte      kBeat      = CassoLinkCodec::kStreamHeartbeat;
    static constexpr Byte      kResync    = CassoLinkCodec::kStreamResync;
    static constexpr Byte      kCancel    = CassoLinkCodec::kStreamCancel;
    static constexpr Byte      kEscape    = CassoLinkCodec::kStreamEscape;
    static constexpr int       kRowPc     = 0;
    static constexpr int       kRowLabel  = 4;
    static constexpr uint64_t  kSecond    = ProgramLine::kClockHz;

    static std::vector<Byte>  Dos33()
    {
        FixtureProvider       fixtures;
        std::vector<uint8_t>  bytes;



        AssertSucceeded (fixtures.OpenFixture ("CassoExplorer/dos33.dsk", bytes));
        return std::vector<Byte> (bytes.begin(), bytes.end());
    }

    static std::string  Row (ProgramLine & line, int row)
    {
        std::string  text = TextScreenScraper::Scrape40 (line.rig.machine.GetMemoryBus(), TextScreenScraper::kTextPage1)[(size_t) row];



        return text.substr (0, text.find_last_not_of (' ') + 1);
    }

    //  A Write sectors request for `count` sectors of track 0, up to the first
    //  Acknowledge.
    static void  StartWrite (ProgramLine & line)
    {
        line.Send (CassoLinkCodec::kWriteSectors, { 1, 0, 2, 3, 4, 0, 0 });
        Assert::AreEqual<int> (kAck, line.AwaitPacket (5 * kSecond).command, L"the first sector requested");
    }



    TEST_METHOD (AReservedByteInAPacket_IsPutBackAsItWas)
    {
        const std::vector<Byte>  text = { 'A', 0xDC, 0xDD, 0xDE, 0xDF, 'B' };
        ProgramLine              line;



        line.Send (kLabel, text);
        line.Run (ProgramLine::kSettleCycles);

        for (size_t i = 0; i < text.size(); i++)
        {
            Assert::AreEqual<int> (text[i], line.Peek ("PKTBUF", (int) i), std::format (L"byte {}", i).c_str());
        }

        line.AssertReceived ({ kReady }, L"the label is taken");
    }



    //  An escaped byte is the start of a packet in no case, even one whose
    //  value once put back is a reserved byte.
    TEST_METHOD (AnEscapedByteBetweenPackets_IsDropped)
    {
        ProgramLine  line;



        line.SendRaw ({ kEscape, (Byte) (kResync ^ CassoLinkCodec::kEscapeFlip), kEscape, (Byte) (kCancel ^ CassoLinkCodec::kEscapeFlip) });
        line.Run (ProgramLine::kSettleCycles);
        line.AssertReceived ({}, L"no Ready for an escaped byte");

        line.Send (kLabel, { 'A' });
        line.Run (ProgramLine::kSettleCycles);
        line.AssertReceived ({ kReady }, L"the packet after it");
    }



    TEST_METHOD (HeartbeatsAtMain_HaveNoReady_AndThePCStays)
    {
        static constexpr int  kBeats = 200;     // ten seconds
        ProgramLine           line;



        line.Beat (kBeats);
        line.AssertReceived ({}, L"nothing is sent for a heartbeat");
        Assert::AreEqual<int> (1, line.Peek ("pcflag"), L"the PC is there");
    }



    TEST_METHOD (AResyncAtMain_HasOneReady)
    {
        ProgramLine  line;



        line.SendRaw ({ kResync });
        line.Beat (40);
        line.AssertReceived ({ kReady }, L"one Ready");
    }



    TEST_METHOD (AResyncInsideAPacket_DropsIt_AndHasOneReady)
    {
        std::vector<Byte>  packet = ProgramLine::Pack (kLabel, { 'C', 'U', 'T' });
        ProgramLine        line;



        for (size_t cut = 1; cut < packet.size(); cut++)
        {
            line.SendRaw (std::vector<Byte> (packet.begin(), packet.begin() + (ptrdiff_t) cut));
            line.Run (ProgramLine::kBeatCycles);
            line.SendRaw ({ kResync });
            line.Run (ProgramLine::kSettleCycles);
            line.AssertReceived ({ kReady }, std::format (L"cut at {}", cut).c_str());
        }

        Assert::AreEqual (std::string(), Row (line, kRowLabel), L"no part of the label is drawn");

        line.Send (kLabel, { 'O', 'K' });
        line.Run (ProgramLine::kSettleCycles);
        line.AssertReceived ({ kReady }, L"the next packet");
        Assert::AreEqual (std::string ("OK"), Row (line, kRowLabel), L"the next label");
    }



    //  A write that waits for a sector ends with no Status, and its disk isn't
    //  written.
    TEST_METHOD (AResyncAtAWritesWait_EndsTheWrite)
    {
        std::vector<Byte>  disk = Dos33();
        ProgramLine        line (disk);
        std::vector<Byte>  before = line.rig.Sectors();



        StartWrite (line);
        line.Beat (10);
        line.SendRaw ({ kResync });
        line.Run (ProgramLine::kSettleCycles);

        line.AssertReceived ({ kReady }, L"a Ready with no Status");
        Assert::IsTrue (line.IsMotorOn(), L"the motor stays on");
        Assert::IsTrue (before == line.rig.Sectors(), L"the disk isn't written");
    }



    //  A PC gone in the middle of a write stops the motor. The write goes on
    //  when its next sector comes, with the motor started again.
    TEST_METHOD (APCGoneAtAWritesWait_AndBack_WritesTheSectors)
    {
        ProgramLine        line   (Dos33());
        std::vector<Byte>  data   (CassoLinkHost::kSectorSize, 0x5A);
        CassoLinkPacket    status;



        StartWrite (line);
        line.Beat (3);
        line.Run (8 * kSecond);
        Assert::IsFalse (line.IsMotorOn(), L"the motor is off once the PC is gone");

        for (Byte sector : { 3, 4 })
        {
            std::vector<Byte>  wire;
            std::vector<Byte>  escaped;



            AssertSucceeded (CassoLinkCodec::EncodeSectorNibbles (0, sector, data, wire));
            CassoLinkCodec::EscapeStream (wire, escaped);
            line.SendRaw (escaped);
            status = line.AwaitPacket (10 * kSecond);
        }

        Assert::AreEqual<int> (kStatus, status.command, L"the write ends");
        Assert::AreEqual<int> (2,       status.payload[3], L"both sectors written");
        Assert::AreEqual<int> (CassoLinkHost::kErrorNone, status.payload[4], L"with no error");
    }



    TEST_METHOD (ACancelAtAWritesWait_EndsTheWrite_AndStopsTheMotor)
    {
        ProgramLine  line (Dos33());



        StartWrite (line);
        line.Beat (10);
        line.SendRaw ({ kCancel });
        line.Run (ProgramLine::kSettleCycles);

        line.AssertReceived ({ kReady }, L"a Ready with no Status");
        line.Run (2 * kSecond);         // the drive turns for a second more
        Assert::IsFalse (line.IsMotorOn(), L"the motor is off");
    }



    //  The read finishes and replies, and the resync isn't read again once it
    //  is over.
    TEST_METHOD (AResyncDuringARead_IsDropped)
    {
        ProgramLine  line (Dos33());



        line.Send (CassoLinkCodec::kReadSectors, { 1, 17, 1, 0, 0, 0 });
        line.Run (kSecond / 5);
        line.SendRaw ({ kResync });
        line.Run (5 * kSecond);

        line.AssertReceived ({ CassoLinkCodec::kSectorData, kStatus, kReady }, L"the read's reply and one Ready");
    }



    //  A resync received before an Acknowledge is stale, and a Cancel there
    //  ends the write.
    TEST_METHOD (BeforeAnAcknowledge_AResyncIsDropped_AndACancelIsActedOn)
    {
        const std::vector<Byte>  request = { 1, 0, 2, 3, 4, 0, 0 };
        ProgramLine              line (Dos33());



        line.Send (CassoLinkCodec::kWriteSectors, request);
        line.Run (kSecond / 20);
        line.SendRaw ({ kResync });
        Assert::AreEqual<int> (kAck, line.AwaitPacket (5 * kSecond).command, L"the resync is dropped");
        line.Beat (10);
        line.AssertReceived ({}, L"and the write waits for its sector");

        line.SendRaw ({ kResync });
        line.Run (ProgramLine::kSettleCycles);
        line.AssertReceived ({ kReady }, L"the write ended");

        line.Run (10 * kSecond);        // the motor off, so the next write starts it
        line.TakePackets();
        line.Send (CassoLinkCodec::kWriteSectors, request);
        line.Run (kSecond / 20);
        line.SendRaw ({ kCancel });
        line.Run (5 * kSecond);
        line.AssertReceived ({ kReady }, L"the Cancel ends the write");
    }



    TEST_METHOD (ACancelAtMain_HasNoReady)
    {
        ProgramLine  line;



        line.SendRaw ({ kCancel });
        line.Run (ProgramLine::kSettleCycles);
        line.AssertReceived ({}, L"no operation to cancel");
    }



    //  The rest of a packet can arrive late, as from a modem that sends in
    //  bursts, and the packet is whole.
    TEST_METHOD (APauseInsideAPacket_DoesNotEndIt)
    {
        std::vector<Byte>  packet = ProgramLine::Pack (kLabel, { 'L', 'A', 'T', 'E' });
        ProgramLine        line;



        line.Beat (3);
        line.SendRaw (std::vector<Byte> (packet.begin(), packet.begin() + 6));
        line.Run (3 * kSecond);
        line.SendRaw (std::vector<Byte> (packet.begin() + 6, packet.end()));
        line.Run (ProgramLine::kSettleCycles);

        line.AssertReceived ({ kReady }, L"the packet is taken");
        Assert::AreEqual (std::string ("LATE"), Row (line, kRowLabel), L"the label is drawn");
    }



    //  No heartbeat arrives inside a packet, so a PC gone in the middle of one
    //  is found by the same measure, and the packet is dropped.
    TEST_METHOD (APCGoneInsideAPacket_EndsIt_WithAReady)
    {
        std::vector<Byte>  packet = ProgramLine::Pack (kLabel, { 'G', 'O', 'N', 'E' });
        ProgramLine        line;



        line.Beat (3);
        line.SendRaw (std::vector<Byte> (packet.begin(), packet.begin() + 6));
        line.Run (4 * kSecond);
        line.AssertReceived ({}, L"four seconds are not enough");

        line.Run (3 * kSecond);
        line.AssertReceived ({ kReady }, L"a Ready once the PC is gone");
        Assert::AreEqual<int> (1, line.Peek ("pclost"), L"the PC is gone");
    }



    //  At main a PC gone ends nothing, and its return is found by its next
    //  packet.
    TEST_METHOD (APCGoneAtMain_IsReportedOnce_AndComesBack)
    {
        ProgramLine  line;



        line.Send (kLabel, { 'L', 'E', 'F', 'T' });
        line.Run (ProgramLine::kSettleCycles);
        line.Beat (3);
        line.TakePackets();

        line.Run (4 * kSecond);
        Assert::AreEqual<int> (0, line.Peek ("pclost"), L"four seconds are not enough");

        line.Run (20 * kSecond);
        line.AssertReceived ({}, L"nothing is sent");
        Assert::AreEqual<int> (1, line.Peek ("pclost"), L"the PC is gone");
        Assert::AreEqual (std::string ("LEFT"), Row (line, kRowLabel), L"the label stays");

        line.SendRaw ({ kResync });
        line.Run (ProgramLine::kSettleCycles);
        line.AssertReceived ({ kReady }, L"the PC is back");
        Assert::AreEqual<int> (1, line.Peek ("pcflag"), L"and the program found it");
    }



    //  The rounds between heartbeats grow with the Apple's speed, as each one
    //  is a fixed time of the PC's. The measure is the last one's, is used in
    //  the waits after it, and starts again with a new connection.
    TEST_METHOD (TheSilenceMeasure_FollowsTheApplesSpeed)
    {
        static constexpr int  kFaster = 10;
        ProgramLine           line;
        int                   start   = 0;
        int                   slow    = 0;
        int                   fast    = 0;



        start = line.symbols["FLOOR"] * line.symbols["FASTEST"];

        line.Send (CassoLinkCodec::kHello);
        line.Run (ProgramLine::kSettleCycles);
        Assert::AreEqual<int> (start, line.PeekWord ("gap"), L"the starting value");

        line.Beat (1);
        line.Run (100);
        Assert::AreEqual<int> (start, line.PeekWord ("gap"), L"one heartbeat measures nothing");

        line.Beat (5);
        slow = line.PeekWord ("gap");
        Assert::IsTrue (slow >= line.symbols["FLOOR"] && slow <= line.symbols["FLOOR"] + 2, std::format (L"at 1 MHz: {}", slow).c_str());

        line.Beat (5, ProgramLine::kBeatCycles * kFaster);
        line.Run (100);
        fast = line.PeekWord ("gap");
        Assert::IsTrue (fast >= slow * (kFaster - 1) && fast <= slow * (kFaster + 1), std::format (L"ten times as fast: {}", fast).c_str());

        line.Send (kLabel, { 'A' });
        line.Run (ProgramLine::kSettleCycles);
        Assert::AreEqual<int> (fast, line.PeekWord ("gap"), L"a new wait uses the last one");

        line.Beat (5);
        line.Run (100);
        Assert::AreEqual<int> (slow, line.PeekWord ("gap"), L"slow again");

        line.Beat (20, ProgramLine::kBeatCycles / 5);
        line.Run (100);
        Assert::AreEqual<int> (line.symbols["FLOOR"], line.PeekWord ("gap"), L"never below the floor");

        line.Send (CassoLinkCodec::kHello);
        line.Run (ProgramLine::kSettleCycles);
        Assert::AreEqual<int> (start, line.PeekWord ("gap"), L"the starting value again");
    }



    //  A packet can arrive at any cycle of the wait's count: in its first
    //  round, in one that counts past 255, and in the one that ends a gap. At
    //  115,200 baud and 1 MHz its second byte replaces its first 88 cycles
    //  later.
    TEST_METHOD (APacketDuringTheCount_IsReadWhole)
    {
        static constexpr Word      kGap     = 400;       // as measured on a fast Apple
        static constexpr uint64_t  kFind    = 20;
        static constexpr uint64_t  kFrom    = 3850;      // before the round's 256 polls end
        static constexpr uint64_t  kTo      = 4200;
        static constexpr Word      kCases[] = { 0, 255, kGap - 1 };

        ProgramLine  line;



        line.PokeWord ("gap", kGap);

        for (Word count : kCases)
        {
            for (uint64_t offset = kFrom; offset < kTo; offset++)
            {
                //  A byte that isn't a packet's starts the wait again.
                line.SendRaw ({ 0 });
                line.Run (kFind * 10);

                while (count != 0 && line.Peek ("waited") == 0)
                {
                    line.Run (kFind);
                }

                if (count != 0)
                {
                    line.PokeWord ("el",     count);
                    line.PokeWord ("quietn", count);
                }

                line.Run (offset);
                line.Send (kLabel, { 'A' });
                line.Run (ProgramLine::kBeatCycles);
                line.AssertReceived ({ kReady }, std::format (L"count {}, {} cycles in", count, offset).c_str());
            }
        }
    }


    //  An emulated Apple that runs faster for a while and then at its normal
    //  speed, in one wait: the PC is there throughout, and is found gone at the
    //  last speed's time.
    TEST_METHOD (ASpeedChangeDuringAWait_IsMeasured)
    {
        static constexpr int  kFaster = 20;
        ProgramLine           line;



        for (int change = 0; change < 3; change++)
        {
            line.Beat (3);
            line.Beat (3, ProgramLine::kBeatCycles * kFaster);
        }

        Assert::AreEqual<int> (1, line.Peek ("pcflag"), L"the PC is there at each speed");

        line.Beat (3);
        line.Run (7 * kSecond);
        Assert::AreEqual<int> (1, line.Peek ("pclost"), L"gone at the slower speed's time");
    }



    TEST_METHOD (AHello_HasOneReady_AndClearsTheLabelAndTheFullSend)
    {
        ProgramLine  line;



        line.Send (kLabel, { 'O', 'L', 'D' });
        line.Run (ProgramLine::kSettleCycles);
        line.AssertReceived ({ kReady }, L"the label");

        line.Send (CassoLinkCodec::kHello);
        line.Run (ProgramLine::kSettleCycles);
        line.AssertReceived ({ kReady }, L"one Ready");
        Assert::AreEqual (std::string(), Row (line, kRowLabel), L"no label");

        line.StartFullSend();
        Assert::AreNotEqual<int> (0, line.Peek ("fsmode"), L"a Full Send");

        line.Send (CassoLinkCodec::kHello);
        line.Run (ProgramLine::kSettleCycles);
        line.AssertReceived ({ kReady }, L"one Ready");
        Assert::AreEqual<int> (0, line.Peek ("fsmode"), L"the Full Send is over");
    }



    //  A new PC's Hello can arrive while a write waits for the last one's
    //  sector.
    TEST_METHOD (AHelloAtAWritesWait_EndsTheWrite)
    {
        ProgramLine  line (Dos33());



        StartWrite (line);
        line.Send (CassoLinkCodec::kHello);
        line.Run (ProgramLine::kSettleCycles);
        line.AssertReceived ({ kReady }, L"a Ready with no Status");
    }



    TEST_METHOD (ADamagedPacketAtMain_HasNoReady_UntilAResync)
    {
        std::vector<Byte>  packet = ProgramLine::Pack (kLabel, { 'B', 'A', 'D' });
        ProgramLine        line;



        packet.back() ^= 1;

        line.SendRaw (packet);
        line.Run (2 * kSecond);
        line.AssertReceived ({}, L"nothing is sent for a damaged packet");

        line.SendRaw ({ kResync });
        line.Run (ProgramLine::kSettleCycles);
        line.AssertReceived ({ kReady }, L"the resync's Ready");
    }



    //  Key with 0 is sent often enough that the PC, which waits two seconds
    //  for a byte, doesn't send a resync during a long pause.
    TEST_METHOD (APause_SendsAKeyWithZero_InsideTwoSeconds)
    {
        ProgramLine      line;
        CassoLinkPacket  packet;



        line.Send (kKey, { 0, 'W', 'A', 'I', 'T', 0 });

        for (int i = 0; i < 5; i++)
        {
            packet = line.AwaitPacket (kSecond * 3 / 2);
            Assert::AreEqual<int> (kKey, packet.command);
            Assert::AreEqual<int> (CassoLinkCodec::kKeyNone, packet.payload[0]);
        }
    }



    //  A pause ends at a resync, a Cancel, and a new connection's packet, and
    //  at no heartbeat.
    TEST_METHOD (APause_EndsAtAResync_ACancel_AndAHello)
    {
        static const std::vector<std::vector<Byte>>  s_kEnds = { { kResync }, { kCancel }, ProgramLine::Pack (CassoLinkCodec::kHello, {}) };
        ProgramLine                                  line;



        for (size_t i = 0; i < s_kEnds.size(); i++)
        {
            line.Send (kKey, { 0, 'W', 'A', 'I', 'T', 0 });
            line.Beat (5);
            line.AssertReceived ({}, L"the pause waits");

            line.SendRaw (s_kEnds[i]);
            line.Run (ProgramLine::kSettleCycles);
            line.AssertReceived ({ kReady }, std::format (L"end {}", i).c_str());

            line.Run (3 * kSecond);
            line.AssertReceived ({}, L"the pause is over");
        }
    }
};