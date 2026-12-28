#pragma once

#include "Pch.h"

class JsonValue;





////////////////////////////////////////////////////////////////////////////////
//
//  IMachineSettingsSource
//
//  Loads a machine's shipped config and its saved settings for the Settings
//  window, so the code that switches the window between machines runs against
//  a fake in tests.
//
//  A config that can't be found, read, or parsed is a failure. Saved settings
//  that can't be read are not: the merged document is then the default one.
//
////////////////////////////////////////////////////////////////////////////////

class IMachineSettingsSource
{
public:
    virtual ~IMachineSettingsSource() = default;

    virtual HRESULT  LoadMachineSettings (const std::string & machineId,
                                          JsonValue         & outDefaultJson,
                                          JsonValue         & outMergedJson) = 0;
};
