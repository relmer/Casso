#include "Pch.h"

#include "Core/AppMessages.h"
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



    HRESULT                          hr     = S_OK;
    DxuiWindow::CreateParams         params;
    BlockInspectorState::TitleParts  parts;
    vector<size_t>                   marks;



    m_theme = theme;
    m_session.SetFile (fileIo, path);

    outError.clear();

    parts.fileName                  = m_session.GetFileName();
    params.title                    = BlockInspectorState::BuildTitle (parts, marks);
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
    HWND  hwnd = GetHwnd();



    //  A job's completion runs as soon as its work ends, not at the next
    //  frame. The frame timer fires late while input and paint messages are
    //  queued.
    m_worker.SetOnFinished ([hwnd] () { PostMessage (hwnd, (UINT) AppMessage::BlockJobFinished, 0, 0); });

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
    m_panel->SetPanes (m_panes[m_mode]);
    m_session.SetOnComparing ([this] (bool isComparing) { SwitchMode (isComparing); });

    //  The marquee and the shimmer's band are drawn over a copy of the
    //  window's content, so they don't paint the hex views again.
    GetPopupHost()->SetTopLayerHook ([this] (IDxuiPainter & painter) { PaintSweep (painter); });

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
//  BlockInspectorWindow::CanSweepOnTop
//
//  Whether the shimmer's band can be drawn in the top layer over the rest of
//  the window, with the marquee. A flight moves the map, so its frames are
//  painted whole, as are the image tabs' swap and an opening context menu.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorWindow::CanSweepOnTop() const
{
    const BlockMapView &  map = m_panel->GetMap();



    return GetPopupHost() != nullptr && GetPopupHost()->HasTopLayerHook() && (map.HasShimmer() || map.HasMarquee()) && !map.IsFlying()
           && !m_panel->GetImageTabs().IsAnimating() && !GetPopupHost()->GetContextMenu().WantsTick();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::PaintSweep
//
//  The pass over a copy of the content last painted: the map's marquee and
//  band, but no band where the image tabs are drawn over the map.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorWindow::PaintSweep (IDxuiPainter & painter)
{
    if (!m_isSweepOnTop || m_panel == nullptr)
    {
        return;
    }

    InspectorMarquee::SetPart   (InspectorMarquee::Part::Band);
    InspectorMarquee::SetCovers (m_panel->GetImageTabs().IsVisible() ? vector<RECT> { m_panel->GetImageTabs().GetBounds() } : vector<RECT> {});

    m_panel->GetMap().PaintSweep (painter);

    InspectorMarquee::SetCovers ({});
    InspectorMarquee::SetPart   (InspectorMarquee::Part::Whole);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::OnAppMessage
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult BlockInspectorWindow::OnAppMessage (UINT msg, WPARAM wParam, LPARAM lParam)
{
    UNREFERENCED_PARAMETER (wParam);
    UNREFERENCED_PARAMETER (lParam);

    if (msg != (UINT) AppMessage::BlockJobFinished)
    {
        return DxuiMessageResult::NotHandled;
    }

    RenderIfChanged();

    return DxuiMessageResult::Handled;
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
    int64_t  nowMs       = 0;
    int64_t  antStep     = -1;
    int64_t  pulseStep   = -1;
    bool     isSweeping  = false;
    bool     isAnimating = false;
    bool     isMoving    = false;
    POINT    cursor      = {};
    bool     isCursor    = false;



    if (GetHwnd() == nullptr || m_panel == nullptr)
    {
        return;
    }

    //  Requests noted outside this window's updates are not for it.
    (void) DxuiFrameRequest::Take();

    m_worker.RunFinished();

    m_session.RunPendingReload();

    m_panel->UpdateBusy();
    UpdateNotice();
    m_edits->UpdateEditControls();
    m_edits->RecompareAfterEdits ((int64_t) GetTickCount64());
    m_session.UpdateTitle();
    DxuiPanel::Tick ((int64_t) GetTickCount64());
    m_menus.Tick ((int64_t) GetTickCount64());
    //  The cursor is read once for the frame: each read waits on the window
    //  manager.
    isCursor = GetCursorPos (&cursor) && ScreenToClient (GetHwnd(), &cursor);

    if (isCursor && m_status.TickAt (cursor))
    {
        m_isDirty = true;
    }

    if (m_panel->UpdateZoom (isCursor ? &cursor : nullptr))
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

    //  The window is drawn whole, hex views included, so a frame is drawn
    //  only when something on it can have changed: after input, when a
    //  control requested one, when the marquee and shimmer move between
    //  the top layer and the window, and every tick while the map flies,
    //  the image tabs swap or a long job runs.
    nowMs       = (int64_t) GetTickCount64();
    antStep     = m_panel->GetMap().HasMarquee() ? nowMs / InspectorMarquee::kStepMs : -1;
    pulseStep   = m_panel->GetMap().IsPulsing() ? InspectorMarquee::GetPulseStep (InspectorMarquee::GetClockMs()) : -1;
    isSweeping  = m_panel->GetMap().HasShimmer() && InspectorMarquee::IsSweeping (InspectorMarquee::GetClockMs());
    isAnimating = m_isDirty
               || nowMs < m_activeUntilMs
               || nowMs >= m_frameDueMs
               || DxuiFrameRequest::Take() <= nowMs
               || m_isSweepOnTop != CanSweepOnTop()
               || m_panel->IsLongJob()
               || m_panel->GetMap().IsFlying()
               || m_panel->GetImageTabs().IsAnimating()
               || pulseStep != m_pulseStep;
    isMoving    = antStep != m_antStep || isSweeping || m_wasSweeping;

    m_antStep   = antStep;
    m_pulseStep = pulseStep;

    //  The marquee moves each step and the shimmer during a sweep, plus one
    //  frame to clear it. Where they're drawn in the top layer, those
    //  frames are the content last painted with them over it; elsewhere
    //  they're a paint.
    if (isAnimating || (isMoving && (!m_isSweepOnTop || !PaintTopLayer())))
    {
        m_isDirty = false;
        Invalidate();
    }

    m_wasSweeping = isSweeping;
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

    //  The requests the controls note while they paint are for this window.
    (void) DxuiFrameRequest::Take();

    //  The band first, since its background would cover the zoom's slider,
    //  which is one of the window's children.
    //  Where the band is drawn in the top layer, this pass draws only the glow.
    m_isSweepOnTop = CanSweepOnTop();
    InspectorMarquee::SetPart (m_isSweepOnTop ? InspectorMarquee::Part::Glow : InspectorMarquee::Part::Whole);

    m_status.Paint (painter, text, theme, BlockInspectorState::BuildLead (m_model, isBusy, m_chips, selection), palette.colors.sectorBad);
    DxuiPanel::Paint (painter, text, theme);

    InspectorMarquee::SetPart (InspectorMarquee::Part::Whole);

    m_frameDueMs = DxuiFrameRequest::Take();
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
//  The mouse's Back and Forward buttons run their commands; Ctrl with the
//  wheel, or the wheel over the zoom, zooms the window.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorWindow::OnMouse (const DxuiMouseEvent & ev)
{
    if (m_commandSet->TryRunMouseButton (ev))
    {
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Wheel && !ev.wheelHorizontal && (ev.ctrl || m_status.IsOverZoom (ev.positionDip)))
    {
        SetZoom (DxuiZoomControl::StepZoom (m_zoom, ev.wheelDelta > 0 ? 1 : -1));
        return true;
    }

    m_isDirty       = true;
    m_activeUntilMs = (int64_t) GetTickCount64() + kActiveMs;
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
    int64_t         wasUntil = m_activeUntilMs;



    m_isDirty       = true;
    m_activeUntilMs = (int64_t) GetTickCount64() + kActiveMs;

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

    //  A key's release and a window or block command, such as a page key's
    //  step to the next block, start no hover fade or menu, so they're drawn
    //  in the one frame m_isDirty requests rather than every frame for
    //  kActiveMs. Otherwise, while a page key repeats, the whole window is
    //  drawn on every tick.
    if (ev.kind != DxuiKeyEventKind::Down)
    {
        m_activeUntilMs = wasUntil;
        return SendKeyToFocused (focused, ev);
    }

    if (m_commandSet->TryRunWindowKey (ev, isResult))
    {
        m_activeUntilMs = wasUntil;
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
        m_activeUntilMs = wasUntil;
        return isResult;
    }

    //  Enter opens or closes a Contents row, so it goes to the focused
    //  control alone.
    if (ev.vk == VK_RETURN)
    {
        return focused != nullptr && focused->OnKey (ev);
    }

    if (SendKeyToFocused (focused, ev))
    {
        return true;
    }

    //  Tab and Shift+Tab move the focus from control to control, in the order
    //  the controls are laid out now.
    if (ev.vk == VK_TAB && !ev.ctrl && !ev.alt)
    {
        RefreshFocusOrder (nullptr);
        return GetFocusManager().HandleKey (ev.shift ? DxuiFocusKey::ShiftTab : DxuiFocusKey::Tab);
    }

    return false;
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
//  BlockInspectorWindow::GetSessionBlockReason
//
//  While two images are compared, one line for both.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockInspectorWindow::GetSessionBlockReason() const
{
    std::wstring  reason = (m_isClosed || m_edits == nullptr) ? std::wstring() : m_edits->BuildUnsavedText();



    std::ranges::replace (reason, L'\n', L' ');

    return reason;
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
//  BlockInspectorWindow::SetPanes
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorWindow::SetPanes (const BlockPanes & single, const BlockPanes & compare)
{
    m_panes = { single, compare };

    if (m_panel != nullptr)
    {
        m_panel->SetPanes (m_panes[m_mode]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::GetPanes
//
//  The mode on screen's layout is read from the panel and the window first.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorWindow::GetPanes (BlockPanes & outSingle, BlockPanes & outCompare)
{
    if (m_panel != nullptr && GetHwnd() != nullptr)
    {
        m_panel->GetPanes (m_panes[m_mode]);
        m_panes[m_mode].isMaximized = IsZoomed (GetHwnd()) != FALSE;
    }

    outSingle  = m_panes[0];
    outCompare = m_panes[1];
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::SwitchMode
//
//  A user's maximize or restore in a mode is that mode's state, read when
//  the mode is left.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorWindow::SwitchMode (bool isComparing)
{
    size_t      mode   = isComparing ? 1 : 0;
    BlockPanes  single;
    BlockPanes  compare;



    if (mode == m_mode || m_panel == nullptr)
    {
        return;
    }

    GetPanes (single, compare);

    m_mode = mode;
    m_panel->SetPanes (m_panes[m_mode]);

    ShowWindow (GetHwnd(), m_panes[m_mode].isMaximized ? SW_MAXIMIZE : SW_RESTORE);
    m_isDirty = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::SetFilesOn
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorWindow::SetFilesOn (bool isOn)
{
    if (m_panel != nullptr)
    {
        m_panel->SetFilesOn (isOn);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorWindow::IsFilesOn
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorWindow::IsFilesOn() const
{
    return m_panel == nullptr || m_panel->IsFilesOn();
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
//  BlockInspectorWindow::ShowError
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorWindow::ShowError (const std::wstring & text)
{
    int  shown = DxuiMessageBox (GetHwnd(), m_theme, text.c_str(), L"Block inspector", MB_OK | MB_ICONERROR);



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
