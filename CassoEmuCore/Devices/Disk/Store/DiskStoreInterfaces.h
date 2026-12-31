#pragma once

#include "Pch.h"

#include "Devices/Disk/BayChange.h"
#include "Devices/Disk/ChangePrompt.h"
#include "Devices/Disk/ExternalChangePolicy.h"
#include "Devices/Disk/ImageIdentity.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskStoreInterfaces
//
//  The calls store components make to DiskImageStore and to each other, one
//  interface per group of callers.
//
////////////////////////////////////////////////////////////////////////////////

//  Moves a mounted bay onto a different file. The disk in the drive does not
//  change. `identity` is the new file's, read on the I/O queue, so the repoint
//  does no file I/O.
class IBayRepoint
{
public:
    virtual ~IBayRepoint() = default;

    virtual HRESULT  RepointBayToFile (int slot, int drive, const string & newPath,
                                       const ImageIdentity & identity) = 0;
};



//  Gets every write Casso makes to a mounted disk's file, on the store's
//  thread, once the file has its new identity.
class IFileWriteNotes
{
public:
    virtual ~IFileWriteNotes() = default;

    virtual void  NoteFileWritten (const string & path, uint64_t mediaId, const ImageIdentity & identity) = 0;
};



//  Takes a disk out of a bay, or swaps the image in it for one loaded from
//  new bytes. Eject's done function runs once the bay is empty or the eject
//  is declined, and may be null. InsertAfterDiscard inserts the file that the
//  user discarded the disk's changes for. MountExternallyModifiedDisk sets
//  `identity` as the file's, so the swap does not read as another change.
class IBayLifecycle
{
public:
    using EjectDone = std::function<void (bool isEjected)>;

    virtual ~IBayLifecycle() = default;

    virtual void     Eject                       (int slot, int drive, EjectDone done) = 0;
    virtual void     EjectLostImage              (int slot, int drive)                 = 0;
    virtual void     InsertAfterDiscard          (int slot, int drive, const string & path) = 0;
    virtual HRESULT  MountExternallyModifiedDisk (int slot, int drive, const vector<Byte> & bytes,
                                                  const ImageIdentity & identity)      = 0;
};



//  The disk out of the drive for a while, though in its bay, so the guest
//  cannot write it while a copy of it is written. Putting it back does nothing
//  while an eject of the disk is in progress, since the eject's end does it.
class IDriveBlock
{
public:
    virtual ~IDriveBlock() = default;

    virtual void  TakeOutOfDrive (int slot, int drive) = 0;
    virtual void  PutBackInDrive (int slot, int drive) = 0;
};



//  Marks a change to a mounted image's file as pending. Callable from any
//  thread.
class IImageChangeNotes
{
public:
    virtual ~IImageChangeNotes() = default;

    virtual void  NoteExternalChange (const string & path, ExternalChangeIntent intent,
                                      bool fromCassoExplorer = false) = 0;
};



//  Applies a ChangeAction to a bay. `identity` is the file's, read before
//  `bytes`.
class IChangeActions
{
public:
    virtual ~IChangeActions() = default;

    virtual void  CarryOutChangeAction (int slot, int drive, ChangeAction action,
                                        const vector<Byte> & bytes, ChangeAuthor author,
                                        const ImageIdentity & identity) = 0;
};



//  Reports a change to a bay's disk to the shell, so the door, its sounds and
//  the viewers follow it. The bay's medium for the viewers moves on with each
//  one.
class IBayChangeEvents
{
public:
    virtual ~IBayChangeEvents() = default;

    virtual void  EmitBayChange (int slot, int drive, BayChange change) = 0;
};