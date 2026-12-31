#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IMachineSwitcher
//
//  Switches the emulator to a machine. For the running machine, the machine
//  is rebuilt from its saved settings, which power cycles it.
//  SettingsMachineCatalog implements it, and a test implements it with a
//  fake.
//
////////////////////////////////////////////////////////////////////////////////

class IMachineSwitcher
{
public:
    virtual ~IMachineSwitcher() = default;

    virtual void  DoMachineSelect (const std::string & machineName) = 0;
};
