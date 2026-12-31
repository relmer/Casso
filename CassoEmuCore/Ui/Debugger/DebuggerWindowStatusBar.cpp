#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Debugger/TraceSaveProgress.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/DebuggerMenuCommand.h"
#include "Ui/Debugger/TraceSavedInfobar.h"
#include "Ui/Debugger/DebuggerWindow.h"
#include "Ui/Debugger/Panes/SourceDocumentPanes.h"
#include "Ui/Debugger/Panes/SourcePane.h"
#include "Ui/Debugger/RunActions.h"
#include "Ui/Debugger/SessionActions.h"
#include "resource.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::CreateStatusBar
//
//  The status bar along the bottom of the window: a replay note at the left,
//  which takes whatever width the fixed parts leave and so leaves room for
//  more, then the debug project's levels, whose click opens their menu, then
//  where the beam is, which a press turns its mark on the screen
//  on and off, then the current processor, on a machine with a Z80, whose
//  click opens the list of them, then the history section, whose bar under its text fills as
//  the history budget does, and the text zoom at the right. Pressing the zoom opens a slider over
//  it, from the smallest text size to the largest in the steps the keys take.
//  The slider has marks at the smallest size, 100% and the largest only. The
//  wheel over it steps the size, and a double-click on it or a click on its
//  percentage sets 100%.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::CreateStatusBar()
{
    std::vector<DxuiStatusBar::Field>  fields (kStatusZoom + 1);



    fields[kStatusReplay].stretch    = true;
    fields[kStatusProject].onClick   = [this] (const RECT &) { m_isProjectPressed = true; };
    fields[kStatusCursor].widthDip   = kStatusCursorDip;
    fields[kStatusBeam].widthDip     = kStatusBeamDip;
    fields[kStatusBeam].onClick      = [this] (const RECT &) { ToggleBeamMark(); };
    fields[kStatusProcessor].onClick = [this] (const RECT &) { m_isProcessorPressed = true; };
    fields[kStatusHistory].widthDip  = kStatusHistoryDip;
    fields[kStatusHistory].onClick   = [this] (const RECT &) { m_isHistoryPressed = true; };
    fields[kStatusStep].widthDip     = kStatusStepDip;
    fields[kStatusStep].onClick      = [this] (const RECT &)
    {
        if (m_latest.Get() != nullptr && m_latest.Get()->source.has_value())
        {
            RunAction (RunActions::GetSourceStepping (!m_latest.Get()->source->stepBySource, m_latest.Get()->mode));
        }
    };
    fields[kStatusSpeed].widthDip    = kStatusSpeedDip;
    fields[kStatusSpeed].onClick     = [this] (const RECT &) { m_isSpeedPressed = true; };
    fields[kStatusZoom].widthDip     = kStatusZoomDip;
    fields[kStatusZoom].text         = DebuggerStatusText::GetZoomText (m_textZooms.GetWindowZoom());
    fields[kStatusZoom].onClick      = [this] (const RECT &) { OpenZoomPopup(); };

    //  The parts between the project and the zoom are narrowed for a
    //  long note, such as the reason the machine stopped.
    for (size_t i = kStatusProject + 1; i < kStatusZoom; i++)
    {
        fields[i].canNarrow = true;
    }

    m_statusBar = CreateChild<DxuiStatusBar>();
    m_statusBar->SetFields (std::move (fields));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::PlaceStatusBar
//
//  The band along the bottom edge, and the zoom panel, opened from the zoom
//  field, above it. Returns the band's top, which is where the panes above
//  it end.
//
////////////////////////////////////////////////////////////////////////////////

int DebuggerWindow::PlaceStatusBar (
    int  width,
    int  height)
{
    int                   bandPx  = m_scaler.ToPx (DxuiStatusBar::GetBandDp());
    int                   top     = (std::max) (0, height - bandPx);
    IDxuiTextRenderer   * text    = GetTextRenderer();



    if (m_statusBar == nullptr)
    {
        return height;
    }

    if (!m_isHistoryFitted && text != nullptr)
    {
        FitHistoryField (*text);
    }

    FitProjectField (width);

    m_statusBar->Layout (RECT { 0, top, width, height }, m_scaler);

    m_windowZoom.PlaceAtButton (m_statusBar->GetFieldRect (kStatusZoom), RECT { 0, 0, width, height }, m_scaler,
                                (float) DxuiStatusBar::kFieldPadDip, DxuiStatusBar::kFontDip);
    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::FitHistoryField
//
//  The history item at the width of the longest text it can show in the
//  user's locale, measured once the window has a renderer and before it
//  first draws, so the item never changes width as its text does. Without
//  a measurement it keeps its default width.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::FitHistoryField (IDxuiTextRenderer & text)
{
    int  widthDip = DxuiStatusBar::MeasureFieldWidthDip (text, DebuggerStatusText::GetHistoryFitTexts (LOCALE_NAME_USER_DEFAULT));



    m_isHistoryFitted = true;

    if (m_statusBar == nullptr || widthDip <= 0)
    {
        return;
    }

    m_statusBar->SetWidth (kStatusHistory, widthDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::FitProjectField
//
//  The levels' item as wide as its text, no wider than the room the other
//  parts have not taken, and with no width when there are no levels.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::FitProjectField (int widthPx)
{
    IDxuiTextRenderer  * text     = GetTextRenderer();
    int                  widthDip = kStatusProjectMinDip;
    int                  roomDip  = MulDiv (widthPx, USER_DEFAULT_SCREEN_DPI, (int) m_scaler.GetDpi()) - kStatusProjectMinDip;



    if (m_statusBar == nullptr)
    {
        return;
    }

    for (size_t i = kStatusProject + 1; i <= kStatusZoom; i++)
    {
        roomDip -= m_statusBar->GetField (i).widthDip;
    }

    if (text != nullptr)
    {
        widthDip = DxuiStatusBar::MeasureFieldWidthDip (*text, { m_projectLabel });
    }

    widthDip = std::min (widthDip, std::clamp (roomDip, kStatusProjectMinDip, kStatusProjectMaxDip));
    m_statusBar->SetWidth (kStatusProject, m_projectLabel.empty() ? 0 : widthDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetSourceCursor
//
////////////////////////////////////////////////////////////////////////////////

std::optional<std::pair<int, int>> DebuggerWindow::GetSourceCursor() const
{
    int  slot   = 0;
    int  line   = 0;
    int  column = 0;



    if (m_sources == nullptr)
    {
        return std::nullopt;
    }

    slot = m_sources->GetActive();

    if (!m_sources->IsOpen (slot) || !m_sources->GetDocument (slot).GetModel().TryGetCursor (line, column))
    {
        return std::nullopt;
    }

    return std::pair<int, int> { line, column };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::UpdateStatusBar
//
//  From the newest snapshot's history, which the CPU thread built, and the
//  host's replay progress, which it reports while a replay runs, since no
//  snapshot is built until the replay ends.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::UpdateStatusBar()
{
    using Beam = std::optional<DebuggerViewSnapshot::BeamState>;

    HistoryStatus   status       = (m_latest.Get() != nullptr) ? m_latest.Get()->history  : HistoryStatus();
    Beam            beam         = (m_latest.Get() != nullptr) ? m_latest.Get()->beam     : std::nullopt;
    bool            isPaused     = (m_latest.Get() != nullptr) && m_latest.Get()->isPaused;
    ReplayProgress  progress     = (m_host != nullptr) ? m_host->GetReplayProgress() : ReplayProgress();
    float           fill         = DebuggerStatusText::GetHistoryFill (status);
    std::wstring    processor    = (m_latest.Get() != nullptr) ? DebuggerStatusText::GetProcessorText (*m_latest.Get()) : std::wstring();
    int             processorDip = (m_latest.Get() != nullptr && m_latest.Get()->hasZ80) ? kStatusProcessorDip : 0;



    SyncReplayDialog (progress);

    if (m_latest.Get() != nullptr && m_actionReplySerial != m_latest.Get()->actionReplySerial)
    {
        if (m_actionReplySerial.has_value() && !m_latest.Get()->actionReply.empty())
        {
            ShowActionReply (*m_latest.Get());
        }

        m_actionReplySerial = m_latest.Get()->actionReplySerial;
    }

    //  A save in progress has its percentage in the infobar, and the infobar
    //  comes down when the save ends without a file.
    if (m_latest.Get() != nullptr && m_latest.Get()->saveProgress != nullptr)
    {
        TraceSaveProgress::State  save = m_latest.Get()->saveProgress->GetState();



        if (save.isRunning)
        {
            bool  wasShown = m_traceSaved->IsShown();



            m_traceSaved->ShowProgress (save.path, TraceSaveProgress::GetPercent (save.saved, save.total));

            if (!wasShown)
            {
                OnInfobarChanged();
            }
        }
        else if (m_traceSaved->IsSaving())
        {
            m_traceSaved->Hide();
            OnInfobarChanged();
        }
    }

    //  A trace the dialog saved raises the infobar that opens it.
    if (m_latest.Get() != nullptr && m_savedFileSerial != m_latest.Get()->savedFileSerial)
    {
        if (m_savedFileSerial.has_value() && !m_latest.Get()->savedFile.empty())
        {
            m_traceSaved->Show (m_latest.Get()->savedFile);
            OnInfobarChanged();
        }

        m_savedFileSerial = m_latest.Get()->savedFileSerial;
    }

    if (m_statusBar == nullptr)
    {
        return;
    }

    if (m_statusBar->GetField (kStatusProcessor).widthDip != processorDip)
    {
        m_statusBar->SetWidth (kStatusProcessor, processorDip);
        LayoutWidgets();
    }

    m_statusBar->SetText  (kStatusReplay,  DebuggerStatusText::GetReplayText (progress, (m_latest.Get() != nullptr) ? m_latest.Get()->runNotice : std::string(), (m_latest.Get() != nullptr && m_latest.Get()->isPaused) ? m_latest.Get()->stopText : std::wstring()));
    m_statusBar->SetText  (kStatusCursor,  DebuggerStatusText::GetCursorText (GetSourceCursor()));
    m_statusBar->SetText  (kStatusBeam,    DebuggerStatusText::GetBeamText (beam, isPaused));
    m_statusBar->SetText  (kStatusProcessor, processor);
    m_statusBar->SetText  (kStatusHistory, DebuggerStatusText::GetHistoryText (status));
    m_statusBar->SetBar   (kStatusHistory, fill, DebuggerStatusText::kEmptyArgb, DebuggerStatusText::GetBudgetColor (fill));
    m_statusBar->SetText  (kStatusStep,    (m_latest.Get() != nullptr && m_latest.Get()->source.has_value() && m_latest.Get()->source->stepBySource)
                                           ? L"Step by source line" : L"Step by instruction");
    m_statusBar->SetText  (kStatusSpeed,   DebuggerStatusText::GetSpeedText ((m_host != nullptr) ? m_host->GetEmulatorSpeed() : SpeedMode::Authentic));
    m_statusBar->SetText  (kStatusZoom,    DebuggerStatusText::GetZoomText (m_textZooms.GetWindowZoom()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::SyncReplayDialog
//
//  A search that runs long opens the progress dialog, and the window is
//  disabled until the search ends and the dialog closes.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::SyncReplayDialog (const ReplayProgress & progress)
{
    if (m_replayDialog == nullptr && ReplayProgressDialog::IsDue (progress) && GetHwnd() != nullptr)
    {
        m_replayDialog = ReplayProgressDialog::Open (GetHwnd(), m_look.GetTheme(),
                                                     [this] { return (m_host != nullptr) ? m_host->GetReplayProgress() : ReplayProgress(); },
                                                     [this] { (void) TryStopReplay(); });

        if (m_replayDialog != nullptr)
        {
            EnableWindow (GetHwnd(), FALSE);
        }
    }
    else if (m_replayDialog != nullptr && !progress.isReplaying)
    {
        EnableWindow (GetHwnd(), TRUE);
        m_replayDialog.reset();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::OpenSpeedMenu
//
//  The emulator's speeds, the one in force checked, each posting the command
//  the emulator's own speed menu posts.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::OpenSpeedMenu (const RECT & field)
{
    std::vector<DxuiPopupMenuItem>  menu;
    SpeedMode                       speed  = (m_host != nullptr) ? m_host->GetEmulatorSpeed() : SpeedMode::Authentic;
    const std::pair<SpeedMode, int> speeds[] =
    {
        { SpeedMode::Authentic, IDM_MACHINE_SPEED_1X  },
        { SpeedMode::Double,    IDM_MACHINE_SPEED_2X  },
        { SpeedMode::Maximum,   IDM_MACHINE_SPEED_MAX },
    };



    if (m_host == nullptr || GetMenuHost() == nullptr)
    {
        return;
    }

    for (const auto & [mode, id] : speeds)
    {
        m_menuCommands.push_back (DebuggerMenuCommand::Make (DebuggerStatusText::GetSpeedText (mode), mode == speed, [this, id] { m_host->RunEmulatorCommand (id); }));
        menu.push_back (DxuiPopupMenuItem::ForCommand (m_menuCommands.back()));
    }

    DxuiContextMenu::ShowUnder (*GetMenuHost(), field, std::move (menu));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::MakeProcessorMenu
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPopupMenuItem> DebuggerWindow::MakeProcessorMenu()
{
    const DebuggerViewSnapshot      * snapshot = m_latest.Get();
    std::vector<DxuiPopupMenuItem>    menu;



    if (snapshot == nullptr || !snapshot->hasZ80)
    {
        return menu;
    }

    for (DebugProcessor each : { DebugProcessor::M6502, DebugProcessor::Z80 })
    {
        m_menuCommands.push_back (DebuggerMenuCommand::Make (TextEncoding::NarrowToWide (snapshot->GetProcessorName (each)), each == snapshot->processor,
                                                             [this, each] { RunAction (SessionActions::GetSetProcessor (each, GetMode())); }));
        menu.push_back (DxuiPopupMenuItem::ForCommand (m_menuCommands.back()));
    }

    return menu;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::OpenProcessorMenu
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::OpenProcessorMenu (const RECT & field)
{
    std::vector<DxuiPopupMenuItem>  menu = MakeProcessorMenu();



    if (!menu.empty() && GetMenuHost() != nullptr)
    {
        DxuiContextMenu::ShowUnder (*GetMenuHost(), field, std::move (menu));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ToggleBeamMark
//
//  The same switch as the View menu's beam item, which reads the host and
//  so shows the change.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ToggleBeamMark()
{
    if (m_host == nullptr)
    {
        return;
    }

    m_host->SetBeamOverlayOn (!m_host->IsBeamOverlayOn());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::OpenZoomPopup
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::OpenZoomPopup()
{
    m_windowZoom.SetOpen (true);
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::CloseZoomPopup
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::CloseZoomPopup()
{
    m_windowZoom.SetOpen (false);
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RouteStatusBarMouse
//
//  The zoom panel works as the heat map's does: it opens with the pointer
//  over the zoom field, and closes once the pointer moves kNearDip away from
//  the field and the panel, except during a drag of its thumb. A press or
//  drag on its track sets the size there, Reset sets 100%, and a press
//  anywhere else closes it; a press on the zoom field toggles it. The wheel
//  over the zoom field or the panel steps the size. Then the status bar takes the pointer
//  over its band.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::RouteStatusBarMouse (const DxuiMouseEvent & ev)
{
    using Hit = HeatMapZoomWidget::Hit;

    POINT  point = ev.positionDip;
    Hit    hit   = Hit::None;



    if (m_statusBar == nullptr)
    {
        return false;
    }

    hit = m_windowZoom.HitTest (point);

    if (m_windowZoom.IsDragging())
    {
        if (ev.kind == DxuiMouseEventKind::Move)
        {
            ApplyTextZoom (TextZoomLevels::GetZoomAtSlider (m_windowZoom.GetPositionAt (point)));
        }
        else if (ev.kind == DxuiMouseEventKind::Up)
        {
            m_windowZoom.SetDragging (false);
        }

        Invalidate();
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Move)
    {
        bool  wasOpen = m_windowZoom.IsOpen();

        m_windowZoom.OnHover (point);

        if (m_windowZoom.IsOpen() != wasOpen)
        {
            Invalidate();
        }
    }
    else if (ev.kind == DxuiMouseEventKind::Leave && m_windowZoom.IsOpen())
    {
        CloseZoomPopup();
    }

    if (ev.kind == DxuiMouseEventKind::Wheel && !ev.wheelHorizontal && ev.wheelDelta != 0.0f && hit != Hit::None)
    {
        StepTextZoom (ev.wheelDelta > 0.0f ? 1 : -1);
        Invalidate();
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left && hit == Hit::Button)
    {
        m_windowZoom.Toggle();
        Invalidate();
        return true;
    }

    if (m_windowZoom.IsOpen() && hit != Hit::None && hit != Hit::Button)
    {
        if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left && hit == Hit::Reset)
        {
            ResetTextZoom();
        }
        else if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left && hit == Hit::Track)
        {
            m_windowZoom.SetDragging (true);
            ApplyTextZoom (TextZoomLevels::GetZoomAtSlider (m_windowZoom.GetPositionAt (point)));
        }

        Invalidate();
        return true;
    }

    if (m_windowZoom.IsOpen() && ev.kind == DxuiMouseEventKind::Down && hit != Hit::Button)
    {
        CloseZoomPopup();
    }

    if (ev.kind == DxuiMouseEventKind::Wheel && !ev.wheelHorizontal && ev.wheelDelta != 0.0f &&
        m_statusBar->FindFieldAt (point) == (int) kStatusZoom)
    {
        StepTextZoom (ev.wheelDelta > 0.0f ? 1 : -1);
        return true;
    }

    //  Options opens at its History page as a click on the history field
    //  ends, so the release does not land in the dialog.
    if (ev.kind == DxuiMouseEventKind::Up && m_isHistoryPressed)
    {
        m_isHistoryPressed = false;

        if (m_statusBar->FindFieldAt (point) == (int) kStatusHistory)
        {
            OpenOptions();
            return true;
        }
    }

    //  The levels' menu opens as the click on its field ends, as the speed
    //  menu does.
    if (ev.kind == DxuiMouseEventKind::Up && m_isProjectPressed)
    {
        m_isProjectPressed = false;

        if (m_statusBar->FindFieldAt (point) == (int) kStatusProject)
        {
            OpenProjectMenu (m_statusBar->GetFieldRect (kStatusProject));
            return true;
        }
    }

    //  The speed menu opens as the click on its field ends, so the release
    //  does not land outside the menu and close it.
    if (ev.kind == DxuiMouseEventKind::Up && m_isSpeedPressed)
    {
        m_isSpeedPressed = false;

        if (m_statusBar->FindFieldAt (point) == (int) kStatusSpeed)
        {
            OpenSpeedMenu (m_statusBar->GetFieldRect (kStatusSpeed));
            return true;
        }
    }

    //  The processors' menu opens as the click on its field ends, too.
    if (ev.kind == DxuiMouseEventKind::Up && m_isProcessorPressed)
    {
        m_isProcessorPressed = false;

        if (m_statusBar->FindFieldAt (point) == (int) kStatusProcessor)
        {
            OpenProcessorMenu (m_statusBar->GetFieldRect (kStatusProcessor));
            return true;
        }
    }

    if (!DxuiDockSite::Contains (m_statusBar->GetBounds(), point))
    {
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Move)
    {
        //  A frame advances the tip's delay; nothing else here redraws.
        UpdateTooltip (point);
        Invalidate();
    }

    m_statusBar->OnMouse (ev);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::PaintZoomPopup
//
//  The heat map's zoom panel, above the zoom field, with the window's size.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::PaintZoomPopup (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    UNREFERENCED_PARAMETER (painter);

    m_windowZoom.PaintPanel (text, theme, DebuggerStatusText::GetZoomText (m_textZooms.GetWindowZoom()), TextZoomLevels::GetSliderPosition (m_textZooms.GetWindowZoom()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::TryStopReplay
//
//  Asks the host to stop a replay that is running, which reaches the CPU
//  thread without waiting behind the replay in its command queue. False
//  when no replay is running, so the key does its usual work.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::TryStopReplay()
{
    bool  isReplaying = m_host != nullptr && m_host->IsReplayingHistory();



    if (isReplaying)
    {
        m_host->StopReplay();
    }

    return isReplaying;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::IsTraceSaveRunning
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::IsTraceSaveRunning() const
{
    return m_latest.Get() != nullptr && m_latest.Get()->saveProgress != nullptr && m_latest.Get()->saveProgress->GetState().isRunning;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::TryCancelTraceSave
//
//  Cancels a HISTORY SAVE that is running. False when none is, so the key
//  does its usual work.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::TryCancelTraceSave()
{
    return m_latest.Get() != nullptr && m_latest.Get()->saveProgress != nullptr && m_latest.Get()->saveProgress->TryRequestCancel();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ShowActionReply
//
//  Over the pane the action came from; in a message box for an action a
//  dialog ran.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ShowActionReply (const DebuggerViewSnapshot & snapshot)
{
    ShowPaneReply (snapshot.isActionReplyBoxed ? std::wstring() : snapshot.actionReplyPane, snapshot.actionReply, snapshot.isActionReplyError);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ShowPaneReply
//
//  In an infobar that times out, over the pane; in a message box with no
//  pane, when the pane isn't on screen, or when it floats: the infobar is
//  the main window's, and would be drawn there and not over a floating
//  pane's window. The box waits for the next frame,
//  so it doesn't open in the middle of applying a snapshot. The infobar's
//  icon and the box's icon mark an error, so "Error:" is left out of the text.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ShowPaneReply (const std::wstring & paneName, const std::vector<std::string> & lines, bool isError)
{
    IDebuggerPane              * pane    = paneName.empty() ? nullptr : FindPane (paneName);
    IDxuiControl               * content = (pane != nullptr) ? pane->GetContent() : nullptr;
    std::vector<std::wstring>    parts   = GetReplyLines (lines);
    std::wstring                 text;



    if (content == nullptr || !content->IsVisible() || m_dockSite->GetPaneLayout().IsFloating (paneName))
    {
        for (const std::wstring & part : parts)
        {
            text += (text.empty() ? L"" : L"\n\n") + part;
        }

        m_pendingReplyBox     = text;
        m_isPendingReplyError = isError;
        return;
    }

    for (const std::wstring & part : parts)
    {
        text += (text.empty() ? L"" : L" ") + part;
    }

    if (m_replyBanner == nullptr)
    {
        m_replyBanner = CreateChild<DxuiTimedInfoBar>();
        m_replyBanner->SetOverContent (true);
    }

    m_replyBannerPane = paneName;
    m_replyBanner->SetSeverity (isError ? DxuiInfoBar::Severity::Warning : DxuiInfoBar::Severity::Info);
    m_replyBanner->Show        (text, (int64_t) GetTickCount64());
    m_replyBanner->SetVisible  (true);
    UpdateTopLayer();
    PlaceReplyBanner ((int64_t) GetTickCount64());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetReplyLines
//
//  A reply's lines as sentences: the console's "Error: " prefix and the
//  indent of its detail lines left out, and each begun with a capital.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> DebuggerWindow::GetReplyLines (const std::vector<std::string> & lines)
{
    static constexpr std::string_view  kErrorPrefix = "Error: ";
    std::vector<std::wstring>          parts;



    for (const std::string & line : lines)
    {
        std::string_view  text = line;

        if (text.starts_with (kErrorPrefix))
        {
            text.remove_prefix (kErrorPrefix.size());
        }

        while (!text.empty() && text.front() == ' ')
        {
            text.remove_prefix (1);
        }

        if (text.empty())
        {
            continue;
        }

        parts.push_back (TextEncoding::NarrowToWide (std::string (text)));
        parts.back()[0] = (wchar_t) towupper (parts.back()[0]);
    }

    return parts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::PlaceReplyBanner
//
//  Along the top of its pane, as tall as its text, each frame, since the
//  pane can move; hidden once it times out or the pane goes. Then the
//  message box opens for any reply waiting for one.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::PlaceReplyBanner (int64_t nowMs)
{
    IDebuggerPane  * pane    = (m_replyBanner != nullptr && m_replyBanner->IsVisible()) ? FindPane (m_replyBannerPane) : nullptr;
    IDxuiControl   * content = (pane != nullptr) ? pane->GetContent() : nullptr;
    RECT             bounds  = {};
    float            height  = 0.0f;



    if (m_replyBanner != nullptr && m_replyBanner->IsVisible() && (content == nullptr || !content->IsVisible() || !m_replyBanner->IsShowing (nowMs)))
    {
        m_replyBanner->SetVisible (false);
        UpdateTopLayer();
        Invalidate();
    }
    else if (content != nullptr)
    {
        bounds = content->GetBounds();
        height = m_replyBanner->GetPreferredHeightPx ((float) (bounds.right - bounds.left), m_scaler);

        m_replyBanner->Layout (RECT { bounds.left, bounds.top, bounds.right, bounds.top + (LONG) std::ceil (height) }, m_scaler);
    }

    ShowPendingReplyBox();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ShowPendingReplyBox
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ShowPendingReplyBox()
{
    std::wstring  text;



    if (!m_pendingReplyBox.has_value() || m_isReplyBoxUp || GetHwnd() == nullptr)
    {
        return;
    }

    text = std::exchange (m_pendingReplyBox, std::nullopt).value();

    m_isReplyBoxUp = true;
    (void) ShowMessageBox (GetHwnd(), text, L"Debugger", (m_isPendingReplyError ? MB_ICONWARNING : MB_ICONINFORMATION) | MB_OK);
    m_isReplyBoxUp = false;
}
