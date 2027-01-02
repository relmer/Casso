#pragma once

#include "Pch.h"


class ThemeManager;
class ThemePage;
struct LoadedTheme;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsThemeCatalog
//
//  Fills the Theme page's drop-down with the installed themes.
//
////////////////////////////////////////////////////////////////////////////////

class SettingsThemeCatalog
{
public:
    struct ThemeList
    {
        std::vector<std::string>   ids;
        std::vector<std::wstring>  displayNames;
        int                        activeIndex = -1;
    };

    void  Bind              (ThemeManager * themes, ThemePage * page);
    void  PopulateThemeList ();

    // The list for the page. activeIndex is -1 when the active theme is not
    // one of `themes`. With no themes, the active one is the only entry.
    static ThemeList  GetThemeList (const std::vector<LoadedTheme> & themes, const std::string & activeName);


private:
    ThemeManager  * m_themes = nullptr;
    ThemePage     * m_page   = nullptr;
};
