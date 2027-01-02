#include "Pch.h"

#include "Shell/Components/ShellTapeDeck.h"
#include "Shell/Components/ShellDrivePickers.h"
#include "Shell/Components/ShellDisks.h"
#include "Core/JsonValue.h"
#include "Devices/Tape/TapeImageLoader.h"
#include "Seams/Win32DiskFileIo.h"
#include "Shell/BackgroundWorkQueue.h"
#include "Shell/TapeManager.h"
#include "Ui/Dialogs/TapePositionDialog.h"
#include "Machines/MachineDefinitions.h"
#include "Shell/EmulatorShell.h"
#include "Shell/WindowCommandManager.h"
#include "Shell/Components/ShellRenderer.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellDeskScene.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/EmulatorShellInternal.h"
#include "Machines/MachineDefinition.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ShellTapeDeck
//
////////////////////////////////////////////////////////////////////////////////

ShellTapeDeck::ShellTapeDeck (EmulatorShell & shell)
    : m_shell (shell)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ~ShellTapeDeck
//
//  Out of line so the tape manager, its loader and its file access are
//  complete where their unique_ptrs destroy them. The loader goes first,
//  joining any read still decoding a tape for the manager.
//
////////////////////////////////////////////////////////////////////////////////

ShellTapeDeck::~ShellTapeDeck() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  ShellTapeDeck::Initialize
//
//  Builds the tape manager once the config store exists. Its commands are
//  posted to the CPU thread through the shell, its file reads run on the
//  loader, and what it has to say is posted as a notice.
//
////////////////////////////////////////////////////////////////////////////////

void ShellTapeDeck::Initialize (UserConfigStore & configStore, IFileSystem & fileSystem)
{
    m_tapeFileIo  = std::make_unique<Win32DiskFileIo>();
    m_tapeLoader  = std::make_unique<BackgroundWorkQueue>();
    m_tapeManager = std::make_unique<TapeManager> (*m_tapeFileIo,
                                                   fileSystem,
                                                   configStore,
                                                   m_tapeAudioDecoder,
                                                   [this] (WORD id, const std::string & payload) { m_shell.PostCommand (id, payload); },
                                                   [this] () { return m_shell.m_machine.GetCurrentMachineName(); },
                                                   [this] (std::function<void()> job) { m_tapeLoader->Post (std::move (job)); });
    m_tapeManager->SetNotifyFn ([this] (const std::wstring & text) { m_shell.m_chrome->PostNotice (text); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellTapeDeck::InsertStartupTape
//
//  A tape given on the command line goes in instead of the remembered one,
//  and is remembered in its place, as --disk1 is.
//
////////////////////////////////////////////////////////////////////////////////

void ShellTapeDeck::InsertStartupTape (const std::string & tapePath)
{
    HRESULT  hrTape = S_OK;



    if (tapePath.empty())
    {
        hrTape = m_tapeManager->RestoreSavedTape();
        IGNORE_RETURN_VALUE (hrTape, S_OK);
    }
    else if (MachineHasCassettePort())
    {
        m_tapeManager->Insert (tapePath);
    }
    else
    {
        m_shell.m_chrome->PostNotice (L"This machine has no cassette port, so the tape was not inserted.");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellTapeDeck::LoadRecorderConnected
//
//  Reads the machine's saved recorder connection, leaving the flag as it was
//  when the machine has none.
//
////////////////////////////////////////////////////////////////////////////////

void ShellTapeDeck::LoadRecorderConnected (const JsonValue & uiPrefs)
{
    HRESULT  hrOpt = uiPrefs.GetBool ("tapeRecorderConnected", m_tapeRecorderConnected);



    IGNORE_RETURN_VALUE (hrOpt, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellTapeDeck::SetTapeAutoStop
//
////////////////////////////////////////////////////////////////////////////////

void ShellTapeDeck::SetTapeAutoStop (bool enabled)
{
    m_shell.m_machine.GetTape().GetDeck().SetAutoStop (enabled);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellTapeDeck::SetTapeIdleStop
//
////////////////////////////////////////////////////////////////////////////////

void ShellTapeDeck::SetTapeIdleStop (bool enabled)
{
    m_shell.m_machine.GetTape().GetDeck().SetIdleStop (enabled);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellTapeDeck::SetTapeEightBit
//
////////////////////////////////////////////////////////////////////////////////

void ShellTapeDeck::SetTapeEightBit (bool enabled)
{
    if (m_tapeManager)
    {
        m_tapeManager->SetBlankEightBit (enabled);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHasCassettePort
//
////////////////////////////////////////////////////////////////////////////////

bool ShellTapeDeck::MachineHasCassettePort() const
{
    const MachineDefinition  * definition = MachineDefinitions::Find (m_shell.m_machine.GetConfig().machineId);



    return definition != nullptr && definition->hasCassettePort;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTapeView
//
//  What the tape widget shows this frame, from the deck's thread-safe
//  snapshot and the path the UI thread inserted.
//
////////////////////////////////////////////////////////////////////////////////

TapeDeckView ShellTapeDeck::GetTapeView() const
{
    constexpr int64_t   kLoadingShowMs = 150;
    TapeDeck::Snapshot  snapshot       = m_shell.m_machine.GetTape().GetDeck().GetSnapshot();
    TapeDeckView        view;
    std::string         loading;
    int64_t             loadingMs      = 0;



    view.transport     = snapshot.transport;
    view.isRecordArmed = snapshot.isRecordArmed;
    view.isWritable    = snapshot.isWritable;

    if (m_tapeManager != nullptr)
    {
        view.path = std::filesystem::path (m_tapeManager->GetInsertedPath()).wstring();
        loading   = m_tapeManager->GetLoadingPath (loadingMs);

        // A quick load shows nothing, so a WAV that decodes at once does not
        // flicker a message.
        if (!loading.empty() && loadingMs >= kLoadingShowMs)
        {
            view.loadingPath = std::filesystem::path (loading).wstring();
        }
    }

    if (snapshot.sampleRate != 0)
    {
        view.positionSeconds = snapshot.positionSamples / snapshot.sampleRate;
        view.lengthSeconds   = (double) snapshot.lengthSamples / snapshot.sampleRate;
    }

    return view;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncTapeChrome
//
//  Once a frame: refreshes the flat recorder and lays it out where the drive
//  row placed it, right of the drives. It is hidden on a machine without
//  cassette jacks, when the desk scene draws the recorder instead, and when
//  the band has no drives to line up with. Docked on a flat theme's drive
//  bar, it shows while the bar does, whichever Disk II drive is in front.
//
////////////////////////////////////////////////////////////////////////////////

void ShellTapeDeck::SyncTapeChrome()
{
    RECT           drive    = m_shell.m_disks->GetDriveChrome()[0].GetOuterRect();
    bool           isOnBar  = !m_shell.DeskSceneActive() && IsRecorderOnDriveBar();
    bool           isShown  = IsTapeRecorderShown() && m_hasTapeAnchor &&
                              (m_shell.DeskSceneActive() ? IsRecorderDocked()
                               : isOnBar                 ? m_shell.m_chrome->GetDriveBarFan().IsVisible()
                               :                           !IsRectEmpty (&drive));
    TapeDeckView   view     = GetTapeView();



    m_tapeChrome.SyncFromView (view);
    m_tapeChrome.SetDocked (m_shell.DeskSceneActive() && IsRecorderDocked());
    m_shell.m_scene->SyncSceneTapeLabel();

    // A static guest screen presents no frames, and a program loading from
    // tape is exactly that: so while the tape moves, and while a long name may
    // be scrolling under the pointer, request a redraw every UI frame or the
    // counter does not update.
    // A transport change repaints too, above all a Stop: after it nothing
    // moves to request a frame, and the desk's Play key would stay drawn down.
    if (view.transport != m_shownTapeTransport)
    {
        m_shownTapeTransport = view.transport;
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
    }

    if ((view.transport != TapeTransport::Empty && view.transport != TapeTransport::Stopped) ||
        (isShown && m_tapeChrome.GetHover() == TapeDeckRegion::Name) ||
        (isShown && m_tapeChrome.IsMagnifying()))
    {
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
    }

    if (!isShown)
    {
        m_tapeChrome.Hide();
        m_tapeChrome.SetVisible (false);
        return;
    }

    m_tapeChrome.SetVisible (true);
    m_tapeChrome.Layout (m_tapeAnchor, m_tapeAnchorScaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsRecorderDocked
//
////////////////////////////////////////////////////////////////////////////////

bool ShellTapeDeck::IsRecorderDocked() const
{
    return IsTapeRecorderShown() && m_shell.m_settings->GetPrefs().recorderInDock;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsRecorderOnDriveBar
//
//  With the desk scene, the recorder is on the drive bar when it is docked.
//  A flat theme has no desk, so the recorder is on the bar whenever the bar
//  is in use, such as for a hard disk. The flat drive row is not laid out
//  then.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellTapeDeck::IsRecorderOnDriveBar() const
{
    bool  onBar = IsRecorderDocked();



    if (!m_shell.DeskSceneActive())
    {
        onBar = IsTapeRecorderShown() && m_shell.m_scene->AreDrivesOnBar();
    }

    return onBar;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterTapeDropTarget
//
//  Adds the recorder to the drop targets the drives already registered: the
//  3D recorder's projected box in the desk scene, the flat widget otherwise.
//  The flat widget is laid out here first because it is placed off the
//  drive's rect, which is only final once the drives have been laid out.
//
////////////////////////////////////////////////////////////////////////////////

void ShellTapeDeck::RegisterTapeDropTarget()
{
    HRESULT  hr   = S_OK;
    RECT     rect = {};



    BAIL_OUT_IF (!IsTapeRecorderShown(), S_OK);

    if (m_shell.DeskSceneActive() && !IsRecorderDocked())
    {
        rect = m_shell.m_scene->GetScene().Composition().recorderRectPx;
    }
    else
    {
        SyncTapeChrome();
        rect = m_tapeChrome.IsHidden() ? RECT {} : m_tapeChrome.GetOuterRect();
    }

    BAIL_OUT_IF (IsRectEmpty (&rect), S_OK);

    m_shell.m_uiShell.GetHitTester().Register (DxuiHitRect { rect, DxuiHitSlot::Custom, kTapeDropTag });

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandleTapeClick
//
//  A control that cannot act in the deck's current state does nothing, as a
//  key on a real deck would not go down.
//
////////////////////////////////////////////////////////////////////////////////

void ShellTapeDeck::HandleTapeClick (TapeDeckRegion region)
{
    TapeDeckView  view = GetTapeView();



    // Stop and Eject always release the keys, even with the tape already
    // stopped -- at its end, or after a load -- when Stop itself has nothing
    // to stop. Otherwise a latched key could never be released.
    if (region == TapeDeckRegion::Stop || region == TapeDeckRegion::Eject)
    {
        LatchRecorderKeys (region);
    }

    // A transport key that cannot act still releases the others, as on the
    // real mechanism: pressing it releases whichever key kept the tape
    // moving, and with no key latched the tape stops.
    if (!TapeDeckWidget::IsRegionEnabled (region, view) && m_tapeManager != nullptr &&
        ReleaseOtherRecorderKeys (region) &&
        view.transport != TapeTransport::Empty && view.transport != TapeTransport::Stopped)
    {
        m_tapeManager->Stop();
        m_recorderKeyLatched.fill (false);
    }

    if (!TapeDeckWidget::IsRegionEnabled (region, view) || m_tapeManager == nullptr)
    {
        return;
    }

    LatchRecorderKeys (region);

    switch (region)
    {
        case TapeDeckRegion::Name:        PickTape();                                                                 break;
        case TapeDeckRegion::Rewind:      m_tapeManager->Rewind();                                                    break;
        case TapeDeckRegion::FastForward: m_tapeManager->FastForward();                                               break;
        // Play during fast-forward or rewind stops the tape first; the deck
        // plays only from a stop, and the two go to the CPU thread in order.
        case TapeDeckRegion::Play:
            if (view.transport == TapeTransport::FastForwarding || view.transport == TapeTransport::Rewinding)
            {
                m_tapeManager->Stop();
            }

            m_tapeManager->Play();
            break;
        case TapeDeckRegion::Stop:        m_tapeManager->Stop();                                                      break;
        case TapeDeckRegion::Record:      m_tapeManager->SetRecordArmed (view.transport != TapeTransport::Recording); break;
        case TapeDeckRegion::Eject:       EjectAndPickTape();                                                         break;
        case TapeDeckRegion::Counter:     PromptTapePosition();                                                       break;
        default:                                                                                                      break;
    }

    m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PromptTapePosition
//
//  Prompts the user for a tape position, starting from the current one, and
//  seeks the tape there.
//
////////////////////////////////////////////////////////////////////////////////

void ShellTapeDeck::PromptTapePosition()
{
    HRESULT                   hr     = S_OK;
    TapeDeckView              view   = GetTapeView();
    TapePositionDialog        dialog;
    DxuiWindow::CreateParams  params;



    dialog.Configure (&m_shell.m_chrome->GetTheme(), view.positionSeconds, view.lengthSeconds);

    params.title                    = L"Tape position";
    params.hInstance                = GetModuleHandle (nullptr);
    params.ownerHwnd                = m_shell.m_hwnd;
    params.initialSizeDip           = { 360, 170 };
    params.minSizeDip               = { 360, 170 };
    params.resizable                = false;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = dialog.Create (params);
    CHRA (hr);

    dialog.SetTheme (&m_shell.m_chrome->GetTheme());
    dialog.ShowModalDialog (IDOK);

    BAIL_OUT_IF (!dialog.GetOutcome().confirmed || m_tapeManager == nullptr, S_OK);

    m_tapeManager->Seek (dialog.GetOutcome().seconds);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReleaseOtherRecorderKeys
//
//  Releases every latched key except the transport key just pressed.
//  Returns whether any was down. Only Record, Rewind, Fast-forward and Play
//  release the others this way; Stop and Eject release everything through
//  LatchRecorderKeys.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellTapeDeck::ReleaseOtherRecorderKeys (TapeDeckRegion region)
{
    constexpr size_t  kRecord = 0, kRewind = 1, kForward = 2, kPlay = 3;
    size_t            pressed = 0;
    bool              any     = false;



    switch (region)
    {
        case TapeDeckRegion::Record:      pressed = kRecord;  break;
        case TapeDeckRegion::Rewind:      pressed = kRewind;  break;
        case TapeDeckRegion::FastForward: pressed = kForward; break;
        case TapeDeckRegion::Play:        pressed = kPlay;    break;
        default:                          return false;
    }

    for (size_t key = 0; key < m_recorderKeyLatched.size(); key++)
    {
        if (key != pressed && m_recorderKeyLatched[key])
        {
            m_recorderKeyLatched[key] = false;
            any                       = true;
        }
    }

    if (any)
    {
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
    }

    return any;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LatchRecorderKeys
//
//  The RQ-309DS's key mechanism, for the desk recorder: Record latches Play
//  down with it, Fast-forward, Rewind or Play releases the others, and Stop
//  or Eject releases everything. A latched key stays down even after the tape
//  stops by itself -- at the end, or after a load -- as the real keys do.
//
////////////////////////////////////////////////////////////////////////////////

void ShellTapeDeck::LatchRecorderKeys (TapeDeckRegion region)
{
    constexpr size_t  kRecord      = 0, kRewind = 1, kForward = 2, kPlay = 3;
    bool              wasRecording = m_recorderKeyLatched[kRecord];
    TapeDeckView      view         = GetTapeView();



    switch (region)
    {
        case TapeDeckRegion::Record:
            m_recorderKeyLatched.fill (false);
            m_recorderKeyLatched[kRecord] = !wasRecording;
            m_recorderKeyLatched[kPlay]   = !wasRecording;
            break;

        case TapeDeckRegion::Rewind:
        case TapeDeckRegion::FastForward:
        case TapeDeckRegion::Play:
            // Any of these releases every other key, whether or not it then
            // stays down itself.
            m_recorderKeyLatched.fill (false);

            // Rewinding at the start or fast-forwarding at the end moves
            // nothing, so the key does not stay down; it only dips.
            if ((region == TapeDeckRegion::Rewind && view.positionSeconds <= 0.0) ||
                (region == TapeDeckRegion::FastForward && view.positionSeconds >= view.lengthSeconds))
            {
                break;
            }

            m_recorderKeyLatched[region == TapeDeckRegion::Rewind      ? kRewind  :
                                 region == TapeDeckRegion::FastForward ? kForward : kPlay] = true;
            break;

        // The latched keys are released when the Stop or Eject key reaches
        // the bottom of its stroke -- that key going down trips the latch --
        // not the moment it is clicked.
        case TapeDeckRegion::Stop:
        case TapeDeckRegion::Eject:
            m_recorderReleaseAtMs = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                                        std::chrono::steady_clock::now().time_since_epoch()).count() +
                                    kRecorderKeyDownMs;
            break;

        default:
            break;
    }

    m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EjectAndPickTape
//
//  Eject removes the tape and opens the picker for the next one, as a
//  drive's slot does, so with no tape in it is the way to insert one.
//
////////////////////////////////////////////////////////////////////////////////

void ShellTapeDeck::EjectAndPickTape()
{
    if (GetTapeView().transport != TapeTransport::Empty)
    {
        m_tapeManager->Eject();
    }

    PickTape();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowseForTape
//
//  Opens the file picker on the folder of the tape in the deck, if any. A
//  tape that cannot be read is reported and the deck's tape is unchanged.
//
////////////////////////////////////////////////////////////////////////////////

void ShellTapeDeck::BrowseForTape()
{
    HRESULT                hr        = S_OK;
    FileDialogSpec         spec;
    std::filesystem::path  picked;
    bool                   isPicked  = false;



    spec.filters        = { { L"Tape recordings", L"*.wav;*.aif;*.aiff;*.aifc;*.mp3;*.flac" }, { L"All files", L"*.*" } };
    spec.content        = FileDialogContent::Images;
    spec.receivingDrive = ReceivingDrive { ReceivingDriveKind::Recorder, 0 };

    spec.initialFolder = m_shell.m_windowCommandManager->GetDiskCreateFolder();

    m_shell.m_host->BeginModalKeepAlive();
    hr = m_shell.m_hostDialogs.PickFileToOpen (m_shell.m_hwnd, spec, picked, isPicked);
    m_shell.m_host->EndModalKeepAlive();

    CHR (hr);
    BAIL_OUT_IF (!isPicked, S_OK);

    InsertTape (picked.wstring());

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CreateBlankTape
//
//  Prompts for the new tape's path, writes it empty and inserts it, ready to
//  record on.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellTapeDeck::CreateBlankTape()
{
    HRESULT                hr        = S_OK;
    bool                   isCreated = false;
    FileDialogSpec         spec;
    std::filesystem::path  picked;
    std::u8string          folderUtf8;
    bool                   isPicked  = false;



    spec.title            = L"New blank tape";
    spec.filters          = { { L"WAV recordings", L"*.wav" } };
    spec.content          = FileDialogContent::Images;
    spec.defaultExtension = L"wav";
    spec.defaultFileName  = L"New tape.wav";
    spec.initialFolder    = m_shell.m_windowCommandManager->GetDiskCreateFolder();

    m_shell.m_host->BeginModalKeepAlive();
    hr = m_shell.m_hostDialogs.PickFileToSave (m_shell.m_hwnd, spec, picked, isPicked);
    m_shell.m_host->EndModalKeepAlive();

    CHR (hr);
    BAIL_OUT_IF (!isPicked || m_tapeManager == nullptr, S_OK);

    // New tapes and new disks share the create folder.
    folderUtf8 = picked.parent_path().u8string();
    m_shell.m_settings->GetPrefs().lastDiskCreateFolder.assign (folderUtf8.begin(), folderUtf8.end());
    m_shell.m_settings->SaveGlobalPrefs();

    m_tapeManager->CreateBlank (picked.string());
    m_shell.m_disks->RecordRecentDisk (picked.wstring(), S_OK);

    isCreated = true;

Error:
    return isCreated;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PickTape
//
//  Opens the recorder's picker, or brings it to the front when it is open.
//
////////////////////////////////////////////////////////////////////////////////

void ShellTapeDeck::PickTape()
{
    m_shell.m_drivePickers->OpenForRecorder();
}





////////////////////////////////////////////////////////////////////////////////
//
//  InsertTape
//
//  Starts the load and puts the tape at the top of the recent list, which
//  disks and tapes share.
//
////////////////////////////////////////////////////////////////////////////////

void ShellTapeDeck::InsertTape (const std::wstring & path)
{
    if (m_tapeManager == nullptr)
    {
        return;
    }

    m_tapeManager->Insert (std::filesystem::path (path).string());
    m_shell.m_disks->RecordRecentDisk (path, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ControlTape
//
//  One tape-deck command, against the recorder the machine host owns, timed
//  at the current bus cycle.
//
////////////////////////////////////////////////////////////////////////////////

void ShellTapeDeck::ControlTape (TapeCommand command)
{
    uint64_t  now = m_shell.m_machine.GetCpu() != nullptr ? *m_shell.m_machine.GetCpu()->GetBusCyclePtr() : 0;



    m_tapeManager->Execute (command, m_shell.m_machine.GetTape().GetDeck(), now);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellTapeDeck::InsertTapeFile
//
//  TAPE INSERT's file, decoded in the background as a picked file is.
//
////////////////////////////////////////////////////////////////////////////////

void ShellTapeDeck::InsertTapeFile (const std::wstring & path)
{
    if (m_tapeManager != nullptr)
    {
        m_tapeManager->Insert (std::filesystem::path (path).string());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellTapeDeck::EjectTape
//
//  The manager clears the saved file and cancels a load in flight; the tape
//  is then ejected at once rather than when the posted eject runs.
//
////////////////////////////////////////////////////////////////////////////////

void ShellTapeDeck::EjectTape()
{
    if (m_tapeManager != nullptr)
    {
        m_tapeManager->Eject();
        ControlTape (TapeCommand::Eject);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellTapeDeck::ApplyMachinePrefs
//
////////////////////////////////////////////////////////////////////////////////

void ShellTapeDeck::ApplyMachinePrefs (const JsonValue & uiPrefs)
{
    HRESULT  hrOpt       = S_OK;
    bool     fastLoading = true;
    bool     autoStop    = true;
    bool     idleStop    = true;
    bool     eightBit    = false;



    hrOpt = uiPrefs.GetBool ("fastTapeLoading", fastLoading);
    IGNORE_RETURN_VALUE (hrOpt, S_OK);
    hrOpt = uiPrefs.GetBool ("tapeAutoStop", autoStop);
    IGNORE_RETURN_VALUE (hrOpt, S_OK);
    hrOpt = uiPrefs.GetBool ("tapeIdleStop", idleStop);
    IGNORE_RETURN_VALUE (hrOpt, S_OK);
    hrOpt = uiPrefs.GetBool ("tapeEightBit", eightBit);
    IGNORE_RETURN_VALUE (hrOpt, S_OK);

    SetFastTapeLoading (fastLoading);
    SetTapeAutoStop    (autoStop);
    SetTapeIdleStop    (idleStop);
    SetTapeEightBit    (eightBit);
}
