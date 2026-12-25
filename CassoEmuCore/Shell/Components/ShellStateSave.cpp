#include "Pch.h"

#include "Core/AppMessages.h"
#include "Core/AppTimerIds.h"
#include "Core/ThreadName.h"
#include "Devices/Disk/Store/DiskFileCommit.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellStateSave.h"
#include "Shell/EmulatorShell.h"
#include "Shell/MachineStateFile.h"
#include "Ui/StateSaveProgressDialog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStateSave::ShellStateSave
//
////////////////////////////////////////////////////////////////////////////////

ShellStateSave::ShellStateSave (EmulatorShell & shell) :
    m_shell (shell)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStateSave::~ShellStateSave
//
////////////////////////////////////////////////////////////////////////////////

ShellStateSave::~ShellStateSave() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStateSave::Write
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellStateSave::Write (const std::filesystem::path & path, const std::vector<Byte> & thumbnail, const std::vector<Byte> & history, MachineStateError & outError)
{
    HRESULT  hr     = S_OK;
    BOOL     posted = FALSE;



    m_progress.Begin (GetTickCount64());

    if (m_shell.m_hwnd != nullptr)
    {
        posted = PostMessageW (m_shell.m_hwnd, (UINT) AppMessage::ShellStateSaveStarted, 0, 0);
        IGNORE_RETURN_VALUE (posted, TRUE);
    }

    hr = WriteFile (path, thumbnail, history, outError);
    m_progress.End();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStateSave::WriteAtExit
//
//  The save reads every drive, so the save's thread needs the disk store's
//  token. This thread releases it first and takes it back after the join.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellStateSave::WriteAtExit (const std::filesystem::path & path, const std::vector<Byte> & thumbnail, const std::vector<Byte> & history, MachineStateError & outError)
{
    HRESULT      hr = S_OK;
    std::thread  thread;



    m_progress.Begin (GetTickCount64());
    m_shell.m_machine.ReleaseDiskOwnership();

    thread = std::thread ([this, &path, &thumbnail, &history, &outError, &hr]
    {
        HRESULT  hrName = ThreadName::SetForCurrentThread (L"Casso state save");



        IGNORE_RETURN_VALUE (hrName, S_OK);

        m_shell.m_machine.ClaimDiskOwnership();
        hr = WriteFile (path, thumbnail, history, outError);
        m_shell.m_machine.ReleaseDiskOwnership();

        m_progress.End();
    });

    WaitWithDialog ((HANDLE) thread.native_handle());
    thread.join();
    m_shell.m_machine.ClaimDiskOwnership();
    CloseDialog();

    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStateSave::WriteFile
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellStateSave::WriteFile (const std::filesystem::path & path, const std::vector<Byte> & thumbnail, const std::vector<Byte> & history, MachineStateError & outError)
{
    HRESULT            hr = S_OK;
    std::vector<Byte>  bytes;



    hr = MachineStateFile::Build (m_shell.m_machine, thumbnail, history, bytes, outError, &m_progress);
    CHR (hr);

    hr = DiskFileCommit::WriteFileAtomically (path.string(), bytes);
    CHRF (hr, outError = MachineStateFile::MakeError ("file not written", "The state file could not be written in full."));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStateSave::WaitWithDialog
//
//  Returns when the thread ends. Only the dialog's messages are dispatched, since
//  the main window is closing.
//
////////////////////////////////////////////////////////////////////////////////

void ShellStateSave::WaitWithDialog (HANDLE thread)
{
    DWORD  wait = WaitForSingleObject (thread, (DWORD) StateSaveProgress::kShowAfterMs);
    MSG    msg  = {};



    if (wait != WAIT_TIMEOUT || m_shell.m_hwnd == nullptr)
    {
        return;
    }

    m_dialog = StateSaveProgressDialog::Open (m_shell.m_hwnd, true, &m_shell.m_chrome->GetTheme(), m_progress);

    while (m_dialog != nullptr && wait != WAIT_OBJECT_0 && wait != WAIT_FAILED)
    {
        wait = MsgWaitForMultipleObjects (1, &thread, FALSE, StateSaveProgressDialog::kTickMs, QS_ALLINPUT);

        while (PeekMessageW (&msg, m_dialog->GetHwnd(), 0, 0, PM_REMOVE) && msg.message != WM_QUIT)
        {
            if (!TryProcessDialogMessage (msg))
            {
                TranslateMessage (&msg);
                DispatchMessageW (&msg);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStateSave::SetTimer
//
////////////////////////////////////////////////////////////////////////////////

void ShellStateSave::SetTimer (UINT delayMs)
{
    HRESULT  hr = S_OK;



    if (m_shell.m_host != nullptr)
    {
        hr = m_shell.m_host->SetTimer ((UINT_PTR) AppTimerId::ShellStateSave, delayMs);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStateSave::OnStarted
//
////////////////////////////////////////////////////////////////////////////////

void ShellStateSave::OnStarted()
{
    if (m_progress.IsSaving())
    {
        SetTimer ((UINT) StateSaveProgress::kShowAfterMs);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStateSave::OnTimer
//
//  The timer is set again when it fires just before the save is due.
//
////////////////////////////////////////////////////////////////////////////////

void ShellStateSave::OnTimer()
{
    HRESULT  hr = S_OK;



    if (m_shell.m_host != nullptr)
    {
        hr = m_shell.m_host->KillTimer ((UINT_PTR) AppTimerId::ShellStateSave);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    if (m_progress.IsDue (GetTickCount64()) && m_shell.m_hwnd != nullptr)
    {
        m_dialog = StateSaveProgressDialog::Open (m_shell.m_hwnd, false, &m_shell.m_chrome->GetTheme(), m_progress);
    }
    else if (m_progress.IsSaving())
    {
        SetTimer (kRetryMs);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStateSave::TryProcessDialogMessage
//
////////////////////////////////////////////////////////////////////////////////

bool ShellStateSave::TryProcessDialogMessage (const MSG & msg)
{
    return m_dialog != nullptr && m_dialog->GetKeyRouter().ProcessDialogMessage (msg);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStateSave::IsDialogActive
//
////////////////////////////////////////////////////////////////////////////////

bool ShellStateSave::IsDialogActive() const
{
    return m_dialog != nullptr && m_dialog->GetHwnd() != nullptr && m_dialog->GetHwnd() == GetActiveWindow();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStateSave::CloseDialog
//
////////////////////////////////////////////////////////////////////////////////

void ShellStateSave::CloseDialog()
{
    m_dialog.reset();
}
