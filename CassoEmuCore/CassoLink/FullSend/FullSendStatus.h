#pragma once

#include "Pch.h"

#include "CassoLink/FullSend/FullSendManifest.h"
#include "CassoLink/FullSend/FullSendScreen.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendActivity
//
//  What a Full Send is doing, or what it waits for.
//
////////////////////////////////////////////////////////////////////////////////

enum class FullSendActivity : Byte
{
    None,
    Starting,
    Checking,
    Sending,
    Capturing,
    WaitingForDisk,
    WaitingForApple,
    Validating,         // the image just written is being booted on the PC
    EditingPrefix,
    Ended,
    Saving,             // the image just read is being built and written on the PC
};

enum class FullSendTrackMark : Byte
{
    Unread,
    Read,
    Verified,
    Unreliable,
    Unreadable,
    NotInImage,     // a write: the image has no data for the track
};

enum class FullSendPositionMark : Byte
{
    Unread,
    Read,
    Skipped,
    Weak,
    Unstable,
};

enum class FullSendDiskState : Byte
{
    None,
    Checking,
    Sending,
    Capturing,
    Sent,
    Duplicate,
    Empty,
    Blank,
    Failed,
};





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDriveStatus
//
//  One drive's disk in the Full Send window: its state, title, a mark per
//  track, and in a raw capture a mark per quarter track with the pass and
//  the reads done. A 3.5-inch disk has no tracks to mark: blocks is its
//  size, 0 for a 5.25-inch disk, with the free blocks skipped, the blocks
//  read, and those that couldn't be. Times are the status's clock, in
//  seconds; a negative secondsLeft is no estimate.
//
////////////////////////////////////////////////////////////////////////////////

struct FullSendDriveStatus
{
    static constexpr int  kTracks    = 35;
    static constexpr int  kPositions = (kTracks - 1) * 4 + 1;

    FullSendDiskState                  state       = FullSendDiskState::None;
    std::string                        title;
    std::string                        fileSystem;
    bool                               verified    = false;
    bool                               writing     = false;   // a disk written from an image, not read into one
    std::vector<FullSendTrackMark>     tracks      = std::vector<FullSendTrackMark> (kTracks, FullSendTrackMark::Unread);
    std::vector<FullSendPositionMark>  positions;                  // empty but in a raw capture
    int                                pass        = 0;
    int                                position    = 0;
    int                                read        = 0;
    int                                reads       = 0;
    int                                percent     = 0;
    double                             started     = 0.0;
    double                             elapsed     = 0.0;
    double                             secondsLeft = -1.0;
    double                             diskSeconds = 0.0;
    double                             lineSeconds = 0.0;
    int                                blocks      = 0;
    int                                skipped     = 0;
    int                                blocksRead  = 0;
    int                                badBlocks   = 0;

    bool  IsBlockDisk     () const { return blocks > 0; }
    int   GetSizeKb       () const { return blocks / 2; }
    int   GetBlocksToRead () const { return blocks - skipped; }
};





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDoneDisk, FullSendLine, FullSendTotals
//
//  A disk the session finished, as its manifest row and the seconds it took;
//  a line of the activity list; and the session's counts.
//
////////////////////////////////////////////////////////////////////////////////

struct FullSendDoneDisk
{
    FullSendRow  row;
    std::string  fileSystem;
    double       seconds     = 0.0;
    double       diskSeconds = 0.0;    // a raw capture's time on the disk, 0 for any other
    double       lineSeconds = 0.0;    // a raw capture's time on the line, 0 for any other
};

struct FullSendLine
{
    std::string  time;
    std::string  text;
    int          drive = 0;    // the drive the line is about, 0 for the session
};

struct FullSendTotals
{
    int       sent               = 0;
    int       duplicates         = 0;
    int       rawCaptures        = 0;
    int       blanks             = 0;      // formatted disks with no files, which weren't sent
    int       badSectors         = 0;      // disks with an unreadable or unreliable sector
    double    elapsed            = 0.0;    // the session's time, less idle
    double    idle               = 0.0;    // the time spent waiting for the user: to begin, for a disk and a key, and for a prefix
    double    average            = 0.0;    // seconds a disk, over the disks sent; 0 with none
    double    captureDiskSeconds = 0.0;    // the raw captures' time on the disk, summed
    double    captureLineSeconds = 0.0;    // the raw captures' time on the line, summed
    uint64_t  bytes              = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendSnapshot
//
//  Everything the Full Send window draws, copied under the status's lock.
//
////////////////////////////////////////////////////////////////////////////////

struct FullSendSnapshot
{
    FullSendActivity                                          activity = FullSendActivity::None;
    int                                                       drive    = 0;       // the activity's drive, or 0
    double                                                    waited   = 0.0;     // seconds waiting for the Apple
    std::string                                               reason;             // why the session ended
    std::array<FullSendDriveStatus, FullSendScreen::kDrives>  drives;
    std::array<bool, FullSendScreen::kDrives>                 present  = { true, true };  // clear for a drive the Apple lacks, and a 3.5-inch drive it doesn't list
    FullSendTotals                                            totals;
    std::vector<FullSendDoneDisk>                             disks;              // newest first
    std::vector<FullSendLine>                                 lines;
    uint64_t                                                  revision = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus
//
//  One Full Send session for the Full Send window: written by the session's
//  thread as the session goes, and copied by the window's. The clocks are
//  injected: seconds for times left, and a text time for each activity line.
//  Pure: no I/O, no Win32.
//
//  The time left for a sector image is from the rate of this disk's tracks
//  once kRateTracks are read, and before that from the session's average for
//  a disk read the same way, verified or not. A raw capture's is the
//  capture's. With neither it is negative, as it is for a sector read with
//  an unreadable track.
//
////////////////////////////////////////////////////////////////////////////////

class FullSendStatus
{
public:
    using SecondsFn = std::function<double()>;
    using TimeFn    = std::function<std::string()>;

    static constexpr int  kRateTracks = 2;

    FullSendStatus (SecondsFn seconds, TimeFn time);

    //  A time for the activity log: 7:17, or 1:02:05 past an hour.
    static std::string  FormatClock (double seconds);

    //  A session's start clears the one before it.
    void  Begin          ();
    void  End            (const std::string & reason);

    void  SetActivity    (FullSendActivity activity, int drive = 0);

    //  Whether the Apple has the drive. The window omits a drive it lacks.
    void  SetPresent     (int drive, bool present);

    //  The Apple's reply is awaited, or has come after a wait.
    void  SetWaiting     (bool waiting);

    //  haveTracks are the tracks a check read, marked without counting
    //  toward the disk's rate.
    void  BeginDisk      (int drive, bool verified, std::span<const int> haveTracks);
    //  A 3.5-inch disk of `blocks` blocks: begun, and its blocks read so far
    //  and the unreadable ones among them.
    void  BeginBlockDisk (int drive, int blocks);
    void  SkipBlocks     (int drive, int skipped);
    void  MarkBlocks     (int drive, int read, int unreadable);

    void  SetTitle       (int drive, const std::string & title, const std::string & fileSystem);
    void  SetWriting     (int drive);
    void  MarkTrack      (int drive, int track, FullSendTrackMark mark);

    void  BeginCapture   (int drive);
    void  SetCapture     (int drive, int pass, int position, int read, int reads, int percent, double secondsLeft);
    void  MarkPosition   (int drive, int position, FullSendPositionMark mark);
    void  SetCaptureTime (int drive, double diskSeconds, double lineSeconds);

    //  A disk done: sent or a duplicate, with its row and its image's size.
    void  EndDisk        (int drive, const FullSendRow & row, uint64_t bytes);

    //  A drive with no disk, or a disk left unsent.
    void  ClearDisk      (int drive, FullSendDiskState state);

    //  A disk whose transfer failed: its time stops and its tracks stay.
    void  FailDisk       (int drive);

    //  A blank disk, counted in the totals.
    void  AddBlank       ();

    void  AddLine        (const std::string & text, int drive = 0);

    //  Each disk done takes the file name its row in the manifest has now,
    //  as an image renamed in Casso Explorer is renamed in the manifest.
    void  RenameDisks    (const std::vector<FullSendRow> & rows);

    //  An image renamed in Casso Explorer: its name in the disks done, the
    //  drive headings, and the activity lines is replaced with the new one.
    //  A boot result that arrives later under the old name is set in the
    //  renamed disk's row.
    void  RenameFile     (const std::string & oldName, const std::string & newName);

    //  An image's boot result, as BootProbe::GetVerdictName has it, and its
    //  file-system verdict, from the thread that booted it: set in the
    //  image's row of the disks done. TakeBoots returns each result since
    //  the last call, by file, for the session's manifest. renamedTo is the
    //  file's name now, when its boot renamed it.
    void  SetBoot        (const std::string & file, const std::string & boot, const std::string & renamedTo = std::string(), const std::string & fsCheck = std::string());

    std::vector<FullSendBoot>  TakeBoots ();

    //  Whether a boot result has arrived for the file, under the name it
    //  was written with.
    bool  HasBoot        (const std::string & file) const;

    //  Waits up to `ms` for the file's boot result; whether it has arrived.
    bool  WaitForBoot    (const std::string & file, DWORD ms) const;

    FullSendSnapshot  GetSnapshot () const;

private:
    struct Sample
    {
        bool    verified = false;
        bool    blocks   = false;   // a 3.5-inch disk
        double  seconds  = 0.0;
    };

    FullSendDriveStatus & GetDrive      (int drive) { return m_snapshot.drives[GetIndex (drive)]; }
    static size_t         GetIndex      (int drive) { return (drive >= 1 && drive <= (int) FullSendScreen::kDrives) ? (size_t) drive - 1 : 0; }
    double                EstimateLeft  (size_t index, double now) const;
    static bool           HasUnreadable (const FullSendDriveStatus & drive);
    static int            CountRead     (const FullSendDriveStatus & drive);
    void                  AddTimedLine  (const std::string & text, int drive = 0);
    std::string           GetNameNow    (const std::string & file) const;
    std::set<std::string> GetLongNames  (const std::string & name) const;
    static bool           ReplaceName   (std::string & ioText, const std::string & oldName, const std::string & newName, const std::set<std::string> & longNames);
    static bool           IsInLongName  (const std::string & text, size_t at, const std::string & name, const std::set<std::string> & longNames);
    static bool           IsIdle        (FullSendActivity activity);
    void                  NoteIdle      ();

    mutable std::mutex                                m_lock;
    mutable std::condition_variable                   m_bootArrived;
    SecondsFn                                         m_seconds;
    TimeFn                                            m_time;
    FullSendSnapshot                                  m_snapshot;
    FullSendActivity                                  m_resume      = FullSendActivity::None;   // the activity a wait for the Apple interrupted
    int                                               m_resumeDrive = 0;
    double                                            m_began       = 0.0;
    double                                            m_waitBegan   = 0.0;
    double                                            m_ended       = -1.0;
    double                                            m_sentSeconds = 0.0;   // over every disk sent
    double                                            m_idleSeconds = 0.0;   // over every wait for the user that ended
    double                                            m_idleSince   = -1.0;  // when the wait for the user under way began; negative with none
    std::vector<Sample>                               m_samples;   // the sector images sent
    std::vector<FullSendBoot>                         m_boots;   // each boot result the session hasn't taken
    std::set<std::string>                             m_booted;  // each file with a boot result
    std::map<std::string, std::string>                m_renames;  // each renamed image's old name and its new one
    std::array<int, FullSendScreen::kDrives>          m_baseCount   = {};   // the tracks each drive's disk began with
    std::array<double, FullSendScreen::kDrives>       m_lastMark    = {};   // when each drive's latest track or read was marked
};
