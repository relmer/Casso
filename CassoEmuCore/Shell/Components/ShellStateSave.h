#pragma once

#include "Pch.h"

#include "Shell/StateSaveProgress.h"

class EmulatorShell;
class StateSaveProgressDialog;
struct MachineStateError;





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStateSave
//
//  Writes the machine's state files, and opens the progress dialog for a save
//  that runs long.
//
////////////////////////////////////////////////////////////////////////////////

class ShellStateSave
{
public:
    explicit ShellStateSave (EmulatorShell & shell);
    ~ShellStateSave ();

    //  The thread that owns the machine. The UI thread opens the dialog.
    //  `history` is the file's history section, empty for none.
    HRESULT  Write       (const std::filesystem::path & path, const std::vector<Byte> & thumbnail, const std::vector<Byte> & history, MachineStateError & outError);

    //  UI thread, with the CPU thread stopped and the window closing. The
    //  save runs on a new thread while this one draws the dialog.
    HRESULT  WriteAtExit (const std::filesystem::path & path, const std::vector<Byte> & thumbnail, const std::vector<Byte> & history, MachineStateError & outError);

    //  UI thread. The save's message starts the timer, and the timer opens
    //  the dialog.
    void     OnStarted   ();
    void     OnTimer     ();

    //  UI thread. Whether the dialog used the message, one of its keys.
    bool     TryProcessDialogMessage (const MSG & msg);
    bool     IsDialogActive          () const;
    void     CloseDialog             ();

private:
    static constexpr UINT  kRetryMs = 50;

    HRESULT  WriteFile        (const std::filesystem::path & path, const std::vector<Byte> & thumbnail, const std::vector<Byte> & history, MachineStateError & outError);
    void     SetTimer         (UINT delayMs);
    void     WaitWithDialog   (HANDLE thread);

    EmulatorShell                             & m_shell;
    StateSaveProgress                           m_progress;
    std::unique_ptr<StateSaveProgressDialog>    m_dialog;
};
