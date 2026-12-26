#pragma once

#include "Pch.h"

class DiskImage;
class IDiskFileIo;
struct ReplayBlockMedia;
class StateReader;
class StateWriter;
struct SavedImage;
struct WriteProtectInfo;





////////////////////////////////////////////////////////////////////////////////
//
//  ISony35Disk
//
//  The disk in a Sony35Drive: a block image, whose tracks are GCR encoded
//  from its blocks and decoded back on Flush, or a WOZ 2 image, whose tracks
//  are its bit streams. A track's key is track * 2 + side.
//
////////////////////////////////////////////////////////////////////////////////

class ISony35Disk
{
public:
    using Tracks = std::map<int, std::vector<Byte>>;

    virtual ~ISony35Disk() = default;

    virtual int                  GetSides         () const = 0;
    virtual bool                 IsWriteProtected () const = 0;
    virtual bool                 IsWoz            () const = 0;
    virtual const std::string  & GetPath          () const = 0;

    //  The WOZ image, or nullptr for a block image.
    virtual DiskImage          * GetWozImage      () = 0;

    //  The bit stream of a track and side, from the disk.
    virtual void     ReadTrack     (int track, int side, std::vector<Byte> & outBits) = 0;

    //  Puts the tracks in `dirty` back on the disk, empties `dirty`, and
    //  writes the disk to its file, unless isHeld.
    virtual HRESULT  Flush         (const Tracks & tracks, std::set<int> & dirty, bool isHeld = false) = 0;

    //  Releases the disk's file, after a flush. Release writes nothing.
    virtual HRESULT  Detach        () = 0;
    virtual void     Release       () = 0;

    virtual HRESULT  SaveState     (StateWriter & writer) const = 0;
    virtual HRESULT  LoadState     (StateReader & reader) = 0;
    virtual HRESULT  CopyForReplay (ReplayBlockMedia & outCopy) = 0;

    //  Whether the disk is a copy in memory, whose writes don't go to a file,
    //  and the copy put back on the file at its path, which is written to
    //  match it. When that fails, the disk is in memory. With isFileChanged,
    //  another program changed the file, and it isn't written: a file without
    //  the disk's contents fails with STG_E_NOTCURRENT.
    virtual bool     IsInMemory    () const = 0;
    virtual HRESULT  ReturnToFile  (IDiskFileIo & fileIo, bool isFileChanged) = 0;

    //  The disk written to a new file at `path`, which its writes go to from
    //  then on. The file it was on, if any, isn't written. A state saved with
    //  the earlier path loads too.
    virtual HRESULT  SaveToNewFile (IDiskFileIo & fileIo, const std::string & path) = 0;

    //  The paths the disk had before SaveToNewFile changed them, from the
    //  first, which its keyframes have.
    virtual const std::vector<std::string>  & GetFormerPaths () const = 0;
    virtual void                              SetFormerPaths (const std::vector<std::string> & paths) = 0;

    //  Takes the disk off its file, with the writes the file doesn't have.
    virtual HRESULT  MoveToMemory  (IDiskFileIo & fileIo) = 0;

    //  For a disk in memory: ReturnSavedToFile compares the file with the disk
    //  and doesn't write it.
    virtual void     ForgetFile    () = 0;

    //  The same, for the file at `path`, which is the disk's from then on. A
    //  state saved with the earlier path loads too.
    virtual void     UseFile       (const std::string & path) = 0;

    //  Whether the disk has writes that its file doesn't.
    virtual bool     HasPendingWrites () const = 0;

    //  Whether another program changed the disk's file since the disk was
    //  read from it or last written to it.
    virtual bool     HasChangedOnHost () = 0;

    //  The disk for a machine state, and a state's disk in memory put back on
    //  its file, as ISavedImageDrive has them.
    virtual HRESULT  SaveImage         (SavedImage & outImage) = 0;
    virtual HRESULT  ReturnSavedToFile (IDiskFileIo & fileIo, const WriteProtectInfo & hostProtect, bool hasUnflushedWrites) = 0;
};
