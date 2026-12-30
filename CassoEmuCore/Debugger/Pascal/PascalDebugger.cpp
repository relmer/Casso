#include "Pch.h"

#include "Debugger/Pascal/PascalDebugger.h"

#include "Debugger/AppleWinText.h"
#include "Debugger/BreakpointTable.h"
#include "Debugger/IDebugTarget.h"
#include "Debugger/Pascal/PascalSegmentTable.h"
#include "Debugger/Reply.h"
#include "PCodeDisassembler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::PascalDebugger
//
////////////////////////////////////////////////////////////////////////////////

PascalDebugger::PascalDebugger (IDebugTarget & target, BreakpointTable & table) :
    m_target  (target),
    m_table   (table),
    m_memory  (target),
    m_monitor (table, m_memory)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::Refresh
//
////////////////////////////////////////////////////////////////////////////////

bool PascalDebugger::Refresh()
{
    bool  isRunning = GetMachine().Update (true);



    if (isRunning)
    {
        m_files.Update (m_target);
        MatchSources (isRunning);
    }

    return isRunning;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::OnReset
//
////////////////////////////////////////////////////////////////////////////////

void PascalDebugger::OnReset()
{
    GetMachine().Clear();
    m_monitor.EndStep();
    m_monitor.ClearStop();
    m_monitor.Rebase();
    m_backStep.reset();
    m_isUnrecognizedTaken = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::TakeUnrecognized
//
////////////////////////////////////////////////////////////////////////////////

bool PascalDebugger::TakeUnrecognized()
{
    bool  isTaken = !m_isUnrecognizedTaken && GetMachine().IsUnrecognized();



    m_isUnrecognizedTaken = m_isUnrecognizedTaken || isTaken;
    return isTaken;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::GetSegmentName
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalDebugger::GetSegmentName (int number, const std::string & hash) const
{
    const PascalCodeImage    * file    = m_files.FindSegment (number, hash);
    const PascalCodeSegment  * segment = (file != nullptr) ? file->FindSegment (number) : nullptr;



    if (segment != nullptr && !segment->name.empty())
    {
        return segment->name;
    }

    for (const std::shared_ptr<const PascalSource> & source : *m_sources.GetAll())
    {
        auto  found = source->segments.find (hash);



        if (found != source->segments.end())
        {
            return found->second;
        }
    }

    return std::format ("segment {}", number);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::GetProcedureName
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalDebugger::GetProcedureName (const PascalPosition & position) const
{
    for (const std::shared_ptr<const PascalSource> & source : *m_sources.GetAll())
    {
        std::string  identifier = source->FindProcedure (position);



        if (!identifier.empty())
        {
            return identifier;
        }
    }

    return std::format ("procedure {}", position.procedure);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::LoadListing
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PascalDebugger::LoadListing (const std::string & path, const std::string & text, std::string & outError)
{
    HRESULT  hr        = S_OK;
    bool     isRunning = false;



    hr = m_sources.Load (path, text, outError);
    CHR (hr);

    m_matchedKey.clear();
    m_files.Update (m_target);
    isRunning = GetMachine().Update (true);
    MatchSources (isRunning);
    m_monitor.SetSources (m_sources.GetAll());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::UnloadListing
//
////////////////////////////////////////////////////////////////////////////////

void PascalDebugger::UnloadListing (const std::string & path)
{
    m_sources.Unload (path);
    m_monitor.SetSources (m_sources.GetAll());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::MatchSources
//
//  Memory is read only for a listing whose program is on no mounted disk. The
//  line breakpoints are placed again after a change, since a line's code can be
//  at another offset.
//
////////////////////////////////////////////////////////////////////////////////

void PascalDebugger::MatchSources (bool isRunning)
{
    std::vector<PascalLoadedSegment>        loaded;
    std::vector<const PascalCodeSegment *>  inMemory;
    std::string                             key;
    std::string                             error;



    if (m_sources.GetListings().empty())
    {
        return;
    }

    if (isRunning && m_sources.HasUnmatched())
    {
        PascalSegmentTable::Read (GetMachine(), loaded);
    }

    for (const PascalCodeImage & file : m_files.GetFiles())
    {
        key += file.GetId().hash + "/";
    }

    for (const PascalLoadedSegment & segment : loaded)
    {
        inMemory.push_back (&segment.code);
        key += segment.code.hash + ".";
    }

    if (key == m_matchedKey)
    {
        return;
    }

    m_matchedKey = key;

    if (!m_sources.Match (m_files, inMemory))
    {
        return;
    }

    m_monitor.SetSources (m_sources.GetAll());

    for (const Breakpoint & entry : std::vector<Breakpoint> (m_table.GetAll().begin(), m_table.GetAll().end()))
    {
        PascalBreakSpec  spec = entry.pascalSpec.value_or (PascalBreakSpec());



        if (spec.kind == PascalBreakSpec::Kind::Line && TryResolveLine (spec, error))
        {
            m_table.SetPascalSpec (entry.id, spec);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::TryResolveLine
//
////////////////////////////////////////////////////////////////////////////////

bool PascalDebugger::TryResolveLine (PascalBreakSpec & ioSpec, std::string & outError) const
{
    std::shared_ptr<const PascalSource>  source = PascalSources::FindFile (*m_sources.GetAll(), ioSpec.file);
    std::optional<PascalLineRange>       range;



    //  A saved breakpoint has its place, with or without the listing.
    if (source == nullptr && ioSpec.hasPosition)
    {
        return true;
    }

    if (source == nullptr)
    {
        outError = std::format ("No Pascal listing {} is loaded. PASCAL LISTING path loads one.", ioSpec.file);
        return false;
    }

    if (source->map.IsEmpty())
    {
        return true;
    }

    range = source->map.FindLine (ioSpec.line);

    if (!range.has_value())
    {
        outError = std::format ("{} has no code at line {} or after it.", source->file, ioSpec.line);
        return false;
    }

    ioSpec.file        = source->file;
    ioSpec.line        = range->line;
    ioSpec.position    = range->first;
    ioSpec.hasPosition = true;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::FillLine
//
////////////////////////////////////////////////////////////////////////////////

void PascalDebugger::FillLine (const PascalPosition & position, std::string & outFile, int & outLine) const
{
    const PascalLineRange  * range  = nullptr;
    const PascalSource     * source = PascalSources::Find (*m_sources.GetAll(), position, &range);



    if (source != nullptr)
    {
        outFile = source->file;
        outLine = range->line;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::FillSegments
//
////////////////////////////////////////////////////////////////////////////////

void PascalDebugger::FillSegments (PascalView & ioView)
{
    std::vector<PascalLoadedSegment>  loaded;



    PascalSegmentTable::Read (GetMachine(), loaded);

    for (PascalLoadedSegment & segment : loaded)
    {
        const PascalCodeImage  * file = m_files.FindSegment (segment.code.number, segment.code.hash);
        PascalSegmentView        view;



        view.number = segment.code.number;
        view.name   = GetSegmentName (view.number, segment.code.hash);
        view.file   = (file != nullptr) ? file->GetId().volume + ":" + file->GetId().file : std::string();
        view.first  = segment.first;
        view.last   = segment.last;
        view.code   = std::make_shared<const PascalCodeSegment> (std::move (segment.code));

        ioView.segments.push_back (std::move (view));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::FillFrames
//
//  The instruction a procedure is at is the one that has the byte at its IPC,
//  or before it for a caller, whose IPC is after the call.
//
////////////////////////////////////////////////////////////////////////////////

void PascalDebugger::FillFrames (PascalView & ioView)
{
    std::vector<PascalFrame>  frames;



    PascalFrameWalker::Walk (GetMachine(), frames);

    for (const PascalFrame & frame : frames)
    {
        const PascalSegmentView  * segment = ioView.FindSegment (frame.location.segment);
        PascalFrameView            view;



        view.frame              = frame;
        view.position.segment   = frame.location.segment;
        view.position.procedure = frame.location.procedure;
        view.position.offset    = frame.location.offset;
        view.segmentName        = std::format ("segment {}", frame.location.segment);

        if (segment != nullptr && segment->last == frame.seg)
        {
            view.position.segmentHash = segment->code->hash;
            view.segmentName          = segment->name;
            view.position.offset      = segment->code->GetInstructionAt (frame.location.procedure, frame.location.offset - (frame.isCaller ? 1 : 0));
        }

        view.procedureName = GetProcedureName (view.position);
        FillLine (view.position, view.file, view.line);
        PascalWatchContext::GetWords (GetMachine(), frame, view.words);
        ioView.frames.push_back (std::move (view));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::FillData
//
////////////////////////////////////////////////////////////////////////////////

void PascalDebugger::FillData (PascalView & ioView)
{
    constexpr size_t                    kSpaceBytes = 0xC000;
    std::shared_ptr<std::vector<Byte>>  data;



    if (!ioView.interpreter.is128K)
    {
        return;
    }

    data = std::make_shared<std::vector<Byte>> (kSpaceBytes);

    if (m_memory.TryPeekDataSpan (0, *data))
    {
        ioView.data = data;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::MakeView
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const PascalView> PascalDebugger::MakeView()
{
    std::shared_ptr<PascalView>  view;



    if (!Refresh())
    {
        return nullptr;
    }

    view              = std::make_shared<PascalView>();
    view->interpreter = GetMachine().GetInterpreter();
    view->isAtFetch   = GetMachine().IsAtFetch();

    GetMachine().TryGetRegisters (view->registers);
    GetMachine().GetStack        (view->stack);
    FillSegments (*view);
    FillFrames   (*view);
    FillData     (*view);

    return view;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::MakeReport
//
////////////////////////////////////////////////////////////////////////////////

std::optional<PascalStopReport> PascalDebugger::MakeReport()
{
    PascalStopReport     report;
    PascalLocation       location;
    PascalRegisters      registers;
    PascalLoadedSegment  segment;



    if (!Refresh() || !GetMachine().TryGetRegisters (registers) || !GetMachine().TryGetLocation (location))
    {
        return std::nullopt;
    }

    report.position.segment   = location.segment;
    report.position.procedure = location.procedure;
    report.position.offset    = location.offset;

    if (PascalSegmentTable::TryRead (GetMachine(), registers.seg, segment))
    {
        report.position.segmentHash = segment.code.hash;
        report.position.offset      = segment.code.GetInstructionAt (location.procedure, location.offset);
    }

    report.segmentName   = GetSegmentName   (location.segment, report.position.segmentHash);
    report.procedureName = GetProcedureName (report.position);
    FillLine (report.position, report.file, report.line);

    return report;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::TryFindSegment
//
////////////////////////////////////////////////////////////////////////////////

bool PascalDebugger::TryFindSegment (const std::string & name, int & outNumber, std::string & outHash)
{
    std::string                         upper = AppleWinText::ToUpper (name);
    std::shared_ptr<const PascalView>   view  = MakeView();



    if (view == nullptr)
    {
        m_files.Update (m_target);
    }

    for (size_t i = 0; view != nullptr && i < view->segments.size(); i++)
    {
        if (view->segments[i].name == upper)
        {
            outNumber = view->segments[i].number;
            outHash   = view->segments[i].code->hash;
            return true;
        }
    }

    for (const PascalCodeImage & file : m_files.GetFiles())
    {
        for (const PascalCodeSegment & segment : file.GetSegments())
        {
            if (segment.name == upper)
            {
                outNumber = segment.number;
                outHash   = segment.hash;
                return true;
            }
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::FindHash
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalDebugger::FindHash (int number)
{
    std::shared_ptr<const PascalView>   view    = MakeView();
    const PascalSegmentView           * segment = (view != nullptr) ? view->FindSegment (number) : nullptr;
    std::set<std::string>               hashes;



    if (segment != nullptr)
    {
        return segment->code->hash;
    }

    if (view == nullptr)
    {
        m_files.Update (m_target);
    }

    for (const PascalCodeImage & file : m_files.GetFiles())
    {
        const PascalCodeSegment  * found = file.FindSegment (number);



        if (found != nullptr)
        {
            hashes.insert (found->hash);
        }
    }

    return (hashes.size() == 1) ? *hashes.begin() : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::FindCode
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const PascalCodeSegment> PascalDebugger::FindCode (int number, const std::string & hash)
{
    std::shared_ptr<const PascalView>   view    = MakeView();
    const PascalSegmentView           * segment = (view != nullptr) ? view->FindSegment (number) : nullptr;



    if (segment != nullptr && (hash.empty() || segment->code->hash == hash))
    {
        return segment->code;
    }

    if (view == nullptr)
    {
        m_files.Update (m_target);
    }

    for (const PascalCodeImage & file : m_files.GetFiles())
    {
        const PascalCodeSegment  * found = file.FindSegment (number);



        if (found != nullptr && (hash.empty() || found->hash == hash))
        {
            return std::make_shared<const PascalCodeSegment> (*found);
        }
    }

    return nullptr;
}
