#pragma once

#include "Pch.h"

#include "CassoLink/CassoLinkOfferFolder.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/CassoLinkSettings.h"
#include "CassoLink/LinkAnnouncement.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/RunningCassoRegistry.h"
#include "CassoExplorer/Model/CassoLinkFullSendOptions.h"
#include "CassoExplorer/Model/CassoLinkLogFile.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "Net/FirewallMonitor.h"
#include "Net/FirewallRemedy.h"
#include "Net/ListenGate.h"

class FirewallMonitor;
class ICassoLinkFolder;
class IByteStreamFactory;
class IDiskFileIo;
class ILinkAnnouncements;





////////////////////////////////////////////////////////////////////////////////
//
//  LinkOfferProgress
//
//  How far ADTPro's client has read a disk image offered on a connection:
//  the offered file, the blocks sent so far, and the image's blocks. What
//  has arrived from the Apple since the offer: the bytes read from the line
//  and the ADTPro requests decoded. The text of the line's last failure to
//  open, or empty.
//
////////////////////////////////////////////////////////////////////////////////

struct LinkOfferProgress
{
    std::string  fileName;
    int          blocksSent       = 0;
    int          totalBlocks      = 0;
    bool         isDone           = false;
    size_t       bytesReceived    = 0;
    size_t       requestsReceived = 0;
    std::string  openFailure;
};





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWriteProgress
//
//  A quiet disk write on a connection: running with its progress from 0 to
//  1, or done or failed with the failure's text.
//
////////////////////////////////////////////////////////////////////////////////

struct LinkWriteProgress
{
    enum class State
    {
        None,
        Running,
        Done,
        Failed,
    };

    double        progress = 0.0;
    State         state    = State::None;
    std::wstring  message;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections
//
//  Casso Explorer's CassoLink connections: a session for each link the user has
//  started, and what they returned. A request for a drive's listing or a
//  file queues the operation and returns at once; when the session finishes
//  it, a message is posted to the window, and the same request then returns
//  the result. Nothing here waits on a line.
//
//  A link's port is open only while it is started: the first
//  request starts it, and Stop, or the link's removal, closes it.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkConnections
{
public:
    CassoLinkConnections (IByteStreamFactory & factory, ICassoLinkFolder & folder, IDiskFileIo & fileIo);
    ~CassoLinkConnections ();

    //  The options every connection's Full Send starts with.
    CassoLinkFullSendOptions  & GetFullSendOptions () { return m_fullSendOptions; }

    //  An image's boot result and file-system verdict, from any thread: set
    //  in its row of the connection's Full Send, with a line in that
    //  session's activity list and in the activity log. renamedTo is the
    //  file's name now, when its boot renamed it.
    void  NoteBoot          (const std::string & link, const std::string & file, const std::string & boot, const std::string & text, const std::string & renamedTo = std::string(), const std::string & fsCheck = std::string());

    //  Verified transfers for every connection that doesn't override them.
    void  SetVerifyDefaults (bool reads, bool writes, bool autoReads);

    //  The folder of the daily log files of every connection's activity and
    //  packets. With none, nothing is written to a file.
    void  SetLogFolder (const std::filesystem::path & folder) { m_logFile.SetFolder (folder); }

    //  An activity row under a name other than a connection's, such as an
    //  injected fault's.
    void  AppendLogRow (const std::string & name, const std::string & text) { m_logFile.Append (name, CassoLinkLogFile::kActivity, text); }

    //  Where a finished operation or a change of state is posted.
    void  SetTarget (HWND hwnd, UINT message) { m_hwnd = hwnd; m_message = message; }

    //  Makes the folder an ADTPro-compatible server serves, for each one
    //  started. With none set, every link is served the folder given at
    //  construction.
    using FolderMaker = std::function<std::unique_ptr<ICassoLinkFolder> (const std::wstring & path)>;
    void  SetFolderMaker (FolderMaker maker) { m_makeFolder = std::move (maker); }

    //  This PC's addresses, in CassoLinkShimBuilder::GetPcAddresses's
    //  order, for the text of an ADTPro server over Ethernet. With none set,
    //  the text has no address.
    using PcAddressSource = std::function<std::vector<std::wstring> ()>;
    void  SetPcAddressSource (PcAddressSource source) { m_pcAddresses = std::move (source); }

    //  The announcement listener, opened while a saved Uthernet II or the
    //  wizard's has no address and closed otherwise, so no announcement port is bound for a
    //  user who links to no Apple over the network.
    void                                    SetAnnouncements (ILinkAnnouncements * announcements) { m_announcements = announcements; }

    //  The firewall's verdicts, for the tree's entries: a connection that other
    //  computers connect or send to, and that the firewall blocks, has the
    //  cause in its entry. A port the firewall does not admit is not opened,
    //  so no Windows Firewall prompt appears for it: the announcement
    //  listener stays closed and a Wi-Fi modem does not listen until the
    //  entry's Allow admits the port.
    void                                    SetFirewall (FirewallMonitor * firewall) { m_firewall = firewall; }

    //  The verdicts read again, applied to the listeners: the manager calls
    //  it when the firewall's version changes.
    void                                    ApplyFirewall ();

    //  The port other computers send to for a connection: an Uthernet II with no
    //  address receives announcements on UDP 6510, and a Wi-Fi modem dials in
    //  on TCP 6400. False for every other connection, which dials out or is
    //  on a cable.
    static bool                             GetInboundPort (const CassoLinkSettings & settings, FirewallPort & outPort);

    //  The program in the firewall's words.
    static constexpr const wchar_t *        kFirewallTitle = L"Casso Explorer";

    //  The links, as the preferences have them. A link removed or changed is
    //  stopped.
    void                                    SetLinks (const std::vector<CassoLinkSettings> & links);

    //  The running Cassos with a serial port on TCP, each an Emulated link
    //  with its machine and port as its name, never saved. One whose
    //  address a saved link has is left out, and one on port 1 is listed with
    //  the reason it cannot connect. A Casso that exits stops its link.
    void                                    SetRunning (const std::vector<RunningCasso> & running);

    //  The Apples of universal boot disks' announcements, each an Uthernet
    //  II link at its announcement's address, never saved. One whose address
    //  a saved link has is left out, and all of them while no saved Uthernet
    //  II, and no wizard's, is without an address. Each one listed is
    //  connected to unless the user disconnected it. A wizard's search becomes
    //  a connection to the Apple announced last, under the wizard's name.
    //  One Apple at a time has the drive images of a saved Uthernet II with
    //  no address: the first one found.
    void                                    SetAnnounced (const std::vector<LinkAnnouncement> & announced);

    //  Moves those images to an Apple found lately, once the connection to
    //  the Apple that has them is closed. Called on a timer, as a
    //  connection to an Apple that rebooted closes some time later.
    void                                    MoveDrives ();

    //  Every link: the saved ones, then the running Cassos, then the Apples
    //  of the announcements.
    const std::vector<CassoLinkSettings> &  GetLinks () const { return m_links; }

    //  A link's settings for a disk made for its Apple: an address found by an
    //  announcement can be from DHCP, so it isn't in them. The defaults for a
    //  name no link has.
    CassoLinkSettings                       GetDiskSettings (const std::string & name) const;

    //  Whether a link is a running Casso's or an announcement's rather than
    //  a saved one.
    bool                                    IsDiscovered (const std::string & name) const;

    //  A connection in the running set that isn't in the preferences, for
    //  a wizard: it starts, bootstraps, and is written to like any link,
    //  and the tree doesn't list it. Null removes it and stops it. A saved
    //  connection with the same name is used in its place.
    void                                    SetWizardLink (const CassoLinkSettings * settings);
    bool                                    IsWizardLink  (const std::string & name) const;

    //  The saved connection with the settings' name, the settings added to
    //  the list first when none has it; returns that name.
    static std::string                      FindOrAddSaved (std::vector<CassoLinkSettings> & ioLinks, const CassoLinkSettings & settings);

    //  A disk image offered to ADTPro's client on a connection, from memory:
    //  its directory lists the file first, and nothing is written to the
    //  served folder. The connection is started first if it wasn't. The
    //  progress is the latest run of blocks the client read of it.
    HRESULT                                 OfferDisk        (const std::string & name, const std::string & fileName, std::vector<Byte> bytes);
    void                                    WithdrawDisk     (const std::string & name);
    LinkOfferProgress                       GetOfferProgress (const std::string & name) const;

    //  The connection's next disk write reports nothing to the window: its
    //  completion runs, but its failure's text goes to GetWriteProgress in
    //  place of a message. The last result is kept until the next quiet
    //  write starts or the wizard's connection is cleared. FailWrite records
    //  a quiet write that could not be submitted.
    void                                    SetQuietWrite    (const std::string & name);
    void                                    FailWrite        (const std::string & name, const std::wstring & message);
    LinkWriteProgress                       GetWriteProgress (const std::string & name) const;

    //  A running Casso's root name: its machine and TCP port.
    static std::string                      MakeRunningName (const RunningCasso & running);

    //  A search starts a serial link by searching the COM ports for the
    //  Apple, as a link with no port set does.
    HRESULT  Start     (const std::string & name, bool search = false);

    //  For a start the user didn't ask for, at launch or on opening a list. A
    //  port another connection has is left with it, and this one is disconnected
    //  with the reason.
    HRESULT  StartIfFree (const std::string & name);

    //  Whether two connections would open one COM port. An any-port connection
    //  opens a PC's only COM port, so with several it conflicts with no other.
    static bool  SharesPort (const CassoLinkSettings & a, const CassoLinkSettings & b, size_t comPortCount);

    //  The COM port a started connection opened, or empty.
    std::wstring  GetOpenPort (const std::string & name) const;

    //  Marks a connection disconnected with no session to stop, as at launch.
    void     Hold       (const std::string & name);

    //  Whether the user disconnected it, rather than another connection taking
    //  its port.
    bool     IsHeldByUser (const std::string & name) const;

    //  Starts a link on an Apple with no link program, typing the loader in
    //  first. The completion runs when the program is running or the
    //  Apple does not answer. With forScc, the loader is the one for a
    //  IIgs's modem port.
    HRESULT  Bootstrap (const std::string & name, bool forScc, std::function<std::wstring (const LinkOperation & operation)> completion);
    void     Stop      (const std::string & name);
    bool     IsStarted (const std::string & name) const;

    //  Stops a link the user disconnected; it stays stopped until Start or
    //  Bootstrap. Opening its root or a listing request does not start it
    //  again, and its root has that it is disconnected.
    void     Disconnect (const std::string & name);
    bool     IsHeld     (const std::string & name) const;

    //  The link each window has as its location, empty for none, so one
    //  window going elsewhere does not stop a link that is another window's location.
    void     SetViewing (const void * viewer, const std::string & name);
    bool     IsViewed   (const std::string & name) const;

    //  The session of a started link, or null.
    CassoLinkSession *  GetSession (const std::string & name);

    //  The tree's entries for the links: a started link's drives, and for
    //  any other its state and the reason. A drive is listed once its
    //  catalog has been read, so no drive is drawn, selected or opened before
    //  anything is known about its disk. The wizard's connection is left out
    //  unless includeWizard is set.
    std::vector<LinkTreeEntry>  BuildTreeEntries (bool includeWizard = false) const;

    //  Each connected Apple's drives read as soon as it replies: a catalog
    //  read is queued for each drive without one, and its block devices are
    //  listed, each one a drive from CassoLinkBlockDevices::kFirstDrive.
    void  ProbeDrives ();

    //  A started link's block devices, by drive from kFirstDrive; empty for
    //  none or a link not started.
    std::vector<CassoLinkBlockDevice>  GetBlockDevices (const std::string & name) const;

    //  A directory's listing on a drive, or a file's contents, once read:
    //  false while it is being read, starting the read, and the link with it,
    //  on the first request. A failed read arrives as its result
    //  and message.
    bool  TryGetListing (const std::string & name, int drive, const std::string & directory,
                         VolumeListing & outListing, VolumeKind & outKind, HRESULT & outResult, std::string & outMessage,
                         bool * outKept = nullptr);
    bool  TryGetFile    (const std::string & name, int drive, const std::string & path,
                         FilePayload & outPayload, HRESULT & outResult, std::string & outMessage);

    //  An operation queued on a link, the link started first if it was not,
    //  and what to do with its result on the window's thread. A completion
    //  returns the message for the user, or empty for none.
    using Queuer     = std::function<std::shared_ptr<LinkOperation> (CassoLinkSession & session)>;
    using Completion = std::function<std::wstring (const LinkOperation & operation)>;

    HRESULT  Submit (const std::string & name, const Queuer & queue, Completion completion);

    //  The completions of the operations that finished, run on the window's
    //  thread; their messages are returned.
    std::vector<std::wstring>  RunCompletions ();

    //  Operations submitted and not yet finished, in the order they run, and
    //  the same with each one's connection.
    std::vector<std::shared_ptr<LinkOperation>>                          GetPendingJobs       () const;
    std::vector<std::pair<std::string, std::shared_ptr<LinkOperation>>>  GetPendingJobsByLink () const;

    //  The activity log: each connection's connects and drops, its finished
    //  operations, and ADTPro's requests, oldest first, the latest kLogLength.
    struct Activity
    {
        SYSTEMTIME    time      = {};
        SYSTEMTIME    started   = {};      // an operation's start; time is its end
        bool          operation = false;
        std::wstring  connection;
        std::wstring  text;
    };

    std::vector<Activity>  GetActivity () const;

    static constexpr size_t  kLogLength = 500;

    //  Whether any connection is in a transfer.
    bool  IsAnyTransferring () const;

    //  Whether any connection has a job queued or running, a transfer, or a
    //  Full Send, during which the PC is kept from sleeping.
    bool  IsAnyBusy         () const;

    //  Whether an image is being written to a drive, or waits to be.
    bool  IsWritingDisk (const std::string & name, int drive) const;

    //  Whether a drive has a job running or waiting, or its connection is in
    //  a Full Send.
    bool  IsDriveBusy   (const std::string & name, int drive) const;

    //  A file's contents, waiting up to timeoutMs for them. Only for a drop,
    //  where the target requests the bytes and cannot finish without them.
    //  pause is called between checks, so the window can paint meanwhile.
    HRESULT  WaitForFile (const std::string & name, int drive, const std::string & path, DWORD timeoutMs, const std::function<void (DWORD)> & pause,
                          FilePayload & outPayload);

    //  Drops what was read from a drive, so it is read again; each listing as
    //  last read is listed until the new one arrives, with TryGetListing's
    //  outKept set. RemoveListed takes an entry deleted from the drive out
    //  of that listing.
    void  Invalidate   (const std::string & name, int drive);

    //  The file system of a drive's disk when detection doesn't recognize it.
    void        SetChosenKind (const std::string & name, int drive, VolumeKind kind);
    VolumeKind  GetChosenKind (const std::string & name, int drive) const;
    void        RemoveListed  (const std::string & name, int drive, const std::string & directory, const std::string & entry);

    //  Whether anything arrived since the last call.
    bool  TakeChanged ();

    //  The PC's COM ports, for the connection dialog.
    HRESULT  ListComPorts (std::vector<std::wstring> & outPorts);

    static constexpr DWORD  kWaitPollMs = 20;

private:
    class Sink : public ICassoLinkSessionSink
    {
    public:
        Sink (CassoLinkConnections & owner, std::string name) : m_owner (owner), m_name (std::move (name)) {}

        void                       OnStateChanged        (LinkState state) override;
        void                       OnProgress            (const std::shared_ptr<LinkOperation> & operation) override;
        void                       OnDone                (const std::shared_ptr<LinkOperation> & operation) override;
        bool                       TryGetFullSendTarget  (std::string & outFolder, std::string & outExtension) override { return m_owner.m_fullSendOptions.TryGetTarget (outFolder, outExtension); }
        bool                       HasFullSendReadsOn    () override                                                 { return m_owner.m_fullSendOptions.IsSavingReads(); }
        FullSendProtectionChoices  GetFullSendProtection () override                                                 { return m_owner.m_fullSendOptions.GetProtection(); }
        bool                       HasAppleBootSounds    () override                                                 { return m_owner.m_fullSendOptions.HasAppleBootSounds(); }
        bool                       OnImageWritten        (const std::string & path, const std::string & model) override { return m_owner.m_fullSendOptions.NoteImage (m_name, path, model); }
        void                       OnOperationQueued     (const std::shared_ptr<LinkOperation> & operation) override;
        void                       OnActivity            (const std::string & text) override;
        void                       OnTrace               (bool sent, const std::string & text) override;
        void                       OnThroughput          (const std::string & text) override;
        void                       OnFinished            (const LinkOperation & operation, const std::string & text) override;
        void                       OnAdtProSend          (const std::string & fileName, int blocksSent, int totalBlocks, bool isComplete) override;
        void                       OnReceived            (size_t bytes, size_t requests) override;

        //  Whether a transfer reported progress lately. A Full Send waiting for
        //  disks doesn't report progress, so it isn't transferring.
        bool  IsTransferring       (bool serving) const;
        bool  IsFullSending        () const;

    private:
        void  Log (Activity entry, const std::string & text);

        static constexpr ULONGLONG  kTransferWindowMs = 10000;

        CassoLinkConnections    & m_owner;
        std::string               m_name;
        std::atomic<ULONGLONG>    m_lastProgress { 0 };
        std::atomic<ULONGLONG>    m_lastActivity { 0 };
        std::atomic<bool>         m_fullSending  { false };
    };

    struct Link
    {
        CassoLinkSettings                                          settings;
        std::unique_ptr<ICassoLinkFolder>                          folder;      // an ADTPro server's, before the session that serves it
        std::unique_ptr<CassoLinkOfferFolder>                      offer;       // over the served folder, before the session that serves it
        std::unique_ptr<Sink>                                      sink;
        std::unique_ptr<CassoLinkSession>                          session;
        std::map<std::string, std::shared_ptr<LinkOperation>>      requests;
        std::map<std::string, std::shared_ptr<LinkOperation>>      shown;       // each listing as last read, listed while it is read again
        uint32_t                                                   connections = 0;     // the session's count, as ProbeDrives last found it
    };

    static std::string  MakeKey (int drive, const std::string & path, bool file);

    //  The request that lists a link's block devices, among its catalog reads.
    static constexpr const char *  s_kBlockListKey = "blocks";

    void          ProbeBlockDevices (Link & link);
    static void   AddBlockDevices   (const Link & link, LinkTreeEntry & ioEntry);
    static void   MarkInternalDrive (LinkTreeEntry & ioEntry);

    Link        * FindLink (const std::string & name);
    const Link  * FindLink (const std::string & name) const;
    bool          TryGetResult (const std::string & name, int drive, const std::string & key, LinkOperationKind kind,
                                const std::string & path, std::shared_ptr<LinkOperation> & outOperation);
    void                      Notify             ();
    HRESULT                   StartLink          (const std::string & name, bool search, std::shared_ptr<LinkOperation> * outBootstrap);
    HRESULT                   TakePort           (const std::string & name);
    void                      ApplyVerify        (Link & link) const;
    std::vector<std::string>  GetPortRivals      (const std::string & name);
    void                      Merge              ();
    CassoLinkSettings         MakeWizardSettings () const;
    bool                      IsSearching        () const;
    bool                      IsAnnounceAdmitted () const;
    void                      ApplyListening     ();
    void                      AddFirewall        (const CassoLinkSettings & settings, LinkTreeEntry & entry) const;
    void                      StartAnnounced     ();
    bool                      IsSavedAddress     (const LinkAnnouncement & apple) const;
    bool                      CanUseDrives       (const LinkAnnouncement & apple) const;
    bool                      HasOpenLine        (const LinkAnnouncement & apple) const;
    const CassoLinkSettings * FindDriveSearch    () const;
    void                      ChooseDriveApple   ();
    std::string               GetDriveAddress    () const;
    void                      NoteNewApples      (const std::vector<LinkAnnouncement> & before);
    bool                      TryPassDrives      ();

    IByteStreamFactory                 & m_factory;
    ICassoLinkFolder                   & m_folder;
    FolderMaker                          m_makeFolder;
    PcAddressSource                      m_pcAddresses;
    IDiskFileIo                        & m_fileIo;
    ILinkAnnouncements                 * m_announcements = nullptr;
    FirewallMonitor                    * m_firewall      = nullptr;
    ListenGate                           m_gate;          // the verdicts, for the sessions' threads
    std::vector<CassoLinkSettings>       m_saved;
    std::vector<RunningCasso>            m_running;
    std::vector<LinkAnnouncement>        m_announced;
    std::vector<CassoLinkSettings>       m_links;
    std::set<std::string>                m_held;
    std::map<std::string, std::string>   m_heldFor;   // a connection disconnected for another that took its port
    std::map<const void *, std::string>  m_viewing;
    std::vector<std::unique_ptr<Link>>   m_started;
    std::optional<CassoLinkSettings>     m_wizard;

    //  The MAC addresses of the Apple that has the search's drive images, and
    //  of the last other Apple found since, with the time. An Apple with an
    //  address from DHCP has a new MAC address each time it boots.
    std::optional<std::array<Byte, 6>>   m_driveApple;
    std::optional<std::array<Byte, 6>>   m_nextApple;
    uint64_t                             m_nextAppleMs = 0;

    struct Job
    {
        std::string                     link;
        std::shared_ptr<LinkOperation>  operation;
        Completion                      completion;
    };

    bool  TryNoteQuietWrite (const Job & job);

    CassoLinkFullSendOptions   m_fullSendOptions;
    bool                       m_verifyReads        = false;
    bool                       m_verifyWrites       = false;
    bool                       m_autoVerify         = true;
    bool                       m_bootstrapScc       = false;
    std::vector<Job>           m_jobs;
    std::deque<Activity>       m_activity;
    CassoLinkLogFile           m_logFile;
    mutable std::mutex         m_lock;
    std::atomic<bool>          m_changed            { false };
    HWND                       m_hwnd               = nullptr;
    UINT                       m_message            = 0;

    std::map<std::string, LinkOfferProgress>  m_offers;        // by connection, under m_lock
    std::set<std::string>                     m_quietWrites;   // connections whose next write reports nothing, under m_lock
    std::map<std::string, LinkWriteProgress>  m_writes;        // each quiet write's result, by connection, under m_lock
};
