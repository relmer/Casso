#include "Pch.h"

#include "Core/ThreadName.h"
#include "StartupDownloadDialog.h"

#include "DownloadBodyPanel.h"
#include "DownloadContentPanel.h"
#include "DownloadDialog.h"

#include "DialogDefinition.h"
#include "../Chrome/CassoTheme.h"
#include "AssetBootstrap.h"
#include "Core/UnicodeSymbols.h"


namespace fs = std::filesystem;


static constexpr int    s_kRowHeightDp        = 28;
static constexpr int    s_kRowGapDp           = 2;
static constexpr int    s_kBodyWidthDp        = 720;
static constexpr int    s_kHeaderHeightDp     = 26;
static constexpr int    s_kHeaderGapAboveDp   = 12;
static constexpr float  s_kFontDp             = 13.0f;
static constexpr float  s_kHeaderFontDp       = 13.0f;
static constexpr float  s_kSourceColumnDp     = 130.0f;
static constexpr float  s_kStatusColumnDp     = 64.0f;
static constexpr float  s_kColumnGapDp        = 12.0f;
static constexpr unsigned int  s_kTickIntervalMs = 100;





////////////////////////////////////////////////////////////////////////////////
//
//  StartupDownloadDialog: nested type definitions
//
////////////////////////////////////////////////////////////////////////////////

enum class StartupDownloadDialog::EntryStatus
{
    Pending,
    Downloading,
    Done,
    Failed,
    Canceled,
    Skipped
};



struct StartupDownloadDialog::EntryRuntime
{
    std::atomic<std::uint64_t>  bytesDone    {0};
    std::atomic<int>            status       {(int) EntryStatus::Pending};
    std::string                 errorMsg;
    bool                        startedWrite = false;
};



struct StartupDownloadDialog::DialogState
{
    StartupDownloadSet         * set             = nullptr;
    std::vector<EntryRuntime>    runtime;
    std::vector<DxuiCheckbox>    checkboxes;   // parallel to entries
    std::vector<std::thread>     workers;
    std::atomic<bool>            cancelFlag      {false};
    std::atomic<int>             workersInFlight {0};
    std::atomic<bool>            anyFailed       {false};
    bool                         downloading     = false;
    bool                         finished        = false;
    bool                         showStatus      = false;   // gates per-row status text
    int                          bodyOriginXPx   = 0;
    int                          bodyOriginYPx   = 0;
    StartupDownloadResult        result          = StartupDownloadResult::Skipped;
};



struct StartupDownloadDialog::RowMetrics
{
    float  x         = 0.0f;
    float  fullW     = 0.0f;
    float  rowH      = 0.0f;
    float  headerH   = 0.0f;
    float  headerGap = 0.0f;
    float  gap       = 0.0f;
    float  sourceW   = 0.0f;
    float  statusW   = 0.0f;
    float  colGap    = 0.0f;
};





////////////////////////////////////////////////////////////////////////////////
//
//  WorkerThreadProc
//
//  Downloads one asset on a worker thread and publishes its outcome.
//
//  Downloading off the UI thread is what keeps the progress dialog painting
//  and its Cancel button responsive while a fetch is in flight -- the whole
//  reason this dialog exists rather than a blocking wait.
//
//  All cross-thread state is ATOMIC and write-only from here: the status, the
//  byte counter, and the in-flight count. The UI thread polls them each frame
//  and never writes back, so there is no lock on the progress path.
//
//  Cancellation is cooperative. The flag is passed into the downloader, which
//  is expected to notice it and return E_ABORT -- and both that code and the
//  flag itself are checked here, since a downloader may finish normally in the
//  same instant the user cancels.
//
//  A canceled entry is deliberately NOT marked failed, so cancelling does not
//  raise the any-failed flag and produce an error report for something the
//  user chose.
//
//  The in-flight counter is decremented LAST, after the status is published,
//  so a UI thread that sees the count hit zero is guaranteed to see every
//  final status.
//
////////////////////////////////////////////////////////////////////////////////

void StartupDownloadDialog::WorkerThreadProc (DialogState * state, size_t index)
{
    StartupAssetEntry & entry = state->set->entries[index];
    EntryRuntime      & rt    = state->runtime[index];
    HRESULT             hr    = S_OK;



    ThreadName::Set (L"Casso ROM download");

    rt.status.store ((int) EntryStatus::Downloading, std::memory_order_relaxed);
    rt.startedWrite = true;

    if (entry.downloadFn)
    {
        hr = entry.downloadFn (rt.bytesDone, state->cancelFlag, rt.errorMsg);
    }
    else
    {
        rt.errorMsg = "No downloader registered";
        hr = E_NOTIMPL;
    }

    if (hr == E_ABORT || state->cancelFlag.load (std::memory_order_relaxed))
    {
        rt.status.store ((int) EntryStatus::Canceled, std::memory_order_relaxed);
    }
    else if (FAILED (hr))
    {
        rt.status.store ((int) EntryStatus::Failed, std::memory_order_relaxed);
        state->anyFailed.store (true, std::memory_order_relaxed);
    }
    else
    {
        rt.status.store ((int) EntryStatus::Done, std::memory_order_relaxed);
    }

    state->workersInFlight.fetch_sub (1, std::memory_order_acq_rel);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartWorkers
//
////////////////////////////////////////////////////////////////////////////////

void StartupDownloadDialog::StartWorkers (DialogState & state)
{
    for (size_t i = 0; i < state.set->entries.size(); i++)
    {
        if (!state.set->entries[i].selected)
        {
            state.runtime[i].status.store ((int) EntryStatus::Skipped, std::memory_order_relaxed);
            continue;
        }

        state.workersInFlight.fetch_add (1, std::memory_order_acq_rel);
        state.workers.emplace_back (WorkerThreadProc, &state, i);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  JoinAllWorkers
//
////////////////////////////////////////////////////////////////////////////////

void StartupDownloadDialog::JoinAllWorkers (DialogState & state)
{
    for (std::thread & t : state.workers)
    {
        if (t.joinable())
        {
            t.join();
        }
    }

    state.workers.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RemovePartialFiles
//
//  Deletes the output of any download that did not finish, so a cancelled or
//  failed run leaves nothing truncated on disk.
//
//  A half-written ROM is worse than a missing one. Missing, the bootstrap
//  offers to fetch it again; truncated, it looks present and the machine boots
//  into garbage with no obvious cause.
//
//  Two conditions guard each delete, and both are needed. A DONE entry is
//  skipped so a partially-cancelled run keeps everything that actually
//  completed, and an entry that never STARTED writing is skipped so a file
//  already on disk from a previous session is not deleted by a run that never
//  touched it.
//
//  Delete failures are ignored: the file may be locked or already gone, and
//  neither is worth an error at the end of a run the user just cancelled.
//
////////////////////////////////////////////////////////////////////////////////

void StartupDownloadDialog::RemovePartialFiles (DialogState & state)
{
    std::error_code  ec;



    for (size_t i = 0; i < state.set->entries.size(); i++)
    {
        EntryStatus  s = (EntryStatus) state.runtime[i].status.load (std::memory_order_relaxed);

        if (s == EntryStatus::Done)
        {
            continue;
        }

        if (!state.runtime[i].startedWrite)
        {
            continue;
        }

        for (const fs::path & p : state.set->entries[i].destPaths)
        {
            if (!p.empty())
            {
                fs::remove (p, ec);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FormatStatusText
//
//  The right-hand cell of one asset row. Every state but Downloading is a
//  fixed word; Downloading is the only one that has to be computed, so it
//  falls through the switch to the percentage below.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring StartupDownloadDialog::FormatStatusText (const EntryRuntime & rt, std::uint64_t expected)
{
    EntryStatus    s       = (EntryStatus) rt.status.load (std::memory_order_relaxed);
    std::uint64_t  done    = rt.bytesDone.load (std::memory_order_relaxed);
    std::wstring   text;
    wchar_t        buf[16] = {};
    int            pct     = 0;



    switch (s)
    {
        case EntryStatus::Pending:     text = L"Waiting";  break;
        case EntryStatus::Skipped:     text = L"";         break;
        case EntryStatus::Done:        text = L"Done";     break;
        case EntryStatus::Failed:      text = L"Failed";   break;
        case EntryStatus::Canceled:    text = L"Canceled"; break;

        case EntryStatus::Downloading:
            if (expected == 0)
            {
                // Unknown size (no Content-Length): a busy indicator is the
                // most honest thing we can show -- any percentage would be
                // invented.
                text = L"...";
            }
            else
            {
                // Clamped: a server that sends more than it promised must not
                // read as "137%".
                pct = (int) ((100ull * done) / expected);
                if (pct > 100)
                {
                    pct = 100;
                }

                swprintf_s (buf, L"%d%%", pct);
                text = buf;
            }

            break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MeasureSourceColumnPx
//
//  Pixel width the source column needs to hold its longest origin string on
//  a single line.
//
//  The column was a fixed 130 dip, five dip short of "OpenEmulator (GitHub)",
//  so the two drive-audio rows broke their source across two lines. Taking
//  the width from the strings the list actually carries keeps the next
//  longer label from doing the same.
//
//  Two limits bracket the measurement. The floor is the old fixed width, so
//  a list of short sources keeps the layout it has always had. The ceiling
//  is what remains once the widest checkbox label has its room, so the
//  column can only grow into space the name column does not need -- widening
//  it past that would trade a wrapped source for an ellipsized name.
//
//  The gutter is what keeps a measured column from clipping anyway: the row
//  rects are truncated to whole pixels on the way out, so a column cut to
//  the exact glyph extent loses a fraction of its last character. Both
//  measurements carry it -- the name column reaches its exact width
//  whenever the ceiling binds, and would ellipsize the very label the
//  ceiling is there to keep whole. The label inset mirrors DxuiCheckbox's
//  16 dip box plus its 6 dip label gap, dead space at the head of the row
//  that no name can use.
//
////////////////////////////////////////////////////////////////////////////////

float StartupDownloadDialog::MeasureSourceColumnPx (
    DialogPaintContext        & ctx,
    const StartupDownloadSet  & set,
    const RowMetrics          & m)
{
    constexpr float  kGutterDp     = 8.0f;
    constexpr float  kLabelInsetDp = 22.0f;
    HRESULT          hr            = S_OK;
    float            fontPx        = s_kFontDp          * ctx.dpiScale;
    float            floorPx       = s_kSourceColumnDp  * ctx.dpiScale;
    float            sourcePx      = floorPx;
    float            namePx        = 0.0f;
    float            ceilingPx     = 0.0f;
    float            w             = 0.0f;
    float            h             = 0.0f;



    for (const StartupAssetEntry & entry : set.entries)
    {
        // A measurement that fails leaves w at zero, which simply loses to
        // the floor below.
        hr = ctx.text->MeasureString (entry.source.c_str(), fontPx, DxuiTheme::GetUiFace(), w, h);
        IGNORE_RETURN_VALUE (hr, S_OK);

        sourcePx = std::max (sourcePx, std::ceil (w) + kGutterDp * ctx.dpiScale);

        // A backup's label replaces the primary's when the primary fails.
        for (const std::wstring & label : entry.sourceLabels)
        {
            hr = ctx.text->MeasureString (label.c_str(), fontPx, DxuiTheme::GetUiFace(), w, h);
            IGNORE_RETURN_VALUE (hr, S_OK);

            sourcePx = std::max (sourcePx, std::ceil (w) + kGutterDp * ctx.dpiScale);
        }

        hr = ctx.text->MeasureString (entry.displayName.c_str(), fontPx, DxuiTheme::GetUiFace(), w, h);
        IGNORE_RETURN_VALUE (hr, S_OK);

        namePx = std::max (namePx, std::ceil (w) + (kLabelInsetDp + kGutterDp) * ctx.dpiScale);
    }

    ceilingPx = m.fullW - namePx - m.statusW - m.colGap * 2.0f;

    return std::max (std::min (sourcePx, ceilingPx), floorPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSourceText
//
//  The label of the source being tried or that served the file, for a
//  catalog asset; the fixed origin otherwise.
//
////////////////////////////////////////////////////////////////////////////////

const std::wstring & StartupDownloadDialog::GetSourceText (const StartupAssetEntry & entry)
{
    size_t  index = 0;



    if (entry.sourceIndex == nullptr || entry.sourceLabels.empty())
    {
        return entry.source;
    }

    index = std::min (entry.sourceIndex->load(), entry.sourceLabels.size() - 1);

    return entry.sourceLabels[index];
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintGroupHeader
//
////////////////////////////////////////////////////////////////////////////////

void StartupDownloadDialog::PaintGroupHeader (
    DialogPaintContext   & ctx,
    DxuiLabel                & hdrLabel,
    const std::wstring   & groupLabel,
    const RowMetrics     & m,
    float                  y)
{
    hdrLabel.SetText (groupLabel);
    hdrLabel.SetRect ({ (LONG) m.x, (LONG) y,
                        (LONG) (m.x + m.fullW), (LONG) (y + m.headerH) });
    hdrLabel.Paint   (*ctx.text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintEntryRow
//
//  Paints one tree-leaf row: DxuiCheckbox + (label inside checkbox) on the
//  left, dim source column, optional right-aligned status.
//
////////////////////////////////////////////////////////////////////////////////

void StartupDownloadDialog::PaintEntryRow (
    DialogPaintContext        & ctx,
    const StartupAssetEntry   & entry,
    DxuiCheckbox                  & cb,
    DxuiLabel                     & sourceLabel,
    DxuiLabel                     & statusLabel,
    const std::wstring        & status,
    bool                        downloading,
    bool                        showStatus,
    const RowMetrics          & m,
    float                       y)
{
    float  cbAvailW = m.fullW - m.sourceW - m.statusW - m.colGap * 2.0f;
    RECT   cbRect   = { (LONG) m.x,
                        (LONG) y,
                        (LONG) (m.x + cbAvailW),
                        (LONG) (y + m.rowH) };



    cb.SetChecked         (entry.selected);
    cb.SetEnabled         (entry.selectable && !downloading);
    cb.SetRect            (cbRect);
    cb.SetLabel           (entry.displayName);
    cb.SetSingleLineLabel (true);   // ellipsize; never wrap into the next row
    cb.Paint              (*ctx.painter, *ctx.text, *ctx.theme);

    sourceLabel.SetText (GetSourceText (entry));
    sourceLabel.SetRect ({ (LONG) (m.x + cbAvailW + m.colGap), (LONG) y,
                           (LONG) (m.x + cbAvailW + m.colGap + m.sourceW), (LONG) (y + m.rowH) });
    sourceLabel.Paint   (*ctx.text);

    if (showStatus && entry.selected)
    {
        statusLabel.SetText (status);
        statusLabel.SetRect ({ (LONG) (m.x + m.fullW - m.statusW), (LONG) y,
                               (LONG) (m.x + m.fullW),             (LONG) (y + m.rowH) });
        statusLabel.Paint   (*ctx.text);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintBody
//
//  Single-line tree rows. Group headers are bold no-row; each entry row
//  paints a DxuiCheckbox widget on the left, then a dim source label, then
//  (when status is showing) a right-aligned percent / Done / Failed
//  indicator.
//
////////////////////////////////////////////////////////////////////////////////

void StartupDownloadDialog::PaintBody (
    DialogPaintContext & ctx,
    StartupDownloadSet & set,
    DialogState        & state)
{
    RowMetrics  m           = {};
    float       y           = 0.0f;
    uint32_t    fg          = 0;
    uint32_t    fgDim       = 0;
    uint32_t    hdrFg       = 0;
    wstring     curGroup;
    DxuiLabel   hdrLabel;
    DxuiLabel   sourceLabel;
    DxuiLabel   statusLabel;



    if (ctx.painter == nullptr || ctx.text == nullptr || ctx.theme == nullptr)
    {
        return;
    }

    m.x         = (float) ctx.customBodyRect.left;
    m.fullW     = (float) (ctx.customBodyRect.right - ctx.customBodyRect.left);
    m.rowH      = (float) s_kRowHeightDp      * ctx.dpiScale;
    m.headerH   = (float) s_kHeaderHeightDp   * ctx.dpiScale;
    m.headerGap = (float) s_kHeaderGapAboveDp * ctx.dpiScale;
    m.gap       = (float) s_kRowGapDp         * ctx.dpiScale;
    m.sourceW   = s_kSourceColumnDp           * ctx.dpiScale;
    m.statusW   = s_kStatusColumnDp           * ctx.dpiScale;
    m.colGap    = s_kColumnGapDp              * ctx.dpiScale;

    // Measured last: the fit reads the columns already set above, and the
    // fixed width it replaces is only this column's floor.
    m.sourceW   = MeasureSourceColumnPx (ctx, set, m);

    y     = (float) ctx.customBodyRect.top;
    fg    = ctx.theme->dropdownItemText;
    fgDim = (fg & 0x00FFFFFFu) | 0x70000000u;
    hdrFg = ctx.theme->titleText;

    state.bodyOriginXPx = ctx.customBodyRect.left;
    state.bodyOriginYPx = ctx.customBodyRect.top;

    hdrLabel.Layout         (hdrLabel.GetBounds(), ctx.scaler);
    hdrLabel.SetFontSizeDip (s_kHeaderFontDp);
    hdrLabel.SetColor       (hdrFg);
    hdrLabel.SetFontWeight  (DxuiFontWeight::Bold);

    sourceLabel.Layout         (sourceLabel.GetBounds(), ctx.scaler);
    sourceLabel.SetFontSizeDip (s_kFontDp);
    sourceLabel.SetColor       (fgDim);
    sourceLabel.SetElide       (DxuiElide::Tail);

    statusLabel.Layout         (statusLabel.GetBounds(), ctx.scaler);
    statusLabel.SetFontSizeDip (s_kFontDp);
    statusLabel.SetColor       (fg);
    statusLabel.SetTextAlign   (DxuiTextRenderer::HAlign::Right, DxuiTextRenderer::VAlign::Center);

    for (DxuiCheckbox & checkbox : state.checkboxes)
    {
        checkbox.Layout (checkbox.GetBounds(), ctx.scaler);
    }

    for (size_t i = 0; i < set.entries.size(); i++)
    {
        const StartupAssetEntry & entry  = set.entries[i];
        const EntryRuntime      & rt     = state.runtime[i];
        std::wstring              status = state.showStatus
                                              ? FormatStatusText (rt, entry.expectedBytes)
                                              : wstring();

        if (entry.groupLabel != curGroup)
        {
            // Margin above every group header -- including the first, so
            // the header clears the intro paragraph above the body. The
            // height reservation counts this gap for all headers, so
            // applying it uniformly keeps paint and reserved height in
            // step (no dead space at the bottom).
            y += m.headerGap;

            curGroup = entry.groupLabel;
            PaintGroupHeader (ctx, hdrLabel, curGroup, m, y);
            y += m.headerH + m.gap;
        }

        PaintEntryRow (ctx, entry, state.checkboxes[i], sourceLabel, statusLabel,
                       status, state.downloading, state.showStatus, m, y);
        y += m.rowH + m.gap;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandleBodyInput
//
//  Forwards mouse events to per-row DxuiCheckbox widgets. Coordinates arrive
//  body-relative; the DxuiCheckbox widget hit-tests against absolute window
//  coordinates (the same space its rect is set to during paint), so the
//  cached body origin is added back.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> StartupDownloadDialog::HandleBodyInput (const DialogInputEvent & ev, DialogState & state)
{
    int  absX = 0;
    int  absY = 0;



    // Once the workers are running the selection is locked in -- letting a
    // checkbox toggle now would disagree with what is already downloading.
    if (!state.downloading)
    {
        absX = ev.xPx + state.bodyOriginXPx;
        absY = ev.yPx + state.bodyOriginYPx;

        for (DxuiCheckbox & cb : state.checkboxes)
        {
            switch (ev.kind)
            {
                case DialogInputEvent::Kind::LeftButtonDown:
                    cb.OnLButtonDown (absX, absY);
                    break;

                case DialogInputEvent::Kind::LeftButtonUp:
                    cb.OnLButtonUp (absX, absY);
                    break;

                case DialogInputEvent::Kind::MouseMove:
                    cb.SetMouseHover (absX, absY);
                    break;

                case DialogInputEvent::Kind::KeyDown:
                    break;
            }
        }
    }

    // Never claims a command id: the checkboxes mutate the entries in place,
    // and only the button row can close this dialog.
    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartupDownloadDialog::Show
//
//  Constructs and modally displays the unified startup-asset download
//  dialog through the Dxui host: an intro label above a per-asset checkbox
//  list with live progress, plus Download / Skip / Exit buttons. Download
//  starts the workers in place (the button stays open and relabels); a tick
//  polls the workers and closes when done. On exit, cancels + joins any
//  still-running workers, scrubs partial files, and returns the chosen
//  StartupDownloadResult.
//
////////////////////////////////////////////////////////////////////////////////

StartupDownloadResult StartupDownloadDialog::Show (HINSTANCE                hInstance,
                                                   HWND                     hwndOwner,
                                                   std::string_view         themeName,
                                                   const std::wstring     & machineDisplayName,
                                                   StartupDownloadSet     & set,
                                                   const StartupDownloadPrompt * prompt)
{
    constexpr int  s_kLineHeightDip = 20;
    constexpr int  s_kIntroPadDip   = 8;
    constexpr int  s_kChromeDip     = 120;   // caption + content pad*2 + button row
    bool           requiresRoms     = false;
    int            rowCount         = 0;
    int            headerCount      = 0;
    int            introLines       = 0;
    int            heightDip        = 0;
    HRESULT        hrCreate         = S_OK;
    HRESULT        hrType           = S_OK;



    CassoTheme                             theme        = CassoTheme::MakeByName (std::string (themeName));
    DialogState                            state;
    DownloadDialog                         dlg;
    std::unique_ptr<DownloadContentPanel>  content      = std::make_unique<DownloadContentPanel>();
    DxuiLabel                              introLabel;
    DownloadBodyPanel                      body;
    DxuiWindow::CreateParams               params;
    std::wstring                           title;
    std::wstring                           intro;
    std::wstring                           prevGroup;



    //  At startup this dialog opens before the main window applies the
    //  theme's face, so apply it here. A prompt's theme is the main window's,
    //  whose face is already applied.
    if (prompt == nullptr || prompt->theme == nullptr)
    {
        hrType = AssetBootstrap::ApplyThemeTypography (hInstance, theme);
        IGNORE_RETURN_VALUE (hrType, S_OK);
    }

    introLines = 1;


    // Nothing missing: never put a dialog on screen just to say so. The
    // caller reads NothingToDo as "go on booting".
    if (set.IsEmpty())
    {
        state.result = StartupDownloadResult::NothingToDo;
    }
    else
    {
        state.set        = &set;
        state.runtime    = std::vector<EntryRuntime> (set.entries.size());
        state.checkboxes = std::vector<DxuiCheckbox> (set.entries.size());
        requiresRoms     = set.RequiresRoms();
        rowCount         = (int) set.entries.size();

        for (size_t i = 0; i < set.entries.size(); i++)
        {
            DxuiCheckbox       & cb    = state.checkboxes[i];
            StartupAssetEntry  & entry = set.entries[i];

            cb.SetLabel    (entry.displayName);
            cb.SetChecked  (entry.selected);
            cb.SetEnabled  (entry.selectable);
            cb.SetOnChange ([&entry] (bool checked) { entry.selected = checked; });
        }

        for (const StartupAssetEntry & entry : set.entries)
        {
            if (entry.groupLabel != prevGroup)
            {
                headerCount++;
                prevGroup = entry.groupLabel;
            }
        }

        title  = L"Casso ";
        title += s_kchEmDash;
        title += L" Download assets";

        if (prompt != nullptr)
        {
            title = prompt->title;
            intro = prompt->intro;
        }
        else if (requiresRoms)
        {
            std::wstring  machineStr = machineDisplayName.empty() ? L"" : machineDisplayName;

            intro  = L"The ";
            intro += machineStr;
            intro += L" needs the following files to boot.\n"
                     L"Click Download to fetch them now, or Exit to quit.";
        }
        else
        {
            intro = L"The following optional files are missing. "
                    L"Choose what to download, then click Download,\n"
                    L"Skip to continue without them, or Exit to quit.";
        }

        for (wchar_t ch : intro)
        {
            if (ch == L'\n')
            {
                introLines++;
            }
        }

        introLabel.SetText      (intro);
        introLabel.SetTextRole  (DxuiTextRole::Body);
        introLabel.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);

        body.SetPaintFn ([&set, &state] (DialogPaintContext & ctx) { PaintBody (ctx, set, state); });
        body.SetInputFn ([&state] (const DialogInputEvent & ev) { (void) HandleBodyInput (ev, state); });

        content->Init (&introLabel, &body, introLines * s_kLineHeightDip + s_kIntroPadDip, s_kIntroPadDip);

        heightDip = s_kChromeDip + introLines * s_kLineHeightDip + s_kIntroPadDip
                  + headerCount * (s_kHeaderHeightDp + s_kRowGapDp + s_kHeaderGapAboveDp)
                  + rowCount    * (s_kRowHeightDp    + s_kRowGapDp);

        //  A dialog opened from inside the app has Cancel, so it has no Skip.
        dlg.ConfigureDownload (std::move (content), requiresRoms || prompt != nullptr, s_kTickIntervalMs);

        if (prompt != nullptr)
        {
            dlg.SetCancelLabel (L"Cancel");
        }

        params.title                    = title;
        params.hInstance                = hInstance;
        params.ownerHwnd                = hwndOwner;
        params.initialSizeDip           = { s_kBodyWidthDp, heightDip };
        params.resizable                = false;
        params.insetContentBelowCaption = true;
        params.captionStyle             = DxuiCaptionStyle::CloseOnly;

        // Centered on the screen, not on an owner: this runs before there
        // is an emulator window to sit near, and it is the only thing the
        // user is looking at when it does.
        params.placement                = DxuiWindowPlacement::CenteredOnScreen;

        // From Settings there is an owner, so the dialog is centered on it.
        if (prompt != nullptr && hwndOwner != nullptr)
        {
            params.placement = DxuiWindowPlacement::CenteredOnOwner;
        }

        hrCreate = dlg.Create (params);

        // No window means no way to ask, and the assets may be required to
        // boot -- Exit is the only answer we can honestly give.
        if (FAILED (hrCreate))
        {
            state.result = StartupDownloadResult::Exit;
        }
        else
        {
            dlg.SetTheme ((prompt != nullptr && prompt->theme != nullptr) ? prompt->theme : &theme);

            //  Download starts the workers in place (the button stays open and
            //  relabels); Skip auto-closes with the default Skipped result; Exit
            //  (the IDCANCEL / close-box button) records the Exit result. A fast
            //  poll closes the dialog once every worker has finished.
            dlg.SetOnDownloadClick ([&state, &dlg] ()
            {
                if (!state.downloading)
                {
                    state.downloading = true;
                    state.showStatus  = true;
                    dlg.SetDialogButtonLabel (dlg.GetDownloadButton(), L"Downloading...");
                    dlg.GetDownloadButton()->SetEnabled (false);

                    if (dlg.GetSkipButton() != nullptr)
                    {
                        dlg.GetSkipButton()->SetVisible (false);
                    }

                    StartWorkers (state);
                    dlg.Invalidate();
                }
            });

            dlg.SetOnPoll ([&state, &dlg] ()
            {
                if (state.downloading
                    && !state.finished
                    && state.workersInFlight.load (std::memory_order_acquire) == 0)
                {
                    state.finished = true;
                    JoinAllWorkers (state);
                    RemovePartialFiles (state);

                    state.result = state.anyFailed.load (std::memory_order_relaxed)
                                      ? StartupDownloadResult::PartialDone
                                      : StartupDownloadResult::AllDone;

                    dlg.EndDialog ((int) state.result);
                }
            });

            if (dlg.GetExitButton() != nullptr)
            {
                dlg.GetExitButton()->SetOnClick ([&state, &dlg] ()
                {
                    state.result = StartupDownloadResult::Exit;
                    dlg.EndDialog (IDCANCEL);
                });
            }

            (void) dlg.ShowModalDialog (DownloadDialog::kIdDownload);

            if (!state.workers.empty())
            {
                state.cancelFlag.store (true, std::memory_order_release);
                JoinAllWorkers (state);
                RemovePartialFiles (state);

                if (state.result == StartupDownloadResult::Skipped)
                {
                    state.result = StartupDownloadResult::Exit;
                }
            }
        }
    }

    return state.result;
}
