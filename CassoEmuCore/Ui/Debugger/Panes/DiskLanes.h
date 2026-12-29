#pragma once

#include "Pch.h"

#include "Debugger/Events/DebugLogDelta.h"
#include "Ui/Debugger/Panes/CommGraph.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLanes
//
//  The disk log's lanes, one for each drive in the log. A lane is at its lowest
//  level while the drive is idle or its motor is off, and above that at the
//  height of its track or block, from the first at the bottom to the last. Reads,
//  writes, and a motor on with neither have a color each. A disk inserted or
//  ejected, a change in the disk's file, and an error are marks of the lane's
//  full height.
//
////////////////////////////////////////////////////////////////////////////////

class DiskLanes
{
public:
    using Rows = std::vector<DiskLogRow>;

    static constexpr uint32_t  kReadArgb    = 0xFF4FA3E0;
    static constexpr uint32_t  kWriteArgb   = 0xFFE8833A;
    static constexpr uint32_t  kMotorArgb   = 0xFFB4BCC4;
    static constexpr uint32_t  kIdleArgb    = 0xFF5C6670;
    static constexpr uint32_t  kDiskArgb    = 0xFF98C379;    // inserted or ejected
    static constexpr uint32_t  kChangedArgb = 0xFFC678DD;    // the disk's file
    static constexpr uint32_t  kWarningArgb = 0xFFF0C040;
    static constexpr uint32_t  kErrorArgb   = 0xFFE06C75;

    //  Rows from the machine's position `before` on aren't used.
    static void  Build (const Rows & rows, uint64_t before, uint64_t first, uint64_t last, std::vector<CommLane> & outLanes);

private:
    using Range = std::pair<uint64_t, uint64_t>;

    //  The kind of drive, its card's slot, and its number there.
    using Key   = std::tuple<int, int, int>;

    //  A sector's or a block's time under a floppy drive's head, before the event
    //  at its end.
    static constexpr uint64_t  kSectorCycles = 11000;

    //  A mark is at least this part of the graph wide, so the pointer can be on
    //  it, and activity within this part of it is one segment.
    static constexpr uint64_t  kMarksAcross  = 500;
    static constexpr uint64_t  kStepsAcross  = 4000;

    //  The first track or block is this part of the lane's height over an idle
    //  drive.
    static constexpr int       kFloorPart    = 5;

    struct Drive
    {
        CommLane                  lane;
        int                       floor    = 1;      // the level of the first track or block
        std::vector<CommSegment>  marks;
        bool                      hasMotor = false;
        bool                      isOn     = false;
        int                       place    = -1;     // the head's quarter track or track, or -1 before it is known
        uint64_t                  reach    = 0;      // the end of the part of the lane built so far
        uint64_t                  start    = 0;
        int                       slot     = 0;
    };

    using Drives = std::map<Key, Drive>;

    static Key                 GetKey       (const Disk2Event & event);
    static std::optional<int>  GetPlace     (const Disk2Event & event);
    static size_t              GetEnd       (const Rows & rows, uint64_t before);
    static Drives              FindDrives   (const Rows & rows, size_t end);
    static void                SetNames     (Drives & drives);
    static int                 GetLevel     (const Drive & drive, int place) { return drive.floor + std::max (place, 0); }
    static void                AddEvent     (const DiskLogRow & row, Range range, Drives & drives, Drive & drive);
    static void                AddMotor     (uint64_t cycle, bool isOn, Range range, Drive & drive);
    static void                AddTransfer  (const Disk2Event & event, bool isWrite, Range range, Drive & drive);
    static void                AddHead      (uint64_t cycle, Range range, Drive & drive);
    static void                AddMark      (const DiskLogRow & row, Range range, Drive & drive);
    static void                AddSegment   (const CommSegment & segment, Range range, const std::function<std::wstring()> & getNote, CommLane & lane);
    static void                PlaceMarks   (Drive & drive);
    static uint32_t            GetMarkArgb  (const Disk2Event & event);
    static std::wstring        GetPlaceText (const Disk2Event & event);
};
