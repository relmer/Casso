#include "Pch.h"

#include "DriveStatusPublisher.h"

#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple3/Apple3DiskController.h"


//  The main card's drives are this slot's bays, whichever slot the card is in.
static constexpr int  s_kMainBay = 6;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveStatusPublisher
//
//  Publishes an empty machine, so Take is never null.
//
////////////////////////////////////////////////////////////////////////////////

DriveStatusPublisher::DriveStatusPublisher() :
    m_bays       (std::make_shared<const DriveStatus::BayTable>()),
    m_floppies35 (std::make_shared<const DriveStatus::Floppy35Table>()),
    m_hardDisks  (std::make_shared<const DriveStatus::HardDiskTable>()),
    m_published  (std::make_shared<const DriveStatus>())
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Publish
//
//  Samples the activity every time. A change of a bay, of a 3.5-inch disk or
//  of a hard disk's image publishes at once; a change of activity alone
//  publishes only when it is due. In Debug, an unmoved generation rebuilds the
//  bays anyway and asserts nothing changed, so a bay writer that skips
//  MarkStatusChanged fails the suite.
//
////////////////////////////////////////////////////////////////////////////////

DriveStatusChange DriveStatusPublisher::Publish (
    const DiskImageStore                     & store,
    const Disk2Controller                    * controller,
    bool                                       isActivityDue,
    const std::vector<Disk2Controller *>     & controllers,
    const Floppy35Sample                     & floppies35,
    const HardDiskSample                     & hardDisks,
    const Apple3DiskController               * apple3Disk)
{
    HRESULT                             hr              = S_OK;
    const ThreadOwnership             & ownership       = store.GetThreadOwnership();
    DriveStatus::ActivityTable          activity        {};
    bool                                hasController   = controller != nullptr;
    bool                                isBaysMoved     = false;
    bool                                isFloppyMoved   = false;
    bool                                isHardDiskMoved = false;
    bool                                isDiskMoved     = false;
    bool                                isActivityMoved = false;
    DriveStatusChange                   change          = DriveStatusChange::None;
    std::shared_ptr<const DriveStatus>  next;



    ASSERT_THREAD_OWNERSHIP (ownership);

    SampleActivity (controller, s_kMainBay, activity);

    if (apple3Disk != nullptr)
    {
        SampleApple3Activity (*apple3Disk, activity);
    }

    for (const Disk2Controller * card : controllers)
    {
        if (card != nullptr && card != controller)
        {
            SampleActivity (card, card->GetSlot(), activity);
        }
    }

    isBaysMoved     = store.GetStatusGeneration() != m_bayGeneration;
    isFloppyMoved   = floppies35.drives != *m_floppies35;
    isHardDiskMoved = hardDisks.drives != *m_hardDisks;
    isDiskMoved     = isBaysMoved || isFloppyMoved || isHardDiskMoved;
    isActivityMoved = activity != m_activity || hasController != m_hasController ||
                      floppies35.activity != m_floppy35Activity || hardDisks.activity != m_hardDiskActivity;

#if defined(DBG) || defined(DEBUG) || defined(_DEBUG)
    if (!isBaysMoved)
    {
        DriveStatus::BayTable  rebuilt;
        bool                   isSame = false;

        BuildBays (store, rebuilt);
        isSame = rebuilt == *m_bays;
        ASSERT (isSame);
    }
#endif

    BAIL_OUT_IF (!isDiskMoved && !(isActivityMoved && isActivityDue), S_OK);

    if (isBaysMoved)
    {
        auto  bays = std::make_shared<DriveStatus::BayTable>();

        BuildBays (store, *bays);

        m_bays          = std::move (bays);
        m_bayGeneration = store.GetStatusGeneration();
    }

    if (isFloppyMoved)
    {
        m_floppies35 = std::make_shared<const DriveStatus::Floppy35Table> (floppies35.drives);
    }

    if (isHardDiskMoved)
    {
        m_hardDisks = std::make_shared<const DriveStatus::HardDiskTable> (hardDisks.drives);
    }

    m_activity         = activity;
    m_floppy35Activity = floppies35.activity;
    m_hardDiskActivity = hardDisks.activity;
    m_hasController    = hasController;
    change             = isDiskMoved ? DriveStatusChange::Bays : DriveStatusChange::Activity;

    next = std::make_shared<const DriveStatus> (++m_sequence, m_bayGeneration, m_bays, m_hasController, m_activity,
                                                m_floppies35, m_floppy35Activity, m_hardDisks, m_hardDiskActivity);

    {
        std::lock_guard<std::mutex>  lock (m_mutex);



        m_published.swap (next);
    }

Error:
    return change;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Take
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const DriveStatus> DriveStatusPublisher::Take() const
{
    std::lock_guard<std::mutex>  lock (m_mutex);



    return m_published;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildBays
//
////////////////////////////////////////////////////////////////////////////////

void DriveStatusPublisher::BuildBays (const DiskImageStore & store, DriveStatus::BayTable & out)
{
    int  slot  = 0;
    int  drive = 0;



    for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            out[slot * DiskBayTable::kDriveCount + drive] = store.GetBayStatus (slot, drive);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SampleActivity
//
//  One card's drives: motor, head and nibble counters. With no controller,
//  every drive is idle with no head position, as is a bay past the card's
//  last drive.
//
////////////////////////////////////////////////////////////////////////////////

void DriveStatusPublisher::SampleActivity (const Disk2Controller * controller, int slot, DriveStatus::ActivityTable & out)
{
    int  drive = 0;



    for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
    {
        DriveActivity  activity;

        if (controller != nullptr && drive < Disk2Controller::kDriveCount)
        {
            const Disk2NibbleEngine &  engine = controller->GetDrive (drive).GetEngine();

            activity.isMotorOn        = engine.IsMotorOn();
            activity.headQuarterTrack = engine.GetCurrentTrack();
            activity.readNibbles      = engine.GetReadNibbles();
            activity.writeNibbles     = engine.GetWriteNibbles();
        }

        out[slot * DiskBayTable::kDriveCount + drive] = activity;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SampleApple3Activity
//
//  The Apple ///'s built-in drive and its external drives, in slot 6's bays.
//
////////////////////////////////////////////////////////////////////////////////

void DriveStatusPublisher::SampleApple3Activity (const Apple3DiskController & apple3Disk, DriveStatus::ActivityTable & out)
{
    for (int drive = 0; drive < DiskBayTable::kDriveCount; drive++)
    {
        Apple3DiskController::DriveActivity  sampled  = apple3Disk.GetDriveActivity (drive);
        DriveActivity                      & activity = out[s_kMainBay * DiskBayTable::kDriveCount + drive];



        activity.isMotorOn        = sampled.isMotorOn;
        activity.headQuarterTrack = sampled.quarterTrack;
        activity.readNibbles      = sampled.readNibbles;
        activity.writeNibbles     = sampled.writeNibbles;
    }
}
