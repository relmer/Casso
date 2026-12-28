#include "Pch.h"

#include "InMemoryFileSystem.h"

#include "Config/GlobalUserPrefs.h"
#include "Config/UserConfigStore.h"
#include "HResultAssert.h"
#include "Ui/ColorUtil.h"
#include "Ui/Settings/ISettingsApplyHost.h"
#include "Ui/Settings/SettingsApplyController.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Ui/Settings/SettingsPreviewController.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsApplyControllerTests
//
//  OK and Cancel for the preference edits that take effect before OK: the CRT
//  overrides, the Color monitor's text color, the printing fields and the
//  screenshot fields. OK saves them, Cancel restores them, and a save made
//  while the window is open does not write them. Run with a fake host and an
//  in-memory file system.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SettingsApplyControllerTests)
{
public:

    class FakeHost : public ISettingsApplyHost
    {
    public:
        std::vector<std::wstring>  notifications;
        std::vector<int>           colorModes;

        HRESULT ApplyMachineState (const SettingsPanelState &, JsonValue &, bool & outIsResetQueued) override
        {
            outIsResetQueued = false;

            return S_OK;
        }

        HRESULT       ApplyThemeLive (const std::string &) override             { return S_OK; }
        HRESULT       ApplyAndPersistTheme (const std::string &) override       { return S_OK; }
        void          SetCrtMonitorEnabled (bool) override                      {}
        void          SetAutoHideDrives (bool) override                         {}
        void          SetSwitchBarShown (bool) override                         {}
        void          SetColorModeLive (int colorMode) override                 { colorModes.push_back (colorMode); }
        void          SyncPaddleSourceList() override                           {}
        void          PostNotification (const std::wstring & message) override  { notifications.push_back (message); }
        std::wstring  GetCurrentMachineName() const override                    { return L""; }
        std::wstring  GetAssetBaseDir() const override                          { return L"C:\\Casso"; }
    };


    // Fails each write while fFailWrite is set.
    class WriteFailFileSystem : public InMemoryFileSystem
    {
    public:
        bool  fFailWrite = false;

        HRESULT WriteAllText (const std::wstring & path, const std::string & content) override
        {
            if (fFailWrite)
            {
                return E_ACCESSDENIED;
            }

            return InMemoryFileSystem::WriteAllText (path, content);
        }
    };


    // A window open over loaded preferences: the store, the live preferences,
    // a copy of them from before any edit, and the controller.
    struct Fixture
    {
        WriteFailFileSystem        fs;
        UserConfigStore            store { L"C:\\Casso" };
        GlobalUserPrefs            prefs;
        GlobalUserPrefs            before;
        FakeHost                   host;
        SettingsPanelState         state;
        SettingsPreviewController  preview;
        SettingsApplyController    apply;

        Fixture()
        {
            UserConfigStore::LoadReport  report;
            HRESULT                      hr = store.LoadAll (prefs, fs, report);

            AssertSucceeded (hr);

            hr = store.SaveAll (prefs, fs);
            AssertSucceeded (hr);

            before = prefs;

            apply.Bind (&state, &store, &prefs, &fs, &host, nullptr, nullptr, nullptr);
            apply.SnapshotBaselines();
        }

        void EditEveryField()
        {
            prefs.crtOverrides["color/color"].brightness = 0.25f;
            prefs.colorMonitorTextMode                   = ColorMonitorTextMode::Amber;
            prefs.printOutputDpi                         = 288;
            prefs.screenshotFolder                       = "C:\\Shots";
        }

        GlobalUserPrefs ReadFile()
        {
            GlobalUserPrefs  onDisk;
            HRESULT          hr = store.ReadGlobalPrefs (fs, onDisk);

            AssertSucceeded (hr);

            return onDisk;
        }

        bool HasEdits (const GlobalUserPrefs & prefsToCheck) const
        {
            return prefsToCheck.HasMachineConfigEdits (before) || prefsToCheck.HasSettingsEdits (before);
        }

        void AssertHasEveryEdit (const GlobalUserPrefs & prefsToCheck, const wchar_t * what) const
        {
            Assert::IsFalse (prefsToCheck.HasMachineConfigEdits (prefs), what);
            Assert::IsFalse (prefsToCheck.HasSettingsEdits (prefs),      what);
            Assert::IsTrue  (prefsToCheck.HasMachineConfigEdits (before), what);
            Assert::IsTrue  (prefsToCheck.HasSettingsEdits (before),      what);
        }
    };


    TEST_METHOD (Ok_SavesTheEdits)
    {
        Fixture  f;



        f.EditEveryField();
        f.apply.CommitApply();

        f.AssertHasEveryEdit (f.ReadFile(), L"the file after OK");
        Assert::AreEqual (size_t (0), f.host.notifications.size());
    }


    TEST_METHOD (Ok_WithNoEdits_DoesNotWriteTheFile)
    {
        Fixture  f;



        f.fs.fFailWrite = true;
        f.apply.CommitApply();

        Assert::AreEqual (size_t (0), f.host.notifications.size(), L"no save ran, so none failed");
    }


    TEST_METHOD (Cancel_RestoresTheEdits)
    {
        Fixture  f;
        HRESULT  hr = S_OK;



        f.EditEveryField();
        Assert::IsTrue (f.HasEdits (f.prefs));

        f.apply.Cancel (f.preview);
        Assert::IsFalse (f.HasEdits (f.prefs), L"the live preferences after Cancel");

        hr = f.store.SaveAll (f.prefs, f.fs);
        AssertSucceeded (hr);
        Assert::IsFalse (f.HasEdits (f.ReadFile()), L"the file after Cancel and a save");
    }


    TEST_METHOD (SaveWhileOpen_DoesNotWriteTheEdits)
    {
        Fixture  f;
        HRESULT  hr = S_OK;



        f.EditEveryField();
        f.prefs.masterVolume = 0.5f;

        hr = f.store.SaveAll (f.prefs, f.fs);
        AssertSucceeded (hr);

        Assert::IsFalse (f.HasEdits (f.ReadFile()), L"the file after a save from elsewhere");
        Assert::AreEqual (0.5f, f.ReadFile().masterVolume, L"the save wrote the volume change");
        Assert::IsTrue (f.HasEdits (f.prefs), L"the live preferences have the edits for the preview");

        f.apply.Cancel (f.preview);

        hr = f.store.SaveAll (f.prefs, f.fs);
        AssertSucceeded (hr);
        Assert::IsFalse (f.HasEdits (f.ReadFile()));
    }


    TEST_METHOD (ControllerSettingsSavedAheadOfOk_DoNotWriteTheEdits)
    {
        Fixture  f;
        HRESULT  hr = S_OK;



        f.EditEveryField();

        hr = f.apply.CommitControllerSettings ({}, {});
        AssertSucceeded (hr);

        Assert::IsFalse (f.HasEdits (f.ReadFile()));

        f.apply.CommitApply();
        f.AssertHasEveryEdit (f.ReadFile(), L"the file after OK");
    }


    TEST_METHOD (FailedSaveAtOk_NotifiesAndCancelRestores)
    {
        Fixture  f;
        HRESULT  hr = S_OK;



        f.EditEveryField();

        f.fs.fFailWrite = true;
        f.apply.CommitApply();
        f.fs.fFailWrite = false;

        Assert::AreEqual (size_t (1), f.host.notifications.size());
        Assert::IsTrue (f.host.notifications[0].starts_with (L"Settings not saved"));

        hr = f.store.SaveAll (f.prefs, f.fs);
        AssertSucceeded (hr);
        Assert::IsFalse (f.HasEdits (f.ReadFile()), L"a later save does not write what OK could not");

        f.apply.Cancel (f.preview);
        Assert::IsFalse (f.HasEdits (f.prefs), L"Cancel restores the values from before the window opened");
    }


    TEST_METHOD (AfterOkAndEnd_LaterSavesWriteThePreferences)
    {
        Fixture  f;
        HRESULT  hr = S_OK;



        f.EditEveryField();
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
        HRESULT  hr = S_OK;



        f.EditEveryField();
        f.apply.DiscardUnsavedEdits();

        Assert::IsFalse (f.HasEdits (f.prefs));

        f.EditEveryField();

        hr = f.store.SaveAll (f.prefs, f.fs);
        AssertSucceeded (hr);
        f.AssertHasEveryEdit (f.ReadFile(), L"no window is open, so a save writes every field");
    }
};
