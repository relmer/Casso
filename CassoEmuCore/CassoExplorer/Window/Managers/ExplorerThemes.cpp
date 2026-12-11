#include "Pch.h"

#include "CassoExplorer/Window/Managers/ExplorerThemes.h"
#include "AssetBootstrap.h"
#include "CassoExplorer/CassoExplorerCommands.h"
#include "CassoExplorer/CassoExplorerShell.h"
#include "CassoExplorer/CassoExplorerWindow.h"
#include "CassoExplorer/Window/Managers/ExplorerMenus.h"
#include "CassoExplorer/Window/Panes/ExplorerToolbars.h"
#include "CassoExplorer/Window/Managers/ExplorerTips.h"
#include "CassoExplorer/Window/Panes/ExplorerAddressBar.h"
#include "CassoExplorer/Window/Panes/ExplorerListPane.h"
#include "CassoExplorer/Window/Panes/ExplorerTreePane.h"
#include "Seams/IShellIcons.h"
#include "CassoExplorer/Window/Managers/ExplorerTabManager.h"
#include "CassoExplorer/Window/Managers/ExplorerPreviewManager.h"
#include "CassoExplorer/Window/Managers/CassoLinkWizardManager.h"

//  The Theme menu's rows, in order, by the theme each one selects: Casso's
//  themes in Casso's order, then Windows' dark and light and Follow system.
static constexpr const char *  s_kpszThemeRows[] =
{
    CassoExplorerPrefs::kThemeSkeuomorphic,
    CassoExplorerPrefs::kThemeRetroTerminal,
    CassoExplorerPrefs::kThemePhosphor,
    CassoExplorerPrefs::kThemeDarkModern,
    CassoExplorerPrefs::kThemeDark,
    CassoExplorerPrefs::kThemeLight,
    CassoExplorerPrefs::kThemeFollowSystem,
};





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerThemes::ExplorerThemes
//
////////////////////////////////////////////////////////////////////////////////

ExplorerThemes::ExplorerThemes (ExplorerContext & context)
    : m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerThemes::ChooseInitial
//
//  The theme from the preferences, before the window and its widgets exist.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerThemes::ChooseInitial()
{
    AdoptSystemColors();

    m_context.theme = &CassoExplorerShell::ChooseTheme (m_context.prefs.theme, DxuiWindowsThemeColors::Instance().IsDarkMode(), m_lightTheme, m_darkTheme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerThemes::HandleSystemThemeChanged
//
//  Applying a theme sends a theme change to the controls, the window
//  included, so a change that arrives while one is applied is ignored.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerThemes::HandleSystemThemeChanged()
{
    if (m_applying)
    {
        return;
    }

    m_applying = true;

    DxuiWindowsThemeColors::Instance().Refresh();
    Apply();
    m_context.window.Invalidate();

    m_applying = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerThemes::AdoptSystemColors
//
//  The Windows themes take the list surface and the accent from the system
//  each time a theme is chosen, which also picks up an accent changed while
//  the window was away.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerThemes::AdoptSystemColors()
{
    const DxuiWindowsThemeColors::SystemColors &  system = DxuiWindowsThemeColors::Instance().GetSystemColors();



    m_lightTheme.ApplySystemColors (system);
    m_darkTheme.ApplySystemColors  (system);

    //  The caption and the tab row are the window's Mica Alt, and the row under
    //  the tabs lightens it, as Explorer's do.
    m_lightTheme.titleBarTop    = 0x00000000u;
    m_darkTheme.titleBarTop     = 0x00000000u;
    m_lightTheme.titleBarBottom = 0x00000000u;
    m_darkTheme.titleBarBottom  = 0x00000000u;
    m_lightTheme.navStrip       = 0xB3FFFFFFu;
    m_darkTheme.navStrip        = 0x0EFFFFFFu;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerThemes::Apply
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerThemes::Apply()
{
    bool  isCassoTheme = IsCassoThemeName (m_context.prefs.theme);



    AdoptSystemColors();

    m_context.theme = &CassoExplorerShell::ChooseTheme (m_context.prefs.theme, DxuiWindowsThemeColors::Instance().IsDarkMode(), m_lightTheme, m_darkTheme);

    //  A Casso theme supplies the chrome colors and the typography. The
    //  skeuomorphic one has no scene to draw here.
    if (isCassoTheme)
    {
        m_cassoTheme = CassoTheme::MakeByName (m_context.prefs.theme);
        m_context.theme      = &m_cassoTheme;
    }

    //  The typography changes before any bar measures text for the new theme.
    ApplyTypography (isCassoTheme ? m_cassoTheme : CassoTheme());

    //  The menus' icons come in a set per theme.
    m_context.menus.ApplyMenuSvgs();

    m_context.window.SetTheme (m_context.theme);

    m_context.toolbars.ApplyTheme (*m_context.theme);

    if (m_context.toolbars.IsCreated())
    {
        m_context.tips.ApplyTheme (*m_context.theme);
        m_context.addressBar.ApplyTheme (m_context.theme);
    }

    m_context.tabManager.ApplyTheme (*m_context.theme);
    m_context.linkWizard.ApplyTheme (m_context.theme);

    //  An icon with a version for each surface, as a partition's, is drawn
    //  for the theme's.
    {
        uint32_t  background = m_context.theme->Background();
        int       luminance  = (int) (((background >> 16) & 0xFF) * 299 + ((background >> 8) & 0xFF) * 587 + (background & 0xFF) * 114) / 1000;

        m_context.shellIcons.SetDarkSurface (luminance < 128);
        m_context.listPane.SetDarkSurface (luminance < 128);

        //  The tree's nodes have icons from when they were listed, so a
        //  change of surface lists them again.
        if (m_isDark != (luminance < 128) && m_context.treePane.GetControl() != nullptr)
        {
            m_context.treePane.RefreshTree();
        }

        m_isDark = luminance < 128;

        if (m_context.window.GetHwnd() != nullptr)
        {
            DxuiDwm::ApplyImmersiveDarkMode (m_context.window.GetHwnd(), luminance < 128);
        }
    }

    m_context.window.Invalidate();

    if (m_context.app.host != nullptr)
    {
        m_context.app.host->SetInspectorTheme (*m_context.theme);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerThemes::ApplyTypography
//
//  Sets the body face, the text glow and the glyph coloring from a theme. A
//  default CassoTheme, as passed for a Windows theme, has the system face and
//  no glow. All three are process-wide.
//
//  On failure the text is drawn in the system face.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerThemes::ApplyTypography (const CassoTheme & theme)
{
    HRESULT  hr = S_OK;



    hr = AssetBootstrap::ApplyThemeTypography (GetModuleHandleW (nullptr), theme);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerThemes::Preview
//
//  The theme on a row of the Theme menu, in the menu's order, applied while
//  the pointer is over it. A row past the end, or none, changes nothing.
//
//  The theme on a row of the Theme menu, in the menu's order; a theme by
//  its preferences name, written to them.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerThemes::Preview (int index)
{
    if (index < 0 || index >= (int) std::size (s_kpszThemeRows) || m_context.prefs.theme == s_kpszThemeRows[index])
    {
        return;
    }

    Select (s_kpszThemeRows[index]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerThemes::GetCommandTheme
//
////////////////////////////////////////////////////////////////////////////////

const char * ExplorerThemes::GetCommandTheme (int id)
{
    switch (id)
    {
        case CassoExplorerCommands::kThemeLight:         return CassoExplorerPrefs::kThemeLight;
        case CassoExplorerCommands::kThemeDark:          return CassoExplorerPrefs::kThemeDark;
        case CassoExplorerCommands::kThemeSystem:        return CassoExplorerPrefs::kThemeFollowSystem;
        case CassoExplorerCommands::kThemeSkeuomorphic:  return CassoExplorerPrefs::kThemeSkeuomorphic;
        case CassoExplorerCommands::kThemeDarkModern:    return CassoExplorerPrefs::kThemeDarkModern;
        case CassoExplorerCommands::kThemeRetroTerminal: return CassoExplorerPrefs::kThemeRetroTerminal;
        case CassoExplorerCommands::kThemePhosphor:      return CassoExplorerPrefs::kThemePhosphor;
        default:                                         return nullptr;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerThemes::IsCommandChecked
//
//  Follow system is checked for any theme that isn't light, dark or one
//  of Casso's.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerThemes::IsCommandChecked (int id) const
{
    const char *         theme   = GetCommandTheme (id);
    const std::string &  current = m_context.prefs.theme;



    if (theme == nullptr)
    {
        return false;
    }

    if (id == CassoExplorerCommands::kThemeSystem)
    {
        return current != CassoExplorerPrefs::kThemeLight && current != CassoExplorerPrefs::kThemeDark && !IsCassoThemeName (current);
    }

    return current == theme;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerThemes::SelectForCommand
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerThemes::SelectForCommand (int id)
{
    const char *  theme = GetCommandTheme (id);



    if (theme != nullptr)
    {
        Select (theme);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerThemes::Select
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerThemes::Select (const char * name)
{
    m_context.prefs.theme = name;
    Apply();

    //  A Casso theme brings its own CRT effects to a picture preview.
    m_context.preview.GetPicture().UpdateCrtPicture (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerThemes::IsCassoThemeName
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerThemes::IsCassoThemeName (const std::string & name)
{
    return name == CassoExplorerPrefs::kThemeSkeuomorphic
        || name == CassoExplorerPrefs::kThemeDarkModern
        || name == CassoExplorerPrefs::kThemeRetroTerminal
        || name == CassoExplorerPrefs::kThemePhosphor;
}
