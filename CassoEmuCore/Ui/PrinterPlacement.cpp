#include "Pch.h"

#include "Ui/PrinterPlacement.h"

#include "Ui/DiskInspector/InspectorPlacement.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPlacement::Get
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPlacement::Get (HWND hwnd, PrinterWindowPrefs & inOut)
{
    DiskInspectorPrefs  shared;



    InspectorPlacement::Get (hwnd, shared);

    if (shared.w > 0 && shared.h > 0)
    {
        inOut.x           = shared.x;
        inOut.y           = shared.y;
        inOut.w           = shared.w;
        inOut.h           = shared.h;
        inOut.isMaximized = shared.isMaximized;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPlacement::Apply
//
//  Nothing changes while the prefs have no saved placement.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPlacement::Apply (HWND hwnd, const PrinterWindowPrefs & prefs)
{
    DiskInspectorPrefs  shared;



    if (prefs.IsSaved())
    {
        shared.x           = prefs.x;
        shared.y           = prefs.y;
        shared.w           = prefs.w;
        shared.h           = prefs.h;
        shared.isMaximized = prefs.isMaximized;

        InspectorPlacement::Apply (hwnd, shared, true);
    }
}
