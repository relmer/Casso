#include "Pch.h"

#include "Shell/InspectorStatusPublisher.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple3/Apple3DiskController.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorStatusPublisher::GetDriveCount
//
////////////////////////////////////////////////////////////////////////////////

int InspectorStatusPublisher::GetDriveCount (const Apple3DiskController * apple3)
{
    return (apple3 != nullptr) ? Apple3DiskController::kDriveCount : Disk2Controller::kDriveCount;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorStatusPublisher::GetLine
//
//  The Disk II logic's line a drive is on: its own number on a machine with
//  the logic's two drives; on the Apple ///, 0 for the built-in drive and 1
//  for the external drive the select lines have connected.
//
////////////////////////////////////////////////////////////////////////////////

int InspectorStatusPublisher::GetLine (const Apple3DiskController * apple3, int drive)
{
    int  line = -1;



    if (apple3 == nullptr)
    {
        line = (drive >= 0 && drive < Disk2Controller::kDriveCount) ? drive : -1;
    }
    else if (drive == 0)
    {
        line = 0;
    }
    else if (drive > 0 && drive < Apple3DiskController::kDriveCount && drive - 1 == apple3->GetConnectedExternal() && drive <= apple3->GetExternalDriveCount())
    {
        line = 1;
    }

    return line;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorStatusPublisher::Get
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const DriveHeadState> InspectorStatusPublisher::Get (int drive) const
{
    std::scoped_lock  lock (m_lock);



    return (drive >= 0 && drive < static_cast<int> (m_states.size())) ? m_states[drive] : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorStatusPublisher::Publish
//
//  Each drive's state built outside the lock, then the pointers swapped
//  under it, so a reader never waits on the build. A drive whose state is the
//  same as the last one published gets that same object again, since the
//  inspector repaints for a new one.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorStatusPublisher::Publish (const vector<const Disk2Controller *> & controllers, IInspectorDiskSource & source, const Apple3DiskController * apple3)
{
    vector<std::shared_ptr<const DriveHeadState>>  next;
    std::shared_ptr<const DriveHeadState>          previous;
    std::shared_ptr<const DriveHeadState>          built;
    int                                            perController = GetDriveCount (apple3);
    int                                            driveCount    = static_cast<int> (controllers.size()) * perController;



    if (m_isActive)
    {
        for (int drive = 0; drive < driveCount; drive++)
        {
            previous = Get (drive);
            built    = std::make_shared<const DriveHeadState> (Build (controllers[drive / perController], source, drive, previous.get(), apple3));
            next.push_back ((previous != nullptr && *previous == *built) ? previous : built);
        }

        std::scoped_lock  lock (m_lock);

        m_states = std::move (next);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorStatusPublisher::Build
//
//  The drive is one of its controller's drives, and `source` has it by its index
//  among all of them.
//
//  The selected drive is the one that turns while the motor runs: it reads,
//  writes, or has its write dropped. The counts generation steps whenever a
//  count differs from the last state, or the disk is another.
//
////////////////////////////////////////////////////////////////////////////////

DriveHeadState InspectorStatusPublisher::Build (const Disk2Controller * controller, IInspectorDiskSource & source, int drive, const DriveHeadState * previous,
                                                const Apple3DiskController * apple3)
{
    DriveHeadState         state;
    InspectorDiskIdentity  identity;
    const DiskImage *      image    = source.GetImage (drive, identity);
    int                    line     = GetLine (apple3, drive % GetDriveCount (apple3));
    int                    slot     = 0;



    state.hasController = controller != nullptr;
    state.hasDisk       = image != nullptr;
    state.mediaId       = identity.mediaId;

    //  An Apple /// external drive that is not connected has the head and
    //  counts it had when it was swapped out, and no motor.
    if (controller != nullptr && line < 0 && apple3 != nullptr)
    {
        Apple3DiskController::DriveActivity  activity = apple3->GetDriveActivity (drive);

        state.headQuarterTrack = std::max (activity.quarterTrack, 0);
        state.readNibbles      = activity.readNibbles;
        state.writeNibbles     = activity.writeNibbles;
    }

    if (controller != nullptr && line >= 0)
    {
        const Disk2NibbleEngine &  engine = controller->GetDrive (line).GetEngine();

        state.isMotorOn        = controller->GetLines().IsMotorOn();
        state.isEnabled        = controller->GetLines().GetActiveDrive() == line;
        state.isTurning        = state.isMotorOn && state.isEnabled;
        state.headQuarterTrack = engine.GetCurrentTrack();
        state.trackRecord      = engine.GetSlot();
        state.angle            = engine.GetAngle();
        state.readNibbles      = engine.GetReadNibbles();
        state.writeNibbles     = engine.GetWriteNibbles();

        if (state.isTurning && engine.IsWriteMode())
        {
            state.activity = controller->GetDrive (line).IsWriteBlocked() ? HeadActivity::WriteBlocked : HeadActivity::Writing;
        }
        else if (state.isTurning)
        {
            state.activity = HeadActivity::Reading;
        }

        for (int qt = 0; qt < DiskImage::kQuarterTrackCount; qt++)
        {
            state.visitCounts[qt]  = controller->GetDrive (line).GetVisitCount (qt);
            state.nibblesTaken[qt] = controller->GetDrive (line).GetAccessLog().GetNibblesTaken (qt);
        }

        //  The spans are copied only when the log has changed.
        state.accessGeneration = controller->GetDrive (line).GetAccessLog().GetGeneration();

        if (previous != nullptr && previous->access != nullptr && previous->accessGeneration == state.accessGeneration)
        {
            state.access = previous->access;
        }
        else
        {
            auto  access = std::make_shared<DriveAccess>();

            access->reads  = controller->GetDrive (line).GetAccessLog().GetReads();
            access->writes = controller->GetDrive (line).GetAccessLog().GetWrites();
            access->scans  = controller->GetDrive (line).GetAccessLog().GetScans();
            state.access   = access;
        }
    }

    if (image != nullptr)
    {
        state.writeProtect     = image->GetWriteProtectInfo();
        state.saveCount        = image->GetSaveCount();
        state.layoutGeneration = image->GetLayoutGeneration();
        state.trackGenerations = image->GetTrackGenerations();

        for (slot = 0; slot < image->GetTrackCount(); slot++)
        {
            state.recordWriteCounts.push_back (image->GetGuestWriteCount (slot));
        }
    }

    state.countsGeneration = (previous == nullptr) ? 1 : previous->countsGeneration + (IsSameCounts (state, *previous) ? 0 : 1);

    return state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorStatusPublisher::IsSameCounts
//
////////////////////////////////////////////////////////////////////////////////

bool InspectorStatusPublisher::IsSameCounts (const DriveHeadState & a, const DriveHeadState & b)
{
    return a.mediaId == b.mediaId && a.recordWriteCounts == b.recordWriteCounts && a.visitCounts == b.visitCounts && a.nibblesTaken == b.nibblesTaken && a.accessGeneration == b.accessGeneration &&
           a.saveCount == b.saveCount && a.writeProtect.imageFlag == b.writeProtect.imageFlag;
}
