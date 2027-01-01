#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/DiskAccessLog.h"
#include "Shell/InspectorRequestQueue.h"

class Apple3DiskController;
class Disk2Controller;





////////////////////////////////////////////////////////////////////////////////
//
//  HeadActivity / DriveHeadState
//
//  What one drive is doing at the end of a frame, for the inspector's head
//  marker, strip and Tracks tab (FR-062 to FR-068): the motor and head, the
//  record under the head and the angle it has turned to, what the head is
//  doing, the write protection, and the guest's write and visit counts,
//  whose generation changes whenever any of them does.
//
////////////////////////////////////////////////////////////////////////////////

enum class HeadActivity
{
    Idle,
    Reading,
    Writing,
    WriteBlocked,
};


//  Where the guest read, wrote and scanned on each quarter track (FR-161).
struct DriveAccess
{
    DiskAccessLog::Spans  reads;
    DiskAccessLog::Spans  writes;
    DiskAccessLog::Spans  scans;
};


struct DriveHeadState
{
    bool                                                 hasController     = false;
    bool                                                 hasDisk           = false;
    bool                                                 isMotorOn         = false;
    bool                                                 isEnabled         = false;
    bool                                                 isTurning         = false;
    uint64_t                                             mediaId           = 0;
    int                                                  headQuarterTrack  = 0;
    int                                                  trackRecord       = -1;
    double                                               angle             = 0.0;
    uint64_t                                             readNibbles       = 0;
    uint64_t                                             writeNibbles      = 0;
    HeadActivity                                         activity          = HeadActivity::Idle;
    WriteProtectInfo                                     writeProtect;
    uint64_t                                             countsGeneration  = 0;
    uint64_t                                             saveCount         = 0;
    uint64_t                                             layoutGeneration  = 0;
    vector<uint64_t>                                     recordWriteCounts;
    vector<uint64_t>                                     trackGenerations;
    std::array<uint32_t, DiskImage::kQuarterTrackCount>  visitCounts       = {};
    std::array<uint32_t, DiskImage::kQuarterTrackCount>  nibblesTaken      = {};

    //  Shared with the state before while the log has not changed.
    std::shared_ptr<const DriveAccess>                   access;
    uint64_t                                             accessGeneration  = 0;

    bool  operator== (const DriveHeadState & other) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorStatusPublisher
//
//  Builds each drive's state on the emulation thread at the end of a frame
//  and swaps it in whole, so the window reads a state that never changes
//  once published. Nothing is built while no window is shown (FR-070).
//
//  The Apple /// has four drives on the Disk II logic's two drive lines: the
//  built-in drive is line 0, and the external drive the select lines connect
//  is line 1. GetLine gives the line a drive is on, or -1 for an external
//  drive that is not connected, whose head position and nibble counts are the
//  ones it had when it was swapped out. Its visit counts and access log start
//  again when it is connected, as the line's own do when the disk changes.
//
////////////////////////////////////////////////////////////////////////////////

class InspectorStatusPublisher
{
public:
    //  Any thread.
    void                                   SetActive (bool isActive) { m_isActive = isActive; }
    std::shared_ptr<const DriveHeadState>  Get       (int drive) const;

    //  Emulation thread only. The drives are the controllers' in order, and a
    //  null controller's drives are published without one. `apple3` is the
    //  Apple ///'s controller, or null on a machine whose drives are the Disk
    //  II logic's two.
    void  Publish (const vector<const Disk2Controller *> & controllers, IInspectorDiskSource & source, const Apple3DiskController * apple3 = nullptr);

    static DriveHeadState  Build (const Disk2Controller * controller, IInspectorDiskSource & source, int drive, const DriveHeadState * previous,
                                  const Apple3DiskController * apple3 = nullptr);

    //  How many drives each controller has, and the Disk II logic's line a
    //  drive is on, or -1 for none.
    static int  GetDriveCount (const Apple3DiskController * apple3);
    static int  GetLine       (const Apple3DiskController * apple3, int drive);

private:
    static bool  IsSameCounts (const DriveHeadState & a, const DriveHeadState & b);

    std::atomic<bool>                              m_isActive = false;
    mutable std::mutex                             m_lock;
    vector<std::shared_ptr<const DriveHeadState>>  m_states;
};
