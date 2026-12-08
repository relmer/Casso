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
    ExternalDrive,
    MouseConnect,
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

    static WindowCommandRoute  GetCommandRoute (int id);

    explicit WindowCommandManager (EmulatorShell & shell);

    void  HandleCommand        (WORD commandId);
    bool  OnCommand            (HWND hwnd, int id);

    void  OnFileCommand          (int id);
    void  OnEditCommand          (int id);
    void  OnMachineCommand       (int id);
    void  OnViewCommand          (int id);
    void  ZoomWindow             (int stepPercent);
    int   GetZoomPercent         ();
    void  SetZoomPercent         (int percent);
    bool  IsBelowMinimumClient   (const SIZE & client);
    void  SetWindowClientSize    (int clientW, int clientH);
    void  GrowClientAhead        (int clientW, int clientH, const RECT & rcCurrentClient);
    void  OnDiskCommand          (int id);
    void  OpenCassoExplorer      ();
    void  OnPrinterCommand       (int id);
    void  OnHelpCommand          (int id);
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

    // How a delivery attempt ended, reported separately from the HRESULT.
    // Backing out of a dialog is not a failure, so it must not ride on the
    // result code: an HRESULT that means "worked, but not the way you
    // assume" can only be decoded by reading the callee.
    enum class PrintOutcome
    {
        Delivered,   // reached the spooler, or the file was written
        Canceled,    // the user backed out -- nothing was delivered, no error
    };

    // One arm each for the strip-level printer commands, so OnPrinterCommand
    // stays dispatch. Each owns restarting the printer worker on every path it
    // takes -- the caller stopped it so the raster could be read from a
    // quiesced worker, and nothing prints again until someone restarts it.
    void  OnPrinterNoPage  (int id, class PrinterJob * job);
    void  OnPrinterCopy    (class PrinterJob * job);
    void  OnPrinterDiscard (class PrinterJob * job);
    void  OnPrinterDeliver (class PrinterJob * job, bool print);

    // Renders the strip to a PNG the user picks through IFileSaveDialog
    // (defaulting to <Pictures>\Casso Prints and a timestamped name), at the
    // configured dpi / dot style. Reports dialog cancellation through
    // outOutcome; hr means only success or failure.
    HRESULT  SavePrintoutAs (const class PrintRaster & raster, fs::path & outFile, PrintOutcome & outOutcome);

    // Delivers the strip to a Windows printer via the standard print dialog:
    // paginates (PrintPagination) and StretchDIBits each page's rendered span.
    // Cancellation -- of the dialog up front, or mid-job from the spooler --
    // comes back as outOutcome, not as a result code. Pure Win32 GDI edge.
    HRESULT  PrintToWindowsPrinter (const class PrintRaster & raster, std::wstring & failedStage, PrintOutcome & outOutcome);

    // Result dialog for the async modern print session (posted back as
    // IDM_PRINTER_MODERN_SENT / _FAILED from its completion callback).
    void     OnModernPrintResult   (bool succeeded);

    // Copies the strip to the clipboard as a bitmap (CF_DIB) and, when it fits,
    // a registered "PNG" blob, at the configured dpi / dot style. Does not
    // consume the strip. Pure Win32 clipboard edge (render/encode are core).
    HRESULT  CopyPrintoutToClipboard (const class PrintRaster & raster);

    // Print-path helpers. Every reader is a WindowCommandManager method, so
    // they belong to the class rather than to the translation unit.
    static HRESULT  HrFromSpoolResult         (int ret, const wchar_t * call, int pageIx);
    static void     PrimeDefaultPrinterDriver ();
    static HDC      CreateDcFromDevNames      (const PRINTDLGW & pd);
    static HRESULT  BlitRgbaToDc              (HDC hdc, const struct RgbaImage & img, int pageW, int pageH, int outputDpi);

    EmulatorShell &  m_shell;
};
