#include "Pch.h"

#include "CassoExplorer/FullSendDialog.h"
#include "CassoLink/FullSend/FullSendManifest.h"
#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"
#include "../Dxui/MockDxuiPainter.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "../Dxui/MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDialogTests
//
//  The Full Send window's text: the state line, a drive's lines, the totals
//  and a disk's status.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FullSendDialogTests)
{
public:

    TEST_METHOD (TheStateLine_IsASentenceForEachActivity)
    {
        FullSendSnapshot  snapshot;



        Assert::AreEqual (std::wstring (L"No Full Send is in progress. Press F on the computer's CassoLink screen to start one."), FullSendPanel::DescribeActivity (snapshot));

        snapshot.activity = FullSendActivity::Starting;
        Assert::AreEqual (std::wstring (L"The computer is waiting for disks to send."), FullSendPanel::DescribeActivity (snapshot), L"No model");
        Assert::AreEqual (std::wstring (L"The Apple //c is waiting for disks to send."), FullSendPanel::DescribeActivity (snapshot, L"Apple //c (ROM 3)"), L"The model without its ROM");

        snapshot.activity = FullSendActivity::WaitingForDisk;
        Assert::AreEqual (std::wstring (L"The Apple //e is waiting for more disks to send."), FullSendPanel::DescribeActivity (snapshot, L"Apple //e"));

        snapshot.activity = FullSendActivity::Sending;
        snapshot.drive    = 2;
        Assert::AreEqual (std::wstring (L"Sending the disk in drive 2."), FullSendPanel::DescribeActivity (snapshot));

        snapshot.activity = FullSendActivity::Capturing;
        snapshot.drive    = 1;
        Assert::AreEqual (std::wstring (L"The disk in drive 1 is likely copy-protected; using raw capture mode."), FullSendPanel::DescribeActivity (snapshot));

        snapshot.activity = FullSendActivity::WaitingForApple;
        snapshot.waited   = 7.2;
        Assert::AreEqual (std::wstring (L"Waiting for the computer to reply, 0:07."), FullSendPanel::DescribeActivity (snapshot));

        snapshot.activity = FullSendActivity::Ended;
        snapshot.reason   = "Q was pressed on the Apple.";
        Assert::AreEqual (std::wstring (L"The session ended. Q was pressed on the Apple."), FullSendPanel::DescribeActivity (snapshot));
    }



    TEST_METHOD (ADrivesLines_HaveItsStateFileSystemAndTimes)
    {
        FullSendDriveStatus  drive;



        Assert::AreEqual (std::wstring (L"No disk read yet"), FullSendPanel::DescribeDrive (drive));
        Assert::AreEqual (std::wstring(), FullSendPanel::DescribeTimes (drive));
        Assert::AreEqual (std::wstring(), FullSendPanel::DescribeCapture (drive));

        drive.state      = FullSendDiskState::Sending;
        drive.verified   = true;
        drive.fileSystem = "DOS 3.3";
        drive.elapsed    = 21.0;
        Assert::AreEqual (std::wstring (L"Sending, with verification, DOS 3.3"), FullSendPanel::DescribeDrive (drive));
        Assert::AreEqual (std::wstring (L"0:21 elapsed"), FullSendPanel::DescribeTimes (drive), L"no time left before there is a rate");

        drive.secondsLeft = 74.0;
        Assert::AreEqual (std::wstring (L"0:21 elapsed, about 1:14 left"), FullSendPanel::DescribeTimes (drive));

        drive.state   = FullSendDiskState::Sent;
        drive.elapsed = 3725.0;
        Assert::AreEqual (std::wstring (L"Took 1:02:05"), FullSendPanel::DescribeTimes (drive));
    }



    TEST_METHOD (ADoneRawCapturesDriveLine_HasItsTimeOnTheDiskAndOnTheLine)
    {
        FullSendDriveStatus  drive;



        drive.state       = FullSendDiskState::Sent;
        drive.elapsed     = 1757.0;
        drive.diskSeconds = 730.0;
        drive.lineSeconds = 1757.0;
        Assert::AreEqual (std::wstring (L"Took 29:17"), FullSendPanel::DescribeTimes (drive), L"a disk sent by sectors has no split");

        drive.positions.assign (FullSendDriveStatus::kPositions, FullSendPositionMark::Read);
        Assert::AreEqual (std::wstring (L"Took 29:17 ") + s_kpszMiddleDot + L" 12:10 on the disk, 29:17 on the line", FullSendPanel::DescribeTimes (drive));

        drive.state = FullSendDiskState::Capturing;
        Assert::AreEqual (std::wstring::npos, FullSendPanel::DescribeTimes (drive).find (L"on the disk"), L"a capture under way has no split");
    }



    TEST_METHOD (ADoneDisksRow_HasARawCapturesTimeOnTheDiskAndOnTheLine)
    {
        FullSendDoneDisk  disk;



        disk.row.status = FullSendManifest::kStatusRawCapture;
        Assert::AreEqual (std::wstring (L"Raw capture"), FullSendPanel::DescribeDone (disk), L"no time, no split");

        disk.diskSeconds = 730.0;
        disk.lineSeconds = 1757.0;
        Assert::AreEqual (std::wstring (L"Raw capture ") + s_kpszMiddleDot + L" 12:10 on the disk, 29:17 on the line", FullSendPanel::DescribeDone (disk));

        disk.row.boot = FullSendManifest::kBootBooted;
        Assert::AreEqual (std::wstring (L"Raw capture, boots ") + s_kpszMiddleDot + L" 12:10 on the disk, 29:17 on the line", FullSendPanel::DescribeDone (disk));

        disk            = FullSendDoneDisk();
        disk.row.status = FullSendManifest::kStatusSent;
        Assert::AreEqual (std::wstring (L"Sent"), FullSendPanel::DescribeDone (disk), L"a sector image has no split");
    }



    TEST_METHOD (A35InchDrivesLine_HasItsSizeBlocksReadAndUnreadableBlocks)
    {
        FullSendDriveStatus  drive;



        drive.blocks     = 1600;
        drive.blocksRead = 400;
        drive.state      = FullSendDiskState::Sending;
        Assert::AreEqual (std::wstring (L"800K, 400 of 1600 blocks read"), FullSendPanel::DescribeBlocks (drive));

        drive.badBlocks = 1;
        Assert::AreEqual (std::wstring (L"800K, 400 of 1600 blocks read, 1 unreadable block"), FullSendPanel::DescribeBlocks (drive));

        drive.state     = FullSendDiskState::Sent;
        drive.badBlocks = 2;
        Assert::AreEqual (std::wstring (L"800K, 2 unreadable blocks"), FullSendPanel::DescribeBlocks (drive));
    }



    //  A disk whose free blocks aren't read has the count of the others.
    TEST_METHOD (A35InchDiskWithFreeBlocksSkipped_CountsTheUsedOnes)
    {
        FullSendDriveStatus  drive;



        drive.blocks     = 1600;
        drive.skipped    = 1500;
        drive.blocksRead = 40;
        drive.state      = FullSendDiskState::Sending;
        Assert::AreEqual (std::wstring (L"800K, 40 of 100 used blocks read"), FullSendPanel::DescribeBlocks (drive));
    }



    //  A disk written from an image counts its blocks written.
    TEST_METHOD (A35InchDiskBeingWritten_CountsBlocksWritten)
    {
        FullSendDriveStatus  drive;



        drive.blocks     = 1600;
        drive.blocksRead = 400;
        drive.writing    = true;
        drive.state      = FullSendDiskState::Sending;

        Assert::AreEqual (std::wstring (L"800K, 400 of 1600 blocks written"), FullSendPanel::DescribeBlocks (drive));
    }



    TEST_METHOD (ARawCapturesLine_HasThePassTrackAndRead_ThenItsTwoTimes)
    {
        FullSendDriveStatus  drive;



        drive.state = FullSendDiskState::Capturing;
        drive.positions.assign (FullSendDriveStatus::kPositions, FullSendPositionMark::Unread);
        Assert::AreEqual (std::wstring (L"Raw capture: starting"), FullSendPanel::DescribeCapture (drive));

        drive.pass     = 2;
        drive.position = 49;
        drive.read     = 1;
        drive.reads    = 3;
        Assert::AreEqual (std::wstring (L"Raw capture: between tracks, track 12.25, read 1 of 3"), FullSendPanel::DescribeCapture (drive));

        //  A read after the first kWholeReads times the track's zero bits.
        drive.pass     = 1;
        drive.position = 16;
        drive.read     = 7;
        drive.reads    = 11;
        Assert::AreEqual (std::wstring (L"Raw capture: whole tracks, track 4.00, measuring timing 7 of 11"), FullSendPanel::DescribeCapture (drive));

        drive.state       = FullSendDiskState::Sent;
        drive.diskSeconds = 143.0;
        drive.lineSeconds = 303.0;
        Assert::AreEqual (std::wstring (L"Raw capture: 2:23 on the disk, 5:03 on the line"), FullSendPanel::DescribeCapture (drive));
    }



    TEST_METHOD (TheStatusBarsLine_HasTheDriveDiskPercentTimeLeftAndDisksDone)
    {
        FullSendSnapshot  snapshot;



        Assert::AreEqual (std::wstring(), FullSendPanel::DescribeSummary (snapshot), L"No session");

        snapshot.activity          = FullSendActivity::Sending;
        snapshot.drive             = 1;
        snapshot.drives[0].title   = "GAMES DISK";
        snapshot.drives[0].percent = 42;
        Assert::AreEqual (std::wstring (L"Full Send: drive 1, GAMES DISK, 42%, 0 disks done"), FullSendPanel::DescribeSummary (snapshot), L"No time left before there is a rate");

        snapshot.activity              = FullSendActivity::Capturing;
        snapshot.drives[0].title       = "0023";
        snapshot.drives[0].secondsLeft = 190.0;
        snapshot.totals.sent           = 1;
        Assert::AreEqual (std::wstring (L"Full Send: drive 1, 0023, raw capture, 42%, about 3:10 left, 1 disk done"), FullSendPanel::DescribeSummary (snapshot));

        snapshot.activity          = FullSendActivity::WaitingForDisk;
        snapshot.totals.duplicates = 1;
        Assert::AreEqual (std::wstring (L"Full Send: waiting for a disk, 2 disks done"), FullSendPanel::DescribeSummary (snapshot));
        Assert::AreEqual (std::wstring (L"Full Send on Serial (any port): waiting for a disk, 2 disks done"), FullSendPanel::DescribeSummary (snapshot, L"Serial (any port)"), L"With its connection");
    }



    TEST_METHOD (AMapCellsTip_HasItsTrackAndWhatItsMarkMeans)
    {
        FullSendDriveStatus  drive;



        Assert::AreEqual (std::wstring (L"Track 12: not read yet"), FullSendPanel::DescribeCell (drive, 48));

        drive.tracks[12] = FullSendTrackMark::Verified;
        Assert::AreEqual (std::wstring (L"Track 12: read and verified"), FullSendPanel::DescribeCell (drive, 48));

        drive.tracks[12] = FullSendTrackMark::Unreadable;
        Assert::AreEqual (std::wstring (L"Track 12: a sector could not be read"), FullSendPanel::DescribeCell (drive, 48));

        //  In a raw capture a cell has its position's mark, not the mark of
        //  the sector read before it.
        drive.positions.assign (FullSendDriveStatus::kPositions, FullSendPositionMark::Unread);
        drive.positions[48] = FullSendPositionMark::Read;
        drive.positions[49] = FullSendPositionMark::Unstable;
        Assert::AreEqual (std::wstring (L"Track 12: read"), FullSendPanel::DescribeCell (drive, 48));
        Assert::AreEqual (std::wstring (L"Track 12.25: the reads differ in length"), FullSendPanel::DescribeCell (drive, 49));
    }



    TEST_METHOD (ATracksTip_InARawCapture_ListsOnlyTheQuarterTracksRead)
    {
        FullSendDriveStatus  drive;
        std::wstring         lastTip;



        drive.tracks[12] = FullSendTrackMark::Verified;
        Assert::AreEqual (std::wstring (L"Track 12: read and verified"), FullSendPanel::DescribeTrack (drive, 12));

        drive.positions.assign (FullSendDriveStatus::kPositions, FullSendPositionMark::Unread);
        drive.positions[48] = FullSendPositionMark::Read;
        drive.positions[49] = FullSendPositionMark::Weak;
        drive.positions[50] = FullSendPositionMark::Skipped;
        drive.positions[51] = FullSendPositionMark::Unstable;
        Assert::AreEqual (std::wstring (L"Track 12: read\n"
                                        L"Track 12.25: weak bits which read differently each time\n"
                                        L"Track 12.75: the reads differ in length"),
                          FullSendPanel::DescribeTrack (drive, 12));

        //  A track with no quarter track read has one line, as the last track
        //  does, with no quarter tracks past the end of the map.
        drive.positions[52] = FullSendPositionMark::Read;
        drive.positions[53] = FullSendPositionMark::Skipped;
        Assert::AreEqual (std::wstring (L"Track 13: read"), FullSendPanel::DescribeTrack (drive, 13));

        lastTip = FullSendPanel::DescribeTrack (drive, FullSendDriveStatus::kTracks - 1);
        Assert::AreEqual ((std::ptrdiff_t) 0, std::count (lastTip.begin(), lastTip.end(), L'\n'));
    }



    TEST_METHOD (TheTotals_HaveTheAverageAndSizeOnceADiskIsSent)
    {
        FullSendTotals  totals;



        totals.elapsed = 65.0;
        Assert::AreEqual (std::wstring (L"0 sent ") + s_kpszMiddleDot + L" 1:05 active, 0:00 idle", FullSendPanel::DescribeTotals (totals));

        totals.sent        = 2;
        totals.duplicates  = 1;
        totals.rawCaptures = 1;
        totals.average     = 26.0;
        totals.bytes       = 2 * 143360;
        Assert::AreEqual (std::wstring (L"2 sent, 1 duplicate, 1 raw capture ") + s_kpszMiddleDot + L" 1:05 active, 0:00 idle, 0:26 per disk, 0.3 MB", FullSendPanel::DescribeTotals (totals));
    }



    TEST_METHOD (TheTotals_HaveTheRawCapturesTimeOnTheDiskAndOnTheLine)
    {
        FullSendTotals  totals;



        totals.sent        = 2;
        totals.rawCaptures = 2;
        totals.elapsed     = 65.0;
        totals.average     = 26.0;
        totals.bytes       = 2 * 143360;
        Assert::AreEqual (std::wstring::npos, FullSendPanel::DescribeTotals (totals).find (L"on the disk"));

        totals.captureDiskSeconds = 3302.0;
        totals.captureLineSeconds = 4844.0;
        Assert::AreEqual (std::wstring (L"2 sent, 2 raw captures ") + s_kpszMiddleDot + L" 1:05 active, 0:00 idle, 0:26 per disk, 0.3 MB "
                          + s_kpszMiddleDot + L" 55:02 on the disk, 1:20:44 on the line", FullSendPanel::DescribeTotals (totals));
    }



    TEST_METHOD (ADisksStatus_IsItsManifestRowInWords)
    {
        FullSendRow  row;



        row.status = FullSendManifest::kStatusSent;
        Assert::AreEqual (std::wstring (L"Sent"), FullSendPanel::DescribeStatus (row));

        row.verification = FullSendManifest::kVerifyFull;
        Assert::AreEqual (std::wstring (L"Sent, verified"), FullSendPanel::DescribeStatus (row));

        row.unreliable = 1;
        Assert::AreEqual (std::wstring (L"1 unreliable sector"), FullSendPanel::DescribeStatus (row));

        row.unreadable = 3;
        Assert::AreEqual (std::wstring (L"3 unreadable sectors"), FullSendPanel::DescribeStatus (row));

        row.status = FullSendManifest::kStatusRawCapture;
        Assert::AreEqual (std::wstring (L"Raw capture"), FullSendPanel::DescribeStatus (row));

        row.boot = FullSendManifest::kBootBooted;
        Assert::AreEqual (std::wstring (L"Raw capture, boots"), FullSendPanel::DescribeStatus (row));

        row.boot = FullSendManifest::kBootDidNotBoot;
        Assert::AreEqual (std::wstring (L"Raw capture, did not boot"), FullSendPanel::DescribeStatus (row));

        row.fsCheck = FullSendManifest::kCheckNone;
        Assert::AreEqual (std::wstring (L"Raw capture, did not boot"), FullSendPanel::DescribeStatus (row), L"The status implies no standard file system");

        row.status = FullSendManifest::kStatusSent;
        Assert::AreEqual (std::wstring (L"3 unreadable sectors, did not boot, no standard file system"), FullSendPanel::DescribeStatus (row));

        row.status  = FullSendManifest::kStatusSent;
        row.boot    = FullSendManifest::kBootBooted;
        row.fsCheck = FullSendManifest::kCheckBad;
        Assert::AreEqual (std::wstring (L"3 unreadable sectors, boots, file system bad"), FullSendPanel::DescribeStatus (row));

        row.unreadable = 0;
        row.unreliable = 0;
        row.fsCheck    = FullSendManifest::kCheckOk;
        Assert::AreEqual (std::wstring (L"Sent, verified, boots, file system OK"), FullSendPanel::DescribeStatus (row));

        row.fsCheck = FullSendManifest::kCheckSuspect;
        Assert::AreEqual (std::wstring (L"Sent, verified, boots, file system possible inconsistencies"), FullSendPanel::DescribeStatus (row));

        row.status      = FullSendManifest::kStatusDuplicate;
        row.duplicateOf = "0001 HELLO.dsk";
        Assert::AreEqual (std::wstring (L"Duplicate of 0001 HELLO.dsk"), FullSendPanel::DescribeStatus (row));
    }



    TEST_METHOD (EndSession_AppliesOnlyWhileASessionRuns)
    {
        FullSendSnapshot  snapshot;



        Assert::IsFalse (FullSendDialog::IsRunning (snapshot));

        snapshot.activity = FullSendActivity::WaitingForDisk;
        Assert::IsTrue (FullSendDialog::IsRunning (snapshot));

        snapshot.activity = FullSendActivity::Ended;
        Assert::IsFalse (FullSendDialog::IsRunning (snapshot));
    }



    //  Three disks done, the newest first, one of them a duplicate with no
    //  image, and two activity lines.
    static FullSendPanel::View  MakeView()
    {
        FullSendPanel::View  view;
        FullSendDoneDisk     disk;



        view.snapshot.activity = FullSendActivity::WaitingForDisk;

        for (const char * file : { "0003 Archon.woz", "", "0001.dsk" })
        {
            disk.row.file   = file;
            disk.row.status = (*file == '\0') ? FullSendManifest::kStatusDuplicate : FullSendManifest::kStatusSent;
            disk.seconds    = 30.0;
            view.snapshot.disks.push_back (disk);
        }

        view.snapshot.lines = { { "10:00:01", "0001.dsk was sent." }, { "10:02:15", "0003 Archon.woz was sent." } };

        return view;
    }

    //  The top of the text call drawn with `line`, or -1.
    static float  FindTextTop (const MockDxuiTextRenderer & text, const std::wstring & line)
    {
        auto  found = std::find_if (text.Calls().begin(), text.Calls().end(), [&line] (const RecordedTextCall & call) { return call.text == line; });



        return (found != text.Calls().end()) ? found->y : -1.0f;
    }

    //  At 100% and 150%, each disk with an image has a row a line tall where
    //  its file is drawn; a duplicate's row isn't a disk's row; and the activity list
    //  is under them.
    TEST_METHOD (TheDisksRows_AreWhereTheyAreDrawn_At100And150Percent)
    {
        for (UINT dpi : { 96u, 144u })
        {
            FullSendPanel         panel;
            MockDxuiPainter       painter;
            MockDxuiTextRenderer  text;
            MockDxuiTheme         theme;
            DxuiDpiScaler         scaler;
            std::string           file;
            float                 archon = 0.0f;
            float                 first  = 0.0f;
            float                 lineH  = 0.0f;



            scaler.SetDpi (dpi);
            lineH = scaler.ToPxf (FullSendPanel::kLineDip);

            panel.Layout  (RECT { 0, 0, scaler.ToPx (FullSendDialog::kWidthDip), scaler.ToPx (FullSendDialog::kHeightDip) }, scaler);
            panel.SetView (MakeView());
            panel.Paint   (painter, text, theme);

            archon = FindTextTop (text, L"0003 Archon.woz");
            first  = FindTextTop (text, L"0001.dsk");
            Assert::IsTrue (archon > 0.0f && first > archon, std::format (L"Both are drawn, the newest first, at {} dpi", dpi).c_str());
            Assert::AreEqual (lineH * 2.0f, first - archon, 0.5f, L"A line apart, with the duplicate between them");

            Assert::IsTrue (panel.TryGetDiskAt (POINT { 10, (LONG) (archon + lineH / 2.0f) }, file));
            Assert::AreEqual (std::string ("0003 Archon.woz"), file);

            Assert::IsFalse (panel.TryGetDiskAt (POINT { 10, (LONG) (archon + lineH * 1.5f) }, file), L"The duplicate has no image");

            Assert::IsTrue (panel.TryGetDiskAt (POINT { 10, (LONG) (first + lineH / 2.0f) }, file));
            Assert::AreEqual (std::string ("0001.dsk"), file);

            Assert::IsTrue  (panel.IsOverActivity (POINT { 10, (LONG) (FindTextTop (text, L"10:00:01") + lineH / 2.0f) }));
            Assert::IsFalse (panel.IsOverActivity (POINT { 10, (LONG) (archon + lineH / 2.0f) }));
        }
    }

    //  At 100% and 150%, a track's tip covers its whole cell, the stripes of
    //  its quarter tracks too, which are too narrow to point at alone.
    TEST_METHOD (ATracksTip_CoversItsCell_At100And150Percent)
    {
        for (UINT dpi : { 96u, 144u })
        {
            FullSendPanel         panel;
            MockDxuiPainter       painter;
            MockDxuiTextRenderer  text;
            MockDxuiTheme         theme;
            DxuiDpiScaler         scaler;
            POINT                 top   = { -1, -1 };
            LONG                  below = 0;
            int                   drive = 0;
            int                   track = 0;



            scaler.SetDpi (dpi);

            panel.Layout  (RECT { 0, 0, scaler.ToPx (FullSendDialog::kWidthDip), scaler.ToPx (FullSendDialog::kHeightDip) }, scaler);
            panel.SetView (MakeView());
            panel.Paint   (painter, text, theme);

            //  The top of drive 1's track 5 column, then its bottom.
            for (LONG y = 0; y < scaler.ToPx (FullSendDialog::kHeightDip) && top.y < 0; y++)
            {
                for (LONG x = 0; x < scaler.ToPx (FullSendDialog::kWidthDip) && top.y < 0; x++)
                {
                    top = (panel.TryGetTrackAt (POINT { x, y }, drive, track) && drive == 1 && track == 5) ? POINT { x, y } : top;
                }
            }

            Assert::IsTrue (top.y >= 0, std::format (L"Track 5 has a column at {} dpi", dpi).c_str());

            below = top.y;

            while (panel.TryGetTrackAt (POINT { top.x, below }, drive, track) && track == 5)
            {
                below++;
            }

            Assert::IsTrue ((float) (below - top.y) >= scaler.ToPxf (FullSendPanel::kMapCellDip) - 1.0f,
                            std::format (L"The column is {} px at {} dpi", below - top.y, dpi).c_str());
        }
    }

    //  A quarter track read is a lighter blue toward the next track, a weak
    //  or unstable one has its mark's color, and one not read has no stripe.
    TEST_METHOD (AQuarterTracksStripe_HasItsShadeOrMark)
    {
        MockDxuiTheme  theme;
        uint32_t       first  = 0;
        uint32_t       second = 0;
        uint32_t       third  = 0;
        uint32_t       color  = 0;



        Assert::IsTrue (FullSendPanel::TryGetQuarterColor (FullSendPositionMark::Read, 1, first));
        Assert::IsTrue (FullSendPanel::TryGetQuarterColor (FullSendPositionMark::Read, 2, second));
        Assert::IsTrue (FullSendPanel::TryGetQuarterColor (FullSendPositionMark::Read, 3, third));
        Assert::IsTrue (first != second && second != third && first != third);
        Assert::IsTrue (first != FullSendPanel::GetColor (FullSendPositionMark::Read, theme), L"a stripe stands out from its track");

        Assert::IsTrue (FullSendPanel::TryGetQuarterColor (FullSendPositionMark::Weak, 2, color));
        Assert::AreEqual (FullSendPanel::GetColor (FullSendPositionMark::Weak, theme), color);

        Assert::IsTrue (FullSendPanel::TryGetQuarterColor (FullSendPositionMark::Unstable, 3, color));
        Assert::AreEqual (FullSendPanel::GetColor (FullSendPositionMark::Unstable, theme), color);

        Assert::IsFalse (FullSendPanel::TryGetQuarterColor (FullSendPositionMark::Skipped, 1, color));
        Assert::IsFalse (FullSendPanel::TryGetQuarterColor (FullSendPositionMark::Unread, 1, color));
    }

    //  Each line of a track's tip has a color mark: the cell's color, then
    //  each quarter track's stripe color.
    TEST_METHOD (ATracksTip_HasAColorMarkForEachLine)
    {
        MockDxuiTheme                   theme;
        FullSendDriveStatus             drive;
        std::vector<DxuiTooltipSwatch>  swatches;
        std::wstring                    tip;
        uint32_t                        color = 0;



        drive.tracks[12] = FullSendTrackMark::Verified;
        swatches = FullSendPanel::GetTrackSwatches (drive, 12, theme);
        Assert::AreEqual ((size_t) 1, swatches.size());
        Assert::AreEqual (FullSendPanel::GetColor (FullSendTrackMark::Verified, theme), swatches[0].argb);

        drive.positions.assign (FullSendDriveStatus::kPositions, FullSendPositionMark::Unread);
        drive.positions[48] = FullSendPositionMark::Read;
        drive.positions[49] = FullSendPositionMark::Weak;
        drive.positions[50] = FullSendPositionMark::Skipped;
        drive.positions[51] = FullSendPositionMark::Read;
        swatches = FullSendPanel::GetTrackSwatches (drive, 12, theme);
        tip      = FullSendPanel::DescribeTrack (drive, 12);

        Assert::AreEqual ((size_t) 3, swatches.size());
        Assert::AreEqual ((std::ptrdiff_t) swatches.size() - 1, std::count (tip.begin(), tip.end(), L'\n'));

        Assert::AreEqual (0, swatches[0].line);
        Assert::AreEqual (FullSendPanel::GetColor (FullSendPositionMark::Read, theme), swatches[0].argb);

        Assert::AreEqual (1, swatches[1].line);
        Assert::AreEqual (FullSendPanel::GetColor (FullSendPositionMark::Weak, theme), swatches[1].argb);

        Assert::IsTrue  (FullSendPanel::TryGetQuarterColor (FullSendPositionMark::Read, 3, color));
        Assert::AreEqual (2, swatches[2].line);
        Assert::AreEqual (color, swatches[2].argb);
    }

    //  A double-click on a disk's row opens it, and one click doesn't. A
    //  right-click on a row or on the activity list has its menu, and the
    //  keyboard has the activity list's.
    TEST_METHOD (ADisksRow_TakesADoubleClickAndARightClick)
    {
        FullSendPanel                   panel;
        MockDxuiPainter                 painter;
        MockDxuiTextRenderer            text;
        MockDxuiTheme                   theme;
        DxuiDpiScaler                   scaler;
        DxuiMouseEvent                  mouse;
        std::vector<std::string>        opened;
        std::vector<std::string>        menus;
        std::vector<DxuiPopupMenuItem>  items;
        DxuiContextMenuRequest          request;
        POINT                           at      = {};
        float                           lineH   = scaler.ToPxf (FullSendPanel::kLineDip);



        panel.Layout  (RECT { 0, 0, FullSendDialog::kWidthDip, FullSendDialog::kHeightDip }, scaler);
        panel.SetView (MakeView());
        panel.Paint   (painter, text, theme);
        panel.SetOnOpenDisk ([&opened] (const std::string & file) { opened.push_back (file); });
        panel.SetMenu ([&menus] (const std::string & file)
        {
            menus.push_back (file);
            return std::vector<DxuiPopupMenuItem> { DxuiPopupMenuItem::ForSeparator() };
        });

        mouse.kind        = DxuiMouseEventKind::Down;
        mouse.button      = DxuiMouseButton::Left;
        mouse.positionDip = { 10, (LONG) (FindTextTop (text, L"0001.dsk") + lineH / 2.0f) };

        Assert::IsFalse (panel.OnMouse (mouse), L"One press");
        Assert::IsTrue  (opened.empty());

        Assert::IsTrue  (panel.OnMouse (mouse), L"A second press");
        Assert::AreEqual ((size_t) 1, opened.size());
        Assert::AreEqual (std::string ("0001.dsk"), opened[0]);

        mouse.kind      = DxuiMouseEventKind::Up;
        mouse.button    = DxuiMouseButton::Right;
        request.pointPx = mouse.positionDip;
        Assert::IsFalse (panel.OnMouse (mouse), L"The release is for the window, which opens the menu");
        Assert::IsTrue  (panel.TryGetContextMenu (request, items, at));

        request.pointPx = { 10, (LONG) (FindTextTop (text, L"10:02:15") + lineH / 2.0f) };
        Assert::IsTrue  (panel.TryGetContextMenu (request, items, at));

        Assert::AreEqual ((size_t) 2, menus.size());
        Assert::AreEqual (std::string ("0001.dsk"), menus[0]);
        Assert::IsTrue   (menus[1].empty(), L"The activity list's menu");

        request.isKeyboard = true;
        Assert::IsTrue   (panel.TryGetContextMenu (request, items, at));
        Assert::AreEqual ((size_t) 3, menus.size());
        Assert::IsTrue   (menus[2].empty());
        Assert::IsTrue   (panel.IsOverActivity (at), L"At the activity list");
    }

    //  A disk's menu has Open and Inspect disk image, and Disk properties for
    //  a WOZ image; the activity list's has Copy, of every line.
    TEST_METHOD (TheMenus_HaveTheImagesCommandsAndCopy)
    {
        FullSendDialog                  dialog;
        std::vector<DxuiPopupMenuItem>  woz      = dialog.MakeMenu ("0003 Archon.woz");
        std::vector<DxuiPopupMenuItem>  dsk      = dialog.MakeMenu ("0001.dsk");
        std::vector<DxuiPopupMenuItem>  activity = dialog.MakeMenu ("");
        FullSendPanel::View             view     = MakeView();



        Assert::AreEqual ((size_t) 4, woz.size());
        Assert::AreEqual ((size_t) 3, dsk.size(), L"Disk properties is for a WOZ image");
        Assert::AreEqual (std::wstring (L"Report a &problem..."), woz.back().command->label);
        Assert::AreEqual ((size_t) 1, activity.size());
        Assert::AreEqual (std::wstring (L"&Copy"), activity[0].command->label);

        Assert::AreEqual (std::wstring (L"10:00:01  0001.dsk was sent.\r\n10:02:15  0003 Archon.woz was sent.\r\n"), FullSendPanel::FormatActivity (view.snapshot));
    }

    //  Repair disk image is offered for a bad or suspect file system, and not
    //  for one that is OK, has no standard file system or wasn't checked.
    TEST_METHOD (Repair_IsOfferedForABadOrSuspectFileSystem)
    {
        FullSendRow  row;



        row.file = "0001.dsk";

        for (const char * check : { FullSendManifest::kCheckBad, FullSendManifest::kCheckSuspect })
        {
            row.fsCheck = check;
            Assert::IsTrue (FullSendDialog::IsRepairOffered (row), TextEncoding::NarrowToWide (check).c_str());
        }

        for (const char * check : { FullSendManifest::kCheckOk, FullSendManifest::kCheckNone, "" })
        {
            row.fsCheck = check;
            Assert::IsFalse (FullSendDialog::IsRepairOffered (row), TextEncoding::NarrowToWide (check).c_str());
        }
    }

    //  With no session, the window has the folder's manifest's rows, newest
    //  first.
    TEST_METHOD (AManifest_IsTheDisksDone_NewestFirst)
    {
        FullSendManifest  manifest;
        FullSendRow       row;
        FullSendSnapshot  snapshot;



        row.fingerprint = std::string (64, 'a');
        row.hash        = std::string (64, 'b');
        row.time        = "2026-11-14T10:00:00";
        row.status      = FullSendManifest::kStatusSent;

        for (int sequence : { 1, 2 })
        {
            row.sequence = sequence;
            row.file     = std::format ("{:04}.dsk", sequence);
            manifest.Add (row);
        }

        Assert::IsTrue   (FullSendPanel::MakeManifestView (manifest.Format(), snapshot));
        Assert::AreEqual ((size_t) 2, snapshot.disks.size());
        Assert::AreEqual (std::string ("0002.dsk"), snapshot.disks[0].row.file);
        Assert::IsTrue   (snapshot.activity == FullSendActivity::None);

        Assert::IsFalse  (FullSendPanel::MakeManifestView (std::vector<Byte> { 'x' }, snapshot), L"Not a manifest");
    }

    //  A confirmation comes before a session ends only while a disk is being
    //  read, as that disk isn't saved; a session waiting for a disk ends at once.
    TEST_METHOD (IsReadingDisk_OnlyWhileADriveIsCheckedOrRead)
    {
        FullSendSnapshot  snapshot;



        snapshot.activity = FullSendActivity::WaitingForDisk;
        snapshot.drives[0].state = FullSendDiskState::Sent;
        snapshot.drives[1].state = FullSendDiskState::Blank;
        Assert::IsFalse (FullSendDialog::IsReadingDisk (snapshot));

        for (FullSendDiskState state : { FullSendDiskState::Checking, FullSendDiskState::Sending, FullSendDiskState::Capturing })
        {
            snapshot.drives[1].state = state;
            Assert::IsTrue (FullSendDialog::IsReadingDisk (snapshot));
        }
    }
};
