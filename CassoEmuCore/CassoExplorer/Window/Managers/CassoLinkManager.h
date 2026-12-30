#pragma once

#include "Pch.h"

#include "CassoExplorer/Actions/LinkCompletionGuard.h"
#include "CassoExplorer/Model/ExplorerHelpTopics.h"
#include "CassoExplorer/Model/LinkBootstrapChoices.h"
#include "CassoExplorer/Model/Location.h"
#include "CassoExplorer/Model/NewFileMarks.h"

class DriveTestWindow;
class FirewallMonitor;
struct CassoLinkSettings;
class ILinkAnnouncements;
struct ExplorerContext;
struct LinkTreeEntry;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkManager
//
//  The CassoLink connections in the window: adding, editing and removing
//  them, bootstrapping an Apple and the status bar's activity log.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkManager
{
public:
    explicit CassoLinkManager (ExplorerContext & context);
    ~CassoLinkManager();

    static constexpr int  kActivityShownMinutes = 15;
    static constexpr int  kFaultTextMax         = 400;

    void          RefreshCassoLinkViews   ();
    void          EditConnection          (const std::string & name);
    std::string   FindOrAddConnection     (const CassoLinkSettings & settings);
    void          RemoveConnection        (const std::string & name);
    void          Disconnect              (const std::string & name);
    void          Connect                 (const std::string & name);
    void          SearchComPorts          (const std::string & name);
    void          BootstrapConnection     (const std::string & name);

    //  The bootstrap for the choices, without the dialog.
    HRESULT       StartBootstrap          (const std::string & name, const LinkBootstrapChoices & choices, std::function<void (const std::wstring & error)> completion);

    //  The cassette bootstrap's audio and what its steps depend on.
    HRESULT       MakeBootstrapAudio      (const std::string & name, LinkBootstrapSteps::Cassette & outCassette, std::vector<Byte> & outWav);

    void          ArmLinkFaults           ();

    //  The drive test window, opened or brought to the front, with the
    //  connection's computer selected, or its drive `drive` when that is
    //  above 0.
    void          OpenDriveTest           (const std::string & name, int drive);

    //  The drive test window with a drive of its catalog selected, and with its
    //  tour started.
    void          OpenDriveTestDrive      (const std::string & driveId);
    bool          TryStartDriveTestTour   ();

    void          ShowHelp                (ExplorerHelpTopic topic, const std::string & section = std::string(), HWND owner = nullptr);
    bool          IsSerialConnection      (const std::string & name) const;
    bool          IsCassetteConnection    (const std::string & name) const;
    bool          CanBootstrapConnection  (const std::string & name) const;
    std::wstring  GetLatestActivity       () const;
    std::wstring  FormatActivity          (size_t lines) const;

    //  The status bar's text for the pending operations: each Full Send's
    //  summary while any is in progress, the first operation's otherwise.
    std::wstring  DescribeJobs            ();
    void          ShowActivityLog         ();
    void          StartConnections        ();
    void          SaveConnectionState     ();
    bool          IsConnectionReplying    (const std::string & name) const;
    bool          IsLaunchConnection      (const CassoLinkSettings & settings) const;
    bool          IsConnectionRemoved     (const std::wstring & link) const;
    void          AddConnectionRows       (std::vector<DxuiPopupMenuItem> & items, bool hasLocation, const Location & location);
    bool          IsWifiModemConnection   (const std::string & name) const;
    void          ReleaseIdleConnections  ();
    void          ApplyConnections        ();
    void          ApplyVerifyPrefs        ();
    void          HandleTransferTimer     ();
    void          HandleCassetteTimer     ();
    void          NoteListFilled          ();
    bool          IsNewFile               (const std::wstring & path) const;

    //  The status bar's detail has the pending operations, until they finish.
    void      MarkJobsShown         () { m_linkJobsShown = true; }
    bool      TryGetConnectionEntry (const std::wstring & name, LinkTreeEntry & outEntry) const;
    uint32_t  GetAnnouncedChanges   () const { return m_announcedChanges; }

    void  HandleConnectionChanged ();
    void  HandleRunningChanged    ();

    //  Runs `fn` on the next pass of HandleConnectionChanged, after the job
    //  completions of the current pass.
    void  Defer (std::function<void()> fn);

private:
    void  UpdateUnseenFiles   ();
    void  UpdateTransferTimer ();
    void  UpdateKeepAwake     ();

    static constexpr UINT  kTransferFrameMs = 33;
    static constexpr UINT  kPulseFrameMs    = 150;
    static constexpr int   kPulseFrames     = 8;

    //  The cassette audio is sent again while no Ready from the shim has
    //  arrived a few seconds after it ends, up to kCassettePlays in all.
    static constexpr int   kCassettePlays   = 5;
    static constexpr UINT  kCassetteGraceMs = 4000;

    bool     PlayCassette          ();
    bool     PlayCassetteBootstrap (const std::string & name, std::vector<Byte> wav);
    bool     HasCassetteStarted    () const;

    void  AddConnectionGroup   (std::vector<DxuiPopupMenuItem> & items, const std::string & name, bool saved);
    void  AddBootstrapRow      (std::vector<DxuiPopupMenuItem> & items, const std::string & name);
    void  AddSaveDiskRow       (std::vector<DxuiPopupMenuItem> & items, const std::string & name);
    void  AddAdtProHelpRow     (std::vector<DxuiPopupMenuItem> & items, const std::string & name);
    void  AddSiderReportRow    (std::vector<DxuiPopupMenuItem> & items, const std::string & name);
    void  RunSiderReport       (const std::string & name);
    void  AddSubmenu           (std::vector<DxuiPopupMenuItem> & items, const wchar_t * label, std::vector<DxuiPopupMenuItem> children);

    ExplorerContext  & m_context;
    bool               m_transferTimer    = false;
    bool               m_keptAwake        = false;
    int                m_pulseFrame       = 0;
    uint32_t           m_announcedChanges = 0;   // ILinkAnnouncements::GetChangeCount at the last look
    bool               m_linkJobsShown    = false;
    NewFileMarks       m_newFiles;                // the listed receiving folder's files that arrived since its last listing

    //  The Sider report's completions, which do nothing once the window is
    //  closed.
    LinkCompletionGuard  m_siderGuard;

    //  The cassette bootstrap's audio, while PlaySound sends it from memory,
    //  the link it starts, and how many times it was sent.
    std::vector<Byte>        m_cassetteWav;
    std::string              m_cassetteLink;
    int                      m_cassettePlays = 0;

    //  StartBootstrap's completion for the cassette audio, run once the Apple
    //  starts or the audio is given up on.
    std::function<void (const std::wstring & error)>  m_cassetteDone;

    std::vector<std::function<void()>>  m_deferred;

    //  The drive test window, made on first use. The connections are matched to
    //  its computers each time they change.
    std::unique_ptr<DriveTestWindow>  m_driveTestWindow;

    void  SyncDriveTest();

    //  Creates the window when it isn't there yet. False when it can't be.
    bool  TryCreateDriveTest();
};
