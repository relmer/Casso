#pragma once

#include "Pch.h"

#include "Devices/Disk/MountDiagnosis.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FloppyMedium
//
//  Which kind of floppy drive a mount is for. A 5.25-inch drive is a Disk II,
//  by its slot in the disk store. A 3.5-inch drive is addressed the way MachineHost::FindFloppy35
//  addresses it.
//
////////////////////////////////////////////////////////////////////////////////

enum class FloppyMedium
{
    FiveQuarterInch,
    ThreePointFiveInch,
};





////////////////////////////////////////////////////////////////////////////////
//
//  FloppyMountReport
//
//  The outcome of one floppy mount, posted from the CPU thread to the UI
//  thread.
//
////////////////////////////////////////////////////////////////////////////////

struct FloppyMountReport
{
    FloppyMedium    medium    = FloppyMedium::FiveQuarterInch;
    int             slot      = 6;
    int             drive     = 0;
    std::string     path;                    // As the insert was requested; matched to the request's sender.
    std::string     fullPath;                // The mounted file, in full and normalized. Empty when the mount failed.
    HRESULT         result    = S_OK;
    MountDiagnosis  diagnosis;
    std::wstring    error;

    //  A debugger client inserted it, so a failure is an infobar and no dialog.
    bool            isUnattended = false;
};
