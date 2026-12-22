#pragma once

#include "Pch.h"

#include "Core/JsonValue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterWindowPrefs
//
//  The printer window's saved placement: its restored position and size, in
//  the workspace coordinates SetWindowPlacement takes back, and whether it
//  was maximized. A width of zero indicates the placement was never saved.
//
////////////////////////////////////////////////////////////////////////////////

struct PrinterWindowPrefs
{
    int   x           = 0;
    int   y           = 0;
    int   w           = 0;
    int   h           = 0;
    bool  isMaximized = false;

    bool       IsSaved  () const { return w > 0 && h > 0; }
    JsonValue  ToJson   () const;
    void       FromJson (const JsonValue & obj);
};
