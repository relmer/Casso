#pragma once

#include "Pch.h"

#include "Config/PrinterWindowPrefs.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPlacement
//
//  The printer window's saved placement. The position and size are read and
//  restored the way the disk inspector's are, through InspectorPlacement. A
//  saved position on a monitor since removed does not move the window from where it was
//  placed, with the saved size.
//
////////////////////////////////////////////////////////////////////////////////

class PrinterPlacement
{
public:
    static void  Get   (HWND hwnd, PrinterWindowPrefs & inOut);
    static void  Apply (HWND hwnd, const PrinterWindowPrefs & prefs);
};
