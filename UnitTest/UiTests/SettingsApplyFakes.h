#pragma once

#include "Pch.h"

#include "InMemoryFileSystem.h"
#include "SettingsRecordingSink.h"

#include "Config/GlobalUserPrefs.h"
#include "Shell/Input/ShortcutSet.h"
#include "Ui/Settings/IMachineConfigApplyHost.h"
#include "Ui/Settings/IMachineSwitcher.h"
#include "Ui/Settings/ISettingsApplyHost.h"
#include "Ui/Settings/SettingsPanelState.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WriteFailFileSystem
//
//  An in-memory file system where each write fails while fFailWrite is set.
//
////////////////////////////////////////////////////////////////////////////////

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





////////////////////////////////////////////////////////////////////////////////
//
//  FakeSettingsApplyHost
//
//  The running emulator for the OK and Cancel tests of both windows, and the
//  machine switcher. Each call is added to `calls` as text, in the order
//  made. The theme and check box calls set the preference as the shell
//  does, and save nothing.
//
////////////////////////////////////////////////////////////////////////////////

class FakeSettingsApplyHost : public ISettingsApplyHost, public IMachineConfigApplyHost, public IMachineSwitcher
{
public:
    std::vector<std::string>                   calls;
    std::vector<std::wstring>                  notifications;
    std::vector<ShortcutSet>                   shortcutSets;
    std::vector<MachineKeys>                   machineKeySets;
    std::wstring                               currentMachine;
    GlobalUserPrefs                          * prefs = nullptr;
    SettingsRecordingSink                      sink;

    // Called from DoMachineSelect, for a test to read what was saved by then.
    std::function<void (const std::string &)>  onMachineSelect;


    // ISettingsApplyHost

    HRESULT ApplyThemeLive (const std::string & name) override
    {
        calls.push_back ("themeLive:" + name);

        return S_OK;
    }

    HRESULT ApplyAndPersistTheme (const std::string & name) override
    {
        calls.push_back ("theme:" + name);

        if (prefs != nullptr)
        {
            prefs->activeTheme = name;
        }

        return S_OK;
    }

    void SetCrtMonitorEnabled (bool enabled) override
    {
        calls.push_back (enabled ? "crtMonitor:on" : "crtMonitor:off");

        if (prefs != nullptr)
        {
            prefs->crtMonitor = enabled;
        }
    }

    void SetAutoHideDrives (bool enabled) override
    {
        calls.push_back (enabled ? "autoHideDrives:on" : "autoHideDrives:off");

        if (prefs != nullptr)
        {
            prefs->autoHideDrives = enabled;
        }
    }

    void SetSwitchBarShown (bool shown) override
    {
        calls.push_back (shown ? "switchBar:on" : "switchBar:off");

        if (prefs != nullptr)
        {
            prefs->showSwitchBar = shown;
        }
    }

    void SetShortcuts (const ShortcutSet & shortcuts) override
    {
        shortcutSets.push_back (shortcuts);
    }

    void SetMachineKeys (const MachineKeys & keys) override
    {
        machineKeySets.push_back (keys);
    }


    // IMachineConfigApplyHost

    HRESULT ApplyMachineState (const SettingsPanelState & state, JsonValue & outCurrentJson, bool & outIsResetQueued) override
    {
        HRESULT  hr          = S_OK;
        int      resetsSoFar = sink.queuedResetCount;



        calls.push_back ("applyMachineState");

        hr               = state.Apply (sink, outCurrentJson);
        outIsResetQueued = sink.queuedResetCount > resetsSoFar;

        return hr;
    }

    void SetColorModeLive (int colorMode) override
    {
        calls.push_back (std::format ("colorMode:{}", colorMode));
    }

    void SyncPaddleSourceList() override
    {
        calls.push_back ("syncPaddleSourceList");
    }

    void DeleteAutoState() override
    {
        calls.push_back ("deleteAutoState");
    }


    // Both hosts

    void PostNotification (const std::wstring & message) override
    {
        notifications.push_back (message);
    }

    std::wstring GetAssetBaseDir() const override
    {
        return L"C:\\Casso";
    }

    std::wstring GetCurrentMachineName() const override
    {
        return currentMachine;
    }


    // IMachineSwitcher

    void DoMachineSelect (const std::string & machineName) override
    {
        calls.push_back ("select:" + machineName);

        if (onMachineSelect)
        {
            onMachineSelect (machineName);
        }
    }


    // How many calls begin with `prefix`.
    size_t CountCalls (const std::string & prefix) const
    {
        size_t  count = 0;



        for (const std::string & call : calls)
        {
            if (call.starts_with (prefix))
            {
                ++count;
            }
        }

        return count;
    }

    // The calls only the machine tabs' logic may make.
    size_t CountMachineCalls() const
    {
        return CountCalls ("select:") + CountCalls ("deleteAutoState") + CountCalls ("applyMachineState") +
               CountCalls ("colorMode:") + CountCalls ("syncPaddleSourceList");
    }
};
