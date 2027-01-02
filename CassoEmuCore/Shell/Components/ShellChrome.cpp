#include "Pch.h"
#include "Shell/Components/ShellInput.h"

#include "Shell/Components/ShellChrome.h"
#include "Shell/EmulatorShell.h"
#include "Shell/ShellDebugger.h"
#include "Shell/Components/ShellRenderer.h"
#include "Shell/Components/ShellDeskScene.h"
#include "Ui/ThemeManager.h"
#include "Config/UserConfigStore.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/Components/ShellSerialCard.h"
#include "Shell/Components/ShellNetworkCard.h"
#include "Shell/DiskManager.h"
#include "Shell/Components/ShellTapeDeck.h"
#include "Shell/Components/ShellAudio.h"
#include "Shell/EmulatorShellInternal.h"
#include "Ui/Chrome/DriveWidget.h"
#include "Ui/Chrome/TapeDeckWidget.h"
#include "Shell/Input/ChromeFocusOrder.h"
#include "AssetBootstrap.h"
#include "Config/MonitorCatalog.h"
#include "Config/MachineInputPrefs.h"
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
#include "Shell/Layout/ChromeBandLayout.h"
#include "Shell/Layout/DriveRowLayout.h"
#include "Machines/Apple2/Common/AppleMouse.h"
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
#include "Ui/ThemeManager.h"
#include "Shell/DiskManager.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome
//
////////////////////////////////////////////////////////////////////////////////

ShellChrome::ShellChrome (EmulatorShell & shell)
    : m_shell (shell),
      m_status (shell)
{
    constexpr LONG  kWholeClient = 32767;



    m_driveTipArea.SetBounds (RECT { 0, 0, kWholeClient, kWholeClient });
    m_driveTipArea.SetTipFn  ([this] (POINT clientPx, DxuiTip & tip)
    {
        if (m_driveTipFn == nullptr || !m_driveTipFn (clientPx, tip))
        {
            return false;
        }

        m_driveTipText = tip.text;
        return true;
    });

    m_tipRoot.Adopt (m_driveTipArea);
    m_tipRoot.Adopt (m_toolbar);
    m_tipRoot.Adopt (m_status.GetBar());
    m_tipRoot.Adopt (m_switchBar);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ~ShellChrome
//
////////////////////////////////////////////////////////////////////////////////

ShellChrome::~ShellChrome() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  Window placement helpers
//
//  Geometry for the bottom command bar's occupants -- the drive widgets and
//  the joystick-mode button -- plus the window-size reconciliation that runs
//  once the frame has materialized.
//
//  Desk-scene zoom is applied by folding the scene scale into the EFFECTIVE
//  DPI rather than by scaling rects afterwards. Widget geometry, fonts, and
//  the inter-widget gaps then zoom together for free, because every one of
//  them already derives from DPI.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::LayoutDriveWidgetsInCommandBar (
    std::array<DriveWidget, DiskBayTable::kDriveCount>  & driveChrome,
    int                           bottomInsetPx,
    int                           clientW,
    int                           clientH,
    float                         sceneScale,
    int                           visibleCount)
{
    int            commandBarTop = 0;
    int            bottomGap     = 0;
    int            y             = 0;
    size_t         i             = 0;
    DxuiDpiScaler  scaler;
    FlatDriveRow   row;
    int            rowH          = 0;



    // Desk-scene zoom: the drives scale with the monitor. The panel zooms
    // them by the scene's scale, so widget geometry, fonts, and the inter-
    // widget gaps all zoom together.
    m_driveWidgetPanel.SetZoom (sceneScale);
    scaler = m_shell.m_scaler.Zoomed (sceneScale);

    commandBarTop = std::max (0, clientH - bottomInsetPx);
    row           = MeasureFlatDriveRow (clientW, scaler, visibleCount);

    // Anchor the widget to the bottom so the margin between the
    // basename label and the window edge mirrors the gap between
    // the drive body and the label (s_kLabelStripGapPx, scaled).
    //
    // The row is as tall as its tallest member, and every member hangs from
    // its top, so the drives line up with the recorder rather than with the
    // band's bottom edge.
    bottomGap = scaler.ToPx (s_kLabelBottomGapDp);
    rowH      = std::max (row.widgetH, row.tapeH);
    y         = std::max (commandBarTop, clientH - rowH - bottomGap);

    for (i = 0; i < driveChrome.size(); i++)
    {
        int   widgetX      = DriveRowLayout::ComputeWidgetX (row.x, static_cast<int> (i), row.widgetW, row.gap);
        RECT  widgetAnchor = { widgetX, y, widgetX, y };

        // Visible again: the desk scene turns these off rather than just
        // collapsing them, and this is the one path that brings the flat
        // widgets back, so it is where they earn their visibility. A drive
        // past visibleCount, such as a //c's disconnected external drive,
        // stays off: the render thread paints them, so showing it and hiding
        // it again after this drew it in some frames.
        if ((int) i < row.visibleCount)
        {
            driveChrome[i].SetVisible (true);
            driveChrome[i].Layout (widgetAnchor, scaler);
        }
        else
        {
            driveChrome[i].SetVisible (false);
            driveChrome[i].Hide();
        }
    }

    // SyncTapeChrome lays the recorder out every frame from this anchor.
    if (row.showTape)
    {
        int  tapeX = DriveRowLayout::ComputeWidgetX (row.x, row.visibleCount, row.widgetW, row.gap);

        m_shell.m_tapeDeck->SetAnchor ({ tapeX, y, tapeX, y }, scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::MeasureFlatDriveRow
//
//  Where the flat drive row goes across the window. The sizes are measured on
//  scratch widgets, since the render thread paints the live ones.
//
////////////////////////////////////////////////////////////////////////////////

ShellChrome::FlatDriveRow ShellChrome::MeasureFlatDriveRow (
    int                    clientW,
    const DxuiDpiScaler  & scaler,
    int                    visibleCount) const
{
    FlatDriveRow    row;
    DriveWidget     sizer;
    TapeDeckWidget  tapeSizer;
    RECT            probe     = {};
    RECT            tapeProbe = {};



    row.gap = scaler.ToPx (s_kCompactDriveWidgetGapDp);

    sizer.Layout (RECT {}, scaler);
    probe       = sizer.GetOuterRect();
    row.widgetW = probe.right  - probe.left;
    row.widgetH = probe.bottom - probe.top;

    // Centered on the VISIBLE drives, not on the array. A //c with its external
    // drive unconnected lays out both and hides the second right after this,
    // so centering on two put the single visible drive left of center by half
    // a widget and a gap.
    row.visibleCount = std::clamp (visibleCount, 1, static_cast<int> (std::tuple_size_v<std::array<DriveWidget, 2>>));
    row.x            = DriveRowLayout::ComputeRowOriginX (clientW, row.widgetW, row.gap, row.visibleCount);

    // The recorder is added to the row, to the right of the drives, and the
    // row is centered as one unit with it. Measured at this DPI like the drives.
    row.showTape = m_shell.m_tapeDeck->IsTapeRecorderShown();

    if (row.showTape)
    {
        tapeSizer.Layout (RECT {}, scaler);
        tapeProbe = tapeSizer.GetOuterRect();
        row.tapeW = tapeProbe.right  - tapeProbe.left;
        row.tapeH = tapeProbe.bottom - tapeProbe.top;
        row.x     = std::max (0, row.x - (row.gap + row.tapeW) / 2);
    }

    // A LONE drive is centered on the disk name and head bar, not on the whole
    // widget. The "DRIVE 1" caption is to the left of them, so centering the
    // outer box put the name and bar half a caption column right of center.
    // The offset is measured off the widget, so it follows the caption
    // column's width. Two drives are centered as a pair.
    if (!row.showTape)
    {
        int  captionLead = sizer.GetBodyRect().left - probe.left;

        row.x = DriveRowLayout::ApplyLoneDriveCaptionOffset (row.x, captionLead, row.visibleCount);
    }

    return row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::SetChromeHiddenForFullscreenScene
//
//  Visibility, not bounds: the adopted chrome controls paint from their own
//  cached layouts, so an empty rect is not a reliable hidden state --
//  SetVisible is. The host caption gets its explicit switch. Symmetric: the
//  windowed layout path calls this with `hidden = false` every pass, so
//  leaving fullscreen restores everything.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::SetChromeHiddenForFullscreenScene (bool hidden)
{
    bool  flatShown = !hidden && (!m_shell.DeskSceneActive() || m_shell.m_scene->AreDrivesOnBar()) &&
                      (!m_shell.AreDrivesOnStrip() || m_shell.m_scene->IsStripShowing());



    // A borderless-fullscreen window fills the monitor and has nothing to
    // resize TO: its edges ARE the screen's, and leaving the resize borders
    // armed lets a drag at a corner pull the picture down to a fraction of
    // the screen with no caption left to put it right with.
    m_shell.m_host->SetResizable (!hidden);

    m_shell.m_host->SetCaptionVisible (!hidden);
    m_mainMenu.SetVisible (!hidden);
    // The menu bar and toolbar come back on their own in fullscreen, summoned
    // by the top edge -- so hiding the chrome parks them and
    // TickFullscreenTopChrome owns them from there.
    m_toolbar.SetVisible (!hidden);

    if (hidden)
    {
        m_fsTopChromeShown  = false;
        m_fsTopChromeLeftMs = 0;
    }

    // The band surface only exists for the 2D chrome; under the desk scene
    // the drives paint from the scene and the band would read as a leftover
    // bar along the window's bottom edge.
    // With auto-hide on, they stay hidden after fullscreen too, and reappear on
    // the strip when the pointer is at the bottom edge. While the strip is up,
    // they stay visible through a resize, and the strip's next frame places them.
    m_driveBandSurface.SetVisible (flatShown);
    m_switchBar.SetVisible (!hidden);

    if (hidden)
    {
        HideDriveBar();
    }

    // Leaving fullscreen must not hand the flat widgets back to a scene that
    // has already retired them.
    for (size_t drive = 0; drive < m_shell.m_disks->GetDriveChrome().size(); drive++)
    {
        m_shell.m_disks->GetDriveChrome()[drive].SetVisible (flatShown && (drive == 0 || (int) drive < m_shell.m_disks->GetShownDriveCount()));
    }

    if (hidden)
    {
        m_shell.m_disks->HideDriveWidgets();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MirroredSlideStart
//
//  A slide start time that PRESERVES the current position when the direction
//  reverses: a band caught half-way out and sent back should leave from where
//  it is, not jump to the far end and crawl. The elapsed time is mirrored
//  about the animation length, which is the same trick the drive strip's FSM
//  plays on itself.
//
////////////////////////////////////////////////////////////////////////////////

static int64_t MirroredSlideStart (int64_t nowMs, int64_t animStartMs)
{
    int64_t  elapsed = nowMs - animStartMs;



    if (elapsed >= FullscreenStripState::kSlideMs)
    {
        return nowMs;
    }

    return nowMs - (FullscreenStripState::kSlideMs - elapsed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::TickFullscreenTopChrome
//
//  The menu bar and the command toolbar on the same bargain the drive strip
//  has at the bottom: the pointer at the top edge slides them down, leaving
//  slides them away. They travel as one band, menu above toolbar, in the
//  order the windowed chrome stacks them.
//
//  Laid out here rather than by the chrome dock, because in fullscreen there
//  are no bands -- the scene owns the whole client, and this is an overlay
//  across its top rather than a strip the viewport makes room for.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::TickFullscreenTopChrome()
{
    RECT     client    = {};
    POINT    cursor    = {};
    int      menuH     = 0;
    int      toolbarH  = 0;
    int      bandH     = 0;
    bool     want      = false;
    int64_t  nowMs     = 0;



    if (!m_shell.m_renderer->GetD3D().IsFullscreen() || m_shell.m_hwnd == nullptr || !GetClientRect (m_shell.m_hwnd, &client))
    {
        if (m_fsTopChromeShown)
        {
            m_fsTopChromeShown = false;
            m_mainMenu.SetVisible (false);
            m_toolbar.SetVisible  (false);
        }

        return;
    }

    nowMs = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                std::chrono::steady_clock::now().time_since_epoch()).count();

    m_toolbar.PlanForWidth (client.right - client.left, m_shell.m_scaler);
    menuH    = DxuiMenuBar::GetStripHeightPx (m_shell.m_scaler.GetDpi());
    toolbarH = m_shell.m_scaler.ToPx (m_toolbar.GetBandDp());
    bandH    = menuH + toolbarH;

    if (m_shell.TryGetHoverPoint (cursor) && PtInRect (&client, cursor))
    {
        // The edge zone summons; the whole band holds it open, so the
        // pointer can travel down onto the buttons without dismissing them.
        want = m_fsTopChromeShown ? (cursor.y <= bandH)
                                  : (cursor.y <= m_shell.m_scaler.ToPx (s_kStripEdgeZoneDp));
    }

    // An open menu keeps the band up regardless of where the pointer
    // wandered to reach the dropdown's items, which hang below it.
    want = want || m_mainMenu.IsOpen();

    if (want)
    {
        m_fsTopChromeLeftMs = 0;
    }
    else if (m_fsTopChromeShown && m_fsTopChromeLeftMs == 0)
    {
        m_fsTopChromeLeftMs = nowMs;
    }

    if (!want && m_fsTopChromeShown &&
        nowMs - m_fsTopChromeLeftMs >= FullscreenStripState::kAutoHideGraceMs)
    {
        m_fsTopChromeShown  = false;
        m_fsTopChromeAnimMs = MirroredSlideStart (nowMs, m_fsTopChromeAnimMs);
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
    }
    else if (want && !m_fsTopChromeShown)
    {
        m_fsTopChromeShown  = true;
        m_fsTopChromeAnimMs = MirroredSlideStart (nowMs, m_fsTopChromeAnimMs);
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
    }

    // The band SLIDES: it hangs off the top by the part of itself that has
    // not arrived, so it enters and leaves the way the drive strip does
    // rather than blinking into place. Reversing mid-slide keeps the current
    // position (see MirroredSlideStart) instead of snapping to the far end.
    {
        float  t        = std::clamp ((float) (nowMs - m_fsTopChromeAnimMs) /
                                      (float) FullscreenStripState::kSlideMs, 0.0f, 1.0f);
        float  progress = m_fsTopChromeShown ? t : 1.0f - t;
        int    top      = client.top - (int) ((1.0f - progress) * (float) bandH);

        if (progress <= 0.0f)
        {
            m_mainMenu.SetVisible (false);
            m_toolbar.SetVisible  (false);
            return;
        }

        m_mainMenu.Layout     (RECT{ client.left, top, client.right, top + menuH }, m_shell.m_scaler);
        m_mainMenu.SetVisible (true);

        m_toolbar.Layout     (RECT{ client.left, top + menuH, client.right, top + bandH }, m_shell.m_scaler);
        m_toolbar.SetVisible (true);

        if (t < 1.0f)
        {
            m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateViewportLayout
//
//  Computes the Apple ][ viewport rectangle from the current client
//  width / height via the chrome-band DxuiDockLayout (top + bottom
//  insets), then invokes DxuiViewport::Layout on the host root panel's
//  viewport child. The viewport's bounds-changed callback fires when
//  the rectangle differs from the last value reported, forwarding
//  the new rect to D3DRenderer::SetTargetBounds via
//  OnViewportBoundsChanged.
//
//  Skipped silently when the viewport has not yet been wired (early
//  init paths, or when the host root panel was torn down).
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::UpdateViewportLayout (int widthPx, int heightPx)
{
    HRESULT  hr           = S_OK;
    RECT     center       = {};
    RECT     viewportRect = {};



    BAIL_OUT_IF (m_shell.m_viewport == nullptr, S_OK);

    // 3D desk scene (spec 018): the composition is computed for the center
    // rect (drives included -- they are scene objects now), the viewport
    // (the CRT target) becomes the projected glass rect, and the bottom band
    // collapses to the joystick row via SyncChromeBands' scene branch. The
    // settle loop is retained for the band's dock feedback.
    if (m_shell.CrtMonitorActive() && m_shell.m_renderer->GetD3D().IsFullscreen())
    {
        // Fullscreen presentation (FR-014): the glass fills the monitor with
        // a straight-on camera, every chrome band hidden -- the whole client
        // is the scene. The drive overlay strip presents the drives.
        HRESULT               hrLayout = S_OK;
        DeskSceneComposition  comp;
        RECT                  full     = { 0, 0, widthPx, heightPx };

        // The drives slide up in front of the glass, as on the windowed desk.
        hrLayout = DeskSceneLayout::ComputeGlassFill (full, m_shell.m_scaler.GetDpi(),
                                                      kFramebufferWidth, kFramebufferHeight,
                                                      m_shell.m_scene->GetScene().Metrics(), comp,
                                                      m_shell.m_scene->DeskSceneDriveCount(), m_deskSlideProgress,
                                                      GetDeskSlideClearPx(), m_dockHover);
        BAIL_OUT_IF (hrLayout != S_OK, S_OK);

        m_deskSlideBox = full;

        m_shell.m_scene->GetScene().SetComposition (comp);
        m_chromeSceneScale = comp.sceneScale * s_kDeskDriveScale;
        viewportRect       = full;

        m_shell.m_scene->SyncSceneDriveChrome();
    }
    else if (m_shell.CrtMonitorActive())
    {
        // The basename strip under the drive row is chrome, not scene, so the
        // composition is solved into a center rect short by its height and
        // the labels hang in what is left.
        //
        // A drive's label has two rows, its disk's name and its caption.
        // With no drive on the desk, there are no labels to make room for.
        //
        // With auto-hide on, the camera frames the monitor alone and the
        // drives and the recorder rise onto the desk in front of it, as far
        // as the slide has brought them.
        bool              sliding      = m_shell.IsDeskSlideActive();
        int               driveCount   = m_shell.m_scene->DeskSceneDriveCount();
        DeskSceneMetrics  metrics      = m_shell.m_scene->GetScene().Metrics();
        int               labelStripPx = GetDeskLabelStripPx();

        for (int pass = 0; pass < s_kSceneScaleSettlePasses; pass++)
        {
            HRESULT               hrLayout = S_OK;
            DeskSceneComposition  comp;
            RECT                  sceneBox = {};

            center            = ComputeViewportRect (widthPx, heightPx);
            sceneBox          = center;
            sceneBox.bottom   = std::max (center.top, center.bottom - labelStripPx);

            if (sliding)
            {
                hrLayout = DeskSceneLayout::ComputeSliding (sceneBox, m_shell.m_scaler.GetDpi(), driveCount, metrics,
                                                            m_deskSlideProgress, GetDeskSlideClearPx(), comp,
                                                            m_shell.m_scene->GetView(), m_dockHover);
            }
            else
            {
                hrLayout = DeskSceneLayout::Compute (sceneBox, m_shell.m_scaler.GetDpi(), driveCount,
                                                     metrics, comp,
                                                     m_shell.m_scaler.ToPx (s_kSceneDriveGapDp + s_kStripEdgeZoneDp),
                                                     m_shell.m_scene->GetView());
            }

            BAIL_OUT_IF (hrLayout != S_OK, S_OK);

            m_deskSlideBox = sceneBox;

            m_shell.m_scene->GetScene().SetComposition (comp);
            m_chromeSceneScale = comp.sceneScale * s_kDeskDriveScale;

        }

        viewportRect = m_shell.m_scene->GetScene().Composition().glassRectPx;

        m_shell.m_scene->SyncSceneDriveChrome();
    }
    else if (m_shell.DeskSceneActive() && m_shell.m_renderer->GetD3D().IsFullscreen())
    {
        // Monitor opted out, fullscreen: still the immersive presentation --
        // every chrome band hidden and the picture filling the client (the
        // renderer letterboxes inside the target bounds), just without the
        // curved glass. The drives come from the overlay strip exactly as
        // they do with the monitor on, so the main composition holds nothing.
        m_chromeSceneScale = 1.0f;
        viewportRect       = { 0, 0, widthPx, heightPx };

        m_shell.m_scene->GetScene().SetComposition (DeskSceneComposition{});

        m_shell.m_scene->SyncSceneDriveChrome();
    }
    else if (m_shell.DeskSceneActive())
    {
        // Monitor opted out: the picture goes back on a flat rect at classic
        // sizes, but the drives are NOT optional -- they compose as a 3D row
        // in the bottom band, through the same drives-only solve (its own
        // contained camera over the band, so FR-016 still holds within it)
        // the fullscreen overlay strip uses. The band keeps its classic
        // thickness, so the window geometry matches the flat chrome it
        // replaces.
        DeskSceneComposition  comp;
        RECT                  band     = {};
        RECT                  driveRow = {};
        bool                  composed = false;
        int                   pad      = m_shell.m_scaler.ToPx (s_kSceneDriveRowPadDp);

        m_chromeSceneScale = 1.0f;
        center             = ComputeViewportRect (widthPx, heightPx);
        viewportRect       = center;

        // The drive bar's row is at the bottom of the band, under the drives.
        band         = m_driveBand.GetBounds();
        band.bottom -= m_shell.m_scaler.ToPx (m_driveBarRowDp);
        driveRow = { pad, band.top + pad / 2, widthPx - pad,
                     std::max (band.bottom - pad - m_shell.m_scaler.ToPx (s_kSceneDriveLabelStripDp +
                                                                          s_kSceneDriveLabelGapDp),
                                       (LONG) band.top) };

        // A machine with no Disk ][ controller composes no row at all, and a
        // band too small to solve leaves the scene empty rather than stale.
        // With auto-hide on, the band is gone and the strip has the drives.
        //
        // The band has no desk under it, so the fit omits the shadow margin
        // in front of the drives.
        if (m_shell.m_scene->HasDriveRow() && !m_shell.AreDrivesOnStrip())
        {
            DeskSceneMetrics  bandMetrics = m_shell.m_scene->GetScene().Metrics();



            bandMetrics.drivePadDepthMm = 0.0f;

            composed = DeskSceneLayout::ComputeStrip (driveRow, m_shell.m_scaler.GetDpi(), m_shell.m_scene->DeskSceneDriveCount(),
                                                      bandMetrics, comp,
                                                      DeskSceneLayout::kDriveBandGazeDownRad) == S_OK;
        }

        m_shell.m_scene->GetScene().SetComposition (composed ? comp : DeskSceneComposition{});

        m_shell.m_scene->SyncSceneDriveChrome();
    }
    else if (m_shell.m_renderer->GetD3D().IsFullscreen())
    {
        // No scene, fullscreen: the same bargain the desk scene makes. Every
        // chrome band is hidden, the picture fills the client (the renderer
        // letterboxes inside the target bounds), and the drives come back as
        // the flat widgets riding the overlay strip.
        m_chromeSceneScale = 1.0f;
        viewportRect       = { 0, 0, widthPx, heightPx };
    }
    else
    {
        // No scene at all (compact theme, or the models never loaded): the
        // bare display fills the center at classic sizes over the 2D drive
        // band.
        //
        // The compass has to be put away HERE. Every other arm reaches it
        // through SyncSceneDriveChrome, which this one has no reason to call,
        // so switching from a skeuo theme to a compact one left the arrows
        // painted over the flat display -- a control for turning a scene that
        // is no longer on screen.
        m_chromeSceneScale = 1.0f;
        center             = ComputeViewportRect (widthPx, heightPx);
        viewportRect       = center;

        // No drive is in the scene. The composition is emptied, so the drop
        // targets are the drive bar's slots and not the desk theme's drives
        // from before a theme switch.
        m_shell.m_scene->GetScene().SetComposition (DeskSceneComposition {});
        m_shell.m_scene->LayoutSceneCompass();
    }

    // Windowed, the strip rises from the bottom of the center band, so it
    // covers the picture, and the //c switch strip under it stays in view.
    // A 2D theme has no center band, so its strip ends at the top of the
    // switch strip, or at the client's bottom on a machine without one.
    // Fullscreen, it ends at the top of the status bar, which is along the
    // bottom edge as it is in a window.
    m_driveStripAreaPx = m_shell.m_renderer->GetD3D().IsFullscreen() ? RECT { 0, 0, widthPx, heightPx - GetFullscreenStatusPx() }
                                                                     : m_centerBand.GetBounds();

    if (IsRectEmpty (&m_driveStripAreaPx))
    {
        RECT  switches = m_switchBand.GetBounds();

        m_driveStripAreaPx = { 0, 0, widthPx, (switches.bottom > switches.top) ? (int) switches.top : heightPx };
    }

    m_stripContentBottomPx = viewportRect.bottom;

    UpdateDeskSlideCover (m_shell.IsDeskSlideActive() ? m_shell.m_scene->GetScene().Composition() : DeskSceneComposition {});

    m_shell.m_viewport->Layout (viewportRect, m_shell.m_scaler);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::ComposeDeskSlide
//
//  One frame of the desk's slide: re-solves the composition at `progress`
//  inside the scene box the last layout used and pushes it to the scene. The
//  camera ignores the devices, so only the drives and the recorder move.
//
//  It also updates m_deskSlideCoverPx, the screen rect of the devices and
//  their labels. While the pointer is in that rect, the slide stays up.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::ComposeDeskSlide (float progress)
{
    HRESULT  hr = S_OK;



    BAIL_OUT_IF (!m_shell.IsDeskSlideActive() || progress == m_deskSlideProgress, S_OK);

    m_deskSlideProgress = progress;

    RecomposeDeskSlide();

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::RecomposeDeskSlide
//
//  Re-solves the slide at its progress and the dock's magnification inside
//  the scene box the last layout used, and pushes it to the scene.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::RecomposeDeskSlide()
{
    HRESULT                hr     = S_OK;
    DeskSceneComposition   comp;



    BAIL_OUT_IF (m_deskSlideBox.right <= m_deskSlideBox.left, S_OK);

    hr = ComposeSlideScene (m_deskSlideProgress, m_dockHover, comp);
    BAIL_OUT_IF (hr != S_OK, S_OK);

    m_shell.m_scene->GetScene().SetComposition (comp);
    m_shell.m_scene->SyncSceneDriveChrome();

    UpdateDeskSlideCover (comp);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::ComposeSlideScene
//
//  The desk with its devices risen by `progress`, in the scene box the last
//  layout used. S_FALSE, from the layout, for an empty box.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellChrome::ComposeSlideScene (float progress, const DeskDockHover & dock, DeskSceneComposition & comp) const
{
    HRESULT  hr = S_OK;



    if (m_shell.m_renderer->GetD3D().IsFullscreen())
    {
        hr = DeskSceneLayout::ComputeGlassFill (m_deskSlideBox, m_shell.m_scaler.GetDpi(), kFramebufferWidth, kFramebufferHeight,
                                                m_shell.m_scene->GetScene().Metrics(), comp,
                                                m_shell.m_scene->DeskSceneDriveCount(), progress, GetDeskSlideClearPx(), dock);
    }
    else
    {
        hr = DeskSceneLayout::ComputeSliding (m_deskSlideBox, m_shell.m_scaler.GetDpi(), m_shell.m_scene->DeskSceneDriveCount(),
                                              m_shell.m_scene->GetScene().Metrics(), progress, GetDeskSlideClearPx(), comp,
                                              m_shell.m_scene->GetView(), dock);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::ComposeStripScene
//
//  The strip's row of drives in its band, above the drive bar's part of it.
//  With every drive on the drive bar, there is no row to compose, and `comp`
//  is left empty.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::ComposeStripScene (const RECT & stripRect, int driveBarPx, const DeskDockHover & dock, DeskSceneComposition & comp) const
{
    HRESULT  hr         = S_OK;
    RECT     area       = GetDriveStripAreaPx();
    RECT     driveRow   = stripRect;
    int      headroomPx = 0;



    comp = {};

    // The drives get the band LESS the name strip, the way the windowed drive
    // band reserves it: the disk's name and padlock are drawn under the drive
    // here too, and a row composed into the whole band would put them off the
    // screen's edge. The recorder has a second row, the counter under the tape
    // name, so it needs one more strip.
    driveRow.bottom -= driveBarPx + m_shell.m_scaler.ToPx (s_kSceneDriveLabelStripDp + s_kSceneDriveLabelGapDp);

    if (m_shell.m_scene->GetScene().HasRecorder() && m_shell.m_tapeDeck->IsRecorderOnDesk())
    {
        driveRow.bottom -= m_shell.m_scaler.ToPx (s_kSceneDriveLabelStripDp);
    }

    // The drive band's calibrated look-down, not the desk's near-level
    // default: the drives' tops are visible at the band angle, and the
    // fullscreen strip is the same drives-only row as the windowed band.
    if (m_shell.m_scene->HasDriveRow())
    {
        headroomPx = std::clamp ((int) (driveRow.top - area.top), 0, (int) (driveRow.bottom - driveRow.top));

        hr = DeskSceneLayout::ComputeStrip (driveRow, m_shell.m_scaler.GetDpi(), m_shell.m_scene->DeskSceneDriveCount(),
                                            m_shell.m_scene->GetScene().Metrics(), comp,
                                            DeskSceneLayout::kDriveBandGazeDownRad, headroomPx, dock);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::UpdateDockHover
//
//  The magnification grows over s_kDockEaseMs once the drives are fully up and
//  the pointer is over them, or one of the dock's devices has the keyboard
//  focus. It shrinks back over the same time afterward, about the last place
//  so the row settles where it was. The pointer on the drives overrides the
//  focus. PlaceStripSlide composes the strip on every frame, so only the
//  desk's dock is composed again here.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellChrome::UpdateDockHover (POINT cursor, bool isOverDock, float slideProgress, int64_t nowMs)
{
    DeskDockHover  next      = m_dockHover;
    POINT          at        = cursor;
    bool           isNear    = false;
    bool           isChanged = false;



    isNear = (isOverDock || (m_shell.IsDeskSlideActive() && TryGetFocusedDockPoint (at))) && slideProgress >= 1.0f;

    m_dockFade.SetNear (isNear, nowMs);

    if (isNear)
    {
        next.pointerPx = (float) at.x;
    }

    next.strength = m_dockFade.GetStrength (nowMs);

    isChanged = next.pointerPx != m_dockHover.pointerPx || next.strength != m_dockHover.strength;

    if (isChanged)
    {
        m_dockHover = next;

        if (m_shell.IsDeskSlideActive())
        {
            RecomposeDeskSlide();
        }
    }

    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::GetDeskLabelStripPx
//
//  The room under the desk for the drives' labels: a disk name row, a caption
//  row and their gap. None with no drive on the desk, none beside an Apple
//  ///'s keyboard, and none with auto-hide on, where the labels are drawn in
//  the scene.
//
////////////////////////////////////////////////////////////////////////////////

int ShellChrome::GetDeskLabelStripPx() const
{
    bool  hasLabels = DeskSceneLayout::HasLabelsUnderDesk (m_shell.m_scene->GetScene().Metrics(), m_shell.m_scene->DeskSceneDriveCount());



    return (hasLabels && !m_shell.IsDeskSlideActive()) ? m_shell.m_scaler.ToPx (s_kSceneDriveLabelStripDp * 2 + s_kSceneDriveLabelGapDp) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::TryGetFocusedDockPoint
//
//  Where the pointer would be to magnify the docked recorder when it has the
//  keyboard focus: the middle of its bounds in the row at rest.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellChrome::TryGetFocusedDockPoint (POINT & outPoint) const
{
    HRESULT               hr    = S_OK;
    DeskSceneComposition  comp;
    ChromeFocusOrder      order = m_shell.GetChromeFocusOrder();
    int                   stop  = m_shell.m_chromeFocusIndex;
    bool                  found = false;
    RECT                  rect  = {};



    BAIL_OUT_IF (!order.IsTape (stop), S_OK);

    hr = ComposeSlideScene (1.0f, DeskDockHover {}, comp);
    IGNORE_RETURN_VALUE (hr, S_OK);

    if (comp.hasRecorder != 0)
    {
        rect = comp.recorderRectPx;
    }

    found = rect.right > rect.left;

    if (found)
    {
        outPoint = { (rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2 };
    }

Error:
    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::GetDeskSlideClearPx
//
//  How far above the bottom of the scene box the sliding devices stop: clear
//  of the drive bar when it has drives or the recorder, and in fullscreen of
//  the status bar, which is over the scene and rises with them. Each drive's
//  disk label is on its front, so only the recorder, with its tape label and
//  counter under it, needs label rows there.
//
////////////////////////////////////////////////////////////////////////////////

int ShellChrome::GetDeskSlideClearPx() const
{
    int  clearPx = m_shell.m_scaler.ToPx (2 * s_kSceneDriveLabelGapDp) + GetDriveBarClearPx();



    if (m_shell.m_scene->GetScene().HasRecorder() && m_shell.m_tapeDeck->IsRecorderOnDesk())
    {
        clearPx += m_shell.m_scaler.ToPx (2 * s_kSceneDriveLabelStripDp);
    }

    if (m_shell.m_renderer->GetD3D().IsFullscreen())
    {
        clearPx += GetFullscreenStatusPx();
    }

    return clearPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::GetDriveBarClearPx
//
//  The room the drive bar takes under the sliding devices. The bar is laid out
//  only while something is on it, so its last height is stale once it empties.
//
////////////////////////////////////////////////////////////////////////////////

int ShellChrome::GetDriveBarClearPx() const
{
    return m_shell.m_scene->AreDrivesOnBar() ? m_driveBarSlideHeightPx : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::GetDriveBarSlideForDesk
//
//  Reads the composition ComposeDeskSlide made for this progress, so call it
//  after that. The bar stays as far under the drives as it is once both are
//  up.
//
////////////////////////////////////////////////////////////////////////////////

float ShellChrome::GetDriveBarSlideForDesk (float deskProgress) const
{
    return DeskSceneLayout::GetBarShareUnderDevices (m_shell.m_scene->GetScene().Composition(), m_deskSlideBox.bottom,
                                                     GetDeskSlideClearPx() - GetDriveBarClearPx(),
                                                     GetDriveBarClearPx(), deskProgress);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::UpdateDeskSlideCover
//
//  Updates the two zones the desk's slide reacts to.
//
//  The cover (the devices stay up while the pointer is in it) spans
//  the picture area's width from a margin above the top of the devices'
//  front faces down to the area's bottom. Their lids, running back into the
//  scene, are left out. Empty while the devices are out of the composition.
//
//  The reveal zone, which brings them up, is one inch tall at the area's
//  bottom. When the space between the bottom of the monitor's frame and the
//  area's bottom is more than two inches, it is the bottom half of that
//  space. Without a monitor frame (no 3D monitor), the display's bottom
//  stands in for the frame's.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::UpdateDeskSlideCover (const DeskSceneComposition & comp)
{
    constexpr int  kStayMarginDp = 24;
    RECT           cover         = {};
    LONG           frontTopPx    = 0;
    bool           hasFrame      = comp.monitorRectPx.bottom > comp.monitorRectPx.top;
    LONG           contentBottom = hasFrame ? comp.monitorRectPx.bottom : m_stripContentBottomPx;



    if (DeskSceneLayout::GetSlideFrontTopPx (comp, m_shell.m_scene->GetScene().Metrics(), frontTopPx))
    {
        cover = RECT { m_driveStripAreaPx.left, frontTopPx - m_shell.m_scaler.ToPx (kStayMarginDp),
                       m_driveStripAreaPx.right, m_driveStripAreaPx.bottom };
    }

    m_deskSlideCoverPx = cover;

    m_deskSlideRevealTopPx = FullscreenStripState::GetRevealTopPx (m_driveStripAreaPx.top, m_driveStripAreaPx.bottom,
                                                                   contentBottom, m_shell.m_scaler.GetDpi());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::SyncChromeBands
//
//  Stamps each chrome band's GetBounds() height with its current DPI-scaled
//  pixel thickness so DxuiDockLayout reads the right slab extents. Only
//  the docked axis (height, for the Top/Bottom bands) is meaningful; the
//  bands are never painted.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::SyncChromeBands()
{
    ChromeBandInputs     inputs;
    ChromeBandHeightsPx  px;



    // Which bands exist, and how tall, is ChromeBandLayout's to decide from
    // what the machine has and how it is shown; this reads those facts off
    // the shell and stamps the answers onto the bands' docked heights.
    inputs.hasDiskController   = m_shell.GetChromeFacts().hasDiskController;
    inputs.crtMonitorActive    = m_shell.CrtMonitorActive();
    inputs.drivesOnStrip       = m_shell.AreDrivesAutoHidden();
    inputs.drivesOnBar         = m_shell.m_scene->AreDrivesOnBar();
    inputs.hasDriveRow         = m_shell.DeskSceneActive() && !m_shell.CrtMonitorActive() && m_shell.m_scene->HasDriveRow();
    inputs.hasCaseSwitches     = m_shell.IsSwitchBarShown();
    inputs.driveBarThicknessDp = m_driveBarThicknessDp;
    inputs.dockRecorderDp      = GetDockRecorderDp();
    inputs.chromeSceneScale    = m_chromeSceneScale;
    inputs.driveBarZoom        = GetDriveBarZoom() * s_kDriveBarBaseScale;
    inputs.toolbarBandDp       = m_toolbar.GetBandDp();
    inputs.showStatusBar       = m_status.IsDocked();
    inputs.statusBandDp        = m_status.GetBar().GetBandDp();

    // Measured against the CLIENT width, which is what the band will be given.
    // Measuring against the viewport is what put the text off the edge: the
    // picture keeps its own aspect and can be wider than the window.
    inputs.changeBandPx        = m_shell.m_disks->GetChangeBandThicknessPx (m_lastClientWidthPx)
                               + m_shell.m_serialCard->GetBandThicknessPx (m_lastClientWidthPx)
                               + m_shell.m_networkCard->GetBandThicknessPx (m_lastClientWidthPx);
    inputs.captureBandPx       = m_captureBar.GetCaptureBandThicknessPx (m_lastClientWidthPx);

    px              = ChromeBandLayout::Compute (inputs, m_shell.m_scaler);
    m_driveBarRowDp = inputs.drivesOnBar ? ChromeBandLayout::GetDriveBarRowDp (inputs) : 0;

    m_titleBand.SetBounds   (RECT{ 0, 0, 0, px.title });
    m_navBand.SetBounds     (RECT{ 0, 0, 0, px.nav });
    m_toolbarBand.SetBounds (RECT{ 0, 0, 0, px.toolbar });
    m_changeBand.SetBounds  (RECT{ 0, 0, 0, px.change });
    m_standInBand.SetBounds (RECT{ 0, 0, 0, px.capture });
    m_driveBand.SetBounds   (RECT{ 0, 0, 0, px.drive });
    m_switchBand.SetBounds  (RECT{ 0, 0, 0, px.switches });
    m_status.GetBand().SetBounds (RECT{ 0, 0, 0, px.status });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::CollectDockedBands
//
//  Every band that peels an edge off the client area before the emulator
//  viewport gets what is left.
//
//  Both directions read this: the pass that docks them, and the inverse that
//  works out which client size leaves a given viewport. They used to carry a
//  copy each, and the copies disagreed -- the inverse was missing the two
//  notice bands, so with either notice up, every size it answered was short
//  by that notice's height and the viewport it exists to preserve shrank by
//  exactly that much.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::CollectDockedBands (IDxuiControl * (& outBands)[kDockedBandCount])
{
    IDxuiControl *  bottomBands[ChromeBandLayout::kBottomBandCount] = {};



    outBands[0] = &m_titleBand;
    outBands[1] = &m_navBand;
    outBands[2] = &m_toolbarBand;
    outBands[3] = &m_changeBand;
    outBands[4] = &m_standInBand;

    ChromeBandLayout::GetBottomBands (m_status.GetBand(), m_switchBand, m_driveBand, bottomBands);
    std::copy (std::begin (bottomBands), std::end (bottomBands), &outBands[5]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::ComputeViewportRect
//
//  Docks the chrome bands (title + nav on top, drive on the bottom)
//  around a Fill center over the client rect and returns the center
//  (emulator viewport) rect the dock leaves in the middle.
//
////////////////////////////////////////////////////////////////////////////////

RECT ShellChrome::ComputeViewportRect (int widthPx, int heightPx)
{
    //  The edge bands plus the fill they surround. One list, shared with
    //  GetClientSizeForCenterPx, so the inverse cannot fall out of step with
    //  this pass.
    IDxuiControl *  docked[kDockedBandCount]    = {};
    IDxuiControl *  kids[kDockedBandCount + 1] = {};



    CollectDockedBands (docked);
    std::copy (std::begin (docked), std::end (docked), std::begin (kids));
    kids[kDockedBandCount] = &m_centerBand;



    // The toolbar's band thickness depends on its responsive mode (icon+label
    // / ribbon / icon-only), which depends on the width -- plan it BEFORE the
    // bands dock so the strip gets the right height for this window size.
    m_toolbar.PlanForWidth (widthPx, m_shell.m_scaler);
    m_status.GetBar().PlanForWidth (widthPx, m_shell.m_scaler);

    //  The notice's height depends on the width it is about to be given, and
    //  SyncChromeBands is where every band's thickness is decided -- so the
    //  width has to be known before it runs.
    m_lastClientWidthPx = widthPx;

    SyncChromeBands();
    m_chromeDock.Arrange (RECT{ 0, 0, widthPx, heightPx }, m_shell.m_scaler, kids);

    // The command toolbar rides its band: re-lay it every viewport pass so a
    // resize / DPI change reflows the buttons with the strip.
    //
    // EXCEPT IN FULLSCREEN, where the reveal overlay owns it. Both were
    // laying it out -- the dock into a band the fullscreen viewport does not
    // show, the overlay across the top -- so whichever ran last won, and the
    // buttons painted at one height while their hit rects sat at the other.
    // A single owner per presentation, or they disagree.
    if (!m_shell.m_renderer->GetD3D().IsFullscreen())
    {
        m_toolbar.Layout (m_toolbarBand.GetBounds(), m_shell.m_scaler);

        // The status bar in its band; hidden when it is turned off. In
        // fullscreen the drive strip's slide places it instead.
        m_status.GetBar().Layout     (m_status.GetBand().GetBounds(), m_shell.m_scaler);
        m_status.GetBar().SetVisible (m_status.IsDocked());
    }

    //  The notices ride their band the way the toolbar rides its own, so a
    //  resize or a DPI change reflows them with everything else. The band
    //  stacks the disk-change notice over the serial card's, and that over the
    //  network card's.
    {
        RECT  band        = m_changeBand.GetBounds();
        RECT  diskBand    = band;
        RECT  serialBand  = band;
        RECT  networkBand = band;

        diskBand.bottom   = band.top + m_shell.m_disks->GetChangeBandThicknessPx (m_lastClientWidthPx);
        serialBand.top    = diskBand.bottom;
        serialBand.bottom = serialBand.top + m_shell.m_serialCard->GetBandThicknessPx (m_lastClientWidthPx);
        networkBand.top   = serialBand.bottom;

        m_shell.m_disks->LayoutChangeBanner (diskBand);
        m_shell.m_serialCard->LayoutBanner (serialBand);
        m_shell.m_networkCard->LayoutBanner (networkBand);
    }

    //  AND SO DOES THE INPUT-MODE BAR. It was laid out only from the present
    //  path, which runs on the frame's cadence rather than the resize's, so
    //  while the toolbar and the picture followed the drag the bar arrived
    //  behind them, a step at a time. Everything that rides a band is laid
    //  out here, in the pass that gives the bands their rects.
    m_captureBar.SyncStandInBanner();

    return m_centerBand.GetBounds();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::ReflowChromeForMachineChange
//
//  A machine switch may add or remove the Disk ][ controller, which changes the
//  drive-band thickness (Phase D), the drive-widget visibility, and the hit-test
//  map. When disk presence changes, grow/shrink the WINDOW by the band delta so
//  the emulator viewport keeps its size and the top-left corner stays put -- NOT
//  hold the window size and re-center the viewport. The resulting WM_SIZE drives
//  OnSize, which re-lays the bands / widgets / hit rects. When presence is
//  unchanged (e.g. a swap between two controller-equipped machines) there is no
//  band delta, so just re-run OnSize at the current size to refresh the widgets.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::ReflowChromeForMachineChange()
{
    RECT  rcWindow      = {};
    bool  haveWindow    = false;
    bool  newHasDisk    = false;
    bool  newIsApple2c  = false;
    bool  layoutChanged = false;
    bool  didResize     = false;



    DXUI_ASSERT_UI_THREAD();   // chrome layout: never from the CPU thread

    haveWindow = m_shell.m_hwnd != nullptr && GetWindowRect (m_shell.m_hwnd, &rcWindow);

    if (haveWindow)
    {
        newHasDisk    = m_shell.GetChromeFacts().hasDiskController;
        newIsApple2c  = m_shell.IsSwitchBarShown();
        layoutChanged = (newHasDisk != m_chromeSizedForHasDisk) ||
                        (newIsApple2c != m_chromeSizedForApple2c);
    }

    // The desk wears what the machine wore, so crossing the //c boundary
    // swaps both models, and a change of drive model swaps the drives.
    // Reloading rebuilds every cached mesh, so the
    // scene's own state is pushed again right after. Switching to or from a
    // machine with cassette jacks adds or removes the recorder, which is a
    // reload too. Attaching or detaching the recorder is not: its model stays
    // loaded while the machine has the jacks, and is only shown or hidden.
    if (m_shell.m_scene->IsReady() &&
        (m_shell.MachineHasCaseSwitches() != m_shell.m_scene->IsMachineC() ||
         m_shell.m_disks->GetFloppyModel() != m_shell.m_scene->GetFloppyModel() ||
         m_shell.m_tapeDeck->MachineHasCassettePort() != m_shell.m_scene->GetScene().IsRecorderLoaded()))
    {
        HRESULT  hrModels = m_shell.m_scene->LoadDeskSceneModelsForMachine();

        if (SUCCEEDED (hrModels))
        {
            m_shell.m_scene->GetScene().SetPowerLampOn (true);
        }

        IGNORE_RETURN_VALUE (hrModels, S_OK);
    }

    if (m_shell.m_scene->IsReady())
    {
        m_shell.m_scene->GetScene().SetRecorderShown (m_shell.m_tapeDeck->IsRecorderOnDesk());
        m_shell.m_scene->InvalidateSceneComposition();
    }

    // Resize the window by the total bottom-band delta -- the drive band
    // (disk-presence) plus the //c switch band -- but not for min/max/fullscreen
    // windows, where the user explicitly chose the size (mirrors
    // ApplyThemeToChrome). Those just relayout inside the fixed frame.
    if (haveWindow && layoutChanged &&
        !IsIconic (m_shell.m_hwnd) && !IsZoomed (m_shell.m_hwnd) && !m_shell.m_renderer->GetD3D().IsFullscreen())
    {
        int  bandDp      = m_shell.AreDrivesAutoHidden() ? 0 : m_driveBarThicknessDp;
        int  oldDriveDp  = m_chromeSizedForHasDisk ? bandDp : 0;
        int  newDriveDp  = newHasDisk              ? bandDp : 0;
        int  oldSwitchDp = m_chromeSizedForApple2c ? ChromeBandLayout::kSwitchBandDp : 0;
        int  newSwitchDp = newIsApple2c            ? ChromeBandLayout::kSwitchBandDp : 0;
        int  deltaPx     = (m_shell.m_scaler.ToPx (newDriveDp)  - m_shell.m_scaler.ToPx (oldDriveDp)) +
                           (m_shell.m_scaler.ToPx (newSwitchDp) - m_shell.m_scaler.ToPx (oldSwitchDp));

        m_chromeSizedForHasDisk = newHasDisk;
        m_chromeSizedForApple2c = newIsApple2c;

        // The bands are bottom-docked full-width, so only the height moves.
        // SWP_NOMOVE pins the top-left corner; the WM_SIZE it generates drives
        // OnSize to re-lay the bands, widgets, and hit-test map.
        SetWindowPos (m_shell.m_hwnd, nullptr, 0, 0,
                      rcWindow.right  - rcWindow.left,
                      (rcWindow.bottom - rcWindow.top) + deltaPx,
                      SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

        //  A window near the screen's foot grows past it with a band added.
        DxuiHwndSource::FitWindowToWorkArea (m_shell.m_hwnd);

        // The WM_SIZE above already re-lays everything, so the relayout below
        // must not also run.
        didResize = true;
    }
    else if (haveWindow)
    {
        m_chromeSizedForHasDisk = newHasDisk;
        m_chromeSizedForApple2c = newIsApple2c;
    }

    // No band delta (unchanged presence, or a fixed-state window): relayout at
    // the current client size so widget visibility + hit rects still refresh.
    if (haveWindow && !didResize)
    {
        RECT  rcClient = {};

        if (GetClientRect (m_shell.m_hwnd, &rcClient) &&
            rcClient.right > rcClient.left && rcClient.bottom > rcClient.top)
        {
            (void) m_shell.OnSize (static_cast<UINT> (rcClient.right  - rcClient.left),
                                   static_cast<UINT> (rcClient.bottom - rcClient.top));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::ApplyThemeToChrome
//
//  Push freshly-activated theme into the chrome regions whose layout
//  depends on theme state. Currently that's the drive bar:
//      * Compact themes shrink the bottom inset and switch the per-
//        drive widget to the small flat card paint path.
//      * Skeuomorphic restores the full 192dp inset and the
//        Apple ][-style realistic widgets.
//  When the bottom inset changes, the HWND is resized by the delta so
//  the emulator pixel grid is preserved across the theme swap (i.e.
//  the user's window grows or shrinks instead of the framebuffer
//  pillarboxing). The actual painter re-layout happens inside OnResize
//  via the existing WM_SIZE path.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::ApplyThemeToChrome (const CassoTheme & theme)
{
    // Bottom drive-bar thickness, full and compact. Full is the desk scene's
    // drive band, which SyncChromeBands scales by m_chromeSceneScale
    // (s_kDeskDriveScale at 100%) so it hugs the scaled 3D drives without a
    // separate constant. Compact is the 2D drive widget's 36 dp stack, an
    // 8 dp gap above it, and the 2 dp bottom margin.
    constexpr int  s_kFullDriveBarDp    = 190;
    constexpr int  s_kCompactDriveBarDp = 46;



    int      desiredThicknessDp = theme.compactDrives ? s_kCompactDriveBarDp : s_kFullDriveBarDp;
    int      priorThicknessDp   = m_driveBarThicknessDp;
    RECT     rcClient           = {};
    RECT     rcWindow           = {};
    int      centerW            = 0;
    int      centerH            = 0;
    bool     canResize          = false;



    // The theme is changed in place, so the host is given it again for its
    // body face and glow, before any widget measures text for the new theme.
    // The window is resized below, and that layout pass measures in the new
    // face.
    if (m_shell.m_host != nullptr)
    {
        m_shell.m_host->SetTheme (&theme);
    }

    // The device selector's glyph style follows the drive style --
    // full skeuomorphic themes get the 3/4 perspective peripherals, compact
    // (DarkModern / retro) themes the top-down glyphs.

    // The strip continues the menu bar's themed surface (navStrip) and its
    // labels take the bar's ink; neither is a color the generic theme
    // mapping carries.
    m_toolbar.SetStripColors (theme.navStrip, theme.navItemText);
    m_status.GetBar().SetStripColors (theme.navStrip, theme.navItemText);

    // Push the nav/dropdown palette onto the menu bar so both the
    // in-window strip and the popup-backed dropdown render with chrome
    // colors (the old per-frame apply path is dead post-T129).
    m_mainMenu.ApplyChromeColors (theme);

    // Tooltips cache their surface colors instead of reading the theme at
    // paint time -- the popup path hands its background to the popup host at
    // Show, before any painter exists -- so a theme swap has to re-seed them
    // here. Without this the balloons kept the palette that was live when the
    // window was built, leaving skeuomorphic blue tips over a green
    // RetroTerminal chrome.
    m_tooltip.SetTheme        (theme);
    m_captionTooltip.SetTheme (theme);

    // A balloon that is already up was sized and cleared with the outgoing
    // colors, and nothing repaints its background. Take it down; the next
    // hover raises it in the new palette.
    m_tooltip.HideImmediate();
    m_captionTooltip.HideImmediate();

    // Every path applies the new thickness; only the window resize is
    // conditional. Min/max/fullscreen windows are skipped because the user
    // explicitly chose that state and should not see the window resize from
    // under them on a theme swap -- the thickness still lands, so the next
    // normal-state resize uses the right math. Short-circuit order matters:
    // the Is* / Get* calls must not run on a null HWND.
    canResize = m_shell.m_hwnd != nullptr
                && desiredThicknessDp != priorThicknessDp
                && !IsIconic (m_shell.m_hwnd)
                && !IsZoomed (m_shell.m_hwnd)
                && !m_shell.m_renderer->GetD3D().IsFullscreen()
                && GetClientRect (m_shell.m_hwnd, &rcClient)
                && GetWindowRect (m_shell.m_hwnd, &rcWindow);

    if (canResize)
    {
        // Capture the current center (emulator viewport) size BEFORE
        // mutating the drive-bar thickness -- ComputeViewportRect reads it.
        // The user may have resized the window manually since boot;
        // preserving "the emu viewport stays the same size, the drive bar
        // grows/shrinks around it" is the intuitive contract on a theme swap.
        RECT  before = ComputeViewportRect (rcClient.right  - rcClient.left,
                                            rcClient.bottom - rcClient.top);

        centerW = before.right  - before.left;
        centerH = before.bottom - before.top;
    }

    // Sits between the two blocks on purpose: the capture above needs the old
    // thickness, the sizing below needs the new one.
    m_driveBarThicknessDp = desiredThicknessDp;

    if (canResize)
    {
        SIZE  newClient   = GetClientSizeForCenterPx (centerW, centerH);
        int   ncOverheadH = (rcWindow.bottom - rcWindow.top) - (rcClient.bottom - rcClient.top);
        int   ncOverheadW = (rcWindow.right  - rcWindow.left) - (rcClient.right  - rcClient.left);
        int   newWindowW  = (int) newClient.cx + ncOverheadW;
        int   newWindowH  = (int) newClient.cy + ncOverheadH;

        SetWindowPos (m_shell.m_hwnd, nullptr, 0, 0, newWindowW, newWindowH,
                      SWP_NOZORDER | SWP_NOMOVE | SWP_NOACTIVATE);

        //  Keeping the picture's size across a theme can need a window larger
        //  than the screen; the picture gives way instead.
        DxuiHwndSource::FitWindowToWorkArea (m_shell.m_hwnd);
    }

    // Re-run the authoritative layout unconditionally. The resize above only
    // produces a WM_SIZE when the window size actually CHANGES -- a swap
    // whose band delta nets out (compact bar vs the scene's joystick-only
    // bar), a maximized window, or fullscreen all skip it, and the 3D desk
    // scene depends on this pass: its composition only computes here, so
    // skipping it leaves a stale camera (drives off-screen) and the
    // outgoing theme's widgets still laid out. Idempotent when WM_SIZE
    // already ran it.
    if (m_shell.m_hwnd != nullptr && GetClientRect (m_shell.m_hwnd, &rcClient))
    {
        (void) m_shell.OnSize ((UINT) (rcClient.right - rcClient.left),
                               (UINT) (rcClient.bottom - rcClient.top));
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::SetCrtMonitorEnabled
//
//  Settings > Theme opt in/out for the CRT monitor -- the escape hatch back to
//  the flat picture at classic sizes (the 3D drives stay either way).
//  Persists the choice, re-runs the OnSize layout at the current client
//  size, and then posts the Ctrl+0 reset so the scene and the window fit the
//  new layout.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::SetCrtMonitorEnabled (bool enabled)
{
    HRESULT  hr       = S_OK;
    RECT     rcClient = {};



    BAIL_OUT_IF (m_shell.m_settings->GetPrefs().crtMonitor == enabled, S_OK);

    m_shell.m_settings->GetPrefs().crtMonitor = enabled;

    if (m_shell.m_settings->GetConfigStore() != nullptr)
    {
        hr = m_shell.m_settings->GetConfigStore()->SaveAll (m_shell.m_settings->GetPrefs(), m_shell.m_settings->GetFileSystem());
    }
    else
    {
        hr = m_shell.m_settings->GetPrefs().Save (m_shell.m_machine.GetAssetBaseDir(), m_shell.m_settings->GetFileSystem());
    }

    IGNORE_RETURN_VALUE (hr, S_OK);

    // An Apple /// is on the desk only with its monitor. Without it, the
    // built-in drive is a separate Disk ///.
    if (m_shell.DeskSceneActive())
    {
        m_shell.m_scene->PlanDrives();
    }

    if (m_shell.m_hwnd != nullptr && GetClientRect (m_shell.m_hwnd, &rcClient))
    {
        (void) m_shell.OnSize ((UINT) (rcClient.right - rcClient.left),
                               (UINT) (rcClient.bottom - rcClient.top));
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
        PostMessage (m_shell.m_hwnd, WM_COMMAND, IDM_VIEW_RESET_SIZE, 0);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::SetSwitchBarShown
//
//  Persists the choice and reflows the bands. The window size stays the
//  same, so the picture grows or shrinks by the bar's height.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::SetSwitchBarShown (bool shown)
{
    if (m_shell.m_settings->GetPrefs().showSwitchBar == shown)
    {
        return;
    }

    m_shell.m_settings->GetPrefs().showSwitchBar = shown;
    m_shell.m_settings->SaveGlobalPrefs();
    ReflowChromeForChangeBand();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::SetAutoHideDrives
//
//  Persists the choice, re-runs the OnSize layout at the current client
//  size, and then posts the Ctrl+0 reset so the scene and the window fit the
//  new layout.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::SetAutoHideDrives (bool enabled)
{
    HRESULT  hr       = S_OK;
    RECT     rcClient = {};



    BAIL_OUT_IF (m_shell.m_settings->GetPrefs().autoHideDrives == enabled, S_OK);

    m_shell.m_settings->GetPrefs().autoHideDrives = enabled;
    m_shell.m_settings->SaveGlobalPrefs();

    if (m_shell.m_hwnd != nullptr && GetClientRect (m_shell.m_hwnd, &rcClient))
    {
        (void) m_shell.OnSize ((UINT) (rcClient.right - rcClient.left),
                               (UINT) (rcClient.bottom - rcClient.top));
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
        PostMessage (m_shell.m_hwnd, WM_COMMAND, IDM_VIEW_RESET_SIZE, 0);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::LayoutSwitchBar
//
//  Positions the //c case-switch strip over its chrome band. On any other
//  machine the band is zero-height, so the strip is hidden (and un-hit-tested).
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::LayoutSwitchBar (UINT dpi)
{
    DxuiDpiScaler  scaler;



    if (!m_shell.IsSwitchBarShown())
    {
        m_switchBar.Hide();
        return;
    }

    scaler.SetDpi (dpi);
    m_switchBar.Layout (m_switchBand.GetBounds(), scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::SyncSwitchBarState
//
//  Pushes the live //c switch + indicator state onto the strip: the two
//  latching switches are read back from the keyboard device (single source of
//  truth), the disk-use LED tracks slot-6 drive activity, power is always lit
//  while the machine runs, and the reset button is "armed" only while Ctrl is
//  held (real Control-Reset).
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::SyncSwitchBarState()
{
    Apple2eKeyboard *  iieKbd = m_shell.m_machine.GetRefs().iieKeyboard;
    bool               diskOn = false;



    if (iieKbd != nullptr)
    {
        m_switchBar.SetEightyFortyIn (iieKbd->IsEightyColumnSwitchIn());
        m_switchBar.SetKeyboardIn    (iieKbd->IsKeyboardSwitchDvorak());
    }

    for (const DriveWidget & drive : m_shell.m_disks->GetDriveChrome())
    {
        diskOn = diskOn || (drive.GetLed() == LedState::Active);
    }

    m_switchBar.SetDiskActive (diskOn);
    m_switchBar.SetPowerOn    (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::HandleSwitchBarClick
//
//  Actions a left-button release over one of the //c switch-strip parts. The
//  reset button is inert unless Ctrl is held (the real //c key does nothing on
//  its own); Open-Apple / Closed-Apple, mapped from the held Alt keys, ride the
//  reset into the firmware for a cold boot / diagnostics. The 80/40 and
//  keyboard switches latch: each click flips the switch state on the keyboard
//  device, which the strip re-reads on the next SyncSwitchBarState.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::HandleSwitchBarClick (Apple2cSwitchBar::Part part)
{
    // The devices are read here on the UI thread; a machine switch on the
    // CPU thread holds the lifetime lock exclusively while it replaces
    // them, and a click that lands in that window is dropped.
    std::shared_lock<std::shared_mutex>  lifetime (m_shell.m_machine.GetLifetimeLock(), std::try_to_lock);
    Apple2eKeyboard *                    iieKbd = nullptr;



    if (!lifetime.owns_lock())
    {
        return;
    }

    iieKbd = m_shell.m_machine.GetRefs().iieKeyboard;

    switch (part)
    {
        case Apple2cSwitchBar::Part::Reset:
            // Only a modifier-qualified press resets, matching the case key.
            if (DxuiInputState::IsKeyDown (VK_CONTROL))
            {
                if (m_shell.m_machine.GetRefs().keyboard != nullptr)
                {
                    m_shell.m_machine.GetRefs().keyboard->SetKeyDown (false);
                }

                m_shell.RequestReset();
            }

            break;

        case Apple2cSwitchBar::Part::EightyForty:
            // The guest reads this switch, so behind live it asks first.
            m_shell.m_debugger->GetDivergence().ToggleEightyColumnSwitch (iieKbd);
            break;

        case Apple2cSwitchBar::Part::Keyboard:
            if (iieKbd != nullptr)
            {
                bool  newDvorak = !iieKbd->IsKeyboardSwitchDvorak();

                iieKbd->SetKeyboardSwitchDvorak (newDvorak);
                m_shell.m_settings->PersistSwitchState ("keyboardDvorak", newDvorak);
            }

            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::ReflowChromeForChangeBand
//
//  Re-docks everything after the notice appears or goes.
//
//  THE WINDOW KEEPS ITS SIZE. The machine-change reflow beside this one grows
//  and shrinks the window, because a machine with no disk drives genuinely
//  needs less of it and the user keeps that size for the session. A notice is
//  transient: the picture gives up the height while it is up and takes it back
//  when it goes, which is what makes the strip read as sliding in over the
//  scene rather than shoving the window about.
//
//  RUN THROUGH OnSize, which is the one authoritative layout pass. A second
//  path that re-docked some of the chrome would be a second answer to where
//  everything goes.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::ReflowChromeForChangeBand()
{
    RECT  client = {};



    DXUI_ASSERT_UI_THREAD();   // chrome layout: never from the CPU thread

    //  NEVER FROM INSIDE THE PASS IT RUNS. Losing the pointer capture re-docks,
    //  and the capture is dropped from OnCancelMode / OnKillFocus, which a
    //  resize itself can raise -- so the layout would call itself.
    if (m_inChromeLayout || m_shell.m_hwnd == nullptr || !GetClientRect (m_shell.m_hwnd, &client))
    {
        return;
    }

    {
        DxuiMessageResult  sized = m_shell.OnSize (client.right - client.left,
                                                   client.bottom - client.top);

        IGNORE_RETURN_VALUE (sized, DxuiMessageResult::Handled);
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputeTopOverlayEdgePx
//
//  Where the picture starts, for something that wants to hang over the top of
//  it without landing on the chrome.
//
//  IT ASKS THE BANDS RATHER THAN ADDING THEM UP. Which bands are at the top,
//  and which of those are showing, varies by theme, by fullscreen and by
//  whether the mouse is currently captured -- a count kept here would be a
//  second copy of the dock's arithmetic, and the copy is the one that goes
//  wrong. The lowest bottom edge among the bands that are up IS the answer,
//  and it stays the answer when a band is added.
//
//  Fullscreen has no bands at all: the toolbar reveals itself over the
//  picture and the pointer-capture bar hangs beneath it, and both are in the
//  list for exactly that case.
//
////////////////////////////////////////////////////////////////////////////////

LONG ShellChrome::ComputeTopOverlayEdgePx (const RECT & client) const
{
    const IDxuiControl * const  bands[] = { &m_mainMenu,
                                            &m_toolbar,
                                            &m_shell.m_disks->GetChangeBanner(),
                                            &m_shell.m_serialCard->GetBanner(),
                                            &m_shell.m_networkCard->GetBanner(),
                                            &m_captureBar.m_standInBarSurface,
                                            &m_captureBar.m_standInBar };
    LONG                        top     = client.top;
    RECT                        rc      = {};



    for (const IDxuiControl * band : bands)
    {
        rc = band->GetBounds();

        if (band->IsVisible() && rc.bottom > rc.top
            && rc.top < client.bottom && rc.bottom > top)
        {
            top = rc.bottom;
        }
    }

    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AdoptDriveBar
//
//  Behind the Disk II widgets, which are placed on its fan's panel.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::AdoptDriveBar (DxuiPanel & root)
{
    root.Adopt (m_driveBarFan);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::AdoptDriveBarZoomReadout
//
//  After the drive bar and its Disk II widgets, so the readout is drawn over
//  them.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::AdoptDriveBarZoomReadout (DxuiPanel & root)
{
    root.Adopt (m_driveBarZoomReadout);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TickDriveBar
//
////////////////////////////////////////////////////////////////////////////////

bool ShellChrome::TickDriveBar()
{
    bool  sliding = false;
    bool  changed = false;



    if (!m_driveBarFan.IsVisible())
    {
        return false;
    }

    sliding = AnimateDriveBarFan();
    changed = SyncDriveBarViews();

    return sliding || changed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HideTooltips
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::HideTooltips()
{
    m_tooltip.HideImmediate();
    m_captionTooltip.HideImmediate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetStandInOverlaysHidden
//
//  HIDE WHAT DESCRIBES THE APPLICATION; CAPTURE WHAT DESCRIBES THE MACHINE.
//
//  The compass is a control, the two readouts are diagnostics, and the
//  pointer-capture bar is a transient piece of state -- none of them are part
//  of the machine on the desk, and each can sit inside the viewport where a
//  Scene capture would otherwise collect it.
//
//  A useful side effect: a scene capture no longer depends on which
//  diagnostics happen to be switched on, so two captures of the same view are
//  the same image.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::SetStandInOverlaysHidden (bool hidden)
{
    if (hidden)
    {
        m_shell.m_scene->GetCompass().SetVisible     (false);
        m_shell.m_scene->GetCompassHint().SetVisible      (false);
        m_frameRate.m_fpsReadout.SetVisible       (false);
        m_shell.m_scene->GetViewReadout().SetVisible (false);
        //  The pointer-capture bar is docked chrome in a window, and a
        //  Scene capture takes the viewport, so there it is already out of
        //  frame. In FULLSCREEN there are no bands and the bar hangs off the
        //  top edge, inside the picture -- which is the case this covers.
        m_captureBar.m_standInBar.SetVisible        (false);
        m_captureBar.m_standInBarSurface.SetVisible (false);

        //  Including the notices. Two captures inside a notice's few seconds
        //  would otherwise photograph the first one's filename.
        m_notifications.m_notices.SetVisible (false);
    }
    else
    {
        //  Restored by the layout pass that owns each one, rather than by
        //  remembering four booleans here -- the pose readout and the frame
        //  rate are driven by prefs, the compass by whether a scene is up,
        //  and the banner by whether the mouse is captured. Re-deriving is
        //  what keeps this from disagreeing with them.
        m_shell.m_scene->LayoutSceneCompass();
        m_frameRate.SyncFrameRateReadout();
        m_shell.m_scene->SyncSceneViewReadout();
        m_captureBar.SyncStandInBanner();
        m_notifications.SyncNotice();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::GetFullscreenStatusPx
//
////////////////////////////////////////////////////////////////////////////////

int ShellChrome::GetFullscreenStatusPx() const
{
    return m_shell.m_settings->GetPrefs().showStatusBar ? m_shell.m_scaler.ToPx (m_status.GetBar().GetBandDp()) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::GetClientSizeForCenterPx
//
//  Inverse of ComputeViewportRect: given a desired center (emulator
//  viewport) size in physical pixels, return the client size that hosts
//  it with the current chrome-band thicknesses.
//
////////////////////////////////////////////////////////////////////////////////

SIZE ShellChrome::GetClientSizeForCenterPx (int centerWidthPx, int centerHeightPx)
{
    //  THE SAME BANDS ComputeViewportRect DOCKS, or this is not its inverse
    //  -- so it reads the same list rather than restating it. The two notice
    //  bands were once missing from the copy that lived here: with either
    //  one up, every client size answered here (the minimum tracking size,
    //  the window a machine or theme change resizes to) came out short by
    //  the notice's height, and the viewport it exists to preserve shrank by
    //  exactly that.
    //
    //  SyncChromeBands sets each band to its thickness alone, so the bands'
    //  docked rects are put back afterward. Without that, a size query made
    //  between layouts, such as the status bar's zoom measure, left every
    //  band zero wide until the next resize.
    IDxuiControl *  bands[ShellChrome::kDockedBandCount] = {};
    RECT            saved[ShellChrome::kDockedBandCount] = {};
    SIZE            client                               = {};



    CollectDockedBands (bands);

    for (size_t i = 0; i < std::size (bands); i++)
    {
        saved[i] = (bands[i] != nullptr) ? bands[i]->GetBounds() : RECT{};
    }

    SyncChromeBands();

    client = m_chromeDock.GetContainerSizeForFill (SIZE{ centerWidthPx, centerHeightPx }, bands);

    for (size_t i = 0; i < std::size (bands); i++)
    {
        if (bands[i] != nullptr)
        {
            bands[i]->SetBounds (saved[i]);
        }
    }

    return client;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::DismissMenuOutside
//
//  A press outside the menu strip closes an open menu. The strip toggles and
//  hover-switches through the menu bar's own mouse handling, and the popup
//  dropdown receives row clicks directly; the popup takes no capture, so the
//  window's press is checked here.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::DismissMenuOutside (int x, int y)
{
    RECT  strip = {};



    if (!m_mainMenu.IsOpen())
    {
        return;
    }

    strip = m_mainMenu.GetBounds();

    if (x < strip.left || x >= strip.right || y < strip.top || y >= strip.bottom)
    {
        m_mainMenu.Hide();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::OnLButtonDown
//
//  A press on the command toolbar or the //c switch bar; true when either
//  took it.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellChrome::OnLButtonDown (int x, int y, bool & outToolbarTook)
{
    bool  isTaken = false;



    // A press hides the tip, which then stays hidden over the control
    // pressed, as the system's tips do.
    m_tips.OnPress();

    // Command toolbar press (button press states + slider drag start).
    outToolbarTook = m_toolbar.OnToolbarLButtonDown (x, y) || m_status.GetBar().OnToolbarLButtonDown (x, y);

    if (outToolbarTook)
    {
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
        isTaken = true;
    }
    else if (m_shell.IsSwitchBarShown())
    {
        Apple2cSwitchBar::Part  part = m_switchBar.GetPartAt (x, y);

        // The strip is painted only when a frame is presented, and a static
        // screen presents none, so a key that went down requests one.
        if (m_switchBar.SetPressedPart (part))
        {
            m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
        }

        isTaken = part != Apple2cSwitchBar::Part::None;
    }

    return isTaken;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::OnLButtonUp
//
//  A release on the command toolbar dispatches a button, toggles mute or drops
//  the slider; true when the toolbar took it. Otherwise, on the //c, the
//  switch bar's pressed part is cleared and outSwitchPart is set to the part
//  under the release, which latches a switch or fires the reset once the UI
//  shell has passed on the release.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellChrome::OnLButtonUp (int x, int y, Apple2cSwitchBar::Part & outSwitchPart)
{
    bool  toolbarTook = false;



    outSwitchPart = Apple2cSwitchBar::Part::None;
    toolbarTook   = m_toolbar.OnToolbarLButtonUp (x, y) || m_status.GetBar().OnToolbarLButtonUp (x, y);

    if (toolbarTook)
    {
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
        return true;
    }

    if (m_shell.IsSwitchBarShown())
    {
        outSwitchPart = m_switchBar.GetPartAt (x, y);

        if (m_switchBar.SetPressedPart (Apple2cSwitchBar::Part::None))
        {
            m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::OnMouseMove
//
//  The command toolbar's hover and slider drag, and on the //c the switch
//  bar's hover. The window has one tip, the tip of the control the hit test
//  finds under the pointer: a toolbar button's, its label in icon-only mode,
//  a switch bar part's, or the drives'. The tip service opens it once the
//  pointer rests, so none appears during a fast pass over several controls.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::OnMouseMove (int x, int y, int64_t nowMs)
{
    POINT    pointer = { x, y };



    if (m_toolbar.OnToolbarMouseMove (x, y))
    {
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
    }

    if (m_status.GetBar().OnToolbarMouseMove (x, y))
    {
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
    }

    if (m_shell.IsSwitchBarShown())
    {
        bool  hoverChanged = m_switchBar.SetHovered (m_switchBar.HitTest (x, y));
        bool  partChanged  = m_switchBar.SetHoverPoint (x, y);

        // The strip is painted only when a frame is presented, and a static
        // screen presents none, so a highlight that moved requests one.
        if (hoverChanged || partChanged)
        {
            m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
        }

    }

    m_driveTipText.clear();
    m_tips.Update (m_tipRoot, pointer, nowMs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::OnMouseLeave
//
//  The pointer left the window: the toolbar, the switch bar and the tooltips
//  drop their hover, and a switch pressed but not released comes back up.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::OnMouseLeave (int64_t nowMs)
{
    bool  hoverChanged = false;
    bool  pressChanged = false;



    m_toolbar.OnToolbarMouseLeave();
    m_status.GetBar().OnToolbarMouseLeave();
    m_tips.OnLeave (nowMs);

    hoverChanged = m_switchBar.SetHovered (false);
    pressChanged = m_switchBar.SetPressedPart (Apple2cSwitchBar::Part::None);

    if (hoverChanged || pressChanged)
    {
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
    }

}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::RegisterDock
//
//  The bands' thicknesses are refreshed from the DPI and the drive bar's state
//  on every ComputeViewportRect and GetClientSizeForCenterPx call.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::RegisterDock()
{
    m_chromeDock.SetDock (m_titleBand,   DxuiDock::Top);
    m_chromeDock.SetDock (m_navBand,     DxuiDock::Top);
    m_chromeDock.SetDock (m_toolbarBand, DxuiDock::Top);

    // Under the toolbar and above the picture, so a notice about the disk in
    // the drive is with the controls rather than over the screen.
    m_chromeDock.SetDock (m_changeBand,  DxuiDock::Top);

    // Under the change notice, so a capture that starts while a disk question
    // is up does not push the question off the top of the chrome.
    m_chromeDock.SetDock (m_standInBand, DxuiDock::Top);

    // The bottom bands stack in the order of ChromeBandLayout::GetBottomBands,
    // which CollectDockedBands calls.
    m_chromeDock.SetDock (m_status.GetBand(), DxuiDock::Bottom);
    m_chromeDock.SetDock (m_switchBand,  DxuiDock::Bottom);
    m_chromeDock.SetDock (m_driveBand,   DxuiDock::Bottom);
    m_chromeDock.SetDock (m_centerBand,  DxuiDock::Fill);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::HideTooltipsNow
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::HideTooltipsNow()
{
    m_tooltip.HideImmediate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::RecordSizedFor
//
//  The disk presence and //c the window size accounts for. OnSize sets them
//  because it runs on a real WM_SIZE only, and ReflowChromeForMachineChange
//  reads the values from before a machine switch to grow or shrink the window
//  by the band difference.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::RecordSizedFor (bool hasDisk, bool isApple2c)
{
    m_chromeSizedForHasDisk = hasDisk;
    m_chromeSizedForApple2c = isApple2c;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::LayoutDriveBandSurface
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::LayoutDriveBandSurface (bool isVisible, const RECT & bounds)
{
    m_driveBandSurface.SetVisible (isVisible);
    m_driveBandSurface.SetBounds (bounds);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::AdoptMenuBar
//
//  The root panel registers raw pointers; the controls' lifetime is the
//  chrome's. The title bar is not here: the host owns the caption strip.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::AdoptMenuBar (DxuiPanel & root)
{
    root.Adopt (m_mainMenu);
    root.Adopt (m_driveBandSurface);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::AdoptToolbar
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::AdoptToolbar (DxuiPanel & root)
{
    root.Adopt (m_toolbar);
    root.Adopt (m_switchBar);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::AdoptBanners
//
//  The capture bar and the notices, after everything else, so they paint on
//  top.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::AdoptBanners (DxuiPanel & root)
{
    //  The backing goes in FIRST: the root paints its children in the order
    //  they were adopted, so the panel lands under the words rather than over
    //  them.
    m_captureBar.m_standInBarSurface.SetToken (DxuiSurface::Token::Background);
    root.Adopt (m_captureBar.m_standInBarSurface);
    root.Adopt (m_captureBar.m_standInBar);

    //  FIXED WORDS, SET ONCE. The bar has the same text every time it is up,
    //  and its band is measured from that text before the bar first appears,
    //  so the text is set before the first capture.
    m_captureBar.m_standInBar.SetSeverity (DxuiInfoBar::Severity::Info);

    //  CENTERED, because this bar spans the window rather than sitting in a
    //  dialog: one short line against the leading edge of a wide strip looks
    //  like something that failed to lay out.
    m_captureBar.m_standInBar.SetCentered (true);
    m_captureBar.m_standInBar.SetVisible  (false);

    //  THE NOTICES, ADOPTED AFTER THE CAPTURE BAR so that when both are up
    //  the notices are on top: they are the newer, and the older one is
    //  readable in the strip above them.
    root.Adopt (m_notifications.m_notices);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::AttachPopupHost
//
//  The menu bar's open submenu renders through the host popup pool as a real
//  top-level window, so it can extend past the client area; the strip stays in
//  the window. The tooltips render through the pool too, with their dwell
//  timers driven from the main frame loop's Tick.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::AttachPopupHost (DxuiHwndSource & host)
{
    m_mainMenu.SetPopupHost (&host);

    for (DxuiTooltip * tooltip : { &m_tooltip, &m_captionTooltip })
    {
        tooltip->SetPopupHost (&host);
        tooltip->SetTheme     (m_chromeTheme);

        // Visual Studio's frame, as the debugger's tips have: tighter corners,
        // a border on whole pixels and a small shadow.
        tooltip->ApplyVisualStudioLook();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::SetTextRendererForMeasure
//
//  The same text renderer UiShell paints with, so the controls follow the
//  IDxuiControl::Layout contract without a renderer parameter on every Layout
//  call.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::SetTextRendererForMeasure (IDxuiTextRenderer * text)
{
    m_mainMenu.SetTextRendererForMeasure (text);
    m_switchBar.SetTextRenderer (text);
    m_toolbar.SetTextRenderer (text);
    m_status.GetBar().SetTextRenderer (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::TickTooltips
//
//  The client area's and the caption's tooltips open or close once their
//  open or close delay has elapsed after a hover.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::TickTooltips (int64_t nowMs)
{
    m_tooltip.Tick        (nowMs);
    m_captionTooltip.Tick (nowMs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::WantsAnimationTick
//
////////////////////////////////////////////////////////////////////////////////

bool ShellChrome::WantsAnimationTick() const
{
    return m_tooltip.WantsTick()     ||
           IsDriveBarZoomReadoutUp() ||
           m_captionTooltip.WantsTick();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::ShowNotice
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::ShowNotice (const std::wstring & text)
{
    m_notifications.ShowNotice (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::PostNotice
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::PostNotice (const std::wstring & text)
{
    m_notifications.PostNotice (text);
}