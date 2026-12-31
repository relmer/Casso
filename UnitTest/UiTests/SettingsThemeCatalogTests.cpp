#include "Pch.h"

#include "InMemoryFileSystem.h"

#include "Core/TextEncoding.h"
#include "HResultAssert.h"
#include "Ui/Settings/SettingsThemeCatalog.h"
#include "Ui/Settings/ThemePage.h"
#include "Ui/ThemeManager.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsThemeCatalogTests
//
//  The Theme page's list of installed themes and its selection. Themes are
//  loaded from an in-memory file system.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SettingsThemeCatalogTests)
{
public:

    static constexpr const wchar_t *  kThemesBase = L"C:\\Casso\\Themes";


    static std::vector<LoadedTheme> MakeThemes (const std::vector<std::string> & names)
    {
        std::vector<LoadedTheme>  themes;



        for (const std::string & name : names)
        {
            LoadedTheme  theme;

            theme.name = name;
            themes.push_back (theme);
        }

        return themes;
    }


    static void WriteTheme (InMemoryFileSystem & fs, const std::string & name)
    {
        std::wstring  path = std::wstring (kThemesBase) + L"\\" + TextEncoding::Utf8ToWide (name) + L"\\theme.json";
        std::string   json = std::format (R"({{
            "$cassoThemeVersion": 1,
            "$cassoBuiltIn":      true,
            "name":               "{}",
            "familyId":           "apple2",
            "variantId":          "ii",
            "uiTokens":           {{}},
            "driveVisualProfile": {{ "style":"disk2", "colorway":"beige", "doorAnimation":"x", "syncChannel":"drive-door" }},
            "author":             "Casso",
            "useMicaBackdrop":    false
        }})", name);



        AssertSucceeded (fs.WriteAllText (path, json));
    }


    TEST_METHOD (List_HasEveryThemeInOrderAndTheActiveIndex)
    {
        std::vector<std::string>         names = { "Skeuomorphic", "DarkModern", "Phosphor" };
        SettingsThemeCatalog::ThemeList  list  = SettingsThemeCatalog::GetThemeList (MakeThemes (names), "DarkModern");



        Assert::IsTrue   (list.ids == names);
        Assert::IsTrue   (list.displayNames == std::vector<std::wstring> { L"Skeuomorphic", L"DarkModern", L"Phosphor" });
        Assert::AreEqual (1, list.activeIndex);
    }


    TEST_METHOD (List_AnActiveThemeThatIsNotListedIsNoSelection)
    {
        SettingsThemeCatalog::ThemeList  list = SettingsThemeCatalog::GetThemeList (MakeThemes ({ "Skeuomorphic", "DarkModern" }), "Removed");



        Assert::AreEqual (size_t (2), list.ids.size());
        Assert::AreEqual (-1, list.activeIndex);
    }


    TEST_METHOD (List_WithNoThemesHasTheActiveOne)
    {
        SettingsThemeCatalog::ThemeList  list  = SettingsThemeCatalog::GetThemeList ({}, "Skeuomorphic");
        SettingsThemeCatalog::ThemeList  empty = SettingsThemeCatalog::GetThemeList ({}, "");



        Assert::IsTrue   (list.ids == std::vector<std::string> { "Skeuomorphic" });
        Assert::AreEqual (0, list.activeIndex);
        Assert::IsTrue   (empty.ids.empty());
        Assert::AreEqual (-1, empty.activeIndex);
    }


    TEST_METHOD (List_ANameOutsideAsciiIsDecodedAsUtf8)
    {
        SettingsThemeCatalog::ThemeList  list = SettingsThemeCatalog::GetThemeList (MakeThemes ({ "Caf\xC3\xA9" }), "");



        Assert::AreEqual (std::wstring (L"Caf\x00E9"), list.displayNames[0]);
    }


    TEST_METHOD (Populate_FillsThePage)
    {
        InMemoryFileSystem    fs;
        ThemeManager          themes (fs, kThemesBase);
        ThemePage             page;
        SettingsThemeCatalog  catalog;



        WriteTheme (fs, "Skeuomorphic");
        WriteTheme (fs, "DarkModern");
        AssertSucceeded (themes.Discover());
        AssertSucceeded (themes.Activate ("DarkModern"));

        catalog.Bind (&themes, &page);
        catalog.PopulateThemeList();

        Assert::AreEqual (size_t (2), page.GetThemes().size());
        Assert::AreEqual (std::string ("DarkModern"), page.GetSelectedThemeId());
    }


    TEST_METHOD (Populate_WithNoSourceOrPageChangesNothing)
    {
        InMemoryFileSystem    fs;
        ThemeManager          themes (fs, kThemesBase);
        ThemePage             page;
        SettingsThemeCatalog  catalog;



        page.SetThemes ({ "Before" }, { L"Before" }, 0);

        catalog.Bind (nullptr, &page);
        catalog.PopulateThemeList();

        catalog.Bind (&themes, nullptr);
        catalog.PopulateThemeList();

        Assert::AreEqual (std::string ("Before"), page.GetSelectedThemeId());
    }
};
