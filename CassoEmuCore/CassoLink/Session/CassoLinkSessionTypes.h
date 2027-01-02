#pragma once

#include "Pch.h"

#include "CassoLink/FullSend/FullSendProtection.h"
#include "CassoLink/FullSend/FullSendStatus.h"
#include "CassoLink/LinkedDisk.h"
#include "Machines/Apple2/Common/PascalVolume.h"

class CassoLinkHost;
class CassoLinkSession;
class ILinkImageSource;





////////////////////////////////////////////////////////////////////////////////
//
//  SectorMark
//
//  A sector a verified read didn't find clean: R recovered, U unreliable, or X
//  unreadable. The sector is DOS 3.3's.
//
////////////////////////////////////////////////////////////////////////////////

struct SectorMark
{
    int   track  = 0;
    int   sector = 0;
    char  mark   = 'X';
};





////////////////////////////////////////////////////////////////////////////////
//
//  LinkState, LinkOperation
//
//  The session's state, and one queued request with its result. An
//  operation's progress, result and state change on the session's thread;
//  the window reads them when the sink posts the operation to it.
//
////////////////////////////////////////////////////////////////////////////////

enum class LinkState
{
    Closed,
    Searching,
    Bootstrapping,
    Opening,
    WaitingForReady,
    LoadingProgram,
    Ready,
    Busy,
    Disconnected,
};

enum class LinkOperationKind
{
    Enumerate,
    ReadFile,
    WriteFile,
    Delete,
    Rename,
    SetAttributes,
    MakeDirectory,
    RemoveDirectory,
    ReadDisk,
    WriteDisk,
    CheckLinkDisk,
    Bootstrap,
    SaveLink,
    FullSend,
    Krunch,
    CaptureDisk,
    ListBlockDevices,
    SiderReport,
    DriveTest,
};

enum class LinkOperationState
{
    Queued,
    Running,
    Done,
    Failed,
    Canceled,
};

struct LinkOperation
{
    uint64_t                         id       = 0;
    LinkOperationKind                kind     = LinkOperationKind::Enumerate;
    int                              drive    = 1;
    FilePath                         path;
    std::string                      newName;
    FileAttributes                   attributes;
    FilePayload                      payload;

    std::atomic<int>                 progress { 0 };
    std::atomic<LinkOperationState>  state    { LinkOperationState::Queued };
    HRESULT                          result   = S_OK;
    std::string                      message;
    SYSTEMTIME                       started  = {};   // local time, once it is running

    VolumeListing                    listing;
    VolumeKind                       volumeKind = VolumeKind::Unknown;
    FilePayload                      file;

    //  Verified transfers, from the session's settings or for this operation
    //  alone; autoVerify verifies only a track that has read errors. marks lists
    //  the sectors that weren't clean.
    bool                             verifyReads  = false;
    bool                             autoVerify   = false;
    bool                             verifyWrites = false;
    std::vector<SectorMark>          marks;

    //  Full Send: imagePath is the folder, newName the chosen extension and
    //  imagePrefix what begins each image's file name.
    //  Read disk: the image file, and whether an unreadable sector is
    //  written as zeros rather than failing the read. unreadable lists those
    //  sectors, as track and DOS 3.3 sector.
    //  Write disk: the image sent, a file or bytes in memory, with its path,
    //  or its name for an image in memory, in imagePath.
    std::string                         imagePath;
    std::string                         imagePrefix;
    bool                                blankUnreadable = false;
    std::shared_ptr<ILinkImageSource>   source;

    //  Read disk with an automatic format: the copy-protection choices that
    //  pick a raw capture or a WOZ, and otherwise .po or .dsk by the disk's
    //  file system. The extension is appended to imagePath once it's chosen.
    std::optional<FullSendProtectionChoices>  automatic;

    //  Read disk and Write disk of a block device: continue a transfer the
    //  link cut short, from its record beside the image.
    bool                             resume          = false;

    //  Full Send: the Copy-protected disks section's choices.
    FullSendProtectionChoices        protection;

    //  Full Send: set while the Apple waits for a disk and a key, and while a
    //  drive's disk is checked, so the status bar reads that rather than the
    //  last read's percentage; and once it ends, the disks sent, duplicated
    //  and bad, for the Apple's history.
    std::atomic<bool>                fullSendWaiting  { false };
    std::atomic<bool>                fullSendChecking { false };
    std::string                      fullSendSummary;

    //  The devices a List block devices found, for the Apple's history.
    size_t                           devicesFound     = 0;

    //  Sider report and Drive test: its work, run on the session's thread with the host.
    //  report sets the progress in percent, and isCanceled is true once
    //  Cancel is pressed.
    using HostWorkFn = std::function<HRESULT (CassoLinkHost & host, LinkOperation & operation, const std::function<void (int percent)> & report, const std::function<bool ()> & isCanceled)>;

    HostWorkFn                       hostWork;

    //  Set for an operation queued while a Full Send runs, which isn't run:
    //  the Full Send has the drives until it ends.
    bool                             isBlocked        = false;

    //  What a long operation is doing, for the status bar, as a capture's
    //  track and read; set on the session's thread and read on the UI's.
    void         SetDetail (const std::string & text) { std::lock_guard<std::mutex> lock (m_detailLock); m_detail = text; }
    std::string  GetDetail () const                   { std::lock_guard<std::mutex> lock (m_detailLock); return m_detail; }

    //  Write disk for a format: the new volume, as VOL 254 or /NAME, so the
    //  label for a format differs from one for an image written.
    std::string                      formatted;
    std::vector<std::pair<int, int>> unreadable;

    //  Read disk and Capture disk, once it ends: what it found and how long it
    //  took, as a label and a value a row, and a capture's positions with weak
    //  bits, in quarter tracks. Set on the session's thread before the state
    //  is Done.
    std::vector<std::pair<std::string, std::string>>  summary;
    std::vector<int>                                  weakPositions;

    //  Read disk and Capture disk: the drive as the job window draws it, a
    //  Full Send status with that one drive, written on the session's thread
    //  as the job goes; and whether the read chose its format.
    std::shared_ptr<FullSendStatus>                   status;

    //  Check link disk: whether the drive has the link's boot disk.
    bool                             linkDisk = false;

    //  Krunch: every file's place before and after, in directory order, set
    //  once the directory is checked and then krunchPlanned. krunchTaken is set
    //  by the first Krunch progress, krunchParts counts the ones after it, one
    //  for each part moved, and krunchMoved is the files moved so far.
    std::vector<PascalKrunchMove>    krunchFiles;
    std::atomic<bool>                krunchPlanned { false };
    std::atomic<bool>                krunchTaken   { false };
    std::atomic<int>                 krunchParts   { 0 };
    std::atomic<int>                 krunchMoved   { 0 };

private:
    mutable std::mutex               m_detailLock;
    std::string                      m_detail;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ICassoLinkSessionSink
//
//  Called on the session's thread. The window's implementation posts each
//  call to its own thread, so the line is never waited on there.
//
////////////////////////////////////////////////////////////////////////////////

class ICassoLinkSessionSink
{
public:
    virtual ~ICassoLinkSessionSink () = default;

    virtual void  OnStateChanged (LinkState state)                                    = 0;
    virtual void  OnProgress     (const std::shared_ptr<LinkOperation> & operation)   = 0;
    virtual void  OnDone         (const std::shared_ptr<LinkOperation> & operation)   = 0;

    //  A line for the activity log: a connection made or dropped, an
    //  operation finished, or a request of ADTPro's served.
    virtual void  OnActivity     (const std::string & text)                            { UNREFERENCED_PARAMETER (text); }

    //  A packet on the line, as CassoLinkPacketText describes it, for the log
    //  file alone; sent is false for one received.
    virtual void  OnTrace        (bool sent, const std::string & text)                 { UNREFERENCED_PARAMETER (sent); UNREFERENCED_PARAMETER (text); }

    //  An operation's bytes on the line each way, its time and the line's busy
    //  share, for the log file alone.
    virtual void  OnThroughput   (const std::string & text)                            { UNREFERENCED_PARAMETER (text); }

    //  An operation finished, for the log with the time it started.
    virtual void  OnFinished     (const LinkOperation & operation, const std::string & text) { UNREFERENCED_PARAMETER (operation); OnActivity (text); }

    //  The folder and extension of a Full Send started from the Apple, with
    //  the folder ready to use; false when there is no folder to send to.
    virtual bool  TryGetFullSendTarget (std::string & outFolder, std::string & outExtension) { UNREFERENCED_PARAMETER (outFolder); UNREFERENCED_PARAMETER (outExtension); return false; }

    //  The Copy-protected disks section's choices for that Full Send.
    virtual FullSendProtectionChoices  GetFullSendProtection () { return {}; }

    //  A disk image the session wrote, by its path, and the model of Apple
    //  it was read from, as Apple //c (ROM 3), for the boot check. True
    //  when the image is booted.
    virtual bool  OnImageWritten       (const std::string & path, const std::string & model) { UNREFERENCED_PARAMETER (path); UNREFERENCED_PARAMETER (model); return false; }

    //  Whether the Apple sounds a tone for an image's boot result.
    virtual bool  HasAppleBootSounds   () { return false; }

    //  Whether a Full Send saves a raw capture's reads beside its image.
    virtual bool  HasFullSendReadsOn   () { return false; }

    //  An operation the Apple started, so the window can track and cancel it.
    virtual void  OnOperationQueued (const std::shared_ptr<LinkOperation> & operation) { UNREFERENCED_PARAMETER (operation); }

    //  A run of blocks of an ADTPro Get sent: the file's name, the blocks
    //  sent so far, and the file's blocks. `isComplete` is set once the
    //  client acknowledges the last block. Called on the session's thread.
    virtual void  OnAdtProSend (const std::string & fileName, int blocksSent, int totalBlocks, bool isComplete) { UNREFERENCED_PARAMETER (fileName); UNREFERENCED_PARAMETER (blocksSent); UNREFERENCED_PARAMETER (totalBlocks); UNREFERENCED_PARAMETER (isComplete); }

    //  Bytes read from the line and ADTPro requests decoded, counted as they
    //  arrive. Called on the session's thread.
    virtual void  OnReceived (size_t bytes, size_t requests) { UNREFERENCED_PARAMETER (bytes); UNREFERENCED_PARAMETER (requests); }
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSessionTypes
//
//  The types CassoLinkSession and its parts share. CassoLinkSession derives from it, so
//  each is also CassoLinkSession::<type>.
//
////////////////////////////////////////////////////////////////////////////////

struct CassoLinkSessionTypes
{
    static constexpr DWORD  kConnectTimeoutMs = 20000;

    static constexpr DWORD  kRetryMs          = 5000;

    static constexpr int    kDriveCount       = 2;

    //  A drive's sectors over the link, for its LinkedDisk.
    class DriveSource : public ILinkedSectorSource
    {
    public:
        DriveSource (CassoLinkSession & session, int drive) : m_session (session), m_drive (drive) {}

        HRESULT  ReadSectors  (std::span<const size_t> sectors, std::vector<Byte> & outData) override;
        HRESULT  WriteSectors (std::span<const size_t> sectors, std::span<const Byte> data)  override;

    private:
        CassoLinkSession  & m_session;
        int                 m_drive;
    };
};
