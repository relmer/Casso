#include "Pch.h"

#include "CassoLink/FullSend/FullSendStatus.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::FullSendStatus
//
////////////////////////////////////////////////////////////////////////////////

FullSendStatus::FullSendStatus (SecondsFn seconds, TimeFn time) :
    m_seconds (std::move (seconds)),
    m_time    (std::move (time))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::FormatClock
//
//  The Full Send window's format for its times.
//
////////////////////////////////////////////////////////////////////////////////

std::string FullSendStatus::FormatClock (double seconds)
{
    int  whole = (int) std::max (0.0, seconds + 0.5);



    return whole >= 3600 ? std::format ("{}:{:02}:{:02}", whole / 3600, whole / 60 % 60, whole % 60)
                         : std::format ("{}:{:02}", whole / 60, whole % 60);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::Begin
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::Begin()
{
    std::lock_guard  lock (m_lock);
    uint64_t         revision = m_snapshot.revision;



    m_snapshot          = FullSendSnapshot();
    m_snapshot.activity = FullSendActivity::Starting;
    m_snapshot.revision = revision + 1;
    m_resume            = FullSendActivity::None;
    m_resumeDrive       = 0;
    m_began             = m_seconds();
    m_ended             = -1.0;
    m_sentSeconds       = 0.0;
    m_idleSeconds       = 0.0;
    m_idleSince         = m_began;
    m_baseCount.fill (0);
    m_lastMark.fill (m_began);

    m_samples.clear();
    m_boots.clear();
    m_booted.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::End
//
//  The totals' time stops, and each drive's disk in progress is cleared.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::End (const std::string & reason)
{
    std::lock_guard  lock (m_lock);



    m_ended             = m_seconds();
    m_snapshot.activity = FullSendActivity::Ended;
    m_snapshot.drive    = 0;
    m_snapshot.reason   = reason;

    NoteIdle();

    for (FullSendDriveStatus & drive : m_snapshot.drives)
    {
        bool  busy = drive.state == FullSendDiskState::Checking || drive.state == FullSendDiskState::Sending || drive.state == FullSendDiskState::Capturing;

        drive.state = busy ? FullSendDiskState::None : drive.state;
    }

    AddTimedLine (reason);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::SetActivity
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::SetActivity (FullSendActivity activity, int drive)
{
    std::lock_guard  lock (m_lock);



    m_snapshot.activity = activity;
    m_snapshot.drive    = drive;
    m_snapshot.revision++;

    NoteIdle();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::SetPresent
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::SetPresent (int drive, bool present)
{
    std::lock_guard  lock (m_lock);



    if (drive < 1 || drive > (int) m_snapshot.present.size())
    {
        return;
    }

    m_snapshot.present[(size_t) drive - 1] = present;
    m_snapshot.revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::IsIdle
//
//  The activities that wait for the user: the first screen, before Space; a
//  disk and a key; and a prefix being typed.
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendStatus::IsIdle (FullSendActivity activity)
{
    return activity == FullSendActivity::Starting || activity == FullSendActivity::WaitingForDisk || activity == FullSendActivity::EditingPrefix;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::NoteIdle
//
//  The current activity's start or end of a wait for the user, after the
//  activity changes. A wait for the Apple's reply over a wait for the user
//  is idle too.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::NoteIdle()
{
    double  now    = m_seconds();
    bool    isIdle = IsIdle (m_snapshot.activity) || (m_snapshot.activity == FullSendActivity::WaitingForApple && IsIdle (m_resume));



    if (isIdle && m_idleSince < 0.0)
    {
        m_idleSince = now;
    }
    else if (!isIdle && m_idleSince >= 0.0)
    {
        m_idleSeconds += now - m_idleSince;
        m_idleSince    = -1.0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::SetWaiting
//
//  A wait for the Apple's reply begins over the activity it interrupts, and
//  ends with that activity again and a line with the wait's length.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::SetWaiting (bool waiting)
{
    std::lock_guard  lock (m_lock);
    bool             isWaiting = m_snapshot.activity == FullSendActivity::WaitingForApple;



    if (waiting && !isWaiting)
    {
        m_resume            = m_snapshot.activity;
        m_resumeDrive       = m_snapshot.drive;
        m_waitBegan         = m_seconds();
        m_snapshot.activity = FullSendActivity::WaitingForApple;
        m_snapshot.revision++;
        NoteIdle();
    }

    if (!waiting && isWaiting)
    {
        m_snapshot.activity = m_resume;
        m_snapshot.drive    = m_resumeDrive;
        NoteIdle();

        AddTimedLine (std::format ("The computer replied after {:.0f} seconds.", m_seconds() - m_waitBegan));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::BeginDisk
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::BeginDisk (int drive, bool verified, std::span<const int> haveTracks)
{
    std::lock_guard        lock (m_lock);
    FullSendDriveStatus  & status = GetDrive (drive);
    FullSendTrackMark      mark   = verified ? FullSendTrackMark::Verified : FullSendTrackMark::Read;
    int                    count  = 0;



    status          = FullSendDriveStatus();
    status.state    = FullSendDiskState::Sending;
    status.verified = verified;
    status.started  = m_seconds();

    for (int track : haveTracks)
    {
        if (track >= 0 && track < FullSendDriveStatus::kTracks && status.tracks[(size_t) track] == FullSendTrackMark::Unread)
        {
            status.tracks[(size_t) track] = mark;
            count++;
        }
    }

    m_baseCount[GetIndex (drive)] = count;
    m_lastMark[GetIndex (drive)]  = status.started;
    m_snapshot.revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::BeginBlockDisk
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::BeginBlockDisk (int drive, int blocks)
{
    std::lock_guard        lock (m_lock);
    FullSendDriveStatus  & status = GetDrive (drive);



    status         = FullSendDriveStatus();
    status.state   = FullSendDiskState::Sending;
    status.blocks  = std::max (blocks, 1);
    status.started = m_seconds();

    m_baseCount[GetIndex (drive)] = 0;
    m_lastMark[GetIndex (drive)]  = status.started;
    m_snapshot.revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::SkipBlocks
//
//  The free blocks of a 3.5-inch disk that aren't read. The progress is
//  measured over the others.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::SkipBlocks (int drive, int skipped)
{
    std::lock_guard        lock (m_lock);
    FullSendDriveStatus  & status = GetDrive (drive);



    if (!status.IsBlockDisk())
    {
        return;
    }

    status.skipped = std::clamp (skipped, 0, status.blocks - 1);
    status.percent = status.blocksRead * 100 / status.GetBlocksToRead();
    m_snapshot.revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::MarkBlocks
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::MarkBlocks (int drive, int read, int unreadable)
{
    std::lock_guard        lock (m_lock);
    FullSendDriveStatus  & status = GetDrive (drive);



    if (!status.IsBlockDisk())
    {
        return;
    }

    status.blocksRead            = std::clamp (read, 0, status.GetBlocksToRead());
    status.badBlocks             = std::max (unreadable, 0);
    status.percent               = status.blocksRead * 100 / status.GetBlocksToRead();
    m_lastMark[GetIndex (drive)] = m_seconds();
    m_snapshot.revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::SetTitle
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::SetTitle (int drive, const std::string & title, const std::string & fileSystem)
{
    std::lock_guard        lock (m_lock);
    FullSendDriveStatus  & status = GetDrive (drive);



    status.title      = title;
    status.fileSystem = fileSystem;
    m_snapshot.revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::SetWriting
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::SetWriting (int drive)
{
    std::lock_guard        lock (m_lock);
    FullSendDriveStatus  & status = GetDrive (drive);



    status.writing = true;
    m_snapshot.revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::MarkTrack
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::MarkTrack (int drive, int track, FullSendTrackMark mark)
{
    std::lock_guard        lock (m_lock);
    FullSendDriveStatus  & status = GetDrive (drive);



    if (track < 0 || track >= FullSendDriveStatus::kTracks)
    {
        return;
    }

    status.tracks[(size_t) track] = mark;
    status.percent                = CountRead (status) * 100 / FullSendDriveStatus::kTracks;
    m_lastMark[GetIndex (drive)]  = m_seconds();
    m_snapshot.revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::BeginCapture
//
//  The drive's disk, read as sectors until now, is captured raw: its title
//  and start time stay, and its progress begins again.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::BeginCapture (int drive)
{
    std::lock_guard        lock (m_lock);
    FullSendDriveStatus  & status = GetDrive (drive);



    //  A capture after a sector read of the disk counts from the read's start.
    if (status.state != FullSendDiskState::Sending)
    {
        status.started = m_seconds();
    }

    status.state       = FullSendDiskState::Capturing;
    status.positions.assign (FullSendDriveStatus::kPositions, FullSendPositionMark::Unread);
    status.pass        = 1;
    status.position    = 0;
    status.read        = 0;
    status.reads       = 0;
    status.percent     = 0;
    status.secondsLeft = -1.0;

    m_lastMark[GetIndex (drive)] = m_seconds();
    m_snapshot.revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::SetCapture
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::SetCapture (int drive, int pass, int position, int read, int reads, int percent, double secondsLeft)
{
    std::lock_guard        lock (m_lock);
    FullSendDriveStatus  & status = GetDrive (drive);



    status.pass        = pass;
    status.position    = position;
    status.read        = read;
    status.reads       = reads;
    status.percent     = percent;
    status.secondsLeft = secondsLeft;

    if (position >= 0 && (size_t) position < status.positions.size() && status.positions[(size_t) position] == FullSendPositionMark::Unread)
    {
        status.positions[(size_t) position] = FullSendPositionMark::Read;
    }

    m_lastMark[GetIndex (drive)] = m_seconds();
    m_snapshot.revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::MarkPosition
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::MarkPosition (int drive, int position, FullSendPositionMark mark)
{
    std::lock_guard        lock (m_lock);
    FullSendDriveStatus  & status = GetDrive (drive);



    if (position >= 0 && (size_t) position < status.positions.size())
    {
        status.positions[(size_t) position] = mark;
        m_snapshot.revision++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::SetCaptureTime
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::SetCaptureTime (int drive, double diskSeconds, double lineSeconds)
{
    std::lock_guard        lock (m_lock);
    FullSendDriveStatus  & status = GetDrive (drive);



    status.diskSeconds = diskSeconds;
    status.lineSeconds = lineSeconds;
    m_snapshot.revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::EndDisk
//
//  The disk goes to the top of the list of disks done and into the totals.
//  A sector image's time is a sample for the next disk's time left.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::EndDisk (int drive, const FullSendRow & row, uint64_t bytes)
{
    std::lock_guard        lock (m_lock);
    FullSendDriveStatus  & status      = GetDrive (drive);
    FullSendTotals       & totals      = m_snapshot.totals;
    bool                   isDuplicate = row.status == FullSendManifest::kStatusDuplicate;
    bool                   isRaw       = row.status == FullSendManifest::kStatusRawCapture;
    FullSendDoneDisk       done;



    done.row        = row;
    done.fileSystem = status.fileSystem;
    done.seconds    = m_seconds() - status.started;

    if (isRaw)
    {
        done.diskSeconds = status.diskSeconds;
        done.lineSeconds = status.lineSeconds;
    }

    m_snapshot.disks.insert (m_snapshot.disks.begin(), done);

    //  A new image can have the name of an earlier one that was renamed or
    //  deleted. A boot result under that name is the new image's from here on,
    //  and the earlier image's result isn't.
    m_renames.erase (row.file);
    m_booted.erase  (row.file);

    totals.duplicates         += isDuplicate ? 1 : 0;
    totals.sent               += isDuplicate ? 0 : 1;
    totals.rawCaptures        += isRaw ? 1 : 0;
    totals.badSectors         += (!isRaw && (row.unreadable != 0 || row.unreliable != 0)) ? 1 : 0;
    totals.bytes              += bytes;
    totals.captureDiskSeconds += done.diskSeconds;
    totals.captureLineSeconds += done.lineSeconds;

    if (!isDuplicate)
    {
        m_sentSeconds += done.seconds;
    }

    if (!isDuplicate && !isRaw)
    {
        m_samples.push_back ({ status.verified, status.IsBlockDisk(), done.seconds });
    }

    status.state       = isDuplicate ? FullSendDiskState::Duplicate : FullSendDiskState::Sent;
    status.percent     = 100;
    status.secondsLeft = -1.0;
    status.elapsed     = done.seconds;
    m_snapshot.revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::ClearDisk
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::ClearDisk (int drive, FullSendDiskState state)
{
    std::lock_guard  lock (m_lock);



    GetDrive (drive)       = FullSendDriveStatus();
    GetDrive (drive).state = state;
    m_snapshot.revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::FailDisk
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::FailDisk (int drive)
{
    std::lock_guard        lock   (m_lock);
    FullSendDriveStatus  & status = GetDrive (drive);



    if (status.state == FullSendDiskState::Sending || status.state == FullSendDiskState::Capturing)
    {
        status.elapsed     = m_seconds() - status.started;
        status.secondsLeft = -1.0;
        status.state       = FullSendDiskState::Failed;
        m_snapshot.revision++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::AddBlank
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::AddBlank()
{
    std::lock_guard  lock (m_lock);



    m_snapshot.totals.blanks++;
    m_snapshot.revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::AddLine
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::AddLine (const std::string & text, int drive)
{
    std::lock_guard  lock (m_lock);



    AddTimedLine (text, drive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::RenameDisks
//
//  A disk's row is found by its sequence and fingerprint.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::RenameDisks (const std::vector<FullSendRow> & rows)
{
    std::lock_guard  lock (m_lock);
    bool             changed = false;



    for (FullSendDoneDisk & disk : m_snapshot.disks)
    {
        auto  found = std::find_if (rows.begin(), rows.end(), [&disk] (const FullSendRow & row) { return row.sequence == disk.row.sequence && row.fingerprint == disk.row.fingerprint; });

        if (found != rows.end() && !found->file.empty() && found->file != disk.row.file)
        {
            disk.row.file = found->file;
            changed       = true;
        }
    }

    m_snapshot.revision += changed ? 1 : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::RenameFile
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::RenameFile (const std::string & oldName, const std::string & newName)
{
    std::lock_guard        lock      (m_lock);
    std::set<std::string>  longNames = GetLongNames (oldName);
    bool                   changed   = false;



    if (oldName.empty() || newName.empty() || oldName == newName)
    {
        return;
    }

    for (FullSendDoneDisk & disk : m_snapshot.disks)
    {
        if (_stricmp (disk.row.file.c_str(), oldName.c_str()) == 0)
        {
            disk.row.file = newName;
            changed       = true;
        }
    }

    for (FullSendDriveStatus & drive : m_snapshot.drives)
    {
        changed |= ReplaceName (drive.title, oldName, newName, longNames);
    }

    for (FullSendLine & line : m_snapshot.lines)
    {
        changed |= ReplaceName (line.text, oldName, newName, longNames);
    }

    for (auto & [old, renamed] : m_renames)
    {
        renamed = (renamed == oldName) ? newName : renamed;
    }

    m_renames[oldName]   = newName;
    m_snapshot.revision += changed ? 1 : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::GetNameNow
//
//  The file's name after any rename. Called with the lock taken.
//
////////////////////////////////////////////////////////////////////////////////

std::string FullSendStatus::GetNameNow (const std::string & file) const
{
    auto  found = m_renames.find (file);



    return found != m_renames.end() ? found->second : file;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::GetLongNames
//
//  Each image with a longer file name that contains `name`, such as
//  0005 Zork.woz for Zork.woz. Called with the lock taken.
//
////////////////////////////////////////////////////////////////////////////////

std::set<std::string> FullSendStatus::GetLongNames (const std::string & name) const
{
    std::set<std::string>  found;



    for (const FullSendDoneDisk & disk : m_snapshot.disks)
    {
        for (const std::string & file : { disk.row.file, disk.row.duplicateOf })
        {
            if (file.size() > name.size() && file.find (name) != std::string::npos)
            {
                found.insert (file);
            }
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::IsInLongName
//
//  Whether the occurrence of `name` at `at` is part of one of longNames.
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendStatus::IsInLongName (const std::string & text, size_t at, const std::string & name, const std::set<std::string> & longNames)
{
    for (const std::string & longName : longNames)
    {
        for (size_t in = longName.find (name); in != std::string::npos; in = longName.find (name, in + 1))
        {
            if (at >= in && text.compare (at - in, longName.size(), longName) == 0)
            {
                return true;
            }
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::ReplaceName
//
//  Each whole occurrence of oldName in the text: one with no character before
//  or after it that could be part of a file name, so 0001.woz in 0001.woz.bak
//  is left alone. A file name can have spaces, so each longer one of an image
//  is checked too. Whether any was replaced.
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendStatus::ReplaceName (std::string & ioText, const std::string & oldName, const std::string & newName, const std::set<std::string> & longNames)
{
    bool    replaced = false;
    size_t  at       = ioText.find (oldName);



    while (at != std::string::npos)
    {
        size_t  end     = at + oldName.size();
        bool    goesOn  = end < ioText.size() && (std::isalnum ((unsigned char) ioText[end]) || (ioText[end] == '.' && end + 1 < ioText.size() && std::isalnum ((unsigned char) ioText[end + 1])));
        bool    isInner = at > 0 && (std::isalnum ((unsigned char) ioText[at - 1]) || strchr ("-_.", ioText[at - 1]) != nullptr);
        bool    isWhole = !goesOn && !isInner && !IsInLongName (ioText, at, oldName, longNames);

        if (isWhole)
        {
            ioText.replace (at, oldName.size(), newName);
            replaced = true;
            end      = at + newName.size();
        }

        at = ioText.find (oldName, end);
    }

    return replaced;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::SetBoot
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::SetBoot (const std::string & file, const std::string & boot, const std::string & renamedTo, const std::string & fsCheck)
{
    std::lock_guard  lock (m_lock);



    std::string      now = GetNameNow (file);



    for (FullSendDoneDisk & disk : m_snapshot.disks)
    {
        if (disk.row.file == now)
        {
            disk.row.boot    = boot;
            disk.row.fsCheck = fsCheck;
            disk.row.file    = renamedTo.empty() ? now : renamedTo;
        }
    }

    m_boots.push_back ({ file, boot, fsCheck });
    m_booted.insert (file);
    m_snapshot.revision++;
    m_bootArrived.notify_all();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::HasBoot
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendStatus::HasBoot (const std::string & file) const
{
    std::lock_guard  lock (m_lock);



    return m_booted.contains (file);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::WaitForBoot
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendStatus::WaitForBoot (const std::string & file, DWORD ms) const
{
    std::unique_lock  lock (m_lock);



    return m_bootArrived.wait_for (lock, std::chrono::milliseconds (ms), [this, &file] () { return m_booted.contains (file); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::TakeBoots
//
////////////////////////////////////////////////////////////////////////////////

std::vector<FullSendBoot> FullSendStatus::TakeBoots()
{
    std::lock_guard            lock (m_lock);
    std::vector<FullSendBoot>  boots = std::move (m_boots);



    m_boots.clear();

    return boots;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::AddTimedLine
//
//  Called with the lock taken.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendStatus::AddTimedLine (const std::string & text, int drive)
{
    m_snapshot.lines.push_back ({ m_time(), text, drive });
    m_snapshot.revision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::GetSnapshot
//
//  A copy with the times as of now: each disk in progress has its elapsed
//  time and time left, and the totals their elapsed time and average.
//
////////////////////////////////////////////////////////////////////////////////

FullSendSnapshot FullSendStatus::GetSnapshot() const
{
    std::lock_guard   lock (m_lock);
    FullSendSnapshot  snapshot = m_snapshot;
    double            now      = m_seconds();
    double            end      = 0.0;
    double            idle     = 0.0;



    for (size_t index = 0; index < snapshot.drives.size(); index++)
    {
        FullSendDriveStatus  & drive = snapshot.drives[index];
        bool                   busy  = drive.state == FullSendDiskState::Sending || drive.state == FullSendDiskState::Capturing;

        if (busy)
        {
            drive.elapsed     = now - drive.started;
            drive.secondsLeft = EstimateLeft (index, now);
        }
    }

    end  = m_ended >= 0.0 ? m_ended : now;
    idle = m_idleSeconds + (m_idleSince >= 0.0 ? end - m_idleSince : 0.0);

    snapshot.waited         = snapshot.activity == FullSendActivity::WaitingForApple ? now - m_waitBegan : 0.0;
    snapshot.totals.idle    = idle;
    snapshot.totals.elapsed = end - m_began - idle;
    snapshot.totals.average = snapshot.totals.sent != 0 ? m_sentSeconds / snapshot.totals.sent : 0.0;

    return snapshot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::EstimateLeft
//
//  A raw capture's time left is the capture's, less the time since it was
//  set. A sector image's is the tracks left at the rate of the tracks read
//  since the disk began, once kRateTracks are, and before that the average
//  of the sector images read the same way, less the time so far. Negative
//  with neither, and for a sector read with an unreadable track.
//
////////////////////////////////////////////////////////////////////////////////

double FullSendStatus::EstimateLeft (size_t index, double now) const
{
    const FullSendDriveStatus  & drive   = m_snapshot.drives[index];
    double                       since   = now - m_lastMark[index];
    int                          read    = CountRead (drive);
    int                          counted = read - m_baseCount[index];
    double                       total   = 0.0;
    int                          samples = 0;



    if (drive.state == FullSendDiskState::Capturing)
    {
        return drive.secondsLeft < 0.0 ? -1.0 : std::max (0.0, drive.secondsLeft - since);
    }

    if (drive.IsBlockDisk() && drive.blocksRead > 0)
    {
        double  rate = (m_lastMark[index] - drive.started) / drive.blocksRead;

        return std::max (0.0, rate * (drive.GetBlocksToRead() - drive.blocksRead) - since);
    }

    //  A track with unreadable sectors is retried, and the tracks after it of a
    //  disk with no file system are read once, so neither gives a rate. The
    //  disk may be copy-protected, and a raw capture is what follows.
    if (!drive.IsBlockDisk() && HasUnreadable (drive))
    {
        return -1.0;
    }

    if (!drive.IsBlockDisk() && counted >= kRateTracks)
    {
        double  rate = (m_lastMark[index] - drive.started) / counted;

        return std::max (0.0, rate * (FullSendDriveStatus::kTracks - read) - since);
    }

    for (const Sample & sample : m_samples)
    {
        if (sample.verified == drive.verified && sample.blocks == drive.IsBlockDisk())
        {
            total += sample.seconds;
            samples++;
        }
    }

    return samples == 0 ? -1.0 : std::max (0.0, total / samples - (now - drive.started));
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::HasUnreadable
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendStatus::HasUnreadable (const FullSendDriveStatus & drive)
{
    return std::any_of (drive.tracks.begin(), drive.tracks.end(), [] (FullSendTrackMark mark) { return mark == FullSendTrackMark::Unreadable; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendStatus::CountRead
//
////////////////////////////////////////////////////////////////////////////////

int FullSendStatus::CountRead (const FullSendDriveStatus & drive)
{
    return (int) std::count_if (drive.tracks.begin(), drive.tracks.end(), [] (FullSendTrackMark mark) { return mark != FullSendTrackMark::Unread; });
}
