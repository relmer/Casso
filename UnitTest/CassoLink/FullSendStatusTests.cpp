#include "Pch.h"

#include "CassoLink/FullSend/FullSendStatus.h"
#include "CassoLink/FullSend/FullSendManifest.h"
#include "CassoLink/Session/CassoLinkCapture.h"
#include "CassoLink/Session/CassoLinkDiskStatus.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatusTests
//
//  The Full Send window's model through a scripted session, with a clock
//  the test sets.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FullSendStatusTests)
{
public:

    static constexpr double  kTrackSeconds = 0.75;

    struct Rig
    {
        double          now = 0.0;
        FullSendStatus  status;

        Rig() :
            status ([this] () { return now; }, [this] () { return std::format ("{:.0f}", now); })
        {
        }

        //  A disk's tracks read at kTrackSeconds each, from `first`.
        void  ReadTracks (int drive, int first, int count, FullSendTrackMark mark = FullSendTrackMark::Read)
        {
            for (int track = first; track < first + count; track++)
            {
                now += kTrackSeconds;
                status.MarkTrack (drive, track, mark);
            }
        }

        //  A whole disk sent as a sector image.
        void  SendDisk (int drive, int sequence, bool verified)
        {
            FullSendRow  row;

            row.sequence = sequence;
            row.file     = std::format ("{:04}.dsk", sequence);
            row.status   = FullSendManifest::kStatusSent;

            status.BeginDisk (drive, verified, {});
            ReadTracks (drive, 0, FullSendDriveStatus::kTracks, verified ? FullSendTrackMark::Verified : FullSendTrackMark::Read);
            status.EndDisk (drive, row, 143360);
        }
    };



    TEST_METHOD (ADriveTheAppleLacks_IsNotPresent_UntilTheNextSession)
    {
        Rig  rig;



        rig.status.Begin();
        Assert::IsTrue (rig.status.GetSnapshot().present[1], L"present until reported absent");

        rig.status.SetPresent (2, false);
        Assert::IsTrue  (rig.status.GetSnapshot().present[0]);
        Assert::IsFalse (rig.status.GetSnapshot().present[1]);

        rig.status.Begin();
        Assert::IsTrue (rig.status.GetSnapshot().present[1]);
    }



    TEST_METHOD (ADiskBeingSent_HasItsTitleTracksAndPercent)
    {
        Rig               rig;
        const int         have[] = { 0, 17 };
        FullSendSnapshot  snapshot;



        rig.status.Begin();
        rig.status.SetActivity (FullSendActivity::Sending, 1);
        rig.status.BeginDisk (1, false, have);
        rig.status.SetTitle (1, "GAMES DISK", "DOS 3.3");
        rig.ReadTracks (1, 1, 5);

        snapshot = rig.status.GetSnapshot();

        Assert::IsTrue (snapshot.activity == FullSendActivity::Sending);
        Assert::AreEqual (1, snapshot.drive);
        Assert::IsTrue (snapshot.drives[0].state == FullSendDiskState::Sending);
        Assert::AreEqual (std::string ("GAMES DISK"), snapshot.drives[0].title);
        Assert::AreEqual (std::string ("DOS 3.3"), snapshot.drives[0].fileSystem);
        Assert::IsTrue (snapshot.drives[0].tracks[17] == FullSendTrackMark::Read, L"a track the check read");
        Assert::IsTrue (snapshot.drives[0].tracks[5] == FullSendTrackMark::Read);
        Assert::IsTrue (snapshot.drives[0].tracks[6] == FullSendTrackMark::Unread);
        Assert::AreEqual (7 * 100 / 35, snapshot.drives[0].percent);
        Assert::IsTrue (snapshot.drives[1].state == FullSendDiskState::None);
    }



    //  The first disk has no time left until two of its tracks are read, and
    //  then the tracks left at their rate. The tracks a check read don't
    //  count toward the rate.
    TEST_METHOD (TheFirstDisksTimeLeft_IsBlankUntilTwoTracks_ThenFromTheirRate)
    {
        Rig               rig;
        const int         have[] = { 0, 17 };
        FullSendSnapshot  snapshot;



        rig.status.Begin();
        rig.status.BeginDisk (1, false, have);
        Assert::IsTrue (rig.status.GetSnapshot().drives[0].secondsLeft < 0.0, L"nothing read");

        rig.ReadTracks (1, 1, 1);
        Assert::IsTrue (rig.status.GetSnapshot().drives[0].secondsLeft < 0.0, L"one track read");

        rig.ReadTracks (1, 2, 1);
        snapshot = rig.status.GetSnapshot();

        Assert::AreEqual (kTrackSeconds * 31, snapshot.drives[0].secondsLeft, 0.001);
        Assert::AreEqual (kTrackSeconds * 2, snapshot.drives[0].elapsed, 0.001);

        rig.now += 0.5;
        Assert::AreEqual (kTrackSeconds * 31 - 0.5, rig.status.GetSnapshot().drives[0].secondsLeft, 0.001, L"less the time since the latest track");
    }



    //  A track with unreadable sectors is retried, so it takes far longer than
    //  the others, and the rest of a disk with no file system is read once.
    //  Neither gives a rate for the tracks left, so a disk with an unreadable
    //  track has no time left, from the rate or from an earlier disk's average.
    //  The raw capture that follows has its own.
    TEST_METHOD (ASectorReadWithAnUnreadableTrack_HasNoTimeLeft_UntilTheRawCaptureHasOne)
    {
        Rig               rig;
        FullSendSnapshot  snapshot;



        rig.status.Begin();
        rig.SendDisk (2, 1, false);

        rig.status.BeginDisk (1, false, {});
        rig.ReadTracks (1, 0, 2);
        Assert::IsTrue (rig.status.GetSnapshot().drives[0].secondsLeft >= 0.0, L"two good tracks have a rate");

        rig.now += 120.0;
        rig.status.MarkTrack (1, 2, FullSendTrackMark::Unreadable);
        Assert::IsTrue (rig.status.GetSnapshot().drives[0].secondsLeft < 0.0, L"a retried track is no rate");

        rig.ReadTracks (1, 3, 2);
        Assert::IsTrue (rig.status.GetSnapshot().drives[0].secondsLeft < 0.0, L"the tracks after it read once");

        rig.status.BeginCapture (1);
        rig.status.SetCapture (1, 1, 0, 1, 3, 1, 390.0);
        snapshot = rig.status.GetSnapshot();

        Assert::AreEqual (390.0, snapshot.drives[0].secondsLeft, 0.001);
    }



    //  Before two tracks, a later disk's time left is the average of the
    //  disks read the same way, less the time so far.
    TEST_METHOD (ALaterDisksTimeLeft_BeginsFromTheAverageOfDisksReadTheSameWay)
    {
        Rig     rig;
        double  disk = kTrackSeconds * FullSendDriveStatus::kTracks;



        rig.status.Begin();
        rig.SendDisk (1, 1, false);

        rig.status.BeginDisk (2, false, {});
        rig.now += 1.0;
        Assert::AreEqual (disk - 1.0, rig.status.GetSnapshot().drives[1].secondsLeft, 0.001);

        rig.status.BeginDisk (2, true, {});
        Assert::IsTrue (rig.status.GetSnapshot().drives[1].secondsLeft < 0.0, L"no verified disk was sent");
    }



    //  A 3.5-inch disk has its size, the percent of its blocks read and the
    //  unreadable ones, and its time left at the rate of the blocks read.
    TEST_METHOD (A35InchDisk_HasItsBlocksAndPercent_AndTimeLeftFromTheirRate)
    {
        Rig               rig;
        FullSendSnapshot  snapshot;



        rig.status.Begin();
        rig.status.BeginBlockDisk (3, 1600);

        snapshot = rig.status.GetSnapshot();

        Assert::IsTrue (snapshot.drives[2].IsBlockDisk());
        Assert::AreEqual (800, snapshot.drives[2].GetSizeKb());
        Assert::IsTrue (snapshot.drives[2].secondsLeft < 0.0, L"no rate before a block is read");

        rig.now += 10.0;
        rig.status.MarkBlocks (3, 400, 1);

        snapshot = rig.status.GetSnapshot();

        Assert::AreEqual (400, snapshot.drives[2].blocksRead);
        Assert::AreEqual (1, snapshot.drives[2].badBlocks);
        Assert::AreEqual (25, snapshot.drives[2].percent);
        Assert::AreEqual (30.0, snapshot.drives[2].secondsLeft, 0.001);
        Assert::IsFalse (snapshot.drives[0].IsBlockDisk());
    }



    //  The percent and the time left are over the blocks that are read, and
    //  over the whole disk once the skipped ones are read too.
    TEST_METHOD (A35InchDiskWithFreeBlocksSkipped_HasItsPercentAndTimeLeftOverTheRest)
    {
        Rig               rig;
        FullSendSnapshot  snapshot;



        rig.status.Begin();
        rig.status.BeginBlockDisk (3, 1600);
        rig.status.SkipBlocks (3, 1500);
        rig.now += 10.0;
        rig.status.MarkBlocks (3, 25, 0);

        snapshot = rig.status.GetSnapshot();

        Assert::AreEqual (800, snapshot.drives[2].GetSizeKb());
        Assert::AreEqual (25, snapshot.drives[2].percent);
        Assert::AreEqual (30.0, snapshot.drives[2].secondsLeft, 0.001);

        rig.status.SkipBlocks (3, 0);
        rig.status.MarkBlocks (3, 160, 0);

        Assert::AreEqual (10, rig.status.GetSnapshot().drives[2].percent);
    }



    TEST_METHOD (ACaptureOnItsOwn_TakesTheTimeFromItsStart)
    {
        Rig               rig;
        FullSendSnapshot  snapshot;
        FullSendRow       row;



        rig.now = 340000.0;
        rig.status.Begin();
        rig.status.BeginCapture (2);
        rig.now += 120.0;

        row.file   = "Slot 6 Drive 2.woz";
        row.drive  = 2;
        row.status = FullSendManifest::kStatusRawCapture;
        rig.status.EndDisk (2, row, 0);

        snapshot = rig.status.GetSnapshot();

        Assert::AreEqual (120.0, snapshot.drives[1].elapsed, 0.001);
    }



    //  A write that fails stops its time where it failed, and its track marks
    //  stay.
    TEST_METHOD (AFailedWrite_StopsItsTime_AndKeepsItsTracks)
    {
        Rig               rig;
        FullSendSnapshot  snapshot;



        rig.now = 1000.0;
        rig.status.Begin();
        rig.status.BeginDisk (2, false, std::span<const int>());
        rig.status.MarkTrack (2, 0, FullSendTrackMark::Read);
        rig.now += 9.0;

        rig.status.FailDisk (2);
        rig.now += 60.0;

        snapshot = rig.status.GetSnapshot();

        Assert::IsTrue   (snapshot.drives[1].state == FullSendDiskState::Failed);
        Assert::AreEqual (9.0, snapshot.drives[1].elapsed, 0.001);
        Assert::IsTrue   (snapshot.drives[1].tracks[0] == FullSendTrackMark::Read);
    }



    TEST_METHOD (ARawCapture_HasItsPassReadsAndPositions_AndTheCapturesTimeLeft)
    {
        Rig               rig;
        FullSendSnapshot  snapshot;



        rig.status.Begin();
        rig.status.BeginDisk (1, false, {});
        rig.status.SetTitle (1, "ARCHON", "");
        rig.ReadTracks (1, 0, 35, FullSendTrackMark::Unreadable);

        rig.status.SetActivity (FullSendActivity::Capturing, 1);
        rig.status.BeginCapture (1);
        rig.status.SetCapture (1, 1, 8, 2, 3, 6, 400.0);
        rig.status.MarkPosition (1, 4, FullSendPositionMark::Weak);
        rig.status.MarkPosition (1, 5, FullSendPositionMark::Skipped);
        rig.now += 10.0;

        snapshot = rig.status.GetSnapshot();

        Assert::IsTrue (snapshot.drives[0].state == FullSendDiskState::Capturing);
        Assert::AreEqual (std::string ("ARCHON"), snapshot.drives[0].title);
        Assert::AreEqual ((size_t) FullSendDriveStatus::kPositions, snapshot.drives[0].positions.size());
        Assert::IsTrue (snapshot.drives[0].positions[8] == FullSendPositionMark::Read);
        Assert::IsTrue (snapshot.drives[0].positions[4] == FullSendPositionMark::Weak);
        Assert::IsTrue (snapshot.drives[0].positions[5] == FullSendPositionMark::Skipped);
        Assert::IsTrue (snapshot.drives[0].positions[9] == FullSendPositionMark::Unread);
        Assert::AreEqual (1, snapshot.drives[0].pass);
        Assert::AreEqual (2, snapshot.drives[0].read);
        Assert::AreEqual (3, snapshot.drives[0].reads);
        Assert::AreEqual (6, snapshot.drives[0].percent);
        Assert::AreEqual (390.0, snapshot.drives[0].secondsLeft, 0.001);
    }



    //  A finished capture's tracks left out of the image are in the activity,
    //  one line each.
    TEST_METHOD (ACapturesLeftOutTracks_AreInTheActivity)
    {
        Rig                       rig;
        CassoLinkCapture::Result  result;
        FullSendSnapshot          snapshot;



        result.leftOut = { 52, 88 };

        rig.status.Begin();
        rig.status.BeginDisk (1, false, {});
        rig.status.BeginCapture (1);

        CassoLinkDiskStatus::NoteCaptureResult (rig.status, 1, result);

        snapshot = rig.status.GetSnapshot();

        for (const char * text : { "Track 13 could not be read consistently and was not added to the image", "Track 22 could not be read consistently and was not added to the image" })
        {
            Assert::AreEqual ((ptrdiff_t) 1, std::ranges::count_if (snapshot.lines, [text] (const FullSendLine & line) { return line.text == text && line.drive == 1; }), L"The track's line");
        }
    }



    //  A disk, its duplicate and a raw capture: the totals, the disks newest
    //  first, and the times each took.
    TEST_METHOD (DisksDone_AreListedNewestFirst_AndCountedInTheTotals)
    {
        Rig               rig;
        FullSendRow       duplicate;
        FullSendRow       raw;
        FullSendSnapshot  snapshot;
        double            disk = kTrackSeconds * FullSendDriveStatus::kTracks;



        duplicate.sequence    = 2;
        duplicate.status      = FullSendManifest::kStatusDuplicate;
        duplicate.duplicateOf = "0001.dsk";
        raw.sequence          = 3;
        raw.file              = "0003.woz";
        raw.status            = FullSendManifest::kStatusRawCapture;

        rig.status.Begin();
        rig.status.SetActivity (FullSendActivity::Sending, 1);
        rig.SendDisk (1, 1, false);

        rig.status.BeginDisk (2, false, {});
        rig.now += 4.0;
        rig.status.EndDisk (2, duplicate, 0);

        rig.status.BeginDisk (1, false, {});
        rig.status.BeginCapture (1);
        rig.now += 500.0;
        rig.status.EndDisk (1, raw, 230000);

        snapshot = rig.status.GetSnapshot();

        Assert::AreEqual ((size_t) 3, snapshot.disks.size());
        Assert::AreEqual (3, snapshot.disks[0].row.sequence);
        Assert::AreEqual (2, snapshot.disks[1].row.sequence);
        Assert::AreEqual (1, snapshot.disks[2].row.sequence);
        Assert::AreEqual (500.0, snapshot.disks[0].seconds, 0.001);
        Assert::AreEqual (disk, snapshot.disks[2].seconds, 0.001);

        Assert::AreEqual (2, snapshot.totals.sent);
        Assert::AreEqual (1, snapshot.totals.duplicates);
        Assert::AreEqual (1, snapshot.totals.rawCaptures);
        Assert::AreEqual (0, snapshot.totals.badSectors);
        Assert::AreEqual ((uint64_t) (143360 + 230000), snapshot.totals.bytes);
        Assert::AreEqual ((disk + 500.0) / 2, snapshot.totals.average, 0.001);
        Assert::AreEqual (disk + 504.0, snapshot.totals.elapsed, 0.001);

        Assert::IsTrue (snapshot.drives[0].state == FullSendDiskState::Sent);
        Assert::IsTrue (snapshot.drives[1].state == FullSendDiskState::Duplicate);

        //  A raw capture's time is not a sample for a sector image's.
        rig.status.BeginDisk (2, false, {});
        Assert::AreEqual (disk, rig.status.GetSnapshot().drives[1].secondsLeft, 0.001);
    }



    TEST_METHOD (ARawCapturesTimes_AreOnItsDiskDoneAndSummedInTheTotals)
    {
        Rig               rig;
        FullSendRow       raw;
        FullSendRow       sent;
        FullSendSnapshot  snapshot;



        raw.sequence  = 1;
        raw.file      = "0001.woz";
        raw.status    = FullSendManifest::kStatusRawCapture;
        sent.sequence = 2;
        sent.file     = "0002.dsk";
        sent.status   = FullSendManifest::kStatusSent;

        rig.status.Begin();

        rig.status.BeginDisk (1, false, {});
        rig.status.BeginCapture (1);
        rig.status.SetCaptureTime (1, 730.0, 1757.0);
        rig.status.EndDisk (1, raw, 230000);

        rig.status.BeginDisk (2, false, {});
        rig.status.EndDisk (2, sent, 143360);

        rig.status.BeginDisk (1, false, {});
        rig.status.BeginCapture (1);
        rig.status.SetCaptureTime (1, 100.0, 200.0);
        raw.sequence = 3;
        rig.status.EndDisk (1, raw, 230000);

        snapshot = rig.status.GetSnapshot();

        Assert::AreEqual ((size_t) 3, snapshot.disks.size());
        Assert::AreEqual (100.0, snapshot.disks[0].diskSeconds, 0.001);
        Assert::AreEqual (200.0, snapshot.disks[0].lineSeconds, 0.001);
        Assert::AreEqual (0.0, snapshot.disks[1].diskSeconds, 0.001, L"a sector image has no split");
        Assert::AreEqual (0.0, snapshot.disks[1].lineSeconds, 0.001);
        Assert::AreEqual (730.0, snapshot.disks[2].diskSeconds, 0.001);
        Assert::AreEqual (1757.0, snapshot.disks[2].lineSeconds, 0.001);
        Assert::AreEqual (830.0, snapshot.totals.captureDiskSeconds, 0.001);
        Assert::AreEqual (1957.0, snapshot.totals.captureLineSeconds, 0.001);
    }



    TEST_METHOD (ADiskWithAnUnreadableSector_IsCountedInTheTotals)
    {
        Rig          rig;
        FullSendRow  row;



        row.sequence   = 1;
        row.status     = FullSendManifest::kStatusDamaged;
        row.unreadable = 2;

        rig.status.Begin();
        rig.status.BeginDisk (1, false, {});
        rig.status.EndDisk (1, row, 143360);

        Assert::AreEqual (1, rig.status.GetSnapshot().totals.badSectors);
    }



    //  A wait for the Apple is the activity until the reply, with its length;
    //  then the activity before it again, and a line.
    TEST_METHOD (AWaitForTheApple_IsTheActivityUntilTheReply_AndAddsALine)
    {
        Rig               rig;
        FullSendSnapshot  snapshot;



        rig.status.Begin();
        rig.status.SetActivity (FullSendActivity::Capturing, 2);
        rig.status.SetWaiting (true);
        rig.now += 7.0;

        snapshot = rig.status.GetSnapshot();
        Assert::IsTrue (snapshot.activity == FullSendActivity::WaitingForApple);
        Assert::AreEqual (7.0, snapshot.waited, 0.001);
        Assert::IsTrue (snapshot.lines.empty());

        rig.status.SetWaiting (false);

        snapshot = rig.status.GetSnapshot();
        Assert::IsTrue (snapshot.activity == FullSendActivity::Capturing);
        Assert::AreEqual (2, snapshot.drive);
        Assert::AreEqual ((size_t) 1, snapshot.lines.size());
        Assert::AreEqual (std::string ("7"), snapshot.lines[0].time);
        Assert::AreEqual (std::string ("The computer replied after 7 seconds."), snapshot.lines[0].text);
    }



    //  The time spent waiting for the user is idle, apart from the active
    //  time: the first screen before Space, a wait for a disk and a key, and
    //  a wait for the Apple's reply while it waits for a key.
    TEST_METHOD (WaitsForTheUser_AreIdle_ApartFromTheActiveTime)
    {
        Rig               rig;
        FullSendSnapshot  snapshot;



        rig.status.Begin();
        rig.now += 30.0;
        rig.status.SetActivity (FullSendActivity::Sending, 1);
        rig.now += 10.0;
        rig.status.SetActivity (FullSendActivity::WaitingForDisk);
        rig.now += 20.0;
        rig.status.SetWaiting (true);
        rig.now += 5.0;
        rig.status.SetWaiting (false);
        rig.now += 5.0;
        rig.status.SetActivity (FullSendActivity::Sending, 2);
        rig.now += 10.0;

        snapshot = rig.status.GetSnapshot();

        Assert::AreEqual (60.0, snapshot.totals.idle, 0.001);
        Assert::AreEqual (20.0, snapshot.totals.elapsed, 0.001);

        rig.status.SetActivity (FullSendActivity::WaitingForDisk);
        rig.now += 7.0;
        rig.status.End ("Q was pressed on the Apple.");
        rig.now += 100.0;

        snapshot = rig.status.GetSnapshot();

        Assert::AreEqual (67.0, snapshot.totals.idle, 0.001, L"the wait under way at the end, and none after");
        Assert::AreEqual (20.0, snapshot.totals.elapsed, 0.001);
    }

    //  After the end the disks, totals and lines are as they were, the time
    //  elapsed stops, and a disk in progress is cleared.
    TEST_METHOD (ASessionsEnd_StopsItsTime_AndItsDisksAndLinesAreReadable)
    {
        Rig               rig;
        FullSendSnapshot  snapshot;



        rig.status.Begin();
        rig.status.SetActivity (FullSendActivity::Sending, 1);
        rig.SendDisk (1, 1, false);
        rig.status.AddLine ("0001.dsk sent.");
        rig.status.BeginDisk (2, false, {});
        rig.status.End ("Q was pressed on the Apple.");
        rig.now += 100.0;

        snapshot = rig.status.GetSnapshot();

        Assert::IsTrue (snapshot.activity == FullSendActivity::Ended);
        Assert::AreEqual (std::string ("Q was pressed on the Apple."), snapshot.reason);
        Assert::AreEqual ((size_t) 1, snapshot.disks.size());
        Assert::AreEqual ((size_t) 2, snapshot.lines.size());
        Assert::AreEqual (kTrackSeconds * FullSendDriveStatus::kTracks, snapshot.totals.elapsed, 0.001);
        Assert::IsTrue (snapshot.drives[0].state == FullSendDiskState::Sent);
        Assert::IsTrue (snapshot.drives[1].state == FullSendDiskState::None);

        rig.status.Begin();
        snapshot = rig.status.GetSnapshot();

        Assert::IsTrue (snapshot.disks.empty(), L"a new session begins empty");
        Assert::IsTrue (snapshot.lines.empty());
        Assert::AreEqual (0, snapshot.totals.sent);
    }



    //  A boot result arrives from another thread after its disk is done.
    TEST_METHOD (ABootResult_IsInItsDisksRow_AndTakenOnce)
    {
        Rig                        rig;
        FullSendSnapshot           snapshot;
        std::vector<FullSendBoot>  boots;



        rig.status.Begin();
        rig.SendDisk (1, 1, false);
        rig.SendDisk (2, 2, false);
        rig.status.SetBoot ("0001.dsk", FullSendManifest::kBootDidNotBoot, std::string(), FullSendManifest::kCheckBad);

        snapshot = rig.status.GetSnapshot();
        boots    = rig.status.TakeBoots();

        Assert::AreEqual (std::string (FullSendManifest::kBootDidNotBoot), snapshot.disks[1].row.boot);
        Assert::AreEqual (std::string (FullSendManifest::kCheckBad),       snapshot.disks[1].row.fsCheck);
        Assert::IsTrue (snapshot.disks[0].row.boot.empty(), L"the other disk's row is as it was");
        Assert::AreEqual ((size_t) 1, boots.size());
        Assert::AreEqual (std::string ("0001.dsk"), boots[0].file);
        Assert::AreEqual (std::string (FullSendManifest::kCheckBad), boots[0].fsCheck);
        Assert::IsTrue (rig.status.TakeBoots().empty(), L"a result is taken once");

        rig.status.SetBoot ("0002.dsk", FullSendManifest::kBootBooted, "0002 Archon.dsk");
        Assert::AreEqual (std::string ("0002 Archon.dsk"), rig.status.GetSnapshot().disks[0].row.file, L"a boot that renamed the image");
    }



    //  An image renamed in Casso Explorer is renamed in the manifest, and its
    //  disk done takes the name; a row of another disk isn't matched.
    TEST_METHOD (ADiskDone_TakesTheNameItsManifestRowHasNow)
    {
        Rig                       rig;
        std::vector<FullSendRow>  rows;



        rig.status.Begin();
        rig.SendDisk (1, 1, false);
        rig.SendDisk (2, 2, false);

        rows = { rig.status.GetSnapshot().disks[1].row, rig.status.GetSnapshot().disks[0].row };
        rows[0].file        = "Karateka.dsk";
        rows[1].file        = "Other.dsk";
        rows[1].fingerprint = "another disk";

        rig.status.RenameDisks (rows);

        Assert::AreEqual (std::string ("Karateka.dsk"), rig.status.GetSnapshot().disks[1].row.file);
        Assert::AreEqual (std::string ("0002.dsk"),     rig.status.GetSnapshot().disks[0].row.file, L"another disk's row isn't matched");
    }



    //  An image renamed in Casso Explorer takes its new name at once: in its
    //  disk done, the drive's heading, and the activity lines, where a longer
    //  name that begins with it is left alone. A boot result under the old
    //  name is set in the renamed row.
    TEST_METHOD (ARenamedImage_TakesItsNewNameEverywhere)
    {
        Rig                      rig;
        FullSendSnapshot         snapshot;



        rig.status.Begin();
        rig.SendDisk (1, 1, false);
        rig.status.SetTitle (2, "0001.dsk", std::string());
        rig.status.AddLine ("Disk 0001 is 0001.dsk. 0001.dsk.bak and 0001.dsks are others.", 1);

        rig.status.RenameFile ("0001.dsk", "Karateka.dsk");
        rig.status.SetBoot    ("0001.dsk", FullSendManifest::kBootBooted);

        snapshot = rig.status.GetSnapshot();

        Assert::AreEqual (std::string ("Karateka.dsk"), snapshot.disks[0].row.file);
        Assert::AreEqual (std::string (FullSendManifest::kBootBooted), snapshot.disks[0].row.boot, L"the boot result finds the renamed row");
        Assert::AreEqual (std::string ("Karateka.dsk"), snapshot.drives[1].title);
        Assert::AreEqual (std::string ("Disk 0001 is Karateka.dsk. 0001.dsk.bak and 0001.dsks are others."), snapshot.lines.back().text);
    }



    //  A longer file name that ends with the renamed image's is left alone in
    //  the activity lines, whether or not its image is a disk done.
    TEST_METHOD (ARenamedImage_LeavesALongerNameThatEndsWithItAlone)
    {
        Rig          rig;
        FullSendRow  row;



        row.sequence = 5;
        row.file     = "0005 Zork.woz";
        row.status   = FullSendManifest::kStatusRawCapture;

        rig.status.Begin();
        rig.status.BeginDisk (1, false, {});
        rig.status.EndDisk (1, row, 1);
        rig.status.AddLine ("Disk 0005 is 0005 Zork.woz, a duplicate of Zork.woz. my-Zork.woz is another.", 1);

        rig.status.RenameFile ("Zork.woz", "Zork I.woz");

        Assert::AreEqual (std::string ("Disk 0005 is 0005 Zork.woz, a duplicate of Zork I.woz. my-Zork.woz is another."), rig.status.GetSnapshot().lines.back().text);
        Assert::AreEqual (std::string ("0005 Zork.woz"), rig.status.GetSnapshot().disks[0].row.file);
    }



    //  A new image saved under a renamed image's old name has its boot result
    //  in its row, and the renamed image's row isn't changed.
    TEST_METHOD (ANewImage_WithARenamedImagesOldName_HasItsBootResult)
    {
        Rig               rig;
        FullSendSnapshot  snapshot;



        rig.status.Begin();
        rig.SendDisk (1, 1, false);
        rig.status.RenameFile ("0001.dsk", "Karateka.dsk");
        rig.SendDisk (1, 1, false);
        rig.status.SetBoot ("0001.dsk", FullSendManifest::kBootBooted);

        snapshot = rig.status.GetSnapshot();

        Assert::AreEqual (std::string ("0001.dsk"), snapshot.disks[0].row.file);
        Assert::AreEqual (std::string (FullSendManifest::kBootBooted), snapshot.disks[0].row.boot, L"the new image's row");
        Assert::AreEqual (std::string ("Karateka.dsk"), snapshot.disks[1].row.file);
        Assert::IsTrue   (snapshot.disks[1].row.boot.empty(), L"the renamed image's row");
    }



    //  A new image saved under the name of one booted earlier in the session
    //  has no boot result until its boot check ends.
    TEST_METHOD (ANewImage_WithABootedImagesName_HasNoBootResultYet)
    {
        Rig  rig;



        rig.status.Begin();
        rig.SendDisk (1, 1, false);
        rig.status.SetBoot ("0001.dsk", FullSendManifest::kBootBooted);
        Assert::IsTrue  (rig.status.HasBoot ("0001.dsk"), L"the first image's result");

        rig.SendDisk (1, 1, false);
        Assert::IsFalse (rig.status.HasBoot ("0001.dsk"), L"before the new image's result");

        rig.status.SetBoot ("0001.dsk", FullSendManifest::kBootDidNotBoot);
        Assert::IsTrue  (rig.status.HasBoot ("0001.dsk"), L"the new image's result");
    }



    //  An activity line has the drive it's about, 0 for the session.
    TEST_METHOD (AnActivityLine_HasItsDrive)
    {
        Rig  rig;



        rig.status.AddLine ("Sending the disk in drive 2", 2);
        rig.status.AddLine ("Waiting");

        Assert::AreEqual (2, rig.status.GetSnapshot().lines[0].drive);
        Assert::AreEqual (0, rig.status.GetSnapshot().lines[1].drive);
    }
};
