#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Floppy35Status
//
//  A copy of one 3.5-inch drive's disk for display, with the drive's address
//  as MachineStorage::FindFloppy35 takes it. It has no reference into the
//  drive, so a copy remains valid after its disk is ejected. With no disk,
//  the path is empty and there are no sides.
//
////////////////////////////////////////////////////////////////////////////////

struct Floppy35Status
{
    int          slot             = 0;
    int          drive            = 0;
    bool         hasDisk          = false;
    std::string  path;
    int          sides            = 0;
    bool         isWriteProtected = false;
    bool         isRealSpeed      = false;

    bool  operator== (const Floppy35Status &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Floppy35Activity
//
//  One 3.5-inch drive's motor and head at one instant. track is -1 where
//  there is no drive.
//
////////////////////////////////////////////////////////////////////////////////

struct Floppy35Activity
{
    bool  isMotorOn = false;
    int   track     = -1;

    bool  operator== (const Floppy35Activity &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Floppy35Sample
//
//  Every 3.5-inch drive of a machine at one instant, by slot and then drive.
//  The two lists have the same order.
//
////////////////////////////////////////////////////////////////////////////////

struct Floppy35Sample
{
    std::vector<Floppy35Status>    drives;
    std::vector<Floppy35Activity>  activity;
};
