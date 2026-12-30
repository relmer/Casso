#pragma once

#include "Pch.h"


class JsonValue;
class SettingsPanelState;





////////////////////////////////////////////////////////////////////////////////
//
//  IMachineConfigApplyHost
//
//  What the OK and Cancel logic for the machine tabs needs from the running
//  emulator. SettingsApplyHost implements it over EmulatorShell, and a test
//  implements it with a fake.
//
////////////////////////////////////////////////////////////////////////////////

class IMachineConfigApplyHost
{
public:
    virtual ~IMachineConfigApplyHost() = default;

    // Applies the running machine's edits to the emulator. outCurrentJson is
    // the machine's settings to save, and outIsResetQueued is set for an edit
    // that takes a power cycle.
    virtual HRESULT       ApplyMachineState     (const SettingsPanelState & state,
                                                 JsonValue                & outCurrentJson,
                                                 bool                     & outIsResetQueued) = 0;

    virtual void          SetColorModeLive      (int colorMode) = 0;
    virtual void          SyncPaddleSourceList  () = 0;

    // Deletes the running machine's automatic state, ahead of a power cycle.
    virtual void          DeleteAutoState       () = 0;

    virtual void          PostNotification      (const std::wstring & message) = 0;
    virtual std::wstring  GetCurrentMachineName () const = 0;
    virtual std::wstring  GetAssetBaseDir       () const = 0;
};
