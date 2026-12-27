#include "Pch.h"
#include "Shell/Components/ShellInput.h"
#include "Ui/Dialogs/DialogDefinition.h"

#include "Core/ThreadName.h"
#include "WindowCommandManager.h"

#include "Config/WindowPlacementProfile.h"
#include "Devices/Tape/TapeImageLoader.h"
#include "Shell/EmulatorShell.h"
#include "Devices/Disk/DriveStatus.h"
#include "Shell/ShellDebugger.h"
#include "Shell/ClipboardManager.h"
#include "Shell/DiskDriveCommands.h"
#include "Shell/DiskMenuRule.h"
#include "Shell/Components/ShellWindow.h"
#include "Shell/Components/ShellDrivePickers.h"
#include "Shell/Components/ShellRenderer.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellDeskScene.h"
#include "Shell/WindowManager.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/Components/ShellTapeDeck.h"
#include "Shell/Components/ShellAudio.h"
#include "Shell/Components/ShellDisks.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Shell/Components/ShellPrinter.h"
#include "Shell/Components/ShellUpdater.h"
#include "../resource.h"
#include "../Shell/DiskMru.h"
#include "../Ui/Dialogs/DialogCheckboxExtra.h"
#include "../Ui/Dialogs/KeyboardMapText.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Devices/Printer/PaperRenderer.h"
#include "Devices/Printer/PngCodec.h"
#include "Devices/Printer/PrintDelivery.h"
#include "Devices/Printer/PrintFileNaming.h"
#include "Devices/Printer/PrintPagination.h"
#include "Devices/Printer/PrintRaster.h"
#include "Machines/Apple2/Common/PrinterCard.h"
#include "Devices/Printer/RgbaImage.h"
#include "Print/PrintJobStore.h"
#include "Version.h"
#include "Core/UnicodeSymbols.h"
#include "Ui/Chrome/ChromeMetrics.h"
#include "Ui/Chrome/DriveWidget.h"
#include "Ui/Dialogs/AttributionsText.h"
#include "Shell/CpuManager.h"
#include "Shell/DiskManager.h"
#include "Shell/MachineManager.h"
#include "CassoExplorer/Model/KnownFolderStore.h"
#include "CassoExplorer/Model/LaunchCommand.h"
#include "Config/Win32FileSystem.h"
#include "Core/LongPath.h"
#include "Core/PathResolver.h"
#include "Seams/Win32ProcessLauncher.h"
#include "Ui/Chrome/TapeDeckWidget.h"





//  A command's case in a handler's switch. While IsHandled probes, the case
//  returns before its body, so a command with a case is found without
//  running it. In a group of labels with one body, write the macro for the
//  last label only and plain case labels for the others, so no statement
//  falls through into the next label.
#define COMMAND_CASE(id)  case id: if (m_isProbing) { return true; }





////////////////////////////////////////////////////////////////////////////////
//
//  File-scope helpers
//
//  Error-message plumbing shared by the command handlers: turning an HRESULT
//  or a spool result into something a dialog can show.
//
//  Every user-facing failure in this file is reported as a friendly sentence
//  plus a technical trailer. The sentence tells the user what went wrong; the
//  trailer carries the raw code and the OS text, which is what actually
//  survives being pasted into a bug report. Neither alone is enough -- a bare
//  hex code is useless to the user, and a friendly sentence is useless to
//  whoever has to fix it.
//
//  A Win32-wrapped HRESULT is unwrapped before lookup, so a code produced by
//  HRESULT_FROM_WIN32 resolves to its GetLastError text rather than to
//  nothing. Codes the system has no message for degrade to just the hex, which
//  is still the useful half.
//
////////////////////////////////////////////////////////////////////////////////

using namespace ChromeMetrics;

// Turn a failure HRESULT into a "0xXXXXXXXX -- <system text>" detail line for
// the error dialog: the friendly sentence is for humans; this trailer is the
// hr + OS message for nerds (and bug reports). A Win32-wrapped code
// (HRESULT_FROM_WIN32) resolves to its GetLastError text; other HRESULTs
// resolve where the system has a message and degrade to just the hex code.
std::wstring  WindowCommandManager::FormatSystemError (HRESULT hr)
{
    LPWSTR         text   = nullptr;



    std::wstring   detail = std::format (L"0x{:08X}", (uint32_t) hr);
    DWORD          code   = (HRESULT_FACILITY (hr) == FACILITY_WIN32)
                                ? (DWORD) HRESULT_CODE (hr)
                                : (DWORD) hr;

    DWORD  n = FormatMessageW (
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, code, MAKELANGID (LANG_NEUTRAL, SUBLANG_DEFAULT),
        (LPWSTR) &text, 0, nullptr);

    if (n != 0 && text != nullptr)
    {
        std::wstring   sys (text);

        // Trim the trailing ". \r\n" the system appends.
        while (!sys.empty() &&
               (sys.back() == L'\r' || sys.back() == L'\n' || sys.back() == L'.' || sys.back() == L' '))
        {
            sys.pop_back();
        }

        if (!sys.empty()) { detail += L" -- " + sys; }
    }

    if (text != nullptr) { LocalFree (text); }

    return detail;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WindowCommandManager
//
////////////////////////////////////////////////////////////////////////////////

WindowCommandManager::WindowCommandManager (EmulatorShell & shell)
    : m_shell (shell)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandleCommand
//
//  Public command-pump entry point. Used by the MainMenu so click
//  routing from the chrome funnels through the same dispatch path as
//  a Win32 menu pick. Intentionally a thin wrapper -- OnCommand owns
//  the real id-range demux.
//
////////////////////////////////////////////////////////////////////////////////

void WindowCommandManager::HandleCommand (WORD commandId)
{
    OnCommand (m_shell.m_hwnd, (int) commandId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCommandRoute
//
//  The handler a WM_COMMAND id goes to, or None for an id OnCommand drops.
//
//  Routing is by RANGE, not by a per-id table, which is why the IDM_ values
//  in the resource header are grouped and contiguous per menu: adding a
//  command to an existing menu needs only an id inside that menu's span and a
//  case in its handler, with nothing to update here.
//
//  The ids listed individually are outside their menu's span -- the Disk and
//  View commands added after the span filled, the printer toolbar actions and
//  the two async print-result notifications the worker posts back. A new id
//  outside every branch is dropped in SILENCE -- the menu item paints, the
//  accelerator fires, and nothing happens -- so ChromeCommandRoutingTests fail
//  on any command table id that routes to None.
//
////////////////////////////////////////////////////////////////////////////////

WindowCommandRoute WindowCommandManager::GetCommandRoute (int id)
{
    WindowCommandRoute  route = WindowCommandRoute::None;



    if      (id >= IDM_EDIT_COPY_TEXT && id <= IDM_EDIT_PASTE)              { route = WindowCommandRoute::Edit; }
    else if (id >= IDM_FILE_OPEN      && id <= IDM_FILE_EXIT)               { route = WindowCommandRoute::File; }
    else if (id == IDM_FILE_SAVE_STATE || id == IDM_FILE_LOAD_STATE)        { route = WindowCommandRoute::File; }
    else if (id >= IDM_MACHINE_REBOOT && id <= IDM_MACHINE_ARROWS_PADDLE)   { route = WindowCommandRoute::Machine; }
    else if (id == IDM_MACHINE_RESET_KEY)                                   { route = WindowCommandRoute::Machine; }
    else if (id >= IDM_DISK_INSERT1   && id <= IDM_DISK_WP2)                { route = WindowCommandRoute::Disk; }
    else if (id == IDM_DISK_SALVAGE1  || id == IDM_DISK_SALVAGE2)           { route = WindowCommandRoute::Disk; }
    else if (id == IDM_DISK_OPEN_CASSO_EXPLORER)                            { route = WindowCommandRoute::Disk; }
    else if (id == IDM_DISK_INSPECT1  || id == IDM_DISK_INSPECT2)           { route = WindowCommandRoute::Disk; }
    else if (id == IDM_DISK_THUMBNAIL1 || id == IDM_DISK_THUMBNAIL2)        { route = WindowCommandRoute::Disk; }
    else if (id >= IDM_DISK_INSERT3   && id <= IDM_DISK_THUMBNAIL4)         { route = WindowCommandRoute::Disk; }
    else if (id >= IDM_TAPE_INSERT    && id <= IDM_TAPE_FASTFORWARD)        { route = WindowCommandRoute::Disk; }
    else if (id == IDM_STORAGE_DRIVE2 || id == IDM_STORAGE_RECORDER)        { route = WindowCommandRoute::Disk; }
    else if (id == IDM_STORAGE_ATTACH_APPLE35 || id == IDM_STORAGE_ATTACH_FLOPPY) { route = WindowCommandRoute::Disk; }
    else if (id >= IDM_VIEW_COLOR     && id <= IDM_VIEW_SETTINGS)           { route = WindowCommandRoute::View; }
    else if (id == IDM_VIEW_DRIVE_STRIP)                                   { route = WindowCommandRoute::View; }
    else if (id == IDM_VIEW_AUTOHIDE_DRIVES)                               { route = WindowCommandRoute::View; }
    else if (id == IDM_VIEW_STATUS_BAR)                                    { route = WindowCommandRoute::View; }
    else if (id == IDM_VIEW_MONITOR_FRAME || id == IDM_VIEW_SWITCH_BAR)    { route = WindowCommandRoute::View; }
    else if (id == IDM_VIEW_APPLE3_CASE)                                   { route = WindowCommandRoute::View; }
    else if (id == IDM_VIEW_FLOPPIES_ON_DESK || id == IDM_VIEW_HARD_DISKS_ON_DESK) { route = WindowCommandRoute::View; }
    else if (id == IDM_VIEW_RECORDER_ON_DESK)                              { route = WindowCommandRoute::View; }
    else if (id == IDM_VIEW_ZOOM_IN || id == IDM_VIEW_ZOOM_OUT)            { route = WindowCommandRoute::View; }
    else if (id == IDM_VIEW_FLOPPY_PAIR_BESIDE)                            { route = WindowCommandRoute::View; }
    else if (id == IDM_VIEW_FRAME_RATE)                                    { route = WindowCommandRoute::View; }
    else if (id == IDM_VIEW_SCENE_VIEW)                                    { route = WindowCommandRoute::View; }
    else if (id == IDM_VIEW_DEBUGGER)                                      { route = WindowCommandRoute::View; }
    else if (id == IDM_DEBUG_RESTART)                                      { route = WindowCommandRoute::View; }
    else if (id == IDM_VIEW_CONTROLLER_SETTINGS)                           { route = WindowCommandRoute::View; }
    else if (id == IDM_VIEW_CRT_SETTINGS)                                  { route = WindowCommandRoute::View; }
    else if (id == IDM_DEBUG_SAVE_TRACE)                                   { route = WindowCommandRoute::Machine; }
    else if (id == IDM_PRINTER_DISCARD)                                    { route = WindowCommandRoute::Printer; }
    else if (id == IDM_PRINTER_COPY)                                       { route = WindowCommandRoute::Printer; }
    else if (id == IDM_PRINTER_PRINT)                                      { route = WindowCommandRoute::Printer; }
    else if (id == IDM_PRINTER_SAVEAS)                                     { route = WindowCommandRoute::Printer; }
    else if (id == IDM_PRINTER_MODERN_SENT)                                { route = WindowCommandRoute::PrinterModernSent; }
    else if (id == IDM_PRINTER_MODERN_FAILED)                              { route = WindowCommandRoute::PrinterModernFailed; }
    else if (id == IDM_PRINTER_PREVIEW)                                    { route = WindowCommandRoute::PrinterPreview; }
    else if (id >= IDM_HELP_KEYMAP    && id <= IDM_HELP_ABOUT)              { route = WindowCommandRoute::Help; }
    else if (id == IDM_DRIVE_EXTERNAL_CONNECT ||
             id == IDM_DRIVE_EXTERNAL_DISCONNECT)                          { route = WindowCommandRoute::ExternalDrive; }
    else if (id == IDM_MOUSE_CONNECT ||
             id == IDM_MOUSE_DISCONNECT)                                   { route = WindowCommandRoute::MouseConnect; }

    return route;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnCommand
//
//  Routes a WM_COMMAND id to the handler GetCommandRoute picks.
//
//  Always returns false: the shell reports every command as not fully handled
//  so default processing still runs. The return is not a "was it recognized"
//  signal, and an unrecognized id is silently ignored rather than asserted,
//  since WM_COMMAND also carries ids from system menus and accelerators.
//
////////////////////////////////////////////////////////////////////////////////

bool WindowCommandManager::OnCommand (HWND hwnd, int id)
{
    UNREFERENCED_PARAMETER (hwnd);

    (void) Dispatch (id);

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsHandled
//
//  Whether the command's route leads to a handler with a case for it. The
//  probe returns from the case before its body, so nothing runs.
//
////////////////////////////////////////////////////////////////////////////////

bool WindowCommandManager::IsHandled (int id)
{
    bool  handled = false;



    m_isProbing = true;
    handled     = Dispatch (id);
    m_isProbing = false;

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Dispatch
//
//  Runs the command's handler. The printer, external drive and mouse routes
//  each have one handler for every id routed to them, so a probe of those
//  routes ends at the route.
//
////////////////////////////////////////////////////////////////////////////////

bool WindowCommandManager::Dispatch (int id)
{
    WindowCommandRoute  route   = GetCommandRoute (id);
    bool                handled = false;



    switch (route)
    {
        case WindowCommandRoute::File:    handled = OnFileCommand    (id); break;
        case WindowCommandRoute::Edit:    handled = OnEditCommand    (id); break;
        case WindowCommandRoute::Machine: handled = OnMachineCommand (id); break;
        case WindowCommandRoute::Disk:    handled = OnDiskCommand    (id); break;
        case WindowCommandRoute::View:    handled = OnViewCommand    (id); break;
        case WindowCommandRoute::Help:    handled = OnHelpCommand    (id); break;
        case WindowCommandRoute::None:                                     break;

        default:
        {
            handled = true;

            if (m_isProbing)
            {
                break;
            }

            switch (route)
            {
                case WindowCommandRoute::Printer:             m_shell.m_printer->OnPrinterCommand (id);       break;
                case WindowCommandRoute::PrinterPreview:      m_shell.m_printer->ShowPrinterPanel();          break;
                case WindowCommandRoute::PrinterModernSent:   m_shell.m_printer->OnModernPrintResult (true);  break;
                case WindowCommandRoute::PrinterModernFailed: m_shell.m_printer->OnModernPrintResult (false); break;
                case WindowCommandRoute::ExternalDrive:       OnExternalDriveCommand (id);                    break;
                case WindowCommandRoute::MouseConnect:        OnMouseConnectCommand (id);                     break;
                default:                                                                                      break;
            }

            break;
        }
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnExternalDriveCommand
//
//  //c optional external drive: reveal/hide the second drive-mount widget
//  (m_driveChrome[1]). Runs on the UI thread -- it relays the chrome (menu
//  bar + drive band), which asserts UI-thread affinity -- so it is reached
//  via PostMessage(WM_COMMAND) from the settings apply sink, not the CPU
//  command queue. Disk presence is unchanged (the //c keeps its built-in
//  controller), so ReflowChromeForMachineChange does no window resize -- it
//  just re-lays the widgets + hit-test map, where ShouldShowExternalDrive()
//  gates the second widget.
//
////////////////////////////////////////////////////////////////////////////////

void WindowCommandManager::OnMouseConnectCommand (int id)
{
    // //c mouse peripheral connect/disconnect. No chrome change;
    // just the state gate. Disconnecting while Mouse mode is active drops
    // the mapping to Off so the mode never points at an unplugged device.
    bool  connected = (id == IDM_MOUSE_CONNECT);



    if (connected != m_shell.m_input->IsMouseConnected())
    {
        m_shell.m_input->SetMouseConnected (connected);

        if (!connected && m_shell.m_input->GetPointerMode() == InputMappingMode::Mouse)
        {
            // Drops Mouse mode; SetPointerMapping re-syncs the selector as a
            // side effect (SyncInputModeUi -> SyncSelectorState).
            m_shell.m_input->SetPointerMapping (InputMappingMode::Off);
        }
        else
        {
            // Availability changed with no mode change (reconnect, or a
            // disconnect while not in Mouse mode): refresh the selector so
            // the Mouse segment reappears / disappears -- SetState flips the
            // availability flag and the toolbar rebuilds the 2<->3 segment
            // geometry + hit map. UI-thread routed (posted WM_COMMAND).
            m_shell.m_input->GetControllers().SyncPaddleSourceList();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnExternalDriveCommand
//
////////////////////////////////////////////////////////////////////////////////

void WindowCommandManager::OnExternalDriveCommand (int id)
{
    bool  connected = (id == IDM_DRIVE_EXTERNAL_CONNECT);
    bool  fChanged  = false;



    {
        // A machine switch rewrites the running config under the exclusive
        // side of this lock, so the flag and the config change only under
        // the shared side. While a switch has it, the command is posted again
        // for the next pass of the message loop.
        std::shared_lock<std::shared_mutex>  lifetime (m_shell.m_machine.GetLifetimeLock(), std::try_to_lock);

        if (!lifetime.owns_lock())
        {
            PostMessageW (m_shell.m_hwnd, WM_COMMAND, MAKEWPARAM (id, 0), 0);
            return;
        }

        if (connected != m_shell.m_disks->IsExternalDriveConnected())
        {
            m_shell.m_disks->SetExternalDriveConnected (connected);
            fChanged = true;
        }

        // A carded machine's answer is in the card's second connector, so the
        // RUNNING config has to move too -- ShouldShowExternalDrive reads the
        // attached count from there for anything that is not a //c, and would
        // otherwise keep reporting the old one however the flag above is set.
        if (m_shell.m_machine.GetConfig().SetDiskIiPortAttached (1, connected))
        {
            fChanged = true;
        }
    }

    if (m_shell.m_machine.GetConfig().SetDiskPortAttached (connected))
    {
        fChanged = true;
    }

    m_shell.m_machine.GetDiskStore().SetDriveAttached (6, 1, m_shell.m_machine.GetConfig().IsDiskDriveAttached (6, 1));

    if (!fChanged)
    {
        return;
    }

    m_shell.RefreshMachineChromeFacts();

    // A detached drive cannot still be holding a disk. Ejecting flushes it
    // through DiskImageStore, so pulling the drive does not quietly strand
    // unwritten changes in an image the user can no longer reach -- and it
    // routes through the CPU command queue like every other eject, rather
    // than tearing state out from under the running machine.
    if (!connected && m_shell.m_disks->GetManager() != nullptr)
    {
        m_shell.m_drivePickers->Close (DriveAddress { 6, 1, false });
        m_shell.m_disks->GetManager()->Eject (6, 1);
    }

    m_shell.m_chrome->ReflowChromeForMachineChange();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnFileCommand
//
////////////////////////////////////////////////////////////////////////////////

bool WindowCommandManager::OnFileCommand (int id)
{
    switch (id)
    {
        COMMAND_CASE (IDM_FILE_OPEN)
        {
            m_shell.ShowMachinePicker();
            break;
        }

        COMMAND_CASE (IDM_FILE_SAVE_STATE)
        {
            m_shell.ShowSaveStateDialog();
            break;
        }

        COMMAND_CASE (IDM_FILE_LOAD_STATE)
        {
            m_shell.ShowLoadStateDialog();
            break;
        }

        // Through WM_CLOSE like every other way out, so the automatic state's
        // prompt runs for this one too.
        COMMAND_CASE (IDM_FILE_EXIT)
        {
            PostMessageW (m_shell.m_hwnd, WM_CLOSE, 0, 0);
            break;
        }
    }

    return !m_isProbing;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnEditCommand
//
////////////////////////////////////////////////////////////////////////////////

bool WindowCommandManager::OnEditCommand (int id)
{
    switch (id)
    {
        COMMAND_CASE (IDM_EDIT_COPY_TEXT)
        {
            // Main RAM comes in only where an MMU banks it: there the bus may
            // be serving aux at the text page.
            m_shell.m_clipboardManager->CopyScreenText (m_shell.m_hwnd, m_shell.GetMainRamBuffer(), m_shell.GetAuxRamBuffer(), m_shell.GetApple3Video());
            break;
        }

        COMMAND_CASE (IDM_EDIT_COPY_SCREENSHOT)
        {
            m_shell.m_renderer->TakeScreenshot();
            break;
        }

        COMMAND_CASE (IDM_EDIT_PASTE)
        {
            m_shell.m_input->PasteClipboardText();
            break;
        }
    }

    return !m_isProbing;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetMachineRestart
//
//  The toolbar's Reboot, Ctrl+Alt+R and the debugger's Reboot all send
//  IDM_MACHINE_REBOOT here. Memory, cards and disks survive a reboot.
//
////////////////////////////////////////////////////////////////////////////////

MachineRestart WindowCommandManager::GetMachineRestart (int id)
{
    switch (id)
    {
        case IDM_MACHINE_RESET:      return MachineRestart::Reset;
        case IDM_MACHINE_REBOOT:     return MachineRestart::Reboot;
        case IDM_MACHINE_POWERCYCLE: return MachineRestart::PowerCycle;
        default:                     return MachineRestart::None;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnMachineCommand
//
//  The Machine menu: reset, power cycle, pause, step, speed, and the input
//  mapping toggles.
//
//  These commands do NOT all reach the CPU the same way, and the difference is
//  what to understand here.
//
//  Reset and power cycle are POSTED to the CPU thread's queue, because they
//  mutate device state the CPU thread is actively using and must land between
//  instructions rather than mid-execution.
//
//  Step is posted too, and only while paused. A paused CPU thread still
//  drains its queue: a posted command wakes it from the pause wait without
//  resuming the machine, so the step runs on the CPU thread, between
//  instructions, like every other command that touches the machine.
//
//  Speed and pause are plain CpuManager calls -- flags the CPU thread reads,
//  the pause one before every instruction -- so they need no marshalling at
//  all. A pause then waits, briefly, for the CPU thread to park.
//
////////////////////////////////////////////////////////////////////////////////

bool WindowCommandManager::OnMachineCommand (int id)
{
    switch (id)
    {
        case IDM_MACHINE_RESET:
        case IDM_MACHINE_REBOOT:
        COMMAND_CASE (IDM_MACHINE_POWERCYCLE)
        {
            MachineRestart  restart  = GetMachineRestart (id);
            bool            isPosted = false;

            if (restart == MachineRestart::Reset)
            {
                isPosted = m_shell.RequestReset();
            }
            else if (restart == MachineRestart::Reboot)
            {
                isPosted = m_shell.PostCommand (static_cast<WORD> (id));
            }
            else
            {
                m_shell.RequestPowerCycle();
                isPosted = true;
            }

            //  A restart runs the machine: a paused CPU thread drains its
            //  queue, so the restart is done before the machine resumes. After
            //  a No to the question about discarding history there is no
            //  restart, and a paused machine stays paused.
            if (isPosted && m_shell.m_cpuManager.IsPaused())
            {
                OnMachineCommand (IDM_MACHINE_PAUSE);
            }

            break;
        }

        //  F12 alone resets a ][ or ][ plus, raises an NMI on an Apple ///,
        //  and does nothing on the others. Only a reset runs a paused
        //  machine. During a machine switch the key is dropped, since the
        //  switch replaces the keyboard.
        COMMAND_CASE (IDM_MACHINE_RESET_KEY)
        {
            std::shared_lock<std::shared_mutex>  lifetime (m_shell.m_machine.GetLifetimeLock(), std::try_to_lock);
            bool                                 isUsed   = lifetime.owns_lock() && m_shell.m_machine.DoesResetKeyWorkAlone();
            bool                                 isReset  = isUsed && !m_shell.m_machine.DoesResetNeedControl();
            bool                                 isPosted = false;



            if (!isUsed)
            {
                break;
            }

            lifetime.unlock();
            isPosted = m_shell.PostCommand (static_cast<WORD> (id));

            if (isPosted && isReset && m_shell.m_cpuManager.IsPaused())
            {
                OnMachineCommand (IDM_MACHINE_PAUSE);
            }

            break;
        }

        COMMAND_CASE (IDM_MACHINE_PAUSE)
        {
            constexpr std::chrono::milliseconds  kParkWait { 100 };
            bool                                 isParked  = false;



            m_shell.m_cpuManager.TogglePaused();

            // The pause is acted on before anything reports it: the CPU thread
            // stops the machine on the next instruction boundary and parks.
            // The wait is bounded: the thread may first be busy with a long
            // command, and the UI waits a moment for it rather than hanging.
            if (m_shell.m_cpuManager.IsPaused())
            {
                isParked = m_shell.m_cpuManager.TryWaitUntilParked (kParkWait);
                IGNORE_RETURN_VALUE (isParked, false);
            }

            // An attached debugger hears about it on the CPU thread, where the
            // session and any run in progress live.
            m_shell.m_cpuManager.PostCommand (IDM_DEBUG_PAUSE_CHANGED,
                                              [isPaused = m_shell.m_cpuManager.IsPaused()] (IDebugCommandTarget & target) { target.NotifyDebugPauseChanged (isPaused); });

            m_shell.m_window->UpdateWindowTitle();
            break;
        }

        COMMAND_CASE (IDM_DEBUG_SAVE_TRACE)
        {
            // The ring belongs to the CPU thread, and pausing only sets a
            // flag, so the write is queued to run there between slices.
            if (m_shell.IsTracing())
            {
                m_shell.PostCommand (static_cast<WORD> (id));
            }
            else
            {
                m_shell.m_chrome->PostNotice (L"Start Casso with --trace to record a CPU trace.");
            }

            break;
        }

        COMMAND_CASE (IDM_MACHINE_STEP)
        {
            if (! m_shell.m_cpuManager.IsPaused())
            {
                break;
            }

            // The step runs on the CPU thread, where the machine always runs.
            // A paused CPU thread still drains its queue, so it arrives.
            m_shell.PostCommand (static_cast<WORD> (id));
            break;
        }

        COMMAND_CASE (IDM_MACHINE_SPEED_1X)
        {
            m_shell.m_cpuManager.SetSpeedMode (SpeedMode::Authentic, SpeedChooser::User);
            break;
        }

        COMMAND_CASE (IDM_MACHINE_SPEED_2X)
        {
            m_shell.m_cpuManager.SetSpeedMode (SpeedMode::Double, SpeedChooser::User);
            break;
        }

        COMMAND_CASE (IDM_MACHINE_SPEED_MAX)
        {
            m_shell.m_cpuManager.SetSpeedMode (SpeedMode::Maximum, SpeedChooser::User);
            break;
        }

        COMMAND_CASE (IDM_MACHINE_INFO)
        {
            DialogDefinition  def;

            std::wstring info = std::format (
                L"Machine: {}\n"
                L"CPU: {}\n"
                L"Clock speed: {} Hz\n"
                L"Memory regions: {}\n"
                L"Devices: {}",
                std::wstring (m_shell.m_machine.GetConfig().name.begin(), m_shell.m_machine.GetConfig().name.end()),
                std::wstring (m_shell.m_machine.GetConfig().cpu.begin(), m_shell.m_machine.GetConfig().cpu.end()),
                m_shell.m_machine.GetConfig().clockSpeed,
                (m_shell.m_machine.GetConfig().ram.size() + 1 + m_shell.m_machine.GetConfig().slots.size()),
                (m_shell.m_machine.GetConfig().internalDevices.size() + m_shell.m_machine.GetConfig().slots.size()));

            def = {};
            def.title = L"Machine info";
            def.icon  = DialogIcon::Info;
            def.body.push_back ({ info, false, L"" });
            def.buttons.push_back ({ L"OK", 0, true, true });
            (void) m_shell.ShowModalDialog (def);
            break;
        }

        COMMAND_CASE (IDM_MACHINE_ARROWS_JOYSTICK)
        {
            m_shell.m_input->ToggleInputMappingMode (InputMappingMode::Joystick);
            break;
        }

        COMMAND_CASE (IDM_MACHINE_ARROWS_PADDLE)
        {
            m_shell.m_input->ToggleInputMappingMode (InputMappingMode::Paddle);
            break;
        }
    }

    return !m_isProbing;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnViewCommand
//
//  The View menu: monitor color, fullscreen, zoom, reset window size, the debug
//  panels, and Settings.
//
//  Color mode is stored with release ordering because the CPU thread reads it
//  while rendering; everything else here is UI-thread-only.
//
//  Reset-size is the substantial case. The new window size is derived by
//  MEASURING the current window's non-client overhead -- window rect minus
//  client rect -- rather than computing it with AdjustWindowRectExForDpi. The
//  custom WM_NCCALCSIZE handler does not match the stock calculation, so the
//  theoretical path landed on a wrong size and needed a follow-up correction,
//  which was visible as a jitter on every Ctrl+0. Neither style nor DPI change
//  between the measurement and the SetWindowPos, so the measured overhead is a
//  stable input and the window lands right the first time.
//
//  The target client area comes from GetClientSizeForFramebufferPx, which owns
//  the framebuffer scaling policy for the whole shell, so this command cannot
//  disagree with what a normal resize would produce.
//
//  Reset-view resets the SIZE and the scene pose, never the position: the
//  window stays exactly where the user put it. Sizing it around a fixed
//  top-left also keeps the caption where the pointer already is, so the fit
//  to the work area below is about the size alone. It is a no-op while
//  fullscreen, where the size is not the window's to choose.
//
////////////////////////////////////////////////////////////////////////////////

bool WindowCommandManager::OnViewCommand (int id)
{
    switch (id)
    {
        COMMAND_CASE (IDM_VIEW_COLOR)
        {
            m_shell.m_renderer->SetColorMode (ColorMode::Color);
            break;
        }

        COMMAND_CASE (IDM_VIEW_GREEN)
        {
            m_shell.m_renderer->SetColorMode (ColorMode::GreenMono);
            break;
        }

        COMMAND_CASE (IDM_VIEW_AMBER)
        {
            m_shell.m_renderer->SetColorMode (ColorMode::AmberMono);
            break;
        }

        COMMAND_CASE (IDM_VIEW_WHITE)
        {
            m_shell.m_renderer->SetColorMode (ColorMode::WhiteMono);
            break;
        }

        COMMAND_CASE (IDM_VIEW_FULLSCREEN)
        {
            RECT  rcClient = {};

            m_shell.m_renderer->GetD3D().ToggleFullscreen (m_shell.m_hwnd);

            // The transition's WM_SIZE runs while the fullscreen flag is
            // deliberately still held (placement persistence), so the layout
            // it triggered used the OLD presentation. Re-run it now that the
            // flag reflects the final state -- the desk scene's fullscreen
            // branch keys off it.
            if (m_shell.m_hwnd != nullptr && GetClientRect (m_shell.m_hwnd, &rcClient))
            {
                (void) m_shell.OnSize ((UINT) (rcClient.right - rcClient.left),
                                       (UINT) (rcClient.bottom - rcClient.top));
                m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
            }

            break;
        }

        COMMAND_CASE (IDM_VIEW_FRAME_RATE)
        {
            // Persisted, so the choice outlives the session in either build.
            m_shell.m_settings->GetPrefs().showFrameRate = !m_shell.m_settings->GetPrefs().showFrameRate;
            m_shell.m_settings->SaveGlobalPrefs();
            break;
        }

        COMMAND_CASE (IDM_VIEW_SCENE_VIEW)
        {
            m_shell.m_settings->GetPrefs().showSceneView = !m_shell.m_settings->GetPrefs().showSceneView;
            m_shell.m_settings->SaveGlobalPrefs();
            break;
        }

        // The setter posts the Ctrl+0 reset.
        COMMAND_CASE (IDM_VIEW_AUTOHIDE_DRIVES)
        {
            m_shell.m_chrome->SetAutoHideDrives (!m_shell.m_settings->GetPrefs().autoHideDrives);
            break;
        }

        // The picture shrinks or grows by the bar's height. The window size
        // is the same, as for a notice.
        COMMAND_CASE (IDM_VIEW_STATUS_BAR)
        {
            m_shell.m_settings->GetPrefs().showStatusBar = !m_shell.m_settings->GetPrefs().showStatusBar;
            m_shell.m_settings->SaveGlobalPrefs();
            m_shell.m_chrome->ReflowChromeForChangeBand();
            break;
        }

        // The setter posts the Ctrl+0 reset.
        COMMAND_CASE (IDM_VIEW_MONITOR_FRAME)
        {
            m_shell.m_chrome->SetCrtMonitorEnabled (!m_shell.m_settings->GetPrefs().crtMonitor);
            break;
        }

        COMMAND_CASE (IDM_VIEW_APPLE3_CASE)
        {
            m_shell.m_scene->ToggleApple3Case();
            OnViewCommand (IDM_VIEW_RESET_SIZE);
            break;
        }

        // The picture grows or shrinks by the bar's height, as for the status
        // bar.
        COMMAND_CASE (IDM_VIEW_SWITCH_BAR)
        {
            m_shell.m_chrome->SetSwitchBarShown (!m_shell.m_settings->GetPrefs().showSwitchBar);
            break;
        }

        case IDM_VIEW_FLOPPIES_ON_DESK:
        COMMAND_CASE (IDM_VIEW_HARD_DISKS_ON_DESK)
        {
            // A move changes what the scene has to fit, so the view and the
            // window are reset as Ctrl+0 resets them.
            m_shell.m_scene->ToggleClassOnDesk ((id == IDM_VIEW_FLOPPIES_ON_DESK) ? DeskDriveClass::Floppy : DeskDriveClass::HardDisk);
            OnViewCommand (IDM_VIEW_RESET_SIZE);
            break;
        }

        COMMAND_CASE (IDM_VIEW_RECORDER_ON_DESK)
        {
            m_shell.m_scene->ToggleRecorderOnDesk();
            OnViewCommand (IDM_VIEW_RESET_SIZE);
            break;
        }

        COMMAND_CASE (IDM_VIEW_FLOPPY_PAIR_BESIDE)
        {
            m_shell.m_scene->ToggleFloppyPairBeside();
            OnViewCommand (IDM_VIEW_RESET_SIZE);
            break;
        }

        COMMAND_CASE (IDM_VIEW_RESET_SIZE)
        {
            // One key puts everything back: the machine faces front at its
            // default zoom, and the window goes to 100%. Splitting these
            // across two chords asked the user to know which of the two
            // ways a view can be off was the one they were looking at.
            //
            // Outside the fullscreen guard because a fullscreen window has
            // no size to reset but the scene can still be turned around.
            // Harmless where no scene exists: ResetSceneView returns early
            // at identity, which a themeless scene never leaves.
            m_shell.m_scene->ResetSceneView();

            if (!m_shell.m_renderer->GetD3D().IsFullscreen())
            {
                ResizeClientUntilSettled ([this] (SIZE & outTarget)
                {
                    outTarget = m_shell.m_window->GetClientSizeForFramebufferPx (kFramebufferWidthPx, kFramebufferHeightPx);
                    return true;
                });
            }

            break;
        }

        COMMAND_CASE (IDM_VIEW_ZOOM_IN)
        {
            ZoomWindow (kZoomStepPercent);
            break;
        }

        COMMAND_CASE (IDM_VIEW_ZOOM_OUT)
        {
            ZoomWindow (-kZoomStepPercent);
            break;
        }

        COMMAND_CASE (IDM_VIEW_DEBUGGER)
        {
            m_shell.m_debugger->OpenDebuggerWindow();
            break;
        }

        case IDM_VIEW_DISK2_LOG:
        COMMAND_CASE (IDM_VIEW_INPUT_LOG)
        {
            m_shell.m_debugger->OpenDebuggerLog ((id == IDM_VIEW_DISK2_LOG) ? DebugLogKind::Disk : DebugLogKind::Input);
            break;
        }

        COMMAND_CASE (IDM_DEBUG_RESTART)
        {
            // Both go to the CPU queue in order: the channel opens, which
            // starts the call-stack recorder, before the power cycle runs.
            m_shell.m_debugger->OpenDebuggerWindow();
            m_shell.PostCommand (IDM_MACHINE_POWERCYCLE);
            break;
        }

        COMMAND_CASE (IDM_VIEW_SETTINGS)
        {
            m_shell.m_settings->OpenSettings();
            break;
        }

        COMMAND_CASE (IDM_VIEW_CONTROLLER_SETTINGS)
        {
            m_shell.m_settings->OpenSettings (true);
            break;
        }

        COMMAND_CASE (IDM_VIEW_CRT_SETTINGS)
        {
            m_shell.m_settings->OpenCrtSettings();
            break;
        }

        COMMAND_CASE (IDM_VIEW_DRIVE_STRIP)
        {
            // Only meaningful while the drives are auto-hidden, in fullscreen
            // or with auto-hide on; the FSM consumes the edge on its next tick
            // (releasing the guest's pointer capture if it has one). Otherwise
            // the drives are already on screen.
            if (m_shell.AreDrivesAutoHidden())
            {
                m_shell.m_scene->RequestStripHotkey();
                m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
            }

            break;
        }
    }

    return !m_isProbing;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryGetZoomGeometry
//
//  The picture's size at 100%, the chrome around it, and the current zoom.
//  The chrome bands around the picture are a fixed size, so only the picture
//  is scaled. The difference between the client sizes for the framebuffer
//  and twice the framebuffer is the size of the picture, and the rest is
//  chrome. Those sizes are measured without widening the window to the drive
//  row, which would make the two widths equal. The picture keeps its aspect
//  ratio, so the zoom is the smaller of the zooms its width and height allow.
//  False while fullscreen.
//
////////////////////////////////////////////////////////////////////////////////

bool WindowCommandManager::TryGetZoomGeometry (ZoomGeometry & out)
{
    RECT  rcClient      = {};
    SIZE  fullClient    = {};
    SIZE  doubleClient  = {};
    bool  hasClientRect = false;
    bool  isFullscreen  = m_shell.m_renderer->GetD3D().IsFullscreen();



    if (!isFullscreen && m_shell.m_hwnd != nullptr)
    {
        hasClientRect = GetClientRect (m_shell.m_hwnd, &rcClient) != FALSE;
    }

    if (!hasClientRect)
    {
        return false;
    }

    fullClient       = m_shell.m_window->GetClientSizeForFramebufferPx (kFramebufferWidthPx,     kFramebufferHeightPx,     false);
    doubleClient     = m_shell.m_window->GetClientSizeForFramebufferPx (kFramebufferWidthPx * 2, kFramebufferHeightPx * 2, false);
    out.framebufferW = (int) (doubleClient.cx - fullClient.cx);
    out.framebufferH = (int) (doubleClient.cy - fullClient.cy);
    out.insetW       = (int) fullClient.cx - out.framebufferW;
    out.insetH       = (int) fullClient.cy - out.framebufferH;

    if (out.framebufferW <= 0 || out.framebufferH <= 0)
    {
        return false;
    }

    out.percent = std::min (MulDiv (rcClient.right - rcClient.left - out.insetW, kFullZoomPercent, out.framebufferW),
                            MulDiv (rcClient.bottom - rcClient.top - out.insetH, kFullZoomPercent, out.framebufferH));

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetZoomPercent
//
//  The window's zoom, rounded to a whole percent; 100 while fullscreen.
//
////////////////////////////////////////////////////////////////////////////////

int WindowCommandManager::GetZoomPercent()
{
    ZoomGeometry  geometry;



    return TryGetZoomGeometry (geometry) ? geometry.percent : kFullZoomPercent;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetZoomPercent
//
//  Sizes the window so the picture is at `percent` of its 100% size, clamped
//  to the zoom range. A size below the window's minimum is skipped, since
//  the minimum would change the aspect ratio. A no-op while fullscreen.
//
////////////////////////////////////////////////////////////////////////////////

void WindowCommandManager::SetZoomPercent (int percent)
{
    int  target = std::clamp (percent, kMinZoomPercent, kMaxZoomPercent);



    ResizeClientUntilSettled ([this, target] (SIZE & outTarget)
    {
        ZoomGeometry  geometry;
        bool          hasTarget = TryGetZoomGeometry (geometry);



        if (hasTarget)
        {
            outTarget.cx = geometry.insetW + MulDiv (geometry.framebufferW, target, kFullZoomPercent);
            outTarget.cy = geometry.insetH + MulDiv (geometry.framebufferH, target, kFullZoomPercent);
            hasTarget    = !IsBelowMinimumClient (outTarget);
        }

        return hasTarget;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResizeClientUntilSettled
//
//  The chrome around the picture is laid out for the window's width: the
//  toolbar and the drive bar change height as the window narrows. A target
//  worked out at one width is a little off at another, so the target is
//  worked out again at the new size, and the window resized again, until it
//  holds. getTarget returns false when there is no size to go to.
//
////////////////////////////////////////////////////////////////////////////////

void WindowCommandManager::ResizeClientUntilSettled (const std::function<bool (SIZE & outTarget)> & getTarget)
{
    SIZE  target    = {};
    RECT  client    = {};
    bool  isSettled = false;



    for (int pass = 0; pass < kMaxResizePasses && !isSettled; pass++)
    {
        if (!getTarget (target))
        {
            break;
        }

        isSettled = GetClientRect (m_shell.m_hwnd, &client) &&
                    client.right - client.left == target.cx && client.bottom - client.top == target.cy;

        if (!isSettled)
        {
            SetWindowClientSize ((int) target.cx, (int) target.cy);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZoomWindow
//
//  Grows or shrinks the window by stepPercent of its 100% size. The current
//  zoom is snapped to the nearest step first, so repeated presses land on
//  70, 80, 90, ... even after a manual resize.
//
////////////////////////////////////////////////////////////////////////////////

void WindowCommandManager::ZoomWindow (int stepPercent)
{
    ZoomGeometry  geometry;



    if (TryGetZoomGeometry (geometry))
    {
        SetZoomPercent (((geometry.percent + kZoomStepPercent / 2) / kZoomStepPercent) * kZoomStepPercent + stepPercent);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsBelowMinimumClient
//
//  Whether a client size is smaller in either dimension than the window's
//  minimum track size allows, less the measured non-client overhead.
//
////////////////////////////////////////////////////////////////////////////////

bool WindowCommandManager::IsBelowMinimumClient (const SIZE & client)
{
    MINMAXINFO  info     = {};
    RECT        rcClient = {};
    RECT        rcWindow = {};
    int         minW     = 0;
    int         minH     = 0;



    SendMessage (m_shell.m_hwnd, WM_GETMINMAXINFO, 0, (LPARAM) &info);

    minW = info.ptMinTrackSize.x;
    minH = info.ptMinTrackSize.y;

    if (GetClientRect (m_shell.m_hwnd, &rcClient) && GetWindowRect (m_shell.m_hwnd, &rcWindow))
    {
        minW -= (rcWindow.right  - rcWindow.left) - (rcClient.right  - rcClient.left);
        minH -= (rcWindow.bottom - rcWindow.top)  - (rcClient.bottom - rcClient.top);
    }

    return client.cx < minW || client.cy < minH;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetWindowClientSize
//
//  Sizes the window so its client area is clientW x clientH, fitted to the
//  monitor's work area, and saves the placement.
//
//  The non-client overhead is MEASURED from the current window rather than
//  computed with AdjustWindowRectExForDpi: the custom WM_NCCALCSIZE handler
//  does not match the stock calculation, so the computed size was wrong and
//  the follow-up correction was visible as jitter. Style and DPI do not change between
//  the measurement and the SetWindowPos, so the measured overhead is stable.
//
//  A maximized window is restored first. SetWindowPos on a maximized window
//  does not clear WS_MAXIMIZE, and the next Restore snaps back to a stale rect.
//
//  A window that grows has its frame at the new size presented first; see
//  GrowClientAhead.
//
//  Only the size changes. With SWP_NOMOVE the top-left stays where the user put
//  it, and the caption stays reachable. Placement is saved here because the
//  drag loop and maximize/restore are the only other places that save it.
//
////////////////////////////////////////////////////////////////////////////////

void WindowCommandManager::SetWindowClientSize (int clientW, int clientH)
{
    HMONITOR    hMon            = nullptr;
    MONITORINFO mi              = { sizeof (mi) };
    RECT        rcCurrentClient = {};
    RECT        rcCurrentWindow = {};
    int         ncOverheadW     = 0;
    int         ncOverheadH     = 0;
    int         w               = 0;
    int         h               = 0;



    if (IsZoomed (m_shell.m_hwnd))
    {
        ShowWindow (m_shell.m_hwnd, SW_RESTORE);
    }

    // Recalculate the frame before measuring. Until the first recalculation
    // after launch, the client rect equals the window rect.
    SetWindowPos (m_shell.m_hwnd, nullptr, 0, 0, 0, 0,
                  SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);

    if (GetClientRect (m_shell.m_hwnd, &rcCurrentClient) && GetWindowRect (m_shell.m_hwnd, &rcCurrentWindow))
    {
        ncOverheadW = (rcCurrentWindow.right  - rcCurrentWindow.left)
                      - (rcCurrentClient.right  - rcCurrentClient.left);
        ncOverheadH = (rcCurrentWindow.bottom - rcCurrentWindow.top)
                      - (rcCurrentClient.bottom - rcCurrentClient.top);
    }

    w = clientW + ncOverheadW;
    h = clientH + ncOverheadH;

    hMon = MonitorFromWindow (m_shell.m_hwnd, MONITOR_DEFAULTTONEAREST);

    if (hMon != nullptr && GetMonitorInfo (hMon, &mi))
    {
        RECT  sized = WindowPlacementProfile::FitToWorkArea (mi.rcWork, w, h);

        w = (int) (sized.right  - sized.left);
        h = (int) (sized.bottom - sized.top);

        GrowClientAhead (w - ncOverheadW, h - ncOverheadH, rcCurrentClient);

        SetWindowPos (m_shell.m_hwnd, nullptr, 0, 0, w, h, SWP_NOZORDER | SWP_NOMOVE);
        m_shell.m_window->GetWindowManager().SaveWindowPlacement (m_shell.m_hwnd, false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GrowClientAhead
//
//  For a window about to grow to clientW x clientH: resizes the swap chain,
//  lays the shell out at that size, and paints and presents a frame at it
//  before the window grows. DWM crops that frame to the old window until
//  SetWindowPos lands, so the edges the window gains are painted rather than
//  black for the frame or two before the WM_SIZE paint arrives. The window
//  grows only once that frame is on screen. Nothing is
//  done for a window that shrinks or stays the same size.
//
////////////////////////////////////////////////////////////////////////////////

void WindowCommandManager::GrowClientAhead (int clientW, int clientH, const RECT & rcCurrentClient)
{
    bool  isGrowing = clientW > (rcCurrentClient.right  - rcCurrentClient.left) &&
                      clientH > (rcCurrentClient.bottom - rcCurrentClient.top);



    if (isGrowing && m_shell.m_host != nullptr)
    {
        m_shell.m_host->PrepareClientSize ((UINT) clientW, (UINT) clientH);
        (void) m_shell.OnSize ((UINT) clientW, (UINT) clientH);
        m_shell.m_host->WaitForFrameShown();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDiskCreateFolder
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WindowCommandManager::GetDiskCreateFolder()
{
    HRESULT          hr      = S_OK;
    PWSTR            docsRaw = nullptr;
    std::wstring     folder;
    std::error_code  ec;



    if (!m_shell.m_settings->GetPrefs().lastDiskCreateFolder.empty())
    {
        const std::string &  stored = m_shell.m_settings->GetPrefs().lastDiskCreateFolder;
        std::u8string        u8     (reinterpret_cast<const char8_t *> (stored.data()), stored.size());
        std::wstring         last   = std::filesystem::path (u8).wstring();

        if (std::filesystem::exists (last, ec))
        {
            folder = last;
        }
    }

    BAIL_OUT_IF (!folder.empty(), S_OK);

    hr = SHGetKnownFolderPath (FOLDERID_Documents, 0, nullptr, &docsRaw);
    CHRA (hr);

    folder = docsRaw;
    folder += L"\\Casso Disks";
    std::filesystem::create_directories (folder, ec);

Error:
    if (docsRaw != nullptr)
    {
        CoTaskMemFree (docsRaw);
    }

    return folder;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnDiskCommand
//
//  The Disk menu: insert and eject, per drive.
//
//  Insert and eject take different routes for the same reason as reset versus
//  step in the Machine menu. Insert runs on the UI thread because it opens a
//  file picker -- a modal shell dialog that must be on the thread owning the
//  window -- and the mount it performs is itself queued internally. Eject is
//  POSTED to the CPU thread, since it detaches a disk the drive engine may be
//  actively reading.
//
//  Insert routes through BrowseForDisk rather than calling the picker
//  directly, so the menu gets the same drive-door choreography as a click
//  on the drive widget: door opens under the modal keep-alive while the
//  picker is up, closes back on cancel, and the picker path already
//  reports anything worth reporting.
//
//  On a //c Plus, drive 1 is the built-in 3.5-inch drive, which has only
//  insert and eject, and drives 2 and 3 are the 5.25-inch drives on the
//  disk port. On the Apple ///, drives 1 to 4 are its four drives. The
//  posted commands address the Disk II drive.
//
////////////////////////////////////////////////////////////////////////////////

bool WindowCommandManager::OnDiskCommand (int id)
{
    DiskMenuDrive  target   = m_isProbing ? DiskMenuDrive() : m_shell.m_disks->GetMenuDrive (DiskDriveCommands::GetMenuDrive (static_cast<WORD> (id)));
    int            drive    = target.diskIiDrive;



    switch (id)
    {
        case IDM_DISK_INSERT1:
        case IDM_DISK_INSERT2:
        case IDM_DISK_INSERT3:
        COMMAND_CASE (IDM_DISK_INSERT4)
        {
            if (target.isBuiltIn35 && m_shell.m_scene)
            {
                m_shell.m_scene->BrowseDeskDrive (DiskMenuRule::GetBuiltIn35Drive());
            }
            else if (target.IsDiskIi())
            {
                m_shell.m_disks->BrowseForDisk (drive);
            }

            break;
        }

        case IDM_DISK_EJECT1:
        case IDM_DISK_EJECT2:
        case IDM_DISK_EJECT3:
        COMMAND_CASE (IDM_DISK_EJECT4)
        {
            if (target.isBuiltIn35)
            {
                m_shell.m_disks->Eject (DiskMenuRule::GetBuiltIn35Drive().slot, DiskMenuRule::GetBuiltIn35Drive().drive);
            }
            else if (target.IsDiskIi())
            {
                m_shell.PostCommand (DiskDriveCommands::GetCommand (DiskDriveCommands::Kind::Eject, drive));
            }

            break;
        }

        case IDM_DISK_WP1:
        case IDM_DISK_WP2:
        case IDM_DISK_WP3:
        COMMAND_CASE (IDM_DISK_WP4)
        {
            // The toggle runs on the CPU thread (like mount / eject) so its
            // flush never races the drive engine.
            if (target.IsDiskIi())
            {
                m_shell.PostCommand (DiskDriveCommands::GetCommand (DiskDriveCommands::Kind::ImageWriteProtect, drive));
            }

            break;
        }

        case IDM_DISK_SALVAGE1:
        case IDM_DISK_SALVAGE2:
        case IDM_DISK_SALVAGE3:
        COMMAND_CASE (IDM_DISK_SALVAGE4)
        {
            // The CPU thread, which has the disk, assesses it and posts the
            // offer back; the dialogs open on the UI thread from there.
            if (target.IsDiskIi())
            {
                m_shell.m_disks->RunSalvageFlow (6, drive);
            }

            break;
        }

        COMMAND_CASE (IDM_DISK_OPEN_CASSO_EXPLORER)
        {
            // The first time stops the toolbar button's sparkle for good.
            if (!m_shell.m_settings->GetPrefs().explorerButtonTried)
            {
                m_shell.m_settings->GetPrefs().explorerButtonTried = true;
                m_shell.m_settings->SaveGlobalPrefs();
                m_shell.m_chrome->GetToolbar().SetSparkles (IDM_DISK_OPEN_CASSO_EXPLORER, false);
                m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
            }

            OpenCassoExplorer();
            break;
        }

        case IDM_DISK_INSPECT1:
        case IDM_DISK_INSPECT2:
        case IDM_DISK_INSPECT3:
        COMMAND_CASE (IDM_DISK_INSPECT4)
        {
            if (target.IsDiskIi())
            {
                m_shell.OpenDiskInspector (drive);
            }

            break;
        }

        case IDM_DISK_THUMBNAIL1:
        case IDM_DISK_THUMBNAIL2:
        case IDM_DISK_THUMBNAIL3:
        COMMAND_CASE (IDM_DISK_THUMBNAIL4)
        {
            if (target.IsDiskIi())
            {
                m_shell.SetDiskThumbnail (drive);
            }

            break;
        }

        // The tape items open their pickers here; the deck commands are
        // queued to the CPU thread by the tape manager.
        COMMAND_CASE (IDM_TAPE_INSERT)      m_shell.m_tapeDeck->PickTape();                                     break;
        COMMAND_CASE (IDM_TAPE_NEW)         m_shell.m_tapeDeck->CreateBlankTape();                              break;
        COMMAND_CASE (IDM_TAPE_EJECT)       m_shell.m_tapeDeck->HandleTapeClick (TapeDeckRegion::Eject);        break;
        COMMAND_CASE (IDM_TAPE_PLAY)        m_shell.m_tapeDeck->HandleTapeClick (TapeDeckRegion::Play);         break;
        COMMAND_CASE (IDM_TAPE_STOP)        m_shell.m_tapeDeck->HandleTapeClick (TapeDeckRegion::Stop);         break;
        COMMAND_CASE (IDM_TAPE_REWIND)      m_shell.m_tapeDeck->HandleTapeClick (TapeDeckRegion::Rewind);       break;
        COMMAND_CASE (IDM_TAPE_FASTFORWARD) m_shell.m_tapeDeck->HandleTapeClick (TapeDeckRegion::FastForward);  break;

        // Each flips its device, connected to disconnected or back.
        COMMAND_CASE (IDM_STORAGE_DRIVE2)   m_shell.SetSecondDriveConnected  (!m_shell.m_disks->ShouldShowExternalDrive()); break;
        COMMAND_CASE (IDM_STORAGE_RECORDER) m_shell.SetTapeRecorderConnected (!m_shell.m_tapeDeck->IsRecorderConnected());  break;

        COMMAND_CASE (IDM_STORAGE_ATTACH_APPLE35) m_shell.ChangePortDrive (PortDriveChange::PlugIn, kpszApple35DriveDevice, 0); break;
        COMMAND_CASE (IDM_STORAGE_ATTACH_FLOPPY)  m_shell.ChangePortDrive (PortDriveChange::PlugIn, kpszDiskIicDevice,      0); break;
    }

    return !m_isProbing;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OpenCassoExplorer
//
//  Starts the disk browser beside this executable, telling it which emulator
//  launched it. A browser this emulator already launched fronts itself and
//  exits, so a second click brings the first window forward.
//
////////////////////////////////////////////////////////////////////////////////

void WindowCommandManager::OpenCassoExplorer()
{
    Win32ProcessLauncher     launcher;
    std::wstring             moduleDir = PathResolver::GetExecutableDirectory().wstring();
    LaunchCommand::Outcome   outcome   = LaunchCommand::Outcome::Launched;
    std::wstring             message;



    outcome = LaunchCommand::LaunchCassoExplorer (launcher, moduleDir, m_shell.m_hwnd, m_shell.m_window->GetWindowTitlePrefix());

    if (outcome == LaunchCommand::Outcome::Missing)
    {
        message = LaunchCommand::DescribeMissing (LaunchCommand::GetSiblingPath (moduleDir, LaunchCommand::kCassoExplorerExe));
        EhmNotifyUser (message.c_str());
    }
    else if (outcome == LaunchCommand::Outcome::Failed)
    {
        message = L"Casso Explorer could not be started\nWindows could not start "
                + LaunchCommand::GetSiblingPath (moduleDir, LaunchCommand::kCassoExplorerExe) + L".";
        EhmNotifyUser (message.c_str());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnHelpCommand
//
//  The Help menu: the keyboard map, the update check, and the About box.
//
//  Both are built as DialogDefinition data and handed to the shared modal
//  renderer rather than being dialog resources, so they pick up the active
//  theme and DPI like the rest of the chrome instead of appearing as stock
//  Win32 dialogs in the middle of custom skeuomorphic UI.
//
//  About stamps the version and build timestamp from the compiled-in macros,
//  so the reported version is necessarily the running binary's rather than
//  something maintained by hand.
//
//  The link layout depends on how body runs flow: they stack at the body line
//  height with no inter-run gap, so an EMPTY run is exactly one blank line.
//  That is what groups GitHub with "Log a bug", and the license with the
//  third-party attribution, as two visually distinct pairs.
//
////////////////////////////////////////////////////////////////////////////////

bool WindowCommandManager::OnHelpCommand (int id)
{
    switch (id)
    {
        COMMAND_CASE (IDM_HELP_KEYMAP)
        {
            DialogDefinition          def     = {};
            KeyboardMapText::Machine  machine = {};

            // Read the capabilities off the live devices rather than a model
            // name, so a machine gains its row the moment it gains the
            // hardware. The //e keyboard is what carries the two Apple keys.
            machine.hasAppleKeys  = m_shell.m_machine.GetRefs().iieKeyboard != nullptr;
            machine.hasApple3Keys = m_shell.m_machine.GetApple3() != nullptr;
            machine.hasGamePort   = m_shell.m_machine.GetRefs().iieSoftSwitches != nullptr ||
                                    m_shell.m_machine.GetRefs().gamePort != nullptr ||
                                    m_shell.m_machine.GetApple3() != nullptr;

            machine.hasResetKeyAlone   = m_shell.m_machine.DoesResetKeyWorkAlone();
            machine.hasAppleKeysAtLeft = m_shell.m_settings->GetPrefs().apple3KeysAtLeft;

            if (machine.hasApple3Keys)
            {
                def.bodyExtra = std::make_shared<DialogCheckboxExtra> (
                    L"Use left Windows as Open Apple and left Alt as Closed Apple",
                    machine.hasAppleKeysAtLeft,
                    [this] (bool isChecked)
                    {
                        m_shell.m_settings->GetPrefs().apple3KeysAtLeft = isChecked;
                        m_shell.m_settings->SaveGlobalPrefs();
                    },
                    [this, machine] ()
                    {
                        KeyboardMapText::Machine  changed = machine;

                        changed.hasAppleKeysAtLeft = m_shell.m_settings->GetPrefs().apple3KeysAtLeft;

                        return KeyboardMapText::BuildBody (changed);
                    });
            }

            def.title = L"Keyboard map";
            def.icon  = DialogIcon::Info;
            def.body  = KeyboardMapText::BuildBody (machine);
            def.buttons.push_back ({ L"OK", 0, true, true });
            (void) m_shell.ShowModalDialog (def);
            break;
        }

        COMMAND_CASE (IDM_HELP_CHECK_UPDATES)
        {
            // Runs on the update service's thread; the result comes back to
            // the shell, which reports it whatever it is.
            m_shell.GetUpdater().CheckForUpdatesNow();
            break;
        }

        COMMAND_CASE (IDM_HELP_ABOUT)
        {
            static constexpr int  kAttributionsResult = 100;

            DialogDefinition def = {};
            def.title = L"About Casso";
            def.icon  = DialogIcon::AppPhotoreal;
            def.iconSizeOverrideDp = 128.0f;
            def.body.push_back ({ L"Casso emulator\nCopyright (C) by Robert Elmer"
                                  L"\n\nVersion " _CRT_WIDE (VERSION_STRING)
                                  L"\nBuilt " _CRT_WIDE (VERSION_BUILD_TIMESTAMP)
                                  L"\n\nAn Apple II family emulator.",
                                  false, L"" });

            // Body runs flow at the body line height with no inter-run gap, so
            // links stack like text lines and an empty run is one blank line.
            // Links: GitHub + Log a bug tight; blank line; MIT + attribution tight.
            std::wstring githubBlurb = L"Casso on GitHub ";
            githubBlurb += s_kchEmDash;
            githubBlurb += L" ";
            githubBlurb += s_kpszStar;
            githubBlurb += L" stars welcome";

            def.body.push_back ({ L"", false, L"" });
            def.body.push_back ({ githubBlurb,
                                  true, L"https://github.com/relmer/Casso" });
            def.body.push_back ({ L"Log a bug",
                                  true, L"https://github.com/relmer/Casso/issues/new?template=bug_report.yml" });
            def.body.push_back ({ L"", false, L"" });
            def.body.push_back ({ L"MIT License",
                                  true, L"https://github.com/relmer/Casso/blob/master/LICENSE" });
            def.buttons.push_back ({ L"Attributions", kAttributionsResult, false, false, true });
            def.buttons.push_back ({ L"OK", 0, true, true });

            //  The works under someone else's license, one dialog deeper, so
            //  the About box stays about Casso.
            if (m_shell.ShowModalDialog (def) == kAttributionsResult)
            {
                DialogDefinition  credits = {};

                credits.title = L"Attributions";
                credits.body  = AttributionsText::BuildBody();
                credits.buttons.push_back ({ L"OK", 0, true, true });
                (void) m_shell.ShowModalDialog (credits);
            }

            break;
        }
    }

    return !m_isProbing;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnInitMenuPopup
//
//  Recomputes the dynamic menu items (enable/disable, checkmarks)
//  every time Windows opens a popup so a SwitchMachine that swaps the
//  active config between menu opens picks up the controller delta on
//  the next click.
//
////////////////////////////////////////////////////////////////////////////////

bool WindowCommandManager::OnInitMenuPopup (HWND hwnd, HMENU hMenu, UINT itemIndex, bool isWindowMenu)
{
    UNREFERENCED_PARAMETER (hwnd);
    UNREFERENCED_PARAMETER (hMenu);
    UNREFERENCED_PARAMETER (itemIndex);
    UNREFERENCED_PARAMETER (isWindowMenu);

    return true;
}
