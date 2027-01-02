#include "Pch.h"

#include "Shell/Components/ShellChrome.h"
#include "Shell/EmulatorShell.h"
#include "Shell/EmulatorShellInternal.h"
#include "Shell/DiskPortChainRule.h"
#include "Shell/Components/ShellDeskScene.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/Components/ShellRenderer.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/Components/ShellTapeDeck.h"
#include "Shell/Components/ShellWindow.h"
#include "Shell/Layout/DriveLabel.h"
#include "Devices/Disk/DriveStatus.h"
#include "Ui/Chrome/DriveWidget.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::LayoutDriveBar
//
//  The slots are the compact Disk II widget's size at the bar's DPI, so the
//  widgets placed in them and the ones the control draws line up. The bar is
//  drawn at the window's DPI times the bar's zoom, not zoomed with the desk
//  scene: the scene zooms out to fit the desk, and the bar shrank with it.
//  While a class is closed, its last clicked drive is drawn in its widget.
//
//  With the drives auto-hidden (the auto-hide setting, or fullscreen), every
//  class is expanded, and the whole bar rises from the bottom edge as far as
//  the slide has come: the desk slide with the monitor, the strip without
//  it. The fans arrive with the widgets, and the bar is hidden while the
//  slide is down.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::LayoutDriveBar (int bottomInsetPx, int clientW, int clientH, UINT dpi)
{
    std::array<DriveWidget, DiskBayTable::kDriveCount>  & widgets     = m_shell.m_disks->GetDriveChrome();
    DriveBarFan                                         & fan         = m_driveBarFan.GetFan();
    DxuiDpiScaler                                         unzoomed    = m_shell.m_scaler.Zoomed (s_kDriveBarBaseScale);
    DxuiDpiScaler                                         scaler;
    RECT                                                  probe       = {};
    SIZE                                                  slot        = {};
    int                                                   gap         = 0;
    int                                                   bottomGap   = 0;
    int                                                   gapY        = 0;
    int                                                   pad         = 0;
    int                                                   arrow       = 0;
    bool                                                  sliding     = m_shell.AreDrivesAutoHidden();
    int                                                   originX     = 0;
    int                                                   rowTop      = 0;
    int                                                   stripBottom = (m_driveStripAreaPx.bottom > m_driveStripAreaPx.top) ? (int) m_driveStripAreaPx.bottom : clientH;
    bool                                                  tapeDocked  = m_shell.m_tapeDeck->IsRecorderOnDriveBar();
    int                                                   tapeW       = 0;
    int                                                   tapeX       = 0;
    int                                                   rowW        = 0;
    int                                                   boxCount    = 0;
    RECT                                                  tapeProbe   = {};
    std::vector<std::vector<DeskDrive>>                   classes     = DriveBarFan::Group (m_shell.m_scene->GetDrivePlan(), tapeDocked);
    DriveWidget                                           sizer;
    TapeDeckWidget                                        tapeSizer;



    // The sizes are measured on scratch widgets. The render thread paints the
    // live ones, and laying them out here at the measuring DPI drew them at
    // that size for a frame.
    sizer.SetBarCaption (L" ", std::wstring(), s_kDriveBarCaptionDip);

    m_driveBarDpi       = dpi;
    m_driveBarInsetPx   = bottomInsetPx;
    m_driveBarClientW   = clientW;
    m_driveBarClientH   = clientH;

    DriveBarFan::PutFirst (classes, m_driveBarRecent);
    fan.SetClasses (std::move (classes));
    SetDiskIiBarCaptions (true);
    m_driveBarFan.SetCaptionWidthDip (s_kDriveBarCaptionDip);

    // A box's width at 100%, which caps the zoom so every box fits.
    sizer.Layout (RECT {}, unzoomed);
    probe                = sizer.GetOuterRect();
    m_driveBarBoxWidthPx = (probe.right - probe.left) + unzoomed.ToPx (2 * s_kDriveBarPadDp + s_kDriveBarArrowDp);

    // The docked recorder is a box of its own at the row's end, so the zoom
    // that fits makes room for it too.
    m_driveBarRecorderBoxPx = 0;

    if (tapeDocked)
    {
        tapeSizer.SetDocked (true);
        tapeSizer.Layout (RECT {}, unzoomed);
        tapeProbe               = tapeSizer.GetOuterRect();
        m_driveBarRecorderBoxPx = (tapeProbe.right - tapeProbe.left) + unzoomed.ToPx (2 * s_kDriveBarPadDp);
    }

    // The bar and the widgets on it are laid out in the panel at the bar's
    // zoom.
    m_driveBarPanelZoom = s_kDriveBarBaseScale * GetDriveBarZoom();
    m_driveWidgetPanel.SetZoom (m_driveBarPanelZoom);
    scaler              = m_shell.m_scaler.Zoomed (m_driveBarPanelZoom);
    bottomGap           = scaler.ToPx (s_kLabelBottomGapDp);
    gapY                = scaler.ToPx (4);
    pad                 = scaler.ToPx (s_kDriveBarPadDp);
    arrow               = scaler.ToPx (s_kDriveBarArrowDp);

    sizer.Layout (RECT {}, scaler);
    probe   = sizer.GetOuterRect();
    slot    = { probe.right - probe.left, probe.bottom - probe.top };

    if (tapeDocked)
    {
        m_shell.m_tapeDeck->GetWidget().SetDocked (true);
        tapeSizer.Layout (RECT {}, scaler);
        tapeProbe = tapeSizer.GetOuterRect();
        tapeW     = tapeProbe.right - tapeProbe.left;
    }

    // The boxes' widths depend on whether the fans can close, so the fan is
    // laid out once for them before the gap is known. The gap is the same
    // between the boxes and at both edges; a docked recorder is the last box.
    fan.SetExpandAll (sliding);
    fan.Layout       (0, 0, slot, 0, gapY, pad, arrow);

    boxCount = fan.GetClassCount() + (tapeDocked ? 1 : 0);
    rowW     = fan.GetBoxesWidth() + (tapeDocked ? tapeW + 2 * pad : 0);
    gap      = DriveBarFan::GetEvenGap (boxCount, rowW, clientW, MulDiv (s_kDriveBarMinBoxGapDp, (int) dpi, s_kBaseDpi),
                                        MulDiv (s_kDriveBarMaxBoxGapDp, (int) dpi, s_kBaseDpi));
    rowW    += std::max (0, boxCount - 1) * gap;
    originX  = std::max (0, (clientW - rowW) / 2) + pad;
    tapeX    = originX - pad + rowW - tapeW - pad;
    rowTop   = std::max (clientH - bottomInsetPx, clientH - (int) slot.cy - bottomGap);

    fan.Layout (originX, rowTop, slot, gap, gapY, pad, arrow);

    m_driveBarSlideHeightPx = 0;

    if (sliding)
    {
        fan.Close();
        fan.SetFanProgress (1.0f);

        // The band has no height under auto-hide, so the row is placed from
        // the bottom of the strip's area: above the //c's switch strip in a
        // window, which is drawn over anything under it, and the window's
        // bottom edge in fullscreen. The slide covers the docked recorder
        // too, which is as tall as a drive's box when no drives are docked.
        // The boxes' padding under the row is above the switch strip too.
        rowTop = stripBottom - (int) slot.cy - pad - bottomGap
               + (int) lroundf ((1.0f - m_driveBarSlideProgress) * (float) (std::max (fan.GetExpandedHeight(), (int) slot.cy) + 2 * pad + bottomGap));
        fan.Layout (originX, rowTop, slot, gap, gapY, pad, arrow);

        if (fan.GetClassCount() > 0 || tapeDocked)
        {
            m_driveBarSlideHeightPx = std::max (fan.GetExpandedHeight(), (int) slot.cy) + 2 * pad + bottomGap;
        }
    }

    if (tapeDocked)
    {
        // At the top of the row, as each drive's widget is in its box, so
        // its name row and rail line up with theirs.
        m_shell.m_tapeDeck->SetAnchor ({ tapeX, rowTop, tapeX, rowTop }, scaler);
        m_driveBarFan.SetRecorderPanel ({ tapeX - pad, rowTop - pad, tapeX + tapeW + pad, rowTop + (int) slot.cy + pad });
    }
    else
    {
        m_driveBarFan.SetRecorderPanel (RECT {});
    }

    m_driveBarFan.Layout     (RECT { 0, 0, clientW, sliding ? stripBottom : clientH }, scaler);
    m_driveBarFan.SetVisible ((fan.GetClassCount() > 0 || tapeDocked) && (!sliding || m_driveBarSlideProgress > 0.0f));

    PlaceDriveBarWidgets();
    (void) SyncDriveBarViews();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::GetDockRecorderDp
//
//  A docked recorder's height at 96 DPI, with the gap under it, which the
//  drive band makes room for.
//
////////////////////////////////////////////////////////////////////////////////

int ShellChrome::GetDockRecorderDp() const
{
    DxuiDpiScaler   scaler;
    TapeDeckWidget  sizer;
    RECT            probe = {};
    int             dp    = 0;



    // Measured on a scratch widget at 96 DPI, so the live one's layout
    // doesn't change.
    if (m_shell.DeskSceneActive() && m_shell.m_tapeDeck->IsRecorderDocked())
    {
        sizer.SetDocked (true);
        sizer.Layout (RECT {}, scaler);
        probe = sizer.GetOuterRect();
        dp    = (probe.bottom - probe.top) + s_kLabelBottomGapDp;
    }

    return dp;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::SlideDriveBar
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::SlideDriveBar (float progress)
{
    m_driveBarSlideProgress = progress;

    if (m_driveBarClientW > 0 && m_shell.m_scene->AreDrivesOnBar())
    {
        LayoutDriveBar (m_driveBarInsetPx, m_driveBarClientW, m_driveBarClientH, m_driveBarDpi);
        m_shell.m_scene->SyncSceneDriveChrome();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::IsPointOnDriveBar
//
//  In a class's box, and inside the bar's bounds, which end above the
//  //c's switch strip while the bar slides.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellChrome::IsPointOnDriveBar (POINT pt) const
{
    const DriveBarFan  & fan    = m_driveBarFan.GetFan();
    RECT                 bounds = m_driveBarFan.GetBounds();
    bool                 on     = false;



    for (int c = 0; c < fan.GetClassCount() && m_driveBarFan.IsVisible(); c++)
    {
        RECT  panel = fan.GetPanelRect (c);

        on = on || (PtInRect (&panel, pt) != FALSE && PtInRect (&bounds, pt) != FALSE);
    }

    return on;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::IsPointInDriveColumn
//
//  The column runs from the leftmost to the rightmost thing that rises: the
//  drive bar's boxes and the docked recorder's, and the desk's sliding devices
//  or the strip's drives. The devices are not composed while the slide is down,
//  so the desk and the strip are solved at the top of the slide. The desk on
//  screen is included too, since a magnified dock is wider than the row at
//  rest.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellChrome::IsPointInDriveColumn (POINT pt) const
{
    HRESULT               hr      = S_OK;
    RECT                  area    = m_driveStripAreaPx;
    LONG                  leftPx  = LONG_MAX;
    LONG                  rightPx = LONG_MIN;
    DeskSceneComposition  comp;
    auto                  add     = [&] (LONG left, LONG right)
    {
        if (right > left)
        {
            leftPx  = std::min (leftPx,  left);
            rightPx = std::max (rightPx, right);
        }
    };
    auto                  addDevices = [&] (const DeskSceneComposition & devices)
    {
        RECT  bounds = {};

        if (DeskSceneLayout::GetSlideBoundsPx (devices, bounds))
        {
            add (bounds.left, bounds.right);
        }
    };



    if (m_shell.m_scene->AreDrivesOnBar())
    {
        const DriveBarFan  & fan      = m_driveBarFan.GetFan();
        RECT                 recorder = m_driveBarFan.GetRecorderPanel();

        for (int c = 0; c < fan.GetClassCount(); c++)
        {
            RECT  panel = fan.GetPanelRect (c);

            add (panel.left, panel.right);
        }

        add (recorder.left, recorder.right);
    }

    if (m_shell.IsDeskSlideActive())
    {
        addDevices (m_shell.m_scene->GetScene().Composition());

        hr = ComposeSlideScene (1.0f, DeskDockHover {}, comp);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
    else if (m_shell.DeskSceneActive())
    {
        ComposeStripScene (RECT { area.left, area.bottom - m_shell.m_scaler.ToPx (s_kStripBandDp), area.right, area.bottom }, 0, DeskDockHover {}, comp);
    }
    else if (!m_shell.m_scene->AreDrivesOnBar())
    {
        DxuiDpiScaler  scaler = m_shell.m_scaler.Zoomed (GetStripZoom());
        FlatDriveRow   row    = MeasureFlatDriveRow (area.right, scaler, m_shell.m_disks->ShouldShowExternalDrive() ? 2 : 1);
        int            width  = row.visibleCount * row.widgetW + (row.visibleCount - 1) * row.gap;

        add (row.x, row.x + width + (row.showTape ? row.gap + row.tapeW : 0));
    }

    addDevices (comp);

    return pt.x >= leftPx && pt.x < rightPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::ZoomDriveBar
//
//  The band under the scene grows with the bar, so the whole window is laid
//  out again, as for a change of where the drives go. The zoom appears as a
//  percent for a moment, centered across the window and a little under a
//  fifth of its height above the bottom.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellChrome::ZoomDriveBar (POINT pt, float notches)
{
    GlobalUserPrefs  & prefs    = m_shell.m_settings->GetPrefs();
    float              zoom     = DriveBarFan::GetZoomAfterWheel (GetDriveBarZoom(), notches);
    bool               onStrip  = IsZoomOnFlatStrip();
    RECT               strip    = m_shell.m_scene->GetStripRectPx();
    float              fit      = onStrip ? GetStripFitZoom() : GetDriveBarFitZoom();
    RECT               rcClient = {};
    int64_t            nowMs    = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::steady_clock::now().time_since_epoch()).count();
    int                middleY  = 0;
    int                halfH    = 0;



    // On the bar, or on the auto-hide strip when the drives are on it.
    if (!(onStrip ? PtInRect (&strip, pt) != FALSE : IsPointOnDriveBar (pt)))
    {
        return false;
    }

    // Past the widest zoom that fits, the bar stays at the last step that
    // does. Zooming in never lowers a zoom saved in a wider window.
    if (zoom > fit)
    {
        zoom = std::floor (fit / DriveBarFan::kZoomStep + 0.001f) * DriveBarFan::kZoomStep;
    }

    if (notches > 0.0f && zoom < prefs.driveBarZoom)
    {
        zoom = prefs.driveBarZoom;
    }

    if (zoom != prefs.driveBarZoom)
    {
        prefs.driveBarZoom = zoom;
        m_shell.m_settings->SaveGlobalPrefs();

        if (m_shell.m_hwnd != nullptr && GetClientRect (m_shell.m_hwnd, &rcClient))
        {
            (void) m_shell.OnSize ((UINT) (rcClient.right - rcClient.left), (UINT) (rcClient.bottom - rcClient.top));
            m_shell.m_scene->SyncSceneDriveChrome();
            m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
        }
    }

    if (m_shell.m_hwnd != nullptr && GetClientRect (m_shell.m_hwnd, &rcClient))
    {
        middleY = rcClient.bottom - (int) lroundf ((float) rcClient.bottom * s_kDriveBarZoomReadoutRise);
        halfH   = m_shell.m_scaler.ToPx ((int) s_kDriveBarZoomReadoutFontDp);

        m_driveBarZoomReadout.SetText        (std::format (L"Widgets: {:.0f}%", GetDriveBarZoom() * 100.0f));
        m_driveBarZoomReadout.SetFontSizeDip (s_kDriveBarZoomReadoutFontDp);
        m_driveBarZoomReadout.SetAlign       (DxuiTextHAlign::Center, DxuiTextVAlign::Center);
        m_driveBarZoomReadout.Layout (m_driveBarZoomReadout.GetBounds(), m_shell.m_scaler);
        m_driveBarZoomReadout.SetOpacity     (1.0f);
        m_driveBarZoomReadout.Layout         (RECT { 0, middleY - halfH, rcClient.right, middleY + halfH }, m_shell.m_scaler);
        m_driveBarZoomReadout.SetVisible     (true);

        m_driveBarZoomReadoutEndMs = nowMs + s_kDriveBarZoomReadoutMs;
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::TickDriveBarZoomReadout
//
//  Fades the zoom readout over its last moments and hides it at the end.
//  Returns whether it changed, so the frame is drawn again.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellChrome::TickDriveBarZoomReadout (int64_t nowMs)
{
    int64_t  leftMs  = m_driveBarZoomReadoutEndMs - nowMs;
    bool     changed = m_driveBarZoomReadoutEndMs != 0;



    if (m_driveBarZoomReadoutEndMs != 0 && leftMs <= 0)
    {
        m_driveBarZoomReadout.SetVisible (false);
        m_driveBarZoomReadoutEndMs = 0;
    }
    else if (m_driveBarZoomReadoutEndMs != 0)
    {
        m_driveBarZoomReadout.SetOpacity (std::min (1.0f, (float) leftMs / (float) s_kDriveBarZoomReadoutFadeMs));
    }

    return changed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::GetDriveBarZoom
//
//  The saved zoom, clamped to the bar's limits in case the file was
//  edited, and to the widest zoom at which every class fits in the window.
//
////////////////////////////////////////////////////////////////////////////////

float ShellChrome::GetDriveBarZoom() const
{
    float  fit = IsZoomOnFlatStrip() ? GetStripFitZoom() : GetDriveBarFitZoom();



    return std::min (DriveBarFan::GetZoomAfterWheel (m_shell.m_settings->GetPrefs().driveBarZoom, 0.0f), fit);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::GetStripZoom
//
////////////////////////////////////////////////////////////////////////////////

float ShellChrome::GetStripZoom() const
{
    return m_shell.AreDrivesOnStrip() ? GetDriveBarZoom() : 1.0f;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::GetStripFitZoom
//
//  The widest zoom at which the strip's row fits across the window, or
//  kMaxZoom before the first layout.
//
////////////////////////////////////////////////////////////////////////////////

float ShellChrome::GetStripFitZoom() const
{
    int    rowW = m_shell.m_window->GetDriveRowWidthPx();
    float  fit  = DriveBarFan::kMaxZoom;



    if (rowW > 0 && m_lastClientWidthPx > 0)
    {
        fit = (float) m_lastClientWidthPx / (float) rowW;
    }

    return fit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::IsZoomOnFlatStrip
//
//  Auto-hidden flat Disk II widgets, laid out in a row on the strip. With
//  more than one kind of drive, the strip has the drive bar instead, whose
//  class boxes are wider than that row, so the bar's fit applies.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellChrome::IsZoomOnFlatStrip() const
{
    return m_shell.AreDrivesOnStrip() && !m_shell.m_scene->AreDrivesOnBar();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::GetDriveBarFitZoom
//
//  The widest zoom at which every class box on the bar fits across the
//  window, or kMaxZoom before the bar's first layout.
//
////////////////////////////////////////////////////////////////////////////////

float ShellChrome::GetDriveBarFitZoom() const
{
    int    classes = (int) DriveBarFan::Group (m_shell.m_scene->GetDrivePlan(), m_shell.m_tapeDeck->IsRecorderOnDriveBar()).size();
    UINT   dpi     = m_shell.m_scaler.GetDpi();
    float  fit     = DriveBarFan::kMaxZoom;



    if (m_driveBarBoxWidthPx > 0 && m_lastClientWidthPx > 0)
    {
        fit = DriveBarFan::GetFittingZoom (classes, m_driveBarBoxWidthPx, m_driveBarRecorderBoxPx, m_lastClientWidthPx,
                                           MulDiv (s_kDriveBarMinBoxGapDp, (int) dpi, s_kBaseDpi),
                                           MulDiv (s_kDriveBarMinBoxGapDp, (int) dpi, s_kBaseDpi));
    }

    return fit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::HideDriveBar
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::HideDriveBar()
{
    m_driveBarFan.GetFan().Close();
    m_driveBarFan.SetVisible (false);
    SetDiskIiBarCaptions (false);

    m_driveBarSlideHeightPx = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::SetDiskIiBarCaptions
//
//  On the bar, each Disk II widget has the drive bar's two-line label;
//  off it, "DRIVE N" again.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::SetDiskIiBarCaptions (bool onBar)
{
    std::array<DriveWidget, DiskBayTable::kDriveCount>  & widgets = m_shell.m_disks->GetDriveChrome();



    for (int w = 0; w < (int) widgets.size(); w++)
    {
        DeskDrive  drive = m_shell.m_scene->GetDiskIiDrive (w);

        if (onBar)
        {
            widgets[(size_t) w].SetBarCaption (DriveLabel::GetTitle (drive, false), DriveLabel::GetDetail (drive.model, 0, 0), s_kDriveBarCaptionDip);
        }
        else
        {
            widgets[(size_t) w].SetBarCaption (std::wstring(), std::wstring(), 0);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::PlaceDriveBarWidgets
//
//  Each Disk II widget is placed in its drive's slot while the slot is
//  visible, and hidden otherwise. In a fan sliding out from behind the
//  widget, a Disk II appears once its slot is clear of the widget: its
//  widget draws over everything, so it cannot be cropped like the others.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::PlaceDriveBarWidgets()
{
    std::array<DriveWidget, DiskBayTable::kDriveCount>  & widgets = m_shell.m_disks->GetDriveChrome();
    const DriveBarFan                                   & fan     = m_driveBarFan.GetFan();
    DxuiDpiScaler                                         scaler  = m_shell.m_scaler.Zoomed (m_driveBarPanelZoom);



    for (int w = 0; w < (int) widgets.size(); w++)
    {
        RECT  slot  = {};
        bool  shown = false;



        for (int c = 0; c < fan.GetClassCount() && !shown; c++)
        {
            for (int i = 0; i < fan.GetEntryCount (c) && !shown; i++)
            {
                const DeskDrive  & drive = fan.GetDrive (c, i);

                if (DeskDrivePlan::IsMainDiskII (drive) && drive.drive == w && fan.IsSlotShown (c, i) &&
                    (i == 0 || fan.GetSlotRect (c, i).bottom <= fan.GetRowTop()))
                {
                    slot  = fan.GetSlotRect (c, i);
                    shown = true;
                }
            }
        }

        if (shown && m_driveBarFan.IsVisible())
        {
            widgets[(size_t) w].SetVisible (true);
            widgets[(size_t) w].Layout (RECT { slot.left, slot.top, slot.left, slot.top }, scaler);
        }
        else
        {
            widgets[(size_t) w].SetVisible (false);
            widgets[(size_t) w].Hide();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::UpdateDriveBarHover
//
//  Returns true when the open fan or the drive under the pointer changed,
//  which requires a repaint.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellChrome::UpdateDriveBarHover (POINT pt)
{
    DriveBarFan  & fan     = m_driveBarFan.GetFan();
    bool           changed = false;
    int            c       = -1;
    int            entry   = -1;



    if (!m_driveBarFan.IsVisible())
    {
        return false;
    }

    if (fan.UpdateHover (pt))
    {
        ApplyOpenFanChange();
        changed = true;
    }

    if (!fan.HitTest (pt, c, entry))
    {
        c     = -1;
        entry = -1;
    }

    if (c != m_driveBarHoverClass || entry != m_driveBarHoverEntry)
    {
        m_driveBarHoverClass = c;
        m_driveBarHoverEntry = entry;
        m_driveBarFan.SetHovered (c, entry);
        changed = true;
    }

    return changed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::ApplyOpenFanChange
//
//  Starts the slide of a fan that opened, and places the widgets.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::ApplyOpenFanChange()
{
    DriveBarFan  & fan = m_driveBarFan.GetFan();



    if (fan.GetOpenClass() >= 0)
    {
        fan.SetFanProgress (0.0f);
        m_driveBarFanStartMs = GetTickCount64();
    }

    // A drive clicked while the fan was open is moved to the bottom of its
    // class once the fan has closed.
    if (fan.GetOpenClass() < 0 && m_driveBarRecentPending)
    {
        m_driveBarRecentPending = false;
        LayoutDriveBar (m_driveBarInsetPx, m_driveBarClientW, m_driveBarClientH, m_driveBarDpi);
    }

    PlaceDriveBarWidgets();
    m_shell.m_scene->SyncSceneDriveChrome();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::SetDriveBarFocus
//
//  The fan remains open when the focus moves down from it to its class's widget.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::SetDriveBarFocus (const DriveBarFan::Stop & stop)
{
    DriveBarFan  & fan       = m_driveBarFan.GetFan();
    bool           isInFan   = stop.IsValid() && stop.entry > 0;
    bool           isUnderIt = stop.IsValid() && stop.entry == 0 && stop.driveClass == fan.GetKeyboardClass();



    m_driveBarFan.SetFocusedStop (stop);

    if (fan.SetKeyboardClass ((isInFan || isUnderIt) ? stop.driveClass : -1))
    {
        ApplyOpenFanChange();
    }

    if (m_driveBarFan.IsVisible())
    {
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::CloseKeyboardFan
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::CloseKeyboardFan()
{
    if (m_driveBarFan.GetFan().SetKeyboardClass (-1))
    {
        ApplyOpenFanChange();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::ActivateDriveBarEntry
//
//  Browses for a drive's disk from the keyboard. The drive moves to its class's
//  widget, and the fan the keyboard opened closes.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::ActivateDriveBarEntry (int classIndex, int entry)
{
    const DriveBarFan  & fan = m_driveBarFan.GetFan();
    DeskDrive            drive;



    if (!fan.IsSlotShown (classIndex, entry))
    {
        return;
    }

    drive = fan.GetDrive (classIndex, entry);

    MarkEntryRecent (classIndex, entry);
    CloseKeyboardFan();

    // With every class expanded, no fan closes, so the drive moves now.
    if (m_driveBarRecentPending)
    {
        m_driveBarRecentPending = false;
        LayoutDriveBar (m_driveBarInsetPx, m_driveBarClientW, m_driveBarClientH, m_driveBarDpi);
    }

    if (DeskDrivePlan::IsMainDiskII (drive))
    {
        m_shell.m_disks->BrowseForDisk (drive.drive);
    }
    else
    {
        m_shell.m_scene->BrowseDeskDrive (drive);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::IsDiskIiOnDriveBar
//
////////////////////////////////////////////////////////////////////////////////

bool ShellChrome::IsDiskIiOnDriveBar (int drive) const
{
    const DriveBarFan  & fan  = m_driveBarFan.GetFan();
    bool                 isOn = false;



    for (int c = 0; c < fan.GetClassCount() && m_shell.m_scene->AreDrivesOnBar(); c++)
    {
        for (int i = 0; i < fan.GetEntryCount (c); i++)
        {
            isOn = isOn || (DeskDrivePlan::IsMainDiskII (fan.GetDrive (c, i)) && fan.GetDrive (c, i).drive == drive);
        }
    }

    return isOn;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::HandleDriveBarClick
//
//  A Disk II ejects and browses, as its widget does elsewhere; a 3.5-inch
//  drive or a hard disk browses. Either way the drive becomes its class's
//  last clicked drive, drawn in its widget once the class closes. A click
//  in a box between drives is taken and does nothing.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellChrome::HandleDriveBarClick (POINT pt)
{
    const DriveBarFan  & fan   = m_driveBarFan.GetFan();
    int                  c     = -1;
    int                  entry = -1;
    bool                 took  = false;



    if (!m_driveBarFan.IsVisible())
    {
        return false;
    }

    if (fan.HitTest (pt, c, entry))
    {
        const DeskDrive  drive = fan.GetDrive (c, entry);

        MarkDriveBarRecent (pt);

        if (DeskDrivePlan::IsMainDiskII (drive))
        {
            m_shell.m_disks->Eject (6, drive.drive);
            m_shell.m_disks->BrowseForDisk (drive.drive);
        }
        else if (ShellDeskScene::TakesImage (drive))
        {
            m_shell.m_scene->BrowseDeskDrive (drive);
        }

        took = true;
    }
    else
    {
        took = IsPointOnDriveBar (pt);
    }

    return took;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::MarkDriveBarRecent
//
//  The drive at `pt` becomes its class's last clicked drive, drawn in the
//  class's widget once the class closes. A left click or a right click
//  marks it. A point off the bar's drives changes nothing.
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::MarkDriveBarRecent (POINT pt)
{
    const DriveBarFan  & fan   = m_driveBarFan.GetFan();
    int                  c     = -1;
    int                  entry = -1;



    if (m_driveBarFan.IsVisible() && fan.HitTest (pt, c, entry))
    {
        MarkEntryRecent (c, entry);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::MarkEntryRecent
//
////////////////////////////////////////////////////////////////////////////////

void ShellChrome::MarkEntryRecent (int classIndex, int entry)
{
    const DriveBarFan  & fan   = m_driveBarFan.GetFan();
    const DeskDrive      drive = fan.GetDrive (classIndex, entry);



    std::erase_if (m_driveBarRecent, [&fan, classIndex] (const DeskDrive & recent) { return fan.HasDrive (classIndex, recent); });
    m_driveBarRecent.push_back (drive);
    m_driveBarRecentPending = entry != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::AnimateDriveBarFan
//
//  Slides an opening fan up from behind its widget. Returns true while it is
//  moving, which requires a repaint.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellChrome::AnimateDriveBarFan()
{
    DriveBarFan  & fan    = m_driveBarFan.GetFan();
    bool           moving = fan.GetOpenClass() >= 0 && !fan.IsExpandAll() && fan.GetFanProgress() < 1.0f;
    float          t      = 0.0f;



    if (moving)
    {
        t = (float) (GetTickCount64() - m_driveBarFanStartMs) / (float) s_kDriveBarFanSlideMs;
        t = std::min (1.0f, t);

        // Ease out, so the fan arrives rather than stopping.
        fan.SetFanProgress (1.0f - (1.0f - t) * (1.0f - t));
        PlaceDriveBarWidgets();

        if (t >= 1.0f)
        {
            m_shell.m_scene->SyncSceneDriveChrome();
        }
    }

    return moving;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellChrome::SyncDriveBarViews
//
//  Each drive's two-line label, image name and busy lamp. The label is
//  numbered with its ProDOS slot and drive when the class has two drives of
//  that kind (DriveLabel::GetTitle). Returns true when a label, name or lamp
//  changed.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellChrome::SyncDriveBarViews()
{
    const DriveBarFan                            & fan    = m_driveBarFan.GetFan();
    std::vector<std::vector<DriveBarEntryView>>    views;
    bool                                           moved  = false;
    bool                                           fading = false;
    int64_t                                        nowMs  = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                                                                std::chrono::steady_clock::now().time_since_epoch()).count();
    std::map<DeskDriveModel, int>                  kinds;
    constexpr int                                  kSonyMaxTrack = 79;



    // Counted over the whole bar, since drive 1 can be alone in a stack.
    for (int c = 0; c < fan.GetClassCount(); c++)
    {
        for (int i = 0; i < fan.GetEntryCount (c); i++)
        {
            kinds[fan.GetDrive (c, i).model]++;
        }
    }

    for (int c = 0; c < fan.GetClassCount(); c++)
    {
        std::vector<DriveBarEntryView>    row;



        for (int i = 0; i < fan.GetEntryCount (c); i++)
        {
            const DeskDrive    & drive = fan.GetDrive (c, i);
            DriveBarEntryView    view;
            std::string          path;



            view.diskII = DeskDrivePlan::IsMainDiskII (drive);
            view.title  = DriveLabel::GetTitle  (drive, kinds[drive.model] > 1);
            view.detail = DriveLabel::GetDetail (drive.model, m_shell.m_scene->GetDriveDiskBlocks (drive), m_shell.m_scene->GetDriveCapacityBlocks (drive));

            if (!view.diskII)
            {
                const DriveStatus  & status    = m_shell.GetShownDriveStatus();
                bool                 isDiskIi  = DeskDrivePlan::IsDiskII (drive.model);
                int                  sonyTrack = isDiskIi ? -1 : status.GetFloppy35Activity (drive.slot, drive.drive).track;
                int                  track     = isDiskIi ? status.GetActivity (drive.slot, drive.drive).headQuarterTrack : -1;

                path      = m_shell.m_scene->GetDriveImagePath (drive);
                view.name = path.empty() ? std::wstring() : fs::path (path).filename().wstring();
                view.busy = m_shell.m_scene->IsDriveBusy (drive);

                // A 3.5-inch drive's lamp rides its head across 80 tracks.
                if (sonyTrack >= 0)
                {
                    view.head = (float) sonyTrack / (float) kSonyMaxTrack;
                }

                if (track >= 0)
                {
                    view.head = DriveWidget::GetHeadFraction (track);
                }

                // The fade after the drive goes quiet runs from the last frame it was busy.
                if (view.busy)
                {
                    view.lastActiveMs = nowMs;
                }
                else if (c < (int) m_driveBarViews.size() && i < (int) m_driveBarViews[c].size())
                {
                    view.lastActiveMs = m_driveBarViews[c][i].lastActiveMs;
                }

                fading = fading || (view.lastActiveMs != 0 && nowMs - view.lastActiveMs < DriveWidgetState::kActivityFadeMs);
            }

            row.push_back (std::move (view));
        }

        views.push_back (std::move (row));
    }

    moved = views.size() != m_driveBarViews.size();

    for (size_t c = 0; c < views.size() && !moved; c++)
    {
        moved = views[c].size() != m_driveBarViews[c].size();

        for (size_t i = 0; i < views[c].size() && !moved; i++)
        {
            moved = views[c][i].name  != m_driveBarViews[c][i].name  || views[c][i].busy   != m_driveBarViews[c][i].busy ||
                    views[c][i].title != m_driveBarViews[c][i].title || views[c][i].detail != m_driveBarViews[c][i].detail ||
                    views[c][i].head  != m_driveBarViews[c][i].head;
        }
    }

    // The lamp's last busy time moves every busy frame, so the views are always
    // stored; only a visible change or a running fade asks for a repaint.
    m_driveBarViews = views;
    m_driveBarFan.SetViews (std::move (views));

    return moved || fading;
}
