#include "Pch.h"
#include "CassoExplorer/CassoExplorerShell.h"
#include "CassoExplorer/ExplorerWindowFinder.h"
#include "CassoExplorer/Model/LaunchCommand.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShellTests
//
//  The command line the emulator writes, read back; the refusals; the palette
//  a preference selects; and the caption. The window itself is exercised by
//  launching the executable, not here.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoExplorerShellTests)
{
public:

    //  Splits the way the C runtime splits a command line, for the simple
    //  quoting the emulator writes.
    static std::vector<std::wstring>  Split (const std::wstring & commandLine)
    {
        int                        count = 0;
        LPWSTR *                   parts = CommandLineToArgvW ((L"CassoExplorer.exe " + commandLine).c_str(), &count);
        std::vector<std::wstring>  out;

        for (int i = 1; i < count; i++)
        {
            out.push_back (parts[i]);
        }

        LocalFree (parts);
        return out;
    }


    TEST_METHOD (ArgumentsTheEmulatorWrites_ParseBack)
    {
        CassoExplorerLaunchOptions  options;
        HWND                        owner   = (HWND) (UINT_PTR) 0x1A2B3C;

        Assert::AreEqual (S_OK, CassoExplorerShell::ParseArguments (Split (LaunchCommand::MakeCassoExplorerArguments (owner, L"033 explorer")), options));

        Assert::IsTrue   (options.hasOwner);
        Assert::IsTrue   (options.owner == owner);
        Assert::AreEqual (std::wstring (L"033 explorer"), options.titlePrefix);
    }


    TEST_METHOD (OpenedFile_IsSelectedButADiskImageOrAPathInsideOneOpens)
    {
        CassoExplorerLaunchOptions  options;
        CassoExplorerLaunchOptions  received;

        options.openPath = L"C:\\Disks\\notes.txt";
        CassoExplorerShell::SelectOpenedFile (options.openPath, true, options);
        Assert::AreEqual (std::wstring (L"C:\\Disks\\notes.txt"), options.selectPath, L"A document is selected in its folder");
        Assert::IsTrue   (options.openPath.empty());

        options          = CassoExplorerLaunchOptions();
        options.openPath = L"C:\\Disks\\Pics.2mg";
        CassoExplorerShell::SelectOpenedFile (options.openPath, true, options);
        Assert::AreEqual (std::wstring (L"C:\\Disks\\Pics.2mg"), options.openPath, L"A disk image opens at its root");
        Assert::IsTrue   (options.selectPath.empty());

        //  A folder inside an image is no host file, and goes to the running
        //  app as the path to open.
        options          = CassoExplorerLaunchOptions();
        options.openPath = L"C:\\Disks\\Ultimate Desktop Pics.2mg\\PixelJoint\\Misc";
        CassoExplorerShell::SelectOpenedFile (options.openPath, false, options);
        Assert::IsTrue   (options.selectPath.empty());

        Assert::AreEqual (S_OK, CassoExplorerShell::ParseArguments (Split (CassoExplorerShell::MakeForwardedArguments (options)), received));
        Assert::AreEqual (options.openPath, received.openPath);
    }


    TEST_METHOD (ForwardedArguments_ParseBack)
    {
        // A second launch sends its command line to the running app, which
        // parses it as the launch would have: quotes, spaces and a trailing
        // backslash in the path included.
        CassoExplorerLaunchOptions  sent;
        CassoExplorerLaunchOptions  received;

        sent.owner       = (HWND) (UINT_PTR) 0x1A2B3C;
        sent.hasOwner    = true;
        sent.titlePrefix = L"033 \"explorer\"";
        sent.newWindow   = true;
        sent.openPath    = L"C:\\My Disks\\";
        sent.selectPath  = L"C:\\My Disks\\Lode Runner.dsk";

        Assert::AreEqual (S_OK, CassoExplorerShell::ParseArguments (CassoExplorerShell::SplitArguments (CassoExplorerShell::MakeForwardedArguments (sent)), received));
        Assert::IsTrue   (received.hasOwner);
        Assert::IsTrue   (received.owner == sent.owner);
        Assert::AreEqual (sent.titlePrefix, received.titlePrefix);
        Assert::IsTrue   (received.newWindow);
        Assert::AreEqual (sent.openPath, received.openPath);
        Assert::AreEqual (sent.selectPath, received.selectPath);

        Assert::AreEqual (S_OK, CassoExplorerShell::ParseArguments (CassoExplorerShell::SplitArguments (CassoExplorerShell::MakeForwardedArguments (CassoExplorerLaunchOptions())), received));
        Assert::IsFalse  (received.hasOwner, L"A plain launch forwards as one");
        Assert::IsTrue   (received.openPath.empty());
    }


    //  File Explorer's switches, as a script or the debugger passes them.
    TEST_METHOD (FileExplorersSwitches_Parse)
    {
        CassoExplorerLaunchOptions  options;

        Assert::AreEqual (S_OK, CassoExplorerShell::ParseArguments ({ L"/n", L"/select,C:\\Disks\\Karateka.dsk" }, options));
        Assert::IsTrue   (options.newWindow);
        Assert::AreEqual (std::wstring (L"C:\\Disks\\Karateka.dsk"), options.selectPath);
        Assert::IsTrue   (options.openPath.empty());

        Assert::AreEqual (S_OK, CassoExplorerShell::ParseArguments ({ L"/separate", L"/select", L"C:\\Disks" }, options));
        Assert::IsTrue   (options.newWindow);
        Assert::AreEqual (std::wstring (L"C:\\Disks"), options.selectPath);

        Assert::AreEqual (E_INVALIDARG, CassoExplorerShell::ParseArguments ({ L"/e" }, options));
    }


    static CassoExplorerSessionWindow  MakeSessionWindow (const wchar_t * path, int x)
    {
        CassoExplorerSessionWindow  window;
        BrowserModel::Tab           tab;

        tab.location           = Location::MakeHostFolder (path);
        window.tabs            = { tab, tab };
        window.activeTab       = 1;
        window.placement.x     = x;
        window.placement.w     = 800;
        window.placement.h     = 600;
        window.placement.valid = true;

        return window;
    }


    TEST_METHOD (FirstLaunch_RestoresEverySessionWindow)
    {
        CassoExplorerLaunchOptions               options;
        CassoExplorerPrefs                       prefs;
        std::vector<CassoExplorerWindowRequest>  requests;

        options.openPath = L"C:\\Opened";
        options.owner    = (HWND) (UINT_PTR) 0x1234;
        prefs.tabs       = { Location::MakeHostFolder (L"C:\\Old") };

        requests = CassoExplorerShell::PlanFirstLaunch (options, { MakeSessionWindow (L"C:\\A", 10), MakeSessionWindow (L"C:\\B", 900) }, prefs);

        Assert::AreEqual ((size_t) 2, requests.size(), L"One window for each in the session");
        Assert::AreEqual ((size_t) 2, requests[1].tabs.size());
        Assert::AreEqual ((size_t) 1, requests[1].activeTab);
        Assert::AreEqual (900,        requests[1].placement.x, L"each where it was");
        Assert::IsFalse  (requests[1].cascade);
        Assert::AreEqual (std::wstring (L"C:\\Opened"), requests[0].openPath, L"The launch's path opens in the first");
        Assert::IsTrue   (requests[0].owner == options.owner, L"which serves the launch's emulator");
        Assert::IsTrue   (requests[1].openPath.empty());
        Assert::IsTrue   (requests[1].owner == nullptr);
    }


    TEST_METHOD (ClosedRun_HasTheWindowsClosedShortlyBeforeTheLast)
    {
        std::vector<CassoExplorerShell::ClosedWindow>  closed;
        std::vector<CassoExplorerSessionWindow>        run;

        closed.push_back ({ 1000,  MakeSessionWindow (L"C:\\Alone",  10) });
        closed.push_back ({ 12000, MakeSessionWindow (L"C:\\First",  20) });
        closed.push_back ({ 20000, MakeSessionWindow (L"C:\\Second", 30) });

        //  Second closed 9 s before the last, First 8 s before Second; Alone
        //  11 s before First, which breaks the run.
        run = CassoExplorerShell::GetClosedRun (closed, 29000);

        Assert::AreEqual ((size_t) 2, run.size());
        Assert::AreEqual (20, run[0].placement.x, L"Oldest first");
        Assert::AreEqual (30, run[1].placement.x);

        //  A last window closed long after the others closes alone.
        Assert::IsTrue (CassoExplorerShell::GetClosedRun (closed, 31000).empty());
        Assert::IsTrue (CassoExplorerShell::GetClosedRun ({}, 29000).empty());
    }


    TEST_METHOD (FirstLaunch_WithNoSession_OpensThePreferencesTabs)
    {
        CassoExplorerLaunchOptions               options;
        CassoExplorerPrefs                       prefs;
        std::vector<CassoExplorerWindowRequest>  requests;

        prefs.tabs            = { Location::MakeHostFolder (L"C:\\Old"), Location::MakeDiskImage (L"C:\\Old\\a.dsk") };
        prefs.placement.x     = 42;
        prefs.placement.valid = true;

        requests = CassoExplorerShell::PlanFirstLaunch (options, {}, prefs);

        Assert::AreEqual ((size_t) 1, requests.size());
        Assert::AreEqual ((size_t) 2, requests[0].tabs.size(), L"The tabs from a build before sessions");
        Assert::IsTrue   (requests[0].tabs[1].location == Location::MakeDiskImage (L"C:\\Old\\a.dsk"));
        Assert::AreEqual (42, requests[0].placement.x);

        requests = CassoExplorerShell::PlanFirstLaunch (options, {}, CassoExplorerPrefs());
        Assert::AreEqual ((size_t) 1, requests.size(), L"With nothing saved, one window");
        Assert::IsTrue   (requests[0].tabs.empty(), L"on Home");
    }


    TEST_METHOD (FirstLaunch_NewWindowOpensItsPathAlone)
    {
        CassoExplorerLaunchOptions               options;
        CassoExplorerPrefs                       prefs;
        std::vector<CassoExplorerWindowRequest>  requests;

        options.newWindow = true;
        options.openPath  = L"C:\\Only";
        prefs.tabs        = { Location::MakeHostFolder (L"C:\\Old") };

        requests = CassoExplorerShell::PlanFirstLaunch (options, { MakeSessionWindow (L"C:\\A", 10) }, prefs);

        Assert::AreEqual ((size_t) 1, requests.size());
        Assert::IsTrue   (requests[0].tabs.empty(), L"Neither the session nor the preferences' tabs");
        Assert::AreEqual (std::wstring (L"C:\\Only"), requests[0].openPath);
    }


    //  /select opens the item's folder with it selected, as File Explorer's
    //  does, even for a disk image, which a path alone opens.
    TEST_METHOD (Launch_SelectPath_IsSelectedNotOpened)
    {
        CassoExplorerLaunchOptions               options;
        std::vector<CassoExplorerWindowRequest>  requests;
        CassoExplorerWindowRequest               request;

        options.newWindow  = true;
        options.selectPath = L"C:\\Disks\\wizardry.po";

        requests = CassoExplorerShell::PlanFirstLaunch (options, {}, CassoExplorerPrefs());
        request  = CassoExplorerShell::PlanForwardedLaunch (options, CassoExplorerPrefs::Placement());

        Assert::AreEqual (options.selectPath, requests[0].selectPath);
        Assert::IsTrue   (requests[0].openPath.empty(), L"The image isn't opened");
        Assert::AreEqual (options.selectPath, request.selectPath);
        Assert::IsTrue   (request.openPath.empty());
    }


    TEST_METHOD (ForwardedLaunch_StepsFromTheWindowInFront)
    {
        CassoExplorerLaunchOptions     options;
        CassoExplorerPrefs::Placement  from;
        CassoExplorerWindowRequest     request;

        options.openPath = L"C:\\Next";
        from.x           = 100;
        from.valid       = true;

        request = CassoExplorerShell::PlanForwardedLaunch (options, from);

        Assert::AreEqual (std::wstring (L"C:\\Next"), request.openPath);
        Assert::AreEqual (100, request.placement.x);
        Assert::IsTrue   (request.cascade, L"stepped down and right from it");
        Assert::IsTrue   (request.tabs.empty(), L"on its path, not on the session");

        request = CassoExplorerShell::PlanForwardedLaunch (options, CassoExplorerPrefs::Placement());
        Assert::IsFalse  (request.cascade, L"With no window to step from, at the default place");
    }


    TEST_METHOD (NoArguments_IsAPlainLaunch)
    {
        CassoExplorerLaunchOptions  options;

        Assert::AreEqual (S_OK, CassoExplorerShell::ParseArguments ({}, options));
        Assert::IsFalse  (options.hasOwner);
        Assert::IsTrue   (options.titlePrefix.empty());
    }


    TEST_METHOD (BadOwner_IsRefusedWithAReason)
    {
        const wchar_t *  bad[] = { L"--owner abc", L"--owner 12x", L"--owner 0", L"--owner", L"--owner -5" };

        for (const wchar_t * commandLine : bad)
        {
            CassoExplorerLaunchOptions  options;

            Assert::AreEqual (E_INVALIDARG, CassoExplorerShell::ParseArguments (Split (commandLine), options), commandLine);
            Assert::IsFalse  (options.refusal.empty(), commandLine);
        }
    }


    TEST_METHOD (UnknownOrRepeatedArgument_IsRefused)
    {
        CassoExplorerLaunchOptions  options;

        Assert::AreEqual (E_INVALIDARG, CassoExplorerShell::ParseArguments (Split (L"--disk1 a.dsk"), options));
        Assert::AreNotEqual (std::wstring::npos, options.refusal.find (L"--disk1"));

        Assert::AreEqual (E_INVALIDARG, CassoExplorerShell::ParseArguments (Split (L"--owner 5 --owner 6"), options));
    }


    TEST_METHOD (Path_IsOpenedOnceAlongsideTheSwitches)
    {
        CassoExplorerLaunchOptions  options;

        Assert::AreEqual (S_OK, CassoExplorerShell::ParseArguments ({ L"C:\\Disks\\a b", L"--owner", L"5" }, options));
        Assert::AreEqual (std::wstring (L"C:\\Disks\\a b"), options.openPath);
        Assert::IsTrue   (options.hasOwner);

        Assert::AreEqual (E_INVALIDARG, CassoExplorerShell::ParseArguments ({ L"C:\\One", L"C:\\Two" }, options));
        Assert::AreNotEqual (std::wstring::npos, options.refusal.find (L"C:\\Two"));
    }


    TEST_METHOD (NewWindowArguments_ParseBack)
    {
        CassoExplorerLaunchOptions  options;
        const wchar_t *             paths[] = { L"C:\\", L"C:\\My Disks\\", L"D:\\a b\\game.dsk" };

        for (const wchar_t * path : paths)
        {
            Assert::AreEqual (S_OK, CassoExplorerShell::ParseArguments (Split (LaunchCommand::MakeNewWindowArguments (path, L"033 explorer")), options), path);
            Assert::IsTrue   (options.newWindow, path);
            Assert::IsFalse  (options.hasOwner, path);
            Assert::AreEqual (std::wstring (path), options.openPath);
            Assert::AreEqual (std::wstring (L"033 explorer"), options.titlePrefix);
        }

        Assert::AreEqual (S_OK, CassoExplorerShell::ParseArguments ({ L"C:\\One" }, options));
        Assert::IsFalse  (options.newWindow);
        Assert::AreEqual (E_INVALIDARG, CassoExplorerShell::ParseArguments ({ L"--new-window", L"--new-window" }, options));

        //  A raw capture's reads are saved in every Debug build, and in a
        //  Release build only when the argument is given.
        Assert::AreEqual (S_OK, CassoExplorerShell::ParseArguments ({}, options));
#if defined (_DEBUG)
        Assert::IsTrue (options.saveReads);
#else
        Assert::IsFalse (options.saveReads);
#endif
        Assert::AreEqual (S_OK, CassoExplorerShell::ParseArguments ({ L"--full-send-save-reads" }, options));
        Assert::IsTrue (options.saveReads);

#if defined (_DEBUG)
        //  A Debug build treats every Apple as having no free card only when
        //  the argument is given.
        Assert::AreEqual (S_OK, CassoExplorerShell::ParseArguments ({}, options));
        Assert::IsFalse (options.linkIgnoreCard);
        Assert::AreEqual (S_OK, CassoExplorerShell::ParseArguments ({ L"--link-ignore-card" }, options));
        Assert::IsTrue (options.linkIgnoreCard);
#endif
    }


    //  A console link's file opens with its folder shown and the file
    //  selected, the path read back as written, spaces and all.
    TEST_METHOD (SelectArguments_ParseBack)
    {
        CassoExplorerLaunchOptions  options;
        const wchar_t *             paths[] = { L"C:\\Work\\demo.dbg", L"C:\\My Projects\\symbols demo.cassoproj" };

        for (const wchar_t * path : paths)
        {
            Assert::AreEqual (S_OK, CassoExplorerShell::ParseArguments (Split (LaunchCommand::MakeSelectArguments (path, L"035 debugger")), options), path);
            Assert::AreEqual (std::wstring (path), options.selectPath);
            Assert::AreEqual (std::wstring (L"035 debugger"), options.titlePrefix);
        }
    }


    TEST_METHOD (ChooseTheme_FollowsPreferenceThenSystem)
    {
        DxuiLightTheme  light;
        DxuiDarkTheme   dark;

        Assert::IsTrue (&CassoExplorerShell::ChooseTheme (CassoExplorerPrefs::kThemeLight,        true,  light, dark) == &light);
        Assert::IsTrue (&CassoExplorerShell::ChooseTheme (CassoExplorerPrefs::kThemeDark,         false, light, dark) == &dark);
        Assert::IsTrue (&CassoExplorerShell::ChooseTheme (CassoExplorerPrefs::kThemeFollowSystem, true,  light, dark) == &dark);
        Assert::IsTrue (&CassoExplorerShell::ChooseTheme (CassoExplorerPrefs::kThemeFollowSystem, false, light, dark) == &light);
        Assert::IsTrue (&CassoExplorerShell::ChooseTheme (CassoExplorerPrefs::kThemeDarkModern,   false, light, dark) == &light);
    }


    TEST_METHOD (Palettes_KeepBodyTextReadable)
    {
        DxuiLightTheme  light;
        DxuiDarkTheme   dark;

        Assert::IsTrue (ContrastRatio (light.Foreground(), light.Background()) >= 4.5);
        Assert::IsTrue (ContrastRatio (dark.Foreground(),  dark.Background())  >= 4.5);
        Assert::IsTrue (ContrastRatio (light.ForegroundMuted(), light.BackgroundElevated()) >= 4.5);
        Assert::IsTrue (ContrastRatio (dark.ForegroundMuted(),  dark.BackgroundElevated())  >= 4.5);
    }


    TEST_METHOD (ComposeTitle_PutsTheLabelFirst)
    {
        Assert::AreEqual (std::wstring (L"Casso Explorer"),               CassoExplorerShell::ComposeTitle (L"", L""));
        Assert::AreEqual (std::wstring (L"worktree - Casso Explorer"),    CassoExplorerShell::ComposeTitle (L"worktree", L""));
    }


    TEST_METHOD (ComposeTitle_DebugBuildAppendsItsIdentity)
    {
        Assert::AreEqual (std::wstring (L"Casso Explorer [Debug] - v1.0.0 x64 (Sep 14 2026 12:00:00)"),
                          CassoExplorerShell::ComposeTitle (L"", L"v1.0.0 x64 (Sep 14 2026 12:00:00)"));
        Assert::AreEqual (std::wstring (L"worktree - Casso Explorer [Debug] - v1.0.0 x64 (Sep 14 2026 12:00:00)"),
                          CassoExplorerShell::ComposeTitle (L"worktree", L"v1.0.0 x64 (Sep 14 2026 12:00:00)"));
    }


    TEST_METHOD (MakeWindowClass_DiffersPerProfileFolder)
    {
        std::wstring  first  = ExplorerWindowFinder::MakeWindowClass (LR"(C:\Temp\ProfileA)");
        std::wstring  second = ExplorerWindowFinder::MakeWindowClass (LR"(C:\Temp\ProfileB)");

        Assert::AreEqual (std::wstring (ExplorerWindowFinder::kWindowClass), ExplorerWindowFinder::MakeWindowClass (L""));
        Assert::IsTrue (first.starts_with (ExplorerWindowFinder::kTestCopyClass));
        Assert::AreNotEqual (first, second);
        Assert::AreEqual (first, ExplorerWindowFinder::MakeWindowClass (LR"(c:\temp\profilea)"));
    }


    static double  ContrastRatio (uint32_t a, uint32_t b)
    {
        double  la = RelativeLuminance (a);
        double  lb = RelativeLuminance (b);

        return ((std::max) (la, lb) + 0.05) / ((std::min) (la, lb) + 0.05);
    }


    static double  RelativeLuminance (uint32_t argb)
    {
        auto  channel = [] (uint32_t value)
        {
            double  c = value / 255.0;

            return (c <= 0.03928) ? c / 12.92 : std::pow ((c + 0.055) / 1.055, 2.4);
        };

        return 0.2126 * channel ((argb >> 16) & 0xFF) + 0.7152 * channel ((argb >> 8) & 0xFF) + 0.0722 * channel (argb & 0xFF);
    }
};
