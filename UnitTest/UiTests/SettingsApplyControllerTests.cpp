#include "Pch.h"

#include "SettingsApplyFakes.h"

#include "Config/GlobalUserPrefs.h"
#include "Config/UserConfigStore.h"
#include "HResultAssert.h"
#include "Shell/Input/IKeyboardLayoutInfo.h"
#include "Ui/Settings/KeyboardPageState.h"
#include "Ui/Settings/PendingPrefsEdits.h"
#include "Ui/Settings/SettingsApplyController.h"
#include "resource.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsApplyControllerTests
//
//  OK and Cancel for the Settings window: the staged theme, "Apply now", the
//  Theme page's check boxes, and the Screenshots edits, which take effect
//  before OK. Run with a fake host and an in-memory file system.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SettingsApplyControllerTests)
{
public:

    // The Settings window open over loaded preferences: the store, the live
    // preferences, a copy of them from before any edit, and the controller.
    // machineWindow is the Machine configuration window, for a test that has
    // it open too.
    struct Fixture
    {
        WriteFailFileSystem      fs;
        UserConfigStore          store { L"C:\\Casso" };
        GlobalUserPrefs          prefs;
        GlobalUserPrefs          before;
        FakeSettingsApplyHost    host;
        PendingPrefsEdits        machineWindow;
        SettingsApplyController  apply;

        Fixture()
        {
            UserConfigStore::LoadReport  report;
            HRESULT                      hr = store.LoadAll (prefs, fs, report);

            AssertSucceeded (hr);

            hr = store.SaveAll (prefs, fs);
            AssertSucceeded (hr);

            before     = prefs;
            host.prefs = &prefs;

            machineWindow.Bind (PrefsWindow::MachineConfig, &prefs, &store);

            apply.Bind (&store, &prefs, &fs, &host);
            apply.SnapshotBaselines();
        }

        void EditScreenshots()
        {
            prefs.screenshotMode     = "crt";
            prefs.screenshotSaveFile = !before.screenshotSaveFile;
            prefs.screenshotFolder   = "C:\\Shots";
        }

        void StageEveryPick()
        {
            apply.StagePendingTheme   ("DarkModern");
            apply.StageCrtMonitor     (!before.crtMonitor);
            apply.StageAutoHideDrives (!before.autoHideDrives);
            apply.StageSwitchBar      (!before.showSwitchBar);
        }

        GlobalUserPrefs ReadFile()
        {
            GlobalUserPrefs  onDisk;
            HRESULT          hr = store.ReadGlobalPrefs (fs, onDisk);

            AssertSucceeded (hr);

            return onDisk;
        }
    };


    TEST_METHOD (Ok_SavesTheScreenshotsEdits)
    {
        Fixture  f;



        f.EditScreenshots();
        f.apply.CommitApply();

        Assert::IsFalse  (f.ReadFile().HasSettingsEdits (f.prefs), L"the file after OK");
        Assert::IsTrue   (f.ReadFile().HasSettingsEdits (f.before));
        Assert::AreEqual (size_t (0), f.host.notifications.size());
    }


    TEST_METHOD (Ok_WithNothingToSave_DoesNotWriteTheFile)
    {
        Fixture  f;



        f.fs.fFailWrite = true;
        f.apply.CommitApply();

        Assert::AreEqual (size_t (0), f.host.notifications.size(), L"no save ran, so none failed");
        Assert::AreEqual (size_t (0), f.host.calls.size());
    }


    TEST_METHOD (Ok_AppliesAndSavesTheStagedThemeAndCheckBoxes)
    {
        Fixture          f;
        GlobalUserPrefs  onDisk;



        f.StageEveryPick();
        Assert::AreEqual (size_t (0), f.host.calls.size(), L"a staged pick waits for OK");

        f.apply.CommitApply();
        onDisk = f.ReadFile();

        Assert::AreEqual (size_t (1), f.host.CountCalls ("theme:DarkModern"));
        Assert::AreEqual (size_t (1), f.host.CountCalls ("crtMonitor:"));
        Assert::AreEqual (size_t (1), f.host.CountCalls ("autoHideDrives:"));
        Assert::AreEqual (size_t (1), f.host.CountCalls ("switchBar:"));

        Assert::AreEqual (std::string ("DarkModern"), onDisk.activeTheme);
        Assert::AreEqual (!f.before.crtMonitor,     onDisk.crtMonitor);
        Assert::AreEqual (!f.before.autoHideDrives, onDisk.autoHideDrives);
        Assert::AreEqual (!f.before.showSwitchBar,  onDisk.showSwitchBar);
        Assert::AreEqual (size_t (0), f.host.notifications.size());
    }


    TEST_METHOD (Ok_SavesAndAppliesTheShortcuts)
    {
        Fixture      f;
        ShortcutSet  shortcuts;



        shortcuts.Assign (IDM_MACHINE_RESET, { VK_F9, true });
        f.apply.StageShortcuts (shortcuts);
        Assert::AreEqual (size_t (0), f.host.shortcutSets.size(), L"staged shortcuts wait for OK");

        f.apply.CommitApply();

        Assert::IsTrue   (f.ReadFile().shortcuts == shortcuts.GetOverrides());
        Assert::AreEqual (size_t (1), f.host.shortcutSets.size());
        Assert::IsTrue   (f.host.shortcutSets[0] == shortcuts);
    }


    TEST_METHOD (Ok_WithoutChangedShortcuts_DoesNotWriteThem)
    {
        Fixture  f;



        f.EditScreenshots();
        f.apply.CommitApply();

        Assert::IsTrue   (f.ReadFile().shortcuts.empty());
        Assert::AreEqual (size_t (0), f.host.shortcutSets.size());
    }


    TEST_METHOD (Cancel_DropsTheShortcuts)
    {
        Fixture      f;
        ShortcutSet  shortcuts;



        shortcuts.Assign (IDM_MACHINE_RESET, { VK_F9, true });
        f.apply.StageShortcuts (shortcuts);
        f.apply.Cancel();
        f.apply.CommitApply();

        Assert::IsTrue   (f.ReadFile().shortcuts.empty());
        Assert::AreEqual (size_t (0), f.host.shortcutSets.size());
    }


    TEST_METHOD (FailedSaveAtOk_DoesNotApplyTheShortcuts)
    {
        Fixture      f;
        ShortcutSet  shortcuts;



        shortcuts.Assign (IDM_MACHINE_RESET, { VK_F9, true });
        f.apply.StageShortcuts (shortcuts);

        f.fs.fFailWrite = true;
        f.apply.CommitApply();

        Assert::AreEqual (size_t (1), f.host.notifications.size());
        Assert::AreEqual (size_t (0), f.host.shortcutSets.size());
        Assert::IsTrue   (f.prefs.shortcuts.empty(), L"a later save does not write them");
    }


    TEST_METHOD (ResetShortcuts_ThroughOkAndCancel)
    {
        Fixture                 f;
        NullKeyboardLayoutInfo  layout;
        KeyboardPageState       page (layout);
        ShortcutSet             changed;



        changed.Assign (IDM_MACHINE_RESET, { VK_F9,  true });
        changed.Assign (IDM_MACHINE_PAUSE, { VK_F11, true });
        f.apply.StageShortcuts (changed);
        f.apply.CommitApply();

        page.Start (changed);
        page.SelectCommand (IDM_MACHINE_RESET);
        page.RequestResetCommand();
        f.apply.StageShortcuts (page.GetShortcuts());
        f.apply.CommitApply();
        Assert::AreEqual (size_t (1), f.ReadFile().shortcuts.size(), L"one of the two is reset");

        page.ResetAllShortcuts();
        f.apply.StageShortcuts (page.GetShortcuts());
        f.apply.Cancel();
        Assert::AreEqual (size_t (1), f.ReadFile().shortcuts.size(), L"after Cancel");

        f.apply.StageShortcuts (page.GetShortcuts());
        f.apply.CommitApply();
        Assert::IsTrue   (f.ReadFile().shortcuts.empty(), L"after Reset all shortcuts and OK");
    }


    static MachineKeys MakeMachineKeys()
    {
        MachineKeys  keys;



        keys.SetAppleKey (AppleKeyFamily::AppleII, AppleKeyId::Closed, AppleKeyChoice::Menu);

        return keys;
    }


    TEST_METHOD (Ok_SavesAndAppliesTheMachineKeys)
    {
        Fixture  f;



        f.apply.StageMachineKeys (MakeMachineKeys());
        Assert::AreEqual (size_t (0), f.host.machineKeySets.size(), L"staged keys wait for OK");

        f.apply.CommitApply();
        f.apply.CommitApply();

        Assert::IsTrue   (f.ReadFile().machineKeys == MakeMachineKeys());
        Assert::AreEqual (size_t (1), f.host.machineKeySets.size());
        Assert::IsTrue   (f.host.machineKeySets[0] == MakeMachineKeys());
    }


    TEST_METHOD (Cancel_DropsTheMachineKeys)
    {
        Fixture  f;



        f.apply.StageMachineKeys (MakeMachineKeys());
        f.apply.Cancel();
        f.apply.CommitApply();

        Assert::IsTrue   (f.prefs.machineKeys.IsDefault());
        Assert::AreEqual (size_t (0), f.host.machineKeySets.size());
    }


    TEST_METHOD (FailedSaveAtOk_DoesNotApplyTheMachineKeys)
    {
        Fixture  f;



        f.apply.StageMachineKeys (MakeMachineKeys());

        f.fs.fFailWrite = true;
        f.apply.CommitApply();

        Assert::AreEqual (size_t (1), f.host.notifications.size());
        Assert::AreEqual (size_t (0), f.host.machineKeySets.size());
        Assert::IsTrue   (f.prefs.machineKeys.IsDefault(), L"a later save does not write them");
    }


    TEST_METHOD (Ok_AppliesEachStagedPickOnce)
    {
        Fixture  f;
        size_t   callsAfterOk = 0;



        f.StageEveryPick();
        f.apply.CommitApply();
        callsAfterOk = f.host.calls.size();

        f.apply.CommitApply();

        Assert::AreEqual (callsAfterOk, f.host.calls.size());
    }


    TEST_METHOD (ApplyNow_ThenCancel_PutsTheThemeBack)
    {
        Fixture  f;



        f.apply.ApplyThemeLive ("DarkModern");

        Assert::AreEqual (size_t (1), f.host.CountCalls ("themeLive:DarkModern"));

        f.apply.Cancel();

        Assert::AreEqual (std::string ("themeLive:") + f.before.activeTheme, f.host.calls.back());
        Assert::AreEqual (size_t (0), f.host.CountCalls ("theme:"), L"nothing was saved");
        Assert::AreEqual (f.before.activeTheme, f.ReadFile().activeTheme);

        f.apply.CommitApply();
        Assert::AreEqual (size_t (0), f.host.CountCalls ("theme:"), L"Cancel dropped the staged theme");
    }


    TEST_METHOD (ApplyNow_ThenOk_SavesTheTheme)
    {
        Fixture  f;



        f.apply.ApplyThemeLive ("DarkModern");
        f.apply.CommitApply();

        Assert::AreEqual (std::string ("DarkModern"), f.ReadFile().activeTheme);

        f.apply.Cancel();
        Assert::AreEqual (size_t (1), f.host.CountCalls ("themeLive:"), L"after OK there is no Apply now to undo");
    }


    TEST_METHOD (Cancel_RestoresTheScreenshotsEdits)
    {
        Fixture  f;
        HRESULT  hr = S_OK;



        f.EditScreenshots();
        Assert::IsTrue (f.prefs.HasSettingsEdits (f.before));

        f.apply.Cancel();
        Assert::IsFalse (f.prefs.HasSettingsEdits (f.before), L"the live preferences after Cancel");

        hr = f.store.SaveAll (f.prefs, f.fs);
        AssertSucceeded (hr);
        Assert::IsFalse (f.ReadFile().HasSettingsEdits (f.before), L"the file after Cancel and a save");
    }


    TEST_METHOD (Cancel_DropsTheStagedPicks)
    {
        Fixture  f;



        f.StageEveryPick();
        f.apply.Cancel();
        f.apply.CommitApply();

        Assert::AreEqual (size_t (0), f.host.calls.size());
    }


    TEST_METHOD (SaveWhileOpen_DoesNotWriteTheEdits)
    {
        Fixture  f;
        HRESULT  hr = S_OK;



        f.EditScreenshots();
        f.prefs.masterVolume = 0.5f;

        hr = f.store.SaveAll (f.prefs, f.fs);
        AssertSucceeded (hr);

        Assert::IsFalse  (f.ReadFile().HasSettingsEdits (f.before), L"the file after a save from elsewhere");
        Assert::AreEqual (0.5f, f.ReadFile().masterVolume, L"the save wrote the volume change");
        Assert::IsTrue   (f.prefs.HasSettingsEdits (f.before), L"the live preferences have the edits");
    }


    TEST_METHOD (FailedSaveAtOk_NotifiesAndCancelRestores)
    {
        Fixture  f;
        HRESULT  hr = S_OK;



        f.EditScreenshots();

        f.fs.fFailWrite = true;
        f.apply.CommitApply();
        f.fs.fFailWrite = false;

        Assert::AreEqual (size_t (1), f.host.notifications.size());
        Assert::IsTrue (f.host.notifications[0].starts_with (L"Settings not saved"));

        hr = f.store.SaveAll (f.prefs, f.fs);
        AssertSucceeded (hr);
        Assert::IsFalse (f.ReadFile().HasSettingsEdits (f.before), L"a later save does not write what OK could not");

        f.apply.Cancel();
        Assert::IsFalse (f.prefs.HasSettingsEdits (f.before), L"Cancel restores the values from before the window opened");
    }


    TEST_METHOD (FailedSaveAtOk_WithOnlyAThemeStaged_Notifies)
    {
        Fixture  f;



        f.apply.StagePendingTheme ("DarkModern");

        f.fs.fFailWrite = true;
        f.apply.CommitApply();

        Assert::AreEqual (size_t (1), f.host.notifications.size());
        Assert::IsTrue (f.host.notifications[0].starts_with (L"Settings not saved"));
    }


    //  The theme's save writes the whole file while Machine configuration has
    //  an unsaved edit.
    TEST_METHOD (Ok_DoesNotWriteTheOtherWindowsUnsavedEdits)
    {
        Fixture          f;
        GlobalUserPrefs  onDisk;



        f.machineWindow.Begin();
        f.prefs.printOutputDpi = f.before.printOutputDpi * 2;

        f.EditScreenshots();
        f.apply.StagePendingTheme ("DarkModern");
        f.apply.CommitApply();
        onDisk = f.ReadFile();

        Assert::AreEqual (std::string ("DarkModern"), onDisk.activeTheme);
        Assert::IsFalse  (onDisk.HasSettingsEdits (f.prefs));
        Assert::AreEqual (f.before.printOutputDpi, onDisk.printOutputDpi, L"the other window has not had its OK");
        Assert::AreEqual (f.before.printOutputDpi * 2, f.prefs.printOutputDpi, L"the edit is live for its window");

        f.machineWindow.Discard();
    }


    TEST_METHOD (AfterOkAndEnd_LaterSavesWriteThePreferences)
    {
        Fixture  f;
        HRESULT  hr = S_OK;



        f.EditScreenshots();
        f.apply.CommitApply();
        f.apply.EndUnsavedEdits();

        f.prefs.screenshotFolder = "C:\\Later";

        hr = f.store.SaveAll (f.prefs, f.fs);
        AssertSucceeded (hr);
        Assert::AreEqual (std::string ("C:\\Later"), f.ReadFile().screenshotFolder);

        f.apply.DiscardUnsavedEdits();
        Assert::AreEqual (std::string ("C:\\Later"), f.prefs.screenshotFolder, L"nothing is open, so nothing is undone");
    }


    TEST_METHOD (DiscardWithoutOk_RestoresTheEdits)
    {
        Fixture  f;
        HRESULT  hr = S_OK;



        f.EditScreenshots();
        f.apply.DiscardUnsavedEdits();

        Assert::IsFalse (f.prefs.HasSettingsEdits (f.before));

        f.EditScreenshots();

        hr = f.store.SaveAll (f.prefs, f.fs);
        AssertSucceeded (hr);
        Assert::IsTrue (f.ReadFile().HasSettingsEdits (f.before), L"no window is open, so a save writes every field");
    }


    //  FR-017. ISettingsApplyHost has no call that resets, power cycles, or
    //  switches the machine, and the fake counts the calls that could.
    TEST_METHOD (OkAndCancel_MakeNoMachineCall)
    {
        Fixture  f;



        f.EditScreenshots();
        f.StageEveryPick();
        f.apply.ApplyThemeLive ("DarkModern");
        f.apply.CommitApply();

        f.EditScreenshots();
        f.StageEveryPick();
        f.apply.ApplyThemeLive ("Phosphor");
        f.apply.Cancel();

        Assert::IsTrue   (f.host.calls.size() > 0);
        Assert::AreEqual (size_t (0), f.host.CountMachineCalls());
    }
};
