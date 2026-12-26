#include "Pch.h"
#include "Shell/Components/ShellInput.h"

#include "Shell/EmulatorShellDebuggerHost.h"
#include "Shell/ShellDebugger.h"

#include "Config/WindowPlacementProfile.h"
#include "Shell/ClipboardManager.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellRenderer.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/Components/ShellTapeDeck.h"
#include "Shell/Components/ShellWindow.h"
#include "Core/TextEncoding.h"
#include "Seams/Win32ShellItemVerbs.h"
#include "CassoExplorer/Model/LaunchCommand.h"
#include "Core/PathResolver.h"
#include "Seams/Win32ProcessLauncher.h"
#include "resource.h"
#include "Shell/DiskDriveCommands.h"





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::GetMainWindow
//
////////////////////////////////////////////////////////////////////////////////

HWND EmulatorShell::DebuggerHost::GetMainWindow() const
{
    return m_shell.m_hwnd;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::GetInstance
//
////////////////////////////////////////////////////////////////////////////////

HINSTANCE EmulatorShell::DebuggerHost::GetInstance() const
{
    return m_shell.m_hInstance;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::GetChromeTheme
//
////////////////////////////////////////////////////////////////////////////////

const CassoTheme & EmulatorShell::DebuggerHost::GetChromeTheme() const
{
    return m_shell.m_chrome->GetTheme();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::GetTitlePrefix
//
////////////////////////////////////////////////////////////////////////////////

const std::wstring & EmulatorShell::DebuggerHost::GetTitlePrefix() const
{
    return m_shell.m_window->GetWindowTitlePrefix();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::ApplyAppIcon
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DebuggerHost::ApplyAppIcon (HWND window)
{
    m_shell.m_window->ApplyAppIconToWindow (window);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::PresentUiFrame
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DebuggerHost::PresentUiFrame()
{
    (void) m_shell.m_renderer->TryPresentUiFrame();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::UpdateWindowTitle
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DebuggerHost::UpdateWindowTitle()
{
    m_shell.m_window->UpdateWindowTitle();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::SetUiTimer
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::DebuggerHost::SetUiTimer (UINT_PTR id, UINT ms)
{
    return m_shell.m_host->SetTimer (id, ms);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::KillUiTimer
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::DebuggerHost::KillUiTimer (UINT_PTR id)
{
    return m_shell.m_host->KillTimer (id);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::BeginModalKeepAlive
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DebuggerHost::BeginModalKeepAlive()
{
    m_shell.m_host->BeginModalKeepAlive();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::EndModalKeepAlive
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DebuggerHost::EndModalKeepAlive()
{
    m_shell.m_host->EndModalKeepAlive();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::PostCommand
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DebuggerHost::PostCommand (WORD id, const std::string & payload)
{
    m_shell.m_cpuManager.PostCommand (id, payload, m_shell.m_debugger->IsRunningClientLine(), true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::PostNotice
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DebuggerHost::PostNotice (const std::wstring & text)
{
    m_shell.m_chrome->PostNotice (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::DrawFrame
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DebuggerHost::DrawFrame()
{
    m_shell.m_renderer->RenderFramebuffer();
    m_shell.m_renderer->PublishFramebuffer();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::RedrawStoppedFrame
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DebuggerHost::RedrawStoppedFrame()
{
    m_shell.m_renderer->RedrawStoppedFrame();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::PrepareFramebuffers
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DebuggerHost::PrepareFramebuffers()
{
    m_shell.m_renderer->AllocateFramebuffers();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::GetUiFileSystem
//
////////////////////////////////////////////////////////////////////////////////

IFileSystem & EmulatorShell::DebuggerHost::GetUiFileSystem()
{
    return m_shell.m_settings->GetFileSystem();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::GetHostDialogs
//
////////////////////////////////////////////////////////////////////////////////

IHostDialogs & EmulatorShell::DebuggerHost::GetHostDialogs()
{
    return m_shell.GetHostDialogs();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::GetWindowPlacements
//
////////////////////////////////////////////////////////////////////////////////

WindowPlacementProfile EmulatorShell::DebuggerHost::GetWindowPlacements()
{
    return WindowPlacementProfile (m_shell.m_settings->GetPrefs());
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::ShowFileInFolder
//
//  For a file that is no longer there, nothing opens.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DebuggerHost::ShowFileInFolder (const std::wstring & path)
{
    Win32ShellItemVerbs  verbs;
    HRESULT              hr    = S_OK;



    hr = verbs.ShowInFolder (path);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::ShowFileInCassoExplorer
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::DebuggerHost::ShowFileInCassoExplorer (const std::wstring & path)
{
    Win32ProcessLauncher  launcher;



    return LaunchCommand::LaunchCassoExplorerAt (launcher, PathResolver::GetExecutableDirectory().wstring(), path,
                                                 m_shell.m_window->GetWindowTitlePrefix()) == LaunchCommand::Outcome::Launched;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::OpenFileInApp
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DebuggerHost::OpenFileInApp (const std::wstring & path)
{
    Win32ShellItemVerbs  verbs;
    HRESULT              hr    = S_OK;



    hr = verbs.Open (m_shell.m_hwnd, path);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::SaveSettings
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DebuggerHost::SaveSettings()
{
    m_shell.m_settings->SaveGlobalPrefsDeferred();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::PersistSwitchState
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DebuggerHost::PersistSwitchState (const char * key, bool value)
{
    m_shell.m_settings->PersistSwitchState (key, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::GetHeldHostInputs
//
////////////////////////////////////////////////////////////////////////////////

HeldHostInputs & EmulatorShell::DebuggerHost::GetHeldHostInputs()
{
    return m_shell.m_input->GetHeldHostInputs();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::TruncatePaste
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DebuggerHost::TruncatePaste (size_t length)
{
    if (m_shell.m_clipboardManager != nullptr)
    {
        m_shell.m_clipboardManager->TruncatePaste (length);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::GetTapeControl
//
////////////////////////////////////////////////////////////////////////////////

ITapeControl & EmulatorShell::DebuggerHost::GetTapeControl()
{
    return *m_shell.m_tapeDeck;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::GetDeploySave
//
////////////////////////////////////////////////////////////////////////////////

DeploySave & EmulatorShell::DebuggerHost::GetDeploySave()
{
    return m_shell.m_deploySave;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::GetMachineControl
//
////////////////////////////////////////////////////////////////////////////////

IMachineControl & EmulatorShell::DebuggerHost::GetMachineControl()
{
    return *this;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::IsBehindLive
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::DebuggerHost::IsBehindLive() const
{
    return m_shell.m_debugger->GetHistory().IsBehindLive();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::DiscardHistory
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::DebuggerHost::DiscardHistory()
{
    return m_shell.m_debugger->DivergeHistory();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::Reset
//
//  Posted as the Machine menu's commands are, so the reset lands between
//  instructions and is in history.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DebuggerHost::Reset (bool isPowerCycle)
{
    PostCommand (isPowerCycle ? IDM_MACHINE_POWERCYCLE : IDM_MACHINE_RESET, std::string());
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::InsertDisk
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DebuggerHost::InsertDisk (int drive, const std::wstring & path)
{
    PostCommand (DiskDriveCommands::GetCommand (DiskDriveCommands::Kind::Insert, drive), TextEncoding::WideToNarrow (path));
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::EjectDisk
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DebuggerHost::EjectDisk (int drive)
{
    PostCommand (DiskDriveCommands::GetCommand (DiskDriveCommands::Kind::Eject, drive), std::string());
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::PasteText
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DebuggerHost::PasteText (const std::wstring & text)
{
    m_shell.m_input->QueuePasteText (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::GetPasteRemaining
//
////////////////////////////////////////////////////////////////////////////////

size_t EmulatorShell::DebuggerHost::GetPasteRemaining()
{
    return m_shell.m_input->GetPasteRemaining();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::GetScreenText
//
//  The rows as Edit > Copy text copies them, trailing spaces trimmed.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::DebuggerHost::GetScreenText (int & columns, std::vector<std::string> & rows)
{
    const Byte         * aux    = m_shell.GetAuxRamBuffer();
    const Apple3Video  * apple3 = m_shell.GetApple3Video();
    std::wstring         text;
    size_t               at     = 0;



    rows.clear();

    if (m_shell.m_clipboardManager == nullptr || (m_shell.GetMainRamBuffer() == nullptr && apple3 == nullptr))
    {
        return false;
    }

    columns = m_shell.m_clipboardManager->IsEightyColumns (aux, apple3) ? 80 : 40;
    text    = m_shell.m_clipboardManager->BuildScreenText (m_shell.GetMainRamBuffer(), aux, apple3);

    while (at < text.size())
    {
        size_t  end = text.find (L"\r\n", at);



        end = (end == std::wstring::npos) ? text.size() : end;
        rows.push_back (TextEncoding::WideToNarrow (text.substr (at, end - at)));
        at  = end + 2;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::SaveScreenshot
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::DebuggerHost::SaveScreenshot (const std::wstring & path, int & width, int & height)
{
    HRESULT            hr        = S_OK;
    std::vector<Byte>  png;
    std::ofstream      file;
    bool               isOpen    = false;
    bool               isWritten = false;



    hr = m_shell.m_renderer->CaptureFramePng (png, width, height);
    CHR (hr);

    file.open (path, std::ios::binary | std::ios::trunc);
    isOpen = file.is_open();
    CBREx (isOpen, HRESULT_FROM_WIN32 (ERROR_CANNOT_MAKE));

    file.write ((const char *) png.data(), (std::streamsize) png.size());
    isWritten = file.good();
    CBREx (isWritten, HRESULT_FROM_WIN32 (ERROR_WRITE_FAULT));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DebuggerHost::Exit
//
//  Through WM_CLOSE, as File > Exit is, so the automatic state's prompt
//  runs for this one too, unless the command specified KEEP or REPLACE.
//  ASK opens the prompt even after --saved-state keep or replace. The choices
//  apply to this close only, so a close the user cancels clears them.
//
////////////////////////////////////////////////////////////////////////////////

ExitOutcome EmulatorShell::DebuggerHost::Exit (const ExitRequest & request)
{
    ExitOutcome  outcome;



    if (request.unsavedDisks.has_value())
    {
        outcome = m_shell.SaveBeforeClientClose (*request.unsavedDisks);
    }

    if (outcome.IsClosing())
    {
        m_shell.m_exitChoice.Set (request);

        PostMessageW (m_shell.m_hwnd, WM_CLOSE, 0, 0);
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::RequestExitForTest
//
////////////////////////////////////////////////////////////////////////////////

ExitOutcome EmulatorShell::RequestExitForTest (const ExitRequest & request)
{
    return m_debuggerHost->Exit (request);
}
