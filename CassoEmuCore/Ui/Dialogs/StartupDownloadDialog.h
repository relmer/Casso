#pragma once

#include "Pch.h"


class    DxuiButton;
class    IDxuiTheme;
class    DxuiCheckbox;
class    DxuiLabel;
class    DxuiDpiScaler;
struct   DialogInputEvent;
struct   DialogPaintContext;





////////////////////////////////////////////////////////////////////////////////
//
//  StartupDownloadDialog
//
//  Single themed DX dialog that downloads every asset Casso needs to
//  boot (missing ROMs, optional Disk II drive audio, ...) in one
//  unified user experience. The caller assembles a `StartupDownloadSet`
//  describing each missing asset and a closure that knows how to fetch
//  it; the dialog drives the downloads on a worker thread, paints live
//  per-asset progress, and lets the user Exit cleanly (canceling any
//  in-flight work and removing partial files) at any point.
//
//  DxuiButton policy:
//    * If any ROM is missing  -> [Download] [Exit]      (no Skip; can't boot
//                                                        without ROMs)
//    * Otherwise              -> [Download] [Skip] [Exit]
//
//  After the user clicks Download, the Download button is relabeled
//  "Downloading..." and disabled, the Skip button is hidden, and Exit
//  remains active. Exit cancels in-flight downloads, deletes any
//  partial files, and returns `Exit`.
//
////////////////////////////////////////////////////////////////////////////////



enum class StartupAssetKind
{
    Rom,
    DriveAudio,
    BootDisk
};



struct StartupAssetEntry
{
    StartupAssetKind                  kind          = StartupAssetKind::Rom;
    std::wstring                      groupLabel;         // tree parent ("Apple //e ROMs")
    std::wstring                      displayName;        // tree leaf ("Apple //e ROM")
    std::wstring                      kindLabel;          // e.g. "ROM" / "Drive audio"
    std::wstring                      source;             // human-readable origin ("AppleWin (GitHub)")

    // A catalog asset's sources in the order they are tried, and the index of
    // the one being tried or that served the file, which the row shows in
    // place of `source`. The worker thread writes the index.
    std::vector<std::wstring>               sourceLabels;
    std::shared_ptr<std::atomic<size_t>>    sourceIndex;

    std::vector<std::filesystem::path>  destPaths;   // every file produced (for cleanup)
    std::uint64_t                       expectedBytes = 0;   // 0 = unknown
    using DownloadFn = std::function<HRESULT (std::atomic<std::uint64_t> & bytesDone,
                                              std::atomic<bool>          & cancel,
                                              std::string                & outError)>;

    bool                                selectable    = true;   // user can toggle the checkbox?
    bool                                selected      = true;   // initial / current checkbox state

    // Performs the entire fetch (HTTP + decode + write). MUST update
    // `bytesDone` as bytes are received and MUST check `cancel`
    // between chunks; on cancel, return E_ABORT and leave any partial
    // file on disk -- the dialog removes it after worker join. On
    // failure, fill `outError` with a short user-facing message.
    DownloadFn                          downloadFn;
};



struct StartupDownloadSet
{
    std::vector<StartupAssetEntry>  entries;

    bool  IsEmpty      () const { return entries.empty(); }
    bool  RequiresRoms () const
    {
        for (const StartupAssetEntry & entry : entries)
        {
            // A ROM the machine cannot boot without is not selectable; a
            // replacement for one already on disk is, and can be skipped.
            if (entry.kind == StartupAssetKind::Rom && !entry.selectable)
            {
                return true;
            }
        }

        return false;
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  StartupDownloadPrompt
//
//  The dialog's text and look when it is opened for an asset outside
//  startup, from Settings: its own title and intro, Cancel in place of
//  Exit, the live theme, and centered on its owner.
//
////////////////////////////////////////////////////////////////////////////////

struct StartupDownloadPrompt
{
    std::wstring        title;
    std::wstring        intro;
    const IDxuiTheme *  theme = nullptr;
};





enum class StartupDownloadResult
{
    NothingToDo,
    AllDone,
    PartialDone,
    Skipped,
    Exit
};



class StartupDownloadDialog
{
public:
    static StartupDownloadResult  Show (HINSTANCE                hInstance,
                                        HWND                     hwndOwner,
                                        std::string_view         themeName,
                                        const std::wstring     & machineDisplayName,
                                        StartupDownloadSet     & set,
                                        const StartupDownloadPrompt * prompt = nullptr);

private:
    enum class  EntryStatus;
    struct      EntryRuntime;
    struct      DialogState;
    struct      RowMetrics;


    static const std::wstring & GetSourceText (const StartupAssetEntry & entry);

    static void                WorkerThreadProc   (DialogState * state, size_t index);
    static void                StartWorkers       (DialogState & state);
    static void                JoinAllWorkers     (DialogState & state);
    static void                RemovePartialFiles (DialogState & state);
    static std::wstring        FormatStatusText   (const EntryRuntime & rt, std::uint64_t expected);
    static float               MeasureSourceColumnPx (DialogPaintContext        & ctx,
                                                      const StartupDownloadSet  & set,
                                                      const RowMetrics          & m);
    static void                PaintGroupHeader   (DialogPaintContext  & ctx,
                                                      DxuiLabel               & hdrLabel,
                                                      const std::wstring  & groupLabel,
                                                      const RowMetrics    & m,
                                                      float                 y);
    static void                PaintEntryRow         (DialogPaintContext       & ctx,
                                                      const StartupAssetEntry  & entry,
                                                      DxuiCheckbox                 & cb,
                                                      DxuiLabel                    & sourceLabel,
                                                      DxuiLabel                    & statusLabel,
                                                      const std::wstring       & status,
                                                      bool                       downloading,
                                                      bool                       showStatus,
                                                      const RowMetrics         & m,
                                                      float                      y);
    static void                PaintBody             (DialogPaintContext  & ctx,
                                                      StartupDownloadSet  & set,
                                                      DialogState         & state);
    static std::optional<int>  HandleBodyInput       (const DialogInputEvent & ev, DialogState & state);
};
