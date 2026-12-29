#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsSaveNotice
//
//  The notification posted when a save at OK failed, in either window.
//
////////////////////////////////////////////////////////////////////////////////

class SettingsSaveNotice
{
public:
    static constexpr const wchar_t *  kpszNotSaved =
        L"Settings not saved\n\n"
        L"Casso could not read your settings file, so these changes were "
        L"applied to this session but not written to disk. Repair or move "
        L"the file, then restart Casso.";
};
