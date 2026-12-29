#include "Pch.h"

#include "Config/GlobalUserPrefs.h"
#include "Controllers/ControllerTypes.h"
#include "Ui/Settings/ISettingsWindows.h"
#include "Ui/Settings/SettingsWindowOpener.h"
#include "resource.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsWindowOpenerTests
//
//  Which window each command opens, on which tab, and that a window already
//  open is brought to the front, not opened again. Run with fake windows.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SettingsWindowOpenerTests)
{
public:

    class FakeWindows : public ISettingsWindows
    {
    public:
        std::vector<std::string>          calls;
        std::set<PrefsWindow>             open;
        std::optional<ControllerUnitKey>  profileUnit;

        static std::string GetLabel (PrefsWindow window)
        {
            return window == PrefsWindow::Settings ? "settings" : "machine";
        }

        bool IsWindowOpen (PrefsWindow window) const override
        {
            return open.contains (window);
        }

        void OpenNewWindow (PrefsWindow window) override
        {
            calls.push_back ("open:" + GetLabel (window));
            open.insert (window);
        }

        void BringToFront (PrefsWindow window) override
        {
            calls.push_back ("front:" + GetLabel (window));
        }

        void SelectSettingsTab (SettingsTab tab) override
        {
            calls.push_back (tab == SettingsTab::KeyboardMachineKeys ? "tab:machineKeys" : tab == SettingsTab::Keyboard ? "tab:keyboard" : "tab:none");
        }

        void SelectMachineConfigTab (MachineConfigTab tab) override
        {
            calls.push_back (tab == MachineConfigTab::Controllers ? "tab:controllers" : tab == MachineConfigTab::CrtEffects ? "tab:crt" : "tab:none");
        }

        void StartNewProfile (const ControllerUnitKey & unit) override
        {
            calls.push_back ("newProfile");
            profileUnit = unit;
        }
    };


    static void CheckCommand (int commandId, bool isOpen, const std::vector<std::string> & expected)
    {
        FakeWindows           windows;
        SettingsWindowOpener  opener (windows);



        if (isOpen)
        {
            windows.open = { PrefsWindow::Settings, PrefsWindow::MachineConfig };
        }

        Assert::IsTrue (opener.TryOpenForCommand (commandId));
        Assert::IsTrue (windows.calls == expected, std::format (L"command {}, open {}", commandId, isOpen).c_str());
    }


    TEST_METHOD (ACommandOpensItsWindowOnItsTab)
    {
        CheckCommand (IDM_VIEW_SETTINGS,            false, { "open:settings" });
        CheckCommand (IDM_HELP_KEYMAP,              false, { "open:settings", "tab:machineKeys" });
        CheckCommand (IDM_MACHINE_CONFIGURATION,    false, { "open:machine" });
        CheckCommand (IDM_VIEW_CONTROLLER_SETTINGS, false, { "open:machine", "tab:controllers" });
        CheckCommand (IDM_VIEW_CRT_SETTINGS,        false, { "open:machine", "tab:crt" });
    }


    TEST_METHOD (ACommandForAnOpenWindowBringsItToTheFront)
    {
        CheckCommand (IDM_VIEW_SETTINGS,            true, { "front:settings" });
        CheckCommand (IDM_HELP_KEYMAP,              true, { "front:settings", "tab:machineKeys" });
        CheckCommand (IDM_MACHINE_CONFIGURATION,    true, { "front:machine" });
        CheckCommand (IDM_VIEW_CONTROLLER_SETTINGS, true, { "front:machine", "tab:controllers" });
        CheckCommand (IDM_VIEW_CRT_SETTINGS,        true, { "front:machine", "tab:crt" });
    }


    TEST_METHOD (OneOpenWindowDoesNotStandInForTheOther)
    {
        FakeWindows           windows;
        SettingsWindowOpener  opener (windows);



        windows.open = { PrefsWindow::Settings };

        Assert::IsTrue (opener.TryOpenForCommand (IDM_MACHINE_CONFIGURATION));
        Assert::IsTrue (windows.calls == std::vector<std::string> { "open:machine" });
    }


    TEST_METHOD (AnotherCommandOpensNothing)
    {
        FakeWindows           windows;
        SettingsWindowOpener  opener (windows);



        Assert::IsFalse (opener.TryOpenForCommand (IDM_MACHINE_RESET));
        Assert::IsTrue  (windows.calls.empty());
    }


    //  The Controllers tab's landing would put player one's controller on it,
    //  so no tab is selected ahead of the new profile.
    TEST_METHOD (NewControllerProfile_OpensMachineConfigurationForThatController)
    {
        ControllerUnitKey  unit;



        unit.unitId = "second-controller";

        for (bool isOpen : { false, true })
        {
            FakeWindows               windows;
            SettingsWindowOpener      opener   (windows);
            std::vector<std::string>  expected = { isOpen ? "front:machine" : "open:machine", "newProfile" };

            if (isOpen)
            {
                windows.open = { PrefsWindow::MachineConfig };
            }

            opener.StartNewControllerProfile (unit);

            Assert::IsTrue (windows.calls == expected);
            Assert::IsTrue (windows.profileUnit == unit);
        }
    }
};
