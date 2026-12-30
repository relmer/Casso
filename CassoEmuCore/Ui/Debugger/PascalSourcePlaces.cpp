#include "Pch.h"

#include "Ui/Debugger/PascalSourcePlaces.h"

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
