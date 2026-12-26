#pragma once

#include "Pch.h"

#include "Shell/InspectorRequestQueue.h"
#include "Shell/InspectorStatusPublisher.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorRawTransfer
//
//  A save of the window's image's sectors or blocks to a file, or an
//  overwrite of them from one, starting at `start` (a track or a block) and
//  `sector`, the selection in the window.
//
////////////////////////////////////////////////////////////////////////////////

struct InspectorRawTransfer
{
    bool  isSectors  = true;
    bool  isSave     = true;
    int   start      = 0;
    int   sector     = 0;
    bool  isPhysical = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  IDiskInspectorHost
//
//  What the inspector window needs from the program that opened it: a way
//  to ask for copies of a disk and take the replies, how many drives there
//  are, each drive's head as last published, and word that the window
//  closed. Casso answers through the
//  emulation thread; NullDiskInspectorHost answers nothing, for a window
//  with no host yet.
//
////////////////////////////////////////////////////////////////////////////////

class IDiskInspectorHost
{
public:
    virtual ~IDiskInspectorHost() = default;

    virtual uint64_t  PostInspectorRequest (const InspectorRequest & request)  = 0;
    virtual void      TakeInspectorReplies (vector<InspectorReply> & outReplies) = 0;
    virtual int       GetDriveCount        () const                               = 0;
    virtual void      OnInspectorClosed    ()                                     = 0;

    //  Each drive's head and counts as last published, and whether the
    //  window is shown to want them (FR-062, FR-070).
    virtual std::shared_ptr<const DriveHeadState>  GetHeadState       (int drive) const = 0;
    virtual void                                   SetHeadStateWanted (bool isWanted)  = 0;

    //  UI thread: whether a drive is attached, and a drive in a sentence,
    //  "drive 1" (FR-060).
    virtual bool          IsDriveAttached (int drive) const { (void) drive; return true; }
    virtual std::wstring  GetDriveName    (int drive) const { return std::format (L"drive {}", drive + 1); }

    //  UI thread: the drive an image file is mounted in, or -1.
    virtual int           FindDriveOf     (const std::wstring & path) const { (void) path; return -1; }

    //  UI thread: a WM_COPYDATA sent to the window, which a host can answer,
    //  and a note for the window's status band once it arrives, such as a
    //  running Casso's reply to a saved edit (FR-105).
    virtual bool          HandleCopyData (const COPYDATASTRUCT & data) { (void) data; return false; }
    virtual std::wstring  TakeHostNote   ()                            { return {}; }

    //  UI thread, for a host that moves the window's disk between a drive
    //  and its file: the drive to request the disk from, a count that
    //  changes each time the disk is read from somewhere else, and the
    //  machine and drive the disk is mounted in, or empty.
    virtual int           GetWindowDrive      () const { return 0; }
    virtual uint64_t      GetSourceGeneration () const { return 0; }
    virtual std::wstring  GetMountDescription () const { return {}; }
    //  UI thread: Repair wrote a copy of the window's image there, which
    //  Casso Explorer opens in the window and selects. Whether the host opens
    //  the copy, so the confirmation offers it.
    virtual void  OnRepairedCopyWritten (const std::wstring & path) { (void) path; }
    virtual bool  CanOpenRepairedCopy   () const                     { return false; }

    //  UI thread, for a host that stores a file system choice for the
    //  window's image, as Casso Explorer does: whether it does, whether the
    //  image is read as CP/M, and the choice set or cleared.
    virtual bool  CanChooseFilesystem   () const                     { return false; }
    virtual bool  IsReadAsCpm           () const                     { return false; }
    virtual void  SetReadAsCpm          (bool isCpm)                 { (void) isCpm; }

    //  For a window on an image file: whether the image may differ from the
    //  file as the window first read it, so "As first opened" is a version
    //  worth comparing with.
    virtual bool  IsChangedSinceOpened  () const                     { return true; }

    //  UI thread, for a host that saves the window's image's sectors or
    //  blocks to a file and overwrites them from one, as Casso Explorer
    //  does: whether it does, and the transfer.
    virtual bool  CanTransferRaw        () const                                { return false; }
    virtual void  TransferRaw           (const InspectorRawTransfer & transfer) { (void) transfer; }
};


class NullDiskInspectorHost : public IDiskInspectorHost
{
public:
    uint64_t  PostInspectorRequest (const InspectorRequest & request)   override { (void) request; return 0; }
    void      TakeInspectorReplies (vector<InspectorReply> & outReplies) override { outReplies.clear(); }
    int       GetDriveCount        () const                               override { return 0; }
    void      OnInspectorClosed    ()                                     override {}

    std::shared_ptr<const DriveHeadState>  GetHeadState       (int drive) const override { (void) drive; return nullptr; }
    void                                   SetHeadStateWanted (bool isWanted)  override { (void) isWanted; }
};
