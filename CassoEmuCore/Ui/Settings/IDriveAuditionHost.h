#pragma once

#include "Pch.h"

struct SettingsUiPrefs;





////////////////////////////////////////////////////////////////////////////////
//
//  IDriveAuditionHost
//
//  The staged drive sound settings SettingsDriveAudition reads, and the queue
//  it posts the engine's commands to. MachineConfigSheet implements it.
//
////////////////////////////////////////////////////////////////////////////////

class IDriveAuditionHost
{
public:
    virtual ~IDriveAuditionHost() = default;

    virtual const SettingsUiPrefs &  GetAuditionPrefs    () const = 0;
    virtual void                     PostAuditionCommand (WORD commandId, const std::string & payload) = 0;
};
