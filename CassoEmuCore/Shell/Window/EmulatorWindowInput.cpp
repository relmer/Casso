#include "Pch.h"

#include "Shell/EmulatorShell.h"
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
        m_chrome->m_mainMenu.SetFocusedMenu ((MainMenuId) index);
    }
    else
    {
        m_chrome->m_mainMenu.ClearFocus();
    }

    m_chrome->m_toolbar.SetFocusIndex         (order.GetToolbarEntry (index));
    m_chrome->m_status.GetBar().SetFocusIndex (order.GetStatusEntry (index));

    m_disks->GetDriveChrome()[0].SetFocused (drive == 0);
    m_disks->GetDriveChrome()[1].SetFocused (drive == 1);
    m_tapeDeck->GetWidget().SetFocused      (order.IsTape (index));
    m_scene->SyncFocusOutline();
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

    return ChromeFocusOrder (m_chrome->m_toolbar.GetEntryCount(), m_chrome->m_status.GetBar().GetEntryCount(), driveBarCounts,
                             m_scene->GetExtraFocusOrder());
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::GetNextChromeFocusStop
//
//  The stop after `index`, wrapping at either end. A stop with nothing on
//  screen is skipped: a bar entry that is in its See more menu, a drive the
//  machine doesn't have, a drive that isn't drawn on the desk, a drive in a
//  closed fan on the drive bar, and a recorder that isn't connected. A Disk II
//  on the drive bar has its stop there.
//
////////////////////////////////////////////////////////////////////////////////

int EmulatorShell::GetNextChromeFocusStop (int index, bool isForward) const
{
    ChromeFocusOrder     order      = GetChromeFocusOrder();
    int                  driveCount = m_scene->CountDiskIiDrives();
    bool                 hasTape    = m_tapeDeck->IsTapeRecorderShown();
    const DxuiToolbar  & status     = m_chrome->m_status.GetBar();
    const DriveBarFan  & fan        = m_chrome->GetDriveBarFan().GetFan();
    std::vector<bool>    canFocus ((size_t) order.GetCount(), true);



    for (int stop = 0; stop < order.GetCount(); stop++)
    {
        int                toolbarEntry = order.GetToolbarEntry (stop);
        int                statusEntry  = order.GetStatusEntry  (stop);
        int                drive        = order.GetDrive        (stop);
        int                extra        = order.GetExtra        (stop);
        DriveBarFan::Stop  onBar        = order.GetDriveBarStop (stop);

        if ((toolbarEntry >= 0 && !m_chrome->m_toolbar.IsEntryShown (toolbarEntry))              ||
            (statusEntry  >= 0 && !status.IsEntryShown (statusEntry))                            ||
            (drive        >= 0 && (drive >= driveCount || m_chrome->IsDiskIiOnDriveBar (drive))) ||
            (extra        >= 0 && !m_scene->CanFocusExtra (extra))                               ||
            (onBar.IsValid()   && !fan.IsStopShown (onBar))                                      ||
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
//  strip they slide up on. A hard disk on the desk doesn't slide.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::IsDriveRowFocused() const
{
    ChromeFocusOrder  order = GetChromeFocusOrder();



    return order.GetDrive (m_chromeFocusIndex) >= 0 || order.IsTape (m_chromeFocusIndex) ||
           order.GetDriveBarStop (m_chromeFocusIndex).IsValid() || m_scene->IsExtraOnSlide (order.GetExtra (m_chromeFocusIndex));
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
    bool               shift       = (GetKeyState (VK_SHIFT) & 0x8000) != 0;
    int                index       = m_chromeFocusIndex;
    bool               exitVk      = (vk == VK_ESCAPE || vk == VK_F10);
    bool               menuIsOpen  = m_chrome->m_mainMenu.IsOpen();
    bool               onMenuTitle = order.GetMenu (index) >= 0;
    bool               onToolbar   = order.GetToolbarEntry (index) >= 0;
    bool               onStatus    = order.GetStatusEntry  (index) >= 0;
    DriveBarFan::Stop  onBar       = order.GetDriveBarStop (index);
    int                fanClass    = m_chrome->GetDriveBarFan().GetFan().GetKeyboardClass();



    // A toolbar picker or a keyboard-opened flyout owns navigation; Escape
    // closes it and leaves the entry focused.
    if (m_chrome->m_toolbar.OwnsKeyboard())
    {
        (void) m_chrome->m_toolbar.HandleKey (vk);
    }
    else if (m_chrome->m_status.GetBar().OwnsKeyboard())
    {
        (void) m_chrome->m_status.GetBar().HandleKey (vk);
    }

    // An open dropdown owns navigation; delegate and reconcile the ring.
    else if (menuIsOpen)
    {
        bool  ringOwned = (m_chromeFocusIndex != s_kChromeFocusNone);
        int   openIdx   = (int) m_chrome->m_mainMenu.GetOpenMenu();

        m_chrome->m_mainMenu.HandleKey (vk);

        if (m_chrome->m_mainMenu.IsOpen())
        {
            // Still open: a ring-owned menu tracks the (possibly switched)
            // title. A menu opened outside the ring (Alt mnemonic / mouse)
            // stays un-owned so closing it returns to the guest rather than
            // stranding focus on a title the user never Tab'd to.
            if (ringOwned)
            {
                SetChromeFocusIndex ((int) m_chrome->m_mainMenu.GetOpenMenu());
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
        SetChromeFocusIndex (GetNextChromeFocusStop (index, !shift));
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
        m_chrome->m_mainMenu.Open ((MainMenuId) index, true);
    }

    // A toolbar entry is focused: Enter, Space or Down activates it, which
    // for a picker opens its list and for the volume entry opens its flyout
    // with the slider taking the keys that follow.
    else if (onToolbar && (vk == VK_DOWN || vk == VK_RETURN || vk == VK_SPACE))
    {
        m_chrome->m_toolbar.ActivateFocused();
    }

    // The status bar's menus open upward, so Up opens one there.
    else if (onStatus && (vk == VK_UP || vk == VK_RETURN || vk == VK_SPACE))
    {
        m_chrome->m_status.GetBar().ActivateFocused();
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
        SetChromeFocusIndex (GetNextChromeFocusStop (index, false));
    }
    else if (vk == VK_RIGHT)
    {
        SetChromeFocusIndex (GetNextChromeFocusStop (index, true));
    }
    else if (vk == VK_RETURN || vk == VK_SPACE)
    {
        if (order.GetDrive (index) >= 0)
        {
            m_disks->BrowseForDisk (m_disks->GetDriveChrome()[(size_t) order.GetDrive (index)].GetDrive());
        }
        else if (order.GetExtra (index) >= 0)
        {
            m_scene->BrowseExtraDrive (order.GetExtra (index));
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
    bool               onFlyout     = false;
    POINT              onCompass    = {};
    DriveWidget *      wpDrive      = nullptr;
    DriveWidget *      infoDrive    = nullptr;
    int64_t            nowMs        = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                                          std::chrono::steady_clock::now().time_since_epoch()).count();



    // The update indicator sits in the caption, above every band, so a move
    // over it is its own and nothing below sees it.
    if (!m_paddleCaptured && m_updater->OfferMouseToUpdateIndicator (DxuiMouseEventKind::Move, x, y))
    {
        return DxuiMessageResult::Handled;
    }

    // The compass sees every move: armed, it owns the gesture; idle, the
    // call is what keeps its hover highlight honest. Ahead of the drags
    // below because a press the compass took must never feed the orbit's
    // own anchor math as well.
    onFlyout  = !m_scene->m_sceneCompass.IsArmed() && m_chrome->m_status.GetBar().IsPointOnFlyout (x, y);
    onCompass = onFlyout ? POINT { LONG_MIN / 2, LONG_MIN / 2 } : pointer;

    if (!m_paddleCaptured && m_scene->m_sceneCompass.OnPointerMove (onCompass.x, onCompass.y))
    {
        return DxuiMessageResult::Handled;
    }

    // A pan in flight owns the move outright. Measured from the ANCHOR the
    // press recorded rather than accumulated frame to frame, so the scene
    // tracks the cursor exactly however far or slowly it travels and a long
    // drag cannot creep away from it.
    //
    // The paddle check below cannot be reached while this claims the move, so
    // the capture is tested HERE too. A pan cannot start under paddle capture
    // today -- the press handler bails before arming one -- but that is one
    // early-out in another function away from being untrue, and the failure
    // it would cause is a game whose paddles stop responding.
    // An orbit in flight owns the move the same way a pan does, whichever
    // button is driving it.
    if (m_scene->m_sceneOrbiting && !m_paddleCaptured &&
        ((m_scene->m_sceneOrbitLeftBtn && leftDown) ||
         (!m_scene->m_sceneOrbitLeftBtn && (wParam & MK_RBUTTON) != 0)))
    {
        // Under the slop this is still a click in the making, so the scene
        // must not stir: a picture that shifts a pixel under a press and
        // shifts back is worse than one that does not move at all. The
        // right-button orbit has no click to protect and turns at once.
        if (!m_scene->m_sceneOrbitMoved &&
            m_scene->m_sceneOrbitLeftBtn &&
            std::abs (x - m_scene->m_sceneOrbitStartPx.x) <= ShellDeskScene::s_kSceneOrbitSlopPx &&
            std::abs (y - m_scene->m_sceneOrbitStartPx.y) <= ShellDeskScene::s_kSceneOrbitSlopPx)
        {
            return DxuiMessageResult::Handled;
        }

        m_scene->m_sceneOrbitMoved = true;

        m_scene->UpdateSceneOrbit (x, y);
        return DxuiMessageResult::Handled;
    }

    // The recorder's volume wheel, held, follows the pointer across.
    if (m_scene->m_volumeDragging && leftDown && !m_paddleCaptured)
    {
        m_scene->DragVolumeWheel (x, nowMs);

        return DxuiMessageResult::Handled;
    }

    // THE TILT FOLLOWS THE POINTER, not the mark. Dragging up tips the face
    // up and dragging down tips it down, whichever mark the gesture started
    // on -- the marks say which way the control goes, they are not two
    // separate handles that move in opposite senses. Screen y grows downward,
    // so the travel is negated to get "up is up".
    if (m_scene->m_bezelTilting && leftDown && !m_paddleCaptured)
    {
        m_scene->m_deskScene.SetBezelTilt (m_scene->m_bezelTiltStartRad
                                           + ((float) (m_scene->m_bezelTiltStartPx.y - y)) * ShellDeskScene::kBezelTiltRadPerPx);
        m_scene->InvalidateSceneComposition();

        return DxuiMessageResult::Handled;
    }

    if (m_scene->m_scenePanning && leftDown && !m_paddleCaptured)
    {
        RECT   box    = m_scene->m_deskScene.Composition().viewportPx;
        float  width  = (float) (box.right - box.left);
        float  height = (float) (box.bottom - box.top);

        if (width > 0.0f && height > 0.0f)
        {
            // A pixel of cursor travel is two NDC units across the whole
            // viewport, and NDC y runs opposite client y.
            m_scene->m_sceneView.panX = m_scene->m_scenePanStartX
                                      + ((float) (x - m_scene->m_scenePanStartPx.x) / width)  * 2.0f;
            m_scene->m_sceneView.panY = m_scene->m_scenePanStartY
                                      - ((float) (y - m_scene->m_scenePanStartPx.y) / height) * 2.0f;

            m_scene->ClampSceneView();
            m_scene->InvalidateSceneComposition();
        }

        return DxuiMessageResult::Handled;
    }

    // Paddle mode owns the pointer while captured: relative motion drives
    // the held paddle axes and the cursor is snapped back to center, so the
    // chrome never sees the move.
    if (m_paddleCaptured)
    {
        UpdatePaddleFromMouse (x, y);
        result = DxuiMessageResult::Handled;
    }

    BAIL_OUT_IF (m_paddleCaptured, S_OK);

    // //c Mouse mode (non-capturing): a move over the emulator viewport
    // drives the guest mouse via absolute mapping. Deliberately falls
    // through to normal routing — the viewport has no chrome, and moves
    // outside it (menu bar, drive band) behave exactly as before.
    if (IsGuestMouseActive())
    {
        UpdateGuestMouseFromHost (x, y);
    }

    // The desk's names scroll under the pointer too; a change re-hangs them so
    // the one that was scrolling comes back to its start.
    if (m_scene->UpdateSceneLabelHover (x, y, nowMs))
    {
        m_scene->SyncSceneDriveLabels();
        m_renderer->m_d3dRenderer.MarkRedrawNeeded();
    }

    // The desk recorder's key under the pointer shows its name over it, and
    // its volume wheel, held or under the pointer, how loud it is set -- in
    // the same label, which changes in place rather than reopening.
    {
        int    key   = -1;
        POINT  pt    = { x, y };
        RECT   wheel = m_scene->GetVolumeWheelRect();

        if (DeskSceneActive() && (m_scene->m_volumeDragging || PtInRect (&wheel, pt)))
        {
            key = ShellDeskScene::s_kVolumeWheelLabelKey;
        }
        else if (DeskSceneActive())
        {
            SceneHitResult  hit = m_scene->RecorderHit (x, y);

            key = (hit.target == SceneHitResult::Target::Recorder) ? hit.recorderKey : -1;
        }

        if (key != m_scene->m_recorderHoverKey)
        {
            m_scene->m_recorderHoverKey = key;
            m_renderer->m_d3dRenderer.MarkRedrawNeeded();
        }
    }

    // The drive bar's fan opens over a class's widget and closes when the
    // pointer moves off it and its panel.
    if (m_chrome->UpdateDriveBarHover (pointer))
    {
        MoveFocusOffClosedFan();
        m_renderer->m_d3dRenderer.MarkRedrawNeeded();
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
            m_renderer->m_d3dRenderer.MarkRedrawNeeded();
        }

        if (inside && drive.IsWriteProtected())
        {
            wpDrive = &drive;
        }

        if (onIcon)
        {
            infoDrive = &drive;
        }
    }

    if (m_tapeDeck->GetWidget().UpdateHover (x, y))
    {
        m_renderer->m_d3dRenderer.MarkRedrawNeeded();
    }

    shellHandled = m_uiShell.OnMouseMove (x, y, leftDown);

    if (shellHandled)
    {
        result = DxuiMessageResult::Handled;
    }

    BAIL_OUT_IF (shellHandled, S_OK);


    // Command toolbar hover / slider drag (DCR-2). In icon-only mode the
    // hovered button's label surfaces as a tooltip (no labels on the strip).
    if (m_chrome->m_toolbar.OnToolbarMouseMove (x, y))
    {
        m_renderer->m_d3dRenderer.MarkRedrawNeeded();
    }

    {
        RECT             anchor = {};
        const wchar_t *  tip    = m_chrome->m_toolbar.GetTooltipAt (x, y, anchor);

        //  No tip while an item's menu or flyout is open.
        if (m_chrome->m_toolbar.IsPopupOpen())
        {
            m_chrome->m_toolbarTooltip.HideImmediate();
        }
        else if (tip != nullptr)
        {
            m_chrome->m_toolbarTooltip.RequestShow (anchor, tip, nowMs);
        }
        else
        {
            m_chrome->m_toolbarTooltip.RequestHide (nowMs);
        }
    }

    // The status bar, the same way.
    if (m_chrome->m_status.GetBar().OnToolbarMouseMove (x, y))
    {
        m_renderer->m_d3dRenderer.MarkRedrawNeeded();
    }

    {
        RECT             anchor = {};
        const wchar_t *  tip    = m_chrome->m_status.GetBar().GetTooltipAt (x, y, anchor);

        if (m_chrome->m_status.GetBar().IsPopupOpen())
        {
            m_chrome->m_statusTooltip.HideImmediate();
        }
        else if (tip != nullptr)
        {
            m_chrome->m_statusTooltip.RequestShow (anchor, tip, nowMs);
        }
        else
        {
            m_chrome->m_statusTooltip.RequestHide (nowMs);
        }
    }

    // //c switch strip: hover state and a per-part tooltip (reset / 80/40 /
    // keyboard). Inert on non-//c machines (hidden).
    if (IsSwitchBarShown())
    {
        const wchar_t * tip          = m_chrome->m_switchBar.GetTooltipTextAt (x, y);
        bool            hoverChanged = m_chrome->m_switchBar.SetHovered (m_chrome->m_switchBar.HitTest (x, y));
        bool            partChanged  = m_chrome->m_switchBar.SetHoverPoint (x, y);

        // The strip is painted only when a frame is presented, and a static
        // screen presents none; a highlight that moved asks for one.
        if (hoverChanged || partChanged)
        {
            m_renderer->m_d3dRenderer.MarkRedrawNeeded();
        }

        if (tip != nullptr)
        {
            m_chrome->m_switchBarTooltip.RequestShow (m_chrome->m_switchBar.GetBounds(), tip, nowMs);
        }
        else
        {
            m_chrome->m_switchBarTooltip.RequestHide (nowMs);
        }
    }

    // Drive hover tooltip, suppressed while the joystick button owns the
    // hover (mutually exclusive bands, but be explicit). Windowed, the 3D
    // scene's name strips already show every basename and padlock, so the
    // only tooltip left is the padlock's WHY -- the write-protect
    // composition, anchored to the label. A tooltip on the case
    // itself would repeat the label. The overlay strip's drives have the same
    // labels, so no tooltip appears on their cases either. The 2D path has a
    // dwell tooltip for protected drives only (the basename is on the
    // widget's marquee label there).
    {
        std::wstring  tip;
        RECT          anchor = {};

        // The info icon answers first wherever it is drawn. Its target sits
        // inside the label and the widget, which explain other things, and
        // the pointer resting on the icon is asking about the icon.
        if (!DeskSceneActive() && infoDrive != nullptr)
        {
            anchor = infoDrive->GetInfoIconRect();
            tip    = m_disks->ComposeDriveInfoTooltip (infoDrive->GetDrive());
        }

        if (tip.empty() && DeskSceneActive())
        {
            for (int i = 0; i < (int) m_scene->m_sceneInfoIconRect.size(); i++)
            {
                if (m_disks->GetDriveWidgetState()[i].wozConflict && PtInRect (&m_scene->m_sceneInfoIconRect[i], pointer))
                {
                    anchor = m_scene->m_sceneInfoIconRect[i];
                    tip    = m_disks->ComposeDriveInfoTooltip (i);
                    break;
                }
            }
        }

        if (tip.empty() && DeskSceneActive())
        {
            // The name strip answers for the padlock in BOTH presentations:
            // the strip carries names and locks in fullscreen now, so the
            // lock explains itself there the same way it does on the desk.
            for (int i = 0; i < (int) m_scene->m_sceneDriveLabelRect.size(); i++)
            {
                POINT  lp = { x, y };

                if (m_scene->m_sceneDriveLabelRect[i].right > m_scene->m_sceneDriveLabelRect[i].left &&
                    PtInRect (&m_scene->m_sceneDriveLabelRect[i], lp) &&
                    m_disks->GetDriveWidgetState()[i].writeProtect.Any())
                {
                    anchor = m_scene->m_sceneDriveLabelRect[i];
                    tip    = ComposeWriteProtectTooltip (
                                 i + 1,
                                 std::filesystem::path (m_machine.GetDiskStore().GetSourcePath (6, i))
                                     .filename().wstring(),
                                 m_disks->GetDriveWidgetState()[i].writeProtect);
                    break;
                }
            }
        }

        // A Disk II in a stack has no name strip, so the drive under the
        // pointer has its image's name on its front.
        {
            const DeskSceneComposition  & comp       = m_scene->m_deskScene.Composition();
            int                           hoverExtra = -1;
            int                           hoverDisk  = -1;
            bool                          isOnDesk   = DeskSceneActive() && !AreDrivesOnStrip();
            float                         extraT     = 0.0f;



            if (isOnDesk)
            {
                hoverExtra = m_scene->GetExtraAt (pointer.x, pointer.y, extraT);
            }

            // The ray test, not the projected bounds: a //c's bounds rectangle
            // covers the drives stacked on it, so the gaps between them showed
            // the //c's disk name.
            if (isOnDesk && hoverExtra < 0 && m_scene->AreDiskIiStacked())
            {
                SceneHitResult  hit = m_scene->DeskSceneHit (pointer.x, pointer.y);

                if (hit.target == SceneHitResult::Target::Drive && hit.driveIndex >= 0 && hit.driveIndex < comp.driveCount && hit.driveIndex < 2)
                {
                    hoverDisk = hit.driveIndex;
                }
            }

            if (m_scene->SetHoverDrive (hoverExtra, hoverDisk))
            {
                m_renderer->m_d3dRenderer.MarkRedrawNeeded();
            }
        }

        if (tip.empty() && !DeskSceneActive() && wpDrive != nullptr)
        {
            std::wstring  imageName = std::filesystem::path (
                m_machine.GetDiskStore().GetSourcePath (6, wpDrive->GetDrive())).filename().wstring();

            anchor = wpDrive->GetOuterRect();
            tip    = ComposeWriteProtectTooltip (wpDrive->GetDrive() + 1, imageName, wpDrive->WriteProtect());
        }

        if (!tip.empty())
        {
            m_chrome->m_driveTooltip.RequestShow (anchor, tip, nowMs);
        }
        else
        {
            m_chrome->m_driveTooltip.RequestHide (nowMs);
        }
    }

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
        m_renderer->m_d3dRenderer.MarkRedrawNeeded();
    }

    // Off every control, so the recorder's magnified controls ease back down
    // and the desk's scrolling name returns to its start.
    m_tapeDeck->GetWidget().UpdateHover (INT_MIN / 2, INT_MIN / 2);
    m_scene->m_recorderHoverKey = -1;
    m_scene->SetHoverDrive (-1, -1);

    if (m_scene->UpdateSceneLabelHover (INT_MIN / 2, INT_MIN / 2, nowMs))
    {
        m_scene->SyncSceneDriveLabels();
    }

    m_renderer->m_d3dRenderer.MarkRedrawNeeded();

    m_chrome->m_toolbar.OnToolbarMouseLeave();
    m_chrome->m_toolbarTooltip.RequestHide (nowMs);
    m_chrome->m_status.GetBar().OnToolbarMouseLeave();
    m_chrome->m_statusTooltip.RequestHide (nowMs);
    m_chrome->m_driveTooltip.RequestHide (nowMs);

    {
        bool  hoverChanged = m_chrome->m_switchBar.SetHovered (false);
        bool  pressChanged = m_chrome->m_switchBar.SetPressedPart (Apple2cSwitchBar::Part::None);

        if (hoverChanged || pressChanged)
        {
            m_renderer->m_d3dRenderer.MarkRedrawNeeded();
        }
    }

    m_chrome->m_switchBarTooltip.RequestHide (nowMs);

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
//  IsGuestMouseActive
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::IsGuestMouseActive() const
{
    // The fullscreen drive strip's hotkey summon "releases" the guest mouse
    // for the interaction; the FSM restores it when the strip hides.
    return m_pointerMode == InputMappingMode::Mouse && m_machine.GetMouse() != nullptr
        && m_mouseConnected && !m_scene->m_stripSuppressGuestMouse;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsGuestMouseLive
//
//  "Mouse-aware software is actually running", so Mouse mode stays invisible
//  at a BASIC prompt: hardware truth (the IOU's own interrupt enables, which
//  only the $C079 / $C05x programming sequence can set) rather than anything
//  garbage RAM could fake.
//
//  EITHER enable counts. The gate first read X/Y alone, on the assumption
//  that SETMOUSE programs ENBXY for every active mode -- it does not.
//  MousePaint's main app asks for mode $09 (mouse on + VBL interrupt, no
//  movement interrupt), so the firmware issues DISXY / ENVBL and X/Y stays
//  masked for as long as the app runs. That read as a dead mouse: the pointer
//  froze wherever the firmware left it and clicks went nowhere, while the
//  startup screen and tutorial -- different modes -- worked.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::IsGuestMouseLive() const
{
    return IsGuestMouseActive() &&
           (m_machine.GetMouse()->AreXyInterruptsEnabled() || m_machine.GetMouse()->AreVblInterruptsEnabled());
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateGuestMouseFromHost
//
//  Absolute host->guest mapping for //c Mouse mode. The mouse firmware owns
//  position and clamping, publishing both through the slot-7 screen holes:
//
//      position   $047F/$057F (X lo/hi)   $04FF/$05FF (Y lo/hi)
//      clamp min  $047D/$057D (X)         $04FD/$05FD (Y)
//      clamp max  $067D/$077D (X)         $06FD/$07FD (Y)
//
//  The host position's fraction across the viewport maps into the live
//  clamp window, and the delta from the firmware's current position is
//  queued as movement units. Self-correcting: any units the firmware
//  clamps away are re-derived from the holes on the next move. Sanity
//  checks make this a no-op until the guest app has initialized the mouse
//  firmware (pre-INITMOUSE holes are garbage). PeekByte reads the CPU's
//  memory array directly (same cross-thread pattern as screen scraping).
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::UpdateGuestMouseFromHost (int xPx, int yPx)
{
    const RECT & vp        = m_viewportBoundsPx;
    int          vpW       = vp.right  - vp.left;
    int          vpH       = vp.bottom - vp.top;
    bool         isLive    = IsGuestMouseLive() && vpW > 1 && vpH > 1;
    uint16_t     fx        = 0;
    uint16_t     fy        = 0;
    bool         isInside  = xPx >= vp.left && xPx < vp.right &&
                             yPx >= vp.top  && yPx < vp.bottom;



    if (isLive && CrtMonitorActive())
    {
        // Curvature-correct mapping (spec 018): the pixel comes from the
        // inverse projection through the glass, so only the picture counts
        // -- pointer positions off the glass (including what used to be
        // letterbox bars) release the guest mouse.
        SceneHitResult  hit = m_scene->DeskSceneHit (xPx, yPx);

        if (hit.target == SceneHitResult::Target::Glass)
        {
            fx = static_cast<uint16_t> (MulDiv (hit.emulatedPixel.x, 65535, kFramebufferWidth - 1));
            fy = static_cast<uint16_t> (MulDiv (hit.emulatedPixel.y, 65535, kFramebufferHeight - 1));

            m_machine.GetMouse()->SetHostTargetFraction (fx, fy);
        }
        else
        {
            m_machine.GetMouse()->ClearHostTarget();
        }
    }
    else if (isLive && !isInside)
    {
        // Leaving the viewport releases the guest mouse to wherever the
        // firmware last put it (non-capturing contract).
        m_machine.GetMouse()->ClearHostTarget();
    }
    else if (isLive)
    {
        // Publish the viewport fraction only. The DEVICE projects it into the
        // firmware's live clamp window on the CPU thread (AppleMouse::Tick ->
        // RetargetFromHoles): guest memory must not be read from the UI thread
        // -- the CPU's debug array is not the live MMU-mapped RAM, and bus
        // reads here would race the CPU thread. (The original PeekByte-based
        // mapping read stale bytes and silently no-oped in production.)
        fx = static_cast<uint16_t> (MulDiv (xPx - vp.left, 65535, vpW - 1));
        fy = static_cast<uint16_t> (MulDiv (yPx - vp.top,  65535, vpH - 1));

        m_machine.GetMouse()->SetHostTargetFraction (fx, fy);
    }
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
    RECT               wheel      = m_scene->GetVolumeWheelRect();



    // Only hide the cursor once guest software has turned the mouse on
    // (IsGuestMouseLive) -- over a BASIC prompt or a non-mouse game the guest
    // draws no pointer, so hiding the host cursor would just look broken.
    // Short-circuit order matters: the cursor is only read once that holds.
    overGuest = hitTest == HTCLIENT
                && IsGuestMouseLive()
                && GetCursorPos (&pt)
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
             (m_scene->m_volumeDragging || (GetCursorPos (&pt) && ScreenToClient (m_hwnd, &pt) &&
                                            PtInRect (&wheel, pt))))
    {
        // A hand over the volume wheel, which can be taken hold of.
        SetCursor (LoadCursorW (nullptr, IDC_HAND));
        result = DxuiMessageResult::Handled;
    }
    else if (hitTest == HTCLIENT && DeskSceneActive() && !m_renderer->m_d3dRenderer.IsFullscreen()
             && m_scene->m_deskScene.MaxBezelTiltRad() > 0.0f
             && GetCursorPos (&pt) && ScreenToClient (m_hwnd, &pt))
    {
        // A HAND OVER THE TILT MARKS, because they are the one thing on the
        // monitor you can take hold of. Resolved through the same hit test
        // the press uses, so the cursor changes exactly where the drag would
        // actually start -- a hand offered anywhere else would be a promise
        // the press does not keep.
        SceneHitResult  hit = m_scene->DeskSceneHit (pt.x, pt.y);

        if (hit.target == SceneHitResult::Target::BezelTilt || m_scene->m_bezelTilting)
        {
            SetCursor (LoadCursorW (nullptr, IDC_HAND));
            result = DxuiMessageResult::Handled;
        }
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::OnMouseWheel
//
//  The wheel frames the desk scene, and WHICH WAY it frames it depends on
//  what sent it. Windows gives a touchpad and a mouse the same message, so
//  the message alone cannot say -- but the DELTA can. A wheel is detented and
//  reports whole WHEEL_DELTA notches; a precision touchpad reports the finger,
//  in fractions of one. So:
//
//    - a touchpad PINCH arrives as Ctrl+wheel, and zooms.
//    - a whole notch is a mouse wheel, and zooms -- a mouse has no pinch, and
//      taking its zoom away to gain a pan would be a poor trade.
//    - anything else is a two-finger slide, and PANS.
//
//  Which makes the touchpad behave like every map and every drawing program:
//  drag to move, pinch to scale. Horizontal wheel joins in for the same
//  reason it used to be ignored -- panning on one axis with no way to reach
//  the other is worse than not panning, and a precision touchpad sends both
//  axes, so the pair of them is a real pan and either alone is not.
//
//  The test is deliberately one-sided: only a delta that is NOT a whole notch
//  is treated as a touchpad. A touchpad whose driver rounds to 120 keeps
//  zooming, which is what it did before this -- no worse, just not better.
//
//  Touchscreen gestures do not come through here at all. They arrive as
//  WM_GESTURE and are handled in OnGesture, whose pinch and one-finger drag
//  are untouched by any of this.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnMouseWheel (WPARAM wParam, LPARAM lParam, bool horizontal)
{
    int     delta   = GET_WHEEL_DELTA_WPARAM (wParam);
    POINT   pt      = { (int) (short) LOWORD (lParam), (int) (short) HIWORD (lParam) };
    POINT   onBar   = pt;
    bool    pinch   = (GET_KEYSTATE_WPARAM (wParam) & MK_CONTROL) != 0;
    bool    detent  = (delta % WHEEL_DELTA) == 0;
    float   notch   = 0.0f;
    float   factor  = 1.0f;
    POINT   onFly   = pt;



    // The volume flyout is drawn over the scene, so the wheel over it sets the
    // volume and must not also zoom the desk.
    if (!m_paddleCaptured && delta != 0 && m_hwnd != nullptr && ScreenToClient (m_hwnd, &onFly) &&
        m_chrome->m_status.GetBar().OnToolbarWheel (onFly.x, onFly.y, horizontal ? 0.0f : (float) delta / (float) WHEEL_DELTA))
    {
        m_renderer->m_d3dRenderer.MarkRedrawNeeded();
        return DxuiMessageResult::Handled;
    }

    // Ctrl+wheel over the drive bar zooms the bar, in any theme, ahead of
    // the scene, which would otherwise take it as a zoom of the desk.
    if (pinch && !horizontal && delta != 0 && !m_paddleCaptured && m_hwnd != nullptr &&
        ScreenToClient (m_hwnd, &onBar) && m_chrome->ZoomDriveBar (onBar, (float) delta / (float) WHEEL_DELTA))
    {
        return DxuiMessageResult::Handled;
    }

    // Paddle capture owns the pointer: it is hidden and confined to the
    // window because someone is playing a game with it. Nothing about a wheel
    // notch there is a request to reframe the scene, and having the desk zoom
    // out from under a game is the kind of thing that reads as a glitch.
    //
    // Mouse mode is NOT excluded. The guest mouse has no wheel to steal the
    // notch from, so zooming stays available while pointing.
    //
    // Fullscreen is: the picture owns the client and the desk is not on
    // screen, so there is no camera to move -- only hidden state to
    // scramble for the return to windowed.
    if (delta == 0 || !DeskSceneActive() || m_paddleCaptured ||
        m_renderer->m_d3dRenderer.IsFullscreen())
    {
        return DxuiMessageResult::NotHandled;
    }

    // Screen -> client: WM_MOUSEWHEEL packs the point in SCREEN coordinates,
    // unlike every button message, which is a reliable way to zoom toward the
    // wrong place on a window that is not at the origin.
    if (m_hwnd == nullptr || !ScreenToClient (m_hwnd, &pt))
    {
        return DxuiMessageResult::NotHandled;
    }

    // Fractional notches matter: a precision touchpad sends many small
    // deltas rather than one WHEEL_DELTA, and rounding them to whole notches
    // turns a smooth slide into a series of jumps.
    notch = (float) delta / (float) WHEEL_DELTA;

    // Shift turns the slide into an orbit -- the touchpad's spin-the-scene,
    // matching Shift+drag on the buttons. Content follows the fingers, and
    // Windows reports a downward slide negative and a rightward one positive
    // (see PanSceneByNotch), so both axes take the negative.
    //
    // THE KEYBOARD IS ASKED DIRECTLY, not the message. Shift+slide is the
    // gesture Windows itself repurposes into horizontal scrolling, and the
    // precision-touchpad path synthesizes those wheel messages WITHOUT
    // MK_SHIFT in their keystate -- so the one gesture this branch exists
    // for arrived flagless, fell through, and panned.
    if (((GET_KEYSTATE_WPARAM (wParam) & MK_SHIFT) != 0 ||
         (GetKeyState (VK_SHIFT) & 0x8000) != 0) && !pinch)
    {
        // BOTH SIGNS ARE DERIVED FROM THE PAN, not measured one gesture at
        // a time. The pan is the one slide mapping the user has validated:
        // panX -= notch reads as content-follows-fingers, which pins what
        // this hardware reports -- a rightward or upward slide arrives
        // NEGATIVE. The drag's bargain then fixes the orbit: drag right is
        // yaw negative and drag up is pitch negative, so a slide, carrying
        // a negative notch for the same motion, multiplies by POSITIVE
        // rates on both axes. The first flip fixed the vertical axis alone
        // and left horizontal inverted, which read as "backwards" the
        // moment the scene was spun side to side.
        if (horizontal)
        {
            m_scene->OrbitSceneBy (notch * ShellDeskScene::s_kOrbitRadPerNotch, 0.0f);
        }
        else
        {
            m_scene->OrbitSceneBy (0.0f, notch * ShellDeskScene::s_kOrbitRadPerNotch);
        }

        return DxuiMessageResult::Handled;
    }

    if (!pinch && !detent)
    {
        return m_scene->PanSceneByNotch (notch, horizontal);
    }

    // A horizontal wheel that got this far is a tilt wheel, which has no
    // second axis to pair with and so still means nothing here.
    if (horizontal)
    {
        return DxuiMessageResult::NotHandled;
    }

    factor = std::pow (ShellDeskScene::s_kSceneZoomStep, notch);

    m_scene->ZoomSceneAt (pt, factor);

    return DxuiMessageResult::Handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::OnGesture
//
//  Touchscreen pinch and drag, framing the desk scene exactly as the wheel
//  and a mouse drag do.
//
//  Windows reports both gestures ABSOLUTELY -- a pinch as the current
//  separation between the fingers, a pan as the current point -- so each step
//  is the ratio or difference against the previous report, and GF_BEGIN
//  reseeds rather than measuring the first step of a new gesture against
//  wherever the last one ended.
//
//  A pinch is a RATIO, not a difference: fingers moving 20 px apart means
//  something quite different starting from 40 px apart than from 400, and
//  only the ratio matches what the hand is doing.
//
//  ptsLocation is in SCREEN coordinates like the wheel's point, not client
//  like the button messages -- the same trap, in a second place.
//
//  A single-finger drag pans without the zoom gate the mouse path applies.
//  On a mouse the press has to be shared with clicking, so panning waits
//  until there is something to pan to; a touch drag on the backdrop has no
//  competing meaning, and refusing to move would just read as broken.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnGesture (WPARAM wParam, LPARAM lParam)
{
    GESTUREINFO  info    = {};
    POINT        pt      = {};
    bool         handled = false;



    info.cbSize = sizeof (info);

    // Fullscreen shows the picture, not the desk: no gesture moves a camera
    // that is not on screen.
    if (!DeskSceneActive() || m_renderer->m_d3dRenderer.IsFullscreen() ||
        !GetGestureInfo (reinterpret_cast<HGESTUREINFO> (lParam), &info))
    {
        return DxuiMessageResult::NotHandled;
    }

    pt.x = info.ptsLocation.x;
    pt.y = info.ptsLocation.y;

    if (m_hwnd == nullptr || !ScreenToClient (m_hwnd, &pt))
    {
        return DxuiMessageResult::NotHandled;
    }

    switch (wParam)
    {
        case GID_ZOOM:
        {
            if ((info.dwFlags & GF_BEGIN) != 0 || m_scene->m_gestureZoomLast == 0)
            {
                m_scene->m_gestureZoomLast = info.ullArguments;
                handled           = true;
                break;
            }

            if (info.ullArguments > 0)
            {
                m_scene->ZoomSceneAt (pt, (float) info.ullArguments / (float) m_scene->m_gestureZoomLast);
                m_scene->m_gestureZoomLast = info.ullArguments;
            }

            handled = true;
            break;
        }

        case GID_PAN:
        {
            RECT   box    = m_scene->m_deskScene.Composition().viewportPx;
            float  width  = (float) (box.right - box.left);
            float  height = (float) (box.bottom - box.top);

            // TWO fingers dragging together orbit; one finger pans. Windows
            // reports the finger separation in ullArguments for a pan, and a
            // single finger reports zero -- which is the whole discriminator.
            // The two-finger form is claimed unconditionally: it has no
            // widget meaning to preserve and orbit works at any zoom.
            if (info.ullArguments > 0)
            {
                if ((info.dwFlags & GF_BEGIN) != 0)
                {
                    m_scene->m_gesturePanLastPx = pt;
                    handled            = true;
                    break;
                }

                m_scene->OrbitSceneBy (-(float) (pt.x - m_scene->m_gesturePanLastPx.x) * m_scene->OrbitRadPerPx(),
                                       (float) (pt.y - m_scene->m_gesturePanLastPx.y) * m_scene->OrbitRadPerPx());

                m_scene->m_gesturePanLastPx = pt;
                handled            = true;
                break;
            }

            // NOT CLAIMED when there is nothing to pan to. Windows promotes an
            // unhandled gesture to mouse input, so claiming a one-finger drag
            // at 1x would swallow it and leave touch unable to work the drive
            // widgets at all -- the scene would gain a pan it cannot use and
            // lose every touch drag that meant something else.
            //
            // Declined for the same reason while the guest mouse is live: a
            // one-finger drag then is someone pointing, and the promotion to
            // mouse input is exactly what has to keep happening.
            if (m_scene->m_sceneView.zoom <= 1.0f || width <= 0.0f || height <= 0.0f ||
                IsGuestMouseLive())
            {
                break;
            }

            if ((info.dwFlags & GF_BEGIN) != 0)
            {
                m_scene->m_gesturePanLastPx = pt;
                handled            = true;
                break;
            }

            m_scene->m_sceneView.panX += ((float) (pt.x - m_scene->m_gesturePanLastPx.x) / width)  * 2.0f;
            m_scene->m_sceneView.panY -= ((float) (pt.y - m_scene->m_gesturePanLastPx.y) / height) * 2.0f;

            m_scene->ClampSceneView();
            m_scene->InvalidateSceneComposition();

            m_scene->m_gesturePanLastPx = pt;
            handled            = true;
            break;
        }

        default:
            break;
    }

    if ((info.dwFlags & GF_END) != 0)
    {
        m_scene->m_gestureZoomLast = 0;
    }

    return handled ? DxuiMessageResult::Handled : DxuiMessageResult::NotHandled;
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
    HRESULT            hr          = S_OK;
    DxuiMessageResult  result      = DxuiMessageResult::NotHandled;
    int                x           = ((int) (short) LOWORD (lParam));
    int                y           = ((int) (short) HIWORD (lParam));
    bool               consumed    = false;
    bool               toolbarTook = false;
    bool               chromeTook  = false;



    UNREFERENCED_PARAMETER (wParam);

    // While paddle-captured, the left button is fire button 0 and the
    // pointer is hidden/confined, so nothing else acts on the press.
    if (m_paddleCaptured)
    {
        PushPaddleButton (0, true);
        result = DxuiMessageResult::Handled;
    }

    BAIL_OUT_IF (m_paddleCaptured, S_OK);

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

    // A press outside the menu strip dismisses any open menu. The strip
    // itself toggles / hover-switches via the menu bar's own mouse
    // handling, and the popup-backed dropdown receives row clicks
    // directly; the popup takes no capture, so the owner drives this.
    if (m_chrome->m_mainMenu.IsOpen())
    {
        RECT  strip = m_chrome->m_mainMenu.GetBounds();

        if (x < strip.left || x >= strip.right || y < strip.top || y >= strip.bottom)
        {
            m_chrome->m_mainMenu.Hide();
        }
    }

    //  Before the rest of the chrome: the bar sits in its own band and
    //  overlaps nothing, so an event inside it belongs to it and to nothing
    //  else.
    if (m_disks->OfferMouseToChangeBanner (DxuiMouseEventKind::Down, x, y) ||
        m_serialCard->OfferMouseToBanner  (DxuiMouseEventKind::Down, x, y) ||
        m_networkCard->OfferMouseToBanner (DxuiMouseEventKind::Down, x, y))
    {
        return DxuiMessageResult::Handled;
    }

    // Command toolbar press (button press states + slider drag start).
    toolbarTook = m_chrome->m_toolbar.OnToolbarLButtonDown (x, y) || m_chrome->m_status.GetBar().OnToolbarLButtonDown (x, y);

    //  A click that opens an item's menu closes that item's tip.
    if (m_chrome->m_toolbar.IsPopupOpen())
    {
        m_chrome->m_toolbarTooltip.HideImmediate();
    }

    if (m_chrome->m_status.GetBar().IsPopupOpen())
    {
        m_chrome->m_statusTooltip.HideImmediate();
    }

    if (toolbarTook)
    {
        m_renderer->m_d3dRenderer.MarkRedrawNeeded();
    }

    // Return on a press the toolbar took, as the release does: the volume
    // flyout is drawn over the compass and the scene.
    BAIL_OUT_IF (toolbarTook, S_OK);

    if (IsSwitchBarShown())
    {
        Apple2cSwitchBar::Part  part = m_chrome->m_switchBar.GetPartAt (x, y);

        // The strip is painted only when a frame is presented, and a static
        // screen presents none; a key that went down asks for one.
        if (m_chrome->m_switchBar.SetPressedPart (part))
        {
            m_renderer->m_d3dRenderer.MarkRedrawNeeded();
        }

        chromeTook = chromeTook || part != Apple2cSwitchBar::Part::None;
    }

    // The UI shell (debug panels, on-screen buttons) gets first crack at
    // the press. We still report the message as not fully handled, but its
    // verdict is not moot: a widget that took the press owns the release
    // too, and the scene gestures below must not arm over it.
    consumed   = m_uiShell.OnLButtonDown (x, y);
    chromeTook = chromeTook || consumed;

    // //c Mouse mode (non-capturing): a press over the emulator display is
    // the guest mouse button -- but only once guest software has turned the
    // mouse on, so clicks aren't silently swallowed at a BASIC prompt.
    // Chrome outside the display already had its chance above. With the
    // desk scene, "over the display" means over the curved glass itself
    // (release stays deliberately ungated, matching the 2D contract).
    if (IsGuestMouseLive())
    {
        bool  overDisplay = false;

        if (CrtMonitorActive())
        {
            SceneHitResult  hit = m_scene->DeskSceneHit (x, y);

            overDisplay = hit.target == SceneHitResult::Target::Glass;
        }
        else
        {
            overDisplay = x >= m_viewportBoundsPx.left && x < m_viewportBoundsPx.right
                       && y >= m_viewportBoundsPx.top  && y < m_viewportBoundsPx.bottom;
        }

        if (overDisplay)
        {
            m_machine.GetMouse()->SetButton (true);
        }
    }

    // Pan arms LAST, and only on empty scene background: anything the user
    // could have meant to click has already claimed the press by here, so a
    // drag can never steal one. Zoomed all the way out there is nothing to
    // pan to, so it stays disarmed and an idle drag on the backdrop does
    // nothing rather than wobbling a scene that already fits.
    //
    // NOT WHILE THE GUEST MOUSE IS LIVE. //c Mouse mode maps the host pointer
    // absolutely, and it keeps doing so over the BACKGROUND -- so a drag out
    // there is very likely someone steering the guest cursor toward an edge,
    // and panning would both hijack that drag and freeze the guest pointer
    // for its duration. GuestMouseLive rather than Active on purpose: at a
    // BASIC prompt nothing is reading the mouse, so panning stays available.
    // Shift turns the press into an orbit -- the touchpad's road to it, where
    // a right-drag is awkward. Ahead of the pan arm, and regardless of zoom.
    // Never in fullscreen, where the desk is not on screen.
    if (DeskSceneActive() && !m_renderer->m_d3dRenderer.IsFullscreen() &&
        (wParam & MK_SHIFT) != 0 && !m_chrome->m_mainMenu.IsOpen() &&
        m_scene->PointInSceneRect (x, y) && !chromeTook)
    {
        m_scene->BeginSceneOrbit (x, y);
        m_scene->m_sceneOrbitLeftBtn = true;
        result = DxuiMessageResult::Handled;
        BAIL_OUT_IF (true, S_OK);
    }

    // Ctrl turns the press into a pan, the mouse's way to do what the touchpad
    // does with a two-finger slide. Beside the Shift orbit, for the same
    // reasons, and like it never in fullscreen. Not on the compass, which
    // has its own Ctrl gestures and is handled below.
    if (DeskSceneActive() && !m_renderer->m_d3dRenderer.IsFullscreen() &&
        (wParam & MK_CONTROL) != 0 && !m_chrome->m_mainMenu.IsOpen() &&
        m_scene->PointInSceneRect (x, y) && !chromeTook && !m_scene->PointOnCompass (x, y))
    {
        m_scene->m_scenePanning    = true;
        m_scene->m_scenePanStartPx = POINT { x, y };
        m_scene->m_scenePanStartX  = m_scene->m_sceneView.panX;
        m_scene->m_scenePanStartY  = m_scene->m_sceneView.panY;
        result = DxuiMessageResult::Handled;
        BAIL_OUT_IF (true, S_OK);
    }

    // Pressing on the recorder's volume wheel starts its drag, which handles
    // every move until the release: no orbit, no click.
    if (DeskSceneActive() && !m_chrome->m_mainMenu.IsOpen() && !IsGuestMouseLive())
    {
        float  span  = 0.0f;
        RECT   wheel = m_scene->GetVolumeWheelRect (&span);
        POINT  pt    = { x, y };

        if (PtInRect (&wheel, pt))
        {
            m_scene->m_volumeDragging      = true;
            m_scene->m_volumeDragStartX    = x;
            m_scene->m_volumeDragStartGain = m_audio->GetTapeSource().GetVolume();
            m_scene->m_volumeDragSpanPx    = span;

            result = DxuiMessageResult::Handled;
            BAIL_OUT_IF (true, S_OK);
        }
    }

    // A desk recorder key starts down the moment it is pressed, as under a
    // finger, and stays down while the button is held; what it does still
    // waits for the release, like any button. Stop is the exception: it is
    // the key reaching the bottom that trips the latch, so the held keys are
    // released then, with the button still down.
    if (DeskSceneActive() && !m_chrome->m_mainMenu.IsOpen())
    {
        SceneHitResult  keyHit = m_scene->RecorderHit (x, y);

        if (keyHit.target == SceneHitResult::Target::Recorder && keyHit.recorderKey >= 0)
        {
            int64_t  nowMs = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                std::chrono::steady_clock::now().time_since_epoch()).count();

            m_scene->m_recorderKeyDipMs[(size_t) keyHit.recorderKey] = nowMs;
            m_scene->m_recorderHeldKey                               = keyHit.recorderKey;

            if (TapeDeckWidget::GetButtonRegion ((size_t) keyHit.recorderKey) == TapeDeckRegion::Stop)
            {
                m_tapeDeck->SetKeyReleaseAtMs (nowMs + ShellTapeDeck::kRecorderKeyDownMs);
            }

            m_renderer->m_d3dRenderer.MarkRedrawNeeded();
        }
    }

    // The compass outranks everything on the scene: it is drawn on top,
    // so a press where it sits belongs to it.
    if (DeskSceneActive() && !m_renderer->m_d3dRenderer.IsFullscreen() && !m_chrome->m_mainMenu.IsOpen() &&
        m_scene->m_sceneCompass.OnPointerDown (x, y))
    {
        result = DxuiMessageResult::Handled;
        BAIL_OUT_IF (true, S_OK);
    }

    // Grabbing a tilt mark starts the bezel drag. Before the orbit, which is
    // the only other thing a press on the scene begins, and which would
    // otherwise swallow the gesture.
    if (DeskSceneActive() && !m_renderer->m_d3dRenderer.IsFullscreen() && !m_chrome->m_mainMenu.IsOpen()
        && !IsGuestMouseLive() && m_scene->m_deskScene.MaxBezelTiltRad() > 0.0f)
    {
        SceneHitResult  hit = m_scene->DeskSceneHit (x, y);

        if (hit.target == SceneHitResult::Target::BezelTilt)
        {
            m_scene->m_bezelTilting      = true;
            m_scene->m_bezelTiltStartPx  = POINT { x, y };
            m_scene->m_bezelTiltStartRad = m_scene->m_deskScene.BezelTiltRad();

            result = DxuiMessageResult::Handled;
            BAIL_OUT_IF (true, S_OK);
        }
    }

    // A PLAIN DRAG ON THE SCENE TURNS IT, AND THE SCENE INCLUDES THE MACHINE.
    // It used to pan, and only when zoomed -- so at rest the most natural
    // gesture in the window did nothing at all. Turning is what people expect
    // of a 3D thing under the mouse; the pan still lives on the touchpad's
    // two-finger slide, beside the zoom on its pinch.
    //
    // ARMED OVER ANYTHING THE SCENE SHOWS, not only over the empty backdrop.
    // Requiring a target miss meant the picture and the drives' faces -- the
    // largest and most obvious surfaces in the window, the ones a hand
    // reaches for first -- were dead to the gesture, and a drag begun on the
    // machine did nothing while the same drag an inch to the left turned it.
    // A press there still MEANS what it meant; it is the release that decides
    // which, exactly as it does for a button or for the compass:
    //
    //     travel past the slop  ->  a turn, and the release ends it
    //     released inside it    ->  a click, and the chain below runs
    //
    // The two grab targets are excluded because a press on them already
    // begins a different drag or a command: the bezel's tilt marks (armed
    // above, which bails before reaching here) and a drive's door.
    //
    // ONLY ON THE SCENE'S OWN RECT, and only where no chrome took the press.
    // A scene hit of None is true of every pixel of the toolbar and the
    // status bar as well -- there is no machine out there to hit -- so arming
    // on that alone armed a turn under the command buttons, and the release
    // that would have fired them ended the turn instead.
    if (DeskSceneActive() && !m_renderer->m_d3dRenderer.IsFullscreen() &&
        !m_chrome->m_mainMenu.IsOpen() && !IsGuestMouseLive() &&
        m_scene->PointInSceneRect (x, y) && !chromeTook)
    {
        SceneHitResult  hit    = m_scene->DeskSceneHit (x, y);
        bool            onDoor = hit.target == SceneHitResult::Target::Drive
                                 && hit.region == DriveWidgetRegion::Eject
                                 && m_scene->GetExtraUnder (hit, x, y) < 0;

        if (!onDoor && hit.target != SceneHitResult::Target::BezelTilt)
        {
            m_scene->BeginSceneOrbit (x, y);
            m_scene->m_sceneOrbitLeftBtn = true;
        }
    }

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
//  because that call sets m_paddleCaptured -- re-testing afterwards reads
//  false and the bail below would not fire.
//
//  The guest mouse button release at the end is deliberately NOT viewport-
//  gated, unlike the press. A press inside the viewport released outside it
//  must still clear the button, or the guest is left with it stuck down.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnLButtonUp (WPARAM wParam, LPARAM lParam)
{
    HRESULT                 hr            = S_OK;
    DxuiMessageResult       result        = DxuiMessageResult::NotHandled;
    int                     x             = ((int) (short) LOWORD (lParam));
    int                     y             = ((int) (short) HIWORD (lParam));
    DriveWidgetRegion       region        = DriveWidgetRegion::None;
    TapeDeckRegion          tapeRegion    = TapeDeckRegion::None;
    Apple2cSwitchBar::Part  switchPart    = Apple2cSwitchBar::Part::None;
    bool                    toolbarTook   = false;
    bool                    shellTook     = false;
    bool                    onSwitchPart  = false;
    bool                    wasSuppressed = false;
    bool                    driveTook     = false;
    bool                    canGrabPaddle = false;



    UNREFERENCED_PARAMETER (wParam);

    // A desk recorder key held under the pointer comes back up with the
    // button, wherever the pointer has gone since.
    if (m_scene->m_recorderHeldKey >= 0)
    {
        m_scene->m_recorderHeldKey = -1;
        m_renderer->m_d3dRenderer.MarkRedrawNeeded();
    }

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
    if (!m_paddleCaptured)
    {
        ReleaseCapture();
    }

    //  The update indicator's own press ends here, and its click is this
    //  release landing on it.
    if (!m_paddleCaptured && m_updater->OfferMouseToUpdateIndicator (DxuiMouseEventKind::Up, x, y))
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

    // Letting go of the volume wheel keeps where it was left, and the release
    // is the drag's, not a click's.
    if (m_scene->m_volumeDragging)
    {
        m_scene->m_volumeDragging = false;
        m_scene->PersistTapeVolume();
        return DxuiMessageResult::Handled;
    }

    // Ending a pan consumes the release. The press it began with never
    // reached a widget, so letting the release run the click chain would fire
    // whatever the cursor happened to land on after the drag.
    if (m_scene->m_scenePanning)
    {
        m_scene->m_scenePanning = false;
        return DxuiMessageResult::Handled;
    }

    // The compass's release fires its click or ends its drag, and either
    // way the press never reached a widget, so the click chain stays out
    // of it.
    if (m_scene->m_sceneCompass.OnPointerUp (x, y))
    {
        return DxuiMessageResult::Handled;
    }

    // Likewise a drag orbit's release -- BUT ONLY IF IT TURNED. A press that
    // armed one and never travelled is a click, and swallowing its release
    // would make every press on the machine do nothing at all. Fall through
    // and let the chain below read it as the click it was.
    if (m_scene->m_sceneOrbiting && m_scene->m_sceneOrbitLeftBtn)
    {
        bool  turned = m_scene->m_sceneOrbitMoved;

        m_scene->m_sceneOrbiting   = false;
        m_scene->m_sceneOrbitMoved = false;

        if (turned)
        {
            return DxuiMessageResult::Handled;
        }
    }

    // ...and a bezel tilt's, which also writes where it came to rest. Saved
    // on release rather than on every step of the drag: the tilt is a
    // preference, not an animation, and a file rewritten per mouse-move is a
    // file rewritten a hundred times a second.
    if (m_scene->m_bezelTilting)
    {
        m_scene->m_bezelTilting = false;
        m_scene->PersistBezelTilt();
        return DxuiMessageResult::Handled;
    }

    // While paddle-captured, the left button is fire button 0; release it
    // and keep the capture (the transient click-capture path is bypassed).
    if (m_paddleCaptured)
    {
        PushPaddleButton (0, false);
        result = DxuiMessageResult::Handled;
    }

    BAIL_OUT_IF (m_paddleCaptured, S_OK);

    // Command toolbar release: click dispatch / mute toggle / slider drop.
    toolbarTook = m_chrome->m_toolbar.OnToolbarLButtonUp (x, y) || m_chrome->m_status.GetBar().OnToolbarLButtonUp (x, y);

    //  A click that opens an item's menu closes that item's tip.
    if (m_chrome->m_toolbar.IsPopupOpen())
    {
        m_chrome->m_toolbarTooltip.HideImmediate();
    }

    if (m_chrome->m_status.GetBar().IsPopupOpen())
    {
        m_chrome->m_statusTooltip.HideImmediate();
    }

    if (toolbarTook)
    {
        m_renderer->m_d3dRenderer.MarkRedrawNeeded();
    }

    BAIL_OUT_IF (toolbarTook, S_OK);

    // //c switch strip: latch the switch / fire the (Ctrl-gated) reset on
    // release over a part. Captured before the pressed-part is cleared.
    if (IsSwitchBarShown())
    {
        switchPart = m_chrome->m_switchBar.GetPartAt (x, y);

        if (m_chrome->m_switchBar.SetPressedPart (Apple2cSwitchBar::Part::None))
        {
            m_renderer->m_d3dRenderer.MarkRedrawNeeded();
        }
    }

    shellTook = m_uiShell.OnLButtonUp (x, y);

    BAIL_OUT_IF (shellTook, S_OK);

    onSwitchPart = switchPart != Apple2cSwitchBar::Part::None;

    if (onSwitchPart)
    {
        // A latched switch is drawn sunk or proud on the next present, and
        // over a static screen this click is the only thing asking for one.
        m_chrome->HandleSwitchBarClick (switchPart);
        m_renderer->m_d3dRenderer.MarkRedrawNeeded();
    }

    BAIL_OUT_IF (onSwitchPart, S_OK);

    // If we just finished an OLE drop on a drive widget, the OS posts
    // a WM_LBUTTONUP that lands here on top of the drive. Swallow it
    // so the user doesn't see the file-open dialog pop up immediately
    // after the dropped image mounts.
    wasSuppressed = m_window->m_dragDropTarget.ConsumeSuppressedClick();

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
        POINT           pt      = { x, y };
        bool            inStrip = AreDrivesOnStrip() &&
                                  m_scene->m_stripRectPx.bottom > m_scene->m_stripRectPx.top &&
                                  PtInRect (&m_scene->m_stripRectPx, pt);
        SceneHitResult  sceneHit = inStrip ? m_scene->StripHit (x, y) : m_scene->DeskSceneHit (x, y);
        int             extra    = inStrip ? -1 : m_scene->GetExtraUnder (sceneHit, x, y);

        // A 3.5-inch drive or hard disk in front of the Disk II takes the
        // click, below.
        if (extra >= 0)
        {
            sceneHit = SceneHitResult {};
        }

        // ONLY THE DOOR ACTS. The body region stays for hover -- the
        // tooltip that names the disk -- but a click there does nothing:
        // opening a drive is done by its door, and a whole case that
        // browses on any touch turned every stray click into a dialog.
        if (sceneHit.target == SceneHitResult::Target::Drive &&
            sceneHit.region == DriveWidgetRegion::Eject)
        {
            m_disks->Eject (6, sceneHit.driveIndex);

            m_disks->BrowseForDisk (sceneHit.driveIndex);

            driveTook = true;
        }

        // The labels under the recorder: its counter sets the position and
        // its name picks a tape, as on the flat deck -- on the strip too,
        // which a dialog opened from it pins, as a drive's browse does.
        m_scene->m_stripBrowseOpen = inStrip || IsDeskSlideActive();

        if (PtInRect (&m_scene->m_sceneTapeCounterRect, pt))
        {
            m_tapeDeck->HandleTapeClick (TapeDeckRegion::Counter);
            driveTook = true;
        }
        else if (PtInRect (&m_scene->m_sceneTapeNameRect, pt))
        {
            m_tapeDeck->HandleTapeClick (TapeDeckRegion::Name);
            driveTook = true;
        }

        // A key does what the flat deck's button of the same name does, and
        // dips as it is pressed; the rest of the case picks a tape.
        else if (sceneHit.target == SceneHitResult::Target::Recorder)
        {
            if (sceneHit.recorderKey >= 0)
            {
                m_tapeDeck->HandleTapeClick (TapeDeckWidget::GetButtonRegion ((size_t) sceneHit.recorderKey));
            }
            else
            {
                m_tapeDeck->HandleTapeClick (TapeDeckRegion::Name);
            }

            driveTook = true;
        }

        // A 3.5-inch drive, a second card's Disk II or a hard disk on the desk
        // picks an image for itself.
        else if (extra >= 0 && !driveTook &&
                 ShellDeskScene::TakesImage (m_scene->m_deskScene.GetExtraDrive (extra)))
        {
            m_scene->BrowseExtraDrive (extra);
            driveTook = true;
        }

        m_scene->m_stripBrowseOpen = false;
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
    // m_paddleCaptured and re-testing it afterwards would read false.
    canGrabPaddle = m_pointerMode == InputMappingMode::Paddle && !m_paddleCaptured;

    if (canGrabPaddle)
    {
        StartPaddleCapture();
        result = DxuiMessageResult::Handled;
    }

    BAIL_OUT_IF (canGrabPaddle, S_OK);

    // //c Mouse mode: any left-release drops the guest mouse button --
    // unconditionally (not viewport-gated), so a press inside the viewport
    // released outside it can never leave the guest button stuck.
    if (IsGuestMouseActive())
    {
        m_machine.GetMouse()->SetButton (false);
    }

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnRButtonDown / OnRButtonUp
//
//  In Paddle mode the right mouse button is fire button 1; otherwise the
//  message falls through to the default handler.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnRButtonDown (WPARAM wParam, LPARAM lParam)
{
    DxuiMessageResult  result = DxuiMessageResult::NotHandled;



    UNREFERENCED_PARAMETER (wParam);

    if (m_paddleCaptured)
    {
        PushPaddleButton (1, true);
        result = DxuiMessageResult::Handled;
    }
    else if (DeskSceneActive() && !m_renderer->m_d3dRenderer.IsFullscreen() &&
             !m_chrome->m_status.GetBar().IsPointOnFlyout ((int) (short) LOWORD (lParam), (int) (short) HIWORD (lParam)))
    {
        // Right-drag orbits the scene. Unconditionally on the scene -- unlike
        // the pan there is no widget interaction to share the button with,
        // and orbit is useful at any zoom. Not in fullscreen, where the desk
        // is not on screen and there is no camera to swing.
        SetCapture (m_hwnd);
        m_scene->BeginSceneOrbit ((int) (short) LOWORD (lParam), (int) (short) HIWORD (lParam));
        m_scene->m_sceneOrbitLeftBtn = false;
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

    if (m_scene->m_sceneOrbiting && !m_scene->m_sceneOrbitLeftBtn)
    {
        int      x     = (int) (short) LOWORD (lParam);
        int      y     = (int) (short) HIWORD (lParam);
        bool     still = std::abs (x - m_scene->m_sceneOrbitStartPx.x) <= 3 &&
                         std::abs (y - m_scene->m_sceneOrbitStartPx.y) <= 3;

        m_scene->m_sceneOrbiting = false;
        ReleaseCapture();

        // A motionless right-click on a drive or the recorder opens its
        // menu; a drag that began there still turned the scene.
        if (still && StorageDeviceAt (x, y) >= 0)
        {
            m_chrome->MarkDriveBarRecent (POINT { x, y });
            ShowStorageContextMenu (StorageDeviceAt (x, y), x, y);
            return DxuiMessageResult::Handled;
        }

        if (still && IsOnDriveBar (x, y))
        {
            m_chrome->MarkDriveBarRecent (POINT { x, y });
            ShowDriveBarContextMenu (x, y);
            return DxuiMessageResult::Handled;
        }

        if (still && IsOnSwitchBar (x, y))
        {
            ShowSwitchBarContextMenu (x, y);
            return DxuiMessageResult::Handled;
        }

        // A motionless right-click anywhere else on the scene opens the view
        // menu, whose Reset view replaces the double right-click reset.
        if (still)
        {
            ShowViewContextMenu (x, y);
        }

        return DxuiMessageResult::Handled;
    }

    if (m_paddleCaptured)
    {
        PushPaddleButton (1, false);
        result = DxuiMessageResult::Handled;
    }
    else if (!m_chrome->m_mainMenu.IsOpen() && !IsGuestMouseLive())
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
    const DriveBarFan   & fan   = m_chrome->m_driveBarFan.GetFan();
    int                   c     = -1;
    int                   entry = -1;



    // The drive bar first, in every theme: it is drawn over the scene and
    // the flat drive widgets.
    if (m_chrome->m_driveBarFan.IsVisible() && fan.HitTest (pt, c, entry))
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
        bool            inStrip  = AreDrivesOnStrip() &&
                                   m_scene->m_stripRectPx.bottom > m_scene->m_stripRectPx.top &&
                                   PtInRect (&m_scene->m_stripRectPx, pt);
        SceneHitResult  sceneHit = inStrip ? m_scene->StripHit (x, y) : m_scene->DeskSceneHit (x, y);
        int             extra    = inStrip ? -1 : m_scene->GetExtraUnder (sceneHit, x, y);



        // A 3.5-inch drive or hard disk in front of the Disk II takes the
        // click, as a left click does.
        if (extra >= 0)
        {
            return kStorageMenuDeskExtra + extra;
        }

        if (sceneHit.target == SceneHitResult::Target::Drive)
        {
            return sceneHit.driveIndex;
        }

        // The recorder has its own hit test, which checks whether it is on
        // the strip or the desk; the drives' test does not include it.
        if (m_scene->RecorderHit (x, y).target == SceneHitResult::Target::Recorder ||
            PtInRect (&m_scene->m_sceneTapeCounterRect, pt) || PtInRect (&m_scene->m_sceneTapeNameRect, pt))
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
//  ReleaseGuestKeys
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ReleaseGuestKeys()
{
    std::shared_lock<std::shared_mutex>  lifetime (m_machine.GetLifetimeLock(), std::defer_lock);



    // The modifier and fire keys go through the mixer, which takes the lock
    // itself when it writes: the release reaches the machine now, or when a
    // rebuild in progress finishes.
    m_appleModifierContribution = GamePortContribution();
    m_gamePortMixer.ReleaseSource (GamePortSource::AppleModifierKeys);
    m_gamePortMixer.ReleaseSource (GamePortSource::FireKeys);

    // A machine switch holds the lock exclusively while it replaces the
    // devices; the new machine starts with every key up anyway.
    if (!lifetime.try_lock())
    {
        return;
    }

    if (m_machine.GetRefs().keyboard != nullptr)
    {
        m_machine.GetRefs().keyboard->SetKeyDown (false);
        m_machine.GetRefs().keyboard->EndKeyRepeat();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandleHostMetaShortcut
//
//  Consume host-meta keys that never reach the emulated //e keyboard: menu
//  mnemonic navigation, F10 menu focus, and Ctrl+V paste. Returns true when
//  the key was claimed. Every accelerator the menu advertises is dispatched
//  from the accelerator table instead, so nothing here duplicates one; an
//  unmatched Alt+key deliberately falls through, since Alt is the //e's
//  Open / Closed Apple and belongs to the guest.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::HandleHostMetaShortcut (WPARAM vk, bool ctrlHeld, bool altHeld)
{
    bool  claimed = true;



    // The mnemonic arm both TESTS and ACTS -- HandleAltKey opens the menu --
    // so it has to lead the ladder rather than fold into a predicate.
    if (altHeld && vk >= 0x20 && vk <= 0x7E && m_chrome->m_mainMenu.HandleAltKey ((wchar_t) vk))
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
    else if (vk == 'V' && ctrlHeld && !altHeld)
    {
        // Windows has already synthesized this combo's WM_CHAR (^V, 0x16);
        // without the swallow it lands in the guest keyboard latch AHEAD of
        // the pasted text, planting an invisible control byte in the input
        // line (the classic paste-then-SYNTAX-ERROR).
        m_swallowMetaChar = true;
        PasteClipboardText();
    }
    else
    {
        claimed = false;
    }

    return claimed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyAppleModifierKeys
//
//  Submits the host modifier state to the game-port mixer as the //e modifier
//  keys' contribution: left Alt -> Open Apple (PB0, $C061), right Alt ->
//  Closed Apple (PB1, $C062), Shift -> Shift (PB2, $C063). GetKeyState gives
//  the canonical left/right state, so a modifier stays asserted while either
//  physical key is still down. A no-op on the ][/][+ where the keyboard is
//  not an Apple //e keyboard.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ApplyAppleModifierKeys (WPARAM vk, bool keyDown)
{
    constexpr size_t  kOpenAppleButton  = 0;
    constexpr size_t  kSolidAppleButton = 1;
    constexpr size_t  kShiftButton      = 2;
    HRESULT           hr                = S_OK;
    auto            * iieKbd            = m_machine.GetRefs().iieKeyboard;
    bool              isAlt             = vk == VK_LMENU || vk == VK_RMENU || vk == VK_MENU;
    bool              isShift           = vk == VK_SHIFT;



    BAIL_OUT_IF (iieKbd == nullptr || !(isAlt || isShift), S_OK);

    if (isAlt)
    {
        m_appleModifierContribution.buttons.set (kOpenAppleButton,  (GetKeyState (VK_LMENU) & 0x8000) != 0);
        m_appleModifierContribution.buttons.set (kSolidAppleButton, (GetKeyState (VK_RMENU) & 0x8000) != 0);
    }
    else
    {
        m_appleModifierContribution.buttons.set (kShiftButton, keyDown);
    }

    m_gamePortMixer.Submit (GamePortSource::AppleModifierKeys, m_appleModifierContribution);

Error:
    return;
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



    state.pointerMode         = m_pointerMode;
    state.isContextMenuOpen   = m_host != nullptr && m_host->GetContextMenu().IsVisible();
    state.toolbarOwnsKeyboard = m_chrome->m_toolbar.OwnsKeyboard() || m_chrome->m_status.GetBar().OwnsKeyboard();
    state.isChromeFocused     = m_chromeFocusIndex != s_kChromeFocusNone;
    state.isMenuOpen          = m_chrome->m_mainMenu.IsOpen();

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
        SetPointerMapping (InputMappingMode::Off);
        break;

    case ShellKeyOwner::ContextMenu:
        (void) m_host->GetContextMenu().OnKey (vk);
        break;

    case ShellKeyOwner::Toolbar:
        // An open picker is modal in practice: it owns arrows, Enter and
        // Escape, so browsing the rows previews rather than typing into
        // the //e. A flyout opened by keyboard owns them the same way.
        if (m_chrome->m_status.GetBar().OwnsKeyboard())
        {
            (void) m_chrome->m_status.GetBar().HandleKey (vk);
        }
        else
        {
            (void) m_chrome->m_toolbar.HandleKey (vk);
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
        if (!isRepeat && m_capsLock.OnCapsLockPressed ((GetKeyState (VK_CAPITAL) & 1) != 0))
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

    ctrlHeld = (GetKeyState (VK_CONTROL) & 0x8000) != 0;
    altHeld  = (GetKeyState (VK_MENU)    & 0x8000) != 0;

    consumed = HandleHostMetaShortcut (vk, ctrlHeld, altHeld);
    BAIL_OUT_IF (consumed, S_OK);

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
        ev.shift  = (GetKeyState (VK_SHIFT) & 0x8000) != 0;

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
//  HostKeyboardLayoutIsDvorak
//
//  True when the host's active keyboard layout is a Dvorak variant. Probed
//  behaviorally rather than by KLID string, so it catches every Dvorak layout
//  (US, left/right-hand, third-party) without a hard-coded list: VkKeyScanEx
//  reports which physical key (VK code) produces 'o'. On QWERTY that is VK 'O';
//  on Dvorak 'o' lives on the physical 'S' key, so it reports VK 'S'. Unlike
//  ToUnicode this leaves no dead-key state behind. The //c keyboard switch only
//  needs to remap when the host is QWERTY -- see Apple2eKeyboard::MapTypedChar.
//
////////////////////////////////////////////////////////////////////////////////

static bool HostKeyboardLayoutIsDvorak()
{
    HKL    hkl = GetKeyboardLayout (0);
    SHORT  vk  = VkKeyScanExW (L'o', hkl);



    // vk == -1 means 'o' is unreachable on this layout -- assume QWERTY.
    return vk != -1 && LOBYTE (vk) == 'S';
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnViewportKey
//
//  Applies one guest keystroke to the Apple ][ keyboard latch and game port.
//  Everything arriving here has already been classified as the guest's.
//
//  Down, Up, and Char are three different jobs, not three cases of one:
//  Down handles control codes and joystick axes, Up disarms, and Char is the
//  only path that types a printable character.
//
//  Auto-repeat is the subtlest part. Control-code presses are gated on the
//  repeat bit so the HOST's repeat never reaches the latch -- a fresh press
//  arms the $C000 strobe once and registers the key with BeginKeyRepeat, and
//  the emulated //e then generates its own authentic repeat cadence in Tick.
//  Letting both repeats run would double the rate and sound wrong.
//
//  A key-up always calls EndKeyRepeat. The //e latch holds exactly one
//  key, so a release necessarily ends the current repeat; clearing it also
//  stops a later non-character press (a bare modifier, say) from resurrecting
//  the previous character's repeat.
//
//  Joystick emulation overlays the arrows and X / Z, and only when the mode
//  is on AND a game-port paddle bank exists. Three details matter:
//
//    - driveJoystick is recomputed per event, so a mode change between a
//      press and its release is honored and nothing is left held
//    - arrows are WITHHELD from the keyboard latch in this mode; a held
//      direction would otherwise flood $C000 and starve a game's reads
//    - the fire buttons are re-resolved on EVERY key event, not just X / Z,
//      so an Alt press re-applies its Open / Closed-Apple mapping without
//      clobbering a still-held X, and a released X cannot leave a button
//      stuck down while Alt is still held
//
//  Opposing arrows resolve last-pressed-wins via the per-axis memory, which
//  is what makes a quick left-right reversal read as a reversal rather than
//  as centered.
//
//  The Char path feeds MapTypedChar so the //c keyboard switch can remap to
//  Dvorak. The host's own layout is probed live and pushed in, so a host that
//  is ALREADY Dvorak skips the remap instead of translating twice. Clipboard
//  paste bypasses this path entirely and calls PressKey directly -- pasted
//  text is never remapped, matching the hardware encoder.
//
//  Always returns true: nothing here bubbles back to the framework, since the
//  shell's escape routes live in the OnKeyDown pre-checks, not in the sink.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::OnViewportKey (const DxuiKeyEvent & ev)
{
    std::shared_lock<std::shared_mutex>  lifetime (m_machine.GetLifetimeLock(), std::try_to_lock);
    bool                                 hasKeyboard = false;



    // A machine switch holds the lock exclusively while it replaces the
    // devices; a key that lands in that window is dropped.
    if (!lifetime.owns_lock())
    {
        return false;
    }

    // Arrow keys double as the emulated joystick axes / the X / Z keys as
    // fire buttons when "Map arrows to joystick" is on AND a game-port
    // paddle bank is present. Recomputed per event so a mode change between
    // press and release is always honored.
    bool  driveJoystick = m_arrowsJoystick &&
                          (m_machine.GetRefs().iieSoftSwitches != nullptr ||
                           m_machine.GetRefs().gamePort != nullptr);
    // The guest owns every key that reaches here either way; with no keyboard
    // device there is simply nothing to deliver it to.
    hasKeyboard = m_machine.GetRefs().keyboard != nullptr;

    if (hasKeyboard && ev.kind == DxuiKeyEventKind::Down)
    {
        WPARAM           vk         = ev.vk;
        Byte             appleCode  = 0;
        AppleSpecialKey  specialKey = AppleSpecialKey::Left;
        bool             isSpecial  = AppleKeyMapping::TryMapVkToSpecialKey (vk, specialKey);
        bool             hasTheKey  = !isSpecial ||
                                      m_machine.GetRefs().keyboard->MapSpecialKey (specialKey) != 0;

        // A named key the running machine's keyboard does not have was never
        // pressed as far as the guest is concerned, so it must not raise
        // any-key-down either -- $C010 reporting a key held while $C000 holds
        // nothing is a state the hardware cannot be in.
        if (hasTheKey)
        {
            m_machine.GetRefs().keyboard->SetKeyDown (true);
        }

        ApplyAppleModifierKeys (vk, true);

        // TAB and Escape reach us twice: once as this keydown, and again as
        // the WM_CHAR Windows manufactures from it. The key route below is
        // the authoritative one -- it is the only one that can tell the TAB
        // key from Ctrl+I, which sends the same $09 -- so the character is
        // swallowed. Set on repeats too, since each repeated keydown brings
        // its own character along. Nothing here depends on that character
        // actually arriving: OnKeyDown clears the flag on the way in, so an
        // Alt-held TAB or Escape, whose WM_SYSCHAR never reaches OnChar,
        // cannot leave it armed for the next key.
        if (isSpecial && AppleKeyMapping::DoesSpecialKeySynthesizeChar (specialKey))
        {
            m_swallowMetaChar = true;
        }

        // Arrows / TAB / Escape / DELETE are delivered as KEYS, and the
        // device decides both which code each sends and whether this machine
        // has it at all. Gated on the auto-repeat bit so the host OS repeat
        // never reaches the latch; a fresh press arms the $C000 strobe once
        // and registers the key for the emulator's own authentic //e
        // auto-repeat cadence (Tick). With "Map arrows to joystick" on (and a
        // game-port paddle bank present), arrow keys are withheld from the
        // keyboard latch so a held direction cannot flood $C000 and starve a
        // joystick game's reads.
        if (!ev.repeat && isSpecial && !(driveJoystick && AppleKeyMapping::IsArrowVk (vk)))
        {
            appleCode = m_machine.GetRefs().keyboard->PressSpecialKey (specialKey);

            if (appleCode != 0)
            {
                m_machine.GetRefs().keyboard->BeginKeyRepeat (appleCode);
            }
        }

        // Record the last-pressed direction per axis so opposing keys
        // resolve last-pressed-wins, then re-resolve both axes from the
        // current key state.
        if (driveJoystick && AppleKeyMapping::IsArrowVk (vk))
        {
            if (vk == VK_LEFT || vk == VK_RIGHT)
            {
                m_lastHorizontalArrowVk = vk;
            }
            else
            {
                m_lastVerticalArrowVk = vk;
            }

            UpdateJoystickAxesFromKeys();
        }

        // Re-resolve the joystick fire buttons on every key event in
        // joystick mode (not just on X / Z) so that an Alt press/release
        // re-applies its Open/Closed-Apple mapping without clobbering a
        // still-held X / Z, and a released X / Z can't leave a button stuck
        // while Alt is down. The matching X / Z WM_CHAR is suppressed in
        // OnChar so the letters don't also type into the //e keyboard latch.
        if (driveJoystick)
        {
            UpdateJoystickButtonsFromKeys();
        }
    }
    else if (hasKeyboard && ev.kind == DxuiKeyEventKind::Up)
    {
        WPARAM           vk         = ev.vk;
        AppleSpecialKey  specialKey = AppleSpecialKey::Left;
        bool             isSpecial  = AppleKeyMapping::TryMapVkToSpecialKey (vk, specialKey);
        bool             hasTheKey  = !isSpecial ||
                                      m_machine.GetRefs().keyboard->MapSpecialKey (specialKey) != 0;

        // The same question the press asked, asked again: a key this machine
        // does not have was never pressed, so its release must not undo the
        // state some other key is still holding. Gating only the press left
        // the up arrow on a ][+ able to clear any-key-down, and disarm the
        // repeat, while a real key was still down -- $C010 reporting nothing
        // held while $C000 holds a character.
        if (hasTheKey)
        {
            m_machine.GetRefs().keyboard->SetKeyDown (false);

            // Disarm auto-repeat on release. The //e latch holds a single
            // key, so a key-up always ends the current repeat; this also
            // clears any stale armed key so a later non-character press
            // (e.g. a bare modifier) can never resurrect the previous
            // character's repeat.
            m_machine.GetRefs().keyboard->EndKeyRepeat();
        }

        // Release the //e Open/Closed-Apple and Shift modifiers as the host
        // releases the physical keys.
        ApplyAppleModifierKeys (vk, false);

        if (m_arrowsJoystick && AppleKeyMapping::IsArrowVk (vk))
        {
            UpdateJoystickAxesFromKeys();
        }

        if (m_arrowsJoystick)
        {
            UpdateJoystickButtonsFromKeys();
        }
    }
    else if (hasKeyboard)   // DxuiKeyEventKind::Char
    {
        WPARAM  ch = ev.vk;

        // $00 is a real character: Windows sends it for Ctrl+Shift+2, the
        // PC's Ctrl+@, and some games wait for it.
        if (ch <= 127)
        {
            // //c keyboard switch: remap physical keystrokes to Dvorak when the
            // switch is engaged. A no-op on the //e, when the switch is out, and
            // when the HOST layout is already Dvorak (the shell feeds that live
            // so MapTypedChar can skip the remap and avoid double-translating).
            // Clipboard paste feeds PressKey directly (not this path), so pasted
            // text is never remapped -- matching the hardware encoder.
            //
            // Caps Lock brackets the remap. The host's comes out first, so the
            // remap sees the key the user pressed with only Shift applied; the
            // emulated one goes on last, because the encoder raises the letter
            // a key produces, and on Dvorak some QWERTY letter keys produce
            // punctuation it must leave alone. Paste skips both, keeping its
            // case.
            Byte  code         = static_cast<Byte> (ch);
            bool  hostCapsLock = (GetKeyState (VK_CAPITAL) & 1) != 0;

            code = CapsLockTracker::RemoveHostCapsLock (code, hostCapsLock);

            if (m_machine.GetRefs().iieKeyboard != nullptr)
            {
                m_machine.GetRefs().iieKeyboard->SetHostKeyboardDvorak (HostKeyboardLayoutIsDvorak());

                code = m_machine.GetRefs().iieKeyboard->MapTypedChar (code);
            }

            code = CapsLockTracker::ApplyCapsLock (code, m_capsLock.IsOn (hostCapsLock));

            m_machine.GetRefs().keyboard->PressKey (code);
            m_machine.GetRefs().keyboard->BeginKeyRepeat (code);
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnViewportMouse
//
//  IDxuiViewportInputSink. The Apple ][ has no viewport-rect mouse mapping
//  in the current build: paddle input is a captured relative-motion mode
//  driven directly from OnMouseMove (SetCapture snaps the cursor to
//  center), and the joystick maps to arrow keys -- neither fits the
//  viewport's absolute-rect forwarding. Returns false so any future
//  in-viewport click continues to bubble to the chrome hit-testing that
//  owns it today.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::OnViewportMouse (const DxuiMouseEvent & ev)
{
    UNREFERENCED_PARAMETER (ev);
    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateJoystickAxesFromKeys
//
//  Host UI thread. Resolves the four arrow keys into the two emulated
//  joystick axes and submits them to the game-port mixer as the arrow keys'
//  contribution. The mixer writes them to whichever game port the machine
//  has while the arrow keys own the axes; the PREAD timer ($C070 /
//  $C064-$C067) turns them into analog readings.
//
//  Reads real-time physical key state via GetAsyncKeyState rather than the
//  per-thread GetKeyState table, which can desync (and leave an axis stuck)
//  if a key-up is lost to a focus change. Opposing keys resolve
//  last-pressed-wins so a rolling reversal flips the axis instead of
//  canceling to center.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::UpdateJoystickAxesFromKeys()
{
    GamePortContribution  contribution;
    bool                  left         = false;
    bool                  right        = false;
    bool                  up           = false;
    bool                  down         = false;
    Byte                  x            = GamePortState::kPaddleCenter;
    Byte                  y            = GamePortState::kPaddleCenter;



    left  = (GetAsyncKeyState (VK_LEFT)  & 0x8000) != 0;
    right = (GetAsyncKeyState (VK_RIGHT) & 0x8000) != 0;
    up    = (GetAsyncKeyState (VK_UP)    & 0x8000) != 0;
    down  = (GetAsyncKeyState (VK_DOWN)  & 0x8000) != 0;

    if (left && right)
    {
        x = (m_lastHorizontalArrowVk == VK_RIGHT) ? s_kPaddleAxisMax : s_kPaddleAxisMin;
    }
    else if (left)
    {
        x = s_kPaddleAxisMin;
    }
    else if (right)
    {
        x = s_kPaddleAxisMax;
    }

    if (up && down)
    {
        y = (m_lastVerticalArrowVk == VK_DOWN) ? s_kPaddleAxisMax : s_kPaddleAxisMin;
    }
    else if (up)
    {
        y = s_kPaddleAxisMin;
    }
    else if (down)
    {
        y = s_kPaddleAxisMax;
    }

    contribution.paddle[0] = x;
    contribution.paddle[1] = y;

    // Player 1's keys in a jack close its switches, on both jacks until the
    // controllers place the players.
    if (IsPlayerOneOnJoyport())
    {
        contribution.keyJacks.set();
    }

    m_gamePortMixer.Submit (GamePortSource::ArrowKeys, contribution);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateJoystickButtonsFromKeys
//
//  Host UI thread. Resolves the X / Z letter keys into the two emulated
//  joystick fire buttons and submits them to the game-port mixer as the fire
//  keys' contribution. The mixer writes PB0/PB1 to the //e keyboard's
//  Open/Closed-Apple lines or the ][/][+ game port's pushbuttons ($C061,
//  $C062), whichever the machine has.
//
//  Reads real-time physical key state via GetAsyncKeyState, matching the
//  axis helper so a key-up lost to a focus change can't wedge a button on.
//  The fire state is OR'd with the host left/right Alt keys so the X / Z
//  mapping coexists with the existing Alt->button mapping instead of
//  clobbering a held Alt.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::UpdateJoystickButtonsFromKeys()
{
    GamePortContribution  contribution;
    bool                  xDown        = false;
    bool                  zDown        = false;
    bool                  leftAltDown  = false;
    bool                  rightAltDown = false;
    std::bitset<2>        buttons;



    // Only read the physical keys while WE are the foreground app. The async
    // key state is global, so a held Alt during the Alt-Tab switcher (or any
    // time another app is active) would otherwise keep re-pressing Open-Apple /
    // button 0 in the guest every frame -- e.g. re-triggering a Print Shop
    // print on the way out. Foreground reads normally (no added latency); not
    // foreground leaves the buttons released. Matches the input gate used
    // elsewhere (GetForegroundWindow() != m_hwnd).
    if (GetForegroundWindow() == m_hwnd)
    {
        xDown        = (GetAsyncKeyState (static_cast<int> (s_kJoystickButton0Vk)) & 0x8000) != 0;
        zDown        = (GetAsyncKeyState (static_cast<int> (s_kJoystickButton1Vk)) & 0x8000) != 0;
        leftAltDown  = (GetKeyState      (VK_LMENU)                                & 0x8000) != 0;
        rightAltDown = (GetKeyState      (VK_RMENU)                                & 0x8000) != 0;
    }

    buttons = InputModeRules::GetFireKeyButtons (xDown, zDown, leftAltDown, rightAltDown,
                                                 IsJoyportInEffect());

    contribution.buttons.set (0, buttons.test (0));
    contribution.buttons.set (1, buttons.test (1));
    m_gamePortMixer.Submit (GamePortSource::FireKeys, contribution);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetInputMappingMode
//
//  Sets the host input mapping mode (Off / Joystick / Paddle) and persists
//  it. Leaving Paddle drops the mouse capture. Joystick resolves the axes
//  and fire buttons from the current key state so a held arrow / X / Z
//  takes effect immediately. Off and Paddle both neutralize the
//  key-derived stick and buttons so the game port reads neutral; Paddle
//  then centers the paddle and grabs the mouse.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SetInputMappingMode (InputMappingMode mode)
{
    // Combined PRESET setter (button cycle + legacy callers): selects BOTH
    // axes of the split model. The Machine-menu items toggle the
    // axes independently via SetArrowsJoystick / SetPointerMapping, so
    // e.g. Joystick keys + Mouse pointer can coexist (disjoint game-port
    // lines); presets deliberately reset the other axis.
    switch (mode)
    {
        case InputMappingMode::Joystick:
            SetPointerMapping (InputMappingMode::Off);
            SetArrowsJoystick (true);
            break;

        case InputMappingMode::Paddle:
            SetArrowsJoystick (false);
            SetPointerMapping (InputMappingMode::Paddle);
            break;

        case InputMappingMode::Mouse:
            SetArrowsJoystick (false);
            SetPointerMapping (InputMappingMode::Mouse);
            break;

        case InputMappingMode::Off:
        default:
            SetArrowsJoystick (false);
            SetPointerMapping (InputMappingMode::Off);
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetArrowsJoystick
//
//  Keys axis of the split input model: maps arrows + X/Z onto the joystick
//  axes / fire buttons. Independent of the Mouse pointer (disjoint hardware),
//  but mutually exclusive with Paddle -- both drive the game-port paddle
//  lines -- so enabling it drops an active Paddle. Turning it off neutralizes
//  the key-derived stick and buttons so a held key can't stay stuck (axes
//  left alone while Paddle owns them).
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SetArrowsJoystick (bool on)
{
    // Mirror of the rule in SetPointerMapping: the Keys axis drives PDL0/1,
    // so enabling it must drop an active Paddle (they fight over the same
    // game-port lines). Mouse uses a separate slot card and may coexist.
    // Dropped WITHOUT a sync of its own, so the one below finds the keys on
    // and the paddle off together: Player 1's entry then goes from the mouse
    // straight to the keys, never through Automatic, which would hand Player
    // 1 a controller for a moment and announce it.
    if (on && m_pointerMode == InputMappingMode::Paddle)
    {
        DropPaddleMode();
    }

    m_arrowsJoystick = on;
    SyncGamePortAxisOwner();
    SyncInputModeUi();

    if (on)
    {
        UpdateJoystickAxesFromKeys();
        UpdateJoystickButtonsFromKeys();
        return;
    }

    ReleaseArrowKeySources();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DropPaddleMode
//
//  The paddle's half of turning the keys on: the capture ends and the
//  pointer mapping goes Off. No sync; SetArrowsJoystick runs one with both
//  changed.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DropPaddleMode()
{
    StopPaddleCapture();
    m_pointerMode = InputMappingMode::Off;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DropArrowsJoystick
//
//  The keys' half of turning the paddle on. No sync; SetPointerMapping runs
//  one with both changed.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DropArrowsJoystick()
{
    m_arrowsJoystick = false;
    ReleaseArrowKeySources();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReleaseArrowKeySources
//
//  The arrows drive nothing now: the axes go to whichever owner is left
//  (center when none) and the fire buttons release. Alt held as Open or
//  Solid-Apple is the modifier keys' own contribution, so it stays pressed.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ReleaseArrowKeySources()
{
    m_gamePortMixer.ReleaseSource (GamePortSource::ArrowKeys);
    m_gamePortMixer.ReleaseSource (GamePortSource::FireKeys);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncJoyport
//
//  UI thread, after the players' modes may have changed: the running
//  machine's Joyport follows them on the next button read, with no reset.
//  The keys are resubmitted, since Player 1's keys in a jack close its
//  switches rather than drive the paddle inputs, and the Alt keys drop out
//  of the fire keys while the Joyport is on.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SyncJoyport()
{
    std::shared_lock<std::shared_mutex>  lifetime (m_machine.GetLifetimeLock());



    ApplyJoyportToMachine();
    lifetime.unlock();

    if (m_arrowsJoystick)
    {
        UpdateJoystickAxesFromKeys();
        UpdateJoystickButtonsFromKeys();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsJoyportInEffect
//
//  Whether the running machine reads the Joyport: a player is in one of its
//  jacks, on a machine that has one. A machine builds a Joyport exactly when
//  it has the annunciators to drive one.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::IsJoyportInEffect() const
{
    PlayerEntries  entries;



    if (m_controllerService != nullptr)
    {
        entries = m_controllerService->GetPlayerEntries();
    }

    return PlayerModeRules::IsJoyportOn (entries, m_machine.GetJoyport() != nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsPlayerOneOnJoyport
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::IsPlayerOneOnJoyport() const
{
    PlayerEntries  entries;



    if (m_controllerService != nullptr)
    {
        entries = m_controllerService->GetPlayerEntries();
    }

    return PlayerModeRules::IsOnJoyport (entries, 0, m_machine.GetJoyport() != nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsJoyportOffered
//
//  Whether the running machine can take a Joyport, which is what the picker's
//  row and the Controllers page's switch are offered on: both apply at once
//  to the running machine, so a machine staged elsewhere has no say.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::IsJoyportOffered() const
{
    return m_machine.GetJoyport() != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetPointerMapping
//
//  Pointer axis of the split input model: Off / Paddle (capturing) /
//  Mouse (non-capturing //c IOU mouse). Paddle and Mouse are mutually
//  exclusive by construction -- both claim the host pointer.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SetPointerMapping (InputMappingMode pointer)
{
    InputMappingMode  prev = m_pointerMode;



    if (pointer == InputMappingMode::Joystick)   // not a pointer mode
    {
        pointer = InputMappingMode::Off;
    }

    // Paddle owns the game-port paddle axes (PDL0/1) -- the same lines the
    // arrows->joystick remap drives -- so entering Paddle must drop the Keys
    // axis. Mouse is a separate slot card (disjoint lines) and may coexist
    // with Joystick, so only Paddle clears it. Enforced here (not just in the
    // SetInputMappingMode presets) so the per-segment / menu toggle paths
    // honor the same paddle-vs-joystick exclusivity. Dropped without a sync
    // of its own, for the reason SetArrowsJoystick gives.
    if (pointer == InputMappingMode::Paddle && m_arrowsJoystick)
    {
        DropArrowsJoystick();
    }

    if (prev == InputMappingMode::Paddle && pointer != InputMappingMode::Paddle)
    {
        StopPaddleCapture();
    }

    // Leaving Mouse: release a held guest button so it can't stick, and
    // drop the absolute target so the guest mouse stops tracking.
    if (prev == InputMappingMode::Mouse && pointer != InputMappingMode::Mouse
        && m_machine.GetMouse() != nullptr)
    {
        m_machine.GetMouse()->SetButton (false);
        m_machine.GetMouse()->ClearHostTarget();
    }

    m_pointerMode = pointer;
    SyncGamePortAxisOwner();
    SyncInputModeUi();

    if (pointer == InputMappingMode::Paddle)
    {
        int64_t  nowMs = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                             std::chrono::steady_clock::now().time_since_epoch()).count();

        m_paddleAxisX = (float) s_kPaddleCenterByte;
        m_paddleAxisY = (float) s_kPaddleCenterByte;
        PushPaddlePosition();

        // THE HUD NOTICE SAYS THIS NOW, in both presentations. Entering
        // paddle mode used to force a tooltip up for eight seconds, because
        // the capture means the hover that would normally dismiss one never
        // fires -- so it had to time out instead. That put a panel over the
        // chrome it was anchored to, on top of whatever tooltip the pointer
        // had already summoned, and it said what the notice over the picture
        // now says for exactly as long as the capture lasts.
        //
        // AND WHATEVER IS ALREADY UP GOES NOW. The click that turns paddle
        // mode on is a click ON a control, so its tooltip is showing -- and
        // the capture that follows takes the pointer, so the move that would
        // dismiss it never comes. It would sit there until its lifetime ran
        // out, which is a long time to leave a balloon over a game.
        m_chrome->m_toolbarTooltip.HideImmediate();
        m_chrome->m_driveTooltip.HideImmediate();
        m_chrome->m_switchBarTooltip.HideImmediate();

        StartPaddleCapture();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PickPlayer
//
//  UI thread. The user picked an entry in a player's submenu. A controller
//  takes effect at once, whether or not it has been used, and one the other
//  player picked sends that player back to Automatic (FR-041).
//
//  The keys and the mouse go through their own setters, which hand PDL0 and
//  PDL1 over and take the pointer, and record Player 1's entry through the
//  axis owner. Any other entry for Player 1 gives them up. The entry is set
//  FIRST, so the setters that give them up find Player 1 already on it and
//  do not pass through Automatic on the way. From the keys to the mouse, or
//  back, the setter turns the other off and syncs once with both changed, so
//  Player 1's entry is set once, straight to the new one. The entries are
//  saved with the global prefs.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::PickPlayer (size_t player, PlayerEntry entry)
{
    bool  isPlayerOne = player == 0;



    if (isPlayerOne && entry.kind == PlayerEntryKind::ArrowKeys)
    {
        SetArrowsJoystick (true);
        return;
    }

    if (isPlayerOne && entry.kind == PlayerEntryKind::MousePaddle)
    {
        SetPointerMapping (InputMappingMode::Paddle);
        return;
    }

    PickPlayerEntry (player, entry);

    if (isPlayerOne && m_arrowsJoystick)
    {
        SetArrowsJoystick (false);
    }

    if (isPlayerOne && m_pointerMode == InputMappingMode::Paddle)
    {
        SetPointerMapping (InputMappingMode::Off);
    }

    SyncJoyport();
    SyncGamePortAxisOwner();
    SyncInputModeUi();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetPlayerMode
//
//  UI thread. The mode is set FIRST, and the service returns Player 1 to
//  Automatic when the new mode cannot have the keys or the mouse; turning
//  those off afterwards then finds Player 1 already on Automatic and picks
//  nothing on the way. The machine's Joyport follows the new modes, and the
//  entries are saved with the global prefs.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SetPlayerMode (size_t player, PlayerMode mode)
{
    bool  isPlayerOne = player == 0;



    if (m_controllerService == nullptr)
    {
        return;
    }

    m_controllerService->SetPlayerMode (player, mode);

    if (isPlayerOne && PlayerModeRules::IsPaddleMode (mode) && m_arrowsJoystick)
    {
        SetArrowsJoystick (false);
    }

    if (isPlayerOne && !PlayerModeRules::IsPaddleMode (mode) && m_pointerMode == InputMappingMode::Paddle)
    {
        SetPointerMapping (InputMappingMode::Off);
    }

    SyncJoyport();
    SyncGamePortAxisOwner();
    SyncInputModeUi();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PickPlayerEntry
//
//  Hands one player's entry to the service and wakes its thread, so the
//  choice takes effect on the next read rather than at the end of whatever
//  wait the thread is in.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::PickPlayerEntry (size_t player, const PlayerEntry & entry)
{
    if (m_controllerService == nullptr)
    {
        return;
    }

    m_controllerService->PickPlayerEntry (player, entry);

    if (m_controllerThread != nullptr)
    {
        m_controllerThread->Wake();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncPaddleSourceList
//
//  Rebuilds the picker from what is attached and what is playing: a row for
//  each player, the profiles of whatever controller plays there, and the
//  word the closed picker wears. The menu holds the rows by pointer, so the
//  strip is handed the new list whenever they are rebuilt.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SyncPaddleSourceList()
{
    InputModeRules::PickerSource      source;
    ControllerInputService::Snapshot  snapshot;



    // Without the controller service there is nothing to list, so the
    // drop-down keeps its own rows rather than going empty.
    if (m_controllerService == nullptr)
    {
        return;
    }

    snapshot = m_controllerService->GetSnapshot();

    // A picked controller that is unplugged is still listed, under the
    // description it had while it was here.
    for (const ControllerDeviceInfo & device : snapshot.devices)
    {
        m_controllerDescriptions[ControllerTokens::UnitToToken (device.unit)] = device.description;
    }

    source.entries           = snapshot.entries;
    source.slots             = snapshot.slots;
    source.devices           = snapshot.devices;
    source.profiles          = GetPickerProfileChoices (snapshot);
    source.knownDescriptions = m_controllerDescriptions;
    source.hasJoyport        = IsJoyportOffered();

    m_chrome->m_mainMenu.GetCommands().SetPicker (InputModeRules::BuildPicker (source));

    // Straight onto the command bar's drop-down rather than a submenu off the
    // Machine menu: this is a list the user picks from while playing.
    m_chrome->m_status.GetBar().SetDropDownItems (EmulatorCommands::kIdPaddle,
                                                  m_chrome->m_mainMenu.GetCommands().GetPaddlePickerItems());

    // The picker wears what is playing, so its width moves with the answer.
    // Without laying the strip out again the new word paints into the rect
    // the old one left behind.
    {
        RECT  bounds = m_chrome->m_status.GetBar().GetBounds();

        if (bounds.right > bounds.left)
        {
            m_chrome->m_status.GetBar().Layout (bounds, m_scaler);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPickerProfileChoices
//
//  Each attached controller's profiles of the kind it plays -- its player's
//  mode, either Joyport jack being the Joyport kind -- that kind's built-in
//  profile first, which a model with nothing saved still lists, and its
//  active one.
//  By unit token, since two pads of one model can play different profiles.
//
////////////////////////////////////////////////////////////////////////////////

std::map<std::string, InputModeRules::ProfileChoices> EmulatorShell::GetPickerProfileChoices (
    const ControllerInputService::Snapshot & snapshot) const
{
    std::map<std::string, ControllerModelSettings>         models  = m_controllerService->GetModelSettings();
    std::map<std::string, InputModeRules::ProfileChoices>  choices;



    for (const ControllerDeviceInfo & device : snapshot.devices)
    {
        std::string                       token  = ControllerTokens::UnitToToken (device.unit);
        auto                              model  = models.find (ControllerTokens::ModelToToken (device.unit.model));
        auto                              active = snapshot.activeProfiles.find (token);
        auto                              kind   = snapshot.profileModes.find (token);
        ProfileMode                       mode   = (kind != snapshot.profileModes.end()) ? kind->second : ProfileMode::Joystick;
        InputModeRules::ProfileChoices  & entry  = choices[token];

        entry.names  = (model != models.end()) ? model->second.GetProfileNames (mode)
                                               : ControllerModelSettings().GetProfileNames (mode);
        entry.active = (active != snapshot.activeProfiles.end()) ? active->second : std::string();
    }

    return choices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PickControllerProfile
//
//  UI thread. The user chose the profile one controller plays with. The rate
//  paddles return to center, since the old profile's position means nothing
//  to the new one, and the choice is saved with the global controller
//  settings, since it belongs to the controller on every machine.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::PickControllerProfile (ControllerUnitKey unit, std::string profileName)
{
    if (m_controllerService == nullptr)
    {
        return;
    }

    m_controllerService->SetActiveProfile (unit, profileName);
    m_controllerService->ResetPaddleRate();

    if (m_controllerThread != nullptr)
    {
        m_controllerThread->Wake();
    }

    SaveControllerPrefs();
    SyncPaddleSourceList();
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartNewControllerProfile
//
//  New... at the foot of a player's profile section. Settings opens on the
//  Controllers page with Editing on that section's controller, and the New
//  Profile dialog comes up for it. Opened without the Controllers page's own
//  landing, which would move Editing to player one's controller first.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::StartNewControllerProfile (ControllerUnitKey unit)
{
    m_settings->OpenSettings (false);

    if (m_settings->GetSheet() != nullptr)
    {
        m_settings->GetSheet()->StartNewControllerProfile (unit);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyControllerSlotsChange
//
//  UI thread. The players' slots changed, or a controller came or went. The
//  axis owner and the picker follow either way, and the global prefs take
//  the entries when a picked controller was followed to another identity,
//  and the last holders when a slot's holder changed.
//
//  A CONTROLLER CONNECTING TURNS NOTHING OFF. The keys or the mouse picked
//  for Player 1 stay until the user picks something else.
//
//  Each notice -- a controller that left, or one Automatic gave a slot that
//  another controller held last time -- goes onto the notice stack over the
//  picture, never into a dialog: the user did not ask about this, so
//  stopping the machine to have it acknowledged would interrupt them to
//  report something they may not care about.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ApplyControllerSlotsChange (
    const std::vector<std::wstring>  & notices,
    bool                               haveEntriesChanged,
    bool                               haveLastHoldersChanged)
{
    SyncGamePortAxisOwner();

    if (haveEntriesChanged)
    {
        SyncInputModeUi();
    }
    else if (haveLastHoldersChanged)
    {
        SaveControllerPrefs();
    }

    for (const std::wstring & notice : notices)
    {
        m_chrome->ShowNotice (notice);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceControllerState
//
//  Every step between a controller moving and the game port changing, once a
//  second, to the debugger, while CASSO_CONTROLLER_TRACE is set. Off and free
//  otherwise: the variable is read once.
//
//  A controller that does nothing is the hardest fault to reason about,
//  because every stage fails the same way -- nothing happens. Reading which
//  stage stopped beats guessing at the one before it.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::TraceControllerState()
{
    static int                          s_enabled = -1;
    ControllerInputService::TickReport  tick;
    ControllerInputService::Snapshot    snapshot;
    InputModeRules::State               state;
    wchar_t                             line[512] = {};
    int64_t                             nowMs     = 0;



    if (s_enabled < 0)
    {
        wchar_t  value[8] = {};

        s_enabled = (GetEnvironmentVariableW (L"CASSO_CONTROLLER_TRACE", value, ARRAYSIZE (value)) > 0) ? 1 : 0;
    }

    if (s_enabled == 0 || m_controllerService == nullptr)
    {
        return;
    }

    nowMs = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                std::chrono::steady_clock::now().time_since_epoch()).count();

    if (nowMs - m_controllerTraceMs < 1000)
    {
        return;
    }

    m_controllerTraceMs = nowMs;

    tick     = m_controllerService->GetLastTickReport();
    snapshot = m_controllerService->GetSnapshot();

    state.arrowsJoystick       = m_arrowsJoystick;
    state.mousePaddle          = (m_pointerMode == InputMappingMode::Paddle);
    state.hasController        = snapshot.slots[0].holder.has_value() || snapshot.slots[1].holder.has_value();
    state.isControllerAttached = snapshot.isAnyDriverConnected;

    swprintf_s (line,
        L"[controller] devices=%zu sel=%d xinput=%d "
        L"read=0x%08X connected=%d mapping=%d appActive=%d submit=%d "
        L"paddle=%d,%d buttons=%d%d%d deadZone=%.2f owner=%d\n",
        snapshot.devices.size(),
        tick.hasPlayerOne, tick.isActiveXInput, (unsigned int) tick.readResult, tick.isConnected,
        tick.hasMapping, tick.isAppActive, tick.didSubmit,
        tick.submitted.paddle[0].has_value() ? (int) tick.submitted.paddle[0].value() : -1,
        tick.submitted.paddle[1].has_value() ? (int) tick.submitted.paddle[1].value() : -1,
        tick.submitted.buttons.test (0), tick.submitted.buttons.test (1),
        tick.submitted.buttons.test (2),
        tick.deadzone,
        (int) InputModeRules::GetAxisOwners (state)[0]);

    OutputDebugStringW (line);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetStandInBannerText
//
//  The line the input-mode bar carries, or empty when there is no bar. The
//  rule is in InputModeRules; this only gathers what it asks about.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorShell::GetStandInBannerText() const
{
    InputModeRules::State  state;



    state.arrowsJoystick = m_arrowsJoystick;
    state.mousePaddle    = (m_pointerMode == InputMappingMode::Paddle);

    return InputModeRules::GetStandInBannerText (state);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncGamePortAxisOwner
//
//  Who owns each axis: Player 1's keys or mouse own PDL0 and PDL1 while one of
//  them is picked -- the keys only outside the Joyport's jacks, and the mouse
//  PDL0 alone while Player 2 plays, outside Two paddles mode -- and the
//  controller source owns the rest,
//  and all four otherwise. The rule itself is in InputModeRules so it can be
//  asserted without a machine. Which controller drives which axis is settled
//  inside the controller source, which leaves an axis it does not drive at
//  center.
//
//  THE KEYS AND THE MOUSE ARE PLAYER 1'S ENTRY, so the players follow them:
//  a controller then plays as Player 2 beside them rather than as Player 1.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SyncGamePortAxisOwner()
{
    InputModeRules::State             state;
    InputModeRules::AxisOwners        owners;
    ControllerInputService::Snapshot  snapshot;
    PlayerEntry                       playerOne;
    PlayerEntryKind                   wanted    = PlayerEntryKind::Automatic;
    size_t                            axis      = 0;



    state.arrowsJoystick = m_arrowsJoystick;
    state.mousePaddle    = (m_pointerMode == InputMappingMode::Paddle);

    if (m_controllerService != nullptr)
    {
        snapshot  = m_controllerService->GetSnapshot();
        playerOne = snapshot.entries[0];
        wanted    = playerOne.kind;

        state.isKeysOnJoyport   = PlayerModeRules::IsOnJoyport (snapshot.entries, 0, m_machine.GetJoyport() != nullptr);
        state.isSecondPlaying   = PlayerSlotPolicy::IsDrivingSlot (snapshot.slots[1]);
        state.isMouseTwoPaddles = PlayerModeRules::ResolveMode (snapshot.entries, 0, m_machine.GetJoyport() != nullptr) == PlayerMode::TwoPaddles;

        if (state.mousePaddle)
        {
            wanted = PlayerEntryKind::MousePaddle;
        }
        else if (state.arrowsJoystick)
        {
            wanted = PlayerEntryKind::ArrowKeys;
        }
        else if (wanted == PlayerEntryKind::ArrowKeys || wanted == PlayerEntryKind::MousePaddle)
        {
            wanted = PlayerEntryKind::Automatic;
        }

        if (wanted != playerOne.kind)
        {
            playerOne.kind = wanted;
            playerOne.unit.reset();
            PickPlayerEntry (0, playerOne);
        }
    }

    owners = InputModeRules::GetAxisOwners (state);

    for (axis = 0; axis < owners.size(); axis++)
    {
        m_gamePortMixer.SetAxisOwner (axis, owners[axis]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncInputModeUi
//
//  Common tail for the axis setters: refresh the toggle button's displayed
//  mode, then persist the pair into the current machine's prefs.
//
//  The two setters call each other to enforce paddle-vs-joystick exclusivity,
//  so one user action can land here twice. Both passes write the same live
//  state, and the second is what ends up on disk.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SyncInputModeUi()
{
    // SyncSelectorState rebuilds the picker rows; calling SyncPaddleSourceList
    // here as well rebuilt them twice for every mode change.
    SyncSelectorState();
    PersistInputModeForMachine();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncSelectorState
//
//  Re-reads what the strip's input controls show. Both read their own state
//  through functors, so nothing is pushed into them; the paddle picker's
//  rows are the one thing that has to be rebuilt.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SyncSelectorState()
{
    SyncPaddleSourceList();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyDefaultPointerForMachine
//
//  A //c with its mouse connected and no pointer mapping chosen
//  defaults Pointer to Mouse -- a runtime nudge, not persisted, and
//  invisible until guest mouse software runs (firmware-live gate). Called
//  after the per-machine connected states are seeded at launch and on
//  machine switch.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ApplyDefaultPointerForMachine()
{
    if (m_machine.GetMouse() != nullptr && m_mouseConnected
        && m_pointerMode == InputMappingMode::Off)
    {
        // State only -- NO chrome work here. This runs on the CPU thread
        // during SwitchMachine, and the selector sync measures text through
        // the Dxui renderer, which is UI-thread-only (DxuiAssertUiThread
        // fired on a //c -> //e switch). Both paths already sync on the UI
        // thread afterwards: a machine switch posts AppMessage::ShellUpdateTitle,
        // whose handler runs ReflowChromeForMachineChange, and the launch
        // path lays out the chrome later in Initialize.
        m_pointerMode = InputMappingMode::Mouse;

        // SyncSelectorState touches Dxui (text measurement) and asserts the
        // UI thread. On a machine switch this runs
        // on the CPU thread, so defer the chrome reflection to the post-switch
        // handler on the UI thread (AppMessage::ShellUpdateTitle, posted by the
        // UpdateWindowTitle at the end of SwitchMachine). On the UI thread
        // (launch, or before the window exists) reflect it immediately.
        bool  offUiThread = (m_hwnd != nullptr) &&
                            (GetWindowThreadProcessId (m_hwnd, nullptr) != GetCurrentThreadId());

        if (offUiThread)
        {
            return;
        }

        SyncSelectorState();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CycleInputMappingMode
//
//  Advances the input mapping mode Off -> Joystick -> Paddle -> Off.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::CycleInputMappingMode()
{
    InputMappingMode  next    = InputMappingMode::Off;
    InputMappingMode  current = GetDisplayInputMode();



    // Mouse (mouse-capable machines only) deliberately precedes Paddle:
    // entering Paddle CAPTURES the pointer (clicks become fire buttons),
    // so any mode placed after Paddle would be unreachable by clicking
    // the toggle. Mouse mode is non-capturing, so the toggle stays
    // clickable and Paddle remains reachable from it.
    switch (current)
    {
        case InputMappingMode::Off:
            next = InputMappingMode::Joystick;
            break;

        case InputMappingMode::Joystick:
            next = (m_machine.GetMouse() != nullptr && m_mouseConnected)
                       ? InputMappingMode::Mouse
                       : InputMappingMode::Paddle;
            break;

        case InputMappingMode::Mouse:
            next = InputMappingMode::Paddle;
            break;

        case InputMappingMode::Paddle:
        default:
            next = InputMappingMode::Off;
            break;
    }

    SetInputMappingMode (next);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToggleInputMappingMode
//
//  Radio-group selection for the Machine-menu Joystick / Paddle items:
//  picks `target`, or turns mapping Off when `target` is already active so
//  re-selecting the current mode clears it.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ToggleInputMappingMode (InputMappingMode target)
{
    switch (target)
    {
        case InputMappingMode::Joystick:
            SetArrowsJoystick (!m_arrowsJoystick);
            break;

        case InputMappingMode::Paddle:
            SetPointerMapping (m_pointerMode == InputMappingMode::Paddle
                                   ? InputMappingMode::Off : InputMappingMode::Paddle);
            break;

        case InputMappingMode::Mouse:
            SetPointerMapping (m_pointerMode == InputMappingMode::Mouse
                                   ? InputMappingMode::Off : InputMappingMode::Mouse);
            break;

        default:
            SetInputMappingMode (InputMappingMode::Off);
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PasteClipboardText
//
//  Ctrl+V and Edit > Paste. Caps Lock applies only where the machine has the
//  key: the //e and //c keyboards. The ][ and ][+ have no lower case, and their
//  keyboard raises every letter itself, so there is nothing to explain.
//
//  The notice appears only when the paste actually differs from the
//  clipboard, which is the moment the user can see the result and wonder why.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::PasteClipboardText()
{
    bool  hasCapsLockKey = m_machine.GetRefs().iieKeyboard != nullptr;
    bool  hostCapsLock   = (GetKeyState (VK_CAPITAL) & 1) != 0;
    bool  capsLockOn     = hasCapsLockKey && m_capsLock.IsOn (hostCapsLock);
    bool  raisedLetters  = false;



    if (m_clipboardManager == nullptr)
    {
        return;
    }

    raisedLetters = m_clipboardManager->PasteFromClipboard (m_hwnd, capsLockOn);

    if (raisedLetters)
    {
        m_chrome->ShowNotice (CapsLockTracker::kpszPasteRaisedNotice);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClipPaddleCursorToClient
//
//  The pointer confined to the picture and parked in the middle -- the half of
//  "captured" the user can see. Kept apart from StartPaddleCapture because the
//  clip has to be laid on twice: once at the grab, and again when a cancel the
//  chrome's own layout raised has to be taken back (see OnCancelMode).
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ClipPaddleCursorToClient()
{
    RECT   client  = {};
    POINT  topLeft = {};
    POINT  botRt   = {};
    RECT   clip    = {};
    POINT  center  = {};



    if (m_hwnd == nullptr || !GetClientRect (m_hwnd, &client))
    {
        return;
    }

    topLeft.x = client.left;
    topLeft.y = client.top;
    botRt.x   = client.right;
    botRt.y   = client.bottom;
    ClientToScreen (m_hwnd, &topLeft);
    ClientToScreen (m_hwnd, &botRt);

    clip.left   = topLeft.x;
    clip.top    = topLeft.y;
    clip.right  = botRt.x;
    clip.bottom = botRt.y;
    ClipCursor (&clip);

    center.x = (client.right  - client.left) / 2;
    center.y = (client.bottom - client.top)  / 2;
    ClientToScreen (m_hwnd, &center);
    SetCursorPos (center.x, center.y);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartPaddleCapture
//
//  Hides and confines the cursor to the client area, parks it at center,
//  and begins relative tracking. No-op unless the mode is Paddle, the
//  window owns the foreground, and capture isn't already active. The
//  current (held) paddle position is pushed so a re-grab after an Esc
//  release resumes from where the dial was left.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::StartPaddleCapture()
{
    HRESULT  hr = S_OK;



    BAIL_OUT_IF (m_pointerMode != InputMappingMode::Paddle, S_OK);
    BAIL_OUT_IF (m_paddleCaptured,                        S_OK);
    BAIL_OUT_IF (m_hwnd == nullptr,                       S_OK);
    BAIL_OUT_IF (GetForegroundWindow() != m_hwnd,         S_OK);

    m_paddleCaptured = true;

    //  THE BAND IS CLAIMED BEFORE THE MOUSE IS, and the order is the point.
    //  Docking resizes the picture, and Windows answers a resize by cancelling
    //  the mode of whoever holds the pointer -- so the layout runs while there
    //  is no grab to lose, and the grab is taken once it has settled. Traced
    //  in that order, no cancel arrives at all; the two guards below exist for
    //  the case where one does anyway.
    //
    //  NOT IN FULLSCREEN, where the band is zero however this ends: the bar
    //  hangs off the top edge there instead. A layout pass would be a settle
    //  of the whole scene plus a synchronous repaint for no change at all --
    //  and one caller of this grab is the fullscreen strip's own tick, which
    //  runs inside the frame the repaint would re-enter.
    m_chrome->m_captureReflowMs = 0;

    if (!m_renderer->m_d3dRenderer.IsFullscreen())
    {
        m_chrome->ReflowChromeForChangeBand();
        m_chrome->m_captureReflowMs = ChangeBannerNowMs();
    }

    SetCapture (m_hwnd);

    // Drive the per-thread ShowCursor counter negative so the arrow hides.
    while (ShowCursor (FALSE) >= 0)
    {
    }

    ClipPaddleCursorToClient();

    PushPaddlePosition();

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StopPaddleCapture
//
//  Releases the mouse capture and cursor clip, restores the cursor, and
//  clears the fire buttons so a held mouse button doesn't stick. No-op
//  when not captured. Leaves the input mode unchanged, so the dial holds
//  its position for a later re-grab.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::StopPaddleCapture()
{
    HRESULT  hr = S_OK;



    BAIL_OUT_IF (!m_paddleCaptured, S_OK);

    m_paddleCaptured = false;

    ClipCursor (nullptr);

    if (GetCapture() == m_hwnd)
    {
        ReleaseCapture();
    }

    while (ShowCursor (TRUE) < 0)
    {
    }

    PushPaddleButton (0, false);
    PushPaddleButton (1, false);

    //  ...and the picture takes the height back -- windowed, where it gave any
    //  up. See StartPaddleCapture for why fullscreen is left alone.
    if (!m_renderer->m_d3dRenderer.IsFullscreen())
    {
        m_chrome->ReflowChromeForChangeBand();
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdatePaddleFromMouse
//
//  Maps one WM_MOUSEMOVE while paddle-captured: the motion relative to the
//  client center is scaled (s_kPaddleSweepInches of DPI-scaled travel =
//  full range) into the held paddle axes, then the cursor is snapped back
//  to center for unbounded relative motion. The zero-delta move our own
//  recenter generates is ignored.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::UpdatePaddleFromMouse (int xClient, int yClient)
{
    HRESULT  hr         = S_OK;
    RECT     client     = {};
    int      centerX    = 0;
    int      centerY    = 0;
    int      dx         = 0;
    int      dy         = 0;
    UINT     dpi        = 96;
    float    unitsPerPx = 0.0f;
    POINT    center     = {};



    BAIL_OUT_IF (!m_paddleCaptured, S_OK);

    GetClientRect (m_hwnd, &client);
    centerX = (client.right  - client.left) / 2;
    centerY = (client.bottom - client.top)  / 2;
    dx      = xClient - centerX;
    dy      = yClient - centerY;

    // The SetCursorPos recenter below re-enters here with a zero delta.
    BAIL_OUT_IF (dx == 0 && dy == 0, S_OK);

    dpi = GetDpiForWindow (m_hwnd);
    if (dpi == 0)
    {
        dpi = 96;
    }

    unitsPerPx    = s_kPaddleRange / (s_kPaddleSweepInches * (float) dpi);
    m_paddleAxisX = std::clamp (m_paddleAxisX + (float) dx * unitsPerPx, s_kPaddleMinF, s_kPaddleMaxF);
    m_paddleAxisY = std::clamp (m_paddleAxisY + (float) dy * unitsPerPx, s_kPaddleMinF, s_kPaddleMaxF);

    PushPaddlePosition();

    center.x = centerX;
    center.y = centerY;
    ClientToScreen (m_hwnd, &center);
    SetCursorPos (center.x, center.y);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PushPaddlePosition
//
//  Submits the held paddle axes to the game-port mixer as the mouse paddle's
//  contribution, keeping its buttons as they are.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::PushPaddlePosition()
{
    Byte  x = (Byte) (m_paddleAxisX + 0.5f);
    Byte  y = (Byte) (m_paddleAxisY + 0.5f);



    m_mousePaddleContribution.paddle[0] = x;
    m_mousePaddleContribution.paddle[1] = y;
    m_gamePortMixer.Submit (GamePortSource::MousePaddle, m_mousePaddleContribution);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PushPaddleButton
//
//  Submits a paddle fire button (0 or 1) to the game-port mixer as part of
//  the mouse paddle's contribution, keeping its axes as they are.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::PushPaddleButton (int index, bool pressed)
{
    constexpr int  kMouseButtonCount = 2;
    HRESULT        hr                = S_OK;



    CBRA (index >= 0 && index < kMouseButtonCount);

    m_mousePaddleContribution.buttons.set (static_cast<size_t> (index), pressed);
    m_gamePortMixer.Submit (GamePortSource::MousePaddle, m_mousePaddleContribution);

Error:
    return;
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
//    fire keys       X / Z are joystick buttons in joystick mode and were
//                    already handled as key transitions, so their characters
//                    must not type as well -- mirroring how the arrows are
//                    withheld from the latch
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

    // In joystick mode the X / Z keys are fire buttons (handled in OnKeyDown
    // / OnKeyUp), so swallow their WM_CHAR to keep the letters from also
    // typing into the //e keyboard latch -- mirroring how arrow keys are
    // withheld from the latch.
    bool  isFireKey = m_arrowsJoystick &&
                      (m_machine.GetRefs().iieSoftSwitches != nullptr ||
                       m_machine.GetRefs().gamePort != nullptr) &&
                      (ch == L'x' || ch == L'X' || ch == L'z' || ch == L'Z');

    // What survives all of the above is the guest's. `isRepeat` drops Windows
    // OS auto-repeat: the host repeat rate would flood $C000 and confuse
    // real-time games that poll it. A fresh press is latched once and
    // registered for the emulator's own authentic //e auto-repeat cadence
    // (driven in real time by AppleKeyboard::TickAutoRepeat, so the emulation
    // speed does not move it).
    bool  isGuestChar = m_machine.GetRefs().keyboard != nullptr &&
                        !isRepeat &&
                        !isFireKey;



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
