#include "Pch.h"

#include "FakeMachineSettingsSource.h"
#include "SettingsApplyFakes.h"

#include "Config/CrtPresets.h"
#include "Config/CrtResolver.h"
#include "Config/GlobalUserPrefs.h"
#include "Config/UserConfigStore.h"
#include "HResultAssert.h"
#include "Ui/ColorUtil.h"
#include "Ui/Settings/MachineConfigApplyController.h"
#include "Ui/Settings/PendingPrefsEdits.h"
#include "Ui/Settings/SettingsApplyController.h"
#include "Ui/Settings/SettingsMachineStages.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Ui/Settings/SettingsPreviewController.h"
#include "Ui/ThemeLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConfigApplyControllerTests
//
//  OK and Cancel for the machine tabs: what OK is going to do, the saves and
//  the machine switch or power cycle that follows them, and the preference
//  edits that take effect before OK (the CRT overrides, the Color monitor's
//  text color and the printing fields). And OK and Cancel with the Settings
//  window open too, in each order. Run with a fake host, a fake machine
//  source, and an in-memory file system.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MachineConfigApplyControllerTests)
{
public:

    static constexpr const char *  kApple2eJson = R"JSON({
        "$cassoMachineVersion": 1,
        "name": "Apple2e",
        "internalDevices": [ { "type": "keyboard" } ],
        "slots": [ { "slot": 6, "device": "disk-ii" },
                   { "slot": 4, "device": "mockingboard", "capabilityFlag": "optional" } ]
    })JSON";

    static constexpr const char *  kApple2cJson = R"JSON({
        "$cassoMachineVersion": 1,
        "name": "Apple2c",
        "internalDevices": [ { "type": "keyboard" } ],
        "ports": [ { "name": "disk",    "device": "" },
                   { "name": "serial1", "device": "" },
                   { "name": "serial2", "device": "imagewriter" } ]
    })JSON";

    static constexpr const char *  kApple2cAmberJson = R"JSON({
        "$cassoMachineVersion": 1,
        "name": "Apple2c",
        "$cassoUiPrefs": { "colorMode": "amber" },
        "internalDevices": [ { "type": "keyboard" } ],
        "ports": [ { "name": "disk",    "device": "" },
                   { "name": "serial1", "device": "" },
                   { "name": "serial2", "device": "imagewriter" } ]
    })JSON";


    // The window open on the running //e, over loaded preferences.
    // settingsWindow is the Settings window's unsaved edits alone, and
    // settings is its OK and Cancel, for a test that calls OpenSettings.
    struct Fixture
    {
        WriteFailFileSystem                  fs;
        UserConfigStore                      store { L"C:\\Casso" };
        GlobalUserPrefs                      prefs;
        GlobalUserPrefs                      before;
        FakeSettingsApplyHost                host;
        FakeMachineSettingsSource            source;
        std::unique_ptr<SettingsPanelState>  state = std::make_unique<SettingsPanelState>();
        SettingsMachineStages                stages;
        SettingsPreviewController            preview;
        PendingPrefsEdits                    settingsWindow;
        MachineConfigApplyController         apply;
        SettingsApplyController              settings;

        Fixture()
        {
            UserConfigStore::LoadReport  report;
            HRESULT                      hr = store.LoadAll (prefs, fs, report);

            AssertSucceeded (hr);

            hr = store.SaveAll (prefs, fs);
            AssertSucceeded (hr);

            before              = prefs;
            host.prefs          = &prefs;
            host.currentMachine = L"Apple2e";
            source.documents    = { { "Apple2e", kApple2eJson }, { "Apple2c", kApple2cJson } };

            stages.Bind (state.get(), &source);
            AssertSucceeded (stages.Open ("Apple2e"));

            settingsWindow.Bind (PrefsWindow::Settings, &prefs, &store);

            apply.Bind (state.get(), &store, &prefs, &fs, &host, &host, &stages);
            apply.SnapshotBaselines();

            settings.Bind (&store, &prefs, &fs, &host);
        }

        void OpenSettings()
        {
            settings.SnapshotBaselines();
        }

        // A save made by something other than either window, such as a
        // change of the volume or Casso closing.
        void SaveFromElsewhere()
        {
            HRESULT  hr = store.SaveAll (prefs, fs);

            AssertSucceeded (hr);
        }

        void EditPreferences()
        {
            prefs.crtOverrides["color/color"].brightness = 0.25f;
            prefs.colorMonitorTextMode                   = ColorMonitorTextMode::Amber;
            prefs.printOutputDpi                         = before.printOutputDpi * 2;
        }

        // Takes the Mockingboard out of the picked machine, which needs a
        // power cycle.
        void ChangeACard()
        {
            for (size_t i = 0; i < state->GetHardware().size(); ++i)
            {
                if (state->GetHardware()[i].type == "mockingboard")
                {
                    AssertSucceeded (state->SetHardwareEnabled (i, false));
                }
            }

            Assert::IsTrue (state->RequiresReset(), L"the card change takes a power cycle");
        }

        GlobalUserPrefs ReadFile()
        {
            GlobalUserPrefs  onDisk;
            HRESULT          hr = store.ReadGlobalPrefs (fs, onDisk);

            AssertSucceeded (hr);

            return onDisk;
        }

        // A machine's settings as the file has them now.
        std::unique_ptr<SettingsPanelState> ReadSavedMachine (const std::string & machineId)
        {
            std::unique_ptr<SettingsPanelState>  saved       = std::make_unique<SettingsPanelState>();
            JsonValue                            defaultJson;
            JsonValue                            mergedJson;
            HRESULT                              hr          = source.LoadMachineSettings (machineId, defaultJson, mergedJson);

            AssertSucceeded (hr);

            hr = store.Load (machineId, defaultJson, fs, mergedJson);

            if (FAILED (hr))
            {
                mergedJson = defaultJson;
            }

            AssertSucceeded (saved->LoadFromMachine (machineId, defaultJson, mergedJson));

            return saved;
        }

        bool IsSpeedSaved (const std::string & machineId)
        {
            return ReadSavedMachine (machineId)->GetPrefs().speedMode == SettingsSpeedMode::Maximum;
        }

        bool IsCardChangeSaved()
        {
            std::unique_ptr<SettingsPanelState>  saved = ReadSavedMachine ("Apple2e");

            for (const HardwareEntry & entry : saved->GetHardware())
            {
                if (entry.type == "mockingboard")
                {
                    return !entry.enabled;
                }
            }

            return false;
        }
    };


    TEST_METHOD (OkSaysWhatHappens)
    {
        Assert::AreEqual (std::wstring (L"OK"),                  MachineConfigApplyController::GetOkLabel (false, false));
        Assert::AreEqual (std::wstring (L"OK (power cycle)"),    MachineConfigApplyController::GetOkLabel (false, true));
        Assert::AreEqual (std::wstring (L"OK (switch machine)"), MachineConfigApplyController::GetOkLabel (true,  false));
        Assert::AreEqual (std::wstring (L"OK (switch machine)"), MachineConfigApplyController::GetOkLabel (true,  true));
    }


    TEST_METHOD (TheTitleHasThePickedMachineAndWhetherItIsRunning)
    {
        Assert::AreEqual (std::wstring (L"Machine configuration for Apple //c (running)"),                 MachineConfigApplyController::GetSheetTitle (L"Apple //c", true));
        Assert::AreEqual (std::wstring (L"Machine configuration for Apple //e Enhanced (pending switch)"), MachineConfigApplyController::GetSheetTitle (L"Apple //e Enhanced", false));
        Assert::AreEqual (std::wstring (L"Machine configuration"),                                         MachineConfigApplyController::GetSheetTitle (L"", true));
    }


    TEST_METHOD (ThePendingNoticeSaysWhatHappens)
    {
        Assert::AreEqual (std::wstring(),                                                  MachineConfigApplyController::GetPendingNotice (false, false, L"Apple //c"));
        Assert::AreEqual (std::wstring (L"Pending. Press OK to power cycle the machine."), MachineConfigApplyController::GetPendingNotice (false, true,  L"Apple //c"));
        Assert::AreEqual (std::wstring (L"Pending. Press OK to switch to the Apple //c."), MachineConfigApplyController::GetPendingNotice (true,  true,  L"Apple //c"));
        Assert::AreEqual (std::wstring (L"Pending. Press OK to switch machines."),         MachineConfigApplyController::GetPendingNotice (true,  false, std::wstring()));
    }


    TEST_METHOD (WithNoChange_OkDoesNothingToTheMachine)
    {
        Fixture  f;



        Assert::IsFalse (f.apply.WillMachineChange());
        Assert::IsFalse (f.apply.IsResetRequired());
        Assert::IsFalse (f.apply.WillPowerCycle());

        f.apply.CommitApply();

        Assert::AreEqual (size_t (0), f.host.CountCalls ("select:"));
        Assert::AreEqual (size_t (0), f.host.CountCalls ("deleteAutoState"));
        Assert::AreEqual (size_t (0), f.host.notifications.size());
    }


    TEST_METHOD (WithACardChange_OkWillPowerCycle)
    {
        Fixture  f;



        f.ChangeACard();

        Assert::IsFalse (f.apply.WillMachineChange());
        Assert::IsTrue  (f.apply.IsResetRequired());
        Assert::IsTrue  (f.apply.WillPowerCycle());
    }


    TEST_METHOD (WithAnotherMachinePicked_OkWillSwitch)
    {
        Fixture  f;



        AssertSucceeded (f.stages.Pick ("Apple2c"));

        Assert::IsTrue  (f.apply.WillMachineChange());
        Assert::IsFalse (f.apply.WillPowerCycle(), L"a switch is not a power cycle");
    }


    // A switch from the status bar with the window open on the //e. The title
    // and the OK button change, since OK now switches back to the //e.
    TEST_METHOD (SwitchMadeOutsideTheWindow_TheTitleAndOkFollow)
    {
        Fixture  f;



        f.state->SetSpeedMode (SettingsSpeedMode::Maximum);
        f.ChangeACard();

        f.apply.FollowRunningMachine ("Apple2c");

        Assert::AreEqual (std::string ("Apple2c"), f.stages.GetRunningMachine());
        Assert::AreEqual (std::string ("Apple2e"), f.stages.GetPickedMachine());
        Assert::IsTrue   (f.apply.WillMachineChange());
        Assert::IsFalse  (f.apply.WillPowerCycle(), L"the card is in a machine that isn't running");
        Assert::AreEqual (std::wstring (L"Machine configuration for Apple //e (pending switch)"), MachineConfigApplyController::GetSheetTitle (L"Apple //e", f.stages.IsRunningPicked()));
        Assert::IsTrue   (f.state->GetPrefs().speedMode == SettingsSpeedMode::Maximum, L"the //e's edits remain");
        Assert::IsTrue   (f.stages.GetEditedMachines().contains ("Apple2e"));
        Assert::IsFalse  (f.stages.GetEditedMachines().contains ("Apple2c"));
    }


    TEST_METHOD (SwitchMadeOutsideTheWindow_CancelRestoresTheNewMachinesMonitorType)
    {
        Fixture  f;



        f.source.documents["Apple2c"] = kApple2cAmberJson;
        f.apply.FollowRunningMachine ("Apple2c");
        f.host.calls.clear();

        f.apply.Cancel (f.preview);

        Assert::AreEqual ((size_t) 1, f.host.CountCalls (std::format ("colorMode:{}", (int) SettingsColorMode::Amber)), L"the new machine's saved monitor type is back");
    }


    TEST_METHOD (Ok_WithALiveEdit_SavesAndDoesNotPowerCycle)
    {
        Fixture  f;



        f.state->SetSpeedMode (SettingsSpeedMode::Maximum);
        f.apply.CommitApply();

        Assert::IsTrue   (f.IsSpeedSaved ("Apple2e"));
        Assert::AreEqual (size_t (1), f.host.CountCalls ("applyMachineState"));
        Assert::AreEqual (size_t (0), f.host.CountCalls ("select:"));
        Assert::AreEqual (size_t (0), f.host.CountCalls ("deleteAutoState"));
    }


    TEST_METHOD (Ok_WithACardChange_SavesThenPowerCycles)
    {
        Fixture  f;
        bool     wasCardSaved   = false;
        bool     werePrefsSaved = false;



        f.ChangeACard();
        f.EditPreferences();

        f.host.onMachineSelect = [&] (const std::string &)
        {
            wasCardSaved   = f.IsCardChangeSaved();
            werePrefsSaved = !f.ReadFile().HasMachineConfigEdits (f.prefs);
        };

        f.apply.CommitApply();

        Assert::IsTrue   (f.host.calls.size() >= 2);
        Assert::AreEqual (std::string ("select:Apple2e"),  f.host.calls[f.host.calls.size() - 1], L"the running machine is rebuilt");
        Assert::AreEqual (std::string ("deleteAutoState"), f.host.calls[f.host.calls.size() - 2]);
        Assert::AreEqual (size_t (1), f.host.CountCalls ("select:"));
        Assert::IsTrue   (wasCardSaved,   L"the card change was saved before the power cycle");
        Assert::IsTrue   (werePrefsSaved, L"the preferences were saved before the power cycle");
        Assert::AreEqual (size_t (0), f.host.notifications.size());
    }


    TEST_METHOD (Ok_WithAnotherMachinePicked_SavesEveryEditedMachineThenSwitches)
    {
        Fixture  f;
        bool     wasRunningSaved = false;
        bool     wasPickedSaved  = false;



        f.state->SetSpeedMode (SettingsSpeedMode::Maximum);
        AssertSucceeded (f.stages.Pick ("Apple2c"));
        f.state->SetSpeedMode (SettingsSpeedMode::Maximum);

        Assert::IsFalse (f.IsSpeedSaved ("Apple2e"));
        Assert::IsFalse (f.IsSpeedSaved ("Apple2c"));

        f.host.onMachineSelect = [&] (const std::string &)
        {
            wasRunningSaved = f.IsSpeedSaved ("Apple2e");
            wasPickedSaved  = f.IsSpeedSaved ("Apple2c");
        };

        f.apply.CommitApply();

        Assert::AreEqual (std::string ("select:Apple2c"), f.host.calls.back());
        Assert::AreEqual (size_t (1), f.host.CountCalls ("select:"));
        Assert::IsTrue   (wasRunningSaved, L"the running machine's edit was saved before the switch");
        Assert::IsTrue   (wasPickedSaved,  L"the picked machine's edit was saved before the switch");
        Assert::AreEqual (size_t (0), f.host.CountCalls ("deleteAutoState"), L"a switch saves the automatic state");
        Assert::AreEqual (size_t (0), f.host.CountCalls ("applyMachineState"), L"a machine that is not running is only saved");
    }


    TEST_METHOD (FailedSaveAtOk_NotifiesAndDoesNotPowerCycle)
    {
        Fixture  f;



        f.ChangeACard();

        f.fs.fFailWrite = true;
        f.apply.CommitApply();

        Assert::AreEqual (size_t (1), f.host.notifications.size());
        Assert::IsTrue   (f.host.notifications[0].starts_with (L"Settings not saved"));
        Assert::AreEqual (size_t (0), f.host.CountCalls ("select:"));
        Assert::AreEqual (size_t (0), f.host.CountCalls ("deleteAutoState"));
    }


    TEST_METHOD (FailedSaveAtOk_NotifiesAndDoesNotSwitch)
    {
        Fixture  f;



        AssertSucceeded (f.stages.Pick ("Apple2c"));

        f.fs.fFailWrite = true;
        f.apply.CommitApply();

        Assert::AreEqual (size_t (1), f.host.notifications.size());
        Assert::AreEqual (size_t (0), f.host.CountCalls ("select:"));
        Assert::AreEqual (size_t (1), f.host.CountCalls ("colorMode:"), L"the preview goes back to the running machine");
    }


    TEST_METHOD (Ok_SavesThePreferenceEdits)
    {
        Fixture  f;



        f.EditPreferences();
        f.apply.CommitApply();

        Assert::IsFalse  (f.ReadFile().HasMachineConfigEdits (f.prefs), L"the file after OK");
        Assert::IsTrue   (f.ReadFile().HasMachineConfigEdits (f.before));
        Assert::AreEqual (size_t (0), f.host.notifications.size());
    }


    TEST_METHOD (Ok_DoesNotWriteTheOtherWindowsUnsavedEdits)
    {
        Fixture  f;



        f.settingsWindow.Begin();
        f.prefs.screenshotFolder = "C:\\Shots";

        f.EditPreferences();
        f.apply.CommitApply();

        Assert::IsFalse  (f.ReadFile().HasMachineConfigEdits (f.prefs));
        Assert::AreEqual (f.before.screenshotFolder, f.ReadFile().screenshotFolder, L"the other window has not had its OK");

        f.settingsWindow.Discard();
    }


    TEST_METHOD (Cancel_RestoresThePreferencesAndTheMonitorType)
    {
        Fixture  f;
        HRESULT  hr       = S_OK;
        int      baseline = (int) f.state->GetPrefs().colorMode;



        f.EditPreferences();
        f.state->SetColorMode (SettingsColorMode::Amber);
        Assert::IsTrue (f.prefs.HasMachineConfigEdits (f.before));
        Assert::IsTrue (baseline != (int) SettingsColorMode::Amber);

        f.apply.Cancel (f.preview);

        Assert::IsFalse  (f.prefs.HasMachineConfigEdits (f.before), L"the live preferences after Cancel");
        Assert::AreEqual (std::format ("colorMode:{}", baseline), f.host.calls.back());
        Assert::IsFalse  (f.state->IsDirty(), L"the staged machine settings are dropped");
        Assert::AreEqual (size_t (0), f.host.CountCalls ("select:"));

        hr = f.store.SaveAll (f.prefs, f.fs);
        AssertSucceeded (hr);
        Assert::IsFalse (f.ReadFile().HasMachineConfigEdits (f.before), L"the file after Cancel and a save");
    }


    TEST_METHOD (SaveWhileOpen_DoesNotWriteTheEdits)
    {
        Fixture  f;
        HRESULT  hr = S_OK;



        f.EditPreferences();
        f.prefs.masterVolume = 0.5f;

        hr = f.store.SaveAll (f.prefs, f.fs);
        AssertSucceeded (hr);

        Assert::IsFalse  (f.ReadFile().HasMachineConfigEdits (f.before), L"the file after a save from elsewhere");
        Assert::AreEqual (0.5f, f.ReadFile().masterVolume, L"the save wrote the volume change");
        Assert::IsTrue   (f.prefs.HasMachineConfigEdits (f.before), L"the live preferences have the edits for the preview");
    }


    TEST_METHOD (ControllerSettingsSavedAheadOfOk_DoNotWriteTheEdits)
    {
        Fixture  f;
        HRESULT  hr = S_OK;



        f.EditPreferences();

        hr = f.apply.CommitControllerSettings ({}, {});
        AssertSucceeded (hr);

        Assert::IsFalse (f.ReadFile().HasMachineConfigEdits (f.before));

        f.apply.CommitApply();
        Assert::IsFalse (f.ReadFile().HasMachineConfigEdits (f.prefs), L"the file after OK");
    }


    TEST_METHOD (FailedSaveAtOk_CancelRestoresThePreferences)
    {
        Fixture  f;
        HRESULT  hr = S_OK;



        f.EditPreferences();

        f.fs.fFailWrite = true;
        f.apply.CommitApply();
        f.fs.fFailWrite = false;

        hr = f.store.SaveAll (f.prefs, f.fs);
        AssertSucceeded (hr);
        Assert::IsFalse (f.ReadFile().HasMachineConfigEdits (f.before), L"a later save does not write what OK could not");

        f.apply.Cancel (f.preview);
        Assert::IsFalse (f.prefs.HasMachineConfigEdits (f.before), L"Cancel restores the values from before the window opened");
    }


    TEST_METHOD (AfterOkAndEnd_LaterSavesWriteThePreferences)
    {
        Fixture  f;
        HRESULT  hr = S_OK;



        f.EditPreferences();
        f.apply.CommitApply();
        f.apply.EndUnsavedEdits();

        f.prefs.printOutputDpi = 576;

        hr = f.store.SaveAll (f.prefs, f.fs);
        AssertSucceeded (hr);
        Assert::AreEqual (576, f.ReadFile().printOutputDpi);

        f.apply.DiscardUnsavedEdits();
        Assert::AreEqual (576, f.prefs.printOutputDpi, L"nothing is open, so nothing is undone");
    }


    TEST_METHOD (DiscardWithoutOk_RestoresTheEdits)
    {
        Fixture  f;



        f.EditPreferences();
        f.apply.DiscardUnsavedEdits();

        Assert::IsFalse (f.prefs.HasMachineConfigEdits (f.before));
    }


    //  The tests from here have both windows open. Each is a row of the
    //  table in specs/065-settings-split/quickstart.md, section 2.

    TEST_METHOD (BothOpen_OkInSettingsThenCancelHere_SavesTheThemeOnly)
    {
        Fixture  f;



        f.OpenSettings();
        f.prefs.crtOverrides["color/color"].brightness = 0.25f;
        f.settings.StagePendingTheme ("DarkModern");

        f.settings.CommitApply();
        f.settings.EndUnsavedEdits();

        Assert::AreEqual (std::string ("DarkModern"), f.ReadFile().activeTheme);
        Assert::IsTrue   (f.ReadFile().crtOverrides == f.before.crtOverrides, L"Settings' OK does not write the brightness");

        f.apply.Cancel (f.preview);
        f.SaveFromElsewhere();

        Assert::AreEqual (std::string ("DarkModern"), f.ReadFile().activeTheme);
        Assert::AreEqual (std::string ("DarkModern"), f.prefs.activeTheme, L"Cancel here does not undo the theme");
        Assert::IsTrue   (f.ReadFile().crtOverrides == f.before.crtOverrides);
        Assert::IsTrue   (f.prefs.crtOverrides == f.before.crtOverrides);
    }


    TEST_METHOD (BothOpen_CancelInSettingsThenOkHere_SavesTheBrightnessOnly)
    {
        Fixture  f;



        f.OpenSettings();
        f.prefs.crtOverrides["color/color"].brightness = 0.25f;
        f.settings.ApplyThemeLive ("DarkModern");

        f.settings.Cancel();

        Assert::AreEqual (std::string ("themeLive:") + f.before.activeTheme, f.host.calls.back(), L"the theme from before Apply now is back");
        Assert::IsTrue   (f.prefs.crtOverrides["color/color"].brightness == 0.25f, L"Cancel in Settings does not undo the brightness");

        f.apply.CommitApply();
        f.apply.EndUnsavedEdits();
        f.SaveFromElsewhere();

        Assert::AreEqual (f.before.activeTheme, f.ReadFile().activeTheme);
        Assert::IsTrue   (f.ReadFile().crtOverrides["color/color"].brightness == 0.25f);
        Assert::AreEqual (size_t (0), f.host.CountCalls ("theme:"), L"no theme was saved");
    }


    TEST_METHOD (BothOpen_OkInSettingsThenClosingCasso_SavesTheFolderOnly)
    {
        Fixture  f;



        f.OpenSettings();
        f.prefs.printOutputDpi   = f.before.printOutputDpi * 2;
        f.prefs.screenshotFolder = "C:\\Shots";

        f.settings.CommitApply();
        f.settings.EndUnsavedEdits();

        // Machine configuration is destroyed without OK or Cancel, and the
        // closing save follows.
        f.apply.DiscardUnsavedEdits();
        f.SaveFromElsewhere();

        Assert::AreEqual (std::string ("C:\\Shots"),   f.ReadFile().screenshotFolder);
        Assert::AreEqual (f.before.printOutputDpi, f.ReadFile().printOutputDpi);
    }


    TEST_METHOD (BothOpen_OkHereThenCancelInSettings_SavesTheCardOnly)
    {
        Fixture  f;



        f.OpenSettings();
        f.ChangeACard();
        f.prefs.screenshotFolder = "C:\\Shots";

        f.apply.CommitApply();
        f.apply.EndUnsavedEdits();

        Assert::IsTrue   (f.IsCardChangeSaved());
        Assert::AreEqual (f.before.screenshotFolder, f.ReadFile().screenshotFolder, L"OK here does not write the folder");

        f.settings.Cancel();
        f.SaveFromElsewhere();

        Assert::IsTrue   (f.IsCardChangeSaved());
        Assert::AreEqual (f.before.screenshotFolder, f.ReadFile().screenshotFolder);
        Assert::AreEqual (f.before.screenshotFolder, f.prefs.screenshotFolder);
    }


    //  The General page saves each of its settings as it is changed, so
    //  neither Cancel undoes one.
    TEST_METHOD (BothOpen_CancelInBoth_KeepsWhatTheGeneralPageSaved)
    {
        Fixture  f;



        f.OpenSettings();
        f.prefs.colorMonitorTextMode = ColorMonitorTextMode::Amber;
        f.prefs.autoSaveMachineState = !f.before.autoSaveMachineState;
        f.SaveFromElsewhere();

        Assert::IsTrue (f.ReadFile().colorMonitorTextMode == f.before.colorMonitorTextMode, L"the General page's save does not write the text color");

        f.settings.Cancel();
        f.apply.Cancel (f.preview);
        f.SaveFromElsewhere();

        Assert::AreEqual (!f.before.autoSaveMachineState, f.ReadFile().autoSaveMachineState);
        Assert::AreEqual (!f.before.autoSaveMachineState, f.prefs.autoSaveMachineState);
        Assert::IsTrue   (f.ReadFile().colorMonitorTextMode == f.before.colorMonitorTextMode);
        Assert::IsTrue   (f.prefs.colorMonitorTextMode == f.before.colorMonitorTextMode);
    }


    TEST_METHOD (BothOpen_AMachineSwitchAtOk_DoesNotChangeWhatSettingsCancelRestores)
    {
        Fixture  f;



        f.OpenSettings();
        f.prefs.screenshotFolder = "C:\\Shots";
        f.settings.StagePendingTheme ("DarkModern");
        f.EditPreferences();
        AssertSucceeded (f.stages.Pick ("Apple2c"));

        f.apply.CommitApply();
        f.apply.EndUnsavedEdits();

        Assert::AreEqual (size_t (1), f.host.CountCalls ("select:Apple2c"));
        Assert::IsFalse  (f.ReadFile().HasMachineConfigEdits (f.prefs), L"OK wrote the preferences file");
        Assert::AreEqual (f.before.screenshotFolder, f.ReadFile().screenshotFolder, L"the switch's saves do not write the folder");
        Assert::AreEqual (size_t (0), f.host.CountCalls ("theme:"), L"the staged theme waits for Settings' OK");

        f.settings.Cancel();

        Assert::AreEqual (f.before.screenshotFolder, f.prefs.screenshotFolder);
        Assert::AreEqual (f.before.activeTheme,      f.prefs.activeTheme);
    }


    //  A theme has CRT defaults, which are not in crtOverrides. The CRT
    //  effects page resolves each value from the active theme and the user's
    //  overrides, so the test calls the resolver in place of the page.
    TEST_METHOD (BothOpen_AThemeChangeDuringACrtEdit_ChangesOnlyTheValuesNotEdited)
    {
        Fixture           f;
        std::string       key      = CrtResolver::MakeKey ("color", 0);
        CrtValues         preset   = CrtPresets::GetPreset (0);
        ThemeCrtDefaults  newTheme;
        CrtResolved       resolved;



        newTheme.hasBrightness = true;
        newTheme.brightness    = preset.brightness + 0.20f;
        newTheme.hasContrast   = true;
        newTheme.contrast      = preset.contrast + 0.10f;

        f.OpenSettings();
        f.prefs.crtOverrides[key].brightness = 0.25f;

        f.settings.ApplyThemeLive ("DarkModern");
        resolved = CrtResolver::Resolve (preset, &newTheme, f.prefs.crtOverrides[key]);

        Assert::AreEqual (0.25f,             resolved.values.brightness, L"the edited value is the same");
        Assert::AreEqual (newTheme.contrast, resolved.values.contrast,   L"the others have the new theme's defaults");

        f.apply.Cancel (f.preview);
        resolved = CrtResolver::Resolve (preset, &newTheme, f.prefs.crtOverrides[key]);

        Assert::AreEqual (newTheme.brightness, resolved.values.brightness, L"Cancel drops the edit, not the theme");
        Assert::AreEqual (newTheme.contrast,   resolved.values.contrast);
        Assert::AreEqual (size_t (1), f.host.CountCalls ("themeLive:"), L"Cancel here does not put the old theme back");
    }
};
