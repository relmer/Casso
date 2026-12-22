#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FixtureProvider.h"
#include "../EmuTests/TextScreenScraper.h"
#include "Core/TextEncoding.h"
#include "Devices/RamDevice.h"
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
        ProgramRig  rig ({}, {}, 9600);



        AssertRow (rig, kRowWaiting, "WAITING FOR THE PC ON:", L"the wait");
        AssertRow (rig, kRowLabel,   "SERIAL PORT 2, 9600",    L"the port and speed");
    }



    //  Once a request is over, the host's Idle clears the label, and the
    //  program draws the connection, the link's speed and an idle drive.
    //  The Idle is the reply to the program's next Ready. An Idle sent
    //  before the Ready arrives while the program draws and sends, and each
    //  byte is overwritten by the next in the //c's serial chip, which has a
    //  one-byte receive register.
    TEST_METHOD (AfterARequest_TheLabelIsClear_AndTheConnectionShown)
    {
        static constexpr DWORD  kReadyTimeoutMs = 2000;   // the program sends a Ready each second

        ProgramRig         rig (Dos33());
        const Byte         sector[] = { 0 };
        std::vector<Byte>  data;
        CassoLinkStatus    status;



        AssertSucceeded (rig.host->SetSpeed (kFastControl));
        AssertSucceeded (rig.host->SendLabel ("READING THE CATALOG OF D1"));
        AssertRow (rig, kRowLabel, "READING THE CATALOG OF D1", L"the label");

        AssertSucceeded (rig.host->ReadSectors (1, kCatalogTrack, sector, data, status));
        AssertSucceeded (rig.host->ServeOne (kReadyTimeoutMs));

        AssertRow (rig, kRowStatus, "CassoLink: Connected",  L"the status");
        AssertRow (rig, kRowPort,   "Serial port 2, 115200", L"the link's speed");
        AssertRow (rig, kRowLabel,  "",                      L"no label after the request");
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

    //  A Full Send whose PC goes silent during a read, as when the line is
    //  closed during a raw capture, ends on the standard screen with empty
    //  bars, not the read's.
    TEST_METHOD (AFullSendWhosePCIsGone_EndsWithEmptyBars)
    {
        static constexpr uint64_t  kGoneCycles = 7 * 1'020'484;   // past the program's PCGONE seconds
        ProgramRig                 rig ({}, Dos33());
        const Byte                 sector[] = { 0 };
        std::vector<Byte>          data;
        CassoLinkStatus            status;



        AssertSucceeded (rig.host->SetSpeed (kFastControl));
        AssertSucceeded (rig.host->SendSessionScreen (true, 0, { "Full Send" }));

        rig.host->SetProgress (0, 100);
        AssertSucceeded (rig.host->ReadSectors (2, kCatalogTrack, sector, data, status));

        rig.machine.GetRunner().RunCycles (kGoneCycles);
        AssertRow (rig, kRowBar2, "", L"with the PC gone");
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
};
