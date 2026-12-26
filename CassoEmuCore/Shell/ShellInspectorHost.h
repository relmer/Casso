#pragma once

#include "Pch.h"

#include "Shell/CpuManager.h"
#include "Shell/InspectorRequestQueue.h"
#include "Shell/MachineHost.h"
#include "Ui/DiskInspector/IDiskInspectorHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInspectorHost
//
//  Casso's side of the disk inspector. A request from the window is queued
//  and a command posted to the CPU thread, which wakes it even while the
//  machine is paused; there Service answers every queued request from the
//  disk store's drives. The window takes the replies during its frame.
//
//  Drives 0 and 1 are the main Disk II's, which are slot 6 in the disk store
//  whichever slot the card is in. A second Disk II card's are 2 and 3.
//
////////////////////////////////////////////////////////////////////////////////

class ShellInspectorHost : public IDiskInspectorHost,
                           private IInspectorDiskSource
{
public:
    static constexpr int  kDiskSlot      = 6;
    static constexpr int  kDrivesPerCard = 2;

    ShellInspectorHost (CpuManager & cpuManager, MachineHost & machine);

    uint64_t  PostInspectorRequest (const InspectorRequest & request)   override;
    void      TakeInspectorReplies (vector<InspectorReply> & outReplies) override;
    int       GetDriveCount        () const                               override { return static_cast<int> (GetBaySlots().size()) * kDrivesPerCard; }
    void      OnInspectorClosed    ()                                     override { if (m_onClosed) { m_onClosed(); } }

    //  UI thread: called when the user closes the window.
    void      SetOnClosed (std::function<void ()> onClosed) { m_onClosed = std::move (onClosed); }

    //  UI thread: the shell's function for IsDriveAttached.
    void      SetDriveQuery (std::function<bool (int)> isAttached) { m_isAttached = std::move (isAttached); }

    bool          IsDriveAttached (int drive) const override { return !m_isAttached || m_isAttached (drive); }
    std::wstring  GetDriveName    (int drive) const override;

    //  The disk store's slot for each Disk II card, the main one first, and a
    //  drive's index and place in them. A machine without a card has slot 6.
    vector<int>  GetBaySlots   () const;
    int          GetDriveIndex (int slot, int port) const;
    int          GetBaySlot    (int drive) const;
    static int   GetBayDrive   (int drive) { return drive % kDrivesPerCard; }

    std::shared_ptr<const DriveHeadState>  GetHeadState       (int drive) const override { return m_publisher.Get (drive); }
    void                                   SetHeadStateWanted (bool isWanted)  override { m_publisher.SetActive (isWanted); }

    //  UI thread, for several windows sharing the host: the replies for
    //  which `isMine` returns true, with the rest stored for the other
    //  windows; dropping a closed window's replies; and publishing the heads
    //  while any window has them turned on.
    void      TakeRepliesFor       (const std::function<bool (uint64_t)> & isMine, vector<InspectorReply> & outReplies);
    void      DropRepliesFor       (const std::function<bool (uint64_t)> & isMine);
    void      SetHeadStateWantedBy (const void * window, bool isWanted);

    //  CPU thread only: the save after an edit.
    InspectorSaveResult  SaveDrive (int drive) override;

    //  CPU thread only: answers the window's requests, and at the end of each
    //  frame publishes each drive's head and counts.
    void      Service       ();
    void      PublishStatus ();

    //  CPU thread only, at the end of each frame: checks the applies that
    //  wait for a safe point again (FR-103).
    void      ServiceWaiting ();

protected:
    //  A mounted file's size and read-only attribute. Virtual for tests.
    virtual void  ReadFileFacts (InspectorDiskIdentity & inOutIdentity) const;

private:
    const DiskImage       * GetImage         (int drive, InspectorDiskIdentity & outIdentity) override;
    DiskImage             * GetImageForEdit  (int drive) override;
    InspectorDriveMotion    GetMotion        (int drive) override;
    void                    SetMachinePaused (bool isPaused) override;
    void                    OnDiskEdited     () override;
    vector<std::string>     GetMountedPaths  () override;

    CpuManager                                      & m_cpuManager;
    MachineHost                                     & m_machine;
    InspectorRequestQueue                             m_queue;
    InspectorStatusPublisher                          m_publisher;
    std::map<int, InspectorDiskIdentity>              m_identities;
    std::function<void ()>                            m_onClosed;
    std::function<bool (int)>                         m_isAttached;
    vector<InspectorReply>                            m_unclaimed;
    std::set<const void *>                            m_headWantedBy;
};
