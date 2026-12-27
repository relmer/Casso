#pragma once

#include "Pch.h"

class StateReader;
class StateWriter;

#include "Core/IMachineState.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/BlockDevice/IReplayMedia.h"
#include "Devices/Disk/ISavedImageDrive.h"
#include "Devices/Floppy35/IDiskDriveBus.h"
#include "Devices/Floppy35/HostFileVersions.h"
#include "Devices/Floppy35/IFloppy35EventSink.h"
#include "Devices/Floppy35/ISony35Disk.h"
#include "Devices/Floppy35/Sony35DiskHistory.h"

class IDiskFileIo;





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35Drive
//
//  The Sony 800K mechanism in Apple's 3.5-inch drives, from its controller's
//  it. The controller selects one of sixteen registers with CA1, CA0, SEL and
//  CA2 (bit 3 down to bit 0) and reads it on the sense line, 0 meaning yes:
//
//      $0 step direction (0 in)   $1, $3 head 0, head 1    $2 disk in place
//      $4 stepping                $6 write protected       $8 motor on
//      $9 single-sided            $A at track 0            $B ready
//      $D drive installed         $E tachometer            $F HD disk
//
//  A command is the register index strobed by LSTRB, CA2 its value: $0 and
//  $1 step direction in and out, $4 step, $8 and $9 motor on and off, $D
//  eject. SEL is also the head. The motor-on command is latched, and
//  register $8 reads the latch; the spindle turns only while a disk is in.
//  A disabled drive doesn't take commands. A second after the drive is
//  disabled the motor stops and the latch clears, unless it is enabled
//  again first. A drive is enabled until its controller sets it.
//
//  The disk is a block image of 800K or 400K, its tracks built as GCR bit
//  streams the first time the head is on them; a track written to is decoded
//  back to its blocks on Flush, which turning the motor off calls. A WOZ 2
//  3.5-inch image's tracks are its bit streams, TMAP entry track * 2 + side,
//  and Flush writes the changed tracks back into the WOZ file. The drive
//  moves one bit cell, 2 microseconds, a call to ReadCell or WriteCell while
//  the motor runs.
//
//  With history on, a disk taken out of the drive, by an eject, another
//  disk's insert or the guest's eject command, is in m_history as a copy in
//  memory. A keyframe has the drive's number for its disk, a new one for each
//  insert, so a load puts the disk from then in the drive, or empties it.
//
////////////////////////////////////////////////////////////////////////////////

class Sony35Drive : public IFloppy35EventSource, public IDiskDriveBus, public IReplayMedia, public ISavedImageDrive
{
public:
    static constexpr int       kSides  = 2;
    static constexpr uint32_t  kCellNs = 2000;

    explicit Sony35Drive (int driveIndex) : m_driveIndex (driveIndex) {}
    ~Sony35Drive() override;

    // IFloppy35EventSource
    void  SetFloppy35EventSink (IFloppy35EventSink * sink, ObserverSlot slot = ObserverSlot::Panel) override { m_sinks.Set (slot, sink); }

    HRESULT  Insert (IDiskFileIo & fileIo, const std::string & path, const WriteProtectInfo & hostProtect, std::wstring & outError);

    //  A disk whose contents are in no file is saved to a new one first, and
    //  the move listener is called. A disk that can't be saved stays in the
    //  drive.
    HRESULT  Eject  ();

    //  When another program changed the disk's file, the file isn't written.
    //  The disk is saved to a new file beside it, and the move listener is
    //  called.
    HRESULT  Flush  () override;

    void     SetFlushHold  (std::shared_ptr<const bool> isHeld) override { m_isFlushHeld = std::move (isHeld); }
    void     SetCopyFolder (const std::string & folder)         override { m_copyFolder  = folder; }

    //  Called with the disk's path, its new file, why it was moved, and
    //  whether the disk stays in the drive.
    using MoveListener = std::function<void (const std::string & path, const std::string & newPath, ImageMoveReason reason, bool isInDrive)>;

    void     SetMoveListener (MoveListener listener) { m_onMove = std::move (listener); }

    //  Called when the guest ejects the disk and it stays in the drive, since
    //  its changes couldn't be saved.
    void     SetEjectFailureListener (std::function<void ()> listener) { m_onEjectFailed = std::move (listener); }

    //  Puts the file at `path` in the drive in place of the disk there. When
    //  it doesn't go in, the drive has the disk from before.
    HRESULT  ReplaceDisk (IDiskFileIo & fileIo, const std::string & path, const WriteProtectInfo & hostProtect, std::wstring & outError);

    //  The machine's history position, or nullopt while history is off.
    using PositionSource = std::function<std::optional<uint64_t> ()>;

    void     SetPositionSource (PositionSource source) { m_getPosition = std::move (source); }

    //  The versions of the files, shared by the machine's drives.
    void     SetFileVersions   (std::shared_ptr<HostFileVersions> versions) { m_fileVersions = std::move (versions); }

    //  When the machine goes live in the past, each drive releases the files
    //  of the disks in its history, and then a disk in memory in the drive
    //  goes back to its file. When its file doesn't open, the disk is in
    //  memory. When another program changed the file after the disk left it,
    //  the file isn't written: the disk is saved to a new file beside it, at
    //  `outNewPath`, which is empty otherwise.
    void     ReleaseReplacedFiles ();
    HRESULT  ReturnToFile         (IDiskFileIo & fileIo, std::string & outNewPath);

    //  NoteKeyframe is called after each keyframe is taken, with its
    //  KeyframeInfo::id, and PruneHistory with the ids of every keyframe left
    //  in history, in ascending order: a disk that left the drive is released
    //  once it is in none of them.
    void     NoteKeyframe         (uint64_t id);
    void     PruneHistory         (std::span<const uint64_t> ids);
    size_t   GetHistoryBytes      () const { return m_history.GetBytes(); }
    size_t   GetHistoryCount      () const { return m_history.GetCount(); }

    //  The drive's part of a saved history: the number and paths of its disk,
    //  the number of the disk in it at each keyframe in `ids`, and each disk
    //  that left the drive and is in one of them. And the same put back after
    //  a state file is loaded, whose keyframes then have ids from `firstId`
    //  on. A disk whose path `isKeptInMemory` returns true for never goes back
    //  to its file.
    HRESULT  SaveHistory          (std::span<const uint64_t> ids, SavedImageHistory::Floppy35 & outSaved);
    HRESULT  RestoreHistory       (uint64_t firstId, const SavedImageHistory::Floppy35 & saved, const SavedImageHistory::PathTest & isKeptInMemory);

    bool  HasDisk          () const { return m_disk != nullptr; }
    bool  IsWriteProtected () const { return m_disk != nullptr && m_disk->IsWriteProtected(); }
    bool  IsWoz            () const { return m_disk != nullptr && m_disk->IsWoz(); }

    DiskImage *  GetWozImage () { return (m_disk != nullptr) ? m_disk->GetWozImage() : nullptr; }

    const std::string &  GetImagePath () const override;
    int                  GetSides     () const { return m_sides; }

    // IDiskDriveBus: the phases are CA0, CA1, CA2 and LSTRB; time passing,
    // in nanoseconds, runs stepping, spin-up and eject; a cell is the bit
    // under the head, read or written.
    void      SetPhases (bool ca0, bool ca1, bool ca2, bool lstrb) override;
    bool      GetSense  () const override;
    Byte      ReadCell  (uint64_t cellEndNs) override;
    void      WriteCell (Byte bit, uint64_t cellEndNs) override;
    void      Advance   (uint64_t elapsedNs) override;
    uint32_t  GetCellNs () const override { return kCellNs; }

    //  A cell reads 0, with the disk left where it is, while the motor is off
    //  or the drive is empty. On a side the disk doesn't have, a cell reads 0
    //  and the disk turns.
    uint64_t  GetQuietUntil () const override { return !IsTurning() ? kQuietForever : 0; }
    void      SetEnabled    (bool isEnabled) override;

    void      SetSel    (bool sel);

    bool  IsMotorOn  () const { return m_motorOn && HasDisk(); }

    //  Whether the last cell under the head was written.
    bool  IsWriting  () const { return m_isWriting && IsTurning(); }

    //  Whether the drive was accessed since the last call, with the disk
    //  turning and the drive not set to load at real speed: a cell read or
    //  written, a command, a change of the phase lines or a status read.
    //  Clears the flag.
    bool  ConsumeActivity     ();
    void  SetRealSpeed        (bool isOn) { m_isRealSpeed.store (isOn); }
    bool  IsRealSpeed         () const    { return m_isRealSpeed.load(); }

    //  Nothing changes with time alone: the motor is off and no step or
    //  eject is under way.
    bool  IsIdle     () const { return !IsMotorOn() && m_stepLeftNs == 0 && m_ejectLeftNs == 0; }
    int   GetTrack   () const { return m_track; }
    int   GetSide    () const { return m_sel ? 1 : 0; }

    //  The mechanism, the tracks written since the disk last flushed, and
    //  the disk, in a section of the owner's state section. A
    //  state saved with another disk in the drive, or with none, doesn't
    //  load, unless it is a keyframe and the history has its disk.
    HRESULT  SaveState (StateWriter & writer) const;
    HRESULT  LoadState (StateReader & reader);

    //  IReplayMedia: a WOZ image's file as last read or written, or the
    //  block media's copy, and the disks in the history.
    HRESULT  CopyForReplay   (ReplayBlockMedia & outCopy) override;
    HRESULT  MountReplayCopy (const ReplayBlockMedia & copy) override;

    //  ISavedImageDrive
    bool      HasImage           () const override { return HasDisk(); }
    bool      IsInMemory         () const override { return HasDisk() && m_disk->IsInMemory(); }
    HRESULT   SaveImage          (SavedImage & outImage) override;
    void      BeginRestore       () override;
    void      UndoRestore        () override;
    void      CommitRestore      () override;
    HRESULT   MountSaved         (const SavedImage & saved, std::shared_ptr<const std::vector<Byte>> content) override;
    HRESULT   ReturnSavedToFile  (IDiskFileIo & fileIo, const WriteProtectInfo & hostProtect, bool hasUnflushedWrites) override;
    void      KeepInMemory       (IDiskFileIo & fileIo) override;
    HRESULT   LeaveNewerFile     (IDiskFileIo & fileIo, const WriteProtectInfo & hostProtect, bool & outIsMoved) override;
    HRESULT   ReturnToBranchFile (IDiskFileIo & fileIo, const std::string & path, const WriteProtectInfo & hostProtect, bool & outIsMoved) override;
    bool      IsOlderThanFile    () const override { return HasDisk() && m_disk->IsInMemory() && m_mediaId == m_unsavedId && m_reason == ImageMoveReason::FileNewer; }
    bool      HasLaterWrites     () const override { return IsOlderThanFile() && m_hasLater && m_dirty.empty(); }
    HRESULT   SaveBesideFile     (IDiskFileIo & fileIo, std::string & outNewPath) override;
    HRESULT   SaveToFile         (IDiskFileIo & fileIo, const std::string & path, std::wstring & outError) override;
    bool      HasChangedOnHost   () override       { return HasDisk() && !m_disk->IsInMemory() && m_disk->HasChangedOnHost(); }
    bool      IsWhole            () const override { return true; }
    bool      HasPendingWrites   () const override { return HasDisk() && !m_disk->IsInMemory() && (!m_dirty.empty() || m_disk->HasPendingWrites()); }
    bool      HasFlushFailed     () const override { return m_hasFailed && HasPendingWrites(); }
    uint64_t  ComputeContentsId  () override;
    HRESULT   FlushOrSaveBeside  (IDiskFileIo & fileIo, ImageFlush flush, std::string & outNewPath, ImageMoveReason & outReason) override;
    HRESULT   MoveToMemory       (IDiskFileIo & fileIo) override;

    bool     IsFlushedToNewFile (ImageFlush flush) const override;

private:
    static constexpr uint64_t  kStepNs     = 12'000'000;
    static constexpr uint64_t  kSpinUpNs   = 50'000'000;
    static constexpr uint64_t  kEjectNs    = 100'000'000;
    static constexpr uint64_t  kMotorOffNs = 1'000'000'000;

    //  A state saved before the section began with the four control lines,
    //  each 0 or 1, so its first four bytes never match the tag.
    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('S', 'O', 'N', 'Y');
    static constexpr uint16_t  kStateVersion = 3;

    //  The number of an empty drive. A state that isn't a keyframe has
    //  kNoMediaId in place of a number.
    static constexpr uint64_t  kNoMediaId    = 0;
    static constexpr uint64_t  kEmptyMediaId = 1;

    int                  GetRegister  () const;
    void                 RunCommand   (int command);
    std::vector<Byte>  & GetTrackBits ();
    void                 Emit         (Floppy35Op op, Byte sector = 0);
    void                 WatchMarks   (Byte bit);
    void                 TurnUnread   ();
    size_t               GetTurnBits  ();
    bool                 IsTurning    () const { return m_motorOn && HasDisk(); }   // whichever side is selected
    void                 NoteAccess   () const;

    //  Puts the tracks written since the last flush on the disk, and writes
    //  the disk to its file.
    HRESULT              PutTracks    (bool isHeld);
    bool                 IsFlushHeld  () const { return m_isFlushHeld != nullptr && *m_isFlushHeld; }

    //  Removes the tracks the disk has from m_tracks, so they are read from it.
    void  DropFlushedTracks();

    //  Takes the disk out of the drive after FlushOrSaveBeside.
    HRESULT              RemoveDisk   ();

    //  Whether the disk is in memory with contents that `flush` saves to a new
    //  file.
    void                 SetUnsaved         (bool hasNewWrites, ImageMoveReason reason);
    void                 ClearUnsaved       ();

    //  A disk in the history was released from its file.
    void                 CloseFileVersion   (const std::string & path, bool hasChanged);

    std::optional<uint64_t>  GetHistoryPosition () const;
    HRESULT                  SeatDisk           (uint64_t mediaId);

    //  The disk BeginRestore took out of the drive, with the tracks read and
    //  written since its last flush.
    struct SetAsideDisk
    {
        std::unique_ptr<ISony35Disk>      disk;
        int                               sides       = kSides;
        std::map<int, std::vector<Byte>>  tracks;
        std::set<int>                     dirty;
        uint64_t                          mediaId     = kEmptyMediaId;
        std::vector<uint64_t>             keyframes;
        IDiskFileIo                     * fileIo      = nullptr;
        uint64_t                          fileVersion = 0;
    };

    int                                         m_driveIndex = 0;
    std::unique_ptr<ISony35Disk>                m_disk;
    ObserverSlots<IFloppy35EventSink> m_sinks;
    int                                         m_sides      = kSides;
    bool                                        m_ca0        = false;
    bool                                        m_ca1        = false;
    bool                                        m_ca2        = false;
    bool                                        m_lstrb      = false;
    bool                                        m_sel        = false;
    bool                                        m_stepOut    = false;
    bool                                        m_motorOn    = false;
    bool                                        m_enabled    = true;
    bool                                        m_diskSwitched = true;
    std::atomic<bool>                           m_isRealSpeed  { false };
    mutable bool                                m_hasActivity  = false;   // set by GetSense, a status read
    int                                         m_track      = 0;
    uint64_t                                    m_stepLeftNs = 0;
    uint64_t                                    m_spinLeftNs = 0;
    uint64_t                                    m_ejectLeftNs = 0;
    uint64_t                                    m_offLeftNs   = 0;
    size_t                                      m_position   = 0;
    uint64_t                                    m_unreadNs   = 0;     // time the disk turned with no cell read or written
    bool                                        m_isWriting  = false;
    uint32_t                                    m_markShift  = 0;
    Byte                                        m_markByte   = 0;
    int                                         m_markLeft   = 0;     // bytes after a mark, to its sector byte
    Floppy35Op                                  m_markOp     = Floppy35Op::AddressMark;
    std::map<int, std::vector<Byte>>            m_tracks;
    std::set<int>                               m_dirty;
    bool                                        m_hasFlushedTracks = false;   // m_tracks has tracks as the guest wrote them, and the disk has them too
    PositionSource                              m_getPosition;
    std::shared_ptr<const bool>                 m_isFlushHeld;
    std::string                                 m_copyFolder;
    Sony35DiskHistory                           m_history;
    bool                                        m_hasFailed    = false;    // the last flush, with the file the same
    bool                                        m_isReplayCopy = false;    // the drive of a replay on a second machine
    uint64_t                                    m_mediaId      = kEmptyMediaId;
    uint64_t                                    m_nextMediaId  = kEmptyMediaId + 1;
    std::vector<uint64_t>                       m_keyframes;               // the ids of the keyframes the disk in the drive is in, in ascending order
    uint64_t                                    m_offFileId    = kNoMediaId;   // the disk in memory whose file changed or didn't open
    std::map<uint64_t, bool>                    m_keptIds;                     // the disks a temporary machine has only in memory, and whether the guest wrote to each
    uint64_t                                    m_unsavedId    = kNoMediaId;   // the disk in memory whose contents can be in no file
    bool                                        m_hasNewWrites = false;        // whether the guest wrote to that disk since it was on a file
    bool                                        m_hasLater     = false;        // while IsOlderThanFile, whether the guest wrote to the disk since it became older or since the last attempt to save it
    ImageMoveReason                             m_reason       = ImageMoveReason::FileChanged;   // why that disk is in memory
    std::shared_ptr<HostFileVersions>           m_fileVersions = std::make_shared<HostFileVersions>();
    IDiskFileIo                               * m_fileIo       = nullptr;  // of the last disk on a file
    uint64_t                                    m_fileVersion  = 0;
    MoveListener                                m_onMove;
    std::function<void ()>                      m_onEjectFailed;
    std::unique_ptr<SetAsideDisk>               m_setAside;
};
