#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../UiTests/InMemoryFileSystem.h"
#include "CassoExplorer/Model/CassoExplorerPrefs.h"
#include "CassoExplorer/Model/CatalogModel.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "Config/GlobalUserPrefs.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefsTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoExplorerPrefsTests)
{
public:

    static constexpr const wchar_t *  kBase = L"C:\\Users\\me\\AppData\\Local\\Casso";



    static void WriteCassoTheme (InMemoryFileSystem & fs, const char * theme)
    {
        std::string  text = std::string ("{ \"global\": { \"activeTheme\": \"") + theme + "\" }, \"machines\": {} }";

        AssertSucceeded (fs.WriteAllText (GlobalUserPrefs::GetFilePath (kBase), text));
    }



    TEST_METHOD (Defaults_WhenNothingIsStored)
    {
        InMemoryFileSystem  fs;
        CassoExplorerPrefs  prefs;

        AssertSucceeded (prefs.Load (kBase, fs));

        Assert::AreEqual (std::string (CassoExplorerPrefs::kThemeFollowSystem), prefs.theme);
        Assert::IsFalse  (prefs.previewVisible, L"the pane starts closed, for automatic preview to open");
        Assert::IsTrue   (prefs.autoPreview);
        Assert::AreEqual (std::string (CassoExplorerPrefs::kNamingDescriptive), prefs.hostNaming);
        Assert::IsFalse  (prefs.placement.valid);
        Assert::AreEqual (CassoExplorerPrefs::kDefaultTreeWidthDip, prefs.treeWidthDip);
        Assert::IsTrue   (prefs.tabs.empty());
        Assert::IsTrue   (prefs.treeCassoOpen, L"the Casso node starts open");
        Assert::IsFalse  (prefs.treeCassoLinkOpen, L"the CassoLink node starts closed");
    }



    TEST_METHOD (RoundTrip_EveryField)
    {
        InMemoryFileSystem  fs;
        CassoExplorerPrefs  saved;
        CassoExplorerPrefs  loaded;

        saved.theme               = CassoExplorerPrefs::kThemeDark;
        saved.previewVisible      = true;
        saved.autoPreview         = false;
        saved.hostNaming          = CassoExplorerPrefs::kNamingCiderPress;
        saved.folderViews.Remember (L"C:\\Disks", DxuiListView::View::Tiles);
        saved.placement.x         = 10;
        saved.placement.y         = 20;
        saved.placement.w         = 800;
        saved.placement.h         = 600;
        saved.placement.maximized = true;
        saved.placement.valid     = true;
        saved.treeWidthDip        = 300;
        saved.previewWidthDip     = 400;
        saved.treeCassoOpen       = false;
        saved.treeCassoLinkOpen   = true;
        saved.typedPaths.push_back (L"C:\\Disks\\Merlin.po");
        saved.typedPaths.push_back (L"C:\\Games");
        saved.searchHistory.push_back (L"wizardry.code");
        saved.columnWidthsDip = { 240, 0, 90 };
        saved.tabs.push_back (Location::MakeHostFolder (L"C:\\Disks"));
        saved.tabs.push_back (Location::MakeDiskDirectory (L"C:\\Disks\\a.po", "SUBDIR"));
        saved.tabs.push_back (Location::MakeRoot (TreeModel::kThisPcRootId));

        AssertSucceeded (saved.Save (kBase, fs));
        AssertSucceeded (loaded.Load (kBase, fs));

        Assert::AreEqual (saved.theme, loaded.theme);
        Assert::IsTrue   (loaded.previewVisible);
        Assert::IsFalse  (loaded.autoPreview);
        Assert::AreEqual (saved.hostNaming, loaded.hostNaming);
        Assert::IsTrue   (loaded.folderViews.GetView (L"c:\\disks\\", FolderViews::FolderType::Generic) == DxuiListView::View::Tiles);
        Assert::AreEqual (10,  loaded.placement.x);
        Assert::AreEqual (600, loaded.placement.h);
        Assert::IsTrue   (loaded.placement.maximized);
        Assert::IsTrue   (loaded.placement.valid);
        Assert::AreEqual (300, loaded.treeWidthDip);
        Assert::AreEqual (400, loaded.previewWidthDip);
        Assert::IsFalse  (loaded.treeCassoOpen);
        Assert::IsTrue   (loaded.treeCassoLinkOpen);
        Assert::AreEqual ((size_t) 3, loaded.tabs.size());
        Assert::IsTrue   (loaded.tabs[1] == Location::MakeDiskDirectory (L"C:\\Disks\\a.po", "SUBDIR"));
        Assert::IsTrue   (loaded.tabs[2] == Location::MakeRoot (TreeModel::kThisPcRootId), L"A root's tab comes back");
        Assert::AreEqual ((size_t) 3, loaded.columnWidthsDip.size());
        Assert::AreEqual (240, loaded.columnWidthsDip[0]);
        Assert::AreEqual (0,   loaded.columnWidthsDip[1], L"A column that fits itself stores nothing");
        Assert::AreEqual (90,  loaded.columnWidthsDip[2]);
        Assert::AreEqual ((size_t) 2, loaded.typedPaths.size());
        Assert::AreEqual (std::wstring (L"C:\\Disks\\Merlin.po"), loaded.typedPaths[0]);
        Assert::AreEqual (std::wstring (L"C:\\Games"),            loaded.typedPaths[1]);
        Assert::AreEqual ((size_t) 1, loaded.searchHistory.size());
        Assert::AreEqual (std::wstring (L"wizardry.code"), loaded.searchHistory[0]);
    }



    //  The picture preview's monitor and its changed effects come back as
    //  saved; a monitor with nothing changed stores nothing, and an unknown
    //  monitor's name is not read.
    TEST_METHOD (RoundTrip_PreviewMonitorAndEffects)
    {
        InMemoryFileSystem  fs;
        CassoExplorerPrefs  saved;
        CassoExplorerPrefs  loaded;
        CrtOverrides        amber;

        amber.brightness       = 1.5f;
        amber.scanlinesEnabled = false;

        saved.previewMonitor        = "amber";
        saved.crtOverrides["amber"] = amber;
        saved.crtOverrides["green"] = CrtOverrides();

        AssertSucceeded (saved.Save (kBase, fs));
        AssertSucceeded (loaded.Load (kBase, fs));

        Assert::AreEqual (std::string ("amber"), loaded.previewMonitor);
        Assert::AreEqual ((size_t) 1, loaded.crtOverrides.size(), L"An empty set of changes is not saved");
        Assert::IsTrue   (loaded.crtOverrides["amber"] == amber);
    }



    //  The custom monitor, its color and its effects come back as saved.
    TEST_METHOD (RoundTrip_CustomMonitorAndColor)
    {
        InMemoryFileSystem  fs;
        CassoExplorerPrefs  saved;
        CassoExplorerPrefs  loaded;
        CrtOverrides        custom;

        custom.bloomEnabled = true;

        saved.previewMonitor         = "custom";
        saved.previewCustomArgb      = 0xFF123456;
        saved.crtOverrides["custom"] = custom;

        AssertSucceeded (saved.Save (kBase, fs));
        AssertSucceeded (loaded.Load (kBase, fs));

        Assert::AreEqual (std::string ("custom"), loaded.previewMonitor);
        Assert::AreEqual (0xFF123456u, loaded.previewCustomArgb);
        Assert::IsTrue   (loaded.crtOverrides["custom"] == custom);
    }



    //  A folder keeps its sort and grouping with its view; a folder never
    //  given one opens by name, up, ungrouped, in its type's view.
    TEST_METHOD (FolderViews_KeepSortAndGroupPerFolder)
    {
        InMemoryFileSystem  fs;
        CassoExplorerPrefs  saved;
        CassoExplorerPrefs  loaded;
        FolderViewEntry     entry;

        entry                 = saved.folderViews.GetEntry (L"C:\\Disks", FolderViews::FolderType::Generic);
        entry.sortColumn      = 3;
        entry.sortDescending  = true;
        entry.groupBy         = 2;
        entry.groupDescending = true;
        saved.folderViews.Remember (entry);

        //  A later view change keeps the rest.
        saved.folderViews.Remember (L"c:\\disks", DxuiListView::View::Tiles);

        AssertSucceeded (saved.Save (kBase, fs));
        AssertSucceeded (loaded.Load (kBase, fs));

        entry = loaded.folderViews.GetEntry (L"C:\\Disks\\", FolderViews::FolderType::Generic);
        Assert::IsTrue   (entry.view == DxuiListView::View::Tiles);
        Assert::AreEqual (3, entry.sortColumn);
        Assert::IsTrue   (entry.sortDescending);
        Assert::AreEqual (2, entry.groupBy);
        Assert::IsTrue   (entry.groupDescending);

        entry = loaded.folderViews.GetEntry (L"C:\\Other", FolderViews::FolderType::Pictures);
        Assert::IsTrue   (entry.view == FolderViews::GetDefaultView (FolderViews::FolderType::Pictures));
        Assert::AreEqual (0, entry.sortColumn);
        Assert::IsFalse  (entry.sortDescending);
        Assert::AreEqual (0, entry.groupBy);
    }



    //  A folder's own column widths come back with it; another folder has none.
    TEST_METHOD (FolderViews_KeepColumnWidthsPerFolder)
    {
        InMemoryFileSystem  fs;
        CassoExplorerPrefs  saved;
        CassoExplorerPrefs  loaded;
        FolderViewEntry     entry;

        entry                 = saved.folderViews.GetEntry (L"C:\\Disks", FolderViews::FolderType::Generic);
        entry.columnWidthsDip = { 300, 0, 120 };
        saved.folderViews.Remember (entry);

        AssertSucceeded (saved.Save (kBase, fs));
        AssertSucceeded (loaded.Load (kBase, fs));

        entry = loaded.folderViews.GetEntry (L"c:\\disks", FolderViews::FolderType::Generic);
        Assert::AreEqual ((size_t) 3, entry.columnWidthsDip.size());
        Assert::AreEqual (300, entry.columnWidthsDip[0]);
        Assert::AreEqual (0,   entry.columnWidthsDip[1]);
        Assert::AreEqual (120, entry.columnWidthsDip[2]);

        Assert::IsTrue (loaded.folderViews.GetEntry (L"C:\\Other", FolderViews::FolderType::Generic).columnWidthsDip.empty());
    }


    //  A folder's column order and choice of columns come back with it, an
    //  empty choice included; a folder that made none follows the latest.
    //  The added columns' widths and the visible columns that are hidden
    //  until chosen are stored under separate keys, which an older build
    //  ignores.
    TEST_METHOD (FolderViews_KeepAddedColumnWidthsAndShownColumns)
    {
        InMemoryFileSystem  fs;
        CassoExplorerPrefs  saved;
        CassoExplorerPrefs  loaded;
        FolderViewEntry     entry;



        entry                      = saved.folderViews.GetEntry (L"C:\\Disks", FolderViews::FolderType::Generic);
        entry.columnsChosen        = true;
        entry.shownColumns         = { CatalogModel::kFirstAddedColumnId + 3 };
        entry.addedColumnWidthsDip = { 0, 90 };
        saved.folderViews.Remember (entry);

        saved.shownColumns         = { CatalogModel::kFirstAddedColumnId };
        saved.addedColumnWidthsDip = { 70 };

        AssertSucceeded (saved.Save (kBase, fs));
        AssertSucceeded (loaded.Load (kBase, fs));

        entry = loaded.folderViews.GetEntry (L"C:\\Disks", FolderViews::FolderType::Generic);
        Assert::IsTrue (entry.shownColumns == std::vector<int> ({ CatalogModel::kFirstAddedColumnId + 3 }));
        Assert::IsTrue (entry.addedColumnWidthsDip == std::vector<int> ({ 0, 90 }));
        Assert::IsTrue (loaded.shownColumns == std::vector<int> ({ CatalogModel::kFirstAddedColumnId }));
        Assert::IsTrue (loaded.addedColumnWidthsDip == std::vector<int> ({ 70 }));
    }



    TEST_METHOD (FolderViews_KeepColumnOrderAndChoicePerFolder)
    {
        InMemoryFileSystem  fs;
        CassoExplorerPrefs  saved;
        CassoExplorerPrefs  loaded;
        FolderViewEntry     entry;

        entry               = saved.folderViews.GetEntry (L"C:\\Disks", FolderViews::FolderType::Generic);
        entry.columnOrder   = { 0, 2, 1 };
        entry.columnsChosen = true;
        entry.hiddenColumns = { 3 };
        saved.folderViews.Remember (entry);

        entry               = saved.folderViews.GetEntry (L"C:\\All", FolderViews::FolderType::Generic);
        entry.columnsChosen = true;
        saved.folderViews.Remember (entry);

        saved.hiddenColumns = { 4, 5 };

        AssertSucceeded (saved.Save (kBase, fs));
        AssertSucceeded (loaded.Load (kBase, fs));

        entry = loaded.folderViews.GetEntry (L"c:\\disks", FolderViews::FolderType::Generic);
        Assert::IsTrue   (entry.columnOrder == std::vector<int> ({ 0, 2, 1 }));
        Assert::IsTrue   (entry.columnsChosen);
        Assert::IsTrue   (entry.hiddenColumns == std::vector<int> ({ 3 }));

        entry = loaded.folderViews.GetEntry (L"C:\\All", FolderViews::FolderType::Generic);
        Assert::IsTrue   (entry.columnsChosen, L"Every column shown is a choice of its own");
        Assert::IsTrue   (entry.hiddenColumns.empty());

        Assert::IsFalse  (loaded.folderViews.GetEntry (L"C:\\Other", FolderViews::FolderType::Generic).columnsChosen);
        Assert::IsTrue   (loaded.hiddenColumns == std::vector<int> ({ 4, 5 }));
    }


    TEST_METHOD (Theme_SeededFromCassoOnFirstRunOnly)
    {
        InMemoryFileSystem  fs;
        CassoExplorerPrefs  prefs;

        WriteCassoTheme (fs, "DarkModern");

        AssertSucceeded  (prefs.Load (kBase, fs));
        Assert::AreEqual (std::string (CassoExplorerPrefs::kThemeDarkModern), prefs.theme);

        AssertSucceeded (prefs.Save (kBase, fs));

        //  Casso changes its mind; the browser keeps its own.
        WriteCassoTheme (fs, "RetroTerminal");

        AssertSucceeded  (prefs.Load (kBase, fs));
        Assert::AreEqual (std::string (CassoExplorerPrefs::kThemeDarkModern), prefs.theme);
    }



    TEST_METHOD (Theme_MappingAndUnknownValues)
    {
        InMemoryFileSystem  fs;
        CassoExplorerPrefs  prefs;

        Assert::AreEqual (std::string (CassoExplorerPrefs::kThemeSkeuomorphic),  CassoExplorerPrefs::MapCassoTheme ("Skeuomorphic"));
        Assert::AreEqual (std::string (CassoExplorerPrefs::kThemeRetroTerminal), CassoExplorerPrefs::MapCassoTheme ("RetroTerminal"));
        Assert::AreEqual (std::string (CassoExplorerPrefs::kThemePhosphor),      CassoExplorerPrefs::MapCassoTheme ("Phosphor"));
        Assert::AreEqual (std::string (CassoExplorerPrefs::kThemeFollowSystem),  CassoExplorerPrefs::MapCassoTheme ("SomethingElse"));
        Assert::AreEqual (std::string (CassoExplorerPrefs::kThemeFollowSystem),  CassoExplorerPrefs::MapCassoTheme (""));

        //  A stored theme this build does not know keeps the default.
        AssertSucceeded  (fs.WriteAllText (CassoExplorerPrefs::GetFilePath (kBase), "{ \"theme\": \"Plaid\", \"hostNaming\": \"Odd\" }"));
        AssertSucceeded  (prefs.Load (kBase, fs));
        Assert::AreEqual (std::string (CassoExplorerPrefs::kThemeFollowSystem), prefs.theme);
        Assert::AreEqual (std::string (CassoExplorerPrefs::kNamingDescriptive), prefs.hostNaming);
    }



    TEST_METHOD (Load_AFileThatWillNotParseIsReported)
    {
        InMemoryFileSystem  fs;
        CassoExplorerPrefs  prefs;
        HRESULT             hr    = S_OK;

        AssertSucceeded (fs.WriteAllText (CassoExplorerPrefs::GetFilePath (kBase), "{ not json"));

        hr = prefs.Load (kBase, fs);

        Assert::IsTrue (FAILED (hr));
    }



    //  The topics seen and the automatic setting round-trip; with neither
    //  stored, nothing is seen and walkthroughs open automatically; a key
    //  this build doesn't know is written back.
    TEST_METHOD (Walkthroughs_RoundTrip_AndDefault)
    {
        CassoExplorerPrefs  saved;
        CassoExplorerPrefs  loaded;
        CassoExplorerPrefs  empty;
        JsonValue           json;
        std::string         savedText;
        std::string         loadedText;



        AssertSucceeded (empty.FromJson (JsonValue (std::vector<std::pair<std::string, JsonValue>> {})));
        Assert::IsTrue (empty.walkthroughsSeen.empty());
        Assert::IsTrue (empty.autoWalkthroughs);

        saved.walkthroughsSeen = { "general", "search", "a-later-topic" };
        saved.autoWalkthroughs = false;
        json                   = saved.ToJson();

        AssertSucceeded (loaded.FromJson (json));

        Assert::IsTrue  (loaded.walkthroughsSeen == saved.walkthroughsSeen, L"an unknown key is kept");
        Assert::IsFalse (loaded.autoWalkthroughs);
        AssertSucceeded (saved.ToText (savedText));
        AssertSucceeded (loaded.ToText (loadedText));
        Assert::AreEqual (savedText, loadedText, L"and written back");
    }



    TEST_METHOD (NavPaneOptions_FollowExplorerUntilSet)
    {
        CassoExplorerPrefs  saved;
        CassoExplorerPrefs  loaded;

        //  Only the option set here is kept; the rest stay unset and keep
        //  following File Explorer's.
        saved.navShowNetwork = false;
        AssertSucceeded (loaded.FromJson (saved.ToJson()));

        Assert::IsTrue  (loaded.navShowNetwork.has_value());
        Assert::IsFalse (*loaded.navShowNetwork);
        Assert::IsFalse (loaded.navShowThisPc.has_value());
        Assert::IsFalse (loaded.navShowLibraries.has_value());
        Assert::IsFalse (loaded.navShowAllFolders.has_value());
        Assert::IsFalse (loaded.navExpandToCurrent.has_value());
    }



    //  A link's name is made from its settings when it is read, and a running
    //  Casso's, which an older build saved, is dropped.
    TEST_METHOD (LinkFolderSeen_RoundTrips_WithTicksPastADoublesPrecision)
    {
        InMemoryFileSystem  fs;
        CassoExplorerPrefs  saved;
        CassoExplorerPrefs  loaded;

        saved.linkFolderSeen[L"C:\\Box"] = 134000000000000123LL;

        AssertSucceeded (saved.Save (kBase, fs));
        AssertSucceeded (loaded.Load (kBase, fs));

        Assert::AreEqual (134000000000000123LL, loaded.linkFolderSeen[L"C:\\Box"]);
    }

    TEST_METHOD (Links_RoundTrip)
    {
        InMemoryFileSystem  fs;
        CassoExplorerPrefs  saved;
        CassoExplorerPrefs  loaded;
        CassoLinkSettings   serial;
        CassoLinkSettings   server;
        CassoLinkSettings   emulated;
        CassoLinkSettings   cassette;

        serial.transport         = LinkTransport::Serial;
        serial.port              = "COM3";
        serial.baud              = 19200;
        serial.hardwareHandshake = true;
        serial.virtualDrives     = { L"C:\\Disks\\One.po", L"" };
        serial.name              = CassoLinkSettings::MakeName (serial);

        server.transport         = LinkTransport::AdtProServer;
        server.address           = "127.0.0.1:6502";
        server.folder            = L"C:\\Disks\\\x00E9t\x00E9";
        server.name              = "an old name";

        emulated.name      = "Apple II (Casso)";
        emulated.transport = LinkTransport::Emulated;
        emulated.address   = "127.0.0.1:6502";

        cassette.transport     = LinkTransport::Cassette;
        cassette.cassetteAudio = { L"{0.0.0.00000000}.{out}", L"" };
        cassette.name          = CassoLinkSettings::MakeName (cassette);

        saved.links = { serial, server, emulated, cassette };
        saved.tabs  = { Location::MakeAppleDrive (TreeModel::MakeLinkDriveId (L"COM3", 6, 1), "GAMES") };

        AssertSucceeded (saved.Save (kBase, fs));
        AssertSucceeded (loaded.Load (kBase, fs));

        server.name = "ADTPro server at 127.0.0.1:6502";

        Assert::AreEqual ((size_t) 3, loaded.links.size());
        Assert::IsTrue (loaded.links[0] == serial);
        Assert::IsTrue (loaded.links[1] == server, L"its folder, and the name made from its settings");
        Assert::IsTrue (loaded.links[2] == cassette, L"its sound devices");
        Assert::AreEqual (std::string ("Cassette ports (audio)"), loaded.links[2].name);
        Assert::IsTrue (loaded.tabs.size() == 1 && loaded.tabs[0] == saved.tabs[0], L"a tab on an Apple drive");
    }



    TEST_METHOD (Links_DefaultsAndUnreadableEntries)
    {
        InMemoryFileSystem  fs;
        CassoExplorerPrefs  loaded;
        std::string         text = R"({ "links": [
            { "name": "Plain", "transport": "Serial" },
            { "name": "Plain", "transport": "Tcp", "address": "a:1" },
            { "name": "", "transport": "Serial" },
            { "name": "Odd", "transport": "Pigeon" },
            { "transport": "Serial" }
        ] })";

        AssertSucceeded (fs.WriteAllText (CassoExplorerPrefs::GetFilePath (kBase), text));
        AssertSucceeded (loaded.Load (kBase, fs));

        Assert::AreEqual ((size_t) 2, loaded.links.size(), L"one per name made from the settings, with a known transport");
        Assert::AreEqual (std::string ("Serial (any port)"), loaded.links[0].name);
        Assert::AreEqual (std::string ("TCP a:1"), loaded.links[1].name);
        Assert::IsTrue   (loaded.links[0].transport == LinkTransport::Serial);
        Assert::AreEqual ((DWORD) 115200, loaded.links[0].baud);
        Assert::AreEqual ((DWORD) 9600,   loaded.links[0].bootstrapBaud);
        Assert::IsFalse  (loaded.links[0].hardwareHandshake);
        Assert::IsTrue   (loaded.links[0].port.empty(), L"no port: search");
    }



    TEST_METHOD (LinkProDosDisks_RememberNewestFirst_AndRoundTrip)
    {
        InMemoryFileSystem  fs;
        CassoExplorerPrefs  saved;
        CassoExplorerPrefs  loaded;



        for (size_t i = 0; i < CassoExplorerPrefs::kLinkProDosDiskMax + 2; i++)
        {
            saved.RememberLinkProDosDisk (std::format (L"C:/Disks/ProDOS {}.po", i));
        }

        saved.RememberLinkProDosDisk (L"c:/disks/prodos 5.PO");

        Assert::AreEqual (CassoExplorerPrefs::kLinkProDosDiskMax, saved.linkProDosDisks.size(), L"the newest only");
        Assert::AreEqual (std::wstring (L"c:/disks/prodos 5.PO"), saved.linkProDosDisks[0], L"a disk used again moves first");
        Assert::AreEqual (std::wstring (L"C:/Disks/ProDOS 11.po"), saved.linkProDosDisks[1]);
        Assert::AreEqual ((size_t) 1, (size_t) std::count_if (saved.linkProDosDisks.begin(), saved.linkProDosDisks.end(),
                                                               [] (const std::wstring & disk) { return _wcsicmp (disk.c_str(), L"C:/Disks/ProDOS 5.po") == 0; }));

        AssertSucceeded (saved.Save (kBase, fs));
        AssertSucceeded (loaded.Load (kBase, fs));

        Assert::IsTrue (loaded.linkProDosDisks == saved.linkProDosDisks);
    }



    TEST_METHOD (LinkSosDisks_RememberApartFromProDos_AndRoundTrip)
    {
        InMemoryFileSystem  fs;
        CassoExplorerPrefs  saved;
        CassoExplorerPrefs  loaded;



        saved.RememberLinkSosDisk    (L"C:/Disks/System Demo.dsk");
        saved.RememberLinkSosDisk    (L"C:/Disks/Utilities.dsk");
        saved.RememberLinkProDosDisk (L"C:/Disks/ProDOS.po");

        Assert::AreEqual ((size_t) 2, saved.linkSosDisks.size());
        Assert::AreEqual (std::wstring (L"C:/Disks/Utilities.dsk"), saved.linkSosDisks[0]);

        AssertSucceeded (saved.Save (kBase, fs));
        AssertSucceeded (loaded.Load (kBase, fs));

        Assert::IsTrue (loaded.linkSosDisks    == saved.linkSosDisks);
        Assert::IsTrue (loaded.linkProDosDisks == saved.linkProDosDisks);
    }
};
