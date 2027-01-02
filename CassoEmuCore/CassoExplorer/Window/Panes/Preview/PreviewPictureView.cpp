#include "Pch.h"

#include "CassoExplorer/Window/Panes/Preview/PreviewPictureView.h"
#include "CassoExplorer/CassoExplorerNamedControl.h"
#include "CassoExplorer/CassoExplorerWindow.h"
#include "Config/CrtPresets.h"
#include "Config/CrtResolver.h"
#include "Core/TextEncoding.h"
#include "Config/Win32FileSystem.h"
#include "Core/PathResolver.h"
#include "CassoExplorer/Window/ExplorerMetrics.h"
#include "CassoExplorer/Window/Managers/ExplorerLayout.h"
#include "CassoExplorer/Window/Managers/ExplorerInput.h"
#include "CassoExplorer/Window/Panes/ExplorerPane.h"
#include "CassoExplorer/Window/Managers/ExplorerThemes.h"
#include "CassoExplorer/Window/Managers/ExplorerPreviewManager.h"
#include "CassoExplorer/Window/Managers/ExplorerMenus.h"
#include "Seams/IHostDialogs.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::PreviewPictureView
//
////////////////////////////////////////////////////////////////////////////////

PreviewPictureView::PreviewPictureView (ExplorerPreviewManager & manager, ExplorerContext & context)
    : PreviewView (manager, context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::Create
//
////////////////////////////////////////////////////////////////////////////////

void PreviewPictureView::Create()
{
    CassoExplorerNamedControl<DxuiFramebufferView>  * picture = m_context.window.CreateChild<CassoExplorerNamedControl<DxuiFramebufferView>>();



    picture->SetAccessibleName (L"Picture preview");
    m_picture = picture;

    m_context.window.SetMouseHandler (m_picture, [this] (const DxuiMouseEvent & ev) { return HandlePictureMouse (ev); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::Configure
//
//  A picture fills the pane at any size, as Explorer's preview does, not
//  only at whole multiples of its own.
//
////////////////////////////////////////////////////////////////////////////////

void PreviewPictureView::Configure()
{
    m_picture->SetZoom    (1.0f);
    m_picture->SetScaling (false, true);
    m_picture->SetSharp   (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::Layout
//
////////////////////////////////////////////////////////////////////////////////

void PreviewPictureView::Layout (const RECT & content)
{
    int  insetPx = m_context.scaler.ToPx (ExplorerMetrics::kPictureInsetDip);



    m_picture->Layout (RECT { content.left + insetPx, content.top + insetPx, content.right - insetPx, content.bottom - insetPx }, m_context.scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::Hide
//
////////////////////////////////////////////////////////////////////////////////

void PreviewPictureView::Hide()
{
    m_picture->SetVisible (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::UpdateScrollbarHover
//
////////////////////////////////////////////////////////////////////////////////

bool PreviewPictureView::UpdateScrollbarHover (POINT at)
{
    return m_picture->SetScrollbarHover (at);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::TickScrollbars
//
////////////////////////////////////////////////////////////////////////////////

bool PreviewPictureView::TickScrollbars (int64_t nowMs)
{
    bool  moved    = m_picture->TickScrollbars (nowMs);
    bool  advanced = TickFrames (nowMs);



    return moved || advanced;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::IsAnimating
//
//  Whether the view shows an animated picture, whose frames change on the
//  window's tick.
//
////////////////////////////////////////////////////////////////////////////////

bool PreviewPictureView::IsAnimating() const
{
    const PreviewContent  & preview = m_context.browser.GetPreviewer().GetPreview();



    return !m_paused && m_picture->IsVisible() && preview.kind == PreviewContent::Kind::Picture && preview.frames.size() > 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::TickFrames
//
//  The next frame once the shown one's delay is up, the animation looping
//  back to its first. The first tick after a picture is shown starts the
//  shown frame's delay. After a late tick, the next frame is shown for its
//  whole delay, and no frames are skipped to catch up.
//
////////////////////////////////////////////////////////////////////////////////

bool PreviewPictureView::TickFrames (int64_t nowMs)
{
    const PreviewContent  & preview = m_context.browser.GetPreviewer().GetPreview();



    if (!IsAnimating() || m_frame >= preview.frames.size())
    {
        return false;
    }

    if (m_frameDueMs == 0)
    {
        m_frameDueMs = nowMs + GetFrameDelay (preview.frames[m_frame]);
        return false;
    }

    if (nowMs < m_frameDueMs)
    {
        return false;
    }

    m_frame      = (m_frame + 1) % preview.frames.size();
    m_frameDueMs = std::max (m_frameDueMs + GetFrameDelay (preview.frames[m_frame]), nowMs);

    m_picture->SetFramebuffer (preview.frames[m_frame].bgra.data(), preview.width, preview.height, preview.pixelAspect);
    UpdateCrtPicture (true);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::GetShownPixels
//
//  The frame of an animated picture the view shows, or the picture.
//
////////////////////////////////////////////////////////////////////////////////

const std::vector<uint32_t> & PreviewPictureView::GetShownPixels() const
{
    const PreviewContent  & preview = m_context.browser.GetPreviewer().GetPreview();



    return (m_frame < preview.frames.size()) ? preview.frames[m_frame].bgra : preview.bgra;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::GetFrameDelay
//
//  A delay under kMinFrameDelayMs becomes kSlowFrameDelayMs, as in web
//  browsers, since a screen can't draw frames that fast.
//
////////////////////////////////////////////////////////////////////////////////

int PreviewPictureView::GetFrameDelay (const PictureFrame & frame)
{
    return (frame.delayMs < kMinFrameDelayMs) ? kSlowFrameDelayMs : frame.delayMs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::Fill
//
//  A picture preview's frame, drawn through the CRT pass. Any other preview
//  clears the view, unless the view is showing a shell preview's thumbnail.
//
////////////////////////////////////////////////////////////////////////////////

void PreviewPictureView::Fill (const PreviewContent & preview, bool picture, bool keepShellPicture)
{
    if (picture)
    {
        m_frame      = 0;
        m_frameDueMs = 0;
        m_paused     = false;

        m_picture->SetFramebuffer (preview.bgra.data(), preview.width, preview.height, preview.pixelAspect);
        UpdateCrtPicture (true);

        //  An animation's frames change on the window's tick, which
        //  otherwise waits for input to start it.
        if (preview.frames.size() > 1)
        {
            m_context.window.ArmTick();
        }
    }
    else if (!keepShellPicture)
    {
        m_picture->Clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::ShowFramebuffer
//
////////////////////////////////////////////////////////////////////////////////

void PreviewPictureView::ShowFramebuffer (const std::vector<uint32_t> & bgra, int width, int height)
{
    m_picture->SetFramebuffer (bgra.data(), width, height);
    m_picture->SetVisible (m_context.preview.IsShown());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::Clear
//
////////////////////////////////////////////////////////////////////////////////

void PreviewPictureView::Clear()
{
    m_picture->Clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::SetVisible
//
////////////////////////////////////////////////////////////////////////////////

void PreviewPictureView::SetVisible (bool visible)
{
    m_picture->SetVisible (visible);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::SetZoom
//
////////////////////////////////////////////////////////////////////////////////

void PreviewPictureView::SetZoom (float zoom)
{
    m_picture->SetZoom (zoom);
    UpdateCrtPicture (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::HandlePictureMouse
//
//  The picture's mouse handler. A right-click opens the picture's menu
//  where it has one; a press the picture takes moves focus to the preview.
//  A left click on an animation, away from its scrollbars, starts or stops
//  it. A press that moves more than kClickSlopDip pans the picture instead.
//
////////////////////////////////////////////////////////////////////////////////

bool PreviewPictureView::HandlePictureMouse (const DxuiMouseEvent & ev)
{
    POINT  point     = ev.positionDip;
    bool   press     = ev.kind == DxuiMouseEventKind::Down;
    bool   release   = ev.kind == DxuiMouseEventKind::Up && ev.button == DxuiMouseButton::Left;
    bool   animation = m_context.browser.GetPreviewer().GetPreview().frames.size() > 1;
    bool   clicked   = false;
    bool   handled   = false;



    if (press && ev.button == DxuiMouseButton::Right && m_context.browser.GetPreviewer().GetMonitorChoice().CanTogglePictureColor())
    {
        m_context.input.SetFocusPane (ExplorerPane::Preview);
        m_menuArmed = true;
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Up && ev.button == DxuiMouseButton::Right && m_menuArmed)
    {
        m_menuArmed = false;

        if (ExplorerLayout::Contains (m_picture->GetBounds(), point))
        {
            ShowContextMenu (point.x, point.y);
        }

        return true;
    }

    m_menuArmed = m_menuArmed && ev.kind != DxuiMouseEventKind::Leave;

    if (press && ev.button == DxuiMouseButton::Left && animation && !m_picture->IsOverScrollbar (point))
    {
        m_pressed = true;
        m_pressAt = point;
    }

    if (release)
    {
        clicked   = m_pressed && std::abs (point.x - m_pressAt.x) <= kClickSlopDip && std::abs (point.y - m_pressAt.y) <= kClickSlopDip;
        m_pressed = false;
    }

    handled = m_picture->OnMouse (ev) || (press && m_pressed);

    if (clicked)
    {
        TogglePlayback();
        handled = true;
    }

    if (press && handled)
    {
        m_context.input.SetFocusPane (ExplorerPane::Preview);
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::TogglePlayback
//
//  Stops the animation on the current frame, or starts it again from that
//  frame, which then stays up for its whole delay.
//
////////////////////////////////////////////////////////////////////////////////

void PreviewPictureView::TogglePlayback()
{
    m_paused     = !m_paused;
    m_frameDueMs = 0;

    if (!m_paused)
    {
        m_context.window.ArmTick();
    }

    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::GetCursorForPoint
//
//  ExplorerInput::GetCursorForPoint calls this after the address bar's and
//  the preview splitter's lookups.
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR PreviewPictureView::GetCursorForPoint (POINT clientPx) const
{
    if (!m_picture->IsVisible() || !ExplorerLayout::Contains (m_picture->GetBounds(), clientPx))
    {
        return nullptr;
    }

    return m_picture->GetCursorForPoint (clientPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::TryGetScrollbarMenu
//
////////////////////////////////////////////////////////////////////////////////

bool PreviewPictureView::TryGetScrollbarMenu (const DxuiMouseEvent & ev, std::vector<DxuiPopupMenuItem> & outItems) const
{
    if (!m_picture->IsVisible() || !ExplorerLayout::Contains (m_picture->GetBounds(), ev.positionDip))
    {
        return false;
    }

    outItems = m_picture->GetScrollbarMenu (ev.positionDip);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::GetMonitor
//
//  The monitor chosen in Casso Explorer, or green, the phosphor of Casso's
//  monitors, when none has been.
//
////////////////////////////////////////////////////////////////////////////////

PicturePreview::Monitor PreviewPictureView::GetMonitor() const
{
    for (int index = 0; index < PicturePreview::kMonitorCount; index++)
    {
        if (m_context.prefs.previewMonitor == CassoExplorerPrefs::kMonitorNames[index])
        {
            return (PicturePreview::Monitor) index;
        }
    }

    return PicturePreview::Monitor::Green;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::GetCrtDefaults
//
//  The effects of the Casso theme Casso Explorer is in, as Casso extracts it
//  to its folder; the retro theme's under Light, Dark and Follow Windows.
//  Null, the effects' defaults, when Casso has not extracted its themes.
//
////////////////////////////////////////////////////////////////////////////////

const ThemeCrtDefaults * PreviewPictureView::GetCrtDefaults()
{
    bool             casso = ExplorerThemes::IsCassoThemeName (m_context.prefs.theme);
    std::string      name  = casso ? m_context.prefs.theme : std::string (CassoExplorerPrefs::kThemeRetroTerminal);
    Win32FileSystem  fs;
    ThemeLoadError   error;
    std::wstring     dir;
    HRESULT          hr    = S_OK;



    if (name != m_crtThemeName)
    {
        m_crtThemeName  = name;
        m_crtTheme      = LoadedTheme();
        dir             = (PathResolver::GetDataFolder() / L"Themes" / TextEncoding::Utf8ToWide (name)).wstring();
        hr              = ThemeLoader::Load (fs, dir, m_crtTheme, error);
        m_crtThemeValid = SUCCEEDED (hr);
    }

    return m_crtThemeValid ? &m_crtTheme.crtDefaults : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::UpdateCrtPicture
//
//  The picture drawn through Casso's CRT pass on the picture's monitor, at
//  the view's drawn size, again only when that size changed unless `force`.
//  An animation's frame is the one shown. Each frame is drawn by itself, so
//  persistence, which blends a frame into the next, is left out. The picture's glow spills past its edges, into a
//  black margin drawn around it.
//  With the CRT effect turned off, the picture is drawn as its pixels.
//
////////////////////////////////////////////////////////////////////////////////

void PreviewPictureView::UpdateCrtPicture (bool force)
{
    const PreviewContent   & preview  = m_context.browser.GetPreviewer().GetPreview();
    int                      width    = 0;
    int                      height   = 0;
    int                      margin   = 0;
    CrtResolved              resolved;
    CrtParams                params;
    std::vector<uint32_t>    drawn;
    HRESULT                  hr       = S_OK;
    auto                     found    = m_context.prefs.crtOverrides.end();



    if (preview.kind != PreviewContent::Kind::Picture || preview.bgra.empty() || m_context.window.GetPopupHost() == nullptr)
    {
        return;
    }

    if (!m_context.prefs.previewCrt)
    {
        m_picture->SetDisplayImage (std::vector<uint32_t>(), 0, 0);
        m_crtWidth  = 0;
        m_crtHeight = 0;
        return;
    }

    m_picture->GetScaledSize (width, height);

    if (width <= 0 || height <= 0 || (!force && width == m_crtWidth && height == m_crtHeight))
    {
        return;
    }

    found    = m_context.prefs.crtOverrides.find (CassoExplorerPrefs::kMonitorNames[(int) m_context.browser.GetPreviewer().GetMonitorChoice().GetPictureMonitor()]);
    resolved = CrtResolver::Resolve (CrtPresets::GetPreset (PicturePreview::GetPresetIndex (m_context.browser.GetPreviewer().GetMonitorChoice().GetPictureMonitor())), GetCrtDefaults(),
                                     (found != m_context.prefs.crtOverrides.end()) ? found->second : CrtOverrides());
    params             = MakeCrtParams (resolved, (float) width, (float) height);
    params.persistence = 0.0f;
    params.sourceLines = (float) PicturePreview::GetScanlines (preview.height);

    hr = m_crtPicture.Render (m_context.window.GetPopupHost()->GetDevice(), m_context.window.GetPopupHost()->GetContext(), GetShownPixels(), preview.width, preview.height,
                              width, height, params, drawn, margin);

    if (SUCCEEDED (hr))
    {
        m_picture->SetDisplayImage (std::move (drawn), width + 2 * margin, height + 2 * margin, margin);
        m_crtWidth  = width;
        m_crtHeight = height;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::SelectMonitor
//
//  The picture drawn again on the monitor, in the custom monitor's saved
//  color for that one, which is saved for the next start, apart from
//  Casso's.
//
////////////////////////////////////////////////////////////////////////////////

void PreviewPictureView::SelectMonitor (PicturePreview::Monitor monitor)
{
    m_context.prefs.previewMonitor = CassoExplorerPrefs::kMonitorNames[(int) monitor];
    m_context.browser.GetPreviewer().GetMonitorChoice().SetPreviewMonitor (monitor, m_context.prefs.previewCustomArgb);
    m_manager.FillPreview();
    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::ShowForm
//
//  A double hi-res picture drawn in color or as its bits, on the monitor that
//  form is drawn on; the form already drawn is left as it is, so one of the
//  two is always the one drawn.
//
////////////////////////////////////////////////////////////////////////////////

void PreviewPictureView::ShowForm (bool color)
{
    if ((m_context.browser.GetPreviewer().GetPreview().pictureMode != PicturePreview::Mode::DoubleHiResMono) != color && m_context.browser.GetPreviewer().GetMonitorChoice().TogglePictureColor())
    {
        m_manager.FillPreview();
        m_context.window.Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::ShowContextMenu
//
//  Color and Monochrome for a double hi-res picture, one of them checked;
//  the choice lasts for this picture.
//
////////////////////////////////////////////////////////////////////////////////

void PreviewPictureView::ShowContextMenu (int x, int y)
{
    std::vector<DxuiPopupMenuItem>  items;
    bool                            color = m_context.browser.GetPreviewer().GetPreview().pictureMode != PicturePreview::Mode::DoubleHiResMono;



    m_context.menus.GetMenuCommands().clear();

    for (bool asColor : { true, false })
    {
        m_context.menus.AddMenuCommand (items, asColor ? L"&Color" : L"&Monochrome", [this, asColor]() { ShowForm (asColor); });

        m_context.menus.GetMenuCommands().back()->radio     = true;
        m_context.menus.GetMenuCommands().back()->isChecked = [color, asColor]() { return color == asColor; };
    }

    items.push_back (DxuiPopupMenuItem::ForSeparator());
    m_context.menus.AddMenuCommand (items, L"&Save picture as...", [this]() { SavePicture(); });

    DxuiContextMenu::Show (*m_context.window.GetPopupHost(), x, y, std::move (items));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::ShowKeyboardMenu
//
//  The right-click menu, at the picture's top left, for a picture whose
//  form can be switched.
//
////////////////////////////////////////////////////////////////////////////////

bool PreviewPictureView::ShowKeyboardMenu()
{
    RECT  bounds = m_picture->GetBounds();



    if (!m_picture->IsVisible() || !m_context.browser.GetPreviewer().GetMonitorChoice().CanTogglePictureColor())
    {
        return false;
    }

    ShowContextMenu (bounds.left, bounds.top);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::ToggleCrt
//
//  The CRT effect turned on or off for every picture preview, and saved
//  for the next start.
//
////////////////////////////////////////////////////////////////////////////////

void PreviewPictureView::ToggleCrt()
{
    m_context.prefs.previewCrt = !m_context.prefs.previewCrt;

    UpdateCrtPicture (true);
    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewPictureView::SavePicture
//
//  The picture as the preview decodes it, on the monitor it is drawn for,
//  without the CRT effects, at its rendered size. The file name starts as
//  the selected entry's.
//
////////////////////////////////////////////////////////////////////////////////

void PreviewPictureView::SavePicture()
{
    const PreviewContent        & preview  = m_context.browser.GetPreviewer().GetPreview();
    const std::vector<int>      & selected = m_context.browser.GetSelectedRows();
    HRESULT                       hr       = S_OK;
    std::filesystem::path         picked;
    bool                          chosen   = false;
    FileDialogSpec                spec;
    std::vector<Byte>             png;
    std::wstring                  name     = L"Picture";



    BAIL_OUT_IF (preview.kind != PreviewContent::Kind::Picture || preview.bgra.empty() || m_context.app.fs == nullptr, S_OK);

    if (selected.size() == 1 && selected[0] >= 0 && (size_t) selected[0] < m_context.browser.GetRows().size())
    {
        name = m_context.browser.GetRows()[(size_t) selected[0]].name;
    }

    spec.filters          = { FileDialogFilter { L"PNG images (*.png)", L"*.png" } };
    spec.clientGuid       = s_kSavePictureGuid;
    spec.defaultFileName  = name + L".png";
    spec.defaultExtension = L"png";
    spec.title            = L"Save picture as";

    hr = m_context.dialogs.PickFileToSave (m_context.window.GetHwnd(), spec, picked, chosen);
    CHR (hr);
    BAIL_OUT_IF (!chosen, S_OK);

    hr = PicturePreview::EncodePng (preview.bgra, preview.width, preview.height, png);
    CHR (hr);

    hr = m_context.app.fs->WriteAllText (picked.wstring(), std::string (png.begin(), png.end()));
    CHR (hr);

Error:
    if (FAILED (hr))
    {
        m_context.window.ShowMessage (L"The picture could not be saved.", MB_ICONERROR);
    }
}
