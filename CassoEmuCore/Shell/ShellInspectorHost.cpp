#include "Pch.h"

#include "Shell/ShellInspectorHost.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple3/Apple3DiskController.h"
#include "resource.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/DiskStoreMessages.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::ShellInspectorHost
//
////////////////////////////////////////////////////////////////////////////////

ShellInspectorHost::ShellInspectorHost (CpuManager & cpuManager, MachineHost & machine) :
    m_cpuManager (cpuManager),
    m_machine    (machine)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::GetDriveCount
//
////////////////////////////////////////////////////////////////////////////////

int ShellInspectorHost::GetDriveCount() const
{
    return static_cast<int> (GetBaySlots().size()) * GetDrivesPerCard();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::GetDrivesPerCard
//
//  Two for a Disk II card, and the Apple ///'s four.
//
////////////////////////////////////////////////////////////////////////////////

int ShellInspectorHost::GetDrivesPerCard() const
{
    return InspectorStatusPublisher::GetDriveCount (m_machine.GetRefs().apple3Disk);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::PostInspectorRequest
//
////////////////////////////////////////////////////////////////////////////////

uint64_t ShellInspectorHost::PostInspectorRequest (const InspectorRequest & request)
{
    uint64_t  id = m_queue.Post (request);



    m_cpuManager.PostCommand (IDM_DISK_INSPECTOR_SERVICE, "");

    return id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::TakeInspectorReplies
//
////////////////////////////////////////////////////////////////////////////////

void ShellInspectorHost::TakeInspectorReplies (vector<InspectorReply> & outReplies)
{
    m_queue.TakeReplies (outReplies);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::TakeRepliesFor
//
////////////////////////////////////////////////////////////////////////////////

void ShellInspectorHost::TakeRepliesFor (const std::function<bool (uint64_t)> & isMine, vector<InspectorReply> & outReplies)
{
    vector<InspectorReply>  arrived;



    m_queue.TakeReplies (arrived);
    std::move (arrived.begin(), arrived.end(), std::back_inserter (m_unclaimed));

    outReplies.clear();

    for (InspectorReply & reply : m_unclaimed)
    {
        if (isMine (reply.requestId))
        {
            outReplies.push_back (std::move (reply));
            reply.requestId = 0;
        }
    }

    std::erase_if (m_unclaimed, [] (const InspectorReply & reply) { return reply.requestId == 0; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::DropRepliesFor
//
////////////////////////////////////////////////////////////////////////////////

void ShellInspectorHost::DropRepliesFor (const std::function<bool (uint64_t)> & isMine)
{
    std::erase_if (m_unclaimed, [&isMine] (const InspectorReply & reply) { return isMine (reply.requestId); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::SetHeadStateWantedBy
//
////////////////////////////////////////////////////////////////////////////////

void ShellInspectorHost::SetHeadStateWantedBy (const void * window, bool isWanted)
{
    if (isWanted)
    {
        m_headWantedBy.insert (window);
    }
    else
    {
        m_headWantedBy.erase (window);
    }

    m_publisher.SetActive (!m_headWantedBy.empty());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::Service
//
////////////////////////////////////////////////////////////////////////////////

void ShellInspectorHost::Service()
{
    m_queue.Drain (*this);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::PublishStatus
//
////////////////////////////////////////////////////////////////////////////////

void ShellInspectorHost::PublishStatus()
{
    vector<const Disk2Controller *>  controllers;



    for (int slot : GetBaySlots())
    {
        controllers.push_back (m_machine.GetStorage().FindDiskController (slot));
    }

    m_publisher.Publish (controllers, *this, m_machine.GetRefs().apple3Disk);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::GetImage
//
//  The disk in a drive, as the CPU thread has it, with its file's
//  size and read-only attribute for the Image tab (FR-050); both are left at
//  zero and clear when the file cannot be read. The file is looked at once
//  per disk, not on every frame the head state is published.
//
////////////////////////////////////////////////////////////////////////////////

const DiskImage * ShellInspectorHost::GetImage (int drive, InspectorDiskIdentity & outIdentity)
{
    DiskImageStore &  store      = m_machine.GetDiskStore();
    const DiskImage * image      = nullptr;
    uint64_t          mediaId    = 0;
    int               slot       = GetBaySlot  (drive);
    int               port       = GetBayDrive (drive);



    if (slot > 0 && store.IsMounted (slot, port))
    {
        InspectorDiskIdentity &  identity = m_identities[drive];

        image   = store.GetImage         (slot, port);
        mediaId = store.GetViewerMediaId (slot, port);

        if (identity.mediaId != mediaId)
        {
            identity.mediaId  = mediaId;
            identity.fileName = store.GetSourcePath (slot, port);

            ReadFileFacts (identity);
        }

        outIdentity = identity;
    }

    return image;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::ReadFileFacts
//
////////////////////////////////////////////////////////////////////////////////

void ShellInspectorHost::ReadFileFacts (InspectorDiskIdentity & inOutIdentity) const
{
    std::filesystem::path  path       = inOutIdentity.fileName;
    std::error_code        error;
    uint64_t               size       = std::filesystem::file_size (path, error);
    DWORD                  attributes = GetFileAttributesW (path.c_str());



    inOutIdentity.fileSize   = error ? 0 : size;
    inOutIdentity.isReadOnly = attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_READONLY) != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::ServiceWaiting
//
////////////////////////////////////////////////////////////////////////////////

void ShellInspectorHost::ServiceWaiting()
{
    if (m_queue.HasWaiting())
    {
        m_queue.Drain (*this);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::GetImageForEdit
//
////////////////////////////////////////////////////////////////////////////////

DiskImage * ShellInspectorHost::GetImageForEdit (int drive)
{
    DiskImageStore &  store = m_machine.GetDiskStore();
    int               slot  = GetBaySlot  (drive);
    int               port  = GetBayDrive (drive);



    return (slot > 0 && store.IsMounted (slot, port)) ? store.GetImage (slot, port) : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::GetMotion
//
//  A drive turns while the motor runs, its spin-down included, and it is
//  the selected drive; it is writing while the write mode is on. An Apple ///
//  external drive that is not connected does not turn.
//
////////////////////////////////////////////////////////////////////////////////

InspectorDriveMotion ShellInspectorHost::GetMotion (int drive)
{
    Disk2Controller *     controller = m_machine.GetStorage().FindDiskController (GetBaySlot (drive));
    int                   line       = InspectorStatusPublisher::GetLine (m_machine.GetRefs().apple3Disk, GetBayDrive (drive));
    InspectorDriveMotion  motion;



    motion.isPaused = m_cpuManager.IsPaused();

    if (controller != nullptr && line >= 0)
    {
        const Disk2NibbleEngine &  engine = controller->GetDrive (line).GetEngine();

        motion.isTurning    = controller->GetLines().IsMotorOn() && controller->GetLines().GetActiveDrive() == line;
        motion.isWriting    = motion.isTurning && controller->GetLines().IsQ7();
        motion.slot         = engine.GetSlot();
        motion.angle        = engine.GetAngle();
        motion.writeNibbles = engine.GetWriteNibbles();
    }

    return motion;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::SaveDrive
//
//  Casso's usual save, with its checks (FR-104). When the file changed
//  outside Casso, the save goes to a preserved copy and the drive moves to
//  it, so the drive's path afterward differs from the one before. An insert
//  can end during the save, and the path and the dirty flag are then another
//  disk's.
//
////////////////////////////////////////////////////////////////////////////////

InspectorSaveResult ShellInspectorHost::SaveDrive (int drive)
{
    DiskImageStore &     store   = m_machine.GetDiskStore();
    int                  slot    = GetBaySlot  (drive);
    int                  port    = GetBayDrive (drive);
    std::string          before  = store.GetSourcePath (slot, port);
    uint64_t             mediaId = store.GetViewerMediaId (slot, port);
    bool                 isSame  = false;
    InspectorSaveResult  result;



    result.hr   = store.GetFlusher().Flush (slot, port);
    isSame      = store.GetViewerMediaId (slot, port) == mediaId;
    result.path = isSame ? store.GetSourcePath (slot, port) : before;

    if (FAILED (result.hr) && store.GetFlusher().IsBehindLive())
    {
        result.reason = DiskStoreMessages::FormatBehindLiveSaveMessage();
    }
    else if (FAILED (result.hr))
    {
        result.reason = TextEncoding::NarrowToWide (std::system_category().message (result.hr));
    }
    else if (isSame && store.GetImage (slot, port) != nullptr && store.GetImage (slot, port)->IsDirty())
    {
        //  A save the store withheld, such as one waiting on the answer to a
        //  question about the file, has not been written to the file.
        result.hr     = STG_E_NOTCURRENT;
        result.reason = L"Casso is not saving this disk until the question about its file is answered";
    }

    result.isPreservedCopy = SUCCEEDED (result.hr) && result.path != before;

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::SetMachinePaused
//
////////////////////////////////////////////////////////////////////////////////

void ShellInspectorHost::SetMachinePaused (bool isPaused)
{
    m_cpuManager.SetPaused (isPaused);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::OnDiskEdited
//
//  The change isn't made by the guest, so a replay has it only from a
//  keyframe taken now.
//
////////////////////////////////////////////////////////////////////////////////

void ShellInspectorHost::OnDiskEdited()
{
    m_machine.GetDiskStore().NotifyMediaChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::GetMountedPaths
//
////////////////////////////////////////////////////////////////////////////////

vector<std::string> ShellInspectorHost::GetMountedPaths()
{
    vector<std::string>  paths;



    for (const DiskImageStore::MountedSource & mounted : m_machine.GetDiskStore().GetMountedSourcePaths())
    {
        paths.push_back (mounted.path);
    }

    return paths;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::GetBaySlots
//
////////////////////////////////////////////////////////////////////////////////

vector<int> ShellInspectorHost::GetBaySlots() const
{
    const MachineConfig &  config   = m_machine.GetConfig();
    int                    mainSlot = config.GetDiskIiSlot();
    vector<int>            slots    = { kDiskSlot };



    for (const SlotConfig & entry : config.slots)
    {
        if (entry.enabled && entry.device == kpszDiskIiDevice && entry.slot != mainSlot)
        {
            slots.push_back (entry.slot);
        }
    }

    return slots;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::GetDriveIndex
//
//  -1 for a slot without a Disk II card.
//
////////////////////////////////////////////////////////////////////////////////

int ShellInspectorHost::GetDriveIndex (int slot, int port) const
{
    vector<int>  slots = GetBaySlots();
    auto         found = std::find (slots.begin(), slots.end(), slot);



    return (found != slots.end()) ? static_cast<int> (found - slots.begin()) * GetDrivesPerCard() + port : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::GetBaySlot
//
//  0 for a drive the machine doesn't have.
//
////////////////////////////////////////////////////////////////////////////////

int ShellInspectorHost::GetBaySlot (int drive) const
{
    vector<int>  slots = GetBaySlots();
    int          card  = drive / GetDrivesPerCard();



    return (drive >= 0 && card < static_cast<int> (slots.size())) ? slots[card] : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::GetBayDrive
//
////////////////////////////////////////////////////////////////////////////////

int ShellInspectorHost::GetBayDrive (int drive) const
{
    return drive % GetDrivesPerCard();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost::GetDriveName
//
//  "drive 1", or "slot 5 drive 1" on a machine with two Disk II cards.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ShellInspectorHost::GetDriveName (int drive) const
{
    int  slot = GetBaySlot (drive);



    if (GetDriveCount() <= GetDrivesPerCard())
    {
        return IDiskInspectorHost::GetDriveName (drive);
    }

    slot = (slot == kDiskSlot) ? m_machine.GetConfig().GetDiskIiSlot() : slot;

    return std::format (L"slot {} drive {}", slot, GetBayDrive (drive) + 1);
}
