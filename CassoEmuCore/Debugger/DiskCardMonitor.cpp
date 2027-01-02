#include "Pch.h"

#include "Debugger/BreakpointTable.h"
#include "Debugger/DiskCardContext.h"
#include "Debugger/DiskCardMonitor.h"
#include "Debugger/DiskLogicalMap.h"





static constexpr int  kQuartersPerTrack = 4;
static constexpr int  kHalfTrackOffset  = 2;
static constexpr int  kEpilogueNibbles  = 3;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::Refresh
//
//  One tracker per mark set the enabled entries use; the listener attached
//  while any of them is enabled. A change of either primes the trackers.
//
////////////////////////////////////////////////////////////////////////////////

void DiskCardMonitor::Refresh()
{
    std::vector<DiskFieldTracker::Marks>  sets;
    std::vector<DiskFieldTracker::Marks>  current;
    bool                                  isArmed = false;
    DebugDiskState                        state;



    for (const Breakpoint & entry : m_table.GetAll())
    {
        DiskFieldTracker::Marks  marks   = entry.disk.has_value() ? GetMarks (*entry.disk) : DiskFieldTracker::Marks();
        bool                     isEvent = entry.enabled && entry.kind == BreakpointKind::Disk && !entry.IsDiskCall();



        isArmed = isArmed || isEvent;

        if (isEvent && std::find (sets.begin(), sets.end(), marks) == sets.end())
        {
            sets.push_back (marks);
        }
    }

    for (const DiskFieldTracker & tracker : m_trackers)
    {
        current.push_back (tracker.GetMarks());
    }

    if (sets != current)
    {
        m_trackers.clear();

        for (const DiskFieldTracker::Marks & marks : sets)
        {
            m_trackers.emplace_back (marks);
        }
    }

    if (!m_isReplay)
    {
        m_target.SetDiskEventSink (m_bay, isArmed ? this : nullptr);
    }

    m_selectedDrive = m_target.TryGetDiskState (m_bay, state) ? state.selectedDrive : 0;
    m_slot          = state.slot;

    if (isArmed && (!m_isArmed || sets != current))
    {
        Prime();
    }

    m_isArmed = isArmed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::Prime
//
////////////////////////////////////////////////////////////////////////////////

void DiskCardMonitor::Prime()
{
    const Disk2NibbleRecord  * record = m_target.GetDiskRecord (m_bay);



    m_events.clear();
    m_isBlockReported = false;
    m_recordSeen      = (record != nullptr) ? record->GetCount() : 0;
    m_lastCycle       = m_target.GetCycleCount();

    for (DiskFieldTracker & tracker : m_trackers)
    {
        if (record != nullptr)
        {
            tracker.Prime (*record);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::Poll
//
//  The events the last instruction made, the blocked writes and the fields
//  the record completed, each tested against every enabled disk entry. An
//  instruction that made no event or nibble costs two tests: most
//  instructions are such.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskCardMonitor::Poll (const IDebugExpressionContext & context)
{
    const Disk2NibbleRecord  * record  = nullptr;
    uint64_t                   cycle   = 0;
    bool                       isJump  = false;
    bool                       isQuiet = false;



    if (!m_isArmed)
    {
        return m_report.has_value();
    }

    record  = m_target.GetDiskRecord (m_bay);
    cycle   = m_target.GetCycleCount();
    isJump  = cycle < m_lastCycle || cycle - m_lastCycle > kMaxStepCycles;
    isQuiet = m_events.empty() && (record == nullptr || record->GetCount() == m_recordSeen);

    if (isJump)
    {
        Prime();
    }

    m_lastCycle = cycle;

    if (!isQuiet || isJump)
    {
        TestEvents (context, record);
    }

    return m_report.has_value();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::TestEvents
//
//  Tests the disk events and nibbles since the last poll against the
//  breakpoints. Few instructions make one, so the locals are here and not in
//  Poll, which runs before every instruction.
//
////////////////////////////////////////////////////////////////////////////////

void DiskCardMonitor::TestEvents (const IDebugExpressionContext & context, const Disk2NibbleRecord * record)
{
    std::vector<Candidate>         candidates;
    std::vector<DiskFieldEvent>    fields;
    DebugDiskState                 state;
    int                            hitId  = -1;
    std::optional<int32_t>         value;
    DiskCardContext                values (context, m_target, m_bay);



    m_target.TryGetDiskState (m_bay, state);

    if (record != nullptr)
    {
        FindBlockedWrites (*record);
    }

    for (Event & event : m_events)
    {
        event.quarterTrack = (event.kind == DiskEvent::WriteMode) ? state.quarterTrack[event.drive] : event.quarterTrack;
        candidates.push_back ({ event, std::nullopt, 0 });
    }

    m_events.clear();

    for (size_t set = 0; record != nullptr && set < m_trackers.size(); set++)
    {
        fields.clear();
        m_trackers[set].Feed (*record, fields);

        for (DiskFieldEvent & field : fields)
        {
            Candidate  candidate { std::nullopt, field, set };



            candidate.field->isWrongTrack = field.kind == DiskFieldEventKind::AddressField && field.track != state.quarterTrack[field.drive] / kQuartersPerTrack;
            NoteVisit (candidate);
            candidates.push_back (candidate);
        }
    }

    for (const Candidate & candidate : candidates)
    {
        auto  isMatch = [&] (const Breakpoint & entry) { return IsMatch (entry, candidate); };
        bool  isStop  = m_isReplay ? m_table.IsDiskStop (isMatch, values) : m_table.TryMatchDisk (isMatch, values, hitId, value);



        if (isStop && !m_report.has_value() && m_isReplay)
        {
            m_report = DiskReport();
        }

        if (isStop && !m_report.has_value())
        {
            MakeReport (hitId, candidate, state);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::FindBlockedWrites
//
//  The first latch load write protection dropped in each stretch of write
//  mode.
//
////////////////////////////////////////////////////////////////////////////////

void DiskCardMonitor::FindBlockedWrites (const Disk2NibbleRecord & record)
{
    constexpr Byte  kBlocked = Disk2NibbleRecord::kWritten | Disk2NibbleRecord::kDropped;
    uint64_t        index    = std::max (m_recordSeen, record.GetCount() - record.GetSize());



    for (; index < record.GetCount(); index++)
    {
        const Disk2NibbleRecord::Entry  & entry     = record.GetEntry (index);
        bool                              isBlocked = (entry.flags & kBlocked) == kBlocked && !m_isBlockReported;
        Event                             event;



        if (isBlocked)
        {
            event.kind        = DiskEvent::WriteBlocked;
            event.drive       = Disk2NibbleRecord::GetDrive (entry.flags);
            event.instruction = entry.address;
            m_events.push_back (event);
            m_isBlockReported = true;
        }
    }

    m_recordSeen = record.GetCount();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::IsMatch
//
//  An RWTS or driver entry stops before its routine, never on an event.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskCardMonitor::IsMatch (const Breakpoint & entry, const Candidate & candidate) const
{
    bool  isEventEntry = entry.disk.has_value() && !entry.IsDiskCall();



    return isEventEntry && (candidate.field.has_value() ? IsFieldMatch (*entry.disk, candidate)
                                                        : IsEventMatch (*entry.disk, *candidate.event));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::IsFieldMatch
//
//  A field matches only the entries whose marks its tracker follows. A
//  sector read counts a data field the search passed over only with PASSED
//  (the read test, FR-145).
//
////////////////////////////////////////////////////////////////////////////////

bool DiskCardMonitor::IsFieldMatch (const DiskBreakSpec & spec, const Candidate & candidate) const
{
    const DiskFieldEvent  & field    = *candidate.field;
    int                     track    = 0;
    int                     first    = -1;
    int                     second   = -1;
    bool                    isRead   = field.kind == DiskFieldEventKind::DataChecksum && (spec.isPassed || !field.isPassed);
    bool                    isWrite  = field.kind == DiskFieldEventKind::WritePrologue;
    bool                    isData   = (spec.access != DiskSectorAccess::Written && isRead) || (spec.access != DiskSectorAccess::Read && isWrite);
    uint16_t                done     = 0;
    bool                    isSet    = FindMarkSet (spec) == candidate.markSet && IsDrive (spec, field.drive);
    bool                    isPlace  = (!spec.track.has_value() || *spec.track == field.track) && (!spec.sector.has_value() || *spec.sector == field.sector);
    bool                    isVolume = !spec.volume.has_value() || *spec.volume == field.volume;
    bool                    isBadSum = field.storedChecksum != field.expectedChecksum;



    switch (spec.event)
    {
    case DiskEvent::SectorRead:
        return isSet && isPlace && field.kind == DiskFieldEventKind::DataChecksum && (spec.isPassed || !field.isPassed);

    case DiskEvent::AddressField:
        return isSet && isPlace && isVolume && field.kind == DiskFieldEventKind::AddressField &&
               (!spec.isBadChecksum || isBadSum) && (!spec.isWrongTrack || field.isWrongTrack);

    case DiskEvent::WritePrologue:
        return isSet && isPlace && field.kind == DiskFieldEventKind::WritePrologue;

    case DiskEvent::DosSector:
        return isSet && isData && (!spec.track.has_value() || *spec.track == field.track) &&
               spec.sector.has_value() && field.sector == DiskLogicalMap::GetDosPhysical (*spec.sector);

    //  A block stops once both its sectors are read, or written, during one
    //  visit to its track, on the second of them.
    case DiskEvent::ProDosBlock:
        DiskLogicalMap::GetBlockPhysical (spec.block.value_or (0), track, first, second);

        done = isWrite ? candidate.writeMask : (spec.isPassed ? candidate.anyMask : candidate.readMask);

        return isSet && isData && field.track == track && (field.sector == first || field.sector == second) &&
               (done & ((1 << first) | (1 << second))) == ((1 << first) | (1 << second));

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::NoteVisit
//
//  A data field on another track than the drive's visit starts a new visit.
//
////////////////////////////////////////////////////////////////////////////////

void DiskCardMonitor::NoteVisit (Candidate & candidate)
{
    const DiskFieldEvent  & field = *candidate.field;
    Visit                 & visit = m_visits[field.drive];
    uint16_t                bit   = static_cast<uint16_t> (1 << (field.sector & 0x0F));



    if (field.kind == DiskFieldEventKind::DataChecksum)
    {
        visit          = (visit.track == field.track) ? visit : Visit { field.track, 0, 0, 0 };
        visit.anyMask  = static_cast<uint16_t> (visit.anyMask | bit);
        visit.readMask = static_cast<uint16_t> (visit.readMask | (field.isPassed ? 0 : bit));
    }

    if (field.kind == DiskFieldEventKind::WritePrologue)
    {
        visit           = (visit.track == field.track) ? visit : Visit { field.track, 0, 0, 0 };
        visit.writeMask = static_cast<uint16_t> (visit.writeMask | bit);
    }

    candidate.readMask  = visit.readMask;
    candidate.anyMask   = visit.anyMask;
    candidate.writeMask = visit.writeMask;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::IsEventMatch
//
////////////////////////////////////////////////////////////////////////////////

bool DiskCardMonitor::IsEventMatch (const DiskBreakSpec & spec, const Event & event) const
{
    bool  isDrive = IsDrive (spec, event.drive) && event.kind == spec.event;
    bool  isMotor = event.motor.has_value() &&
                    (spec.motor == DiskMotorFilter::Any                                        ||
                     (spec.motor == DiskMotorFilter::On      && *event.motor == DiskMotorEvent::On)  ||
                     (spec.motor == DiskMotorFilter::Off     && *event.motor == DiskMotorEvent::Off) ||
                     (spec.motor == DiskMotorFilter::Stopped && *event.motor == DiskMotorEvent::Stopped));



    switch (spec.event)
    {
    case DiskEvent::Head:          return isDrive && (!event.isBump || spec.isBump) && IsPosition (spec, event.quarterTrack);
    case DiskEvent::WriteMode:     return isDrive && IsPosition (spec, event.quarterTrack);
    case DiskEvent::WriteBlocked:  return isDrive;
    case DiskEvent::Motor:         return isDrive && isMotor;
    case DiskEvent::DriveSelect:   return isDrive && (spec.isEvery || event.isChange);
    case DiskEvent::Inserted:      return isDrive;
    case DiskEvent::Ejected:       return isDrive;
    default:                       return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::MakeReport
//
////////////////////////////////////////////////////////////////////////////////

void DiskCardMonitor::MakeReport (int id, const Candidate & candidate, const DebugDiskState & state)
{
    DiskReport         report;
    Breakpoint         entry;
    std::vector<Byte>  epilogue;
    bool               isRandom = false;



    m_table.TryFind (id, entry);

    report.breakpointId = id;
    report.event        = entry.disk.has_value() ? entry.disk->event : DiskEvent::SectorRead;
    report.slot         = state.slot;
    report.isSecondCard = m_bay != IDebugTarget::kMainDiskBay;
    report.drive        = candidate.field.has_value() ? candidate.field->drive : candidate.event->drive;
    report.quarterTrack = state.quarterTrack[report.drive];
    report.isMotorOn    = state.isMotorOn;
    report.isProtected  = state.isProtected[report.drive];
    report.phases       = state.phases;
    report.imageName    = state.imageName[report.drive];

    if (candidate.event.has_value())
    {
        report.quarterTrack         = (candidate.event->kind == DiskEvent::Head) ? candidate.event->quarterTrack : report.quarterTrack;
        report.previousQuarterTrack = candidate.event->previousQt;
        report.isBump               = candidate.event->isBump;
        report.motorEvent           = candidate.event->motor;
        report.instruction          = candidate.event->instruction;
        report.previousDrive        = candidate.event->previousDrive;
    }

    if (candidate.field.has_value())
    {
        report.field       = candidate.field;
        report.instruction = candidate.field->lastInstruction;
    }

    if (report.event == DiskEvent::DosSector && entry.disk->sector.has_value())
    {
        report.logicalSector   = entry.disk->sector;
        report.physicalSectors = { (Byte) DiskLogicalMap::GetDosPhysical (*entry.disk->sector) };
        report.order           = DiskSectorOrder::Dos33;
    }

    if (report.event == DiskEvent::ProDosBlock && entry.disk->block.has_value())
    {
        int  track  = 0;
        int  first  = 0;
        int  second = 0;



        DiskLogicalMap::GetBlockPhysical (*entry.disk->block, track, first, second);
        report.block           = entry.disk->block;
        report.physicalSectors = { (Byte) first, (Byte) second };
        report.order           = DiskSectorOrder::ProDos;
    }

    if (report.event == DiskEvent::SectorRead && m_target.PeekDiskNibbles (m_bay, report.drive, kEpilogueNibbles, epilogue, isRandom))
    {
        std::copy_n (epilogue.begin(), std::min (epilogue.size(), report.epilogue.size()), report.epilogue.begin());
        report.isEpilogueRandom = isRandom;
    }

    m_report = report;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::Queue
//
//  Each controller event is queued with the instruction making it, which
//  Poll tests at the next instruction boundary.
//
////////////////////////////////////////////////////////////////////////////////

void DiskCardMonitor::Queue (Event event)
{
    event.instruction = m_target.GetInstructionAddress();
    m_events.push_back (event);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::OnMotorCommandOn
//
////////////////////////////////////////////////////////////////////////////////

void DiskCardMonitor::OnMotorCommandOn()
{
    Queue ({ DiskEvent::Motor, m_selectedDrive, 0, 0, false, true, 0, DiskMotorEvent::On });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::OnMotorCommandOff
//
////////////////////////////////////////////////////////////////////////////////

void DiskCardMonitor::OnMotorCommandOff()
{
    Queue ({ DiskEvent::Motor, m_selectedDrive, 0, 0, false, true, 0, DiskMotorEvent::Off });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::OnMotorDisengaged
//
////////////////////////////////////////////////////////////////////////////////

void DiskCardMonitor::OnMotorDisengaged()
{
    Queue ({ DiskEvent::Motor, m_selectedDrive, 0, 0, false, true, 0, DiskMotorEvent::Stopped });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::OnHeadStep
//
////////////////////////////////////////////////////////////////////////////////

void DiskCardMonitor::OnHeadStep (int prevQt, int newQt)
{
    Queue ({ DiskEvent::Head, m_selectedDrive, newQt, prevQt });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::OnHeadBump
//
////////////////////////////////////////////////////////////////////////////////

void DiskCardMonitor::OnHeadBump (int atQt)
{
    Queue ({ DiskEvent::Head, m_selectedDrive, atQt, atQt, true });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::OnWriteMode
//
////////////////////////////////////////////////////////////////////////////////

void DiskCardMonitor::OnWriteMode (int drive, bool isOn)
{
    m_isBlockReported = false;

    if (isOn)
    {
        Queue ({ DiskEvent::WriteMode, drive });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::OnDriveSelect
//
////////////////////////////////////////////////////////////////////////////////

void DiskCardMonitor::OnDriveSelect (int drive)
{
    Queue ({ DiskEvent::DriveSelect, drive, 0, 0, false, drive != m_selectedDrive, m_selectedDrive });
    m_selectedDrive = drive;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::OnDiskInserted
//
//  While the machine is paused a disk change stops nothing: each disk entry
//  on it is reported in a line instead. OnDiskEjected does the same.
//
////////////////////////////////////////////////////////////////////////////////

void DiskCardMonitor::OnDiskInserted (int drive)
{
    if (m_isPaused)
    {
        ReportWhilePaused (DiskEvent::Inserted, drive, "inserted in");
    }
    else
    {
        Queue ({ DiskEvent::Inserted, drive });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::OnDiskEjected
//
////////////////////////////////////////////////////////////////////////////////

void DiskCardMonitor::OnDiskEjected (int drive)
{
    if (m_isPaused)
    {
        ReportWhilePaused (DiskEvent::Ejected, drive, "ejected from");
    }
    else
    {
        Queue ({ DiskEvent::Ejected, drive });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::ReportWhilePaused
//
//  A line for each enabled entry the disk change matches.
//
////////////////////////////////////////////////////////////////////////////////

void DiskCardMonitor::ReportWhilePaused (DiskEvent event, int drive, const char * change)
{
    DebugDiskState  state;
    bool            hasState = m_target.TryGetDiskState (m_bay, state);
    bool            isSecond = hasState && m_bay != IDebugTarget::kMainDiskBay;
    std::string     where    = isSecond ? std::format ("slot {} drive {}", state.slot, drive + 1) : std::format ("drive {}", drive + 1);



    for (const Breakpoint & entry : m_table.GetAll())
    {
        if (m_notice && entry.enabled && entry.disk.has_value() && IsEventMatch (*entry.disk, { event, drive }))
        {
            m_notice (std::format ("Disk breakpoint #{}: disk {} {} while the machine was paused", entry.id, change, where));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::GetMarks
//
//  The tracker an entry's fields come from: the entry's marks, or the standard
//  ones. With the standard address marks each field's prologue sets its
//  length, so the format is part of the set only with custom ones.
//
////////////////////////////////////////////////////////////////////////////////

DiskFieldTracker::Marks DiskCardMonitor::GetMarks (const DiskBreakSpec & spec)
{
    DiskFieldTracker::Marks  marks;



    marks.address = spec.addressMarks;
    marks.data    = spec.dataMarks;
    marks.format  = spec.addressMarks.has_value() ? spec.format : DiskFieldKind::Sixteen;
    return marks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::FindMarkSet
//
////////////////////////////////////////////////////////////////////////////////

size_t DiskCardMonitor::FindMarkSet (const DiskBreakSpec & spec) const
{
    DiskFieldTracker::Marks  marks = GetMarks (spec);
    size_t                   found = SIZE_MAX;



    for (size_t set = 0; set < m_trackers.size() && found == SIZE_MAX; set++)
    {
        found = (m_trackers[set].GetMarks() == marks) ? set : found;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::IsDrive
//
//  With a slot the entry is for that slot's card, and without one a drive is
//  the main card's.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskCardMonitor::IsDrive (const DiskBreakSpec & spec, int drive) const
{
    int   wanted   = DiskBreakSpec::GetDriveNumber (spec.drive) - 1;
    bool  isEither = spec.drive == DiskDriveFilter::Either;
    bool  isCard   = spec.slot.has_value() ? *spec.slot == m_slot : (isEither || m_bay == IDebugTarget::kMainDiskBay);



    return isCard && (isEither || drive == wanted);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardMonitor::IsPosition
//
//  A T range matches only whole-track positions in it; HALF matches the
//  half tracks.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskCardMonitor::IsPosition (const DiskBreakSpec & spec, int quarterTrack)
{
    bool  isInRange = quarterTrack >= spec.qtFirst && quarterTrack <= spec.qtLast && (!spec.isWholeTracks || quarterTrack % kQuartersPerTrack == 0);



    switch (spec.head)
    {
    case DiskHeadFilter::Range:  return isInRange;
    case DiskHeadFilter::Half:   return quarterTrack % kQuartersPerTrack == kHalfTrackOffset;
    default:                     return true;
    }
}
