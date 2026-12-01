#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockCommandSet.h"
#include "Ui/DiskInspector/Blocks/BlockEditController.h"
#include "Ui/DiskInspector/Blocks/BlockHexView.h"
#include "Ui/DiskInspector/Blocks/BlockImageTabs.h"
#include "Ui/DiskInspector/Blocks/BlockInspectorPanel.h"
#include "Ui/DiskInspector/Blocks/BlockInspectorState.h"
#include "Ui/DiskInspector/Blocks/BlockInspectorTips.h"
#include "Ui/DiskInspector/Blocks/BlockInspectorWindow.h"
#include "Ui/DiskInspector/Blocks/BlockMapView.h"
#include "Ui/DiskInspector/Blocks/BlockRepairController.h"
#include "Ui/DiskInspector/Components/InspectorDialogs.h"
#include "Ui/DiskInspector/DiskInspectorPalette.h"
#include "Ui/DiskInspector/IDiskInspectorHost.h"
#include "Ui/DiskInspector/InspectorMarquee.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::BlockInspectorWindow
//
////////////////////////////////////////////////////////////////////////////////

BlockInspectorWindow::BlockInspectorWindow()  = default;
BlockInspectorWindow::~BlockInspectorWindow() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::Open
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockInspectorWindow::Open (
    HINSTANCE             hInstance,
    HWND                  owner,
    const IDxuiTheme    * theme,
    IDiskFileIo         & fileIo,
    const std::wstring  & path,
    std::wstring        & outError)
{
    static constexpr LPCWSTR  kpszClassName = L"CassoBlockInspector";



    HRESULT                   hr     = S_OK;
    DxuiWindow::CreateParams  params;
    size_t                    markAt = std::wstring::npos;



    m_theme = theme;
    m_session.SetFile (fileIo, path);

    outError.clear();

    params.title                    = BlockInspectorState::BuildTitle (m_session.GetFileName(), std::wstring(), false, markAt);
    params.hInstance                = hInstance;
    params.ownerHwnd                = nullptr;
    params.placementAnchorHwnd      = owner;
    params.initialSizeDip           = { kOpeningWidthDip, kOpeningHeightDip };
    params.minSizeDip               = { kMinWidthDip, kMinHeightDip };
    params.resizable                = true;
    params.insetContentBelowCaption = true;
    params.classNameOverride        = kpszClassName;
    params.placement                = DxuiWindowPlacement::Default;
    params.fitToWorkArea            = true;

    hr = Create (params);
    CHRAF (hr, outError = L"The block inspector window can't be created.");

    SetTheme (theme);
    m_tips->SetTheme (*theme);
    m_panel->GetContents().SetRootLabel (m_session.GetFileName());
    Show (true);
    m_session.Open();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::OnCreate
//
//  The menu bar is created before the panel and filled once the commands,
//  which act on the panel, are built.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorWindow::OnCreate()
{
    m_menus.Create (*this, GetPopupHost(), GetTextRenderer(), m_commands);

    m_panel = CreateChild<BlockInspectorPanel>();

    //  The status bar's zoom is created after the panel, so its slider, which
    //  opens over the panel, is drawn on top and has the pointer there.
    m_status.Create (*this, [this] (double zoom) { SetZoom (zoom); }, false);

    CreateParts();
    m_menus.Rebuild (m_commands);

    m_panel->Init (&m_model, &m_worker, m_theme, GetHwnd(), GetTextRenderer(), &m_commands);

    m_panel->SetOnChildPressed ([this] (IDxuiControl * child) { FocusControl (child); });
    m_panel->SetOnChanged      ([this] () { m_isDirty = true; });
    m_panel->SetOnJobQueued    ([this] () { m_isDirty = true; });
    m_panel->SetOnCopy         ([this] () { m_edits->CopyBlock(); });
    m_panel->SetOnHint         ([this] (const std::wstring & hint) { m_status.SetHint (hint); m_isDirty = true; });
    m_edits->ConnectEditControls();

    FocusControl (m_panel->GetHexView());
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::CreateParts
//
//  The parts of block mode, each with the panel's and the window's
//  interfaces it calls, and the commands over them.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorWindow::CreateParts()
{
    BlockInspectorPanel  & panel = *m_panel;
    IBlockJobs           & jobs  = panel.GetJobs();



    m_session.Attach (jobs, panel);

    m_edits      = std::make_unique<BlockEditController>   (BlockEditController::Parts   { m_model, jobs, panel, *this, *this, m_session, m_session, m_clipboard });
    m_repair     = std::make_unique<BlockRepairController> (BlockRepairController::Parts { m_model, jobs, panel, panel.GetSelector(), *this, m_session, *m_edits, m_drives });
    m_tips       = std::make_unique<BlockInspectorTips>    (panel, jobs);
    m_commandSet = std::make_unique<BlockCommandSet>       (BlockCommandSet::Parts       { m_model, jobs, panel, panel.GetSelector(), panel, panel.GetCompare(), *this, *this, m_session, m_session, *m_edits, *m_repair }, m_commands);

    m_tips->SetPopupHost (GetPopupHost());
    m_commandSet->Build();

    if (m_onTransferRaw)
    {
        m_commands.saveRaw                 = std::make_shared<DxuiCommand>();
        m_commands.saveRaw->label          = L"E&xport blocks...";
        m_commands.saveRaw->dispatch       = [this] () { TransferRaw (true); };
        m_commands.saveRaw->isEnabled      = [this] () { return m_model.IsOpen(); };
        m_commands.overwriteRaw            = std::make_shared<DxuiCommand>();
        m_commands.overwriteRaw->label     = L"&Import blocks...";
        m_commands.overwriteRaw->dispatch  = [this] () { TransferRaw (false); };
        m_commands.overwriteRaw->isEnabled = [this] () { return m_model.IsOpen() && m_model.GetEdits().IsEmpty(); };

        panel.GetHeader().SetOnExport ([this] () { BlockCommandSet::Run (m_commands.saveRaw); });
        panel.GetHeader().SetOnImport ([this] () { BlockCommandSet::Run (m_commands.overwriteRaw); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::UpdateNotice
//
//  The panel's infobar from the current volume, with Repair... running the
//  Disk menu's Repair.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorWindow::UpdateNotice()
{
    bool          isBad     = false;
    bool          canRepair = false;
    std::wstring  text      = m_repair->GetNotice (isBad, canRepair);



    m_panel->SetNotice (text, isBad, canRepair, [this] () { BlockCommandSet::Run (m_commands.repair); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::TransferRaw
//
//  The host's save or overwrite of blocks, starting at the selected block.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorWindow::TransferRaw (bool isSave)
{
    InspectorRawTransfer  transfer;



    transfer.isSectors = false;
    transfer.isSave    = isSave;
    transfer.start     = m_model.GetBlock();

    m_onTransferRaw (transfer);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::RenderIfChanged
//
//  Each finished job's completion, then a reload that came in while a job
//  ran, then a repaint when something changed or a long job's progress moves.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorWindow::RenderIfChanged()
{
    if (GetHwnd() == nullptr || m_panel == nullptr)
    {
        return;
    }

    m_worker.RunFinished();

    m_session.RunPendingReload();

    m_panel->UpdateBusy();
    UpdateNotice();
    m_edits->UpdateEditControls();
    m_edits->RecompareAfterEdits ((int64_t) GetTickCount64());
    m_session.UpdateTitle();
    DxuiPanel::Tick ((int64_t) GetTickCount64());
    m_menus.Tick ((int64_t) GetTickCount64());
    if (m_status.Tick (GetHwnd()))
    {
        m_isDirty = true;
    }

    if (m_panel->UpdateZoom (GetHwnd()))
    {
        m_isDirty = true;
    }

    m_tips->Tick ((int64_t) GetTickCount64());

    //  The window's context menus open with an animation each frame
    //  advances, as the disk inspector's do.
    if (GetPopupHost() != nullptr && GetPopupHost()->GetContextMenu().WantsTick())
    {
        GetPopupHost()->GetContextMenu().Tick ((int64_t) GetTickCount64());
        m_isDirty = true;
    }

    if (m_panel->GetMap().IsFlying())
    {
        m_panel->GetMap().StepFlight (InspectorMarquee::GetClockMs());
    }

    //  The map's marquee marches and its current block shimmers, as the
    //  disk inspector's do, so the map is drawn each frame while they're on
    //  it, and the Go to box's caret blinks while it has the keys.
    if (m_isDirty || m_panel->IsLongJob() || m_panel->GetMap().IsAnimating() || m_panel->GetImageTabs().IsAnimating() || m_panel->GetToolbarRow().IsGoToFocused())
    {
        m_isDirty = false;
        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::Layout
//
//  The menu bar and the status band at the window's scale, and the panel
//  between them at the window's zoom.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorWindow::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    DxuiDpiScaler  zoomed = scaler.Zoomed ((float) m_zoom);
    int            menus  = m_menus.GetHeightPx (scaler);
    int            status = m_status.GetHeightPx (scaler);



    SetBounds (boundsPx);
    m_menus.Layout  ({ boundsPx.left, boundsPx.top, boundsPx.right, boundsPx.top + menus }, boundsPx, scaler);
    m_status.Layout ({ boundsPx.left, boundsPx.bottom - status, boundsPx.right, boundsPx.bottom }, scaler);

    if (m_tips != nullptr)
    {
        m_tips->Layout (scaler, boundsPx.right - boundsPx.left, boundsPx.bottom - boundsPx.top);
    }

    if (m_panel != nullptr)
    {
        m_panel->Layout ({ boundsPx.left, boundsPx.top + menus, boundsPx.right, boundsPx.bottom - status }, zoomed);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::Paint
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorWindow::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    DiskInspectorPalette  palette   = DiskInspectorPalette::Resolve (theme);
    bool                  isBusy    = m_worker.IsBusy();
    std::wstring          selection;



    //  While a job runs, only the worker's thread reads the model.
    if (m_model.IsOpen() && !isBusy)
    {
        selection = m_panel->GetSelectionLine();

        //  Counting a large volume's blocks takes too long for every frame.
        if (m_chipsGen != m_model.GetMapGeneration())
        {
            m_chips    = InspectorText::BuildBlockChips (m_model);
            m_chipsGen = m_model.GetMapGeneration();
        }
    }

    //  The band first, since its background would cover the zoom's slider,
    //  which is one of the window's children.
    m_status.Paint (painter, text, theme, BlockInspectorState::BuildLead (m_model, isBusy, m_chips, selection), palette.colors.sectorBad);
    DxuiPanel::Paint (painter, text, theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::SetZoom
//
//  The whole window's zoom, as the track inspector's.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorWindow::SetZoom (double zoom)
{
    DxuiDpiScaler  scaler;



    m_zoom = std::clamp (zoom, DxuiZoomControl::kMinZoom, DxuiZoomControl::kMaxZoom);
    scaler.SetDpi (GetDpi());

    m_status.SetZoom (m_zoom);
    Layout (GetBounds(), scaler);
    m_isDirty = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::OnMouse
//
//  A press goes to an open menu first, so a press outside it closes it. The
//  mouse's Back and Forward buttons run their commands; Ctrl with the
//  wheel, or the wheel over the zoom, zooms the window.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorWindow::OnMouse (const DxuiMouseEvent & ev)
{
    if (m_menus.OnPress (ev))
    {
        return true;
    }

    if (m_commandSet->TryRunMouseButton (ev))
    {
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Wheel && !ev.wheelHorizontal && (ev.ctrl || m_status.IsOverZoom (ev.positionDip)))
    {
        SetZoom (DxuiZoomControl::StepZoom (m_zoom, ev.wheelDelta > 0 ? 1 : -1));
        return true;
    }

    m_isDirty = true;
    m_tips->OnMouse (ev);

    return DxuiPanel::OnMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::OnKey
//
//  The menus first, then the Go to box, then the window's keys, then text
//  being typed, then the hex view's keys while editing, then the
//  shortcuts, then the focused control.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorWindow::OnKey (const DxuiKeyEvent & ev)
{
    IDxuiControl  * focused  = nullptr;
    bool            isResult = false;



    m_isDirty = true;

    if (m_menus.OnKey (ev))
    {
        return true;
    }

    //  The toolbar's Go to box, while it has the keys, takes them all but
    //  Tab.
    if (m_panel->GetToolbarRow().OnGoToKey (ev))
    {
        return true;
    }

    focused = GetFocusManager().GetFocusedControl();

    if (ev.kind != DxuiKeyEventKind::Down)
    {
        return SendKeyToFocused (focused, ev);
    }

    if (m_commandSet->TryRunWindowKey (ev, isResult))
    {
        return isResult;
    }

    //  Text being typed takes its keys first: Ctrl+A, the clipboard, undo,
    //  Escape and the arrows.
    if (m_panel->GetContents().IsTyping (focused))
    {
        return DxuiPanel::OnKey (ev);
    }

    //  Left and Right open and close the selected Contents row.
    if (focused == (IDxuiControl *) &m_panel->GetContents().GetList() && m_panel->GetContents().OnArrowKey (ev))
    {
        return true;
    }

    //  Keys in either hex view act on that view's image.
    if (m_panel->SelectEditView (focused) && m_panel->IsEditing() && m_edits->HandleKey (ev))
    {
        return true;
    }

    if (m_commandSet->TryRunKey (ev, isResult))
    {
        return isResult;
    }

    //  Enter opens or closes a Contents row, so it goes to the focused
    //  control alone.
    if (ev.vk == VK_RETURN)
    {
        return focused != nullptr && focused->OnKey (ev);
    }

    return SendKeyToFocused (focused, ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::SendKeyToFocused
//
//  A key for a focused hex view goes to that view alone; any other key
//  fans out to the children.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorWindow::SendKeyToFocused (IDxuiControl * focused, const DxuiKeyEvent & ev)
{
    bool  isHandled = false;



    if (m_panel->SendKeyToHexView (focused, ev, isHandled))
    {
        return isHandled;
    }

    return DxuiPanel::OnKey (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::ConfirmClose
//
//  A job that can be canceled is canceled; while one that can't be is
//  running, the window stays open. Then the unsaved edits are confirmed.
//  A close while the unsaved prompt is open brings that prompt to the front
//  instead of opening another.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorWindow::ConfirmClose()
{
    std::wstring  label;
    bool          canCancel = false;
    uint64_t      done      = 0;
    uint64_t      total     = 0;
    HWND          prompt    = nullptr;
    BOOL          isFront   = FALSE;



    if (m_edits != nullptr && m_edits->IsAsking())
    {
        prompt = GetWindow (GetHwnd(), GW_ENABLEDPOPUP);

        if (prompt != nullptr)
        {
            isFront = SetForegroundWindow (prompt);
            IGNORE_RETURN_VALUE (isFront, TRUE);
        }

        return false;
    }

    if (m_worker.TryGetLongJob (label, canCancel, done, total) && !canCancel)
    {
        ShowWarning (label + L" hasn't finished. Close the window after it finishes.");
        return false;
    }

    m_worker.Cancel();

    return m_edits->ConfirmUnsaved();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::CloseWindow
//
//  An open unsaved prompt, as when the app exits, ends as Cancel, so its
//  modal loop ends with the window.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorWindow::CloseWindow()
{
    HWND  prompt   = nullptr;
    BOOL  isPosted = FALSE;



    if (m_isClosed)
    {
        return;
    }

    m_isClosed = true;

    if (m_edits != nullptr && m_edits->IsAsking())
    {
        prompt = GetWindow (GetHwnd(), GW_ENABLEDPOPUP);

        if (prompt != nullptr)
        {
            isPosted = PostMessageW (prompt, WM_CLOSE, 0, 0);
            IGNORE_RETURN_VALUE (isPosted, TRUE);
        }
    }

    m_worker.Cancel();
    Hide();

    if (m_onClosed)
    {
        m_onClosed();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::OnWindowClose
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorWindow::OnWindowClose()
{
    if (ConfirmClose())
    {
        CloseWindow();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::ChangeTheme
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorWindow::ChangeTheme (const IDxuiTheme * theme)
{
    m_theme = theme;

    SetTheme (theme);
    m_tips->SetTheme (*theme);

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::SetFieldsPlace
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorWindow::SetFieldsPlace (int place)
{
    if (m_panel != nullptr)
    {
        m_panel->SetFieldsPlace (BlockInspectorLayout::ToFieldsPlace (place));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::GetFieldsPlace
//
////////////////////////////////////////////////////////////////////////////////

int BlockInspectorWindow::GetFieldsPlace() const
{
    return m_panel != nullptr ? (int) m_panel->GetFieldsPlace() : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::ShowWarning
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorWindow::ShowWarning (const std::wstring & text)
{
    int  shown = DxuiMessageBox (GetHwnd(), m_theme, text.c_str(), L"Block inspector", MB_OK | MB_ICONWARNING);



    IGNORE_RETURN_VALUE (shown, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::AskUnsaved
//
////////////////////////////////////////////////////////////////////////////////

BlockUnsavedChoice BlockInspectorWindow::AskUnsaved (const std::wstring & line)
{
    static constexpr int  kCancel  = 0;
    static constexpr int  kSave    = 1;
    static constexpr int  kDiscard = 2;



    int  choice = InspectorDialogs::ShowChoice (GetHwnd(), m_theme, L"Unsaved changes", { line },
                                                { { L"Save", kSave, true, false }, { L"Discard", kDiscard, false, false }, { L"Cancel", kCancel, false, true } });



    return choice == kSave ? BlockUnsavedChoice::Save : choice == kDiscard ? BlockUnsavedChoice::Discard : BlockUnsavedChoice::Cancel;
}
