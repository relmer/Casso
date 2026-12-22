#pragma once

#include "Pch.h"
#include "Shell/DiskMru.h"


class EmulatorShell;





// The handler WindowCommandManager::OnCommand calls for a command id. None
// means the id is dropped.
enum class WindowCommandRoute
{
    None,
    File,
    Edit,
    Machine,
    Disk,
    View,
    Printer,
    PrinterPreview,
    PrinterModernSent,
    PrinterModernFailed,
    Help,
    History,
    ExternalDrive,
    MouseConnect,
};

// What a machine restart command does: a reset or a reboot is posted to the
// machine as it is, and the power cycle warning appears before a power cycle.
enum class MachineRestart
{
    None,
    Reset,
    Reboot,
    PowerCycle,
};





////////////////////////////////////////////////////////////////////////////////
//
//  WindowCommandManager
//
//  Owner of the Win32 command dispatch path: the public command pump
//  (HandleCommand), the WM_COMMAND id-range demux (OnCommand), every
//  per-menu-group OnFooCommand handler, the WM_INITMENUPOPUP menu
//  state-caching tick. It has a back-reference
//  to EmulatorShell and is declared a friend of that class so it can
//  reach the shell members the command handlers operate on. No new
//  global state is added; the back-reference is the only coupling.
//
////////////////////////////////////////////////////////////////////////////////

class WindowCommandManager
{
public:
    // Turn a failure HRESULT into a "0xXXXXXXXX -- <system text>" detail line
    // for an error dialog: the friendly sentence is for humans; this trailer
    // is the hr + OS message for nerds (and bug reports). A Win32-wrapped code
    // (HRESULT_FROM_WIN32) resolves to its GetLastError text; other HRESULTs
    // resolve where the system has a message and degrade to just the hex code.
    //
    // Public because it is no longer print-specific: the salvage failure
    // dialog wants the same trailer, and error dialogs should read alike.
    static std::wstring  FormatSystemError (HRESULT hr);

    static WindowCommandRoute  GetCommandRoute   (int id);
    static MachineRestart      GetMachineRestart (int id);

    explicit WindowCommandManager (EmulatorShell & shell);

    void  HandleCommand        (WORD commandId);
    bool  OnCommand            (HWND hwnd, int id);

    //  Whether a handler has a case for the command, found without running
    //  it, so a test can check that every menu command has one.
    bool  IsHandled            (int id);

    bool  OnFileCommand          (int id);
    bool  OnEditCommand          (int id);
    bool  OnMachineCommand       (int id);
    bool  OnViewCommand          (int id);
    void  ZoomWindow             (int stepPercent);
    int   GetZoomPercent         ();
    void  SetZoomPercent         (int percent);
    bool  IsBelowMinimumClient   (const SIZE & client);
    void  SetWindowClientSize    (int clientW, int clientH);
    void  GrowClientAhead        (int clientW, int clientH, const RECT & rcCurrentClient);
    bool  OnDiskCommand          (int id);
    void  OpenCassoExplorer      ();
    void  OnPrinterCommand       (int id);
    bool  OnHelpCommand          (int id);
    void  OnExternalDriveCommand (int id);
    void  OnMouseConnectCommand  (int id);

    bool  OnInitMenuPopup      (HWND hwnd, HMENU hMenu, UINT itemIndex, bool isWindowMenu);

    //  Where new disks and tapes are created: the last create's folder while it
    //  still exists, otherwise Documents\Casso Disks, created on demand.
    std::wstring  GetDiskCreateFolder ();

    // The create-a-blank-disk flow: dialog -> BlankDiskBuilder -> atomic
    // write -> Mount.

private:
    static constexpr int  kZoomStepPercent  = 10;
    static constexpr int  kMinZoomPercent   = 50;
    static constexpr int  kMaxZoomPercent   = 500;
    static constexpr int  kFullZoomPercent  = 100;
    static constexpr int  kMaxResizePasses  = 3;

    struct ZoomGeometry
    {
        int  framebufferW = 0;
        int  framebufferH = 0;
        int  insetW       = 0;
        int  insetH       = 0;
        int  percent      = 0;
    };

    bool  TryGetZoomGeometry       (ZoomGeometry & out);
    void  ResizeClientUntilSettled (const std::function<bool (SIZE & outTarget)> & getTarget);
    bool  Dispatch                 (int id);

    EmulatorShell &  m_shell;
    bool             m_isProbing = false;
};
