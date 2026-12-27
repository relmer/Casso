#pragma once

#include "Pch.h"

#include "Devices/BlockDevice/IBlockSource.h"
#include "Devices/BlockDevice/IReplayMedia.h"
#include "Devices/Disk/IDiskImage.h"
#include "Devices/Disk/ImageIdentity.h"
#include "Devices/Disk/ISavedImageDrive.h"
#include "Devices/Disk/SavedImageHistory.h"

class BlockImageFile;
class BlockWriteLog;
class IDiskFileIo;
struct PackedImage;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia
//
//  The image on a hard disk, ProFile or 3.5-inch block device: a ProDOS-order
//  file (.po, .hdv), a 2IMG file in ProDOS order, a DiskCopy 4.2 image, or
//  a WOZ 2 3.5-inch image, read a block at a time. A WOZ image is decoded to
//  blocks when it is attached, and is write protected: its blocks aren't
//  written back as GCR. Writes change blocks in memory, whole blocks at a
//  time, and Flush writes them to the file, so a reset during a guest's write
//  results in either the old block or the new one.
//
//  One path is attached to one drive at a time, across every drive.
//
////////////////////////////////////////////////////////////////////////////////

class StateReader;
class StateWriter;





class BlockDeviceMedia : public IReplayMedia, public ISavedImageDrive
{
public:
    static constexpr size_t  kBlockBytes = 512;

    //  A Sider image's 512-byte blocks: 612 cylinders of 2 or 4 heads, each
    //  track 32 sectors of 256 bytes.
    static constexpr uint32_t  kSider10MbBlocks = 19584;
    static constexpr uint32_t  kSider20MbBlocks = 39168;

    BlockDeviceMedia();
    ~BlockDeviceMedia() override;

    BlockDeviceMedia (const BlockDeviceMedia &)             = delete;
    BlockDeviceMedia & operator= (const BlockDeviceMedia &) = delete;

    //  `hostProtect` has the host file's read-only and permission state,
    //  which the caller probes. A drive that already has media detaches it
    //  first.
    HRESULT  Attach  (IDiskFileIo             & fileIo,
                      const std::string       & path,
                      uint32_t                  maxBlocks,
                      const WriteProtectInfo  & hostProtect,
                      std::wstring            & outError);

    //  Writes pending blocks, then releases the file. Release writes nothing.
    HRESULT  Detach  ();
    void     Release ();

    //  With history on, the media an attach replaces moves to m_retained,
    //  with its blocks in memory and its path reserved, for a state from
    //  before the attach. Retain writes pending blocks and moves the media
    //  there, which empties the drive. The media is on its file
    //  until CommitRetain, called after the attach that replaces it, moves
    //  its blocks to memory; UndoRetain puts it back, file and written
    //  blocks included, after an attach that failed. SeatRetained swaps the
    //  retained media with path into the drive; ReleaseRetained releases all
    //  of them. An image attached again after another one is retained once for
    //  each time, and only the last of those reserves the path.
    //
    //  A keyframe of the media is a version in its write log. NoteKeyframe is
    //  called right after each keyframe is taken, with its KeyframeInfo::id:
    //  the log has every write from the first call on. PruneRetained is
    //  called with the ids of every keyframe left in history, on the active
    //  path and the branches, in ascending order. It releases each retained
    //  media that isn't in any of them, and drops the writes that no keyframe
    //  needs.
    //  StopHistory, called when recording stops, empties every log, and no
    //  write goes to one until the next NoteKeyframe.
    HRESULT  Retain           ();
    HRESULT  CommitRetain     ();
    HRESULT  UndoRetain       ();
    HRESULT  SeatRetained     (const std::string & path);
    void     ReleaseRetained  ();
    void     NoteKeyframe     (uint64_t id);
    void     PruneRetained    (std::span<const uint64_t> ids);
    void     StopHistory      ();
    size_t   GetRetainedCount () const { return m_retained.size(); }

    //  History forked where the machine is: the writes from here on have
    //  other versions than those of the branch left behind.
    void     ForkHistory      ();

    //  Retained media on its file moves to memory, and its path is free for
    //  another drive. Called when the machine goes live before an attach
    //  that a branch has.
    void     ReleaseRetainedFiles ();

    //  The file at `path` is another program's now, and the media in the drive
    //  was read from it: a retained copy with that path goes back to the file
    //  only if the two have the same blocks.
    void     ClearCopiesFileIdentity (const std::string & path);

    //  After an attach, a retained copy with the media's path gets the same,
    //  unless the file is as the copy left it.
    void     ClearCopiesOfChangedFile ();

    bool     HasFormerPaths   () const { return !m_formerPaths.empty(); }

    //  The paths the media had before SaveToFile, from the first.
    const std::vector<std::string>  & GetFormerPaths () const { return m_formerPaths; }
    void                              SetFormerPaths (const std::vector<std::string> & paths) { m_formerPaths = paths; }

    //  The path the media was attached with, which every keyframe it is in has.
    const std::string  & GetFirstPath () const { return HasFormerPaths() ? m_formerPaths.front() : m_path; }

    //  The drive's part of a saved history: the paths and the write log of the
    //  media, with its version now and at each keyframe in `ids`, 0 for one not
    //  of this media, and each retained media that is in one of them. And the
    //  same put back for the media a state file loaded, whose keyframes then
    //  have ids from `firstId` on. The retained media is in memory, and goes
    //  back to its file only as it would have before the save, or never when
    //  `isKeptInMemory` returns true for its path.
    HRESULT  SaveHistory      (std::span<const uint64_t> ids, SavedImageHistory::HardDisk & outSaved);
    HRESULT  RestoreHistory   (uint64_t firstId, const SavedImageHistory::HardDisk & saved, const SavedImageHistory::PathTest & isKeptInMemory);

    //  The bytes of the writes in the logs after their oldest version, of the
    //  media in the drive and the retained media: what dropping the oldest
    //  keyframes frees.
    size_t   GetHistoryBytes  () const;

    //  Media that SeatRetained put in the drive from memory goes back to its
    //  file: the file is written to match the media, and writes go to the
    //  file from then on. When the file doesn't open, the media
    //  stays in memory. A file another program changed since the media was on
    //  it isn't written: without the media's blocks, it fails with
    //  STG_E_NOTCURRENT.
    HRESULT  ReturnToFile    (IDiskFileIo & fileIo);
    bool     IsInMemoryCopy  () const { return m_isInMemoryCopy; }

    //  Whether the media in the drive is in memory since its file changed or
    //  didn't open. That was reported, and the user picks where it goes.
    bool     IsUnsaved       () const { return m_isUnsaved; }

    //  Whether KeepInMemory was called for the media in the drive.
    bool     IsKeptInMemory  () const { return m_isUnsaved && m_reason == ImageMoveReason::TemporaryMachine; }

    bool     IsFlushedToNewFile (ImageFlush flush) const override;

    //  The same for media that MountReplayCopy made, whose path isn't
    //  reserved. When it fails, the path isn't either.
    HRESULT  ReturnCopyToFile (IDiskFileIo & fileIo);

    //  Whether the file at the media's path has the media's blocks as they
    //  are now. The file isn't written.
    HRESULT  CompareWithFile  (IDiskFileIo & fileIo, bool & outIsSame);

    //  The media goes to a new ProDOS-order file at `path`, and writes go to
    //  that file from then on. The file it was on, if any, isn't written. A
    //  state saved with the media's earlier path loads too.
    HRESULT  SaveToFile      (IDiskFileIo & fileIo, const std::string & path, std::wstring & outError) override;

    HRESULT  ReadBlock  (uint32_t block, std::span<Byte> outBytes);
    HRESULT  WriteBlock (uint32_t block, std::span<const Byte> bytes);

    //  Writes the changed blocks to the file. Fails, writing nothing, when
    //  the file changed on the host since it was attached or last flushed.
    HRESULT  Flush   () override;

    void     SetFlushHold  (std::shared_ptr<const bool> isHeld) override { m_isFlushHeld = std::move (isHeld); }
    void     SetCopyFolder (const std::string & folder)         override { m_copyFolder  = folder; }

    bool                       IsAttached        () const { return m_source != nullptr; }

    //  History is at a point before the first image was attached.
    bool                       IsEmptyInHistory  () const { return !IsAttached() && !m_retained.empty(); }

    bool                       IsOnPath          (const IDiskFileIo & fileIo, const std::string & path) const;
    uint32_t                   GetBlockCount     () const { return m_blockCount; }
    bool                       IsWriteProtected  () const { return m_protect.Any(); }
    const WriteProtectInfo   & GetWriteProtect   () const { return m_protect; }
    bool                       HasPendingWrites  () const override;
    bool                       HasFlushFailed    () const override { return m_hasFlushFailed && HasPendingWrites(); }
    uint64_t                   ComputeContentsId () override       { return m_history.version; }
    const std::string        & GetPath           () const { return m_path; }
    ImageIdentity              GetFileIdentity   () const;
    bool                       HasChangedOnHost  () override;
    bool                       IsWhole           () const override { return m_source != nullptr && m_source->IsWhole(); }

    void     SetUserWriteProtected (bool isProtected) { m_protect.userSetting = isProtected; }

    //  The blocks written since the media was attached, as each was written,
    //  for a machine state. A load puts them back, and a block written since
    //  the save gets its content from before the first write. A state saved
    //  with other media doesn't load.
    //
    //  A state for a file also has an identity of every block of the media.
    //  A load checks it against the media in the drive with the state's
    //  blocks put back, and fails when they differ: the image changed
    //  between the save and the load, and writing the state's blocks into it
    //  would mix the two.
    //
    //  A keyframe has the version of the media's write log in place of the
    //  blocks and the identity, so its size is the same however many blocks
    //  were written. It loads while the log has that version.
    void     SaveState (StateWriter & writer) const;
    HRESULT  LoadState (StateReader & reader);

    //  Keyframes of this media have its written blocks, not a version, for a
    //  drive that PruneRetained isn't called for.
    void     SetWholeInKeyframes () { m_isWholeInKeyframes = true; }

    const BlockWriteLog  * GetWriteLog () const { return m_history.log.get(); }

    //  The state an empty media saves, written without making one, since a
    //  keyframe saves it for every drive with no disk and may not allocate.
    static void  SaveEmptyState (StateWriter & writer);

    //  IReplayMedia: the blocks as they were when the media was attached,
    //  made once and shared by every copy after.
    HRESULT  CopyForReplay   (ReplayBlockMedia & outCopy) override;
    HRESULT  MountReplayCopy (const ReplayBlockMedia & copy) override;

    //  ISavedImageDrive
    bool                 HasImage           () const override { return IsAttached(); }
    const std::string  & GetImagePath       () const override { return m_path; }
    bool                 IsInMemory         () const override { return m_isInMemoryCopy; }
    HRESULT              SaveImage          (SavedImage & outImage) override;
    void                 BeginRestore       () override;
    void                 UndoRestore        () override;
    void                 CommitRestore      () override;
    HRESULT              MountSaved         (const SavedImage & saved, std::shared_ptr<const std::vector<Byte>> content) override;
    HRESULT              ReturnSavedToFile  (IDiskFileIo & fileIo, const WriteProtectInfo & hostProtect, bool hasUnflushedWrites) override;
    void                 KeepInMemory       (IDiskFileIo & fileIo) override;
    HRESULT              LeaveNewerFile     (IDiskFileIo & fileIo, const WriteProtectInfo & hostProtect, bool & outIsMoved) override;
    HRESULT              ReturnToBranchFile (IDiskFileIo & fileIo, const std::string & path, const WriteProtectInfo & hostProtect, bool & outIsMoved) override;
    bool                 IsOlderThanFile    () const override { return m_isUnsaved && m_reason == ImageMoveReason::FileNewer; }
    bool                 HasLaterWrites     () const override { return IsOlderThanFile() && m_hasLaterWrites; }
    HRESULT              SaveBesideFile     (IDiskFileIo & fileIo, std::string & outNewPath) override;
    HRESULT              FlushOrSaveBeside  (IDiskFileIo & fileIo, ImageFlush flush, std::string & outNewPath, ImageMoveReason & outReason) override;
    HRESULT              MoveToMemory       (IDiskFileIo & fileIo) override;

    //  For media in memory: ReturnSavedToFile compares the file with the media
    //  and doesn't write it.
    void  ForgetFile () { m_fileIdentity = {}; }

    //  The same, for the file at `path`, which is the media's from then on. A
    //  state saved with the earlier path loads too.
    void  UseFile    (const std::string & path);

    static bool  IsPathAttached (const IDiskFileIo & fileIo, const std::string & path);

    //  Whether a block count is the size of a floppy disk a Casso drive
    //  mounts: 280 blocks (140K), 800 (400K) or 1,600 (800K). A hard disk
    //  doesn't mount a floppy image; any other size it fits, it mounts. 1.44 MB
    //  (2,880 blocks) isn't one: no drive Casso models mounts a 1.44 MB disk,
    //  so such an image mounts on a hard disk until one does.
    static bool  IsFloppyBlockCount (uint32_t blockCount);

private:
    //  The media's write log, and the version of its blocks now, which each
    //  write adds 1 to.
    struct WriteHistory
    {
        std::shared_ptr<const BlockWriteLog>  log;

        //  The same log. Null on a replay copy, whose log doesn't change.
        std::shared_ptr<BlockWriteLog>        writer;

        //  The last copy made of the log, for as long as a replay uses it.
        std::weak_ptr<const BlockWriteLog>    copy;
        uint64_t                              version = 0;

        //  Each keyframe's version, by id. Empty while history is off.
        std::map<uint64_t, uint64_t>          keyframes;
    };

    static std::string  NormalizePath (const std::string & path);
    static std::string  GetClaimKey   (const IDiskFileIo & fileIo, const std::string & path);
    static bool         ChangeClaim   (const std::string & key, bool isClaim);
    static bool         IsNibbleImage (const std::string & path);
    static bool         IsPathOf      (const std::string & path, const std::string & current, const std::vector<std::string> & former);

    //  The identity of the media's blocks as attached with `written` in
    //  place of the blocks it lists. Never 0.
    HRESULT  GetIdentity (const IBlockSource::WrittenBlocks & written, uint64_t & outIdentity) const;

    static std::atomic<uint64_t> &  GetVersionRanges ();
    static uint64_t                 MakeFirstVersion ();
    static WriteHistory             MakeHistory      ();

    //  A copy of the log for a replay on a second machine: the last one made,
    //  when the log hasn't changed since.
    static std::shared_ptr<const BlockWriteLog>  CopyLog (WriteHistory & history);

    static void          RestartHistory   (WriteHistory & history, const IBlockSource::WrittenBlocks & written);
    static void          PruneHistory     (WriteHistory & history, std::span<const uint64_t> ids);

    //  A write log for a saved history, with its version at each keyframe in
    //  `ids`, and the log and keyframes of one put back.
    static HRESULT       ExportHistory    (const WriteHistory & history, IBlockSource & source, const IBlockSource::WrittenBlocks & written, std::span<const uint64_t> ids, SavedImageHistory::WriteLog & outSaved);
    static HRESULT       ImportLog        (const WriteHistory & history, uint32_t blockCount, const SavedImageHistory::WriteLog & saved, BlockWriteLog & outLog);
    static void          UseLog           (WriteHistory & history, BlockWriteLog && log, uint64_t firstId, const SavedImageHistory::WriteLog & saved);

    //  FindLog's index for the media in the drive.
    static constexpr size_t   kInDrive = SIZE_MAX;

    //  The write log with `version` of media with `path`, in the drive or
    //  retained, and its index in m_retained. An image attached again after
    //  another one has a log for each time, and so does one on two branches.
    //  With the version in no log, the log is that of the first media with the
    //  path, and null with no media.
    const BlockWriteLog *  FindLog (const std::string & path, uint64_t version, size_t & outIndex) const;

    //  Swaps the retained media at `index` into the drive.
    void     SeatRetainedAt (size_t index);

    //  Reserves a path for the media in the drive. Fails when another drive
    //  has it. Retained media with the path has it no longer, only when it is in
    //  memory with `isInMemoryOnly`.
    bool     ReservePath    (const std::string & key, bool isInMemoryOnly);

    //  The number of the media's file: that of the retained media the file was
    //  on, when only Casso has written to it since, or a new one.
    uint64_t  GetFileSeries (const std::string & key, const ImageIdentity & identity) const;

    //  Whether the file at the media's path is as Casso last left it.
    bool     IsFileCurrent  (const ImageIdentity & identity) const;

    //  The file at `path` is as this media left it: its copies in memory get
    //  the file's identity.
    void     SetCopiesFileIdentity (const std::string & path, const ImageIdentity & identity);

    //  The file the media is on is `file` from now on, written to match the
    //  media.
    HRESULT  MoveToFile (std::unique_ptr<BlockImageFile> file);

    //  What PutOnFile does with a file's contents: take them as the media's
    //  without reading them, write the media's blocks that differ, or fail
    //  with STG_E_NOTCURRENT, writing nothing, when any block differs.
    enum class FileContents
    {
        Trust,
        Write,
        Compare,
    };

    //  Puts media in memory on `file`, the one at the media's path.
    HRESULT  PutOnFile (IDiskFileIo & fileIo, std::unique_ptr<BlockImageFile> file, FileContents contents);

    //  Reads every block of the file, so the media has the blocks from before
    //  another program's change to it.
    void     ReadWhole ();

    //  Whether the media is in memory with contents that `flush` saves to a
    //  new file.

    //  Trades media with another drive's.
    void     Swap      (BlockDeviceMedia & other);

    //  The blocks of a WOZ 2 3.5-inch image in `bytes`.
    HRESULT  DecodeWoz (const std::vector<Byte> & bytes, std::vector<Byte> & outBlocks, std::wstring & outError);

    //  The file or the blocks in memory; null with no media.
    std::unique_ptr<IBlockSource>     m_source;
    std::string                       m_path;
    std::string                       m_pathKey;

    //  The same for each media that was on one file with no change to it by
    //  another program between them.
    uint64_t                          m_fileSeries = 0;
    uint32_t                          m_blockCount = 0;
    WriteProtectInfo                  m_protect;

    //  Each block written since the media was attached, as it is now.
    IBlockSource::WrittenBlocks       m_written;

    //  Set in a saved block count when an identity follows the blocks.
    static constexpr uint32_t         kHasIdentity     = 0x80000000;

    //  A saved block count of exactly this is a keyframe's: a version of the
    //  write log follows, with no blocks.
    static constexpr uint32_t         kIsVersion       = 0x40000000;

    //  The identity SaveState last wrote, and the count of changes to the
    //  blocks it was made at, so a save with no write since is not hashed
    //  again.
    uint64_t                          m_changes        = 0;
    mutable uint64_t                  m_identity       = 0;
    mutable uint64_t                  m_identityAt     = UINT64_MAX;

    //  The low bits of a version that count writes; those above are a range
    //  one stretch of a log has.
    static constexpr int              kWriteBits       = 40;

    //  The media that attaches replaced, moved here by Retain. The path key
    //  is empty when the path isn't reserved.
    struct RetainedMedia
    {
        std::unique_ptr<IBlockSource>       source;
        std::string                         path;
        std::string                         pathKey;
        uint64_t                            fileSeries   = 0;
        uint32_t                            blockCount   = 0;
        WriteProtectInfo                    protect;
        std::vector<std::string>            formerPaths;
        bool                                isInMemory   = false;
        bool                                isUnsaved    = false;
        bool                                hasNewWrites = false;
        bool                                hasLater     = false;
        bool                                isEarlier    = false;
        ImageMoveReason                     reason       = ImageMoveReason::FileChanged;
        IBlockSource::WrittenBlocks         written;   // until CommitRetain, for UndoRetain
        WriteHistory                        history;
        ImageIdentity                       fileIdentity;
        std::shared_ptr<const PackedImage>  packed;
    };

    bool  IsFlushHeld () const { return m_isFlushHeld != nullptr && *m_isFlushHeld; }

    std::vector<RetainedMedia>        m_retained;

    static HRESULT  SaveRetained    (RetainedMedia & kept, std::span<const uint64_t> ids, SavedImageHistory::RetainedDisk & outSaved);
    static HRESULT  RestoreRetained (uint64_t firstId, const SavedImageHistory::RetainedDisk & saved, RetainedMedia & outKept);

    //  Releases the retained media in none of the keyframes with `ids`.
    void            ReleaseUnused   (std::span<const uint64_t> ids);

    //  Drops the packed blocks of media whose file another program changed: a
    //  block not read before then comes from the changed file.
    static void     DropStalePacked (RetainedMedia & kept);

    //  Moves the media in the drive to m_retained, and nothing is flushed.
    void         MoveToRetained  ();

    //  Replaces retained media's file with its blocks in memory and releases
    //  the file. Nothing is flushed. False when the blocks can't be read.
    static bool  TryMoveToMemory (RetainedMedia & kept);

    //  The paths the media in the drive had before SaveToFile.
    std::vector<std::string>          m_formerPaths;

    //  The media in the drive is a retained copy in memory, not its file.
    bool                              m_isInMemoryCopy = false;

    //  The media is in memory since its file changed or didn't open, so its
    //  contents can be in no file, and whether the guest wrote to it since it
    //  was on a file.
    bool                              m_isUnsaved      = false;
    bool                              m_hasNewWrites   = false;

    //  While IsOlderThanFile, whether the guest wrote to the media since it
    //  was moved to memory or since the last attempt to save it to a new file.
    bool                              m_hasLaterWrites = false;

    //  A keyframe loaded the media's blocks, and the machine hasn't been live
    //  since. Its file can have newer ones.
    bool                              m_isEarlier      = false;

    //  While m_isUnsaved, why the media is in memory.
    ImageMoveReason                   m_reason         = ImageMoveReason::FileChanged;

    bool                              m_hasFlushFailed = false;
    std::shared_ptr<const bool>       m_isFlushHeld;
    std::string                       m_copyFolder;

    WriteHistory                      m_history;
    bool                              m_isWholeInKeyframes = false;

    //  The file's size and time when media now in memory was last on it.
    ImageIdentity                       m_fileIdentity;

    //  The blocks as attached, packed by the last save or by the state the
    //  media came from.
    std::shared_ptr<const PackedImage>  m_packed;

    //  The media BeginRestore took out of the drive.
    std::unique_ptr<BlockDeviceMedia>   m_setAside;
};
