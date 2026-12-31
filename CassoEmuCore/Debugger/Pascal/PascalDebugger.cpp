#include "Pch.h"

#include "Debugger/Pascal/PascalDebugger.h"
#include "Debugger/Pascal/PascalListingFinder.h"
#include "Debugger/Pascal/PascalExpressionParser.h"

#include "Debugger/AppleWinText.h"
#include "Debugger/BreakpointTable.h"
#include "Debugger/IDebugTarget.h"
#include "Debugger/Pascal/PascalLabeler.h"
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
    m_monitor.SetOnLoad ([this] { OnSegmentLoaded(); });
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
        UpdateDisks();
        MatchSources (isRunning);
    }

    return isRunning;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::UpdateDisks
//
//  The disks are read again after one is inserted, ejected, or written.
//
////////////////////////////////////////////////////////////////////////////////

void PascalDebugger::UpdateDisks()
{
    uint64_t                       stamp = m_target.GetMountedDisksStamp();
    std::vector<DebugMountedDisk>  disks;
    PascalListingFinder            finder;



    if (m_disksStamp == stamp)
    {
        return;
    }

    m_target.ReadMountedDisks (disks);
    m_files.SetDisks (disks);
    finder.SetDisks  (disks);
    m_disksStamp = stamp;

    if (m_sources.UpdateDisk (finder))
    {
        m_matchedKey.clear();
        m_monitor.SetSources (m_sources.GetAll());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::OnSegmentLoaded
//
//  A program that was compiled again runs with no stop before it, so its line
//  breakpoints are placed when it loads.
//
////////////////////////////////////////////////////////////////////////////////

void PascalDebugger::OnSegmentLoaded()
{
    bool  isWaiting = std::ranges::any_of (m_table.GetAll(), [] (const Breakpoint & entry)
    {
        return entry.pascalSpec.has_value() && (entry.pascalSpec->kind == PascalBreakSpec::Kind::Line || entry.pascalSpec->kind == PascalBreakSpec::Kind::Change);
    });



    if (isWaiting)
    {
        Refresh();
    }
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
//  PascalDebugger::FindIdentifier
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalDebugger::FindIdentifier (const PascalPosition & position) const
{
    for (const std::shared_ptr<const PascalSource> & source : *m_sources.GetAll())
    {
        std::string  identifier = source->FindProcedure (position);



        if (!identifier.empty())
        {
            return identifier;
        }
    }

    return std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::GetProcedureName
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalDebugger::GetProcedureName (const PascalPosition & position) const
{
    std::string  identifier = FindIdentifier (position);



    return !identifier.empty() ? identifier : std::format ("procedure {}", position.procedure);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::GetProfileName
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalDebugger::GetProfileName (const PascalPosition & position) const
{
    std::string  identifier = FindIdentifier (position);



    return !identifier.empty() ? identifier : std::format ("{} procedure {}", GetSegmentName (position.segment, position.segmentHash), position.procedure);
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
    UpdateDisks();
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
        key += std::format ("{}:{}/", file.GetId().hash, file.GetDate());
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



        if ((spec.kind == PascalBreakSpec::Kind::Line && TryResolveLine (spec, error)) || (spec.kind == PascalBreakSpec::Kind::Change && TryPlaceWaiting (spec)))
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

    ioSpec.file        = PascalSources::GetShortPath (*m_sources.GetAll(), *source);
    ioSpec.line        = range->line;
    ioSpec.position    = range->first;
    ioSpec.hasPosition = true;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::TryPlaceChange
//
//  The innermost procedure that declares any of the identifiers, since that is the
//  one whose frame the expression needs.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalDebugger::TryPlaceChange (const PascalSource & source, int scope, std::span<const std::string> identifiers, PascalBreakSpec & ioSpec)
{
    int   innermost = -1;
    auto  hash      = source.numbers.end();



    for (const std::string & identifier : identifiers)
    {
        std::optional<PascalDeclarations::Found>  found = source.declarations->FindVariable (scope, identifier);



        innermost = found.has_value() ? (std::max) (innermost, (int) (found->scope - source.declarations->scopes.data())) : innermost;
    }

    if (innermost < 0)
    {
        return false;
    }

    const PascalScope  & declaring = source.declarations->scopes[(size_t) innermost];

    hash                        = std::ranges::find_if (source.numbers, [&declaring] (const auto & each) { return each.second == declaring.segment; });
    ioSpec.hasPosition          = true;
    ioSpec.position.segment     = declaring.segment;
    ioSpec.position.procedure   = declaring.procedure;
    ioSpec.position.segmentHash = (hash != source.numbers.end()) ? hash->first : std::string();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::TryPlaceWaiting
//
//  A change breakpoint that was set while its listing had no program has the
//  listing's number of the segment, and no hash.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalDebugger::TryPlaceWaiting (PascalBreakSpec & ioSpec) const
{
    PascalSyntax              syntax;
    std::vector<std::string>  identifiers;
    std::string               error;



    if (!ioSpec.position.segmentHash.empty() || !PascalExpressionParser::TryParse (ioSpec.expression, syntax, error))
    {
        return false;
    }

    syntax.AddIdentifiers (identifiers);

    return std::ranges::any_of (*m_sources.GetAll(), [&] (const std::shared_ptr<const PascalSource> & source)
    {
        int  scope = (source->declarations == nullptr || source->numbers.empty()) ? -1 : source->declarations->FindScope (ioSpec.position.segment, ioSpec.position.procedure);



        return scope >= 0 && TryPlaceChange (*source, scope, identifiers, ioSpec);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::TryResolveChange
//
////////////////////////////////////////////////////////////////////////////////

bool PascalDebugger::TryResolveChange (PascalBreakSpec & ioSpec, size_t frame, std::string & outError)
{
    std::shared_ptr<const PascalView>  view    = MakeView();
    const PascalSourceList           & sources = *m_sources.GetAll();
    PascalSyntax                       syntax;
    std::vector<std::string>           identifiers;



    if (!PascalExpressionParser::TryParse (ioSpec.expression, syntax, outError))
    {
        return false;
    }

    if (!ioSpec.segmentName.empty() && !TryFindSegment (ioSpec.segmentName, ioSpec.position.segment, ioSpec.position.segmentHash))
    {
        outError = std::format ("No segment {} is in memory or on a mounted disk.", ioSpec.segmentName);
        return false;
    }

    if (ioSpec.hasPosition && (!ioSpec.position.segmentHash.empty() || TryPlaceWaiting (ioSpec)))
    {
        return true;
    }

    syntax.AddIdentifiers (identifiers);
    outError = std::format ("{} has no Pascal variable in scope.", ioSpec.expression);

    for (const std::shared_ptr<const PascalSource> & source : sources)
    {
        int  scope = (view != nullptr && frame < view->frames.size()) ? source->FindScope (view->frames[frame].position) : -1;



        if (scope >= 0)
        {
            return TryPlaceChange (*source, scope, identifiers, ioSpec);
        }
    }

    for (const std::shared_ptr<const PascalSource> & source : sources)
    {
        if (source->declarations == nullptr)
        {
            continue;
        }

        auto  program = std::ranges::find_if (source->declarations->scopes, &PascalScope::isGlobal);

        if (!source->isSystem && program != source->declarations->scopes.end() &&
            TryPlaceChange (*source, (int) (program - source->declarations->scopes.begin()), identifiers, ioSpec))
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::Decompile
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const PascalSource> PascalDebugger::Decompile (const PascalCodeImage & file)
{
    if (m_sources.AddDecompiled (file, m_target.GetInstructionSet(), m_labels.Find (file.GetId().hash)))
    {
        m_monitor.SetSources (m_sources.GetAll());
    }

    return m_sources.FindDecompiled (file.GetId().hash);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::Decompile
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const PascalSource> PascalDebugger::Decompile (int segment, const std::string & hash)
{
    const PascalCodeImage  * file = m_files.FindSegment (segment, hash);



    return (file != nullptr) ? Decompile (*file) : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::Decompile
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const PascalSource> PascalDebugger::Decompile (const std::string & path)
{
    std::string  upper = AppleWinText::ToUpper (path);



    UpdateDisks();

    for (const PascalCodeImage & file : m_files.GetFiles())
    {
        if (upper == file.GetId().file || upper == file.GetId().volume + ":" + file.GetId().file)
        {
            return Decompile (file);
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::AddSource
//
//  Makes the Pascal of the code file with a procedure. A program with a listing has
//  both, and the lines are the listing's.
//  The operating system calls every program and most programs call it, so its Pascal
//  is made only at a stop in it.
//
////////////////////////////////////////////////////////////////////////////////

void PascalDebugger::AddSource (const PascalPosition & position, bool isRunning)
{
    const PascalCodeImage  * file = m_files.FindSegment (position.segment, position.segmentHash);



    if (file != nullptr && (isRunning || file->FindSegment (0) == nullptr))
    {
        Decompile (*file);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::UpdateLabels
//
//  Writes a code file's Pascal again with the labels it has now.
//
////////////////////////////////////////////////////////////////////////////////

void PascalDebugger::UpdateLabels (const std::string & codeHash)
{
    for (const PascalCodeImage & file : m_files.GetFiles())
    {
        if (file.GetId().hash == codeHash)
        {
            m_sources.UpdateDecompiled (file, m_target.GetInstructionSet(), m_labels.Find (codeHash));
            m_monitor.SetSources (m_sources.GetAll());
            return;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::SetLabels
//
////////////////////////////////////////////////////////////////////////////////

void PascalDebugger::SetLabels (PascalUserLabels::Map labels)
{
    std::set<std::string>  changed;



    for (const PascalUserLabels::Map & map : { m_labels.GetAll(), labels })
    {
        for (const auto & [hash, list] : map)
        {
            changed.insert (hash);
        }
    }

    m_labels.SetAll (std::move (labels));

    for (const std::string & hash : changed)
    {
        UpdateLabels (hash);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::TryFindLabel
//
////////////////////////////////////////////////////////////////////////////////

bool PascalDebugger::TryFindLabel (std::string_view target, size_t frame, std::string & outCodeHash, UserLabel & outLabel, std::string & outError)
{
    std::shared_ptr<const PascalView>    view      = MakeView();
    std::shared_ptr<const PascalSource>  source;
    PascalPosition                       position;
    size_t                               slash     = target.rfind ('/');
    std::string                          file      = std::string (target.substr (0, (slash != std::string_view::npos) ? slash : 0));
    size_t                               dot       = 0;
    std::string                          numbers;
    int                                  segment   = 0;
    const UserLabel                    * label     = nullptr;
    bool                                 isNumbers = false;



    target    = target.substr (file.empty() ? 0 : slash + 1);
    dot       = target.rfind ('.');
    isNumbers = dot != std::string_view::npos && dot > 0 && dot + 1 < target.size() && target.find_first_not_of ("0123456789", dot + 1) == std::string_view::npos;

    if (view != nullptr && frame < view->frames.size())
    {
        position = view->frames[frame].position;
    }

    if (isNumbers && target.substr (0, dot).find_first_not_of ("0123456789") != std::string_view::npos)
    {
        if (!TryFindSegment (std::string (target.substr (0, dot)), segment, position.segmentHash))
        {
            outError = std::format ("No segment {} is in memory or on a mounted disk.", target.substr (0, dot));
            return false;
        }

        position.segment = segment;
        numbers          = std::format ("{}{}", segment, target.substr (dot));
        target           = numbers;
    }
    else if (file.empty() && (view == nullptr || view->frames.empty()))
    {
        outError = "No Apple Pascal program is in memory.";
        return false;
    }

    source = file.empty() ? Decompile (position.segment, position.segmentHash) : Decompile (file);

    if (source == nullptr)
    {
        outError = !file.empty() ? std::format ("No mounted Pascal disk has a code file {}.", file) : "No mounted disk has the program's code file, so it can't have labels.";
        return false;
    }

    if (!PascalLabeler::TryFind (*source->generated, *source->declarations, source->FindScope (position), target, outLabel, outError))
    {
        return false;
    }

    outCodeHash = source->codeHash;
    label       = m_labels.Find (outCodeHash, outLabel);
    outLabel    = (label != nullptr) ? *label : outLabel;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::TryAddLabel
//
////////////////////////////////////////////////////////////////////////////////

bool PascalDebugger::TryAddLabel (const std::string & codeHash, const UserLabel & label, std::string & outError)
{
    std::shared_ptr<const PascalSource>  source = m_sources.FindDecompiled (codeHash);



    if (source == nullptr || !PascalLabeler::TryCheck (*source->generated, m_labels.Find (codeHash), label, outError))
    {
        return false;
    }

    m_labels.Set (codeHash, label);
    UpdateLabels (codeHash);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebugger::RemoveLabel
//
////////////////////////////////////////////////////////////////////////////////

bool PascalDebugger::RemoveLabel (const std::string & codeHash, const UserLabel & label)
{
    bool  isRemoved = m_labels.Remove (codeHash, label);



    UpdateLabels (codeHash);
    return isRemoved;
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

    //  An assembly procedure has no frame, and IPC is after the call of it.
    if (!frames.empty() && GetMonitor().IsInAssembly())
    {
        frames.front().isCaller = true;
    }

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

        AddSource (view.position, ioView.frames.empty());
        view.procedureName = GetProcedureName (view.position);
        FillLine (view.position, view.file, view.line);
        PascalWatchContext::GetWords (GetMachine(), frame, view.words);
        m_running.insert (view.position.segmentHash);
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
    constexpr size_t                    kBankBytes  = 0x8000;
    std::shared_ptr<std::vector<Byte>>  data;
    bool                                isRead      = false;



    if (ioView.interpreter.is128K)
    {
        data   = std::make_shared<std::vector<Byte>> (kSpaceBytes);
        isRead = m_memory.TryPeekDataSpan (0, *data);
    }
    else if (ioView.interpreter.IsApple3())
    {
        //  An extension byte selects two banks, and the last bank a machine has can
        //  be the first of them.
        data             = std::make_shared<std::vector<Byte>> (kBankBytes * 2);
        ioView.extension = m_memory.GetExtension (ioView.interpreter.mp);
        isRead           = m_memory.TryPeekDataSpan (0, std::span (*data).first (kBankBytes));

        if (isRead && !m_memory.TryPeekDataSpan ((Word) kBankBytes, std::span (*data).last (kBankBytes)))
        {
            data->resize (kBankBytes);
        }
    }

    if (isRead)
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



    m_running.clear();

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

    if (GetMonitor().IsInAssembly())
    {
        location.offset--;
    }

    report.position.segment   = location.segment;
    report.position.procedure = location.procedure;
    report.position.offset    = location.offset;

    if (PascalSegmentTable::TryRead (GetMachine(), registers.seg, segment))
    {
        report.position.segmentHash = segment.code.hash;
        report.position.offset      = segment.code.GetInstructionAt (location.procedure, location.offset);
    }

    AddSource (report.position, true);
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
        UpdateDisks();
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
        UpdateDisks();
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
        UpdateDisks();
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
