#include "Pch.h"

#include "Ui/Debugger/Panes/DiskLanes.h"

#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImage.h"
#include "Ui/Debugger/Panes/DiskLogPane.h"
#include "Ui/Debugger/Panes/DiskLogText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLanes::Build
//
////////////////////////////////////////////////////////////////////////////////

void DiskLanes::Build (
    const Rows             & rows,
    uint64_t                 before,
    uint64_t                 first,
    uint64_t                 last,
    std::vector<CommLane>  & outLanes)
{
    Range   range  = { first, last };
    size_t  end    = GetEnd     (rows, before);
    Drives  drives = FindDrives (rows, end);



    for (size_t i = 0; i < end; i++)
    {
        const DiskLogRow  & row = rows[i];

        if (row.kind == DebugLogRowKind::Event)
        {
            if (row.event.cycle >= last + kSectorCycles)
            {
                break;
            }

            AddEvent (row, range, drives, drives[GetKey (row.event)]);
            continue;
        }

        //  A power cycle turns the motors off, and what they did in a stretch
        //  that can't be rebuilt isn't known.
        for (auto & [key, drive] : drives)
        {
            if (row.kind != DebugLogRowKind::Reset && drive.isOn)
            {
                AddMotor (std::max (row.event.cycle, drive.reach), false, range, drive);
            }
        }
    }

    outLanes.clear();

    for (auto & [key, drive] : drives)
    {
        if (drive.isOn)
        {
            AddHead (last, range, drive);
        }

        PlaceMarks         (drive);
        outLanes.push_back (std::move (drive.lane));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLanes::GetEnd
//
////////////////////////////////////////////////////////////////////////////////

size_t DiskLanes::GetEnd (const Rows & rows, uint64_t before)
{
    return (size_t) std::distance (rows.begin(), std::ranges::partition_point (rows, [before] (const DiskLogRow & row) { return row.position < before; }));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLanes::GetKey
//
////////////////////////////////////////////////////////////////////////////////

DiskLanes::Key DiskLanes::GetKey (const Disk2Event & event)
{
    constexpr int       kFloppy525 = 0;
    constexpr int       kFloppy35  = 1;
    constexpr int       kBlock     = 2;
    DiskLogText::Drive  drive      = DiskLogText::FindDrive (event);



    if (drive.type == Disk2EventType::BlockDrive)
    {
        return { kBlock + (int) drive.kind, event.slot, drive.unit };
    }

    return { (drive.type == Disk2EventType::Floppy35) ? kFloppy35 : kFloppy525, event.slot, std::max (drive.unit, 0) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLanes::GetPlace
//
//  A quarter track, a track of a 3.5-inch disk, or a block.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> DiskLanes::GetPlace (const Disk2Event & event)
{
    constexpr int  kQuarters = 4;
    int            track     = -1;



    switch (event.type)
    {
        case Disk2EventType::HeadStep:
            return event.payload.step.newQt;

        case Disk2EventType::HeadBump:
        case Disk2EventType::ReadStall:
            return event.payload.bump.atQt;

        case Disk2EventType::AddrMark:
        case Disk2EventType::AddrChecksumError:
        case Disk2EventType::DataCutOff:
            track = event.payload.addrMark.track;
            break;

        case Disk2EventType::DataRead:
        case Disk2EventType::DataWrite:
        case Disk2EventType::DataChecksumError:
        case Disk2EventType::DataNoAddress:
            track = event.payload.dataMark.track;
            break;

        case Disk2EventType::Floppy35:
            return event.payload.floppy35.track;

        case Disk2EventType::BlockDrive:
            if (event.payload.block.op == BlockDeviceOp::Read || event.payload.block.op == BlockDeviceOp::Write || event.payload.block.op == BlockDeviceOp::Seek)
            {
                return (int) event.payload.block.block;
            }

            break;

        default:
            break;
    }

    return (track >= 0) ? std::optional<int> (track * kQuarters) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLanes::FindDrives
//
//  Each drive in the log, with the height of its lane. The head is at the first
//  place known until the log has another.
//
////////////////////////////////////////////////////////////////////////////////

DiskLanes::Drives DiskLanes::FindDrives (const Rows & rows, size_t end)
{
    constexpr int  kQuarterTracks = 35 * 4;
    constexpr int  kTracks35      = 80;
    Drives         drives;
    uint64_t       start          = 0;
    bool           isStarted      = false;



    for (size_t i = 0; i < end; i++)
    {
        const Disk2Event    & event = rows[i].event;
        std::optional<int>    place;

        if (rows[i].kind != DebugLogRowKind::Event)
        {
            continue;
        }

        if (!isStarted)
        {
            start     = event.cycle;
            isStarted = true;
        }

        Drive  & drive = drives[GetKey (event)];

        if (drive.lane.name.empty())
        {
            Disk2EventType  type = DiskLogText::FindDrive (event).type;

            drive.hasMotor       = type != Disk2EventType::BlockDrive;
            drive.slot           = event.slot;
            drive.start          = start;
            drive.lane.name      = DiskLogText::GetDrive (event);
            drive.lane.restLevel = 0;
            drive.lane.argb      = kIdleArgb;
            drive.lane.restNote  = drive.hasMotor ? L"motor off" : L"idle";
            drive.lane.maxLevel  = !drive.hasMotor ? 1 : (type == Disk2EventType::Floppy35) ? kTracks35 : kQuarterTracks;
        }

        place = GetPlace (event);

        if (place.has_value())
        {
            drive.place         = (drive.place < 0) ? *place : drive.place;
            drive.lane.maxLevel = std::max (drive.lane.maxLevel, *place + 1);
        }
    }

    for (auto & [key, drive] : drives)
    {
        drive.floor         = std::max (1, drive.lane.maxLevel / kFloorPart);
        drive.lane.maxLevel = drive.floor + drive.lane.maxLevel - 1;
    }

    SetNames (drives);

    return drives;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLanes::SetNames
//
//  When two drives have the same name, the name of each lane has the slot too.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLanes::SetNames (Drives & drives)
{
    std::map<std::wstring, int>  counts;



    for (const auto & [key, drive] : drives)
    {
        counts[drive.lane.name]++;
    }

    for (auto & [key, drive] : drives)
    {
        if (counts[drive.lane.name] > 1)
        {
            drive.lane.name = std::format (L"S{} {}", drive.slot, drive.lane.name);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLanes::AddEvent
//
//  Selecting the other drive of a card with its motor on turns that drive's
//  motor on and the first one's off.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLanes::AddEvent (const DiskLogRow & row, Range range, Drives & drives, Drive & drive)
{
    const Disk2Event   & event = row.event;
    std::optional<int>   place = GetPlace (event);
    Drives::iterator     other;



    AddMark (row, range, drive);

    switch (event.type)
    {
        case Disk2EventType::MotorEngaged:
            AddMotor (event.cycle, true, range, drive);
            return;

        case Disk2EventType::MotorDisengaged:
            AddMotor (event.cycle, false, range, drive);
            return;

        case Disk2EventType::DriveSelect:
            other = drives.find ({ 0, event.slot, 1 - event.drive });

            if (other != drives.end() && other->second.isOn)
            {
                AddMotor (event.cycle, false, range, other->second);
                AddMotor (event.cycle, true,  range, drive);
            }

            return;

        case Disk2EventType::DataRead:
        case Disk2EventType::DataWrite:
            AddTransfer (event, event.type == Disk2EventType::DataWrite, range, drive);
            return;

        case Disk2EventType::Floppy35:
            switch (event.payload.floppy35.op)
            {
                case Floppy35Op::MotorOn:   AddMotor    (event.cycle, true,  range, drive); return;
                case Floppy35Op::MotorOff:  AddMotor    (event.cycle, false, range, drive); return;
                case Floppy35Op::DataRead:  AddTransfer (event, false, range, drive);       return;
                case Floppy35Op::DataWrite: AddTransfer (event, true,  range, drive);       return;
                default:                                                                    break;
            }

            break;

        case Disk2EventType::BlockDrive:
            if (event.payload.block.op == BlockDeviceOp::Read || event.payload.block.op == BlockDeviceOp::Write)
            {
                AddTransfer (event, event.payload.block.op == BlockDeviceOp::Write, range, drive);
            }

            return;

        default:
            break;
    }

    if (place.has_value() && *place != drive.place)
    {
        AddHead (event.cycle, range, drive);
        drive.place = *place;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLanes::AddMotor
//
//  A motor turned off that the log didn't have on was on since the log's start.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLanes::AddMotor (uint64_t cycle, bool isOn, Range range, Drive & drive)
{
    if (!isOn)
    {
        drive.reach = (drive.isOn || drive.reach > 0) ? drive.reach : drive.start;

        if (drive.isOn || drive.reach == drive.start)
        {
            AddHead (cycle, range, drive);
        }
    }

    drive.reach = drive.isOn ? drive.reach : cycle;
    drive.isOn  = isOn;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLanes::AddHead
//
//  The motor on, with neither a read nor a write, up to a cycle.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLanes::AddHead (uint64_t cycle, Range range, Drive & drive)
{
    int  place = drive.place;



    if (cycle <= drive.reach)
    {
        return;
    }

    AddSegment ({ .first = drive.reach, .last = cycle, .level = GetLevel (drive, place), .argb = kMotorArgb }, range, [&drive, place]
    {
        bool  is35 = drive.lane.name.contains (L"3.5");

        return (place < 0) ? std::wstring (L"motor on")
             : is35        ? std::format (L"motor on, track {}", place)
                           : L"motor on, track " + TextEncoding::NarrowToWide (DiskImage::FormatQuarterTrack (place));
    }, drive.lane);

    drive.reach = cycle;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLanes::AddTransfer
//
//  A floppy drive's sector ends at its event. A hard disk's blocks are a mark at
//  its event.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLanes::AddTransfer (const Disk2Event & event, bool isWrite, Range range, Drive & drive)
{
    uint64_t      step  = (range.second - range.first) / kStepsAcross;
    uint64_t      from  = event.cycle;
    uint64_t      to    = event.cycle + std::max<uint64_t> (1, (range.second - range.first) / kMarksAcross);
    int           place = GetPlace (event).value_or (drive.place);
    CommSegment   segment;



    if (drive.hasMotor)
    {
        if (!drive.isOn)
        {
            drive.reach = (drive.reach > 0) ? event.cycle - std::min (event.cycle, kSectorCycles) : drive.start;
            drive.isOn  = true;
        }

        from = std::max (drive.reach, event.cycle - std::min (event.cycle, kSectorCycles));
        from = (from - drive.reach < step) ? drive.reach : from;
        to   = event.cycle;

        AddHead (from, range, drive);
        drive.reach = std::max (drive.reach, to);
    }

    segment     = { .first = from, .last = to, .level = GetLevel (drive, place), .argb = isWrite ? kWriteArgb : kReadArgb };
    drive.place = place;

    AddSegment (segment, range, [&event, isWrite] { return (isWrite ? L"writing " : L"reading ") + GetPlaceText (event); }, drive.lane);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLanes::GetPlaceText
//
//  "track 17, sector 3" or "blocks 5-8".
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLanes::GetPlaceText (const Disk2Event & event)
{
    std::wstring  text = DiskLogText::GetLocation (event);



    if (!text.empty())
    {
        text[0] = (wchar_t) towlower (text[0]);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLanes::AddSegment
//
//  A segment that begins in the one before it ends that one. Those of one color
//  in a small part of the graph are one, so a long time in the graph has few of
//  them.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLanes::AddSegment (const CommSegment & segment, Range range, const std::function<std::wstring()> & getNote, CommLane & lane)
{
    uint64_t       step   = (range.second - range.first) / kStepsAcross;
    CommSegment    added  = segment;
    CommSegment  * back   = lane.segments.empty() ? nullptr : &lane.segments.back();
    bool           isNear = false;



    if (segment.first >= segment.last || segment.last <= range.first || segment.first >= range.second)
    {
        return;
    }

    if (back != nullptr && back->argb == segment.argb)
    {
        isNear = segment.last - back->first <= step || (back->level == segment.level && segment.first <= back->last && step > kSectorCycles);

        if (isNear)
        {
            back->last = std::max (back->last, segment.last);
            return;
        }
    }

    if (back != nullptr && back->last > segment.first)
    {
        back->last = std::max (back->first, segment.first);

        if (back->last == back->first)
        {
            added.argb = (back->argb == kWriteArgb) ? kWriteArgb : added.argb;
            lane.segments.pop_back();
        }
    }

    added.note = getNote();
    lane.segments.push_back (std::move (added));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLanes::GetMarkArgb
//
//  0 for an event without a mark.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DiskLanes::GetMarkArgb (const Disk2Event & event)
{
    DiskLogPane::Severity  severity = DiskLogPane::GetSeverityOf (event);



    if (event.type == Disk2EventType::FileChanged)
    {
        return kChangedArgb;
    }

    if (severity != DiskLogPane::kInfo)
    {
        return (severity == DiskLogPane::kError) ? kErrorArgb : kWarningArgb;
    }

    return (DiskLogPane::GetKindOf (event) == DiskLogPane::kDoor) ? kDiskArgb : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLanes::AddMark
//
//  Marks closer together than a mark's width are one, with the note of each that
//  is different.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLanes::AddMark (const DiskLogRow & row, Range range, Drive & drive)
{
    uint32_t       argb  = GetMarkArgb (row.event);
    uint64_t       width = std::max<uint64_t> (1, (range.second - range.first) / kMarksAcross);
    std::wstring   place = GetPlaceText (row.event);
    std::wstring   note;
    CommSegment  * back  = drive.marks.empty() ? nullptr : &drive.marks.back();



    if (argb == 0 || row.event.cycle + width <= range.first || row.event.cycle >= range.second)
    {
        return;
    }

    note    = DiskLogText::GetEventLabel (row.event);
    note[0] = (wchar_t) towlower (note[0]);
    note   += place.empty() ? std::wstring() : L", " + place;

    if (DiskLogText::HasFilePath (row.event) && row.data != nullptr && !row.data->empty())
    {
        note += L": " + DiskLogText::GetDetail (row.event, row.data.get());
    }

    if (back == nullptr || row.event.cycle >= back->last)
    {
        drive.marks.push_back ({ row.event.cycle, row.event.cycle + width, drive.lane.maxLevel, note, argb });
        return;
    }

    if (!back->note.contains (note))
    {
        back->note += L"; " + note;
        back->argb  = (back->argb == kErrorArgb) ? kErrorArgb : argb;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLanes::PlaceMarks
//
//  The marks over the lane's other segments.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLanes::PlaceMarks (Drive & drive)
{
    std::vector<CommSegment>  merged;
    size_t                    next   = 0;
    size_t                    placed = 0;



    if (drive.marks.empty())
    {
        return;
    }

    for (CommSegment & segment : drive.lane.segments)
    {
        while (next < drive.marks.size() && drive.marks[next].first < segment.last)
        {
            const CommSegment  & mark = drive.marks[next];

            if (segment.first < mark.first)
            {
                merged.push_back (segment);
                merged.back().last = mark.first;
            }

            if (placed == next)
            {
                merged.push_back (mark);
                placed++;
            }

            segment.first = std::max (segment.first, mark.last);

            if (segment.first >= segment.last)
            {
                break;
            }

            next++;
        }

        if (segment.first < segment.last)
        {
            merged.push_back (std::move (segment));
        }
    }

    for (; placed < drive.marks.size(); placed++)
    {
        merged.push_back (drive.marks[placed]);
    }

    drive.lane.segments = std::move (merged);
}
