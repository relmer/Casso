#include "Pch.h"

#include "Debugger/Pascal/PascalViewBuilder.h"

#include "Debugger/Pascal/PascalCodeFiles.h"
#include "Debugger/Pascal/PascalFrameWalker.h"
#include "Debugger/Pascal/PascalSegmentTable.h"
#include "Debugger/Pascal/PascalView.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalViewBuilder::Make
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<PascalView> PascalViewBuilder::Make (PascalMachine & machine, const PascalCodeFiles & files, bool isInAssembly)
{
    std::shared_ptr<PascalView>  view = std::make_shared<PascalView>();



    view->interpreter = machine.GetInterpreter();
    view->isAtFetch   = machine.IsAtFetch();

    machine.TryGetRegisters (view->registers);
    machine.GetStack        (view->stack);

    FillSegments (machine, files, *view);
    FillFrames   (machine, isInAssembly, *view);

    return view;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalViewBuilder::FillSegments
//
////////////////////////////////////////////////////////////////////////////////

void PascalViewBuilder::FillSegments (PascalMachine & machine, const PascalCodeFiles & files, PascalView & ioView)
{
    std::vector<PascalLoadedSegment>  loaded;



    PascalSegmentTable::Read (machine, loaded);

    for (PascalLoadedSegment & segment : loaded)
    {
        const PascalCodeImage  * file = files.FindSegment (segment.code.number, segment.code.hash);
        PascalSegmentView        view;

        view.number = segment.code.number;
        view.file   = (file != nullptr) ? file->GetId().volume + ":" + file->GetId().file : std::string();
        view.first  = segment.first;
        view.last   = segment.last;
        view.code   = std::make_shared<const PascalCodeSegment> (std::move (segment.code));

        ioView.segments.push_back (std::move (view));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalViewBuilder::FillFrames
//
////////////////////////////////////////////////////////////////////////////////

void PascalViewBuilder::FillFrames (PascalMachine & machine, bool isInAssembly, PascalView & ioView)
{
    std::vector<PascalFrame>  frames;



    PascalFrameWalker::Walk (machine, frames);

    //  An assembly procedure has no frame, and IPC is after the call of it.
    if (!frames.empty() && isInAssembly)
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

        if (segment != nullptr && segment->last == frame.seg)
        {
            view.position.segmentHash = segment->code->hash;
            view.position.offset      = segment->code->GetInstructionAt (frame.location.procedure, frame.location.offset - (frame.isCaller ? 1 : 0));
        }

        PascalWatchContext::GetWords (machine, frame, view.words);
        ioView.frames.push_back (std::move (view));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalViewBuilder::SetNames
//
////////////////////////////////////////////////////////////////////////////////

void PascalViewBuilder::SetNames (const PascalCodeFiles & files, const PascalSourceList & sources, PascalView & ioView)
{
    for (PascalSegmentView & segment : ioView.segments)
    {
        segment.name = GetSegmentName (files, sources, segment.number, segment.code->hash);
    }

    for (PascalFrameView & frame : ioView.frames)
    {
        const PascalSegmentView  * segment = ioView.FindSegment (frame.position.segment);

        frame.segmentName   = (segment != nullptr && !frame.position.segmentHash.empty()) ? segment->name : std::format ("segment {}", frame.position.segment);
        frame.procedureName = GetProcedureName (sources, frame.position);
        FillLine (sources, frame.position, frame.file, frame.line);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalViewBuilder::GetSegmentName
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalViewBuilder::GetSegmentName (const PascalCodeFiles & files, const PascalSourceList & sources, int number, const std::string & hash)
{
    const PascalCodeImage    * file    = files.FindSegment (number, hash);
    const PascalCodeSegment  * segment = (file != nullptr) ? file->FindSegment (number) : nullptr;



    if (segment != nullptr && !segment->name.empty())
    {
        return segment->name;
    }

    for (const std::shared_ptr<const PascalSource> & source : sources)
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
//  PascalViewBuilder::FindProcedure
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalViewBuilder::FindProcedure (const PascalSourceList & sources, const PascalPosition & position)
{
    for (const std::shared_ptr<const PascalSource> & source : sources)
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
//  PascalViewBuilder::GetProcedureName
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalViewBuilder::GetProcedureName (const PascalSourceList & sources, const PascalPosition & position)
{
    std::string  identifier = FindProcedure (sources, position);



    return !identifier.empty() ? identifier : std::format ("procedure {}", position.procedure);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalViewBuilder::FillLine
//
////////////////////////////////////////////////////////////////////////////////

void PascalViewBuilder::FillLine (const PascalSourceList & sources, const PascalPosition & position, std::string & outFile, int & outLine)
{
    const PascalLineRange  * range  = nullptr;
    const PascalSource     * source = PascalSources::Find (sources, position, &range);



    if (source != nullptr)
    {
        outFile = source->file;
        outLine = range->line;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalViewBuilder::HasProgram
//
//  The operating system is in segment 0 and in others of the same file, which are the
//  only ones on the call stack while it waits for a command.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalViewBuilder::HasProgram (const PascalView & view)
{
    const PascalSegmentView  * system = view.FindSegment (0);



    return std::ranges::any_of (view.frames, [&] (const PascalFrameView & frame)
    {
        const PascalSegmentView  * segment = view.FindSegment (frame.position.segment);

        return frame.position.segment != 0 && (segment == nullptr || system == nullptr || system->file.empty() || segment->file != system->file);
    });
}
