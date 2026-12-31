#include "Pch.h"

#include "Ui/Debugger/PascalSourcePlaces.h"

#include "Debugger/Pascal/PascalAddress.h"
#include "Debugger/Pascal/PascalSources.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSourcePlaces::FindSource
//
////////////////////////////////////////////////////////////////////////////////

const PascalSource * PascalSourcePlaces::FindSource (const DebuggerViewSnapshot & snapshot, int file)
{
    static constexpr int  kFirst = DebuggerViewSnapshot::SourceState::kFirstPascalFileId;



    if (!snapshot.source.has_value() || snapshot.source->pascalSources == nullptr || !snapshot.source->IsPascalFile (file))
    {
        return nullptr;
    }

    for (const std::shared_ptr<const PascalSource> & source : *snapshot.source->pascalSources)
    {
        if (kFirst + source->id == file)
        {
            return source.get();
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSourcePlaces::FindCode
//
////////////////////////////////////////////////////////////////////////////////

std::optional<PascalPosition> PascalSourcePlaces::FindCode (const DebuggerViewSnapshot & snapshot, int file, int line)
{
    const PascalSource              * source = FindSource (snapshot, file);
    std::optional<PascalLineRange>    range;



    if (source != nullptr && line > 0)
    {
        range = source->map.FindLine (line);
    }

    return range.has_value() ? std::optional<PascalPosition> (range->first) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSourcePlaces::FindLine
//
////////////////////////////////////////////////////////////////////////////////

std::optional<PascalSourcePlaces::Line> PascalSourcePlaces::FindLine (const DebuggerViewSnapshot & snapshot, const PascalPosition & position)
{
    const PascalLineRange  * range  = nullptr;
    const PascalSource     * source = nullptr;



    if (snapshot.source.has_value() && snapshot.source->pascalSources != nullptr)
    {
        source = PascalSources::Find (*snapshot.source->pascalSources, position, &range);
    }

    if (source == nullptr)
    {
        return std::nullopt;
    }

    return Line { DebuggerViewSnapshot::SourceState::kFirstPascalFileId + source->id, range->line, source->IsDecompiled() };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSourcePlaces::FindOtherView
//
////////////////////////////////////////////////////////////////////////////////

std::optional<PascalSourcePlaces::Line> PascalSourcePlaces::FindOtherView (const DebuggerViewSnapshot & snapshot, int file, int line)
{
    const PascalSource             * source   = FindSource (snapshot, file);
    std::optional<PascalPosition>    position = FindCode   (snapshot, file, line);



    if (!position.has_value())
    {
        return std::nullopt;
    }

    for (const std::shared_ptr<const PascalSource> & other : *snapshot.source->pascalSources)
    {
        const PascalLineRange  * range = other->map.Find (*position);



        if (range != nullptr && other->IsDecompiled() != source->IsDecompiled())
        {
            return Line { DebuggerViewSnapshot::SourceState::kFirstPascalFileId + other->id, range->line, other->IsDecompiled() };
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSourcePlaces::FindAddress
//
////////////////////////////////////////////////////////////////////////////////

std::optional<DebugAddress> PascalSourcePlaces::FindAddress (const DebuggerViewSnapshot & snapshot, int file, int line)
{
    std::optional<PascalPosition>  position = FindCode (snapshot, file, line);



    return position.has_value() ? FindAddress (snapshot, *position) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSourcePlaces::FindAddress
//
////////////////////////////////////////////////////////////////////////////////

std::optional<DebugAddress> PascalSourcePlaces::FindAddress (const DebuggerViewSnapshot & snapshot, const PascalPosition & position)
{
    const PascalSegmentView    * segment   = (snapshot.pascalView != nullptr) ? snapshot.pascalView->FindSegment (position.segment) : nullptr;
    const PascalCodeProcedure  * procedure = nullptr;



    if (segment == nullptr || segment->code->hash != position.segmentHash)
    {
        return std::nullopt;
    }

    procedure = segment->code->FindProcedure (position.procedure);

    if (procedure == nullptr)
    {
        return std::nullopt;
    }

    return PascalAddress::GetDebugAddress ((PCodeAddress) (segment->first + procedure->enter + (size_t) position.offset));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSourcePlaces::FindLinesAt
//
////////////////////////////////////////////////////////////////////////////////

std::vector<PascalSourcePlaces::Line> PascalSourcePlaces::FindLinesAt (const DebuggerViewSnapshot & snapshot, const DebugAddress & address)
{
    static constexpr int             kFirst = DebuggerViewSnapshot::SourceState::kFirstPascalFileId;
    uint32_t                         place  = PascalAddress::GetPlace (address);
    std::optional<PascalPosition>    position;
    std::vector<Line>                lines;



    if (snapshot.pascalView == nullptr || !snapshot.source.has_value() || snapshot.source->pascalSources == nullptr)
    {
        return lines;
    }

    for (const PascalSegmentView & segment : snapshot.pascalView->segments)
    {
        uint32_t  first = PascalAddress::GetPlace (segment.first);



        for (const PascalCodeProcedure & procedure : segment.code->procedures)
        {
            if (!procedure.isAssembly && place >= first + procedure.enter && place < first + procedure.end)
            {
                position = PascalPosition { segment.code->hash, segment.number, procedure.number, (int) (place - first - procedure.enter) };
            }
        }
    }

    if (!position.has_value())
    {
        return lines;
    }

    for (const std::shared_ptr<const PascalSource> & source : *snapshot.source->pascalSources)
    {
        const PascalLineRange  * range = source->map.Find (*position);

        if (range != nullptr)
        {
            lines.push_back ({ kFirst + source->id, range->line, source->IsDecompiled() });
        }
    }

    std::ranges::stable_sort (lines, {}, &Line::isDecompiled);
    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSourcePlaces::FindProcedure
//
////////////////////////////////////////////////////////////////////////////////

std::optional<std::string> PascalSourcePlaces::FindProcedure (const DebuggerViewSnapshot & snapshot, const PascalPosition & position)
{
    if (!snapshot.source.has_value() || snapshot.source->pascalSources == nullptr)
    {
        return std::nullopt;
    }

    for (const std::shared_ptr<const PascalSource> & source : *snapshot.source->pascalSources)
    {
        std::string  identifier = source->FindProcedure (position);



        if (!identifier.empty())
        {
            return identifier;
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSourcePlaces::SetSources
//
////////////////////////////////////////////////////////////////////////////////

void PascalSourcePlaces::SetSources (const std::shared_ptr<const PascalSourceList> & sources, DebuggerViewSnapshot::SourceState & ioState)
{
    auto  text  = std::make_shared<std::map<int, std::string>>();
    auto  lines = std::make_shared<std::set<std::pair<int, int>>>();



    for (const std::shared_ptr<const PascalSource> & each : *sources)
    {
        int  id = DebuggerViewSnapshot::SourceState::kFirstPascalFileId + each->id;

        (*text)[id] = each->text;
        each->AddBreakableLines (id, *lines);
    }

    ioState.pascalSources = sources;
    ioState.pascalText    = text;
    ioState.pascalLines   = lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSourcePlaces::AddFiles
//
////////////////////////////////////////////////////////////////////////////////

void PascalSourcePlaces::AddFiles (const PascalSourceList & sources, DebuggerViewSnapshot::SourceState & ioState)
{
    for (const std::shared_ptr<const PascalSource> & each : sources)
    {
        DebugSourceFile  file;

        file.id   = DebuggerViewSnapshot::SourceState::kFirstPascalFileId + each->id;
        file.name = each->file;
        ioState.files.push_back (file);
    }
}
