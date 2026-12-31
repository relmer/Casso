#pragma once

#include "Pch.h"

#include "Devices/Disk/DriveStatus.h"


class Disk2Controller;
class DiskImageStore;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveStatusChange
//
//  What a publish changed: nothing, only the drives' activity, or a disk in a
//  bay, a 3.5-inch drive or a hard disk.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveStatusChange
{
    None,
    Activity,
    Bays,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveStatusPublisher
//
//  Publishes the drive status for the window. Publish runs on the thread that
//  has the disk store's token, and rebuilds the bay table only when the
//  store's status generation moved. The 3.5-inch drives and the hard disks
//  have no generation, so each publish compares their samples with the last
//  ones published. Take may run on any thread and returns the newest status,
//  never null. The mutex guards only the published pointer.
//
////////////////////////////////////////////////////////////////////////////////

class DriveStatusPublisher
{
public:
    DriveStatusPublisher ();

    //  controllers has the main card's, whose drives are slot 6's bays, and
    //  each second card's, whose drives are the bays of its slot. floppies35
    //  is MachineStorage::SampleFloppies35's sample and hardDisks is
    //  SampleHardDisks's, each made on this thread.
    DriveStatusChange                   Publish (const DiskImageStore                     & store,
                                                 const Disk2Controller                    * controller,
                                                 bool                                       isActivityDue,
                                                 const std::vector<Disk2Controller *>     & controllers = {},
                                                 const Floppy35Sample                     & floppies35  = {},
                                                 const HardDiskSample                     & hardDisks   = {});
    std::shared_ptr<const DriveStatus>  Take    () const;

private:
    static void  BuildBays      (const DiskImageStore & store, DriveStatus::BayTable & out);
    static void  SampleActivity (const Disk2Controller * controller, int slot, DriveStatus::ActivityTable & out);

    //  The publishing thread only.
    uint64_t                                           m_sequence         = 0;
    uint64_t                                           m_bayGeneration    = 0;
    std::shared_ptr<const DriveStatus::BayTable>       m_bays;
    bool                                               m_hasController    = false;
    DriveStatus::ActivityTable                         m_activity         {};
    std::shared_ptr<const DriveStatus::Floppy35Table>  m_floppies35;
    std::vector<Floppy35Activity>                      m_floppy35Activity;
    std::shared_ptr<const DriveStatus::HardDiskTable>  m_hardDisks;
    std::vector<HardDiskActivity>                      m_hardDiskActivity;

    mutable std::mutex                                 m_mutex;
    std::shared_ptr<const DriveStatus>                 m_published;
};