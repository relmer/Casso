#pragma once

#include "Pch.h"

#include "BayStatus.h"
#include "DiskImageStore.h"
#include "Devices/Floppy35/Floppy35Status.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveActivity
//
//  One Disk II drive's motor, head and nibble counters at one instant.
//  headQuarterTrack is -1 when there is no controller.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveActivity
{
    bool      isMotorOn        = false;
    int       headQuarterTrack = -1;
    uint64_t  readNibbles      = 0;
    uint64_t  writeNibbles     = 0;

    bool  operator== (const DriveActivity &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveStatus
//
//  Every bay and 3.5-inch drive, and each drive's activity, built at one
//  instant on the thread that owns the disk store and published whole.
//  Snapshots taken between two bay changes share one bay table, and the ones
//  between two changes of a 3.5-inch disk share one table of those drives.
//
////////////////////////////////////////////////////////////////////////////////

class DriveStatus
{
public:
    using BayTable      = std::array<BayStatus, DiskBayTable::kSlotCount * DiskBayTable::kDriveCount>;
    using ActivityTable = std::array<DriveActivity, DiskBayTable::kSlotCount * DiskBayTable::kDriveCount>;
    using Floppy35Table = std::vector<Floppy35Status>;

    DriveStatus ();
    DriveStatus (uint64_t                               sequence,
                 uint64_t                               bayGeneration,
                 std::shared_ptr<const BayTable>        bays,
                 bool                                   hasController,
                 const ActivityTable                  & activity,
                 std::shared_ptr<const Floppy35Table>   floppies35,
                 const std::vector<Floppy35Activity>  & floppy35Activity);

    uint64_t               GetSequence      () const { return m_sequence; }
    uint64_t               GetBayGeneration () const { return m_bayGeneration; }

    //  Whether there is a main Disk II card, whose drives are slot 6's bays.
    bool                   HasController    () const { return m_hasController; }

    const BayStatus      & GetBay           (int slot, int drive) const;
    const DriveActivity  & GetActivity      (int slot, int drive) const;

    //  A 3.5-inch drive, by its address in MachineStorage::FindFloppy35. An
    //  address with no drive has no disk and no track.
    const Floppy35Status    & GetFloppy35         (int slot, int drive) const;
    const Floppy35Activity  & GetFloppy35Activity (int slot, int drive) const;

    //  The mounted bays with a file behind them, as GetMountedSourcePaths
    //  returns them.
    std::vector<DiskImageStore::MountedSource>  GetMountedSources () const;

private:
    size_t  FindFloppy35 (int slot, int drive) const;

    uint64_t                              m_sequence         = 0;
    uint64_t                              m_bayGeneration    = 0;
    std::shared_ptr<const BayTable>       m_bays;
    bool                                  m_hasController    = false;
    ActivityTable                         m_activity         {};
    std::shared_ptr<const Floppy35Table>  m_floppies35;
    std::vector<Floppy35Activity>         m_floppy35Activity;
};