#pragma once

#include "Pch.h"

#include "Devices/Disk/IDiskImage.h"

class IDiskFileIo;
struct SavedImage;





////////////////////////////////////////////////////////////////////////////////
//
//  ImageFlush
//
//  Which disks in memory FlushOrSaveBeside saves to a new file. A disk in
//  memory whose contents are in no file is lost when it is ejected or replaced. A
//  copy from the machine's history isn't one of these, and is never saved.
//
//  File doesn't include a disk in memory. Writes includes one that the guest
//  wrote to since it was last on a file. Whole includes every one, but for a
//  disk that KeepInMemory was called for and that the guest hasn't written to,
//  since the state file has its contents.
//
//  InPlace never writes a new file, and fails for a disk that would need one.
//
////////////////////////////////////////////////////////////////////////////////

enum class ImageFlush
{
    File,
    Writes,
    Whole,
    InPlace,
};





////////////////////////////////////////////////////////////////////////////////
//
//  ImageMoveReason
//
//  Why a disk went from its file to a new one or to memory. FileChanged is a
//  file that another program changed or removed. FileNotOpened is one that
//  didn't open. NotWritten is one that hadn't changed and couldn't be written.
//  TemporaryMachine is one that a state loaded on a temporary machine doesn't
//  open. FileNewer is one with writes from later in the machine's history than
//  the disk, when the history can't be replayed up to them.
//
////////////////////////////////////////////////////////////////////////////////

enum class ImageMoveReason
{
    FileChanged,
    FileNotOpened,
    NotWritten,
    TemporaryMachine,
    FileNewer,
};





////////////////////////////////////////////////////////////////////////////////
//
//  ISavedImageDrive
//
//  A hard disk or 3.5-inch drive whose whole image is saved in a machine
//  state. A load goes in this order: BeginRestore, MountSaved when the state
//  has an image for the drive, the machine's state loaded over it, then
//  CommitRestore or, after a failure, UndoRestore. No file is read or written
//  up to there. ReturnSavedToFile then puts the disk back on its file.
//
////////////////////////////////////////////////////////////////////////////////

class ISavedImageDrive
{
public:
    virtual ~ISavedImageDrive() = default;

    virtual bool                 HasImage     () const = 0;
    virtual const std::string  & GetImagePath () const = 0;

    //  The disk is in memory, and its writes don't go to a file.
    virtual bool                 IsInMemory   () const = 0;

    //  Whether another program changed or removed the disk's file since the
    //  disk was last on it. False for a disk in memory.
    virtual bool     HasChangedOnHost () = 0;
    virtual bool     HasPendingWrites () const = 0;

    //  Whether the last flush couldn't write the disk's pending writes to a
    //  file that hadn't changed.
    virtual bool     HasFlushFailed   () const = 0;

    //  Whether the disk is one in memory that FlushOrSaveBeside saves to a new
    //  file for `flush`.
    virtual bool     IsFlushedToNewFile (ImageFlush flush) const = 0;

    //  A number that differs after a write to the disk, and is the same when
    //  the machine's history has gone back to these contents. The disk's file
    //  isn't written.
    virtual uint64_t ComputeContentsId () = 0;

    //  Whether the drive had all of the disk in memory before the file
    //  changed. When it didn't, the rest is read from the changed file.
    virtual bool     IsWhole          () const = 0;

    //  While `*isHeld` is true, the machine is behind live and the disk can be
    //  older than its file, so no flush writes the file or a new one. The
    //  changes are pending until a flush after it.
    virtual void     SetFlushHold  (std::shared_ptr<const bool> isHeld) = 0;

    //  Where SaveBesideFile saves a disk when the folder its file is in can't be
    //  written. An empty folder turns this off.
    virtual void     SetCopyFolder (const std::string & folder) = 0;

    //  Writes pending changes to the disk's file.
    virtual HRESULT  Flush         () = 0;

    //  The same, before the disk is taken out of the drive. When the file changed or
    //  can't be written, or the disk is one in memory that `flush` includes, the
    //  disk is saved to a new file beside it, at `outNewPath`, which is empty
    //  otherwise. `outReason` is why, and for a disk in memory it is why the
    //  disk was there.
    virtual HRESULT  FlushOrSaveBeside (IDiskFileIo & fileIo, ImageFlush flush, std::string & outNewPath, ImageMoveReason & outReason) = 0;

    //  Takes the disk off its file, with its pending writes, so it is as
    //  MountSaved makes it. ReturnSavedToFile puts it back.
    virtual HRESULT  MoveToMemory      (IDiskFileIo & fileIo) = 0;

    //  The disk, without its slot and drive. Its image is packed once, and
    //  again only after the image changes.
    virtual HRESULT  SaveImage     (SavedImage & outImage) = 0;

    //  Sets the disk aside, which empties the drive. UndoRestore puts it back
    //  as it was, on its file. CommitRestore releases it without writing its
    //  file, so the caller flushes it first.
    virtual void     BeginRestore  () = 0;
    virtual void     UndoRestore   () = 0;
    virtual void     CommitRestore () = 0;

    //  The state's disk in the drive, in memory. `content` is its unpacked
    //  image.
    virtual HRESULT  MountSaved    (const SavedImage & saved, std::shared_ptr<const std::vector<Byte>> content) = 0;

    //  The state's disk back on its file. When the file is as it was at the
    //  save, the disk's unflushed writes are written to it. When the file
    //  changed and doesn't have the disk's contents, nothing is written, and
    //  this fails with STG_E_NOTCURRENT. After any failure the disk is in
    //  memory.
    virtual HRESULT  ReturnSavedToFile (IDiskFileIo & fileIo, const WriteProtectInfo & hostProtect, bool hasUnflushedWrites) = 0;

    //  In place of ReturnSavedToFile, for a temporary machine: the state's disk
    //  stays in memory, and its file is never opened, not by going back in
    //  history either.
    virtual void     KeepInMemory      (IDiskFileIo & fileIo) = 0;

    //  For a machine that isn't at live and can't be moved there: the disk goes
    //  to memory when its file has other contents, and the file isn't written.
    //  `outIsMoved` is then true, and the result is STG_E_NOTCURRENT, or
    //  another failure when the file didn't open. A disk already in memory for
    //  another reason stays there.
    virtual HRESULT  LeaveNewerFile    (IDiskFileIo & fileIo, const WriteProtectInfo & hostProtect, bool & outIsMoved) = 0;

    //  For a switch to another branch of history: the disk goes to the file at
    //  `path`, if that file has the disk's contents. If it doesn't, this is
    //  LeaveNewerFile. The file the disk was on isn't written.
    virtual HRESULT  ReturnToBranchFile (IDiskFileIo & fileIo, const std::string & path, const WriteProtectInfo & hostProtect, bool & outIsMoved) = 0;

    //  Whether the disk is in memory because its file has later changes from
    //  the machine's history.
    virtual bool     IsOlderThanFile   () const = 0;

    //  Whether the guest wrote to a disk that is older than its file, with no
    //  attempt to save it to a new file since the write. False while a 3.5-inch
    //  drive has tracks that weren't flushed.
    virtual bool     HasLaterWrites    () const = 0;

    //  A disk in memory saved to a new file beside its file, or else in the
    //  folder SetCopyFolder set, which its writes go to from then on.
    virtual HRESULT  SaveBesideFile    (IDiskFileIo & fileIo, std::string & outNewPath) = 0;

    //  The same, to the new file at `path`.
    virtual HRESULT  SaveToFile        (IDiskFileIo & fileIo, const std::string & path, std::wstring & outError) = 0;

protected:
    //  Why a disk stays in memory after `hr`, a failure to put it back on its
    //  file.
    static ImageMoveReason  GetReasonInMemory (HRESULT hr)
    {
        return hr == STG_E_NOTCURRENT                       ? ImageMoveReason::FileChanged
             : hr == HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT) ? ImageMoveReason::NotWritten
                                                              : ImageMoveReason::FileNotOpened;
    }
};
