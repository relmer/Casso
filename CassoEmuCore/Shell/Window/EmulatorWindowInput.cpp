#include "Pch.h"
#include "Shell/Components/ShellInput.h"

#include "Shell/EmulatorShell.h"
#include "Devices/Disk/DriveStatus.h"
#include "Shell/ShellDebugger.h"
#include "Shell/ClipboardManager.h"
#include "Shell/Components/ShellWindow.h"
#include "Shell/Components/ShellRenderer.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellDeskScene.h"
#include "Shell/Layout/DriveLabel.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/Components/ShellSerialCard.h"
#include "Shell/Components/ShellNetworkCard.h"
#include "Shell/Components/ShellTapeDeck.h"
#include "Shell/Components/ShellAudio.h"
#include "Shell/Components/ShellUpdater.h"
#include "Shell/EmulatorShellInternal.h"
#include "Ui/PrinterFocusOrder.h"
#include "AssetBootstrap.h"
#include "Config/MonitorCatalog.h"
#include "Config/MachineInputPrefs.h"
#include "Controllers/InputModeRules.h"
#include "Controllers/ControllerProfileStore.h"
#include "Controllers/ControllerTokens.h"
#include "Controllers/PlayerModeRules.h"
#include "Config/CrtPresets.h"
#include "Config/CrtResolver.h"
#include "Print/PrintJobStore.h"
#include "Machines/Apple2/Common/PrinterCard.h"
#include "Ui/PrinterPanel.h"
#include "Core/PathResolver.h"
#include "Version.h"
#include "BuildInfo.h"
#include "resource.h"
#include "Devices/RamDevice.h"
#include "Devices/RomDevice.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Machines/Apple2/Common/AppleSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleGamePort.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleSpeaker.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/MockingboardCard.h"
#include "Machines/Apple2/Common/LanguageCard.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2c/Apple2cRomBank.h"
#include "Machines/MachineDefinitions.h"
#include "Shell/FramePacing.h"
#include "Shell/Input/AppleKeyMapping.h"
#include "Shell/Layout/DriveRowLayout.h"
#include "Machines/Apple2/Common/AppleMouse.h"
#include "Machines/Apple2/Common/SiriusJoyport.h"
#include "Core/Prng.h"
#include "Config/DiskSettings.h"
#include "Core/UnicodeSymbols.h"
#include "Core/MachineConfig.h"
#include "Core/JsonParser.h"
#include "Machines/Apple2/Common/AppleTextMode.h"
#include "Machines/Apple2/Common/Apple80ColTextMode.h"
#include "Machines/Apple2/Common/AppleLoResMode.h"
#include "Machines/Apple2/Common/AppleHiResMode.h"
#include "Machines/Apple2/Common/AppleDoubleHiResMode.h"
#include "Video/PixelFormat.h"
#include "Video/MonochromeTint.h"
#include "Ui/Chrome/ChromeMetrics.h"
#include "Ui/DriveWidgetController.h"
#include "Shell/DiskMru.h"
#include "Ui/Dialogs/DialogBodyContent.h"
#include "Ui/Dialogs/MessageDialog.h"
#include "Ui/Dialogs/SalvageDialogContent.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Ui/Settings/SettingsSheet.h"   // TEMP (T162 3a dev trigger)
#include "Seams/Win32IntentChannel.h"
#include "Devices/Disk/PreservedCopy.h"
#include "Shell/ControllerInputThread.h"





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::SetChromeFocusIndex
//
//  Move the keyboard chrome-focus ring to a new slot (-1 = guest) and refresh
//  which widget paints its focus visual.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SetChromeFocusIndex (int index)
{
    m_chromeFocusIndex = index;
    UpdateChromeFocusVisuals();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::UpdateChromeFocusVisuals
//
//  Push the current ring index into the MainMenu (focused-closed menu title),
//  the two bars, the drive widgets, the flat recorder and the desk scene's
//  outline so exactly one of them paints a focus ring.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::UpdateChromeFocusVisuals()
{
    int                index = m_chromeFocusIndex;
    ChromeFocusOrder   order = GetChromeFocusOrder();
    DriveBarFan::Stop  onBar = order.GetDriveBarStop (index);
    int                drive = order.GetDrive (index);



    m_chrome->SetDriveBarFocus (onBar);

    // A Disk II on the drive bar is drawn by its widget there.
    if (onBar.IsValid() && !onBar.isArrow)
    {
        const DeskDrive  & barDrive = m_chrome->GetDriveBarFan().GetFan().GetDrive (onBar.driveClass, onBar.entry);

        drive = DeskDrivePlan::IsMainDiskII (barDrive) ? barDrive.drive : -1;
    }

    if (index >= s_kChromeFocusMenuFirst && index <= s_kChromeFocusMenuLast)
    {
        m_chrome->GetMainMenu().SetFocusedMenu ((MainMenuId) index);
    }
    else
    {
        m_chrome->GetMainMenu().ClearFocus();
    }

    m_chrome->GetToolbar().SetFocusIndex         (order.GetToolbarEntry (index));
    m_chrome->GetStatus().GetBar().SetFocusIndex (order.GetStatusEntry (index));

    m_disks->GetDriveChrome()[0].SetFocused (drive == 0);
    m_disks->GetDriveChrome()[1].SetFocused (drive == 1);
    m_tapeDeck->GetWidget().SetFocused      (order.IsTape (index));

    for (int bar = 0; bar < ChromeFocusOrder::kInfobarCount; bar++)
    {
        int  stop = order.GetInfobarStop (bar);

        GetInfobarAtFocusIndex (stop)->SetFocusCueVisible (true);
        GetInfobarAtFocusIndex (stop)->OnFocusChanged     (stop == index);
    }

    m_scene->SyncFocusOutline();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::GetInfobarAtFocusIndex
//
////////////////////////////////////////////////////////////////////////////////

DxuiInfoBar * EmulatorShell::GetInfobarAtFocusIndex (int index) const
{
    DxuiInfoBar * const  bars[] = { &m_disks->GetChangeBanner(), &m_serialCard->GetBanner(), &m_networkCard->GetBanner() };
    int                  bar    = GetChromeFocusOrder().GetInfobar (index);



    static_assert (std::size (bars) == ChromeFocusOrder::kInfobarCount);

    return bar >= 0 ? bars[bar] : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::StepChromeFocus
//
//  The next stop of the ring in a direction, wrapping at the ends.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::StepChromeFocus (bool isForward)
{
    int            index = GetNextChromeFocusStop (m_chromeFocusIndex, isForward);
    DxuiInfoBar  * bar   = GetInfobarAtFocusIndex (index);



    SetChromeFocusIndex (index);

    if (bar != nullptr)
    {
        bar->OnFocusEntered (isForward);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::TryInfobarFocusKey
//
//  The focused infobar's keys. The guest gets the keyboard back after a press
//  that hides the infobar. When another notice takes the infobar's place, the focus
//  goes to its first button.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::TryInfobarFocusKey (WPARAM vk)
{
    DxuiInfoBar  * bar       = GetInfobarAtFocusIndex (m_chromeFocusIndex);
    bool           isHandled = bar != nullptr && bar->OnKey (DxuiInputState::MakeKeyEvent (DxuiKeyEventKind::Down, vk));



    if (isHandled && bar->GetFocusStop() < 0)
    {
        SetChromeFocusIndex ((bar->IsVisible() && bar->IsFocusable()) ? m_chromeFocusIndex : s_kChromeFocusNone);
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::DropHiddenInfobarFocus
//
//  An infobar can be hidden while it is focused, as its notice's cause ends. The
//  ring would then take the guest's keys with nothing focused.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DropHiddenInfobarFocus()
{
    const DxuiInfoBar  * bar = GetInfobarAtFocusIndex (m_chromeFocusIndex);



    if (bar != nullptr && bar->GetFocusStop() < 0)
    {
        SetChromeFocusIndex (s_kChromeFocusNone);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::GetChromeFocusOrder
//
////////////////////////////////////////////////////////////////////////////////

ChromeFocusOrder EmulatorShell::GetChromeFocusOrder() const
{
    std::vector<int>  driveBarCounts;



    if (m_scene->AreDrivesOnBar())
    {
        driveBarCounts = m_chrome->GetDriveBarFan().GetFan().GetEntryCounts();
    }

    return ChromeFocusOrder (m_chrome->GetToolbar().GetEntryCount(), m_chrome->GetStatus().GetBar().GetEntryCount(), driveBarCounts);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::GetNextChromeFocusStop
//
//  The stop after `index`, wrapping at either end. A stop with nothing on
//  screen is skipped: a bar entry that is in its See more menu, a hidden
//  infobar, a drive the machine doesn't have, a drive in a closed fan on the
//  drive bar, and a recorder that isn't connected. Drives drawn in 3D are
//  skipped too, since the Storage menu has every drive's commands. A Disk II
//  on the drive bar has its stop there.
//
////////////////////////////////////////////////////////////////////////////////

int EmulatorShell::GetNextChromeFocusStop (int index, bool isForward) const
{
    ChromeFocusOrder     order      = GetChromeFocusOrder();
    int                  driveCount = m_scene->CountDiskIiDrives();
    bool                 hasTape    = m_tapeDeck->IsTapeRecorderShown();
    const DxuiToolbar  & status     = m_chrome->GetStatus().GetBar();
    const DriveBarFan  & fan        = m_chrome->GetDriveBarFan().GetFan();
    std::vector<bool>    canFocus ((size_t) order.GetCount(), true);



    for (int stop = 0; stop < order.GetCount(); stop++)
    {
        int                  toolbarEntry = order.GetToolbarEntry (stop);
        int                  statusEntry  = order.GetStatusEntry  (stop);
        int                  drive        = order.GetDrive        (stop);
        DriveBarFan::Stop    onBar        = order.GetDriveBarStop (stop);
        const DxuiInfoBar  * bar          = GetInfobarAtFocusIndex (stop);

        if ((toolbarEntry >= 0 && !m_chrome->GetToolbar().IsEntryShown (toolbarEntry)) ||
            (statusEntry  >= 0 && !status.IsEntryShown (statusEntry))                  ||
            (bar != nullptr && !(bar->IsVisible() && bar->IsFocusable()))              ||
            (drive        >= 0 && !ChromeFocusOrder::CanFocusDrive (drive, driveCount, m_chrome->IsDiskIiOnDriveBar (drive), DeskSceneActive())) ||
            (onBar.IsValid()   && !fan.IsStopShown (onBar))                            ||
            (order.IsTape (stop) && !hasTape))
        {
            canFocus[(size_t) stop] = false;
        }
    }

    return PrinterFocusOrder::GetNext (canFocus, order.GetCount(), index, isForward, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::IsDriveRowFocused
//
//  Whether the keyboard focus is on a drive or the recorder, which raises the
//  strip they slide up on.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::IsDriveRowFocused() const
{
    ChromeFocusOrder  order = GetChromeFocusOrder();



    return order.GetDrive (m_chromeFocusIndex) >= 0 || order.IsTape (m_chromeFocusIndex) ||
           order.GetDriveBarStop (m_chromeFocusIndex).IsValid();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::MoveFocusOffClosedFan
//
//  The pointer opened another class's fan, which closed the one with the
//  focus. The focus moves to the arrow of the closed one.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::MoveFocusOffClosedFan()
{
    ChromeFocusOrder   order = GetChromeFocusOrder();
    DriveBarFan::Stop  onBar = order.GetDriveBarStop (m_chromeFocusIndex);



    if (onBar.IsValid() && !onBar.isArrow && !m_chrome->GetDriveBarFan().GetFan().IsStopShown (onBar))
    {
        SetChromeFocusIndex (order.FindDriveBarStop ({ onBar.driveClass, -1, true }));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::HandleChromeFocusKey
//
//  Own every keydown while the chrome keyboard-focus ring is active. Tab /
//  Shift+Tab traverse the whole ring (see ChromeFocusOrder);
//  Left/Right move among the menu titles; Enter/Space/Down open a dropdown
//  or activate the focused drive or recorder; Up/Down move through a class's
//  drives on the drive bar, opening its fan, which Esc closes; Esc/F10 exits
//  the ring. When a dropdown is open, keys delegate to MainMenu and the index
//  is reconciled with whatever the menu did. Always consumes the key.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::HandleChromeFocusKey (WPARAM vk)
{
    ChromeFocusOrder   order       = GetChromeFocusOrder();
    bool               shift       = DxuiInputState::IsKeyDown (VK_SHIFT);
    int                index       = m_chromeFocusIndex;
    bool               exitVk      = (vk == VK_ESCAPE || vk == VK_F10);
    bool               menuIsOpen  = m_chrome->GetMainMenu().IsOpen();
    bool               onMenuTitle = order.GetMenu (index) >= 0;
    bool               onToolbar   = order.GetToolbarEntry (index) >= 0;
    bool               onStatus    = order.GetStatusEntry  (index) >= 0;
    DriveBarFan::Stop  onBar       = order.GetDriveBarStop (index);
    int                fanClass    = m_chrome->GetDriveBarFan().GetFan().GetKeyboardClass();



    // A toolbar picker or a keyboard-opened flyout owns navigation; Escape
    // closes it and leaves the entry focused.
    if (m_chrome->GetToolbar().OwnsKeyboard())
    {
        (void) m_chrome->GetToolbar().HandleKey (vk);
    }
    else if (m_chrome->GetStatus().GetBar().OwnsKeyboard())
    {
        (void) m_chrome->GetStatus().GetBar().HandleKey (vk);
    }

    // An open dropdown owns navigation; delegate and reconcile the ring.
    else if (menuIsOpen)
    {
        bool  ringOwned = (m_chromeFocusIndex != s_kChromeFocusNone);
        int   openIdx   = (int) m_chrome->GetMainMenu().GetOpenMenu();

        m_chrome->GetMainMenu().HandleKey (vk);

        if (m_chrome->GetMainMenu().IsOpen())
        {
            // Still open: a ring-owned menu tracks the (possibly switched)
            // title. A menu opened outside the ring (Alt mnemonic / mouse)
            // stays un-owned so closing it returns to the guest rather than
            // stranding focus on a title the user never Tab'd to.
            if (ringOwned)
            {
                SetChromeFocusIndex ((int) m_chrome->GetMainMenu().GetOpenMenu());
            }
        }
        else if (exitVk && ringOwned)
        {
            // Esc/F10 closed a ring-opened dropdown: keep the title focused.
            SetChromeFocusIndex (openIdx);
        }
        else
        {
            // Dispatched a command (or closed a menu the ring never owned):
            // hand focus back to the guest.
            SetChromeFocusIndex (s_kChromeFocusNone);
        }
    }

    // An infobar moves between its buttons and presses them, and Esc closes
    // one that has a close box.
    else if (TryInfobarFocusKey (vk))
    {
    }

    // Escape closes the fan that the keyboard opened, and the focus moves to
    // the arrow that opens it again.
    else if (vk == VK_ESCAPE && onBar.IsValid() && fanClass >= 0)
    {
        SetChromeFocusIndex (order.FindDriveBarStop ({ fanClass, -1, true }));
    }
    else if (exitVk)
    {
        SetChromeFocusIndex (s_kChromeFocusNone);
    }
    else if (vk == VK_TAB)
    {
        StepChromeFocus (!shift);
    }

    // A menu title is focused with its dropdown closed. Left/Right wrap within
    // the titles here rather than walking the whole ring.
    else if (onMenuTitle && vk == VK_LEFT)
    {
        SetChromeFocusIndex ((index == s_kChromeFocusMenuFirst) ? s_kChromeFocusMenuLast : index - 1);
    }
    else if (onMenuTitle && vk == VK_RIGHT)
    {
        SetChromeFocusIndex ((index == s_kChromeFocusMenuLast) ? s_kChromeFocusMenuFirst : index + 1);
    }
    else if (onMenuTitle && (vk == VK_DOWN || vk == VK_RETURN || vk == VK_SPACE))
    {
        m_chrome->GetMainMenu().Open ((MainMenuId) index, true);
    }

    // A toolbar entry is focused: Enter, Space or Down activates it, which
    // for a picker opens its list and for the volume entry opens its flyout
    // with the slider taking the keys that follow.
    else if (onToolbar && (vk == VK_DOWN || vk == VK_RETURN || vk == VK_SPACE))
    {
        m_chrome->GetToolbar().ActivateFocused();
    }

    // The status bar's menus open upward, so Up opens one there.
    else if (onStatus && (vk == VK_UP || vk == VK_RETURN || vk == VK_SPACE))
    {
        m_chrome->GetStatus().GetBar().ActivateFocused();
    }

    // The fans open upward, so Up opens one from its widget or its arrow.
    else if (onBar.IsValid() && (vk == VK_UP || (onBar.isArrow && (vk == VK_RETURN || vk == VK_SPACE))))
    {
        SetChromeFocusIndex (order.GetStopAbove (index));
    }
    else if (onBar.IsValid() && vk == VK_DOWN)
    {
        SetChromeFocusIndex (order.GetStopBelow (index));
    }

    // The drive moves to its class's widget, and the focus goes with it.
    else if (onBar.IsValid() && (vk == VK_RETURN || vk == VK_SPACE))
    {
        m_chrome->ActivateDriveBarEntry (onBar.driveClass, onBar.entry);
        SetChromeFocusIndex (order.FindDriveBarStop ({ onBar.driveClass, 0, false }));
    }

    // A bar entry, a drive or the recorder is focused. Left/Right walk the whole
    // ring so horizontal arrows feel natural along the strips.
    else if (vk == VK_LEFT)
    {
        StepChromeFocus (false);
    }
    else if (vk == VK_RIGHT)
    {
        StepChromeFocus (true);
    }
    else if (vk == VK_RETURN || vk == VK_SPACE)
    {
        if (order.GetDrive (index) >= 0)
        {
            m_disks->BrowseForDisk (m_disks->GetDriveChrome()[(size_t) order.GetDrive (index)].GetDrive());
        }
        else if (order.IsTape (index))
        {
            m_tapeDeck->HandleTapeClick (TapeDeckRegion::Name);
        }
    }

    // The ring owns every keydown it sees -- an unrecognized key is swallowed
    // rather than leaking through to the guest. See the banner.
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::TryGetDriveTip
//
//  The drives' tip at a point. A drive on the desk or the fullscreen strip is
//  in the scene. The flat row and the drive bar under the desk have widgets,
//  so a point with no tip in the scene is looked up there.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::TryGetDriveTip (POINT clientPx, DxuiTip & tip)
{
    tip = DxuiTip();

    if (DeskSceneActive())
    {
        m_scene->GetDriveTooltip (clientPx.x, clientPx.y, tip.text, tip.anchor);
    }

    if (tip.text.empty())
    {
        m_disks->GetWidgetTooltip (clientPx, tip.text, tip.anchor);
    }

    return !tip.text.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnMouseMove
//
//  Routes one pointer move through every chrome consumer, in priority order.
//
//  The two guest-input modes sit at the top and behave OPPOSITELY, which is
//  the thing to know before editing this:
//
//    paddle mode  captures. It consumes the move outright -- relative motion
//                 drives the held axes and the cursor is snapped back to
//                 center -- so the chrome must never see it, and the function
//                 bails immediately.
//    mouse mode   does NOT capture. It maps the position to the guest and
//                 then deliberately falls through to normal routing, because
//                 the viewport carries no chrome and moves over the menu bar
//                 or drive band must keep working exactly as before.
//
//  Below that, UiShell gets first refusal (it owns the caption bar and nav
//  strip); anything it claims ends the walk. What remains is the shell's own
//  chrome: joystick button, command toolbar, //c switch strip, and the drive
//  widgets, each pairing a hover update with a tooltip show / hide request.
//
//  Tooltips are REQUESTS, not shows -- the dwell timers in TryPresentUiFrame decide
//  when a popup actually appears, so a fast pass over three widgets does not
//  flash three tooltips.
//
//  The drive walk runs before the shell dispatch because it has to visit
//  every widget regardless of hit: leaving a widget is what re-arms its
//  basename marquee, so an early exit on the first hit would strand the
//  previously hovered drive mid-scroll.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnMouseMove (WPARAM wParam, LPARAM lParam)
{
    HRESULT            hr           = S_OK;
    DxuiMessageResult  result       = DxuiMessageResult::NotHandled;
    int                x            = ((int) (short) LOWORD (lParam));
    int                y            = ((int) (short) HIWORD (lParam));
    POINT              pointer      = { x, y };
    bool               leftDown     = (wParam & MK_LBUTTON) != 0;
    bool               shellHandled = false;
    int64_t            nowMs        = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                                          std::chrono::steady_clock::now().time_since_epoch()).count();



    // The update indicator sits in the caption, above every band, so a move
    // over it is its own and nothing below sees it.
    if (!m_input->GetMouseInput().IsPaddleCaptured() && m_updater->OfferMouseToUpdateIndicator (DxuiMouseEventKind::Move, x, y))
    {
        return DxuiMessageResult::Handled;
    }

    // A drag the press began on the scene uses the move. Never under paddle
    // capture: no drag can begin there today, since the press handler bails
    // out first, but the failure that change would cause is a game whose
    // paddles stop responding, so the capture is tested here too.
    if (!m_input->GetMouseInput().IsPaddleCaptured() && m_scene->OnDragMove (x, y, wParam, nowMs))
    {
        return DxuiMessageResult::Handled;
    }

    // Paddle mode owns the pointer while captured: relative motion drives
    // the held paddle axes and the cursor is snapped back to center, so the
    // chrome never sees the move.
    if (m_input->GetMouseInput().IsPaddleCaptured())
    {
        m_input->GetMouseInput().UpdatePaddleFromMouse (x, y);
        result = DxuiMessageResult::Handled;
    }

    BAIL_OUT_IF (m_input->GetMouseInput().IsPaddleCaptured(), S_OK);

    // //c Mouse mode (non-capturing): a move over the emulator viewport
    // drives the guest mouse via absolute mapping. Deliberately falls
    // through to normal routing — the viewport has no chrome, and moves
    // outside it (menu bar, drive band) behave exactly as before.
    if (m_input->GetMouseInput().IsGuestMouseActive())
    {
        m_input->GetMouseInput().UpdateGuestMouseFromHost (x, y);
    }

    m_scene->UpdateHover (x, y, nowMs);

    // The drive bar's fan opens over a class's widget and closes when the
    // pointer moves off it and its panel.
    if (m_chrome->UpdateDriveBarHover (pointer))
    {
        MoveFocusOffClosedFan();
        m_renderer->GetD3D().MarkRedrawNeeded();
    }

    // A fresh hover over a drive widget replays its basename marquee, so
    // the full filename can be re-read on demand. The same pass notes a
    // write-protected drive under the pointer so the WP tooltip can show.
    for (DriveWidget & drive : m_disks->GetDriveChrome())
    {
        RECT  outer    = drive.GetOuterRect();
        RECT  iconRect = drive.GetInfoIconRect();
        bool  inside   = x >= outer.left && x < outer.right &&
                         y >= outer.top  && y < outer.bottom;
        bool  onIcon   = drive.HasWozConflict() && PtInRect (&iconRect, pointer);

        if (drive.UpdateMarqueeHover (inside, onIcon, nowMs))
        {
            // The band's button treatment appeared or went away. A static
            // emulator picture presents no frames on its own, so without this
            // the highlight would land on whatever frame happened next.
            m_renderer->GetD3D().MarkRedrawNeeded();
        }
    }

    if (m_tapeDeck->GetWidget().UpdateHover (x, y))
    {
        m_renderer->GetD3D().MarkRedrawNeeded();
    }

    shellHandled = m_uiShell.OnMouseMove (x, y, leftDown);

    if (shellHandled)
    {
        result = DxuiMessageResult::Handled;
    }

    BAIL_OUT_IF (shellHandled, S_OK);

    // The command toolbar and the //c switch bar, and the window's tip.
    m_chrome->OnMouseMove (x, y, nowMs);

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnMouseLeave
//
//  Routes through UiShell so chrome painters (title-bar caption
//  buttons, nav strip) drop their hot-button / hover state when the
//  cursor exits the window via the non-client area.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnMouseLeave()
{
    int64_t  nowMs = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                         std::chrono::steady_clock::now().time_since_epoch()).count();



    m_uiShell.OnMouseLeave();

    m_updater->OnMouseLeave();

    // Drop drive marquee-hover state so re-entering the window re-triggers
    // the basename scroll.
    for (DriveWidget & drive : m_disks->GetDriveChrome())
    {
        drive.UpdateMarqueeHover (false, false, nowMs);
    }

    if (m_chrome->UpdateDriveBarHover (POINT { INT_MIN / 2, INT_MIN / 2 }))
    {
        m_renderer->GetD3D().MarkRedrawNeeded();
    }

    // Off every control, so the recorder's magnified controls ease back down
    // and the desk's scrolling name returns to its start.
    m_tapeDeck->GetWidget().UpdateHover (INT_MIN / 2, INT_MIN / 2);
    m_scene->ClearHover (nowMs);

    m_renderer->GetD3D().MarkRedrawNeeded();

    m_chrome->OnMouseLeave (nowMs);

    // //c Mouse mode: the cursor left the window entirely — release the
    // guest mouse target (non-capturing contract).
    if (m_machine.GetMouse() != nullptr)
    {
        m_machine.GetMouse()->ClearHostTarget();
    }

    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnSetCursor
//
//  //c Mouse mode is non-capturing but hides the host cursor while it is
//  over the emulator viewport (the guest draws its own pointer); leaving
//  the viewport -- or the client area -- restores the normal arrow.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnSetCursor (WORD hitTest)
{
    DxuiMessageResult  result     = DxuiMessageResult::NotHandled;
    POINT              pt         = {};
    bool               overGuest  = false;



    // Only hide the cursor once guest software has turned the mouse on
    // (IsGuestMouseLive) -- over a BASIC prompt or a non-mouse game the guest
    // draws no pointer, so hiding the host cursor would just look broken.
    // Short-circuit order matters: the cursor is only read once that holds.
    overGuest = hitTest == HTCLIENT
                && m_input->GetMouseInput().IsGuestMouseLive()
                && DxuiInputState::GetCursorPos (&pt)
                && ScreenToClient (m_hwnd, &pt);

    if (overGuest && CrtMonitorActive())
    {
        // With the desk scene, "over the display" means over the curved
        // glass itself, not the bounding rect around it.
        SceneHitResult  hit = m_scene->DeskSceneHit (pt.x, pt.y);

        overGuest = hit.target == SceneHitResult::Target::Glass;
    }
    else if (overGuest)
    {
        overGuest = pt.x >= m_viewportBoundsPx.left && pt.x < m_viewportBoundsPx.right
                 && pt.y >= m_viewportBoundsPx.top  && pt.y < m_viewportBoundsPx.bottom;
    }

    if (overGuest)
    {
        SetCursor (nullptr);
        result = DxuiMessageResult::Handled;
    }
    else if (hitTest == HTCLIENT && DeskSceneActive() &&
             DxuiInputState::GetCursorPos (&pt) && ScreenToClient (m_hwnd, &pt) && m_scene->IsGrabbableAt (pt.x, pt.y))
    {
        // IDC_HAND over what the left button can drag: the recorder's volume
        // wheel and the bezel's tilt marks.
        SetCursor (LoadCursorW (nullptr, IDC_HAND));
        result = DxuiMessageResult::Handled;
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::OnMouseWheel
//
//  The wheel frames the desk scene, except under paddle capture: the pointer
//  is then hidden and confined for a game, and a wheel notch there is not a
//  request to reframe the scene. Mouse mode is not excluded; the guest mouse
//  has no wheel, so zooming is available while pointing.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnMouseWheel (WPARAM wParam, LPARAM lParam, bool horizontal)
{
    int     delta = GET_WHEEL_DELTA_WPARAM (wParam);
    POINT   onBar = { (int) (short) LOWORD (lParam), (int) (short) HIWORD (lParam) };
    POINT   onFly = onBar;
    bool    pinch = (GET_KEYSTATE_WPARAM (wParam) & MK_CONTROL) != 0;



    // The volume flyout is drawn over the scene, so the wheel over it sets the
    // volume and must not also zoom the desk.
    if (!m_input->GetMouseInput().IsPaddleCaptured() && delta != 0 && m_hwnd != nullptr && ScreenToClient (m_hwnd, &onFly) &&
        m_chrome->GetStatus().GetBar().OnToolbarWheel (onFly.x, onFly.y, horizontal ? 0.0f : (float) delta / (float) WHEEL_DELTA))
    {
        m_renderer->GetD3D().MarkRedrawNeeded();
        return DxuiMessageResult::Handled;
    }

    // Ctrl+wheel over the drive bar zooms the bar, in any theme, ahead of
    // the scene, which would otherwise take it as a zoom of the desk.
    if (pinch && !horizontal && delta != 0 && !m_input->GetMouseInput().IsPaddleCaptured() && m_hwnd != nullptr &&
        ScreenToClient (m_hwnd, &onBar) && m_chrome->ZoomDriveBar (onBar, (float) delta / (float) WHEEL_DELTA))
    {
        return DxuiMessageResult::Handled;
    }

    if (m_input->GetMouseInput().IsPaddleCaptured())
    {
        return DxuiMessageResult::NotHandled;
    }

    return m_scene->OnMouseWheel (wParam, lParam, horizontal);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::OnGesture
//
//  Touchscreen pinch and drag frame the desk scene. A one-finger drag is
//  pointing when the guest mouse is live, and the scene does not handle it.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnGesture (WPARAM wParam, LPARAM lParam)
{
    return m_scene->OnGesture (wParam, lParam, m_input->GetMouseInput().IsGuestMouseLive());
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnLButtonDown
//
//  Press half of the click pair. Unlike the release, this handler mostly
//  ARMS things -- pressed visuals, capture, dismissals -- and leaves the
//  acting to OnLButtonUp, which is what makes a press-then-drag-off cancel
//  the way a Windows button should.
//
//  Paddle capture short-circuits everything: the pointer is hidden and
//  confined, so the press is fire button 0 and no chrome may see it.
//
//  Otherwise the press is broadcast rather than routed. Every widget gets its
//  pressed state set, because they are hit-tested independently and only one
//  can match; there is no consumption chain to respect on the way down.
//
//  Two dismissal behaviors ride along:
//
//    focus ring   a click anywhere hands focus back to the pointer, so the
//                 painted keyboard-focus visual is dropped rather than left
//                 stranded on whatever the keyboard last selected
//    open menu    a press OUTSIDE the menu strip closes the menu. The popup
//                 takes no capture, so the owning window is the only thing
//                 positioned to notice a click-away
//
//  The UI shell's return is explicitly ignored: nothing later in this handler
//  varies on it, and the message is always reported as not fully handled so
//  the default processing still runs.
//
//  The guest mouse button is gated on IsGuestMouseLive rather than merely
//  active -- guest software must have turned the mouse ON -- so a click at a
//  BASIC prompt is not silently swallowed by a device nobody is reading.
//
//  A press on empty scene BACKGROUND arms a pan instead. It is armed last,
//  after every widget has had its say, so dragging can never steal a click
//  from something that wanted it.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnLButtonDown (WPARAM wParam, LPARAM lParam)
{
    HRESULT                              hr          = S_OK;
    DxuiMessageResult                    result      = DxuiMessageResult::NotHandled;
    int                                  x           = ((int) (short) LOWORD (lParam));
    int                                  y           = ((int) (short) HIWORD (lParam));
    bool                                 consumed    = false;
    bool                                 chromeTook  = false;
    bool                                 toolbarTook = false;
    ScenePointerContext                  context;



    // While paddle-captured, the left button is fire button 0 and the
    // pointer is hidden/confined, so nothing else acts on the press.
    if (m_input->GetMouseInput().IsPaddleCaptured())
    {
        m_input->GetMouseInput().PushPaddleButton (0, true);
        result = DxuiMessageResult::Handled;
    }

    BAIL_OUT_IF (m_input->GetMouseInput().IsPaddleCaptured(), S_OK);

    // The caption's update indicator, ahead of the capture and every band:
    // nothing else lives in the caption strip's client area.
    if (m_updater->OfferMouseToUpdateIndicator (DxuiMouseEventKind::Down, x, y))
    {
        return DxuiMessageResult::Handled;
    }

    SetCapture (m_hwnd);

    // A mouse press drops the keyboard chrome-focus ring: clicking anywhere
    // hands focus back to the pointer, so the painted focus visual should
    // not linger. A click that opens a menu is then tracked via IsOpen().
    if (m_chromeFocusIndex != s_kChromeFocusNone)
    {
        SetChromeFocusIndex (s_kChromeFocusNone);
    }

    // A press outside the menu strip closes an open menu.
    m_chrome->DismissMenuOutside (x, y);

    //  Before the rest of the chrome: the bar sits in its own band and
    //  overlaps nothing, so an event inside it belongs to it and to nothing
    //  else.
    if (m_disks->OfferMouseToChangeBanner (DxuiMouseEventKind::Down, x, y) ||
        m_serialCard->OfferMouseToBanner  (DxuiMouseEventKind::Down, x, y) ||
        m_networkCard->OfferMouseToBanner (DxuiMouseEventKind::Down, x, y))
    {
        return DxuiMessageResult::Handled;
    }

    // The command toolbar and the //c switch bar. Return on a press the
    // toolbar took, as the release does: the volume flyout is drawn over the
    // compass and the scene.
    chromeTook = m_chrome->OnLButtonDown (x, y, toolbarTook);
    BAIL_OUT_IF (toolbarTook, S_OK);

    // The UI shell (debug panels, on-screen buttons) gets first crack at
    // the press. We still report the message as not fully handled, but its
    // verdict is not moot: a widget that took the press owns the release
    // too, and the scene gestures below must not arm over it.
    consumed   = m_uiShell.OnLButtonDown (x, y);
    chromeTook = chromeTook || consumed;

    // //c Mouse mode: a press over the picture is the guest's mouse button.
    m_input->GetMouseInput().PressGuestMouseButton (x, y);

    context.isMenuOpen      = m_chrome->IsMenuOpen();
    context.isChromeTaken   = chromeTook;
    context.isGuestPointing = m_input->GetMouseInput().IsGuestMouseLive();

    result = m_scene->OnLButtonDown (x, y, wParam, context);

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnLButtonUp
//
//  Where clicks actually DO things. This is a strict priority chain -- the
//  first consumer to claim the release ends the walk -- and the order is the
//  contract:
//
//    paddle capture   fire button 0, capture retained
//    toolbar          button dispatch / mute / slider drop
//    //c switch strip reset, 80/40, keyboard
//    UI shell         debug panels and on-screen buttons
//    input-mode button
//    suppressed drop  (see below)
//    drive widgets    body browses, eject ejects then browses
//    viewport         paddle re-grab
//
//  Three of these are subtle enough to be worth stating outright.
//
//  The input-mode button routes through ToggleInputMappingMode -- the same
//  entry point as the Machine menu command -- rather than assigning the mode
//  directly, so leaving a mode still neutralizes its held arrow / X / Z
//  inputs. Setting the field would strand whatever was down at the time.
//
//  The suppressed-click check exists because a completed OLE drop onto a
//  drive widget is followed by a WM_LBUTTONUP from the OS that lands on that
//  same drive. Without swallowing it, dropping a disk image mounts it and
//  then immediately opens the file-open dialog on top of it.
//
//  The paddle re-grab predicate is captured BEFORE StartPaddleCapture runs,
//  because that call sets m_input->IsPaddleCaptured() -- re-testing afterwards reads
//  false and the bail below would not fire.
//
//  The guest mouse button release at the end is deliberately NOT viewport-
//  gated, unlike the press. A press inside the viewport released outside it
//  must still clear the button, or the guest is left with it stuck down.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnLButtonUp (WPARAM wParam, LPARAM lParam)
{
    HRESULT                              hr            = S_OK;
    DxuiMessageResult                    result        = DxuiMessageResult::NotHandled;
    int                                  x             = ((int) (short) LOWORD (lParam));
    int                                  y             = ((int) (short) HIWORD (lParam));
    DriveWidgetRegion                    region        = DriveWidgetRegion::None;
    TapeDeckRegion                       tapeRegion    = TapeDeckRegion::None;
    Apple2cSwitchBar::Part               switchPart    = Apple2cSwitchBar::Part::None;
    bool                                 toolbarTook   = false;
    bool                                 shellTook     = false;
    bool                                 onSwitchPart  = false;
    bool                                 wasSuppressed = false;
    bool                                 driveTook     = false;
    bool                                 canGrabPaddle = false;



    UNREFERENCED_PARAMETER (wParam);

    m_scene->ReleaseRecorderKey();

    //  THE CLICK-CAPTURE GOES BACK FIRST, whatever this release turns out to
    //  mean. OnLButtonDown takes it unconditionally, so every path out of
    //  here owes it back -- and the paths that returned early did not give
    //  it, leaving the pointer held by a window that had stopped expecting
    //  to hold it. The change banner's release was one: clicking Reload or
    //  Keep left every later click going to this window wherever it landed.
    //
    //  Released here rather than in each branch because the branches are the
    //  part that keeps growing, and a new early return should not have to
    //  know this.
    //
    //  PADDLE MODE IS THE EXCEPTION and holds the pointer on purpose, so it
    //  keeps it across the click; the button release below is its own.
    if (!m_input->GetMouseInput().IsPaddleCaptured())
    {
        ReleaseCapture();
    }

    //  The update indicator's own press ends here, and its click is this
    //  release landing on it.
    if (!m_input->GetMouseInput().IsPaddleCaptured() && m_updater->OfferMouseToUpdateIndicator (DxuiMouseEventKind::Up, x, y))
    {
        return DxuiMessageResult::Handled;
    }

    //  The release is what makes a button fire, so the bar has to see both
    //  halves of the click.
    if (m_disks->OfferMouseToChangeBanner (DxuiMouseEventKind::Up, x, y) ||
        m_serialCard->OfferMouseToBanner  (DxuiMouseEventKind::Up, x, y) ||
        m_networkCard->OfferMouseToBanner (DxuiMouseEventKind::Up, x, y))
    {
        return DxuiMessageResult::Handled;
    }

    // A drag the press began on the scene ends with the release.
    if (m_scene->EndLButtonDrag (x, y))
    {
        return DxuiMessageResult::Handled;
    }

    // While paddle-captured, the left button is fire button 0; release it
    // and keep the capture (the transient click-capture path is bypassed).
    if (m_input->GetMouseInput().IsPaddleCaptured())
    {
        m_input->GetMouseInput().PushPaddleButton (0, false);
        result = DxuiMessageResult::Handled;
    }

    BAIL_OUT_IF (m_input->GetMouseInput().IsPaddleCaptured(), S_OK);

    // The command toolbar, and the //c switch bar's part under the release.
    toolbarTook = m_chrome->OnLButtonUp (x, y, switchPart);

    BAIL_OUT_IF (toolbarTook, S_OK);

    shellTook = m_uiShell.OnLButtonUp (x, y);

    BAIL_OUT_IF (shellTook, S_OK);

    onSwitchPart = switchPart != Apple2cSwitchBar::Part::None;

    if (onSwitchPart)
    {
        // A latched switch is drawn sunk or proud on the next present, and
        // over a static screen this click is the only thing asking for one.
        m_chrome->HandleSwitchBarClick (switchPart);
        m_renderer->GetD3D().MarkRedrawNeeded();
    }

    BAIL_OUT_IF (onSwitchPart, S_OK);

    // If we just finished an OLE drop on a drive widget, the OS posts
    // a WM_LBUTTONUP that lands here on top of the drive. Swallow it
    // so the user doesn't see the file-open dialog pop up immediately
    // after the dropped image mounts.
    wasSuppressed = m_window->ConsumeSuppressedDropClick();

    BAIL_OUT_IF (wasSuppressed, S_OK);

    // The drive bar under the desk scene or a compact theme's picture, whose
    // drives are not scene objects.
    driveTook = m_scene->AreDrivesOnBar() && m_chrome->HandleDriveBarClick (POINT { x, y });

    BAIL_OUT_IF (driveTook, S_OK);

    // The recorder on the drive bar is the flat widget, not a
    // scene object.
    if (m_tapeDeck->IsRecorderOnDriveBar())
    {
        tapeRegion = m_tapeDeck->GetWidget().HitTest (x, y);

        if (tapeRegion != TapeDeckRegion::None)
        {
            m_tapeDeck->HandleTapeClick (tapeRegion);
            driveTook = true;
        }
    }

    BAIL_OUT_IF (driveTook, S_OK);

    // Drive clicks. Scene active: the 3D drives resolve through the hit
    // tester with the same region semantics (slot = eject + browse, body =
    // browse); otherwise the 2D widget walk. Either way the actions route
    // through the identical handlers -- the scene only changes how hits are
    // found, never what they do.
    if (DeskSceneActive())
    {
        driveTook = m_scene->OnLButtonUp (x, y);
    }
    else
    {
        for (DriveWidget & drive : m_disks->GetDriveChrome())
        {
            region = drive.HitTest (x, y);

            // The info icon only explains, so a click on it is taken and
            // nothing happens -- above all, the disk is not ejected.
            if (region == DriveWidgetRegion::Info)
            {
                driveTook = true;
                break;
            }

            if (region == DriveWidgetRegion::Body || region == DriveWidgetRegion::Eject)
            {
                if (region == DriveWidgetRegion::Eject)
                {
                    m_disks->Eject (6, drive.GetDrive());
                }

                m_disks->BrowseForDisk (drive.GetDrive());

                driveTook = true;
                break;
            }
        }

        tapeRegion = driveTook ? TapeDeckRegion::None : m_tapeDeck->GetWidget().HitTest (x, y);

        if (tapeRegion != TapeDeckRegion::None)
        {
            m_tapeDeck->HandleTapeClick (tapeRegion);
            driveTook = true;
        }
    }

    BAIL_OUT_IF (driveTook, S_OK);

    // (The standalone printer indicator's click-to-open is retired: the
    // toolbar's Printer button dispatches IDM_PRINTER_PREVIEW instead, DCR-2.)

    // A bare left-click on the emulator screen (no chrome / widget / drive
    // hit) in Paddle mode re-grabs the pointer after an Esc release. The
    // predicate is captured BEFORE the call, because StartPaddleCapture sets
    // m_input->IsPaddleCaptured() and re-testing it afterwards would read false.
    canGrabPaddle = m_input->GetPointerMode() == InputMappingMode::Paddle && !m_input->GetMouseInput().IsPaddleCaptured();

    if (canGrabPaddle)
    {
        m_input->GetMouseInput().StartPaddleCapture();
        result = DxuiMessageResult::Handled;
    }

    BAIL_OUT_IF (canGrabPaddle, S_OK);

    // //c Mouse mode: any left release drops the guest mouse button.
    m_input->GetMouseInput().ReleaseGuestMouseButton();

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnRButtonDown / OnRButtonUp
//
//  In Paddle mode the right mouse button is fire button 1. Otherwise a right
//  drag on the desk scene orbits it, and a right click on a drive or the
//  recorder opens its menu; anything else falls through to the default
//  handler.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnRButtonDown (WPARAM wParam, LPARAM lParam)
{
    DxuiMessageResult  result = DxuiMessageResult::NotHandled;



    UNREFERENCED_PARAMETER (wParam);

    if (m_input->GetMouseInput().IsPaddleCaptured())
    {
        m_input->GetMouseInput().PushPaddleButton (1, true);
        result = DxuiMessageResult::Handled;
    }
    else if (!m_chrome->GetStatus().GetBar().IsPointOnFlyout ((int) (short) LOWORD (lParam), (int) (short) HIWORD (lParam)) &&
             m_scene->OnRButtonDown ((int) (short) LOWORD (lParam), (int) (short) HIWORD (lParam)))
    {
        // Capture for the drag, so its release arrives here wherever it
        // lands.
        SetCapture (m_hwnd);
        result = DxuiMessageResult::Handled;
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnRButtonUp
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnRButtonUp (WPARAM wParam, LPARAM lParam)
{
    DxuiMessageResult  result = DxuiMessageResult::NotHandled;



    UNREFERENCED_PARAMETER (wParam);

    if (m_scene->OnRButtonUp ((int) (short) LOWORD (lParam), (int) (short) HIWORD (lParam)))
    {
        return DxuiMessageResult::Handled;
    }

    if (m_input->GetMouseInput().IsPaddleCaptured())
    {
        m_input->GetMouseInput().PushPaddleButton (1, false);
        result = DxuiMessageResult::Handled;
    }
    else if (!m_chrome->IsMenuOpen() && !m_input->GetMouseInput().IsGuestMouseLive())
    {
        // The drive band and the fullscreen strip have no orbit to share the
        // button with: a right-click there is the device's menu.
        int  x      = (int) (short) LOWORD (lParam);
        int  y      = (int) (short) HIWORD (lParam);
        int  device = StorageDeviceAt (x, y);

        if (device >= 0)
        {
            m_chrome->MarkDriveBarRecent (POINT { x, y });
            ShowStorageContextMenu (device, x, y);
            result = DxuiMessageResult::Handled;
        }
        else if (IsOnDriveBar (x, y))
        {
            m_chrome->MarkDriveBarRecent (POINT { x, y });
            ShowDriveBarContextMenu (x, y);
            result = DxuiMessageResult::Handled;
        }
        else if (IsOnSwitchBar (x, y))
        {
            ShowSwitchBarContextMenu (x, y);
            result = DxuiMessageResult::Handled;
        }
        else if (x >= m_viewportBoundsPx.left && x < m_viewportBoundsPx.right &&
                 y >= m_viewportBoundsPx.top  && y < m_viewportBoundsPx.bottom)
        {
            ShowViewContextMenu (x, y);
            result = DxuiMessageResult::Handled;
        }
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDeviceAt
//
//  Which storage device is under a client point, as the left-click chain
//  finds it: in the desk scene (or on the fullscreen strip) its drives, the
//  recorder and the recorder's labels; otherwise the flat drive widgets and
//  the flat tape deck. 0 or 1 for a drive, kStorageMenuRecorder for the
//  recorder, -1 for neither.
//
////////////////////////////////////////////////////////////////////////////////

int EmulatorShell::StorageDeviceAt (int x, int y) const
{
    POINT                 pt    = { x, y };
    const DriveBarFan   & fan   = m_chrome->GetDriveBarFan().GetFan();
    int                   c     = -1;
    int                   entry = -1;



    // The drive bar first, in every theme: it is drawn over the scene and
    // the flat drive widgets.
    if (m_chrome->GetDriveBarFan().IsVisible() && fan.HitTest (pt, c, entry))
    {
        const DeskDrive  & drive = fan.GetDrive (c, entry);

        return DeskDrivePlan::IsMainDiskII (drive)
               ? drive.drive
               : kStorageMenuBar + c * ShellDeskScene::kBarDropClassStride + entry;
    }

    if (m_tapeDeck->IsRecorderOnDriveBar() && m_tapeDeck->GetWidget().HitTest (x, y) != TapeDeckRegion::None)
    {
        return kStorageMenuRecorder;
    }

    if (DeskSceneActive())
    {
        bool            inStrip = AreDrivesOnStrip() &&
                                  m_scene->GetStripRectPx().bottom > m_scene->GetStripRectPx().top &&
                                  PtInRect (&m_scene->GetStripRectPx(), pt);
        int             extra   = inStrip ? -1 : m_scene->GetExtraUnder (m_scene->DeskSceneHit (x, y), x, y);
        SceneHitResult  hit     = m_scene->StorageHit (x, y);



        // A 3.5-inch drive or hard disk in front of the Disk II takes the
        // click, as a left click does.
        if (extra >= 0)
        {
            return kStorageMenuDeskExtra + extra;
        }

        if (hit.target == SceneHitResult::Target::Drive)
        {
            return hit.driveIndex;
        }

        if (hit.target == SceneHitResult::Target::Recorder)
        {
            return m_tapeDeck->IsTapeRecorderShown() ? kStorageMenuRecorder : -1;
        }

        return -1;
    }

    for (const DriveWidget & drive : m_disks->GetDriveChrome())
    {
        if (drive.IsVisible() && drive.HitTest (x, y) != DriveWidgetRegion::None)
        {
            return drive.GetDrive();
        }
    }

    if (m_tapeDeck->IsTapeRecorderShown() && m_tapeDeck->GetWidget().HitTest (x, y) != TapeDeckRegion::None)
    {
        return kStorageMenuRecorder;
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandleHostMetaShortcut
//
//  Consume host-meta keys that never reach the emulated //e keyboard: menu
//  mnemonic navigation and F10 menu focus. Returns true when the key was
//  claimed. Every shortcut the menus show is dispatched from the accelerator
//  table instead, before this runs, and no character arrives for it; an
//  unmatched Alt+key deliberately falls through, since Alt is the //e's
//  Open / Closed Apple and belongs to the guest.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::HandleHostMetaShortcut (WPARAM vk, bool ctrlHeld, bool altHeld)
{
    bool  claimed = true;



    // The mnemonic arm both TESTS and ACTS -- HandleAltKey opens the menu --
    // so it has to lead the ladder rather than fold into a predicate.
    if (altHeld && vk >= 0x20 && vk <= 0x7E && m_chrome->GetMainMenu().HandleAltKey ((wchar_t) vk))
    {
        // Claimed by the menu bar.
    }
    else if (vk == VK_F10 && !ctrlHeld && !altHeld)
    {
        // F10 enters the chrome keyboard-focus ring at the first menu title
        // (dropdown closed). Exiting the ring is handled inside
        // HandleChromeFocusKey, which intercepts F10 once the ring is active.
        SetChromeFocusIndex (s_kChromeFocusMenuFirst);
    }
    else
    {
        claimed = false;
    }

    return claimed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetKeyRoutingState
//
//  The chrome state a keydown's owner is decided over, gathered in one place
//  so the classifier stays a function of plain values rather than reaching
//  back into the shell.
//
////////////////////////////////////////////////////////////////////////////////

ShellKeyRouting::State EmulatorShell::GetKeyRoutingState() const
{
    ShellKeyRouting::State  state;



    state.pointerMode         = m_input->GetPointerMode();
    state.isContextMenuOpen   = m_host != nullptr && m_host->GetContextMenu().IsVisible();
    state.toolbarOwnsKeyboard = m_chrome->GetToolbar().OwnsKeyboard() || m_chrome->GetStatus().GetBar().OwnsKeyboard();
    state.isChromeFocused     = m_chromeFocusIndex != s_kChromeFocusNone;
    state.isMenuOpen          = m_chrome->GetMainMenu().IsOpen();

    return state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchShellKey
//
//  Hands a claimed keydown to whichever part of the chrome owns it. Each arm
//  is the action alone: the test that selected it has already run, and the
//  character has already been claimed by the caller, so nothing here can
//  deliver a key twice by forgetting either.
//
//  Guest is not an arm. Reaching here with it is the caller calling wrongly.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DispatchShellKey (
    ShellKeyOwner  owner,
    WPARAM         vk)
{
    switch (owner)
    {
    case ShellKeyOwner::PaddleExit:
        // The pointer is captured and hidden, so Esc is the only way out and
        // has to work whatever else is up.
        m_input->SetPointerMapping (InputMappingMode::Off);
        break;

    case ShellKeyOwner::ContextMenu:
        (void) m_host->GetContextMenu().OnKey (vk);
        break;

    case ShellKeyOwner::Toolbar:
        // An open picker is modal in practice: it owns arrows, Enter and
        // Escape, so browsing the rows previews rather than typing into
        // the //e. A flyout opened by keyboard owns them the same way.
        if (m_chrome->GetStatus().GetBar().OwnsKeyboard())
        {
            (void) m_chrome->GetStatus().GetBar().HandleKey (vk);
        }
        else
        {
            (void) m_chrome->GetToolbar().HandleKey (vk);
        }

        break;

    case ShellKeyOwner::Chrome:
        // While a menu title / button / drive has keyboard focus, or a menu
        // is open from any source, the ring owns every keydown.
        (void) HandleChromeFocusKey (vk);
        break;

    case ShellKeyOwner::Guest:
        ASSERT (false);
        break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnKeyDown
//
//  Skims off every keystroke the SHELL owns, then hands the rest to the guest.
//
//  The pre-checks run in a fixed order, each an escape hatch that must not be
//  reachable from the guest's side:
//
//    Esc in paddle mode  releases the pointer capture and returns the mapping
//                        to Off. This is first because a captured pointer has
//                        hidden the cursor, and Esc is the only way out
//    chrome focus ring   while a menu title / button / drive holds keyboard
//                        focus (or any dropdown is open), the ring owns every
//                        keydown, so typed letters cannot leak into the //e
//                        while the user is arrowing through a menu
//    meta shortcuts      host-level chords
//
//  Whatever survives is by definition the guest's, and is delivered through
//  the VIEWPORT rather than straight to the machine's keyboard. That
//  indirection is
//  the point: the viewport is configured with SetConsumesInput and
//  SetWantsAllKeys, so it forwards everything -- Esc, Tab, arrows included --
//  back to OnViewportKey, and guest input stays on the single Dxui input path
//  (FR-034) instead of the shell reaching around the framework.
//
//  Always reports Handled, including on the bail paths: once a keystroke has
//  been classified as shell-owned it must not also reach default processing.
//  Alt+F4 is the one exception, left unclaimed so Windows closes the window.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnKeyDown (WPARAM vk, LPARAM lParam)
{
    // The keyboard device is read here on the UI thread; a machine switch
    // on the CPU thread holds the lifetime lock exclusively while it
    // replaces the devices, and a key that lands in that window is dropped.
    std::shared_lock<std::shared_mutex>  lifetime (m_machine.GetLifetimeLock(), std::try_to_lock);
    HRESULT          hr        = S_OK;
    bool             consumed  = false;
    bool             ctrlHeld  = false;
    bool             altHeld   = false;
    bool             isRepeat  = (lParam & s_kPreviousKeyDownLParamBit) != 0;
    ShellKeyOwner    owner     = ShellKeyOwner::Guest;
    AppleKeyboard *  keyboard  = lifetime.owns_lock() ? m_machine.GetRefs().keyboard : nullptr;



    // Any key down ends or starts an Alt tap; see OnKeyUp.
    (void) m_chrome->GetMainMenu().TrackAltTap (DxuiKeyEventKind::Down, vk);

    // Alt+F4 belongs to Windows, not to the guest or the chrome. Leaving it
    // unclaimed lets DefWindowProc turn it into SC_CLOSE; claiming it, as
    // every other keydown is, left the main window unable to close that way.
    if (vk == VK_F4 && (lParam & s_kAltContextLParamBit) != 0)
    {
        return DxuiMessageResult::NotHandled;
    }

    if (!lifetime.owns_lock())
    {
        return DxuiMessageResult::Handled;
    }

    // The swallow is a ONE-SHOT owned by this keydown, and clearing it here
    // is what keeps it one. Windows does not always follow a keydown with the
    // WM_CHAR its setters assume: an Alt-held key arrives as WM_SYSKEYDOWN
    // (routed here just like WM_KEYDOWN) and yields WM_SYSCHAR, which reaches
    // no handler at all. A flag left armed by one of those would eat the next
    // ordinary character the user typed. Windows queues a keydown's character
    // before the next keydown, so a swallow that is still wanted is always
    // consumed before this runs again.
    m_swallowMetaChar = false;

    // A Caps Lock press here hands the emulated key over to the host's, the
    // first time, whatever else holds the keyboard. The host has already
    // toggled by the time its key-down is read, so GetKeyState reports the
    // state the press left. A held key repeats without toggling, so only a
    // fresh press counts. Caps Lock is not part of the //e keyboard matrix, so
    // the guest never sees the press.
    if (vk == VK_CAPITAL)
    {
        if (!isRepeat && m_input->GetCapsLock().OnCapsLockPressed ((DxuiInputState::GetKeyState (VK_CAPITAL) & 1) != 0))
        {
            m_chrome->ShowNotice (CapsLockTracker::kpszNowFollowingHostNotice);
        }

        BAIL_OUT_IF (true, S_OK);
    }

    // 0. Esc exits paddle mode: releases the mouse capture (cursor
    //    reappears) and returns the input mapping to Off, matching the
    //    "Esc to exit" hint on the widget.
    // Who owns this keydown is decided ONCE, here, and carried forward. The
    // character Windows manufactures from it cannot be classified on its own
    // -- it carries a character, not a key -- and re-asking this question when
    // it arrives gives the wrong answer whenever the key CHANGED the state,
    // which Escape over an open picker does by closing the picker.
    DropHiddenInfobarFocus();

    owner = m_keyOwnerFn (GetKeyRoutingState(), vk);

    if (owner != ShellKeyOwner::Guest)
    {
        // The single site that arms the swallow. It follows from the key not
        // being the guest's rather than from each arm remembering, so a claim
        // added later cannot deliver its character by forgetting.
        m_swallowMetaChar = ShellKeyRouting::DoesOwnerSwallowChar (owner);

        DispatchShellKey (owner, vk);
        BAIL_OUT_IF (true, S_OK);
    }

    CBR (keyboard != nullptr);

    ctrlHeld = DxuiInputState::IsKeyDown (VK_CONTROL);
    altHeld  = DxuiInputState::IsKeyDown (VK_MENU);

    consumed = HandleHostMetaShortcut (vk, ctrlHeld, altHeld);
    BAIL_OUT_IF (consumed, S_OK);

    // A joystick button key does not type. With Ctrl it is a control
    // character, which the guest gets.
    if (!ctrlHeld && m_input->IsJoystickButtonKey (vk))
    {
        m_swallowMetaChar = true;
    }

    // The chrome / settings / meta pre-checks above already skimmed off
    // every keystroke that belongs to the shell. Everything left is the
    // guest's: build a Down event and hand it to the viewport, which (with
    // SetConsumesInput + SetWantsAllKeys) forwards it to OnViewportKey for
    // the //e keyboard + game port. Routing through the viewport keeps a
    // single Dxui input path (FR-034) rather than the shell reaching into
    // the machine's keyboard directly.
    if (m_viewport != nullptr)
    {
        DxuiKeyEvent  ev;

        ev.kind   = DxuiKeyEventKind::Down;
        ev.vk     = vk;
        ev.repeat = isRepeat;
        ev.ctrl   = ctrlHeld;
        ev.alt    = altHeld;
        ev.shift  = DxuiInputState::IsKeyDown (VK_SHIFT);

        (void) m_viewport->OnKey (ev);
    }

Error:
    return DxuiMessageResult::Handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnKeyUp
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnKeyUp (WPARAM vk, LPARAM lParam)
{
    UNREFERENCED_PARAMETER (lParam);

    // A tap of Alt on its own toggles the menu's access-key underlines, and a
    // stopped machine draws no frame to show them, so the window repaints.
    // The release still reaches the guest below, since Alt is also Open Apple.
    if (m_chrome->GetMainMenu().TrackAltTap (DxuiKeyEventKind::Up, vk))
    {
        InvalidateRect (m_hwnd, nullptr, FALSE);
    }

    // Caps Lock is not part of the //e keyboard matrix, and OnKeyDown kept
    // its press from the guest. Its release must not reach the guest either,
    // or it would end the auto-repeat of a letter still held down.
    if (vk == VK_CAPITAL)
    {
        return DxuiMessageResult::Handled;
    }

    // Key-up is deliberately unconditional (no chrome / settings gate): a
    // release must always reach the //e so a modifier or repeat can never
    // stick when focus moved to the chrome mid-press. The viewport forwards
    // it to OnViewportKey, which performs the release.
    if (m_viewport != nullptr)
    {
        DxuiKeyEvent  ev;

        ev.kind = DxuiKeyEventKind::Up;
        ev.vk   = vk;

        (void) m_viewport->OnKey (ev);
    }

    return DxuiMessageResult::Handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnChar
//
//  Decides whether a synthesized WM_CHAR belongs to the guest, and drops it
//  otherwise. This handler is almost entirely suppression: Windows manufactures
//  a WM_CHAR from a WM_KEYDOWN whether or not anything consumed the keydown,
//  so a key the shell claimed arrives a second time as a character.
//
//  It does NOT decide who owns the keystroke. OnKeyDown did that once, through
//  ShellKeyRouting, and armed m_swallowMetaChar; this reads that answer. The two
//  used to ask separately and drifted, which is how Esc leaving paddle mode
//  ended up claimed as a key and delivered as a character.
//
//  Three things are swallowed:
//
//    a claimed key   whatever OnKeyDown took for the chrome -- an open picker,
//                    an open menu, the focus ring, Esc leaving paddle mode, a
//                    host-meta shortcut -- would otherwise ALSO drop into the
//                    //e latch as its character
//    button keys     a joystick button's key in joystick mode was already
//                    handled as a key transition, so OnKeyDown arms the
//                    swallow for its character too
//    OS auto-repeat  the host repeat rate would flood $C000 and confuse games
//                    that poll it; the emulated //e generates its own repeat
//                    in real time (AppleKeyboard::TickAutoRepeat) from the
//                    single latch
//
//  What survives goes through the viewport, not straight to the keyboard, so
//  characters travel the same Dxui path as the key transitions (FR-034).
//
//  Handled is returned either way. A character the shell deliberately
//  suppressed must not reach DefWindowProc any more than one the guest took.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnChar (WPARAM ch, LPARAM lParam)
{
    std::shared_lock<std::shared_mutex>  lifetime (m_machine.GetLifetimeLock(), std::try_to_lock);
    bool                                 isRepeat = (lParam & s_kPreviousKeyDownLParamBit) != 0;



    // A machine switch holds the lock exclusively while it replaces the
    // devices; a character that lands in that window is dropped.
    if (!lifetime.owns_lock())
    {
        return DxuiMessageResult::Handled;
    }

    // A host-meta shortcut (Ctrl+V paste), or a special key already
    // delivered by name (TAB, Escape), claimed the keydown, but Windows
    // synthesized its control character anyway; swallow exactly that one
    // char so it never reaches the guest a second time.
    if (m_swallowMetaChar)
    {
        m_swallowMetaChar = false;
        return DxuiMessageResult::Handled;
    }



    // Nothing here re-asks who owns the keyboard. OnKeyDown decided that for
    // this press and armed m_swallowMetaChar above, which the bail at the top
    // has already consumed. Re-asking would be wrong as well as duplicated:
    // the claimed key often CHANGES the state it would be re-tested against,
    // so Escape over an open picker closes the picker and the recomputed
    // answer says nobody owns the keyboard.

    // What survives all of the above is the guest's. `isRepeat` drops Windows
    // OS auto-repeat: the host repeat rate would flood $C000 and confuse
    // real-time games that poll it. A fresh press is latched once and
    // registered for the emulator's own authentic //e auto-repeat cadence
    // (driven in real time by AppleKeyboard::TickAutoRepeat, so the emulation
    // speed does not move it).
    bool  isGuestChar = m_machine.GetRefs().keyboard != nullptr &&
                        !isRepeat;



    // Route through the viewport so the //e keyboard latch is fed on the same
    // Dxui path as the key transitions (FR-034).
    if (isGuestChar && m_viewport != nullptr)
    {
        DxuiKeyEvent  ev;

        ev.kind = DxuiKeyEventKind::Char;
        ev.vk   = ch;

        (void) m_viewport->OnKey (ev);
    }

    // Consumed either way: a character the shell suppressed must not fall
    // through to DefWindowProc any more than one the guest took.
    return DxuiMessageResult::Handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnViewportKey
//
//  The viewport's keys, once the chrome has passed on them, are the guest's.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::OnViewportKey (const DxuiKeyEvent & ev)
{
    return m_input->HandleViewportKey (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnViewportMouse
//
//  The viewport's mouse, likewise.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::OnViewportMouse (const DxuiMouseEvent & ev)
{
    return m_input->HandleViewportMouse (ev);
}
