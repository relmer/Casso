#include "Pch.h"

#include "Shell/Components/EmulatorUpdaterHost.h"
#include "CommandLineParser.h"
#include "Config/GlobalUserPrefs.h"
#include "Config/UserConfigStore.h"
#include "Core/AppTimerIds.h"
#include "Core/TextEncoding.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/EmulatorShell.h"
#include "Shell/EmulatorShellInternal.h"
#include "Shell/ShellDebugger.h"
#include "Ui/Dialogs/DialogDefinition.h"
#include "Ui/Settings/SettingsSheet.h"
#include "Devices/Disk/Store/DiskFlusher.h"





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::EmulatorUpdaterHost
//
////////////////////////////////////////////////////////////////////////////////

EmulatorUpdaterHost::EmulatorUpdaterHost (EmulatorShell & shell)
    : m_shell (shell)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::GetResultWindow
//
////////////////////////////////////////////////////////////////////////////////

HWND EmulatorUpdaterHost::GetResultWindow()
{
    return m_shell.m_hwnd;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::GetOwnerWindow
//
////////////////////////////////////////////////////////////////////////////////

HWND EmulatorUpdaterHost::GetOwnerWindow()
{
    return m_shell.m_hwnd;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::GetInstance
//
////////////////////////////////////////////////////////////////////////////////

HINSTANCE EmulatorUpdaterHost::GetInstance()
{
    return m_shell.m_hInstance;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::GetDialogTheme
//
////////////////////////////////////////////////////////////////////////////////

const IDxuiTheme * EmulatorUpdaterHost::GetDialogTheme()
{
    return &m_shell.m_chrome->GetTheme();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::GetPrefs
//
////////////////////////////////////////////////////////////////////////////////

GlobalUserPrefs & EmulatorUpdaterHost::GetPrefs()
{
    return m_shell.m_settings->GetPrefs();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::SavePrefs
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorUpdaterHost::SavePrefs()
{
    HRESULT            hr    = S_OK;
    UserConfigStore  * store = m_shell.m_settings->GetConfigStore();



    if (store != nullptr)
    {
        hr = store->SaveUpdateFields (m_shell.m_settings->GetPrefs(), m_shell.m_settings->GetFileSystem());
    }

    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::ReadStoredPrefs
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorUpdaterHost::ReadStoredPrefs (GlobalUserPrefs & outPrefs)
{
    HRESULT            hr    = S_OK;
    UserConfigStore  * store = m_shell.m_settings->GetConfigStore();



    CBRA (store != nullptr);

    hr = store->ReadGlobalPrefs (m_shell.m_settings->GetFileSystem(), outPrefs);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::HasCaption
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorUpdaterHost::HasCaption()
{
    return m_shell.m_host != nullptr && m_shell.m_host->GetCaptionHeightPx() > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::TryGetClientWidthPx
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorUpdaterHost::TryGetClientWidthPx (int & outWidthPx)
{
    RECT  client   = {};
    bool  hasWidth = m_shell.m_host != nullptr && m_shell.m_hwnd != nullptr && GetClientRect (m_shell.m_hwnd, &client) != FALSE;



    outWidthPx = client.right - client.left;

    return hasWidth;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::GetDpi
//
////////////////////////////////////////////////////////////////////////////////

UINT EmulatorUpdaterHost::GetDpi()
{
    return m_shell.m_scaler.GetDpi();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::SetCaptionAccessory
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorUpdaterHost::SetCaptionAccessory (IDxuiControl * accessory)
{
    if (m_shell.m_host != nullptr)
    {
        m_shell.m_host->SetCaptionAccessory (accessory);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::SetCaptionAccessoryWidth
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorUpdaterHost::SetCaptionAccessoryWidth (int widthDip)
{
    if (m_shell.m_host != nullptr)
    {
        m_shell.m_host->SetCaptionAccessoryWidth (widthDip);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::GetCaptionReservedWidthDip
//
////////////////////////////////////////////////////////////////////////////////

int EmulatorUpdaterHost::GetCaptionReservedWidthDip()
{
    return (m_shell.m_host != nullptr) ? m_shell.m_host->GetCaptionReservedWidthDip() : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::RequestRepaint
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorUpdaterHost::RequestRepaint()
{
    if (m_shell.m_hwnd != nullptr)
    {
        InvalidateRect (m_shell.m_hwnd, nullptr, FALSE);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::ShowIndicatorTip
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorUpdaterHost::ShowIndicatorTip (const RECT & anchorPx, const std::wstring & text, int64_t nowMs)
{
    m_shell.m_chrome->GetCaptionTooltip().RequestShow (anchorPx, text.c_str(), nowMs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::HideIndicatorTip
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorUpdaterHost::HideIndicatorTip()
{
    m_shell.m_chrome->GetCaptionTooltip().HideImmediate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::ShowNotice
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorUpdaterHost::ShowNotice (const std::wstring & text)
{
    m_shell.m_chrome->ShowNotice (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::ShowNotification
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorUpdaterHost::ShowNotification (const std::wstring & text)
{
    m_shell.ShowNotification (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::ShowModalDialog
//
////////////////////////////////////////////////////////////////////////////////

int EmulatorUpdaterHost::ShowModalDialog (const DialogDefinition & def)
{
    return m_shell.ShowModalDialog (def);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::RefreshUpdateStatus
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorUpdaterHost::RefreshUpdateStatus()
{
    if (m_shell.m_settings->GetSheet() != nullptr)
    {
        m_shell.m_settings->GetSheet()->RefreshUpdateStatus();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::StartSharedCheckTimer
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorUpdaterHost::StartSharedCheckTimer (UINT periodMs)
{
    HRESULT  hr = S_OK;



    CBR (m_shell.m_host != nullptr);

    hr = m_shell.m_host->SetTimer ((UINT_PTR) AppTimerId::ShellSharedCheck, periodMs);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::StopSharedCheckTimer
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorUpdaterHost::StopSharedCheckTimer()
{
    HRESULT  hr = S_OK;



    if (m_shell.m_host != nullptr)
    {
        hr = m_shell.m_host->KillTimer ((UINT_PTR) AppTimerId::ShellSharedCheck);
    }

    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::PrepareForDeploy
//
//  The machine goes live and the CPU thread stops, and then the disks are saved
//  on this thread. A machine that can't go live has disks that are older than
//  their files, so the update isn't installed. It isn't installed over a disk
//  whose writes are in no file, either.
//
//  A disk inspector's edits are saved by a CPU thread command, and none runs
//  during an install, so with unsaved edits the update isn't installed. The
//  inspectors are disabled until the install ends, so no edit is made in it.
//
//  A search through history is one CPU thread command, and can take longer than
//  the limit, so it is stopped first, as at exit.
//
//  The disk store's token is released after the saves. The CPU thread needs it
//  when the deploy fails or the window closes. After a failed save,
//  DeploySave::Resume releases it.
//
//  The window can be destroyed while a file dialog of SaveImagesForDeploy is
//  open. The CPU thread has ended then, the exit has moved the token to this
//  thread, and the update isn't installed. DeploySave::Resume releases the
//  token here too.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorUpdaterHost::PrepareForDeploy (UpdateFailure & outFailure)
{
    HRESULT           hr       = S_OK;
    DiskImageStore  & store    = m_shell.m_machine.GetDiskStore();
    bool              hasEdits = m_shell.HasInspectorEdits();
    bool              isHeld   = false;



    outFailure   = UpdateFailure::None;
    m_deploySave = DeployFlushResult();

    CBRFEx (!hasEdits, HRESULT_FROM_WIN32 (ERROR_BUSY), outFailure = UpdateFailure::InspectorEdits);

    m_shell.DisableInspectors();

    m_shell.m_debugger->GetHistory().StopForExit();

    hr = m_shell.m_deploySave.SaveAtLive (m_shell.m_cpuManager, store, kDeployTimeoutMs, m_deploySave);
    CHRF (hr, outFailure = m_deploySave.failure);

    hr = m_shell.m_disks->SaveImagesForDeploy();
    CHRF (hr, outFailure = UpdateFailure::DiskNotSaved);

    isHeld = m_shell.m_cpuManager.IsHeldForDeploy();
    CBRFEx (isHeld, E_UNEXPECTED, outFailure = UpdateFailure::MachineNotStopped);

    store.GetThreadOwnership().Release();

    m_shell.m_settings->FlushDeferredGlobalPrefs();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::ResumeAfterDeploy
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorUpdaterHost::ResumeAfterDeploy()
{
    m_shell.m_debugger->GetHistory().ResumeAfterStop();

    DeploySave::Resume (m_shell.m_cpuManager, m_shell.m_machine.GetDiskStore(), m_deploySave);

    m_shell.EnableInspectors();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::RequestClose
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorUpdaterHost::RequestClose()
{
    PostMessageW (m_shell.m_hwnd, WM_CLOSE, 0, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorUpdaterHost::GetRelaunchArguments
//
//  The options this process was started with that a relaunch after an update
//  repeats, as CommandLineParser selects them.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> EmulatorUpdaterHost::GetRelaunchArguments()
{
    int                        argc  = 0;
    LPWSTR                   * argvW = CommandLineToArgvW (GetCommandLineW(), &argc);
    std::vector<std::string>   narrow;
    std::vector<char *>        argv;
    std::vector<std::string>   kept;
    std::vector<std::wstring>  wide;



    // argv[0] is the program itself.
    for (int i = 1; argvW != nullptr && i < argc; i++)
    {
        narrow.push_back (TextEncoding::WideToUtf8 (argvW[i]));
    }

    if (argvW != nullptr)
    {
        LocalFree (argvW);
    }

    for (std::string & arg : narrow)
    {
        argv.push_back (arg.data());
    }

    kept = CommandLineParser::SelectRelaunchArguments ((int) argv.size(), argv.data());

    for (const std::string & arg : kept)
    {
        wide.push_back (TextEncoding::Utf8ToWide (arg));
    }

    return wide;
}
