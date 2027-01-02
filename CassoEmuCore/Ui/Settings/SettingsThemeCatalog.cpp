#include "Pch.h"

#include "SettingsThemeCatalog.h"

#include "ThemePage.h"

#include "Core/TextEncoding.h"
#include "Ui/ThemeManager.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Bind
//
////////////////////////////////////////////////////////////////////////////////

void SettingsThemeCatalog::Bind (ThemeManager * themes, ThemePage * page)
{
    m_themes = themes;
    m_page   = page;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetThemeList
//
////////////////////////////////////////////////////////////////////////////////

SettingsThemeCatalog::ThemeList SettingsThemeCatalog::GetThemeList (
    const std::vector<LoadedTheme> & themes,
    const std::string              & activeName)
{
    ThemeList  list;



    for (const LoadedTheme & theme : themes)
    {
        if (theme.name == activeName)
        {
            list.activeIndex = (int) list.ids.size();
        }

        list.ids.push_back          (theme.name);
        list.displayNames.push_back (TextEncoding::Utf8ToWide (theme.name));
    }

    if (list.ids.empty() && !activeName.empty())
    {
        list.ids.push_back          (activeName);
        list.displayNames.push_back (TextEncoding::Utf8ToWide (activeName));
        list.activeIndex = 0;
    }

    return list;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PopulateThemeList
//
////////////////////////////////////////////////////////////////////////////////

void SettingsThemeCatalog::PopulateThemeList()
{
    ThemeList  list;



    if (m_themes == nullptr || m_page == nullptr)
    {
        return;
    }

    list = GetThemeList (m_themes->GetAvailableThemes(), m_themes->GetActiveThemeName());

    m_page->SetThemes (std::move (list.ids), std::move (list.displayNames), list.activeIndex);
}
