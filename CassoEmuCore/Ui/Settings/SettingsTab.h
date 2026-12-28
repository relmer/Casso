#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsTab
//
//  The tab a command opens the Settings window on. None is for a command that
//  is for the window, not a tab. KeyboardMachineKeys is the Keyboard tab with
//  its machine keys at the top.
//
////////////////////////////////////////////////////////////////////////////////

enum class SettingsTab
{
    None,
    Keyboard,
    KeyboardMachineKeys,
};
