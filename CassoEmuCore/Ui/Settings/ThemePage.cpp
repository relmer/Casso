#include "Pch.h"

#include "ThemePage.h"

#include "../Chrome/ChromeMetrics.h"
#include "../IDriveCommandSink.h"
#include "Core/UnicodeSymbols.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Anonymous helpers
//
////////////////////////////////////////////////////////////////////////////////

RECT ThemePage::MakeRect (int l, int t, int w, int h)
{
    RECT  rc = { l, t, l + w, t + h };



    return rc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThemePage::ComputePreviewGeometry
//
////////////////////////////////////////////////////////////////////////////////

void ThemePage::ComputePreviewGeometry (const RECT  & availRect,
                                        int           driveBandDp,
                                        RECT        & outPrevRect,
                                        float       & outScale)
{
    int    targetWdp    = kPrevFbWidthDp;
    int    targetHdp    = kPrevTitleBarDp + kPrevNavStripDp + kPrevFbHeightDp + driveBandDp;
    int    availW       = std::max (0, (int) (availRect.right  - availRect.left));
    int    availH       = std::max (0, (int) (availRect.bottom - availRect.top));
    float  targetAspect = (float) targetWdp / (float) targetHdp;
    float  availAspect  = (availH > 0) ? ((float) availW / (float) availH) : 0.0f;
    int    prevW        = 0;
    int    prevH        = 0;



    if (availW <= 0 || availH <= 0)
    {
        outPrevRect = {};
        outScale    = 0.0f;
        return;
    }

    if (availAspect > targetAspect)
    {
        // Height-limited: preview is as tall as available, width
        // shrinks to preserve aspect.
        prevH = availH;
        prevW = (int) ((float) prevH * targetAspect);
    }
    else
    {
        prevW = availW;
        prevH = (int) ((float) prevW / targetAspect);
    }

    outPrevRect.left   = availRect.left + (availW - prevW) / 2;
    outPrevRect.top    = availRect.top  + (availH - prevH) / 2;
    outPrevRect.right  = outPrevRect.left + prevW;
    outPrevRect.bottom = outPrevRect.top  + prevH;
    outScale           = (float) prevW / (float) targetWdp;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThemePage::PaintPreviewWindow
//
////////////////////////////////////////////////////////////////////////////////

void ThemePage::PaintPreviewWindow (IDxuiPainter                         & painter,
                                   IDxuiTextRenderer                    & text,
                                   const RECT                           & availRect,
                                   const CassoTheme                     & theme,
                                   bool                                   hasDisk,
                                   const std::function<const uint32_t * (int &, int &)> & framebufferSource,
                                   const std::function<std::wstring (int)>              & mountedPathSource,
                                   const std::function<WriteProtectInfo (int)>          & writeProtectSource,
                                   const std::function<void (int, DriveWidgetState &)>   & driveActivitySource,
                                   std::array<DriveWidget, 2>           & previewDrives,
                                   DxuiCaptionBar                       & previewCaption,
                                   MainMenu                             & previewMenu,
                                   bool                                 & chromeConfigured,
                                   bool                                   crtMonitor,
                                   bool                                   autoHideDrives,
                                   float                                  pageScale,
                                   uint32_t                               frameArgb,
                                   PreviewSceneRequest                  & outScene)
{
    RECT           fitRect       = availRect;
    RECT           prevRect      = {};
    float          shadowPx      = DxuiShadow::kMarginDip * pageScale;
    float          scale         = 0.0f;
    HRESULT        hr            = S_OK;
    int            prevW         = 0;
    int            prevH         = 0;
    int            titleH        = 0;
    int            navH          = 0;
    int            driveBarH     = 0;
    int            screenH       = 0;
    UINT           effectiveDpi  = 0;
    DxuiDpiScaler  previewScaler;
    auto           ScalePx       = [&scale] (int dp) -> int { return (int) ((float) dp * scale); };



    // Bottom inset: a full/compact drive bar when the machine has a Disk ][
    // controller and the drives are not auto-hidden, else nothing (mirrors
    // the live chrome's Phase D reclaim). Drives both the aspect ratio and
    // the painted band.
    int  driveBandDp = (hasDisk && !autoHideDrives)
        ? (theme.compactDrives ? kPrevDriveBarCmptDp : kPrevDriveBarFullDp)
        : 0;



    // Skeuo hands the drives to the 3D scene in every case, and the monitor
    // too unless the user opted it out -- the same two-step the live chrome
    // makes with DeskSceneActive and CrtMonitorActive.
    bool  scene3d  = !theme.compactDrives;
    bool  sceneCrt = scene3d && crtMonitor;

    outScene = {};

    // Room on every side for the drop shadow, so it stays inside the page.
    InflateRect (&fitRect, -(int) shadowPx, -(int) shadowPx);

    ComputePreviewGeometry (fitRect, driveBandDp, prevRect, scale);
    if (scale <= 0.0f)
    {
        return;
    }

    // A soft shadow, like the one under a menu, lifts the mock window off
    // the page background.
    DxuiShadow::Paint (painter,
                       (float) prevRect.left, (float) prevRect.top,
                       (float) (prevRect.right - prevRect.left), (float) (prevRect.bottom - prevRect.top),
                       0.0f, pageScale);

    prevW = prevRect.right  - prevRect.left;
    prevH = prevRect.bottom - prevRect.top;
    titleH = ScalePx (kPrevTitleBarDp);
    navH = ScalePx (kPrevNavStripDp);
    driveBarH = ScalePx (driveBandDp);
    screenH = std::max (0, prevH - titleH - navH - driveBarH);
    // The preview's controls are laid out at 96 DPI zoomed to the preview's
    // scale.
    previewScaler = DxuiDpiScaler().Zoomed (std::max (0.25f, scale));
    effectiveDpi  = previewScaler.GetDpi();

    // Caption and menu strip: the REAL ones, laid out small.
    //
    // These were hand-drawn before -- a gradient loop, a caption string, three
    // invented system buttons, and a menu that was a literal
    // "File Edit Machine Disk View Help". Two implementations of one thing,
    // and the copy drifted: the app's menu also carries Debug, ahead of Help,
    // and the mock had neither. Painting the actual widgets means it cannot
    // drift again -- a menu added to the app appears here for free.
    //
    // Neither widget needs a window, a command sink or a popup host to lay
    // out and paint; input is what those are for, and a preview takes none.
    {
        RECT           captionDip = {};
        RECT           navPx      = { prevRect.left, prevRect.top + titleH,
                                      prevRect.right, prevRect.top + titleH + navH };

        // The caption takes DIP bounds and scales them itself at paint, so
        // hand it the preview rect divided back down by the same factor.
        captionDip.left   = (int) ((float) prevRect.left / scale);
        captionDip.top    = (int) ((float) prevRect.top / scale);
        captionDip.right  = (int) ((float) prevRect.right / scale);
        captionDip.bottom = captionDip.top + kPrevTitleBarDp;

        // Configured ONCE. ConfigureButtons builds fresh button objects and
        // adopts them, so calling it every paint churned the caption's child
        // list -- and the panel's pointers to the previous, now-destroyed
        // buttons went with it. Layout walked one and took the process down.
        if (!chromeConfigured)
        {
            previewCaption.ConfigureButtons (DxuiCaptionBar::Buttons::MinMaxClose);
            previewCaption.SetTitle         (L"Casso emulator");
            previewCaption.SetMaximized     (false);
            chromeConfigured = true;
        }

        previewCaption.Layout (captionDip, previewScaler);
        previewCaption.Paint  (painter, text, theme);

        // The menu bar is the other convention: PIXEL bounds, with the dpi
        // sizing the glyphs and row. Give it the text renderer or it measures
        // titles with a fallback glyph width and spaces them wrongly.
        ChromeVisualState  menuVisual = {};

        menuVisual.dpi = effectiveDpi;

        previewMenu.SetTextRendererForMeasure (&text);
        previewMenu.Layout                    (navPx, previewScaler);
        previewMenu.PaintStrip                (painter, text, menuVisual, theme);
    }

    // Screen area: live emulator framebuffer, aspect-fit.
    //
    // With the CRT in the scene the picture belongs on curved glass, so the
    // flat rect and its blit are skipped entirely -- but the area is still
    // blacked out first, because the scene composes onto whatever is behind
    // it and the page background showing through the tube would be worse
    // than a dark screen.
    {
        int  screenTop = prevRect.top + titleH + navH;

        // Under the scene this is the DESK the devices stand on, so it takes
        // the theme's own background -- the color the live window clears to.
        // Black would read as a dead screen the size of the whole preview.
        painter.FillRect ((float) prevRect.left, (float) screenTop,
                          (float) prevW, (float) screenH,
                          sceneCrt ? theme.Background() : 0xFF000000);

        if (screenH > 0 && framebufferSource && !sceneCrt)
        {
            int               fbW      = 0;
            int               fbH      = 0;
            const uint32_t  * fbPixels = framebufferSource (fbW, fbH);

            if (fbPixels != nullptr && fbW > 0 && fbH > 0)
            {
                float  srcAspect = (float) fbW / (float) fbH;
                float  dstAspect = (float) prevW / (float) screenH;
                float  drawW     = (float) prevW;
                float  drawH     = (float) screenH;
                float  drawX     = (float) prevRect.left;
                float  drawY     = (float) screenTop;

                if (dstAspect > srcAspect)
                {
                    drawW = drawH * srcAspect;
                    drawX += ((float) prevW - drawW) * 0.5f;
                }
                else
                {
                    drawH = drawW / srcAspect;
                    drawY += ((float) screenH - drawH) * 0.5f;
                }

                HRESULT  hrFb = text.DrawFramebuffer (fbPixels, fbW, fbH,
                                                      drawX, drawY, drawW, drawH);
                IGNORE_RETURN_VALUE (hrFb, S_OK);
            }
        }
    }

    // Drive bar: real DriveWidget instances at preview scale.
    {
        int                driveTop      = prevRect.bottom - driveBarH;
        int                gap           = std::max (1, ScalePx (16));
        ChromeVisualState  visual        = {};
        DriveWidgetState   mount0;
        DriveWidgetState   mount1;
        RECT               previewAnchor = {};
        RECT               probe         = {};
        int                widgetW       = 0;
        int                widgetH       = 0;
        int                totalW        = 0;
        int                startX        = 0;
        int                labelGapPx    = 0;
        int                widgetY       = 0;
        int                d             = 0;

        // Same for the band the 3D drives stand in: the live chrome hides its
        // surface under the scene rather than painting a bar behind them.
        painter.FillRect ((float) prevRect.left, (float) driveTop,
                          (float) prevW, (float) driveBarH,
                          scene3d ? theme.Background() : theme.navStrip);

        // Preview the actual mounted disk paths so the basename
        // label strip reflects the live drive state. Falls back to
        // empty (no label) if the host hasn't wired a source or the
        // drive is empty.

        if (mountedPathSource)
        {
            mount0.mountedImagePath = mountedPathSource (0);
            mount1.mountedImagePath = mountedPathSource (1);
        }

        if (writeProtectSource)
        {
            mount0.writeProtect = writeProtectSource (0);
            mount1.writeProtect = writeProtectSource (1);
        }

        // Head position + activity, sampled from the live drives for the same
        // reason the mounted path is: the preview is the chrome, not a
        // picture of it. A default-constructed state carries the "position
        // unknown" -1, which the head bar refuses to draw a core for, so
        // without this the 2D themes' activity indicator was a bare rail.
        if (driveActivitySource)
        {
            driveActivitySource (0, mount0);
            driveActivitySource (1, mount1);
        }

        mount0.doorState = mount0.mountedImagePath.empty()
            ? DriveWidgetState::Door::Open
            : DriveWidgetState::Door::Closed;
        mount1.doorState = mount1.mountedImagePath.empty()
            ? DriveWidgetState::Door::Open
            : DriveWidgetState::Door::Closed;

        previewDrives[0].SyncFromState (mount0);
        previewDrives[1].SyncFromState (mount1);

        // Layout each preview drive: probe widget[0] for its
        // intrinsic size at the effective DPI, then space the
        // pair horizontally just like
        // LayoutDriveWidgetsInCommandBar does for the live chrome.
        previewAnchor = { 0, 0, 0, 0 };

        previewDrives[0].Layout (previewAnchor, previewScaler);

        probe = previewDrives[0].GetOuterRect();
        widgetW = probe.right  - probe.left;
        widgetH = probe.bottom - probe.top;
        totalW = widgetW * 2 + gap;
        startX = prevRect.left + std::max (0, (prevW - totalW) / 2);
        labelGapPx = std::max (1, ScalePx (2));
        widgetY = prevRect.bottom - widgetH - labelGapPx;

        for (d = 0; d < 2; d++)
        {
            int   widgetX      = startX + d * (widgetW + gap);
            RECT  widgetAnchor = { widgetX, widgetY, widgetX, widgetY };

            previewDrives[(size_t) d].Layout (widgetAnchor, previewScaler);
        }

        visual.dpi        = effectiveDpi;
        visual.nowMs      = 0;
        visual.frameIndex = 0;

        // Only paint the drive widgets when the machine has a Disk ][
        // controller. With none, driveBandDp has already collapsed the
        // bar to nothing -- matching the live chrome's Phase D reclaim.
        // (The widgets were laid out above but go undrawn.)
        if (hasDisk && !scene3d && !autoHideDrives)
        {
            previewDrives[0].Paint (painter, text, theme);
            previewDrives[1].Paint (painter, text, theme);
        }
    }

    // Outer 1px frame so the preview reads as a discrete window on the panel
    // background. It takes the page's button border, which contrasts with the
    // page in light and dark themes alike, where near-black was invisible on
    // a dark page.
    //
    // Drawn LAST, and in the text pass rather than by the painter. Every band
    // fill above spans the full width, and the screen picture is a Direct2D
    // bitmap, which the page draws after all of the painter's fills. A painter
    // outline was covered wherever the picture extends to the edge of the
    // preview, which with auto-hidden drives is both sides of the screen.
    {
        float    frameL = (float) prevRect.left;
        float    frameT = (float) prevRect.top;
        float    frameW = (float) prevW;
        float    frameH = (float) prevH;
        float    edge   = 1.0f;
        HRESULT  hrEdge = S_OK;



        hrEdge = text.FillRect (frameL, frameT, frameW, edge, frameArgb);
        IGNORE_RETURN_VALUE (hrEdge, S_OK);

        hrEdge = text.FillRect (frameL, frameT + frameH - edge, frameW, edge, frameArgb);
        IGNORE_RETURN_VALUE (hrEdge, S_OK);

        hrEdge = text.FillRect (frameL, frameT, edge, frameH, frameArgb);
        IGNORE_RETURN_VALUE (hrEdge, S_OK);

        hrEdge = text.FillRect (frameL + frameW - edge, frameT, edge, frameH, frameArgb);
        IGNORE_RETURN_VALUE (hrEdge, S_OK);
    }

    // Hand the sheet the region to compose into. Full takes the picture and
    // the drives together, exactly as the live scene lays them out; with the
    // CRT opted out only the drive band is the scene's. With auto-hidden
    // drives the scene is the monitor alone, or nothing when the CRT is off.
    if (scene3d && autoHideDrives && sceneCrt)
    {
        outScene.mode   = PreviewSceneMode::MonitorOnly;
        outScene.dpi    = effectiveDpi;
        outScene.rectPx = RECT { prevRect.left, prevRect.top + titleH + navH, prevRect.right, prevRect.bottom };
        outScene.clipPx = outScene.rectPx;
    }
    else if (scene3d && hasDisk && !autoHideDrives)
    {
        outScene.mode   = sceneCrt ? PreviewSceneMode::Full : PreviewSceneMode::DrivesOnly;
        outScene.dpi    = effectiveDpi;
        outScene.rectPx = sceneCrt
            ? RECT { prevRect.left, prevRect.top + titleH + navH, prevRect.right, prevRect.bottom }
            : RECT { prevRect.left, prevRect.bottom - driveBarH, prevRect.right, prevRect.bottom };
        outScene.clipPx = outScene.rectPx;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThemePage::ThemePage
//
//  Registers the label and dropdown into the panel's child list via
//  Adopt so they participate in the IDxuiControl tree (Bounds,
//  Visible, focus, parent pointers). The widgets remain ThemePage-
//  owned members; Adopt is non-owning. Layout positioning still
//  happens in Layout() below via the legacy SetRect calls because
//  the leaf widgets store their rect twice today (m_rect alongside
//  m_boundsDip) and DxuiPanel's layout-policy walk only writes the
//  latter -- closing that duality so DxuiFormLayout can drive
//  positioning end-to-end is Phase 14 work.
//
////////////////////////////////////////////////////////////////////////////////

ThemePage::ThemePage(std::wstring title)
    : DxuiPropertyPage (std::move (title))
{
    Adopt (m_themeLabel);
    Adopt (m_themeDropdown);
    Adopt (m_applyNowButton);
    Adopt (m_crtMonitorCheckbox);
    Adopt (m_autoHideDrivesCheckbox);
    Adopt (m_switchBarCheckbox);

    m_applyNowButton.SetLabel   (L"Apply now");
    m_applyNowButton.SetOnClick ([this] { if (m_onApplyThemeNow) { m_onApplyThemeNow(); } });

    // The CRT monitor opt in/out -- the monitor only; the 3D drives are not
    // optional. The mock window previews it at once, and OK applies it to the
    // real chrome. Enabled only while a skeuomorphic theme is selected.
    m_crtMonitorCheckbox.SetLabel (L"3D CRT monitor (uses more screen space)");
    m_crtMonitorCheckbox.SetSingleLineLabel (true);
    m_crtMonitorCheckbox.SetOnChange ([this] (bool checked)
    {
        if (m_onCrtMonitorToggled) { m_onCrtMonitorToggled (checked); }
    });

    // Auto-hide applies to every theme, flat or desk scene, so this row is
    // never removed.
    m_autoHideDrivesCheckbox.SetLabel (L"Auto-hide drives");
    m_autoHideDrivesCheckbox.SetSingleLineLabel (true);
    m_autoHideDrivesCheckbox.SetOnChange ([this] (bool checked)
    {
        if (m_onAutoHideDrivesToggled) { m_onAutoHideDrivesToggled (checked); }
    });

    // Only the //c and the Apple /// Plus have a switch bar, but the choice is
    // global, so this row is on the page for every machine.
    m_switchBarCheckbox.SetLabel (L"Show the //c and /// Plus switch bar");
    m_switchBarCheckbox.SetSingleLineLabel (true);
    m_switchBarCheckbox.SetOnChange ([this] (bool checked)
    {
        if (m_onSwitchBarToggled) { m_onSwitchBarToggled (checked); }
    });

    // Antialiasing, as SAMPLES rather than a quality word, because that is
    // what the cost is proportional to and the labels can say so. Three stops:
    // the slider carries 0/1/2 and the formatter names them, so the control
    // cannot land between supported counts.
    Adopt (m_aaLabel);
    Adopt (m_aaSlider);

    m_aaLabel.SetText (L"Edge smoothing");

    m_aaSlider.SetRange (0.0f, 2.0f);
    m_aaSlider.SetStep  (1.0f);
    m_aaSlider.SetTickInterval (1.0f);
    m_aaSlider.SetValueFormatter ([] (float v) -> std::wstring
    {
        return (v >= 1.5f) ? L"4x" : ((v >= 0.5f) ? L"2x" : L"Off");
    });
    m_aaSlider.SetOnChange ([this] (float v)
    {
        if (m_onAntiAliasingChanged) { m_onAntiAliasingChanged (SamplesForStop (v)); }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThemePage::SamplesForStop / StopForSamples
//
//  The slider counts stops; everything else counts samples. Kept as a pair so
//  the mapping is written once and cannot drift between the two directions.
//
////////////////////////////////////////////////////////////////////////////////

int ThemePage::SamplesForStop (float stop)
{
    return (stop >= 1.5f) ? 4 : ((stop >= 0.5f) ? 2 : 1);
}


float ThemePage::StopForSamples (int samples)
{
    return (samples >= 4) ? 2.0f : ((samples >= 2) ? 1.0f : 0.0f);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThemePage::UpdateCrtMonitorCheckboxVisible
//
//  The CRT monitor belongs to the skeuomorphic presentation alone, so on a
//  compact theme the checkbox is REMOVED, not disabled: there is no monitor to
//  opt out of, and a grayed control still asks the user to reason about a
//  setting that cannot apply. The rows below close up behind it, which is what
//  the re-layout is for -- an empty gap where the checkbox used to be reads as
//  a rendering fault.
//
//  A layout re-run needs a rect, and the only one that is right is the rect
//  the page was last laid out against; before the first Layout there is none,
//  and none is needed, since that Layout will read the flag.
//
////////////////////////////////////////////////////////////////////////////////

void ThemePage::UpdateCrtMonitorCheckboxVisible()
{
    std::string  selected = GetSelectedThemeId();
    bool         isSkeuo  = !selected.empty()
                            && !CassoTheme::MakeByName (selected).compactDrives;
    bool         changed  = (isSkeuo != m_crtRowShown);



    m_crtRowShown = isSkeuo;
    m_crtMonitorCheckbox.SetVisible (isSkeuo);
    m_crtMonitorCheckbox.SetEnabled (isSkeuo);

    if (changed && m_lastLayoutRect.right > m_lastLayoutRect.left)
    {
        Layout (m_lastLayoutRect, m_scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThemePage::GetSelectedThemeId
//
////////////////////////////////////////////////////////////////////////////////

std::string ThemePage::GetSelectedThemeId() const
{
    bool  hasSelection = (m_activeIndex >= 0 && m_activeIndex < (int) m_themeIds.size());



    // Empty means "no theme selected", which the caller treats as leave the
    // current theme alone.
    return hasSelection ? m_themeIds[(size_t) m_activeIndex] : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThemePage::SetThemes
//
//  Populates the theme dropdown from parallel id and display-name lists.
//
//  Ids and display names are kept SEPARATE because the id is what persists in
//  prefs and what the theme manager is addressed by, while the display name is
//  user-facing and may be localized or renamed without invalidating anyone's
//  saved setting.
//
//  A caller mismatch between the two lists falls back to using the ids as
//  labels rather than failing or truncating. The page stays functional with
//  slightly uglier text, which is a far better outcome than a theme picker
//  that cannot pick a theme.
//
//  The selection callback re-validates its index. It fires from the dropdown,
//  which is driven by user input and by SetSelected, and the id list can be
//  replaced underneath it.
//
////////////////////////////////////////////////////////////////////////////////

void ThemePage::SetThemes (std::vector<std::string>  themeIds,
                           std::vector<std::wstring> displayNames,
                           int                       activeIndex)
{
    m_themeIds    = std::move (themeIds);
    m_activeIndex = activeIndex;

    if (displayNames.size() != m_themeIds.size())
    {
        // Caller mismatch -- fall back to ids as labels so the panel
        // is still functional even if a friendly name table is missing.
        displayNames.clear();
        for (const std::string & id : m_themeIds)
        {
            displayNames.emplace_back (id.begin(), id.end());
        }
    }

    m_themeDropdown.SetItems    (displayNames);
    m_themeDropdown.SetSelected (m_activeIndex);
    m_themeDropdown.SetSelect ([this] (int idx)
    {
        if (idx < 0 || idx >= (int) m_themeIds.size())
        {
            return;
        }

        m_activeIndex = idx;
        UpdateCrtMonitorCheckboxVisible();
        if (m_onThemeSelected)
        {
            m_onThemeSelected (m_themeIds[(size_t) idx]);
        }
    });

    UpdateCrtMonitorCheckboxVisible();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThemePage::Layout
//
//  Arranges the theme row, the desk-scene checkbox, and the preview area.
//
//  Arrangement is driven through the IDxuiControl tree rather than by setting
//  each child's rect directly: a form layout policy assigns the label and
//  field rects, so the page participates in the standard layout contract
//  instead of hand-placing controls.
//
//  Two rects are therefore written in sequence, and the order is deliberate.
//  The form is run against a SINGLE-ROW anchor so it fills exactly one row
//  regardless of page height, then the panel's own bounds are re-set to the
//  full page footprint. The adopted children keep the rects the form's arrange
//  pass gave them; only the panel's stored bounds change.
//
//  The dropdown is then re-fixed to its intended width, because the form
//  policy stretches the field to fill the row and would leave no space for the
//  Apply button. Docking the button immediately to its right keeps both near
//  the left edge, visible no matter how wide the settings window is (FR-132).
//
//  The checkbox row spans label + dropdown + gap + button so its caption
//  cannot truncate against a narrower control.
//
//  The preview rect is clamped so a window narrower or shorter than the
//  padding yields an empty rect rather than an inverted one.
//
////////////////////////////////////////////////////////////////////////////////

void ThemePage::Layout (const RECT & rect, const DxuiDpiScaler & scaler)
{
    int   pad        = scaler.ToPx (kPagePadDp);
    int   rowHeight  = scaler.ToPx (kRowHeightDp);
    int   labelWidth = scaler.ToPx (kLabelWidthDp);
    int   dropWidth  = scaler.ToPx (kDropdownWidthDp);
    int   x          = rect.left + pad;
    int   y          = rect.top  + pad;
    int   rowGap     = scaler.ToPx (8);
    int   previewGap = scaler.ToPx (24);
    // Theme, auto-hide, the switch bar, then edge smoothing, with the CRT
    // opt-in under the theme row only on a skeuomorphic theme -- so the stack
    // above the preview is four rows or five depending on whether the theme
    // has a CRT row.
    int   rowsAbove  = m_crtRowShown ? 5 : 4;
    int   hideRowIdx = m_crtRowShown ? 2 : 1;
    int   aaRowIndex = hideRowIdx + 2;
    int   previewTop = y + rowsAbove * rowHeight + (rowsAbove - 1) * rowGap + previewGap;
    RECT  rowBounds  = { x, y, x + labelWidth + dropWidth, y + rowHeight };
    int   applyGap   = 0;
    int   applyWidth = 0;
    RECT  dropB      = {};
    auto   form       = std::make_unique<DxuiFormLayout> ((float) labelWidth,
                                                          (float) rowHeight,
                                                          0.0f,
                                                          0.0f,
                                                          0.0f);



    m_themeLabel.SetText (L"Theme:");
    form->AddRow         (&m_themeLabel, &m_themeDropdown);
    SetLayout            (std::move (form));

    // Drive arrangement through the IDxuiControl tree. DxuiPanel::Layout
    // writes our own bounds via SetBounds(rect) and then asks the
    // policy to assign label / field rects -- replaces the bespoke
    // m_themeLabel.SetRect / m_themeDropdown.SetRect calls that used
    // to live here. Pass the single-row anchor rect so the form fills
    // exactly one row regardless of how tall the page itself is.
    DxuiPanel::Layout (rowBounds, scaler);

    // Mirror the full page footprint after the policy run so the
    // panel's stored bounds match the page area rather than just the
    // single-row form. The Adopt'd children's bounds (written by the
    // form's Arrange call above) are unaffected.
    DxuiPanel::SetBounds (rect);

    m_themeLabel.Layout (m_themeLabel.GetBounds(), scaler);
    m_themeDropdown.Layout (m_themeDropdown.GetBounds(), scaler);

    // FR-132: the form policy stretches the theme dropdown to fill the
    // row, leaving no room for a button. Re-fix the dropdown to its
    // intended width and dock the "Apply now" button immediately to its
    // right, so both stay near the left of the row (visible regardless of
    // how wide the settings window is).
    applyGap = scaler.ToPx (8);
    applyWidth = scaler.ToPx (88);
    dropB = m_themeDropdown.GetBounds();

    dropB.right = dropB.left + dropWidth;
    m_themeDropdown.SetBounds (dropB);

    m_applyNowButton.Layout (MakeRect ((int) dropB.right + applyGap, (int) dropB.top,
                                       applyWidth, (int) (dropB.bottom - dropB.top)));
    m_applyNowButton.Layout (m_applyNowButton.GetBounds(), scaler);

    // CRT-monitor opt-in row directly under the theme row, spanning the
    // label + dropdown + button width so the caption never truncates.
    {
        RECT  cbRect = MakeRect (x, y + rowHeight + rowGap,
                                 labelWidth + dropWidth + applyGap + applyWidth,
                                 rowHeight);

        m_crtMonitorCheckbox.Layout (cbRect, scaler);
        m_crtMonitorCheckbox.Layout (m_crtMonitorCheckbox.GetBounds(), scaler);

        // Layout writes bounds unconditionally, so re-assert the hidden state
        // the selection put the row in -- a compact theme keeps it away.
        m_crtMonitorCheckbox.SetVisible (m_crtRowShown);
    }

    // Auto-hide row under it, or directly under the theme row on a compact
    // theme, at the same width as the CRT row.
    {
        RECT  cbRect = MakeRect (x, y + (rowHeight + rowGap) * hideRowIdx,
                                 labelWidth + dropWidth + applyGap + applyWidth,
                                 rowHeight);

        m_autoHideDrivesCheckbox.Layout (cbRect, scaler);
        m_autoHideDrivesCheckbox.Layout (m_autoHideDrivesCheckbox.GetBounds(), scaler);
    }

    // The switch bar row under the auto-hide row, at the same width.
    {
        RECT  cbRect = MakeRect (x, y + (rowHeight + rowGap) * (hideRowIdx + 1),
                                 labelWidth + dropWidth + applyGap + applyWidth,
                                 rowHeight);

        m_switchBarCheckbox.Layout (cbRect, scaler);
        m_switchBarCheckbox.Layout (m_switchBarCheckbox.GetBounds(), scaler);
    }

    // Edge-smoothing row under it, laid out on the same grid as the theme row
    // so the label column lines up: label at the left, a short slider beside
    // it (three stops need no width, and a full-width one reads as continuous).
    {
        int   aaTop     = y + (rowHeight + rowGap) * aaRowIndex;
        int   aaSliderW = scaler.ToPx (150);

        m_aaLabel.Layout  (MakeRect (x, aaTop, labelWidth, rowHeight), scaler);
        m_aaLabel.Layout (m_aaLabel.GetBounds(), scaler);

        m_aaSlider.Layout (MakeRect (x + labelWidth, aaTop, aaSliderW, rowHeight), scaler);
        m_aaSlider.Layout (m_aaSlider.GetBounds(), scaler);
    }

    m_lastLayoutRect     = rect;
    m_previewRect.left   = x;
    m_previewRect.top    = previewTop;
    m_previewRect.right  = std::max ((LONG) x, (LONG) (rect.right  - pad));
    m_previewRect.bottom = std::max ((LONG) previewTop, (LONG) (rect.bottom - pad));
    m_scaler             = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Bespoke input + focus shims (OnLButtonDown / OnLButtonUp /
//  OnMouseHover / OnKey / CollectFocusables / AnyDropdownOpen) used
//  to live here. SettingsPanel now dispatches via IDxuiControl::OnMouse /
//  OnKey through DxuiPanel auto fan-out and queries the dropdown
//  directly. The Paint(painter, text, theme) overload stays bespoke
//  because the theme preview window paints between the dropdown box
//  and its menu, which the inherited DxuiPanel walk cannot supply.
//
////////////////////////////////////////////////////////////////////////////////





////////////////////////////////////////////////////////////////////////////////
//
//  ThemePage::Paint
//
//  Draws the controls and the live theme preview.
//
//  The dropdown is painted in TWO parts around the preview -- PaintBase before,
//  PaintMenu last -- so an open dropdown appears above the preview window
//  rather than behind it. Painting it as one call would put the menu underneath.
//
//  The preview tracks the dropdown's HIGHLIGHTED item while it is open, not
//  the committed selection, so both mouse hover and arrow-key navigation
//  update the mock window immediately. That is what makes the picker browsable
//  -- a user sees each theme before choosing it -- and it falls back to the
//  committed value once the dropdown closes.
//
//  The preview drives are initialized lazily and reused, so the mock chrome
//  has real drive widgets to render without building them on every frame.
//
//  A degenerate preview rect is skipped, so a settings window too small to
//  show the preview simply omits it.
//
////////////////////////////////////////////////////////////////////////////////

void ThemePage::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    static NullDriveCommandSink  s_kNullSink;
    int                          previewIndex = 0;



    m_themeDropdown.SetTheme    (&theme);

    m_themeLabel.Paint            (painter, text, theme);
    m_themeDropdown.PaintBase     (painter, text);
    m_applyNowButton.Paint        (painter, text, theme);
    if (m_crtRowShown)
    {
        m_crtMonitorCheckbox.Paint (painter, text, theme);
    }

    m_autoHideDrivesCheckbox.Paint (painter, text, theme);
    m_switchBarCheckbox.Paint      (painter, text, theme);

    m_aaLabel.Paint             (painter, text, theme);
    m_aaSlider.Paint            (painter, text, theme);

    // Live preview tracks the dropdown's effective hovered/highlighted
    // item while open (so mouse hover and arrow-key nav both update
    // the mock window immediately), and falls back to the committed
    // selection when closed. Matches the monitor dropdown live channel.
    previewIndex = m_activeIndex;

    if (m_themeDropdown.IsOpen())
    {
        int  highlighted = m_themeDropdown.GetHighlightIndex();

        if (highlighted >= 0 && highlighted < (int) m_themeIds.size())
        {
            previewIndex = highlighted;
        }
    }

    if (m_previewRect.right > m_previewRect.left &&
        m_previewRect.bottom > m_previewRect.top &&
        previewIndex >= 0 && previewIndex < (int) m_themeIds.size())
    {
        CassoTheme  preview = CassoTheme::MakeByName (m_themeIds[(size_t) previewIndex]);
        bool        hasDisk = false;

        if (!m_previewDrivesInitialized)
        {
            m_previewDrives[0].Initialize (6, 0, &s_kNullSink);
            m_previewDrives[1].Initialize (6, 1, &s_kNullSink);
            m_previewDrivesInitialized = true;
        }

        hasDisk = m_hasDiskSource ? m_hasDiskSource() : true;

        PaintPreviewWindow (painter, text, m_previewRect, preview, hasDisk, m_framebufferSource, m_mountedPathSource, m_writeProtectSource, m_driveActivitySource, m_previewDrives, m_previewCaption, m_previewMenu, m_previewChromeConfigured, m_crtMonitorCheckbox.IsChecked(), m_autoHideDrivesCheckbox.IsChecked(), (float) m_scaler.GetDpi() / 96.0f, theme.ButtonBorder(), m_sceneRequest);

        // The 3D pass runs after the whole panel tree, so it would otherwise
        // land on top of the menu about to be painted below. An in-window
        // menu drops straight down over the preview, so cropping the scene
        // to what is left underneath keeps the live preview alive while the
        // user arrows through the list. A hosted popup is its own window and
        // covers nothing here, which is why GetInWindowMenuRect returns empty
        // for one.
        {
            RECT  menu = m_themeDropdown.GetInWindowMenuRect();

            if (menu.bottom > menu.top && menu.bottom > m_sceneRequest.clipPx.top)
            {
                m_sceneRequest.clipPx.top = std::min (menu.bottom, m_sceneRequest.clipPx.bottom);
            }
        }
    }
    else
    {
        m_sceneRequest = {};
    }

    m_themeDropdown.PaintMenu   (painter, text);
}
