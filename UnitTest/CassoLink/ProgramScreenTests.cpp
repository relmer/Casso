#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FixtureProvider.h"
#include "../EmuTests/TextScreenScraper.h"
#include "Core/TextEncoding.h"
#include "Devices/RamDevice.h"
#include "ProgramLine.h"
#include "ProgramRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramScreenTests
//
//  What the shim and the program draw on a //c's 40-column screen from the
//  host's packets: the shim's wait, the connection, the label, an error, the
//  history and a drive's bar. The session's text for each is covered by the
//  CassoLinkSessionTests unit tests; these check its place on the screen.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ProgramScreenTests)
{
public:

    static constexpr uint64_t  kSettleCycles = 30 * 17'030;   // for the program to draw after a packet
    static constexpr Byte      kFastControl  = 0x10;          // 115,200 baud
    static constexpr Byte      kCatalogTrack = 17;
    static constexpr uint64_t  kSecond       = ProgramLine::kClockHz;
    static constexpr Byte      kEscapeKey    = 0x1B;
    static constexpr Word      kKeyStrobe    = 0xC010;

    //  The program's text for a silent PC, a lost link, and a Full Send it ended.
    static constexpr const char *  kConnected  = "CassoLink: Connected";
    static constexpr const char *  kNoReply    = "CassoLink: No reply";
    static constexpr const char *  kLinkLost   = "--:-- Link lost: no reply from the PC";
    static constexpr const char *  kIncomplete = "Send ended incomplete";

    //  The rows, by their numbers on the text page.
    static constexpr int  kRowStatus       = 0;
    static constexpr int  kRowPort         = 1;
    static constexpr int  kRowWaiting      = 2;
    static constexpr int  kRowLabel        = 4;
    static constexpr int  kRowDrive1       = 7;
    static constexpr int  kRowBar2         = 11;
    static constexpr int  kRowError        = 13;
    static constexpr int  kRowHistoryTitle = 14;
    static constexpr int  kRowHistory1     = 15;
    static constexpr int  kRowHistory2     = 16;
    static constexpr int  kRowKeys         = 23;

    static std::vector<Byte>  Dos33()
    {
        FixtureProvider       fixtures;
        std::vector<uint8_t>  bytes;



        AssertSucceeded (fixtures.OpenFixture ("CassoExplorer/dos33.dsk", bytes));
        return std::vector<Byte> (bytes.begin(), bytes.end());
    }

    //  A row of the text page, with its trailing spaces cut, after the
    //  machine has run long enough to draw it.
    static std::string  Row (ProgramRig & rig, int row)
    {
        std::string  text;



        rig.machine.GetRunner().RunCycles (kSettleCycles);

        text = TextScreenScraper::Scrape40 (rig.machine.GetMemoryBus(), 0x0400)[(size_t) row];
        return text.substr (0, text.find_last_not_of (' ') + 1);
    }

    static void  AssertRow (ProgramRig & rig, int row, const std::string & text, const wchar_t * what)
    {
        std::string  drawn = Row (rig, row);



        Assert::AreEqual (text, drawn, (std::wstring (what) + L": " + TextEncoding::NarrowToWide (drawn)).c_str());
    }



    //  No host yet: the shim waits, at the speed it was built for.
    TEST_METHOD (TheShim_ShowsItsWait_AndItsSpeed)
    {
        ProgramRig  rig (std::vector<Byte> {}, {}, 9600);



        AssertRow (rig, kRowWaiting, "WAITING FOR THE PC ON:", L"the wait");
        AssertRow (rig, kRowLabel,   "SERIAL PORT 2, 9600",    L"the port and speed");
    }



    //  Once an operation is over, the host's Idle clears the label, and the
    //  program draws the connection, the link's speed and an idle drive.
    TEST_METHOD (AfterAnOperation_TheLabelIsClear_AndTheConnectionShown)
    {
        ProgramRig         rig (Dos33());
        const Byte         sector[] = { 0 };
        std::vector<Byte>  data;
        CassoLinkStatus    status;



        AssertSucceeded (rig.host->SetSpeed (kFastControl));
        AssertSucceeded (rig.host->SendLabel ("READING THE CATALOG OF D1"));
        AssertRow (rig, kRowLabel, "READING THE CATALOG OF D1", L"the label");

        AssertSucceeded (rig.host->ReadSectors (1, kCatalogTrack, sector, data, status));
        AssertRow (rig, kRowLabel, "READING THE CATALOG OF D1", L"the label between requests");
        AssertSucceeded (rig.host->FinishOperation());

        AssertRow (rig, kRowStatus, "CassoLink: Connected",  L"the status");
        AssertRow (rig, kRowPort,   "Serial port 2, 115200", L"the link's speed");
        AssertRow (rig, kRowLabel,  "",                      L"no label after the operation");
        AssertRow (rig, kRowError,  "",                      L"no error");
        AssertRow (rig, kRowDrive1, "D1: Idle",              L"drive 1");
    }



    //  A write to a protected disk: the error row has the disk's drive, not a
    //  track, and stays on the screen.
    TEST_METHOD (AWriteToAProtectedDisk_ShowsItsDrive_OnTheErrorRow)
    {
        ProgramRig         rig (Dos33());
        const Byte         sector[] = { 0 };
        std::vector<Byte>  data (256, 0x5A);
        CassoLinkStatus    status;



        rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->SetWriteProtected (true);

        AssertSucceeded (rig.host->WriteSectors (1, 9, sector, data, status));
        Assert::AreEqual<int> (CassoLinkHost::kErrorWriteProtected, status.error);

        AssertRow (rig, kRowError, "Error: Write-protected disk in D1", L"the error row");
        AssertRow (rig, kRowError, "Error: Write-protected disk in D1", L"the error row, a moment later");
    }



    //  Each line is the PC's time, then the text; the newest is on top, under
    //  the HISTORY row.
    TEST_METHOD (TheHistory_HasEachLine_NewestOnTop)
    {
        ProgramRig  rig ({});



        AssertSucceeded (rig.host->SetSpeed (kFastControl));
        AssertSucceeded (rig.host->SendLog (12, 30, "PC CONNECTED"));
        AssertSucceeded (rig.host->SendLog (12, 34, "OK  COPIED FROMPC TO D1"));

        AssertRow (rig, kRowHistoryTitle, "History:",                      L"the heading");
        AssertRow (rig, kRowHistory1,     "12:34 OK  COPIED FROMPC TO D1", L"the newest line");
        AssertRow (rig, kRowHistory2,     "12:30 PC CONNECTED",            L"the line before it");
    }



    //  Set columns to 80 on a //c: the odd columns of the status row are in
    //  main memory, with the connection at the row's right edge.
    TEST_METHOD (EightyColumns_PutTheOddColumnsInMainMemory)
    {
        struct Cell { Word at; char c; const wchar_t * what; };

        static constexpr Cell  kCells[] = { { 0x0400, 'a', L"column 1 of CassoLink" },
                                            { 0x0401, 's', L"column 3" },
                                            { 0x0406, 'n', L"column 13, in Connected" },
                                            { 0x0426, '2', L"column 77, in the connection at the right edge" },
                                            { 0x0427, '0', L"column 79, the speed's last digit" } };

        ProgramRig  rig ({});



        AssertSucceeded (rig.host->SetSpeed (kFastControl));
        AssertSucceeded (rig.host->SetColumns (true));
        rig.machine.GetRunner().RunCycles (kSettleCycles);

        for (const Cell & cell : kCells)
        {
            Assert::AreEqual<int> (cell.c | 0x80, (int) rig.machine.GetRefs().mainRamDev->GetData()[cell.at], cell.what);
        }
    }



    //  The bar has a cell for each track, so reads with no share of a
    //  whole-disk transfer draw no cells, and reads with one draw some.
    TEST_METHOD (TheDrivesBar_IsFilledOnlyByAWholeDiskTransfer)
    {
        ProgramRig         rig ({}, Dos33());
        const Byte         sector[] = { 0 };
        std::vector<Byte>  data;
        CassoLinkStatus    status;



        AssertSucceeded (rig.host->SetSpeed (kFastControl));

        AssertSucceeded (rig.host->ReadSectors (2, kCatalogTrack, sector, data, status));
        AssertRow (rig, kRowBar2, "", L"a listing's read");

        rig.host->SetProgress (0, 100);
        AssertSucceeded (rig.host->ReadSectors (2, kCatalogTrack, sector, data, status));
        Assert::AreNotEqual (std::string(), Row (rig, kRowBar2), L"a whole-disk transfer's read");
    }

    //  Measure track has its read's share of the bar: the bar is drawn at the
    //  share's start, where a read with no sector done yet draws it.
    TEST_METHOD (AMeasure_DrawsTheBarAtItsShare)
    {
        ProgramRig                   rig ({}, Dos33());
        const Byte                   sector[] = { 0 };
        std::vector<Byte>            data;
        CassoLinkStatus              status;
        CassoLinkHost::TrackMeasure  measure;
        std::string                  bar;



        AssertSucceeded (rig.host->SetSpeed (kFastControl));

        rig.host->SetProgress (60, 63);
        AssertSucceeded (rig.host->ReadSectors (2, kCatalogTrack, sector, data, status));

        rig.host->SetProgress (40, 43);
        AssertSucceeded (rig.host->MeasureTrack (2, kCatalogTrack, measure, status));
        Assert::AreEqual ((Byte) 0, status.error);

        bar = Row (rig, kRowBar2);
        Assert::IsTrue (bar.ends_with ("40%"), TextEncoding::NarrowToWide ("the measure's share: " + bar).c_str());
    }

    //  A Full Send whose PC connects again, as after the line is closed during
    //  a raw capture, ends on the standard screen with empty bars, not the
    //  read's.
    TEST_METHOD (AFullSendWhosePCConnectsAgain_EndsWithEmptyBars)
    {
        ProgramRig         rig ({}, Dos33());
        const Byte         sector[] = { 0 };
        std::vector<Byte>  data;
        CassoLinkStatus    status;



        AssertSucceeded (rig.host->SetSpeed (kFastControl));
        AssertSucceeded (rig.host->SendSessionScreen (true, 0, { "Full Send" }));

        rig.host->SetProgress (0, 100);
        AssertSucceeded (rig.host->ReadSectors (2, kCatalogTrack, sector, data, status));

        AssertSucceeded (rig.host->PromptReady());
        AssertRow (rig, kRowBar2, "", L"after the new connection");
    }

    //  A Full Send the PC ends, as with Cancel during a raw capture, ends on the
    //  standard screen with empty bars, not the last read's.
    TEST_METHOD (AFullSendThePCEnds_EndsWithEmptyBars)
    {
        ProgramRig         rig ({}, Dos33());
        const Byte         sector[] = { 0 };
        std::vector<Byte>  data;
        CassoLinkStatus    status;



        AssertSucceeded (rig.host->SetSpeed (kFastControl));
        AssertSucceeded (rig.host->SendSessionScreen (true, 0, { "Full Send" }));

        rig.host->SetProgress (0, 100);
        AssertSucceeded (rig.host->ReadSectors (2, kCatalogTrack, sector, data, status));

        rig.host->SetProgress (0, 0);
        AssertSucceeded (rig.host->SendSessionScreen (false, 0, {}));
        AssertRow (rig, kRowBar2, "", L"after the session");
    }

    //  A PC that connects while the Apple waits at a Full Send's pause, as when
    //  CE closes there, returns it to the standard screen, and its Ready
    //  reports the change.
    TEST_METHOD (APCThatConnectsAtAFullSendsPause_EndsIt)
    {
        static constexpr uint64_t  kWaitCycles = 3 * 1'020'484;
        ProgramRig                 rig ({}, Dos33());
        const Byte                 prompt[] = { CassoLinkCodec::kWaitKeys, 0xC9, 0xCE, 0 };
        std::vector<Byte>          packet;
        std::string                keys;
        std::string                head;



        AssertSucceeded (rig.host->SetSpeed (kFastControl));
        AssertSucceeded (rig.host->SendSessionScreen (true, 0, { "Full Send", "Sent 21   Dup 2   Bad 2" }));
        rig.machine.GetRunner().RunCycles (kSettleCycles);

        //  A Wait for key from the first CE, which closes before a key is pressed.
        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kWaitForKey, prompt, packet));
        AssertSucceeded (rig.stream->Write (packet.data(), packet.size()));
        rig.machine.GetRunner().RunCycles (kWaitCycles);

        rig.host = std::make_unique<CassoLinkHost> (rig.stream, rig.folder, [] () { return std::array<Byte, 4> {}; });

        AssertSucceeded (rig.host->SetColumns (true));
        Assert::AreEqual (S_OK, rig.host->ClearSessionScreen(), L"a Ready reports the standard screen");
        rig.machine.GetRunner().RunCycles (kSettleCycles);

        keys = TextScreenScraper::Scrape (rig.machine)[(size_t) kRowKeys];
        head = TextScreenScraper::Scrape (rig.machine)[(size_t) kRowHistoryTitle];

        Assert::IsTrue (keys.find ("F: Full Send") != std::string::npos, TextEncoding::NarrowToWide ("the keys after the PC connects: " + keys).c_str());
        Assert::IsTrue (head.find ("History:") != std::string::npos, TextEncoding::NarrowToWide ("the history's title: " + head).c_str());
    }

    static std::string  Row (ProgramLine & line, int row)
    {
        std::string  text = TextScreenScraper::Scrape40 (line.rig.machine.GetMemoryBus(), 0x0400)[(size_t) row];



        return text.substr (0, text.find_last_not_of (' ') + 1);
    }

    static void  AssertRow (ProgramLine & line, int row, const std::string & text, const wchar_t * what)
    {
        std::string  drawn = Row (line, row);



        Assert::AreEqual (text, drawn, (std::wstring (what) + L": " + TextEncoding::NarrowToWide (drawn)).c_str());
    }

    //  Two sectors' write, up to its wait for the first.
    static void  StartWrite (ProgramLine & line)
    {
        line.Send (CassoLinkCodec::kWriteSectors, { 1, 0, 2, 3, 4, 0, 0 });
        Assert::AreEqual<int> (CassoLinkCodec::kAcknowledge, line.AwaitPacket (5 * kSecond).command, L"the first sector requested");
        line.Beat (3);
    }

    //  A Full Send's pause, with `text` for its prompt.
    static void  StartPause (ProgramLine & line, const std::string & text)
    {
        std::vector<Byte>  prompt = { 0 };



        prompt.insert (prompt.end(), text.begin(), text.end());
        prompt.push_back (0);
        line.Send (CassoLinkCodec::kWaitForKey, prompt);
        line.Run (ProgramLine::kSettleCycles);
        AssertRow (line, kRowHistory1, text, L"the pause's prompt");
    }

    //  The row for the PC changes a second after its last byte, and changes
    //  back at its next one. The wait goes on.
    TEST_METHOD (ASilentPC_IsOnTheStatusRow_UntilItsNextPacketOrResync)
    {
        ProgramLine  line;



        line.Beat (5);
        line.Run (4 * kSecond / 5);
        AssertRow (line, kRowStatus, kConnected, L"under a second");

        line.Run (kSecond / 2);
        AssertRow (line, kRowStatus, kNoReply, L"after a second");
        line.AssertReceived ({}, L"nothing is sent");

        line.Beat (3, ProgramLine::kBeatCycles);
        AssertRow (line, kRowStatus, kNoReply, L"a packet can follow a heartbeat, so nothing is drawn");
        Assert::AreEqual<int> (line.symbols.at ("PCROW"), line.Peek ("pcflag"), L"but the PC is back");

        line.SendRaw ({ CassoLinkCodec::kStreamResync });
        line.Run (ProgramLine::kSettleCycles);
        AssertRow (line, kRowStatus, kConnected, L"after a resync");
        line.AssertReceived ({ CassoLinkCodec::kReady }, L"one Ready");

        line.Run (2 * kSecond);
        AssertRow (line, kRowStatus, kNoReply, L"silent again");
        line.Send (CassoLinkCodec::kLabel, { 'A' });
        line.Run (ProgramLine::kSettleCycles);
        AssertRow (line, kRowStatus, kConnected, L"after a packet");
    }

    //  Before the PC's first packet there is no reply to miss.
    TEST_METHOD (WithNoPCYet_TheStatusRowReadsWaiting)
    {
        ProgramLine  line;



        line.Beat (5);
        line.PokeByte ("pcflag", 0);
        line.Run (7 * kSecond);

        Assert::AreEqual<int> (0, line.Peek ("pcflag"), L"no PC yet");
        AssertRow (line, kRowHistory1, "", L"no link was lost");
    }

    //  The row is drawn in the middle of a write but not of a packet, and
    //  neither loses anything.
    TEST_METHOD (ASilenceInsideAPacketAndAWrite_ChangesNeither)
    {
        std::vector<Byte>  packet = ProgramLine::Pack (CassoLinkCodec::kLabel, { 'L', 'A', 'T', 'E' });
        std::vector<Byte>  data   (CassoLinkHost::kSectorSize, 0);
        CassoLinkPacket    status;
        ProgramLine        line   (Dos33());



        for (size_t i = 0; i < data.size(); i++)
        {
            data[i] = (Byte) (i * 7);
        }

        line.Beat (3);
        line.SendRaw (std::vector<Byte> (packet.begin(), packet.begin() + 6));
        line.Run (2 * kSecond);
        AssertRow (line, kRowStatus, kConnected, L"inside a packet");
        line.SendRaw (std::vector<Byte> (packet.begin() + 6, packet.end()));
        line.Run (ProgramLine::kSettleCycles);
        line.AssertReceived ({ CassoLinkCodec::kReady }, L"the packet is taken");
        AssertRow (line, kRowLabel,  "LATE",     L"the label");
        AssertRow (line, kRowStatus, kConnected, L"after the packet");

        StartWrite (line);

        for (Byte sector : { (Byte) 3, (Byte) 4 })
        {
            std::vector<Byte>  wire;
            std::vector<Byte>  escaped;



            AssertSucceeded (CassoLinkCodec::EncodeSectorNibbles (0, sector, data, wire));
            CassoLinkCodec::EscapeStream (wire, escaped);

            line.Run (2 * kSecond);
            AssertRow (line, kRowStatus, kNoReply, L"at the wait for a sector");
            line.SendRaw (std::vector<Byte> (escaped.begin(), escaped.begin() + 100));
            line.Run (2 * kSecond);
            line.SendRaw (std::vector<Byte> (escaped.begin() + 100, escaped.end()));
            status = line.AwaitPacket (10 * kSecond);
        }

        Assert::AreEqual<int> (CassoLinkCodec::kStatus,    status.command,    L"the write ends");
        Assert::AreEqual<int> (2,                          status.payload[3], L"both sectors written");
        Assert::AreEqual<int> (CassoLinkHost::kErrorNone,  status.payload[4], L"with no error");
    }

    //  Escape ends an operation only while the PC is silent, and a second one
    //  ends CassoLink.
    TEST_METHOD (EscapeWithASilentPC_EndsTheOperation_AndThenCassoLink)
    {
        ProgramLine  line (Dos33());



        StartWrite (line);
        line.rig.Press (kEscapeKey);
        line.Beat (10);
        line.AssertReceived ({}, L"Escape does nothing while the PC is there");
        line.rig.machine.GetMemoryBus().ReadByte (kKeyStrobe);

        line.Run (2 * kSecond);
        Assert::IsTrue (line.IsMotorOn(), L"the write waits");
        line.rig.Press (kEscapeKey);
        line.Run (ProgramLine::kSettleCycles);
        line.AssertReceived ({ CassoLinkCodec::kReady }, L"a Ready with no Status");
        AssertRow (line, kRowStatus, kNoReply, L"no byte came");
        AssertRow (line, kRowDrive1, "D1: Idle", L"the drive");

        line.Run (2 * kSecond);
        Assert::IsFalse (line.IsMotorOn(), L"the motor is off");
        AssertRow (line, kRowStatus, kNoReply, L"the row stays");

        line.rig.Press (kEscapeKey);
        line.Run (ProgramLine::kSettleCycles);
        line.SendRaw ({ CassoLinkCodec::kStreamResync });
        line.Run (ProgramLine::kSettleCycles);
        line.AssertReceived ({}, L"no program to reply");
    }

    //  Five seconds after its last byte the PC is gone: the motor stops, and
    //  the history has it once.
    TEST_METHOD (APCGoneDuringAWrite_StopsTheMotor_AndIsInTheHistoryOnce)
    {
        ProgramLine  line (Dos33());



        StartWrite (line);
        line.Run (4 * kSecond);
        Assert::IsTrue (line.IsMotorOn(), L"four seconds are not enough");
        AssertRow (line, kRowHistory1, "", L"nor in the history");

        line.Run (40 * kSecond);
        Assert::IsFalse (line.IsMotorOn(), L"the motor is off");
        AssertRow (line, kRowStatus,   kNoReply,  L"the status row");
        AssertRow (line, kRowHistory1, kLinkLost, L"the history");
        AssertRow (line, kRowHistory2, "",        L"once");
        line.AssertReceived ({}, L"the write waits on");
    }

    //  A Full Send's screen has its end, at a pause or between requests, until
    //  Escape or a new connection. The history then has the lost link.
    TEST_METHOD (APCGoneDuringAFullSend_IsOnItsScreen_UntilEscapeOrAHello)
    {
        for (bool isPause : { false, true })
        {
            for (bool isEscape : { false, true })
            {
                std::wstring  what = std::format (L"{}, {}: ", isPause ? L"at a pause" : L"between requests", isEscape ? L"Escape" : L"a Hello");
                ProgramLine   line (Dos33());



                line.Beat (3);
                line.StartFullSend();

                if (isPause)
                {
                    StartPause (line, "Press Space");
                }

                line.Beat (3);
                line.Run (2 * kSecond);
                AssertRow (line, kRowStatus, kNoReply, (what + L"the status row").c_str());

                line.Run (7 * kSecond);
                AssertRow (line, kRowHistory1, kIncomplete, (what + L"the screen").c_str());
                Assert::IsFalse (line.IsMotorOn(), (what + L"the motor").c_str());
                line.TakePackets();

                if (isEscape)
                {
                    line.rig.Press (kEscapeKey);
                }
                else
                {
                    line.Send (CassoLinkCodec::kHello);
                }

                line.Run (2 * ProgramLine::kSettleCycles);
                line.AssertReceived ({ CassoLinkCodec::kReady }, (what + L"one Ready").c_str());
                AssertRow (line, kRowHistoryTitle, "History:", (what + L"the standard screen").c_str());
                AssertRow (line, kRowHistory1,     kLinkLost,  (what + L"the history").c_str());
                AssertRow (line, kRowStatus, isEscape ? kNoReply : kConnected, (what + L"the row after it").c_str());
            }
        }
    }

    //  A PC that is there at a pause for longer than five seconds, with a
    //  heartbeat each 50 ms, is not reported.
    TEST_METHOD (AHeartbeatAtAPause_KeepsThePCConnected)
    {
        ProgramLine  line;



        line.Beat (3);
        line.StartFullSend();
        StartPause (line, "Press Space");
        line.Beat (160);
        AssertRow (line, kRowStatus,   kConnected,    L"the status row");
        AssertRow (line, kRowHistory1, "Press Space", L"the prompt");

        line.Run (2 * kSecond);
        AssertRow (line, kRowStatus, kNoReply, L"with no heartbeat");
        line.Beat (3);
        AssertRow (line, kRowStatus, kConnected, L"with one again");
    }
};
