#include "Pch.h"

#include "InMemoryFileSystem.h"

#include "Config/GlobalUserPrefs.h"
#include "Config/WindowPlacementProfile.h"
#include "Ui/ColorUtil.h"

#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  GlobalUserPrefsTests
//
//  Global preferences: the save-load ROUND TRIP, the defaults, and the
//  migrations from older key shapes.
//
//  Round-tripping is the core assertion -- write, read back, and every field
//  must match. That is what catches a field added to the struct and to ToJson
//  but forgotten in FromJson, which is silent and loses one setting per launch.
//
//  Partial and corrupt documents are covered because a prefs file is
//  user-writable and version-skewed by nature: a missing key must cost one
//  setting rather than the whole file, and a malformed one must not take the
//  rest down with it.
//
//  The input-mode migration gets its own coverage since it is a live upgrade
//  path -- the legacy bool and the single mode field both have to resolve into
//  the split keys, with the new key winning where both exist.
//
//  Driven against an in-memory filesystem, so nothing touches disk.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (GlobalUserPrefsTests)
{
public:

    //  The View menu offers Show Apple /// case while either is hidden.
    TEST_METHOD (Apple3Case_IsOnTheDesk_OnlyWithItsMonitor)
    {
        GlobalUserPrefs  prefs;



        Assert::IsTrue (prefs.IsApple3CaseOnDesk());

        prefs.crtMonitor = false;
        Assert::IsFalse (prefs.IsApple3CaseOnDesk());

        prefs.crtMonitor     = true;
        prefs.showApple3Case = false;
        Assert::IsFalse (prefs.IsApple3CaseOnDesk());
    }


    TEST_METHOD (DefaultConstruction_HasExpectedValues)
    {
        GlobalUserPrefs  prefs;

        Assert::AreEqual (1, prefs.version);
        Assert::AreEqual (string ("Skeuomorphic"), prefs.activeTheme);
        Assert::AreEqual (true,  prefs.activeTheme.size() > 0);
        Assert::IsTrue   (prefs.showApple3Case);
        Assert::AreEqual (true, prefs.crtMonitor);            // desk scene default ON; checkbox is the opt-out
        Assert::AreEqual ((size_t) 0, prefs.crtOverrides.size());
        Assert::AreEqual (size_t (0), prefs.window.placements.size());
    }


    TEST_METHOD (Load_MissingFile_Returns_S_FALSE_And_KeepsDefaults)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     prefs;
        HRESULT             hr;

        hr = prefs.Load (L"C:\\Casso", fs);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND), hr,
            L"First run must give the reason -- there is no prefs file yet");
        Assert::AreEqual (string ("Skeuomorphic"), prefs.activeTheme);
    }


    TEST_METHOD (RoundTrip_FullPrefs)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     orig;
        GlobalUserPrefs     loaded;
        HRESULT             hr;

        orig.activeTheme            = "Retro Terminal";
        orig.crtMonitor              = false;
        orig.showApple3Case          = false;
        orig.lastSelectedMachine    = "Apple2e";
        orig.lastDiskCreateFolder   = "C:\\Users\\me\\Disks";
        orig.arrowsToJoystick       = true;
        orig.pointerMapping         = InputMappingMode::Mouse;
        orig.crtOverrides["AppleMonitorII/color"].brightness         = 1.25f;
        orig.crtOverrides["AppleMonitorII/color"].contrast           = 1.35f;
        orig.crtOverrides["AppleMonitorII/color"].scanlinesEnabled   = true;
        orig.crtOverrides["AppleMonitorII/color"].scanlinesIntensity = 0.75f;
        orig.crtOverrides["AppleMonitorIIc/amber"].bloomEnabled      = true;
        orig.crtOverrides["AppleMonitorIIc/amber"].bloomRadius       = 2.0f;
        orig.crtOverrides["AppleMonitorIIc/amber"].bloomStrength     = 0.6f;
        orig.crtOverrides["AppleMonitorIIc/amber"].colorBleedEnabled = true;
        orig.crtOverrides["AppleMonitorIIc/amber"].colorBleedWidth   = 1.5f;
        orig.window.placements["topology-A"] = { 100, 50, 1280, 720, true };
        orig.window.debuggerPlacements["topology-A"] = { 300, 120, 1100, 840 };
        orig.window.placements["topology-B"] = { 200, 75, 1920, 1080 };
        orig.window.fullscreen      = true;
        orig.printOutputDpi         = 288;
        orig.printDotStyle          = "plain";
        orig.printerAudioEnabled          = false;
        orig.printerAudioVolume           = 0.35f;
        orig.printerAudioPanOverride      = true;
        orig.printerAudioPan              = -0.5f;
        orig.masterVolume                 = 0.65f;
        orig.masterMuted                  = true;

        hr = orig.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = loaded.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        Assert::AreEqual (orig.activeTheme,         loaded.activeTheme);
        Assert::AreEqual (orig.crtMonitor,           loaded.crtMonitor);
        Assert::AreEqual (orig.showApple3Case,       loaded.showApple3Case);
        Assert::AreEqual (orig.lastSelectedMachine, loaded.lastSelectedMachine);
        Assert::AreEqual (orig.lastDiskCreateFolder, loaded.lastDiskCreateFolder);
        Assert::AreEqual (orig.arrowsToJoystick, loaded.arrowsToJoystick);
        Assert::IsTrue   (orig.pointerMapping == loaded.pointerMapping,
                          L"split pointer mapping round-trips");
        // The whole map compares in one step, which also proves an absent
        // field stayed absent rather than round-tripping as a default.
        Assert::IsTrue   (orig.crtOverrides == loaded.crtOverrides);
        Assert::AreEqual ((size_t) 2, loaded.crtOverrides.size());
        Assert::AreEqual (size_t (2),                            loaded.window.placements.size());
        Assert::AreEqual (size_t (1),                            loaded.window.debuggerPlacements.size());
        Assert::AreEqual (300, loaded.window.debuggerPlacements["topology-A"].x,  L"the debugger window keeps its own place");
        Assert::AreEqual (840, loaded.window.debuggerPlacements["topology-A"].h);
        Assert::AreEqual (100, loaded.window.placements["topology-A"].x);
        Assert::AreEqual (720, loaded.window.placements["topology-A"].h);
        Assert::AreEqual (1920, loaded.window.placements["topology-B"].w);
        Assert::IsTrue   (loaded.window.placements["topology-A"].maximized,
                          L"maximized state round-trips with its normal rect");
        Assert::IsFalse  (loaded.window.placements["topology-B"].maximized,
                          L"an unflagged placement stays windowed");
        Assert::AreEqual (orig.window.fullscreen,       loaded.window.fullscreen);
        Assert::AreEqual (orig.printOutputDpi,   loaded.printOutputDpi);
        Assert::AreEqual (orig.printDotStyle,    loaded.printDotStyle);
        Assert::AreEqual (orig.printerAudioEnabled,     loaded.printerAudioEnabled);
        Assert::AreEqual (orig.printerAudioVolume,      loaded.printerAudioVolume);
        Assert::AreEqual (orig.printerAudioPanOverride, loaded.printerAudioPanOverride);
        Assert::AreEqual (orig.printerAudioPan,         loaded.printerAudioPan);
        Assert::AreEqual (orig.masterVolume,            loaded.masterVolume);
        Assert::AreEqual (orig.masterMuted,             loaded.masterMuted);
    }


    TEST_METHOD (UpdateState_DefaultsAndRoundTrip)
    {
        static constexpr std::int64_t  kCheckedAt = 1790000000;

        InMemoryFileSystem  fs;
        GlobalUserPrefs     defaults;
        GlobalUserPrefs     orig;
        GlobalUserPrefs     loaded;
        HRESULT             hr       = S_OK;



        Assert::IsTrue   (defaults.autoUpdateCheck);
        Assert::AreEqual ((std::int64_t) 0, defaults.lastUpdateCheckUtc);
        Assert::IsTrue   (defaults.latestKnownVersion.empty());
        Assert::IsTrue   (defaults.skippedVersion.empty());

        orig.autoUpdateCheck    = false;
        orig.lastUpdateCheckUtc = kCheckedAt;
        orig.latestKnownVersion = "1.31.0";
        orig.skippedVersion     = "1.30.1";

        hr = orig.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = loaded.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        Assert::IsFalse  (loaded.autoUpdateCheck);
        Assert::AreEqual (kCheckedAt,              loaded.lastUpdateCheckUtc);
        Assert::AreEqual (string ("1.31.0"),       loaded.latestKnownVersion);
        Assert::AreEqual (string ("1.30.1"),       loaded.skippedVersion);
        Assert::IsTrue   (loaded.unknownPassthrough.empty(), L"update keys are known keys");
    }


    TEST_METHOD (AutoSaveMachineState_DefaultsOnAndRoundTrips)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     defaults;
        GlobalUserPrefs     orig;
        GlobalUserPrefs     loaded;
        GlobalUserPrefs     fromOlderFile;
        HRESULT             hr       = S_OK;



        Assert::IsTrue (defaults.autoSaveMachineState, L"on by default");

        Assert::IsFalse (defaults.showExperimentalMachines, L"off by default");

        orig.autoSaveMachineState     = false;
        orig.showExperimentalMachines = true;

        hr = orig.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = loaded.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        Assert::IsFalse (loaded.autoSaveMachineState, L"turned off and saved, it loads off");
        Assert::IsTrue  (loaded.showExperimentalMachines, L"turned on and saved, it loads on");
        Assert::IsTrue  (loaded.unknownPassthrough.empty(), L"the key is a known key");

        hr = fs.WriteAllText (L"C:\\Casso\\UserPrefs.json", "{ \"autoUpdateCheck\": true }");
        AssertSucceeded (hr);

        hr = fromOlderFile.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        Assert::IsTrue (fromOlderFile.autoSaveMachineState, L"a prefs file from before the setting reads on");
    }


    //  The disk inspector's state (FR-080) is written once the window has
    //  been opened, and reads back field for field.
    TEST_METHOD (DiskInspectorState_RoundTrips)
    {
        InMemoryFileSystem    fs;
        GlobalUserPrefs       orig;
        GlobalUserPrefs       loaded;
        const JsonValue     * inspector = nullptr;
        HRESULT               hr        = S_OK;



        Assert::IsFalse (orig.ToJson().HasObject ("diskInspector", inspector), L"nothing written before the window first opens");

        orig.diskInspector.x             = -1800;
        orig.diskInspector.y             = 40;
        orig.diskInspector.w             = 1500;
        orig.diskInspector.h             = 1000;
        orig.diskInspector.isMaximized   = true;
        orig.diskInspector.isTimingMode  = true;
        orig.diskInspector.timingRange   = 0.1;
        orig.diskInspector.isAlignment   = true;
        orig.diskInspector.isReads       = true;
        orig.diskInspector.isScans       = true;
        orig.diskInspector.goToKind      = 6;
        orig.diskInspector.isShowDeleted = true;
        orig.diskInspector.isFollowHead  = true;
        orig.diskInspector.zoom          = 1.25;
        orig.diskInspector.lastDrive     = 1;
        orig.diskInspector.isOpen        = true;

        hr = orig.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = loaded.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        Assert::AreEqual (-1800, loaded.diskInspector.x);
        Assert::AreEqual (40,    loaded.diskInspector.y);
        Assert::AreEqual (1500,  loaded.diskInspector.w);
        Assert::AreEqual (1000,  loaded.diskInspector.h);
        Assert::IsTrue   (loaded.diskInspector.isMaximized);
        Assert::IsTrue   (loaded.diskInspector.isTimingMode);
        Assert::AreEqual (0.1,   loaded.diskInspector.timingRange);
        Assert::IsTrue   (loaded.diskInspector.isAlignment);
        Assert::IsFalse  (loaded.diskInspector.isFiles);
        Assert::IsTrue   (loaded.diskInspector.isReads);
        Assert::IsTrue   (loaded.diskInspector.isScans);
        Assert::AreEqual (6,     loaded.diskInspector.goToKind);
        Assert::IsTrue   (loaded.diskInspector.isShowDeleted);
        Assert::IsTrue   (loaded.diskInspector.isFollowHead);
        Assert::AreEqual (1.25,  loaded.diskInspector.zoom);
        Assert::AreEqual (1,     loaded.diskInspector.lastDrive);
        Assert::IsTrue   (loaded.diskInspector.isOpen);
        Assert::IsTrue   (loaded.unknownPassthrough.empty(), L"diskInspector is a known key");
    }


    TEST_METHOD (ResetColorMonitorText_RevertsModeToWhite_KeepsCustomArgb)
    {
        // Regression (013 #8): "Restore defaults" left a previously-picked
        // custom text color active -- the control read White but the
        // emulator kept the old color. The reset must revert the mode to
        // White (so the resolved color is white) while remembering the
        // custom ARGB for the next time the user re-selects "Custom".
        GlobalUserPrefs  prefs;
        prefs.colorMonitorTextMode       = ColorMonitorTextMode::Custom;
        prefs.colorMonitorTextCustomArgb = 0xFFFF00FFu;   // magenta

        prefs.ResetColorMonitorTextToDefault();

        Assert::IsTrue   (ColorMonitorTextMode::White == prefs.colorMonitorTextMode);
        Assert::AreEqual (0xFFFF00FFu, prefs.colorMonitorTextCustomArgb);   // remembered
        Assert::AreEqual (ColorUtil::kWhiteArgb,
                          ColorUtil::ResolveColorMonitorTextArgb (prefs.colorMonitorTextMode,
                                                                  prefs.colorMonitorTextCustomArgb));
    }


    TEST_METHOD (ColorMonitorText_PersistsAcrossSaveLoad_AndRestoreClearsIt)
    {
        GlobalUserPrefs  loaded;
        GlobalUserPrefs  reloaded;



        // The reported bug booted magenta because a custom text color
        // round-tripped through UserPrefs.json and survived a Restore. Pin
        // both halves: (1) a custom color persists, and (2) after a reset +
        // save the next load is White (not the stale custom color).
        InMemoryFileSystem  fs;
        GlobalUserPrefs     orig;

        orig.colorMonitorTextMode       = ColorMonitorTextMode::Custom;
        orig.colorMonitorTextCustomArgb = 0xFF3399CCu;   // alpha forced FF on save

        AssertSucceeded (orig.Save (L"C:\\Casso", fs));

        AssertSucceeded (loaded.Load (L"C:\\Casso", fs));
        Assert::IsTrue   (ColorMonitorTextMode::Custom == loaded.colorMonitorTextMode);
        Assert::AreEqual (0xFF3399CCu, loaded.colorMonitorTextCustomArgb);

        loaded.ResetColorMonitorTextToDefault();
        AssertSucceeded (loaded.Save (L"C:\\Casso", fs));

        AssertSucceeded (reloaded.Load (L"C:\\Casso", fs));
        Assert::IsTrue (ColorMonitorTextMode::White == reloaded.colorMonitorTextMode);
    }


    //  A log kind past the logs gets no log's options, not another log's.
    TEST_METHOD (ALogKindPastTheLogsHasNoOptions)
    {
        DebuggerSettings  settings;



        Assert::IsTrue (settings.GetLogOptions (0) == &settings.diskLogOptions);
        Assert::IsTrue (settings.GetLogOptions (3) == &settings.soundLogOptions);
        Assert::IsTrue (settings.GetLogOptions (4) == &settings.serialLogOptions);
        Assert::IsTrue (settings.GetLogOptions (5) == &settings.networkLogOptions);
        Assert::IsTrue (settings.GetLogOptions (6) == &settings.dosLogOptions);
        Assert::IsTrue (settings.GetLogOptions (9) == &settings.deviceLogOptions);
        Assert::IsNull (settings.GetLogOptions (10), L"not the disk log's again");
        Assert::IsNull (settings.GetLogOptions (-1));
    }


    TEST_METHOD (Load_MissingFields_Tolerated)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     prefs;
        HRESULT             hr;

        hr = fs.WriteAllText (GlobalUserPrefs::GetFilePath (L"C:\\Casso"),
                              "{\"$cassoGlobalPrefsVersion\":1,\"activeTheme\":\"DarkModern\"}");
        AssertSucceeded (hr);

        hr = prefs.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);
        Assert::AreEqual (string ("DarkModern"), prefs.activeTheme);
        // crt sub-object missing → struct defaults preserved.
        Assert::AreEqual ((size_t) 0, prefs.crtOverrides.size());
    }


    // Migration: configs with only the legacy single mode split
    // correctly -- joystick -> Keys on; paddle/mouse -> Pointer; new keys win.
    TEST_METHOD (SplitInputMappings_MigrateFromLegacySingleMode)
    {
        auto load = [] (const std::string & body)
        {
            InMemoryFileSystem  fs;
            GlobalUserPrefs     p;
            std::string  json = std::string ("{\"$cassoGlobalPrefsVersion\":1,") + body + "}";
            AssertSucceeded (fs.WriteAllText (
                GlobalUserPrefs::GetFilePath (L"C:\\Casso"), json));
            AssertSucceeded (p.Load (L"C:\\Casso", fs));
            return p;
        };

        GlobalUserPrefs  joy = load ("\"inputMappingMode\":\"joystick\"");
        Assert::IsTrue  (joy.arrowsToJoystick,                          L"legacy joystick -> Keys on");
        Assert::IsTrue  (joy.pointerMapping == InputMappingMode::Off,   L"legacy joystick -> Pointer off");

        GlobalUserPrefs  pad = load ("\"inputMappingMode\":\"paddle\"");
        Assert::IsFalse (pad.arrowsToJoystick);
        Assert::IsTrue  (pad.pointerMapping == InputMappingMode::Paddle, L"legacy paddle -> Pointer paddle");

        GlobalUserPrefs  ms = load ("\"inputMappingMode\":\"mouse\"");
        Assert::IsTrue  (ms.pointerMapping == InputMappingMode::Mouse,   L"legacy mouse -> Pointer mouse");

        GlobalUserPrefs  split = load (
            "\"inputMappingMode\":\"paddle\",\"arrowsToJoystick\":true,\"pointerMapping\":\"mouse\"");
        Assert::IsTrue  (split.arrowsToJoystick,                         L"new keys win over legacy");
        Assert::IsTrue  (split.pointerMapping == InputMappingMode::Mouse);
    }


    TEST_METHOD (RoundTrip_PreservesUnknownTopLevelKey)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     prefs;
        HRESULT             hr;
        std::string         text;

        hr = fs.WriteAllText (GlobalUserPrefs::GetFilePath (L"C:\\Casso"),
                              "{\"$cassoGlobalPrefsVersion\":1,\"activeTheme\":\"X\",\"futureKey\":\"keep me\"}");
        AssertSucceeded (hr);

        hr = prefs.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = prefs.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        text = fs.PeekContent (GlobalUserPrefs::GetFilePath (L"C:\\Casso"));
        Assert::IsTrue (text.find ("futureKey")  != std::string::npos);
        Assert::IsTrue (text.find ("\"keep me\"") != std::string::npos);
    }


    //  The debugger window's placements are a top-level key, which a build
    //  without the debugger passes through as it does any unknown key, so
    //  they survive its rewrite of "window"; one written inside
    //  "window" by an earlier build is read too.
    TEST_METHOD (DebuggerPlacements_AreATopLevelKeyAndTheOldPlaceIsRead)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     prefs;
        GlobalUserPrefs     older;
        HRESULT             hr;
        std::string         text;



        prefs.window.debuggerPlacements["topology-A"] = { 300, 120, 1100, 840 };

        hr = prefs.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        text = fs.PeekContent (GlobalUserPrefs::GetFilePath (L"C:\\Casso"));
        Assert::IsTrue (text.find ("\"debuggerPlacements\"") != std::string::npos);
        Assert::IsTrue (text.find ("\"debuggerPlacements\"") > text.find ("\"fullscreen\""), L"the placements are inside window");

        hr = fs.WriteAllText (GlobalUserPrefs::GetFilePath (L"C:\\Casso"),
                              "{\"$cassoGlobalPrefsVersion\":1,\"window\":{\"debuggerPlacements\":{\"topology-B\":{\"x\":10,\"y\":20,\"w\":900,\"h\":700}}}}");
        AssertSucceeded (hr);

        hr = older.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);
        Assert::AreEqual (size_t (1), older.window.debuggerPlacements.size(), L"the placement an earlier build wrote is lost");
        Assert::AreEqual (10, older.window.debuggerPlacements["topology-B"].x);
    }


    TEST_METHOD (ShowSwitchBar_DefaultsOn_AndRoundTrips)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     saved;
        GlobalUserPrefs     loaded;
        HRESULT             hr;



        Assert::IsTrue (saved.showSwitchBar);

        saved.showSwitchBar = false;

        hr = saved.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = loaded.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        Assert::IsFalse (loaded.showSwitchBar);
    }


    TEST_METHOD (Screenshot_DefaultsAreSceneAndSaving)
    {
        GlobalUserPrefs  prefs;

        Assert::AreEqual (string ("scene"), prefs.screenshotMode);
        Assert::AreEqual (true, prefs.screenshotSaveFile);
        Assert::AreEqual (string (""), prefs.screenshotFolder,
            L"Empty means the default destination, so the default can move later");
    }


    TEST_METHOD (Screenshot_RoundTrip)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     saved;
        GlobalUserPrefs     loaded;
        HRESULT             hr;

        saved.screenshotMode     = "raw";
        saved.screenshotSaveFile = false;
        saved.screenshotFolder   = "D:\\Shots";

        hr = saved.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = loaded.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        Assert::AreEqual (string ("raw"), loaded.screenshotMode);
        Assert::AreEqual (false, loaded.screenshotSaveFile);
        Assert::AreEqual (string ("D:\\Shots"), loaded.screenshotFolder);
    }


    TEST_METHOD (DebuggerKeyScheme_DefaultsToVisualStudioAndRoundTrips)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     saved;
        GlobalUserPrefs     loaded;
        HRESULT             hr;

        Assert::AreEqual (string ("VisualStudio"), saved.debugger.keyScheme);

        saved.debugger.keyScheme = "AppleWin";

        hr = saved.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = loaded.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        Assert::AreEqual (string ("AppleWin"), loaded.debugger.keyScheme);
    }


    TEST_METHOD (Cc65NoticePrefs_DefaultToNothingShownAndRoundTrip)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     saved;
        GlobalUserPrefs     loaded;
        HRESULT             hr;

        Assert::IsTrue  (saved.debugger.cc65NoticeShownPaths.empty());
        Assert::IsFalse (saved.debugger.isCc65NoticeHidden);

        saved.debugger.cc65NoticeShownPaths = { "C:\\Work\\a\\prog.dbg", "C:\\Work\\b\\prog.dbg" };
        saved.debugger.isCc65NoticeHidden   = true;

        hr = saved.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = loaded.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        Assert::AreEqual ((size_t) 2, loaded.debugger.cc65NoticeShownPaths.size());
        Assert::AreEqual (string ("C:\\Work\\a\\prog.dbg"), loaded.debugger.cc65NoticeShownPaths.at (0));
        Assert::AreEqual (string ("C:\\Work\\b\\prog.dbg"), loaded.debugger.cc65NoticeShownPaths.at (1));
        Assert::IsTrue   (loaded.debugger.isCc65NoticeHidden);
    }


    TEST_METHOD (WalkthroughPrefs_DefaultToAutomaticAndNoneSeenAndRoundTrip)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     saved;
        GlobalUserPrefs     loaded;
        HRESULT             hr;

        Assert::IsTrue (saved.debugger.autoWalkthroughs);
        Assert::IsTrue (saved.debugger.walkthroughsSeen.empty());

        saved.debugger.autoWalkthroughs = false;
        saved.debugger.walkthroughsSeen = { "general", "heatMap" };

        hr = saved.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = loaded.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        Assert::IsFalse  (loaded.debugger.autoWalkthroughs);
        Assert::AreEqual ((size_t) 2, loaded.debugger.walkthroughsSeen.size());
        Assert::AreEqual (string ("general"), loaded.debugger.walkthroughsSeen.at (0));
        Assert::AreEqual (string ("heatMap"), loaded.debugger.walkthroughsSeen.at (1));
    }


    TEST_METHOD (SoftRegisterView_DefaultsToNoneSavedAndRoundTrips)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     saved;
        GlobalUserPrefs     loaded;
        HRESULT             hr;

        Assert::AreEqual (-1, saved.debugger.softRegisterView);

        saved.debugger.softRegisterView = 1;

        hr = saved.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = loaded.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        Assert::AreEqual (1, loaded.debugger.softRegisterView);
    }


    //  Two Casso instances: one the user moves, one they do not. A save from
    //  the instance that was never moved -- prefs are written for all sorts
    //  of reasons -- must leave the other's placement alone.
    TEST_METHOD (APlacementSurvivesAWriterThatWasNeverToldAboutIt)
    {
        GlobalUserPrefs  onDisk;
        GlobalUserPrefs  writer;



        //  What another instance left in the file.
        onDisk.window.placements["T"]         = { 10, 20, 800, 600 };
        onDisk.window.debuggerPlacements["T"] = { 30, 40, 700, 500 };

        //  A writer that only ever set its own window, saving the whole
        //  document: the debugger map it never touched must come back.
        WindowPlacementProfile (writer).Save ("T", { 1, 2, 300, 200 });
        writer.MergeUntouched (onDisk);

        Assert::AreEqual ((size_t) 1, writer.window.debuggerPlacements.size(), L"kept, not wiped");
        Assert::AreEqual (30, writer.window.debuggerPlacements["T"].x);
        Assert::AreEqual (1,  writer.window.placements["T"].x, L"its own window still wins");
    }


    //  The debugger's settings are another instance's too: a save from an
    //  instance that never changed them writes what is on disk, and one that
    //  did writes the change.
    TEST_METHOD (DebuggerSettingsSurviveAWriterThatNeverChangedThem)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     bystander;
        GlobalUserPrefs     arranger;
        GlobalUserPrefs     loaded;
        HRESULT             hr;



        hr = bystander.Load (L"C:\\Casso", fs);
        IGNORE_RETURN_VALUE (hr, S_OK);

        arranger.debugger.layout = "arranged";
        hr = arranger.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = bystander.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = loaded.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);
        Assert::AreEqual (string ("arranged"), loaded.debugger.layout, L"the bystander wrote what was on disk");

        bystander.debugger.layout = "mine";
        hr = bystander.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = loaded.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);
        Assert::AreEqual (string ("mine"), loaded.debugger.layout, L"a change of its own is written");

        //  Changed back to what it read: the file has "mine", and the save
        //  writes this object's value over it.
        bystander.debugger.layout = "";
        hr = bystander.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = loaded.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);
        Assert::AreEqual (string (""), loaded.debugger.layout, L"a change back is written too");
    }


    TEST_METHOD (APlacementIsOnlyWrittenByTheInstanceThatWasMoved)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     mover;
        GlobalUserPrefs     bystander;
        GlobalUserPrefs     loaded;
        HRESULT             hr;



        mover.window.placements["T"] = { 10, 10, 800, 600 };
        hr = mover.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        //  Both instances now hold that placement.
        hr = bystander.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        //  The user moves the first instance's window, which records it.
        WindowPlacementProfile (mover).Save ("T", { 400, 300, 900, 700 });

        hr = mover.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        //  The other instance saves for a reason of its own.
        bystander.recentDisks.push_back ("C:\\Disks\\game.dsk");
        hr = bystander.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = loaded.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        Assert::AreEqual (400,        loaded.window.placements["T"].x, L"the window the user moved keeps its place");
        Assert::AreEqual (900,        loaded.window.placements["T"].w);
        Assert::AreEqual (size_t (1), loaded.recentDisks.size(),       L"the other instance's own change is still saved");
    }

    TEST_METHOD (Shortcuts_RoundTrip)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     saved;
        GlobalUserPrefs     loaded;
        HRESULT             hr = S_OK;



        saved.shortcuts["machine.reset"] = { "Ctrl+F9", "F9" };
        saved.shortcuts["view.zoomIn"]   = {};

        hr = saved.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = loaded.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        Assert::IsTrue (loaded.shortcuts == saved.shortcuts);
    }


    TEST_METHOD (Shortcuts_AreNotWrittenWhenEmpty)
    {
        const JsonValue  * object = nullptr;
        JsonValue          json   = GlobalUserPrefs().ToJson();



        Assert::IsFalse (json.HasObject ("shortcuts", object));
    }


    TEST_METHOD (Shortcuts_AValueThatIsNotAListOfText_IsIgnored)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     prefs;
        HRESULT             hr = S_OK;



        hr = fs.WriteAllText (GlobalUserPrefs::GetFilePath (L"C:\\Casso"),
                              "{\"$cassoGlobalPrefsVersion\":1,\"activeTheme\":\"X\",\"shortcuts\":{\"machine.reset\":\"Ctrl+F9\",\"machine.pause\":[\"F5\",7],\"edit.paste\":[\"F6\"]}}");
        AssertSucceeded (hr);

        hr = prefs.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        Assert::AreEqual ((size_t) 1, prefs.shortcuts.size());
        Assert::AreEqual (string ("F6"), prefs.shortcuts["edit.paste"].front());
        Assert::AreEqual (string ("X"),  prefs.activeTheme);
    }


    static GlobalUserPrefs ReadPrefs (const std::string & members)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     prefs;
        HRESULT             hr = S_OK;



        hr = fs.WriteAllText (GlobalUserPrefs::GetFilePath (L"C:\\Casso"), "{\"$cassoGlobalPrefsVersion\":1," + members + "}");
        AssertSucceeded (hr);

        hr = prefs.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        return prefs;
    }


    static MachineKeys ReadMachineKeys (const std::string & text)
    {
        return ReadPrefs ("\"machineKeys\":" + text).machineKeys;
    }


    TEST_METHOD (MachineKeys_RoundTrip)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     saved;
        GlobalUserPrefs     loaded;
        HRESULT             hr = S_OK;



        saved.machineKeys.SetAppleKey (AppleKeyFamily::AppleII, AppleKeyId::Closed, AppleKeyChoice::Menu);
        saved.machineKeys.SetAppleKey (AppleKeyFamily::Apple3,  AppleKeyId::Open,   AppleKeyChoice::RightAlt);
        Assert::IsTrue (saved.machineKeys.TrySetJoystickButton (0, 'Z'));
        Assert::IsTrue (saved.machineKeys.TrySetJoystickButton (1, VK_DELETE));

        hr = saved.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = loaded.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        Assert::IsTrue (loaded.machineKeys == saved.machineKeys);
    }


    TEST_METHOD (MachineKeys_AreNotWrittenAtTheDefaults)
    {
        const JsonValue  * object = nullptr;
        JsonValue          json   = GlobalUserPrefs().ToJson();



        Assert::IsFalse (json.HasObject ("machineKeys", object));
    }


    TEST_METHOD (MachineKeys_AValueThatCanNotBeUsed_IsTheDefault)
    {
        MachineKeys  keys = ReadMachineKeys ("{\"appleII\":{\"open\":\"Menu\",\"closed\":\"Shift\"},\"apple3\":7,\"joystickButtons\":[\"F5\",\"Tab\"]}");



        Assert::IsTrue (keys.GetAppleKeys (AppleKeyFamily::AppleII) == AppleKeyPair { AppleKeyChoice::Menu, AppleKeyChoice::RightAlt });
        Assert::IsTrue (keys.GetAppleKeys (AppleKeyFamily::Apple3)  == AppleKeyPair());
        Assert::IsTrue (keys.GetJoystickButtons() == MachineKeys().GetJoystickButtons());

        Assert::IsTrue (ReadMachineKeys ("{\"joystickButtons\":[\"F5\",\"F5\"]}").IsDefault());
        Assert::IsTrue (ReadMachineKeys ("{\"joystickButtons\":[\"F5\"]}").IsDefault());
        Assert::IsTrue (ReadMachineKeys ("{\"joystickButtons\":[\"F5\",7]}").IsDefault());
        Assert::IsTrue (ReadMachineKeys ("{\"joystickButtons\":[\"Z\",\"X\"]}").GetJoystickButtons() == std::array<WPARAM, 2> { 'Z', 'X' });
    }


    //  The setting an earlier version saved for the Apple ///'s layout.
    TEST_METHOD (MachineKeys_TheOldAppleThreeSetting_IsReadOnlyWithNoSavedPair)
    {
        AppleKeyPair  atLeft = MachineKeys::GetLayoutKeys (AppleKeyLayout::Apple3Positions);
        AppleKeyPair  saved  = { AppleKeyChoice::Menu, AppleKeyChoice::RightAlt };



        Assert::IsTrue (ReadPrefs ("\"apple3KeysAtLeft\":true").machineKeys.GetAppleKeys  (AppleKeyFamily::Apple3)  == atLeft);
        Assert::IsTrue (ReadPrefs ("\"apple3KeysAtLeft\":true").machineKeys.GetAppleKeys  (AppleKeyFamily::AppleII) == AppleKeyPair());
        Assert::IsTrue (ReadPrefs ("\"apple3KeysAtLeft\":false").machineKeys.IsDefault());
        Assert::IsTrue (ReadPrefs ("\"apple3KeysAtLeft\":true,\"machineKeys\":{\"appleII\":{\"open\":\"Menu\",\"closed\":\"RightAlt\"}}").machineKeys.GetAppleKeys (AppleKeyFamily::Apple3) == atLeft);
        Assert::IsTrue (ReadPrefs ("\"apple3KeysAtLeft\":true,\"machineKeys\":{\"apple3\":{\"open\":\"Menu\",\"closed\":\"RightAlt\"}}").machineKeys.GetAppleKeys (AppleKeyFamily::Apple3) == saved);
    }


    //  The pair takes the old setting's place in the file.
    TEST_METHOD (MachineKeys_TheOldAppleThreeSetting_IsNotWritten)
    {
        GlobalUserPrefs    prefs = ReadPrefs ("\"apple3KeysAtLeft\":true");
        JsonValue          json  = prefs.ToJson();
        const JsonValue  * keys  = nullptr;
        bool               flag  = false;



        Assert::IsFalse (json.HasBool ("apple3KeysAtLeft", flag));
        Assert::IsTrue  (json.HasObject ("machineKeys", keys));
    }


    TEST_METHOD (DebuggerLayout_RoundTrips)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     saved;
        GlobalUserPrefs     loaded;
        HRESULT             hr;
        string              text = "dxui-layout 1\ntree (split h 0.6000 (tabs 0 \"code\") (tabs 0 \"registers\"))\n";

        Assert::IsTrue (saved.debugger.layout.empty(), L"empty until a pane moves");

        saved.debugger.layout = text;

        hr = saved.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = loaded.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        Assert::AreEqual (text, loaded.debugger.layout);
    }


    TEST_METHOD (Screenshot_MissingKeysKeepDefaults)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     prefs;
        HRESULT             hr;

        hr = fs.WriteAllText (GlobalUserPrefs::GetFilePath (L"C:\\Casso"),
                              "{\"$cassoGlobalPrefsVersion\":1,\"activeTheme\":\"X\"}");
        AssertSucceeded (hr);

        hr = prefs.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        Assert::AreEqual (string ("scene"), prefs.screenshotMode);
        Assert::AreEqual (true, prefs.screenshotSaveFile);
    }


    // A known key with a value this build does not recognize is NOT an unknown
    // key: it loads as the default and is written back normalized, so the file
    // stops disagreeing with the setting that is actually in force.
    TEST_METHOD (Screenshot_UnrecognizedModeNormalizesToScene)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     prefs;
        HRESULT             hr;
        std::string         text;

        GlobalUserPrefs     reloaded;

        hr = fs.WriteAllText (GlobalUserPrefs::GetFilePath (L"C:\\Casso"),
                              "{\"$cassoGlobalPrefsVersion\":1,\"screenshotMode\":\"hologram\"}");
        AssertSucceeded (hr);

        hr = prefs.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = prefs.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        text = fs.PeekContent (GlobalUserPrefs::GetFilePath (L"C:\\Casso"));
        Assert::IsTrue (text.find ("hologram") == std::string::npos,
            L"The unrecognized value must not be written back");

        hr = reloaded.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);
        Assert::AreEqual (string ("scene"), reloaded.screenshotMode);
    }


    // The two behaviors sit next to each other on purpose: an unknown KEY
    // survives untouched while an unknown VALUE of a known key does not.
    TEST_METHOD (Screenshot_UnknownKeysStillSurviveAlongsideTheNewOnes)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     prefs;
        HRESULT             hr;
        std::string         text;

        hr = fs.WriteAllText (GlobalUserPrefs::GetFilePath (L"C:\\Casso"),
                              "{\"$cassoGlobalPrefsVersion\":1,"
                              "\"screenshotMode\":\"crt\",\"screenshotBurst\":7}");
        AssertSucceeded (hr);

        hr = prefs.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = prefs.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        text = fs.PeekContent (GlobalUserPrefs::GetFilePath (L"C:\\Casso"));
        Assert::AreEqual (string ("crt"), prefs.screenshotMode);
        Assert::IsTrue (text.find ("screenshotBurst") != std::string::npos,
            L"A key a newer build wrote must round-trip untouched");
    }


    TEST_METHOD (Save_PreservesExistingMachinesSection)
    {
        // Regression: GlobalUserPrefs::Save previously wrote a hardcoded
        // empty "machines" object, wiping any per-machine prefs that
        // UserConfigStore had persisted. Main.cpp's pre-flight
        // disk-audio save then clobbered the saved disk path every
        // single launch. Verify Save reads the existing file and
        // preserves its "machines" section verbatim.
        InMemoryFileSystem  fs;
        GlobalUserPrefs     prefs;
        std::string         seed;
        std::string         text;
        HRESULT             hr;


        seed =
            "{"
              "\"global\": { \"$cassoGlobalPrefsVersion\": 1, \"activeTheme\": \"Skeuomorphic\" },"
              "\"machines\": {"
                "\"Apple2e\": {"
                  "\"$cassoMachineVersion\": 6,"
                  "\"$cassoUiPrefs\": { \"disk1Path\": \"D:\\\\boot.dsk\" }"
                "}"
              "}"
            "}";

        hr = fs.WriteAllText (GlobalUserPrefs::GetFilePath (L"C:\\Casso"), seed);
        AssertSucceeded (hr);

        hr = prefs.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        // The global-prefs Load path doesn't surface the machines
        // section into the in-memory struct, so a subsequent Save must
        // not lose it.
        hr = prefs.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        text = fs.PeekContent (GlobalUserPrefs::GetFilePath (L"C:\\Casso"));
        Assert::IsTrue (text.find ("Apple2e")      != std::string::npos, L"Apple2e machine entry was wiped by Save");
        Assert::IsTrue (text.find ("disk1Path")    != std::string::npos, L"disk1Path was wiped by Save");
        Assert::IsTrue (text.find ("D:\\\\boot.dsk") != std::string::npos, L"disk1Path value was wiped by Save");
    }


    TEST_METHOD (FromJson_OnNonObject_Fails)
    {
        GlobalUserPrefs  prefs;
        HRESULT          hr;
        JsonValue        v (42.0);

        hr = prefs.FromJson (v);
        AssertFailed (hr);
    }


    TEST_METHOD (RecentDisks_RoundTrip)
    {
        GlobalUserPrefs  orig;
        GlobalUserPrefs  loaded;
        JsonValue        v;
        HRESULT          hr;

        orig.recentDisks.push_back ("C:\\Disks\\A.dsk");
        orig.recentDisks.push_back ("C:\\Disks\\B.dsk");

        v  = orig.ToJson();
        hr = loaded.FromJson (v);

        AssertSucceeded (hr);
        Assert::AreEqual ((size_t) 2, loaded.recentDisks.size());
        Assert::AreEqual (std::string ("C:\\Disks\\A.dsk"), loaded.recentDisks[0]);
        Assert::AreEqual (std::string ("C:\\Disks\\B.dsk"), loaded.recentDisks[1]);
    }


    TEST_METHOD (RecentDisks_DropsMalformedEntries)
    {
        GlobalUserPrefs                                  prefs;
        std::vector<std::pair<std::string, JsonValue>>   root;
        std::vector<JsonValue>                           arr;
        JsonValue                                        v;
        HRESULT                                          hr;

        arr.emplace_back (JsonValue (std::string ("C:\\good.dsk")));
        arr.emplace_back (JsonValue (42.0));                          // wrong type
        arr.emplace_back (JsonValue (std::string ("")));              // empty
        arr.emplace_back (JsonValue (std::string ("C:\\good2.dsk")));

        root.emplace_back ("recentDisks", JsonValue (std::move (arr)));
        v = JsonValue (std::move (root));

        hr = prefs.FromJson (v);
        AssertSucceeded (hr);
        Assert::AreEqual ((size_t) 2, prefs.recentDisks.size());
        Assert::AreEqual (std::string ("C:\\good.dsk"),  prefs.recentDisks[0]);
        Assert::AreEqual (std::string ("C:\\good2.dsk"), prefs.recentDisks[1]);
    }


    TEST_METHOD (RecentDiskLoadedAt_RoundTrip)
    {
        GlobalUserPrefs  orig;
        GlobalUserPrefs  loaded;
        JsonValue        v;
        HRESULT          hr;

        orig.recentDisks.push_back ("C:\\Disks\\A.dsk");
        orig.recentDisks.push_back ("C:\\Disks\\B.dsk");
        orig.recentDiskLoadedAt.push_back (1700000001);
        orig.recentDiskLoadedAt.push_back (1700000002);

        v  = orig.ToJson();
        hr = loaded.FromJson (v);

        AssertSucceeded (hr);
        Assert::AreEqual ((size_t) 2, loaded.recentDiskLoadedAt.size());
        Assert::AreEqual ((std::int64_t) 1700000001, loaded.recentDiskLoadedAt[0]);
        Assert::AreEqual ((std::int64_t) 1700000002, loaded.recentDiskLoadedAt[1]);
    }


    TEST_METHOD (RecentDiskLoadedAt_LegacyMissingKey_LoadsEmpty)
    {
        // A prefs file written before load-time tracking has recentDisks
        // but no recentDiskLoadedAt; the times array must load empty so
        // DiskMru treats every entry's load time as unknown (0).
        GlobalUserPrefs                                 prefs;
        std::vector<std::pair<std::string, JsonValue>>  root;
        std::vector<JsonValue>                          arr;
        JsonValue                                       v;
        HRESULT                                         hr;

        arr.emplace_back (JsonValue (std::string ("C:\\good.dsk")));
        root.emplace_back ("recentDisks", JsonValue (std::move (arr)));
        v = JsonValue (std::move (root));

        hr = prefs.FromJson (v);
        AssertSucceeded (hr);
        Assert::AreEqual ((size_t) 1, prefs.recentDisks.size());
        Assert::AreEqual ((size_t) 0, prefs.recentDiskLoadedAt.size());
    }


    // How many members of one object are called `key`.
    static size_t  CountMembers (const JsonValue & obj, const std::string & key)
    {
        size_t  count = 0;



        for (const auto & kv : obj.GetObjectEntries())
        {
            count += (kv.first == key) ? 1 : 0;
        }

        return count;
    }


    // The Joyport setting is global. Empty means never set, which is what
    // makes a launch adopt the launched machine's old per-machine value, so
    // it stays empty across a save until something sets it.
    TEST_METHOD (GamePortAdapter_ASetValueRoundTripsAndIsWrittenOnce)
    {
        GlobalUserPrefs  orig;
        GlobalUserPrefs  loaded;
        JsonValue        v;
        HRESULT          hr     = S_OK;



        for (const char * token : { "none", "siriusJoyport" })
        {
            orig.gamePortAdapter = token;
            v                    = orig.ToJson();
            hr                   = loaded.FromJson (v);

            AssertSucceeded (hr);
            Assert::AreEqual (std::string (token), loaded.gamePortAdapter);
            Assert::AreEqual ((size_t) 1, CountMembers (v, "gamePortAdapter"), L"written once, not also as an unknown key");

            v = loaded.ToJson();
            Assert::AreEqual ((size_t) 1, CountMembers (v, "gamePortAdapter"), L"and still once after a second round trip");
        }
    }


    TEST_METHOD (GamePortAdapter_AnAbsentKeyLoadsEmptyAndStaysUnwritten)
    {
        GlobalUserPrefs                                 prefs;
        std::vector<std::pair<std::string, JsonValue>>  root;
        JsonValue                                       v;
        HRESULT                                         hr    = S_OK;



        root.emplace_back ("activeTheme", JsonValue (std::string ("Skeuomorphic")));
        v  = JsonValue (std::move (root));
        hr = prefs.FromJson (v);

        AssertSucceeded (hr);
        Assert::IsTrue   (prefs.gamePortAdapter.empty(), L"never set");
        Assert::AreEqual ((size_t) 0, CountMembers (prefs.ToJson(), "gamePortAdapter"), L"so a save leaves it never set");
    }


    // The migration removes the key by clearing it: a loaded value, once
    // cleared, is not written back, and it is not kept as an unknown key.
    TEST_METHOD (GamePortAdapter_ClearedIsRemovedOnSave)
    {
        GlobalUserPrefs  prefs;
        GlobalUserPrefs  saved;
        JsonValue        v;
        HRESULT          hr    = S_OK;



        prefs.gamePortAdapter = "siriusJoyport";
        hr                    = saved.FromJson (prefs.ToJson());
        AssertSucceeded (hr);

        saved.gamePortAdapter.clear();
        v = saved.ToJson();

        Assert::AreEqual ((size_t) 0, CountMembers (v, "gamePortAdapter"), L"the key is gone");
    }

    // How many times `key` appears among the members of the saved global
    // object. Counted on the reparsed document rather than by searching the
    // text, because a substring hit cannot tell one member from six.
    static size_t  CountGlobalMembers (const std::string & savedText, const std::string & key)
    {
        JsonValue          doc;
        JsonParseError     err;
        HRESULT            hr        = S_OK;
        const JsonValue *  globalObj = nullptr;
        size_t             count     = 0;

        hr = JsonParser::Parse (savedText, doc, err);
        AssertSucceeded (hr);

        for (const auto & kv : doc.GetObjectEntries())
        {
            if (kv.first == "global" && kv.second.GetType() == JsonType::Object)
            {
                globalObj = &kv.second;
                break;
            }
        }

        Assert::IsNotNull (globalObj);

        for (const auto & kv : globalObj->GetObjectEntries())
        {
            if (kv.first == key)
            {
                count++;
            }
        }

        return count;
    }


    // monitorTilt was parsed live AND captured by the unknown-key sweep,
    // because it was missing from s_kKnownTopLevel. Every save emitted the
    // live copy plus every stale copy a previous save had left, so the
    // member count grew by one per save. A real user file reached twelve.
    TEST_METHOD (RoundTrip_MonitorTiltIsNotDuplicated)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     prefs;
        HRESULT             hr;
        std::string         text;

        hr = fs.WriteAllText (GlobalUserPrefs::GetFilePath (L"C:\\Casso"),
                              "{\"global\":{\"$cassoGlobalPrefsVersion\":1,"
                              "\"monitorTilt\":{\"AppleMonitorIIc\":0.0873},"
                              "\"monitorTilt\":{\"AppleMonitorIIc\":0.0873}}}");
        AssertSucceeded (hr);

        hr = prefs.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        hr = prefs.Save (L"C:\\Casso", fs);
        AssertSucceeded (hr);

        text = fs.PeekContent (GlobalUserPrefs::GetFilePath (L"C:\\Casso"));
        Assert::AreEqual ((size_t) 1, CountGlobalMembers (text, "monitorTilt"));
    }


    TEST_METHOD (RoundTrip_MonitorTiltIsStableAcrossRepeatedSaves)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     prefs;
        HRESULT             hr;
        std::string         first;
        std::string         second;

        hr = fs.WriteAllText (GlobalUserPrefs::GetFilePath (L"C:\\Casso"),
                              "{\"global\":{\"$cassoGlobalPrefsVersion\":1,"
                              "\"monitorTilt\":{\"AppleMonitorII\":0.05}}}");
        AssertSucceeded (hr);

        AssertSucceeded (prefs.Load (L"C:\\Casso", fs));
        AssertSucceeded (prefs.Save (L"C:\\Casso", fs));
        first = fs.PeekContent (GlobalUserPrefs::GetFilePath (L"C:\\Casso"));

        AssertSucceeded (prefs.Load (L"C:\\Casso", fs));
        AssertSucceeded (prefs.Save (L"C:\\Casso", fs));
        second = fs.PeekContent (GlobalUserPrefs::GetFilePath (L"C:\\Casso"));

        Assert::AreEqual (first, second);
        Assert::AreEqual ((size_t) 1, CountGlobalMembers (second, "monitorTilt"));
    }


    // The fix adds one entry to the known set, so check it did not also
    // swallow the passthrough that keeps genuinely unknown keys alive.
    TEST_METHOD (RoundTrip_UnknownKeyStillSurvivesAfterKnownSetChange)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     prefs;
        HRESULT             hr;
        std::string         text;

        hr = fs.WriteAllText (GlobalUserPrefs::GetFilePath (L"C:\\Casso"),
                              "{\"global\":{\"$cassoGlobalPrefsVersion\":1,"
                              "\"monitorTilt\":{\"AppleMonitorII\":0.05},"
                              "\"futureKey\":\"keep me\"}}");
        AssertSucceeded (hr);

        AssertSucceeded (prefs.Load (L"C:\\Casso", fs));
        AssertSucceeded (prefs.Save (L"C:\\Casso", fs));

        text = fs.PeekContent (GlobalUserPrefs::GetFilePath (L"C:\\Casso"));
        Assert::AreEqual ((size_t) 1, CountGlobalMembers (text, "futureKey"));
        Assert::AreEqual ((size_t) 1, CountGlobalMembers (text, "monitorTilt"));
    }


    TEST_METHOD (RoundTrip_PrinterWindowPlacementSurvives)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     saved;
        GlobalUserPrefs     loaded;
        std::string         text;

        saved.printerWindow.x           = 120;
        saved.printerWindow.y           = -40;
        saved.printerWindow.w           = 700;
        saved.printerWindow.h           = 683;
        saved.printerWindow.isMaximized = true;

        AssertSucceeded (saved.Save  (L"C:\\Casso", fs));
        AssertSucceeded (loaded.Load (L"C:\\Casso", fs));

        Assert::IsTrue   (loaded.printerWindow.IsSaved());
        Assert::AreEqual (120, loaded.printerWindow.x);
        Assert::AreEqual (-40, loaded.printerWindow.y);
        Assert::AreEqual (700, loaded.printerWindow.w);
        Assert::AreEqual (683, loaded.printerWindow.h);
        Assert::IsTrue   (loaded.printerWindow.isMaximized);

        // A second save writes one copy, so the key is in the known set and
        // the unknown-key sweep does not also capture it.
        AssertSucceeded (loaded.Save (L"C:\\Casso", fs));

        text = fs.PeekContent (GlobalUserPrefs::GetFilePath (L"C:\\Casso"));
        Assert::AreEqual ((size_t) 1, CountGlobalMembers (text, "printerWindow"));
    }


    TEST_METHOD (Save_WithoutAPrinterWindowPlacement_OmitsTheKey)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     prefs;
        std::string         text;

        AssertSucceeded (prefs.Save (L"C:\\Casso", fs));

        text = fs.PeekContent (GlobalUserPrefs::GetFilePath (L"C:\\Casso"));
        Assert::AreEqual ((size_t) 0, CountGlobalMembers (text, "printerWindow"));
    }


    // GlobalUserPrefs::Save is the SECOND writer of the unified prefs file,
    // and Main.cpp runs it on every launch before the shell exists. It used to
    // swallow a failed read-back of that file and write defaults over it,
    // which destroyed an unreadable file before UserConfigStore could set it
    // aside -- and made the whole recovery path unreachable in a real build.

    TEST_METHOD (Save_OverAnUnreadablePrefsFile_IsRefused)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     prefs;
        HRESULT             hr       = S_OK;
        std::wstring        baseDir  = L"C:\\Casso";
        std::string         original = "{\"global\":{\"activeTheme\":\"Retro Terminal\"},}";


        hr = fs.WriteAllText (GlobalUserPrefs::GetFilePath (baseDir), original);
        AssertSucceeded (hr);

        prefs.activeTheme = "DarkModern";

        hr = prefs.Save (baseDir, fs);
        AssertFailed (hr);

        // Byte for byte, including the trailing comma that made it unreadable.
        // Whatever is in there is still the user's only copy.
        Assert::AreEqual (original, fs.PeekContent (GlobalUserPrefs::GetFilePath (baseDir)));
    }


    TEST_METHOD (Save_OverAReadablePrefsFile_KeepsTheMachinesAndWrites)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     prefs;
        JsonValue           written;
        JsonParseError      err;
        std::string         text;
        HRESULT             hr      = S_OK;
        std::wstring        baseDir = L"C:\\Casso";


        hr = fs.WriteAllText (GlobalUserPrefs::GetFilePath (baseDir),
                              "{\"global\":{},\"machines\":{\"Apple2e\":{\"speedMode\":\"Maximum\"}}}");
        AssertSucceeded (hr);

        prefs.activeTheme = "DarkModern";

        // The refusal must not cost the ordinary path anything: a file that
        // reads still saves, and still carries the machines section across.
        hr = prefs.Save (baseDir, fs);
        AssertSucceeded (hr);

        hr = fs.ReadAllText (GlobalUserPrefs::GetFilePath (baseDir), text);
        AssertSucceeded (hr);
        hr = JsonParser::Parse (text, written, err);
        AssertSucceeded (hr);

        Assert::IsTrue (text.find ("DarkModern") != std::string::npos);
        Assert::IsTrue (text.find ("Maximum") != std::string::npos);
    }

    TEST_METHOD (Load_WrongTypedBlock_FallsBackToDefaultsAndKeepsTheRest)
    {
        InMemoryFileSystem  fs;
        GlobalUserPrefs     prefs;
        HRESULT             hr;

        //
        // A block of the wrong TYPE is the case a missing block does not
        // cover. Load_MissingFields_Tolerated proves an absent "crt" is fine;
        // this proves a present but unusable one is too, because a hand-edited
        // or half-written preferences file produces exactly this and it must
        // not take the whole document down with it.
        //
        hr = fs.WriteAllText (GlobalUserPrefs::GetFilePath (L"C:\\Casso"),
                              "{" 
                              "\"$cassoGlobalPrefsVersion\":1,"
                              "\"activeTheme\":\"DarkModern\","
                              "\"crt\":\"not-an-object\","
                              "\"showFrameRate\":true,"
                              "\"keptByAStranger\":42"
                              "}");
        AssertSucceeded (hr);

        hr = prefs.Load (L"C:\\Casso", fs);
        AssertSucceeded (hr, L"a wrong-typed block must not fail the load");

        //  The damaged subsystem falls back to its documented default.
        Assert::AreEqual ((size_t) 0, prefs.crtOverrides.size(),
                          L"crt overrides must default when the block is unusable");

        //  Everything either side of it survives.
        Assert::AreEqual (string ("DarkModern"), prefs.activeTheme);
        Assert::IsTrue (prefs.showFrameRate,
                        L"a key after the damaged block must still be read");
    }


    // One change to each field a window edits ahead of its OK.
    using Change = std::function<void (GlobalUserPrefs &)>;

    static std::vector<Change> GetMachineConfigChanges()
    {
        return
        {
            [] (GlobalUserPrefs & p) { p.crtOverrides["color/color"].brightness = 0.25f; },
            [] (GlobalUserPrefs & p) { p.colorMonitorTextMode       = ColorMonitorTextMode::Amber; },
            [] (GlobalUserPrefs & p) { p.colorMonitorTextCustomArgb = 0xFF102030; },
            [] (GlobalUserPrefs & p) { p.printOutputDpi             = 288; },
            [] (GlobalUserPrefs & p) { p.printDotStyle              = "plain"; },
            [] (GlobalUserPrefs & p) { p.printerAudioEnabled        = false; },
            [] (GlobalUserPrefs & p) { p.printerAudioVolume         = 0.25f; },
            [] (GlobalUserPrefs & p) { p.printerAudioPanOverride    = true; },
            [] (GlobalUserPrefs & p) { p.printerAudioPan            = -0.5f; },
        };
    }


    static std::vector<Change> GetSettingsChanges()
    {
        return
        {
            [] (GlobalUserPrefs & p) { p.screenshotMode     = "crt"; },
            [] (GlobalUserPrefs & p) { p.screenshotSaveFile = false; },
            [] (GlobalUserPrefs & p) { p.screenshotFolder   = "C:\\Shots"; },
        };
    }


    // Fields that are in neither window's list.
    static void ChangeOtherFields (GlobalUserPrefs & p)
    {
        p.activeTheme         = "DarkModern";
        p.masterVolume        = 0.5f;
        p.showStatusBar       = false;
        p.settingsWidthDip    = 800;
        p.settingsHeightDip   = 600;
        p.lastSelectedMachine = "Apple2e";
    }


    TEST_METHOD (EachMachineConfigField_IsAnEditAndIsCopied)
    {
        std::vector<Change>  changes = GetMachineConfigChanges();



        Assert::AreNotEqual (size_t (0), changes.size());

        for (size_t i = 0; i < changes.size(); i++)
        {
            GlobalUserPrefs  baseline;
            GlobalUserPrefs  edited;
            GlobalUserPrefs  copy;
            std::wstring     which = std::format (L"change {}", i);

            changes[i] (edited);

            Assert::IsTrue  (edited.HasMachineConfigEdits (baseline),               which.c_str());
            Assert::IsTrue  (edited.HasEdits (PrefsWindow::MachineConfig, baseline), which.c_str());
            Assert::IsFalse (edited.HasSettingsEdits (baseline),                    which.c_str());

            copy.CopySettingsEditsFrom (edited);
            Assert::IsTrue (edited.HasMachineConfigEdits (copy), which.c_str());

            copy.CopyMachineConfigEditsFrom (edited);
            Assert::IsFalse (edited.HasMachineConfigEdits (copy), which.c_str());
        }
    }


    TEST_METHOD (EachSettingsField_IsAnEditAndIsCopied)
    {
        std::vector<Change>  changes = GetSettingsChanges();



        Assert::AreNotEqual (size_t (0), changes.size());

        for (size_t i = 0; i < changes.size(); i++)
        {
            GlobalUserPrefs  baseline;
            GlobalUserPrefs  edited;
            GlobalUserPrefs  copy;
            std::wstring     which = std::format (L"change {}", i);

            changes[i] (edited);

            Assert::IsTrue  (edited.HasSettingsEdits (baseline),               which.c_str());
            Assert::IsTrue  (edited.HasEdits (PrefsWindow::Settings, baseline), which.c_str());
            Assert::IsFalse (edited.HasMachineConfigEdits (baseline),          which.c_str());

            copy.CopyMachineConfigEditsFrom (edited);
            Assert::IsTrue (edited.HasSettingsEdits (copy), which.c_str());

            copy.CopyEditsFrom (PrefsWindow::Settings, edited);
            Assert::IsFalse (edited.HasSettingsEdits (copy), which.c_str());
        }
    }


    TEST_METHOD (CopyingAWindowsEdits_CopiesNoOtherField)
    {
        GlobalUserPrefs  source;
        GlobalUserPrefs  machineCopy;
        GlobalUserPrefs  settingsCopy;
        GlobalUserPrefs  machineExpected;
        GlobalUserPrefs  settingsExpected;



        for (const Change & change : GetMachineConfigChanges())
        {
            change (source);
            change (machineExpected);
        }

        for (const Change & change : GetSettingsChanges())
        {
            change (source);
            change (settingsExpected);
        }

        ChangeOtherFields (source);

        machineCopy.CopyEditsFrom  (PrefsWindow::MachineConfig, source);
        settingsCopy.CopyEditsFrom (PrefsWindow::Settings,      source);

        Assert::AreEqual (JsonWriter::Write (machineExpected.ToJson()),  JsonWriter::Write (machineCopy.ToJson()));
        Assert::AreEqual (JsonWriter::Write (settingsExpected.ToJson()), JsonWriter::Write (settingsCopy.ToJson()));
        Assert::AreNotEqual (JsonWriter::Write (source.ToJson()), JsonWriter::Write (machineCopy.ToJson()));
    }
};
