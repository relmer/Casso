#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/Disk/ChangePrompt.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Devices/Floppy35/Gcr35Track.h"
#include "Devices/Floppy35/Sony35BlockDisk.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "Devices/Floppy35/Sony35WozDisk.h"




//  Register indices: CA1, CA0, SEL, CA2 from bit 3 down.
static constexpr int  s_kRegDirection  = 0x0;
static constexpr int  s_kRegIndex0     = 0x1;
static constexpr int  s_kRegIndex1     = 0x3;
static constexpr int  s_kRegSuperDrive = 0x5;
static constexpr int  s_kRegMfmMode    = 0x7;
static constexpr int  s_kRegSwitched   = 0xC;
static constexpr int  s_kRegHighDens   = 0xF;
static constexpr int  s_kRegDiskIn     = 0x2;
static constexpr int  s_kRegStepping   = 0x4;
static constexpr int  s_kRegProtected  = 0x6;
static constexpr int  s_kRegMotorOn    = 0x8;
static constexpr int  s_kRegSingleSide = 0x9;
static constexpr int  s_kRegTrack0     = 0xA;
static constexpr int  s_kRegReady      = 0xB;
static constexpr int  s_kRegInstalled  = 0xD;
static constexpr int  s_kRegTach       = 0xE;

//  Commands, by the same index.
static constexpr int  s_kCmdStepIn     = 0x0;
static constexpr int  s_kCmdStepOut    = 0x1;
static constexpr int  s_kCmdClearSwitch = 0x3;
static constexpr int  s_kCmdStep       = 0x4;
static constexpr int  s_kCmdMotorOn    = 0x8;
static constexpr int  s_kCmdMotorOff   = 0x9;
static constexpr int  s_kCmdEject      = 0xD;

//  Tachometer half-periods a revolution: 60 pulses.
static constexpr size_t  s_kTachEdges  = 120;





////////////////////////////////////////////////////////////////////////////////
//
//  ~Sony35Drive
//
////////////////////////////////////////////////////////////////////////////////

Sony35Drive::~Sony35Drive()
{
    HRESULT  hr = Flush();



    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Insert
//
//  A file that starts "WOZ" is a WOZ image, and any other a block image.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::Insert (IDiskFileIo & fileIo, const std::string & path, const WriteProtectInfo & hostProtect, std::wstring & outError)
{
    constexpr size_t                  kSignatureBytes = 4;
    HRESULT                           hr              = S_OK;
    HRESULT                           probe           = S_OK;
    bool                              isWoz           = false;
    std::vector<Byte>                 head            (kSignatureBytes, 0);
    std::vector<Byte>                 bytes;
    std::unique_ptr<Sony35WozDisk>    woz;
    std::unique_ptr<Sony35BlockDisk>  blocks;



    hr = Eject();
    CHRF (hr, outError = ChangePrompt::FormatNotChanged (GetImagePath()));

    probe = fileIo.ReadAt (path, 0, head);
    isWoz = SUCCEEDED (probe) && head[0] == 'W' && head[1] == 'O' && head[2] == 'Z';

    if (isWoz)
    {
        hr = fileIo.ReadAllBytes (path, bytes);
        CHR (hr);

        woz = std::make_unique<Sony35WozDisk>();
        hr  = woz->Load (&fileIo, path, bytes, hostProtect, outError);
        CHR (hr);

        m_disk = std::move (woz);
    }
    else
    {
        blocks = std::make_unique<Sony35BlockDisk>();
        hr     = blocks->Attach (fileIo, path, hostProtect, outError);
        CHR (hr);

        m_disk = std::move (blocks);
    }

    m_sides       = m_disk->GetSides();
    m_mediaId     = m_nextMediaId++;
    m_fileIo      = &fileIo;
    m_fileVersion = m_fileVersions->Open (fileIo, path);

    m_tracks.clear();
    m_dirty.clear();
    Emit (Floppy35Op::Insert);

    //  A motor-on command latched while the drive was empty starts the
    //  spindle now.
    if (m_motorOn)
    {
        m_spinLeftNs = kSpinUpNs;
        Emit (Floppy35Op::MotorOn);
    }

    m_diskSwitched = true;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Eject
//
//  The new file is reported once the disk is out of the drive.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::Eject()
{
    HRESULT          hr     = S_OK;
    std::string      path   = GetImagePath();
    std::string      newPath;
    ImageMoveReason  reason = ImageMoveReason::FileChanged;



    BAIL_OUT_IF (!HasDisk(), S_OK);

    if (m_fileIo != nullptr)
    {
        hr = FlushOrSaveBeside (*m_fileIo, ImageFlush::Whole, newPath, reason);
        CHR (hr);
    }

    hr = RemoveDisk();
    CHR (hr);

    if (!newPath.empty() && m_onMove)
    {
        m_onMove (path, newPath, reason, false);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RemoveDisk
//
//  With history on, or on a replay's second machine, the disk goes in the
//  history: a copy in memory of one on a file, whose file is released.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::RemoveDisk()
{
    HRESULT                   hr         = S_OK;
    bool                      hasDisk    = HasDisk();
    std::optional<uint64_t>   position   = GetHistoryPosition();
    bool                      isInMemory = hasDisk && m_disk->IsInMemory();
    bool                      isRetained = position.has_value() || m_isReplayCopy;
    bool                      hasChanged = false;
    std::string               path;
    ReplayBlockMedia          copy;
    Sony35DiskHistory::Entry  entry;



    BAIL_OUT_IF (!hasDisk, S_OK);

    hr = PutTracks (IsFlushHeld());
    CHR (hr);

    path       = GetImagePath();
    hasChanged = !isInMemory && m_disk->HasChangedOnHost();

    if (isRetained && !isInMemory)
    {
        hr = m_disk->CopyForReplay (copy);
        CHR (hr);

        hr = Sony35DiskHistory::MakeDisk (copy, entry.disk);
        CHR (hr);
    }

    if (isRetained && isInMemory)
    {
        entry.disk = std::move (m_disk);
    }
    else if (IsFlushHeld())
    {
        m_disk->Release();
    }
    else
    {
        hr = m_disk->Detach();
        CHR (hr);
    }

    m_disk.reset();

    if (!isInMemory && m_fileIo != nullptr)
    {
        m_fileVersions->Close (*m_fileIo, path, hasChanged);
    }

    if (isRetained)
    {
        entry.mediaId     = m_mediaId;
        entry.keyframes   = std::move (m_keyframes);
        entry.fileVersion = m_fileVersion;

        m_history.Add (std::move (entry));
    }

    m_mediaId = kEmptyMediaId;
    m_keyframes.clear();

    if (m_motorOn)
    {
        Emit (Floppy35Op::MotorOff);
    }

    m_tracks.clear();
    m_dirty.clear();
    m_motorOn = false;
    Emit (Floppy35Op::Eject);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetHistoryPosition
//
////////////////////////////////////////////////////////////////////////////////

std::optional<uint64_t> Sony35Drive::GetHistoryPosition() const
{
    return m_getPosition ? m_getPosition() : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SeatDisk
//
//  Puts the disk with a keyframe's number in the drive, from the history, or
//  empties the drive. The disk there moves to the history as it is, on its
//  file if it has one. A number the history doesn't have fails, with the
//  disk in the drive left there.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::SeatDisk (uint64_t mediaId)
{
    HRESULT                   hr      = S_OK;
    bool                      isKnown = mediaId == kEmptyMediaId || m_history.Has (mediaId);
    bool                      isTaken = false;
    Sony35DiskHistory::Entry  seat;
    Sony35DiskHistory::Entry  outgoing;



    BAIL_OUT_IF (mediaId == kNoMediaId || mediaId == m_mediaId, S_OK);

    CBREx (isKnown, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    isTaken = m_history.TryTake (mediaId, seat);

    if (HasDisk())
    {
        outgoing.disk        = std::move (m_disk);
        outgoing.mediaId     = m_mediaId;
        outgoing.keyframes   = std::move (m_keyframes);
        outgoing.fileVersion = m_fileVersion;

        m_history.Add (std::move (outgoing));
    }

    m_mediaId     = mediaId;
    m_disk        = std::move (seat.disk);
    m_keyframes   = std::move (seat.keyframes);
    m_fileVersion = seat.fileVersion;

    if (isTaken)
    {
        m_sides = m_disk->GetSides();
    }

    m_tracks.clear();
    m_dirty.clear();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReturnToFile
//
//  A 5.25-inch disk's flush does the same with a file another program changed:
//  the file has that program's version, and the guest's goes to a new file
//  that the drive then has.
//
//  A disk that is in memory since its file changed or didn't open stays there:
//  the user picks where it goes. One from KeepInMemory stays there too.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::ReturnToFile (IDiskFileIo & fileIo, std::string & outNewPath)
{
    HRESULT  hr        = S_OK;
    bool     isCurrent = false;



    outNewPath.clear();

    BAIL_OUT_IF (!HasDisk() || !m_disk->IsInMemory(), S_OK);

    if (m_keptIds.contains (m_mediaId))
    {
        SetUnsaved (m_keptIds[m_mediaId], ImageMoveReason::TemporaryMachine);
        BAIL_OUT_IF (true, S_OK);
    }

    BAIL_OUT_IF (m_mediaId == m_offFileId, S_OK);

    isCurrent = m_fileVersions->IsCurrent (fileIo, GetImagePath(), m_fileVersion);
    hr        = m_disk->ReturnToFile (fileIo, !isCurrent);

    if (hr == STG_E_NOTCURRENT)
    {
        hr = SaveBesideFile (fileIo, outNewPath);
    }

    if (FAILED (hr))
    {
        SetUnsaved (true, GetReasonInMemory (hr));
    }

    CHR (hr);

    BAIL_OUT_IF (!outNewPath.empty(), S_OK);

    ClearUnsaved();

    m_fileIo      = &fileIo;
    m_fileVersion = m_fileVersions->Open (fileIo, GetImagePath());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoteKeyframe
//
////////////////////////////////////////////////////////////////////////////////

void Sony35Drive::NoteKeyframe (uint64_t id)
{
    if (!HasDisk())
    {
        return;
    }

    m_keyframes.push_back (id);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PruneHistory
//
////////////////////////////////////////////////////////////////////////////////

void Sony35Drive::PruneHistory (std::span<const uint64_t> ids)
{
    m_history.Prune (ids, [this] (const std::string & path, bool hasChanged) { CloseFileVersion (path, hasChanged); });

    Sony35DiskHistory::PruneKeyframes (m_keyframes, ids);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveHistory
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::SaveHistory (std::span<const uint64_t> ids, SavedImageHistory::Floppy35 & outSaved)
{
    HRESULT  hr = S_OK;



    outSaved         = {};
    outSaved.mediaId = m_mediaId;
    outSaved.keyframeIds.assign (ids.size(), kEmptyMediaId);

    if (HasDisk())
    {
        outSaved.paths = m_disk->GetFormerPaths();
        outSaved.paths.push_back (m_disk->GetPath());

        Sony35DiskHistory::MarkKeyframes (m_mediaId, m_keyframes, ids, outSaved.keyframeIds);
    }

    hr = m_history.Save (ids, outSaved.keyframeIds, outSaved.retained);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RestoreHistory
//
//  A drive that had a disk has one, and one that was empty is empty. A disk
//  whose file changed has the saved number in m_offFileId too, so it stays in
//  memory until the user answers the prompt, and in m_unsavedId, so it is
//  saved before it is ejected. So does a disk from KeepInMemory, in m_keptIds.
//  Each saved disk is read before anything is replaced, and nothing changes on
//  a failure.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::RestoreHistory (uint64_t firstId, const SavedImageHistory::Floppy35 & saved, const SavedImageHistory::PathTest & isKeptInMemory)
{
    HRESULT                                hr         = S_OK;
    bool                                   isSameDisk = saved.mediaId != kNoMediaId && HasDisk() == (saved.mediaId != kEmptyMediaId) && HasDisk() == !saved.paths.empty();
    bool                                   isNew      = false;
    bool                                   hasEach    = false;
    uint64_t                               last       = saved.mediaId;
    std::set<uint64_t>                     known      = { kEmptyMediaId, saved.mediaId };
    std::map<uint64_t, bool>               kept;
    std::vector<Sony35DiskHistory::Entry>  entries;



    CBREx (isSameDisk, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (const SavedImageHistory::RetainedDisk & disk : saved.retained)
    {
        isNew = disk.mediaId != kNoMediaId && known.insert (disk.mediaId).second;
        CBREx (isNew, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        hr = Sony35DiskHistory::Restore (disk, firstId, saved.keyframeIds, entries.emplace_back());
        CHR (hr);

        last = std::max (last, disk.mediaId);

        if (isKeptInMemory (disk.paths.back()))
        {
            kept[disk.mediaId] = false;
        }
    }

    hasEach = std::all_of (saved.keyframeIds.begin(), saved.keyframeIds.end(), [&known] (uint64_t each) { return known.contains (each); });
    CBREx (hasEach, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (m_keptIds.contains (m_mediaId))
    {
        kept[saved.mediaId] = m_keptIds[m_mediaId];
    }

    m_history.Prune ({}, [this] (const std::string & path, bool hasChanged) { CloseFileVersion (path, hasChanged); });

    for (Sony35DiskHistory::Entry & entry : entries)
    {
        m_history.Add (std::move (entry));
    }

    m_offFileId   = (m_offFileId == m_mediaId) ? saved.mediaId : kNoMediaId;
    m_unsavedId   = (m_unsavedId == m_mediaId) ? saved.mediaId : kNoMediaId;
    m_keptIds     = std::move (kept);
    m_mediaId     = saved.mediaId;
    m_nextMediaId = std::max (m_nextMediaId, last + 1);

    m_keyframes.clear();

    if (HasDisk())
    {
        m_disk->SetFormerPaths (SavedImageHistory::GetFormerPaths (saved.paths, m_disk->GetPath()));
        m_keyframes = Sony35DiskHistory::FindKeyframes (m_mediaId, firstId, saved.keyframeIds);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReleaseReplacedFiles
//
////////////////////////////////////////////////////////////////////////////////

void Sony35Drive::ReleaseReplacedFiles()
{
    m_history.ReleaseFiles ([this] (const std::string & path, bool hasChanged) { CloseFileVersion (path, hasChanged); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CloseFileVersion
//
////////////////////////////////////////////////////////////////////////////////

void Sony35Drive::CloseFileVersion (const std::string & path, bool hasChanged)
{
    if (m_fileIo != nullptr)
    {
        m_fileVersions->Close (*m_fileIo, path, hasChanged);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Flush
//
//  The disk goes to a new file only when its file changed. After any other
//  failure, a later flush writes it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::Flush()
{
    HRESULT      hr        = S_OK;
    std::string  path      = GetImagePath();
    std::string  newPath;
    bool         isNewFile = false;



    BAIL_OUT_IF (!HasDisk(), S_OK);

    hr        = PutTracks (IsFlushHeld());
    isNewFile = hr == HRESULT_FROM_WIN32 (ERROR_FILE_INVALID);

    if (isNewFile && !m_disk->IsInMemory() && m_fileIo != nullptr)
    {
        hr = SaveBesideFile (*m_fileIo, newPath);
    }

    CHR (hr);

    if (!newPath.empty() && m_onMove)
    {
        m_onMove (path, newPath, ImageMoveReason::FileChanged, true);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DropFlushedTracks
//
//  The tracks are read from the disk again after a flush, as they are after a
//  keyframe loads, so the machine and a replay read the same bits. A block image
//  has the sectors of a track, and not the guest's spacing between them.
//
////////////////////////////////////////////////////////////////////////////////

void Sony35Drive::DropFlushedTracks()
{
    std::erase_if (m_tracks, [this] (const auto & track) { return !m_dirty.contains (track.first); });

    m_hasFlushedTracks = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PutTracks
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::PutTracks (bool isHeld)
{
    HRESULT  hr        = S_OK;
    bool     isWritten = !m_dirty.empty();



    m_hasNewWrites = m_hasNewWrites || (!m_dirty.empty() && m_mediaId == m_unsavedId);
    m_hasLater     = m_hasLater     || (!m_dirty.empty() && IsOlderThanFile());

    if (!m_dirty.empty() && m_keptIds.contains (m_mediaId))
    {
        m_keptIds[m_mediaId] = true;
    }

    hr = m_disk->Flush (m_tracks, m_dirty, isHeld);

    m_hasFlushedTracks = m_hasFlushedTracks || (isWritten && m_dirty.empty());

    //  A write in progress goes on in the track as the guest has it.
    if (m_hasFlushedTracks && !IsWriting())
    {
        DropFlushedTracks();
    }

    if (!isHeld)
    {
        m_hasFailed = FAILED (hr) && hr != HRESULT_FROM_WIN32 (ERROR_FILE_INVALID);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsFlushedToNewFile
//
////////////////////////////////////////////////////////////////////////////////

bool Sony35Drive::IsFlushedToNewFile (ImageFlush flush) const
{
    bool  isUnsaved = HasDisk() && m_disk->IsInMemory() && m_mediaId == m_unsavedId;
    bool  isWhole   = flush == ImageFlush::Whole && !m_keptIds.contains (m_mediaId);
    bool  hasNew    = (flush == ImageFlush::Whole || flush == ImageFlush::Writes) && m_hasNewWrites;



    return isUnsaved && (isWhole || hasNew);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetUnsaved
//
////////////////////////////////////////////////////////////////////////////////

void Sony35Drive::SetUnsaved (bool hasNewWrites, ImageMoveReason reason)
{
    m_unsavedId    = m_mediaId;
    m_hasNewWrites = hasNewWrites;
    m_hasLater     = false;
    m_reason       = reason;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClearUnsaved
//
////////////////////////////////////////////////////////////////////////////////

void Sony35Drive::ClearUnsaved()
{
    m_unsavedId    = kNoMediaId;
    m_hasNewWrites = false;
    m_hasLater     = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetImagePath
//
//  Empty with no disk.
//
////////////////////////////////////////////////////////////////////////////////

const std::string & Sony35Drive::GetImagePath() const
{
    static const std::string  s_none;



    return (m_disk != nullptr) ? m_disk->GetPath() : s_none;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetPhases
//
//  LSTRB rising runs the command the other lines select.
//
////////////////////////////////////////////////////////////////////////////////

void Sony35Drive::SetPhases (bool ca0, bool ca1, bool ca2, bool lstrb)
{
    bool  strobe = lstrb && !m_lstrb && m_enabled;



    m_ca0   = ca0;
    m_ca1   = ca1;
    m_ca2   = ca2;
    m_lstrb = lstrb;

    if (strobe)
    {
        RunCommand (GetRegister());
    }

    //  After the command, so motor-on counts.
    NoteAccess();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetEnabled
//
////////////////////////////////////////////////////////////////////////////////

void Sony35Drive::SetEnabled (bool isEnabled)
{
    if (isEnabled)
    {
        m_offLeftNs = 0;
    }
    else if (m_enabled && m_motorOn)
    {
        m_offLeftNs = kMotorOffNs;
    }

    m_enabled = isEnabled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSel
//
////////////////////////////////////////////////////////////////////////////////

void Sony35Drive::SetSel (bool sel)
{
    if (sel != m_sel)
    {
        m_sel = sel;
        Emit (Floppy35Op::Side);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSense
//
////////////////////////////////////////////////////////////////////////////////

bool Sony35Drive::GetSense() const
{
    bool  hasDisk  = HasDisk();
    bool  ejecting = m_ejectLeftNs > 0;
    int   reg      = GetRegister();



    NoteAccess();

    switch (reg)
    {
        case s_kRegDirection:  return m_stepOut;
        case s_kRegDiskIn:     return !hasDisk;
        case s_kRegStepping:   return m_stepLeftNs == 0;
        case s_kRegProtected:  return !(hasDisk && IsWriteProtected());
        case s_kRegMotorOn:    return !m_motorOn;
        case s_kRegSingleSide: return true;
        case s_kRegTrack0:     return m_track != 0;
        case s_kRegReady:      return !(m_motorOn && hasDisk && !ejecting && m_spinLeftNs == 0);
        case s_kRegInstalled:  return false;

        // The SuperDrive's lines, low on an 800K drive: not a SuperDrive, not
        // in MFM mode, no index pulse, no 1.44 MB disk. The 3.5 controller
        // card's firmware reads them to find which kind of drive is attached.
        case s_kRegIndex0:
        case s_kRegIndex1:
        case s_kRegSuperDrive:
        case s_kRegMfmMode:
        case s_kRegHighDens:   return false;

        case s_kRegSwitched:   return m_diskSwitched;

        case s_kRegTach:
        {
            size_t  bits = Gcr35Track::GetTrackBits (m_track);



            return ((m_position * s_kTachEdges / bits) & 1) != 0;
        }

        default:
            return true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Advance
//
////////////////////////////////////////////////////////////////////////////////

void Sony35Drive::Advance (uint64_t elapsedNs)
{
    TurnUnread();

    m_unreadNs = IsTurning() ? m_unreadNs + elapsedNs : 0;

    m_stepLeftNs = (m_stepLeftNs > elapsedNs) ? m_stepLeftNs - elapsedNs : 0;
    m_spinLeftNs = (m_spinLeftNs > elapsedNs) ? m_spinLeftNs - elapsedNs : 0;

    if (m_offLeftNs > 0)
    {
        m_offLeftNs = (m_offLeftNs > elapsedNs) ? m_offLeftNs - elapsedNs : 0;

        if (m_offLeftNs == 0)
        {
            RunCommand (s_kCmdMotorOff);
        }
    }

    if (m_ejectLeftNs > 0)
    {
        m_ejectLeftNs = (m_ejectLeftNs > elapsedNs) ? m_ejectLeftNs - elapsedNs : 0;

        if (m_ejectLeftNs == 0)
        {
            HRESULT  hr = Eject();



            if (FAILED (hr) && m_onEjectFailed)
            {
                m_onEjectFailed();
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConsumeActivity
//
////////////////////////////////////////////////////////////////////////////////

bool Sony35Drive::ConsumeActivity()
{
    bool  had = m_hasActivity;



    m_hasActivity = false;
    return had;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoteAccess
//
//  Sets the activity flag while the disk turns, unless the drive is set to
//  load at real speed. Const so a status read can call it.
//
////////////////////////////////////////////////////////////////////////////////

void Sony35Drive::NoteAccess() const
{
    if (IsTurning() && !m_isRealSpeed)
    {
        m_hasActivity = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadCell
//
//  The bit under the head, then the disk turns one cell. A stopped motor or
//  an empty drive returns 0 for every cell, and so does a side the disk
//  doesn't have, though the disk turns.
//
////////////////////////////////////////////////////////////////////////////////

Byte Sony35Drive::ReadCell (uint64_t cellEndNs)
{
    Byte  bit = 0;



    (void) cellEndNs;

    m_isWriting = false;

    if (!IsTurning())
    {
        return 0;
    }

    if (m_hasFlushedTracks)
    {
        DropFlushedTracks();
    }

    NoteAccess();

    m_unreadNs -= std::min<uint64_t> (m_unreadNs, kCellNs);

    if (GetSide() >= m_sides)
    {
        m_position = (m_position + 1) % GetTurnBits();
        return 0;
    }

    {
        std::vector<Byte>  & bits = GetTrackBits();



        m_position %= bits.size();
        bit         = bits[m_position];
        m_position  = (m_position + 1) % bits.size();
    }

    WatchMarks (bit);

    return bit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteCell
//
////////////////////////////////////////////////////////////////////////////////

void Sony35Drive::WriteCell (Byte bit, uint64_t cellEndNs)
{
    (void) cellEndNs;

    m_isWriting = false;

    if (!IsTurning())
    {
        return;
    }

    NoteAccess();

    m_unreadNs -= std::min<uint64_t> (m_unreadNs, kCellNs);

    if (IsWriteProtected() || GetSide() >= m_sides)
    {
        m_position = (m_position + 1) % GetTurnBits();
        return;
    }

    {
        std::vector<Byte>  & bits = GetTrackBits();



        m_position %= bits.size();
        bits[m_position] = bit;
        m_position       = (m_position + 1) % bits.size();
        m_dirty.insert (m_track * kSides + GetSide());
        m_isWriting = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRegister
//
////////////////////////////////////////////////////////////////////////////////

int Sony35Drive::GetRegister() const
{
    return (m_ca1 ? 8 : 0) | (m_ca0 ? 4 : 0) | (m_sel ? 2 : 0) | (m_ca2 ? 1 : 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunCommand
//
////////////////////////////////////////////////////////////////////////////////

void Sony35Drive::RunCommand (int command)
{
    constexpr int  kLastTrack = Gcr35Track::kTracks - 1;



    switch (command)
    {
        case s_kCmdStepIn:
            m_stepOut = false;
            break;

        case s_kCmdStepOut:
            m_stepOut = true;
            break;

        case s_kCmdStep:
            m_track      = std::clamp (m_track + (m_stepOut ? -1 : 1), 0, kLastTrack);
            m_stepLeftNs = kStepNs;
            Emit (Floppy35Op::Step);
            break;

        case s_kCmdMotorOn:
            if (!m_motorOn)
            {
                m_motorOn    = true;
                m_spinLeftNs = kSpinUpNs;

                if (HasDisk())
                {
                    Emit (Floppy35Op::MotorOn);
                }
            }

            break;

        case s_kCmdMotorOff:
            if (m_motorOn)
            {
                HRESULT  hr = S_OK;



                m_motorOn = false;

                if (HasDisk())
                {
                    Emit (Floppy35Op::MotorOff);
                }

                hr = Flush();
                IGNORE_RETURN_VALUE (hr, S_OK);
            }

            break;

        case s_kCmdEject:
            if (HasDisk())
            {
                m_ejectLeftNs = kEjectNs;
            }

            break;

        case s_kCmdClearSwitch:
            m_diskSwitched = false;
            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTrackBits
//
//  The current track and side's bit stream, read from the disk the first
//  time.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> & Sony35Drive::GetTrackBits()
{
    int                  key   = m_track * kSides + GetSide();
    auto                 found = m_tracks.find (key);
    std::vector<Byte>  & bits  = m_tracks[key];



    if (found == m_tracks.end())
    {
        m_disk->ReadTrack (m_track, GetSide(), bits);
    }

    return bits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Emit
//
////////////////////////////////////////////////////////////////////////////////

void Sony35Drive::Emit (Floppy35Op op, Byte sector)
{
    Floppy35Event  event;



    if (!m_sinks.IsAny())
    {
        return;
    }

    event.drive = (Byte) m_driveIndex;
    event.op    = op;
    event.track = (Byte) m_track;
    event.side   = (Byte) GetSide();
    event.sector = sector;

    m_sinks.ForEach ([&event] (IFloppy35EventSink & sink) { sink.OnFloppy35Event (event); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35Drive::SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::SaveState (StateWriter & writer) const
{
    HRESULT  hr = S_OK;



    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteUInt64 (writer.IsKeyframe() ? m_mediaId : kNoMediaId);
    writer.WriteBool   (m_ca0);
    writer.WriteBool   (m_ca1);
    writer.WriteBool   (m_ca2);
    writer.WriteBool   (m_lstrb);
    writer.WriteBool   (m_sel);
    writer.WriteBool   (m_stepOut);
    writer.WriteBool   (m_motorOn);
    writer.WriteBool   (m_enabled);
    writer.WriteBool   (m_diskSwitched);
    writer.WriteUInt32 (static_cast<uint32_t> (m_track));
    writer.WriteUInt32 (static_cast<uint32_t> (m_sides));
    writer.WriteUInt64 (m_stepLeftNs);
    writer.WriteUInt64 (m_spinLeftNs);
    writer.WriteUInt64 (m_ejectLeftNs);
    writer.WriteUInt64 (m_offLeftNs);
    writer.WriteUInt64 (static_cast<uint64_t> (m_position));
    writer.WriteUInt64 (m_unreadNs);
    writer.WriteUInt32 (m_markShift);
    writer.WriteByte   (m_markByte);
    writer.WriteUInt32 (static_cast<uint32_t> (m_markLeft));
    writer.WriteByte   (static_cast<Byte> (m_markOp));
    writer.WriteBool   (m_isWriting);

    writer.WriteUInt32 (static_cast<uint32_t> (m_dirty.size()));

    for (int key : m_dirty)
    {
        const std::vector<Byte>  & bits = m_tracks.at (key);

        writer.WriteUInt32 (static_cast<uint32_t> (key));
        writer.WriteUInt32 (static_cast<uint32_t> (bits.size()));
        writer.WriteBytes  (bits.data(), bits.size());
    }

    //  With no disk, the state of an empty block image.
    writer.WriteBool (IsWoz());

    if (m_disk != nullptr)
    {
        hr = m_disk->SaveState (writer);
        CHR (hr);
    }
    else
    {
        BlockDeviceMedia::SaveEmptyState (writer);
    }

    hr = writer.EndSection();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TurnUnread
//
//  The disk turns while no cell is read or written, as when the controller
//  is reading another drive or a UniDisk's IWM is on the bus. Advance runs
//  before the controller reads a span's cells, so the time left from the
//  span before is the time the disk turned unread. Less than a cell is kept
//  for the next span.
//
////////////////////////////////////////////////////////////////////////////////

void Sony35Drive::TurnUnread()
{
    uint64_t  cells = m_unreadNs / kCellNs;



    if (cells == 0 || !IsTurning())
    {
        return;
    }

    m_position  = (size_t) ((m_position + cells) % GetTurnBits());
    m_unreadNs -= cells * kCellNs;
    m_isWriting = false;
    m_markShift = 0;
    m_markLeft  = 0;

    if (m_hasFlushedTracks)
    {
        DropFlushedTracks();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35Drive::LoadState
//
//  The tracks not written since the disk last flushed are encoded again
//  from the disk when the head is over them. A state saved before the
//  section has no time unread and no partial mark, one before version 2 has
//  no number for the disk, and one before version 3 doesn't indicate a write
//  in progress.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::LoadState (StateReader & reader)
{
    constexpr uint32_t  kMostTrackBits = 0x40000;
    HRESULT             hr             = S_OK;
    uint32_t            track          = 0;
    uint32_t            sides          = 0;
    uint64_t            position       = 0;
    uint32_t            dirtyCount     = 0;
    uint32_t            key            = 0;
    uint32_t            bitCount       = 0;
    bool                hasWoz         = false;
    bool                isSameKind     = false;
    bool                hasSection     = false;
    bool                isMarkOk       = false;
    uint16_t            version        = 0;
    uint32_t            tag            = 0;
    uint64_t            unreadNs       = 0;
    uint32_t            markShift      = 0;
    Byte                markByte       = 0;
    uint32_t            markLeft       = 0;
    Byte                markOp         = static_cast<Byte> (Floppy35Op::AddressMark);
    std::vector<Byte>   bits;
    BlockDeviceMedia    empty;
    uint64_t            mediaId        = kNoMediaId;
    bool                isSameSides    = false;
    bool                isWriting      = false;



    hr = reader.PeekSectionTag (tag);
    CHR (hr);

    hasSection = (tag == kStateTag);

    if (hasSection)
    {
        hr = reader.BeginSection (kStateTag, kStateVersion, version);
        CHR (hr);
    }

    if (version >= 2)
    {
        reader.ReadUInt64 (mediaId);

        hr = SeatDisk (mediaId);
        CHR (hr);
    }

    reader.ReadBool   (m_ca0);
    reader.ReadBool   (m_ca1);
    reader.ReadBool   (m_ca2);
    reader.ReadBool   (m_lstrb);
    reader.ReadBool   (m_sel);
    reader.ReadBool   (m_stepOut);
    reader.ReadBool   (m_motorOn);
    reader.ReadBool   (m_enabled);
    reader.ReadBool   (m_diskSwitched);
    reader.ReadUInt32 (track);
    reader.ReadUInt32 (sides);
    reader.ReadUInt64 (m_stepLeftNs);
    reader.ReadUInt64 (m_spinLeftNs);
    reader.ReadUInt64 (m_ejectLeftNs);
    reader.ReadUInt64 (m_offLeftNs);
    reader.ReadUInt64 (position);

    if (hasSection)
    {
        reader.ReadUInt64 (unreadNs);
        reader.ReadUInt32 (markShift);
        reader.ReadByte   (markByte);
        reader.ReadUInt32 (markLeft);
        reader.ReadByte   (markOp);
    }

    if (version >= 3)
    {
        reader.ReadBool (isWriting);
    }

    reader.ReadUInt32 (dirtyCount);

    hr = reader.GetResult();
    CHR (hr);

    isMarkOk = markLeft <= 2 && (markOp == static_cast<Byte> (Floppy35Op::AddressMark) || markOp == static_cast<Byte> (Floppy35Op::DataRead));
    CBREx (isMarkOk, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    m_unreadNs  = unreadNs;
    m_markShift = markShift;
    m_markByte  = markByte;
    m_markLeft  = static_cast<int> (markLeft);
    m_markOp    = static_cast<Floppy35Op> (markOp);
    m_isWriting = isWriting;

    //  An empty drive has the sides of the disk that was last in it.
    isSameSides = HasDisk() ? sides == (uint32_t) m_sides : (sides >= 1 && sides <= (uint32_t) kSides);

    CBREx (track < (uint32_t) Gcr35Track::kTracks && isSameSides, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    m_sides    = static_cast<int> (sides);

    m_track    = static_cast<int> (track);
    m_position = static_cast<size_t> (position);

    m_tracks.clear();
    m_dirty.clear();

    for (uint32_t i = 0; i < dirtyCount; i++)
    {
        reader.ReadUInt32 (key);
        reader.ReadUInt32 (bitCount);
        CBREx (bitCount > 0 && bitCount <= kMostTrackBits && key < (uint32_t) (Gcr35Track::kTracks * kSides), HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        bits.assign (bitCount, 0);
        reader.ReadBytes (bits.data(), bits.size());

        m_tracks[(int) key] = bits;
        m_dirty.insert ((int) key);
    }

    reader.ReadBool (hasWoz);

    isSameKind = hasWoz == IsWoz();
    CBREx (isSameKind, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (m_disk != nullptr)
    {
        hr = m_disk->LoadState (reader);
        CHR (hr);
    }
    else
    {
        hr = empty.LoadState (reader);
        CHR (hr);
    }

    if (hasSection)
    {
        hr = reader.EndSection();
        CHR (hr);
    }

    hr = reader.GetResult();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTurnBits
//
//  A turn's bits on the track under the head: its side's, or side 0's for a
//  side the disk doesn't have.
//
////////////////////////////////////////////////////////////////////////////////

size_t Sony35Drive::GetTurnBits()
{
    return (GetSide() < m_sides) ? GetTrackBits().size() : Gcr35Track::GetTrackBits (m_track);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35Drive::CopyForReplay
//
//  An empty drive's copy has no content, and can have disks in the history.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::CopyForReplay (ReplayBlockMedia & outCopy)
{
    HRESULT  hr = S_OK;



    outCopy = {};

    if (m_disk != nullptr)
    {
        hr = m_disk->CopyForReplay (outCopy);
        CHR (hr);
    }

    outCopy.mediaId = m_mediaId;

    hr = m_history.CopyForReplay (outCopy.retained);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35Drive::MountReplayCopy
//
//  The disk in the drive is ejected first. After a copy with no content,
//  the drive is empty.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::MountReplayCopy (const ReplayBlockMedia & copy)
{
    HRESULT  hr = S_OK;



    m_isReplayCopy = false;

    hr = Eject();
    CHR (hr);

    m_isReplayCopy = true;
    m_mediaId      = copy.mediaId;

    hr = m_history.MountCopies (copy.retained);
    CHR (hr);

    BAIL_OUT_IF (copy.content == nullptr, S_OK);

    hr = Sony35DiskHistory::MakeDisk (copy, m_disk);
    CHR (hr);

    m_sides = m_disk->GetSides();

    m_tracks.clear();
    m_dirty.clear();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchMarks
//
//  The bits passing the head, for an AddressMark event at each address field
//  and a DataRead event at each data field, with the field's sector. The
//  sector is the second byte after D5 AA 96 and the first after D5 AA AD.
//
////////////////////////////////////////////////////////////////////////////////

void Sony35Drive::WatchMarks (Byte bit)
{
    static constexpr uint32_t  kMarkMask    = 0x00FFFFFF;
    static constexpr uint32_t  kAddressMark = 0x00D5AA96;
    static constexpr uint32_t  kDataMark    = 0x00D5AAAD;
    static constexpr Byte      kTopBit      = 0x80;
    static constexpr int       kGcrValues   = 64;



    if (!m_sinks.IsAny())
    {
        return;
    }

    m_markShift = ((m_markShift << 1) | bit) & kMarkMask;

    if (m_markLeft > 0)
    {
        m_markByte = (Byte) ((m_markByte << 1) | bit);

        if ((m_markByte & kTopBit) != 0)
        {
            m_markLeft--;

            if (m_markLeft == 0)
            {
                Byte  sector = 0xFF;

                for (int value = 0; value < kGcrValues; value++)
                {
                    if (Gcr35Track::GetGcr ((Byte) value) == m_markByte)
                    {
                        sector = (Byte) value;
                        break;
                    }
                }

                Emit (m_markOp, sector);
            }

            m_markByte = 0;
        }

        return;
    }

    if (m_markShift == kAddressMark || m_markShift == kDataMark)
    {
        m_markOp   = (m_markShift == kAddressMark) ? Floppy35Op::AddressMark : Floppy35Op::DataRead;
        m_markLeft = (m_markShift == kAddressMark) ? 2 : 1;
        m_markByte = 0;
    }
}
