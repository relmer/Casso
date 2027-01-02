#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveMechanics
//
//  A hard drive's geometry, as the controller formats it, and the timing of
//  its head and platters.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveMechanics
{
    uint32_t  cylinders       = 0;
    uint32_t  heads           = 0;
    uint32_t  sectorsPerTrack = 0;
    uint32_t  interleave      = 1;
    uint32_t  rpm             = 3600;
    double    trackToTrackMs  = 0;
    double    averageSeekMs   = 0;
    double    settleMs        = 0;
    double    overheadMs      = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTiming
//
//  The time a command takes on a hard drive, in CPU cycles: the controller's
//  overhead, a seek when the head moves to another cylinder, and the wait for
//  each sector to come under the head as the platters turn with the CPU's
//  clock. A seek grows with the square root of the distance, from the
//  track-to-track time for one cylinder to the average seek time at a third
//  of the drive, where drive makers measure the average. The head starts at
//  cylinder 0.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTiming
{
public:
    void      SetMechanics     (const DriveMechanics & mechanics, uint32_t clockHz);

    //  The cycles from `now` until the last of `count` sectors from `sector`
    //  has passed under the head; the head is left on its cylinder.
    uint64_t  GetAccessCycles  (uint64_t now, uint32_t sector, uint32_t count);

    //  The cycles of a seek to the cylinder of `sector`, with no transfer.
    uint64_t  GetSeekCycles    (uint32_t sector);

    uint32_t  GetCylinder      () const { return m_cylinder; }
    void      SetCylinder      (uint32_t cylinder) { m_cylinder = cylinder; }

private:
    uint64_t  ToCycles         (double ms) const;
    uint64_t  GetMoveCycles    (uint32_t cylinder) const;
    uint32_t  GetSlot          (uint32_t sectorInTrack) const;

    DriveMechanics  m_mechanics;
    uint32_t        m_clockHz          = 0;
    uint64_t        m_revolutionCycles = 0;
    uint32_t        m_cylinder         = 0;
};
