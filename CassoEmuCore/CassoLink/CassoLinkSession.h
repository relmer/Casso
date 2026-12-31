#pragma once

#include "Pch.h"

#include "CassoLink/Session/CassoLinkBlockDevices.h"
#include "CassoLink/Session/CassoLinkConnector.h"
#include "CassoLink/Session/CassoLinkDiskTransfer.h"
#include "CassoLink/Session/CassoLinkFullSend.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Host/CassoLinkVirtualDrives.h"
#include "Seams/ByteStreamSettings.h"
#include "CassoLink/CassoLinkSettings.h"

class IByteStream;
class IByteStreamFactory;
class IDiskFileIo;
class ListenGate;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession
//
//  One open link: the stream, the host engine, a LinkedDisk per drive and a
//  queue of operations, run one at a time on the session's thread.
//  Every request returns at once with its queued operation.
//
//  The stream is opened when the session starts. With no Apple on it, the
//  line stays open and is served until the next attempt, kRetryMs later or
//  at once when a request or the Apple's Ready arrives, so ADTPro's client
//  is served between attempts; a line that drops is opened again at the
//  next attempt. Opening waits for the Apple's Ready at the bootstrap speed,
//  loads the program when its version differs, and switches to the link's
//  speed. While nothing is queued, Idle is sent in reply to each Ready.
//
//  A write first reads the catalog again, and fails when it differs from
//  the last listing of the drive, so a disk changed since it was listed is
//  reported rather than written over.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkSession : public CassoLinkSessionTypes
{
public:
    static constexpr DWORD  kIdlePollMs       = 100;

    //  The program sends Ready every 100 ms while idle; this long with no
    //  byte from it is an Apple that was reset, turned off or unplugged.
    static constexpr DWORD  kSilenceMs        = 3000;

    //  The folder is the one ADTPro's own clients are served from, between
    //  Casso's operations.
    CassoLinkSession (IByteStreamFactory & factory, ICassoLinkFolder & folder, IDiskFileIo & fileIo, ICassoLinkSessionSink & sink);
    ~CassoLinkSession ();

    HRESULT    Start  (const CassoLinkSettings & settings);

    //  How long opening waits for the Apple's Ready.
    void       SetConnectTimeout (DWORD timeoutMs) { m_connector.m_connectTimeoutMs = timeoutMs; }

    //  For tests: CassoLinkHost::SetStreamRulesVersion for each line opened.
    void       SetStreamRulesVersion (Word version) { m_connector.m_streamRulesVersion = version; }

    //  Starts the session on an Apple with no link program: the loader is
    //  typed in first, and the returned operation finishes when the
    //  program is running or the Apple does not answer.
    HRESULT    StartWithBootstrap (const CassoLinkSettings & settings, std::shared_ptr<LinkOperation> & outOperation) { return m_connector.StartWithBootstrap (settings, outOperation); }

    //  How long a disconnected session waits before connecting again.
    void       SetRetryInterval (DWORD retryMs) { m_connector.m_retryMs = retryMs; }

    //  Whether the firewall admits the port a Wi-Fi modem connection listens
    //  on. A port it does not admit is not opened, so no Windows Firewall
    //  prompt appears for it, and the next attempt opens it once admitted.
    //  With null, every port opens.
    void       SetListenGate (const ListenGate * gate) { m_gate = gate; }

    //  The pauses after each line of the loader and each of its characters.
    void  SetBootstrapPause (DWORD pauseMs, DWORD charPauseUs = LinkBootstrap::kCharPauseUs) { m_connector.m_bootstrapPauseMs = pauseMs; m_connector.m_charPauseUs = charPauseUs; }
    void  Stop              ();

    //  Stops the running operation; queued ones remain.
    void       Cancel ();

    //  A key for the Full Send's pause, pressed on the PC, as kKeyRawDrive1.
    void       PressFullSendKey (Byte key) { if (m_host != nullptr) { m_host->PressKey (key); } }

    LinkState  GetState    () const { return m_connector.m_state; }

    //  Whether the line is open, with or without a Ready on it. The state is
    //  Disconnected between attempts even while the line is open.
    bool       IsLineOpen  () const;

    //  How many times the session has connected. A line can drop and connect
    //  again between two calls to GetState, and only this count changes.
    uint32_t  GetConnectionCount () const { return m_connector.m_connections; }

    //  Whether ADTPro's own client is on the line instead of Casso's. The
    //  session goes on serving it, and opening goes on waiting for Casso's
    //  program.
    bool  IsServingAdtPro () const { return m_connector.m_adtPro; }
    Byte  GetDriveMap     () const { return m_connector.m_driveMap; }

    //  Whether the CassoLink ProDOS disk's driver has used the virtual
    //  drives since the line opened.
    bool  IsServingVirtualDrives () const { return m_servingVirtual; }
    void  OnVirtualServed        (const std::wstring & model);

    //  Whether a Full Send is running. Any other operation queued meanwhile
    //  fails at once, with kFullSendBusy, and has isBlocked set.
    bool  IsFullSendRunning () const;

    static constexpr const char *  kFullSendBusy = "Full Send is using the drives. Try again when you're finished.";

    //  A read of a drive whose disk has 13-sector address fields, as DOS 3.2
    //  and earlier wrote, and no 16-sector one.
    static constexpr HRESULT       kThirteenSectorDisk = HRESULT_FROM_WIN32 (ERROR_UNRECOGNIZED_MEDIA);

    //  The Apple's model, as its program reported it on connecting; empty
    //  before then.
    std::wstring  GetModelName () const { std::lock_guard<std::mutex>  lock (m_connector.m_lock); return m_connector.m_modelName; }
    std::wstring  GetPort      () const { std::lock_guard<std::mutex>  lock (m_connector.m_lock); return m_connector.m_port; }

    //  The Apple's Ready as it was last connected: its ROM's identification,
    //  its program's version and CRC, and the drives it found.
    CassoLinkClient  GetClient () const { std::lock_guard<std::mutex>  lock (m_connector.m_lock); return m_connector.m_client; }

    //  Why the line last failed to open, such as a TCP port another program
    //  listens on; empty once it opens.
    std::string   GetOpenFailure () const { std::lock_guard<std::mutex>  lock (m_connector.m_lock); return m_connector.m_openFailure; }

    //  The file system of a drive's disk when detection doesn't recognize it,
    //  until another disk is found there. It takes effect at the next operation.
    //  A block device's is always detected.
    void        SetChosenKind (int drive, VolumeKind kind) { if (drive >= 1 && drive <= kDriveCount) { m_chosenKinds[(size_t) drive - 1] = kind; } }
    VolumeKind  GetChosenKind (int drive) const            { return (drive >= 1 && drive <= kDriveCount) ? m_chosenKinds[(size_t) drive - 1].load() : VolumeKind::Unknown; }

    std::shared_ptr<LinkOperation>  Enumerate     (int drive, const FilePath & directory);
    std::shared_ptr<LinkOperation>  ReadFile      (int drive, const FilePath & path);
    std::shared_ptr<LinkOperation>  WriteFile     (int drive, const FilePath & path, const FilePayload & payload);
    std::shared_ptr<LinkOperation>  Delete        (int drive, const FilePath & path);
    std::shared_ptr<LinkOperation>  Rename        (int drive, const FilePath & path, const std::string & newName);
    std::shared_ptr<LinkOperation>  SetAttributes (int drive, const FilePath & path, const FileAttributes & attributes);
    std::shared_ptr<LinkOperation>  MakeDirectory (int drive, const FilePath & path);

    //  A ProDOS directory and everything in it.
    std::shared_ptr<LinkOperation>  RemoveDirectory (int drive, const FilePath & path);

    //  Every track's standard sectors into an image file, in the format of
    //  its extension, replaced atomically and only when the read succeeds.
    std::shared_ptr<LinkOperation>  ReadDisk      (int drive, const std::string & imagePath, bool blankUnreadable, bool forceVerify = false,
                                                   std::optional<FullSendProtectionChoices> automatic = std::nullopt);

    //  A raw capture of the drive's disk into a WOZ 2 image, by the capture
    //  module; the message lists the tracks whose reads differ.
    std::shared_ptr<LinkOperation>  CaptureDisk   (int drive, const std::string & imagePath);

    //  Verified transfers for whole disks, unless an operation asks for them itself.
    void  SetVerifySettings (bool reads, bool writes, bool autoReads) { m_verifyReads = reads; m_verifyWrites = writes; m_autoVerify = autoReads; }

    //  An image onto the disk, from a file or from memory: every track
    //  formatted, written and read back. The caller has the user's
    //  confirmation first. An image whose tracks do not all decode to
    //  standard sectors fails before any track is written.
    std::shared_ptr<LinkOperation>  WriteDisk     (int drive, const std::string & imagePath, const std::string & formatted = std::string(), bool forceVerify = false);
    std::shared_ptr<LinkOperation>  WriteDisk     (int drive, std::shared_ptr<ILinkImageSource> source, const std::string & formatted = std::string(), bool forceVerify = false);

    //  Disks into a folder, alternating between the drives, until Q on
    //  the Apple, Cancel or a failure ends it. The extension has its period;
    //  empty is .po for ProDOS and Pascal and .dsk for any other. F on the Apple queues
    //  this with the sink's folder and extension, after what is queued already.
    std::shared_ptr<LinkOperation>  FullSend      (const std::string & folder, const std::string & extension, const std::string & prefix);

    //  The Full Send window's model of this connection's session.
    const FullSendStatus &  GetFullSendStatus () const { return m_fullSend.GetStatus(); }

    //  An image renamed in Casso Explorer, renamed in the Full Send window.
    void  RenameFullSendFile (const std::string & oldName, const std::string & newName) { m_fullSend.GetStatus().RenameFile (oldName, newName); }

    //  An image's boot result and file-system verdict, from the thread that
    //  booted it, with a line for the Full Send window's activity list.
    void  NoteBoot (const std::string & file, const std::string & boot, const std::string & text, const std::string & renamedTo = std::string(), const std::string & fsCheck = std::string());

    //  Whether the drive has the link's boot disk, by its boot sector: a write
    //  over it, the Apple has no disk to start the link from.
    std::shared_ptr<LinkOperation>  CheckLinkDisk (int drive);

    //  The drive's Apple Pascal disk krunched, as the Filer's K does: the
    //  directory is checked here, and the files are moved by the program on
    //  the Apple, which finishes when the link drops partway. A Cancel takes
    //  effect after the file being moved.
    std::shared_ptr<LinkOperation>  Krunch        (int drive);

    //  The Apple's block devices and SmartPort units, by the block module: from
    //  then on drives from CassoLinkBlockDevices::kFirstDrive, which the
    //  operations above take. A block device's Read disk and Write disk are a
    //  whole device to or from an image, continued from a record of one the
    //  link cut short when `resume` is set.
    std::shared_ptr<LinkOperation>  ListBlockDevices ();
    std::shared_ptr<LinkOperation>  ReadBlockDevice  (int drive, const std::string & imagePath, bool resume, bool forceVerify = false);
    std::shared_ptr<LinkOperation>  WriteBlockDevice (int drive, const std::string & imagePath, bool resume, bool forceVerify = false);

    //  A Sider report's work, run on the session's thread with its host.
    std::shared_ptr<LinkOperation>  RunSiderReport (LinkOperation::HostWorkFn work);

    //  A drive test on a drive, run the same way; Cancel stops it.
    std::shared_ptr<LinkOperation>  RunDriveTest (int drive, LinkOperation::HostWorkFn work);

    //  The devices the last list found, by drive from kFirstDrive; any thread.
    std::vector<CassoLinkBlockDevice>  GetBlockDevices () const { return m_blockDevices.GetDevices(); }

    //  The drive test module's results area, as the Apple sent it when the
    //  link connected with that module loaded: a test that ran on while the
    //  link was down. False when none was read; any thread.
    bool  TryGetDriveTestResults (std::vector<Byte> & outResults) const;

    //  The chip the Apple side talks through on a transport: the W5100 for
    //  an Uthernet II, a 6551 for the rest.
    static LinkChip  GetLinkChip (LinkTransport transport);

    //  The clients the host serves on a transport.
    static CassoLinkHostTypes::Clients  GetServedClients (LinkTransport transport);

    //  Physical sector to DOS-logical and back, within a track.
    static int  GetLogicalSector  (int physical);
    static int  GetPhysicalSector (int logical);

    //  A Status error code as an HRESULT.
    static HRESULT  FromStatusError (Byte error);

    //  The Label text the program draws for an operation, or with
    //  `finished`, the past tense for the history line of one that succeeded.
    static std::string  DescribeOperation (const LinkOperation & operation, const std::optional<VolumeListing> & listing = std::nullopt, bool finished = false);

    //  Text for one of the program's lines of `limit` characters: a longer
    //  one has the operation's file name or path cut short, ending in "...",
    //  so the drive after it is drawn; with no name in it, the end is cut.
    static std::string  FitToApple        (const LinkOperation & operation, const std::string & text, size_t limit);

    //  The note for a floppy drive's row after an operation: Read: or Wrote:
    //  and the image's name for a whole disk read, captured or written, an
    //  empty note for a disk changed another way, or none when the note stays.
    static std::optional<std::string>  GetDriveNote (const LinkOperation & operation, bool succeeded);

    //  A drive as the label has it: D2, and the disk's volume, as
    //  D2 (/GAMES) or D2 (VOL 254), once its catalog is read; the label has 38 characters.
    static std::string  DescribeDrive     (int drive, const std::optional<VolumeListing> & listing);

    //  Why the line failed, for the activity log and the status bar: the
    //  connection closed, no reply, or the system's text for any other error.
    static std::string  DescribeLineFailure (HRESULT hr);

private:
    std::atomic<bool>  m_verifyReads  { false };
    std::atomic<bool>  m_verifyWrites { false };
    std::atomic<bool>  m_autoVerify   { true };

    static constexpr const char *  s_kFarewell       = "Disconnected by the PC";
    static constexpr ULONGLONG     s_kFarewellMs     = 500;    // the longest Stop waits for the farewell before closing the line
    static constexpr DWORD         s_kFarewellPollMs = 10;


    std::shared_ptr<LinkOperation>  Queue (LinkOperationKind kind, int drive, const FilePath & path, std::shared_ptr<LinkOperation> operation = nullptr);

    void     Run           (std::stop_token stop);

    void  Disconnect             ();
    void  StartFullSendFromApple ();
    void  SetState               (LinkState state);

    HRESULT  Execute       (LinkOperation & operation);
    HRESULT  CheckCanceled () const;
    void     ArmNextFault  ();
    HRESULT  Revalidate    (int drive);
    HRESULT  CheckCatalog  (int drive);
    HRESULT  RunWrite      (LinkOperation & operation, const LinkedDisk::WriteOperation & write);
    HRESULT  RunKrunch     (LinkOperation & operation);
    void     Report        (LinkOperation & operation, int progress);

    //  On connect, the results of a drive test the Apple ran on while the
    //  link was down, before any disk operation clears the module.
    void     ReadDriveTestResults();

    static bool  IsSameCatalog (const VolumeListing & a, const VolumeListing & b);
    static bool  IsLineLost    (HRESULT hr);

    IByteStreamFactory                           & m_factory;
    ICassoLinkFolder                             & m_folder;
    IDiskFileIo                                  & m_fileIo;
    ICassoLinkSessionSink                        & m_sink;
    CassoLinkVirtualDrives                         m_virtualDrives;
    CassoLinkSettings                              m_settings;
    std::unique_ptr<CassoLinkHost>                 m_host;
    std::array<std::unique_ptr<DriveSource>, 2>    m_sources;
    std::array<std::unique_ptr<LinkedDisk>, 2>     m_disks;
    std::array<std::optional<VolumeListing>, 2>    m_listings;
    std::array<std::atomic<VolumeKind>, 2>         m_chosenKinds    = {};
    std::atomic<bool>                              m_stopping       { false };   // Stop closed the line
    std::atomic<bool>                              m_servingVirtual { false };   // a reply to a virtual drive request was sent
    std::atomic<bool>                              m_canceled       { false };   // Cancel was called for the running operation
    std::atomic<bool>                              m_runEnded       { false };   // the session's thread sent its farewell and is closing
    std::shared_ptr<LinkOperation>                 m_running;
    const ListenGate                             * m_gate           = nullptr;
    mutable std::mutex                             m_driveTestLock;
    std::vector<Byte>                              m_driveTestResults;           // under m_driveTestLock

    //  The session's parts, each with the state it uses.
    friend class CassoLinkConnector;
    friend class CassoLinkDiskTransfer;
    friend class CassoLinkFullSend;
    friend class CassoLinkBlockDevices;
    friend class CassoLinkSessionTypes::DriveSource;
    CassoLinkConnector     m_connector    { *this };
    CassoLinkDiskTransfer  m_diskTransfer { *this };
    CassoLinkFullSend      m_fullSend     { *this };
    CassoLinkBlockDevices  m_blockDevices { *this };
};

