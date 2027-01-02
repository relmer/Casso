#include "Pch.h"

#include "Cc65/Ld65Placement.h"
#include "Cc65/Ld65Evaluator.h"
#include "Cc65/Ld65Outputs.h"
#include "Cc65/Ld65Program.h"
#include "Cc65/Ld65Report.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Placement::Ld65Placement
//
////////////////////////////////////////////////////////////////////////////////

Ld65Placement::Ld65Placement (Ld65Program & program, const Ld65Config & config, Ld65Evaluator & evaluator, Ld65Report & report) :
    m_program   (program),
    m_config    (config),
    m_evaluator (evaluator),
    m_report    (report)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Placement::TryPlace
//
//  In the order of the configuration, since an area's addresses can refer to
//  symbols of the areas before it.
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65Placement::TryPlace()
{
    size_t  area     = 0;
    bool    isPlaced = true;



    CreateAreas();
    AssignSegments();

    for (area = 0; area < m_program.areas.size() && isPlaced; area++)
    {
        isPlaced = TryPlaceArea (area);
    }

    if (isPlaced)
    {
        m_evaluator.SetPlaced();
    }

    return isPlaced;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Placement::CreateAreas
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Placement::CreateAreas()
{
    for (const Ld65MemoryArea & source : m_config.areas)
    {
        m_program.areas.push_back ({ &source });
    }

    m_program.fileSizes.assign (m_config.files.size(), 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Placement::AssignSegments
//
//  A segment that no module has is left out.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Placement::AssignSegments()
{
    for (const Ld65SegmentPlacement & placement : m_config.segments)
    {
        Ld65AreaEntry  entry = { &placement, m_program.FindSegment (placement.name) };

        if (entry.segment != Ld65Segment::kNoSegment)
        {
            m_program.segments[entry.segment].fillValue  = placement.fillValue;
            m_program.segments[entry.segment].isReadOnly = placement.IsReadOnly();
            m_program.areas[placement.runArea].entries.push_back (entry);

            if (placement.loadArea != placement.runArea)
            {
                m_program.areas[placement.loadArea].entries.push_back (entry);
            }

            if (placement.IsBss())
            {
                CheckBssSegment (entry.segment, entry);
            }
        }
        else if (!placement.isOptional)
        {
            m_report.AddWarning (std::format ("No module has the segment \"{}\"", placement.name), { DescribeLine (placement.lines) });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Placement::CheckBssSegment
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Placement::CheckBssSegment (size_t index, const Ld65AreaEntry & entry)
{
    const Ld65Segment  & segment = m_program.segments[index];
    bool                 hasData = false;
    std::string          title;



    for (const Ld65SectionId & id : segment.sections)
    {
        const Cc65Section & source = *m_program.modules[id.module].sections[id.section].source;

        for (const Cc65Fragment & fragment : source.fragments)
        {
            hasData = hasData || std::ranges::any_of (fragment.bytes, [] (Byte byte) { return byte != 0; });
            hasData = hasData || (fragment.expr != Cc65ExprNode::kNone && m_evaluator.Evaluate (id.module, fragment.expr) != 0);
        }

        if (hasData && title.empty())
        {
            title = id.module == Ld65Program::kLinkerModule ? "a table that the linker adds" : m_program.GetModuleTitle (id.module);
        }
    }

    if (hasData)
    {
        m_report.AddWarning (std::format ("The segment \"{}\" has data, which is not written because its type is bss or zp", segment.name),
                             { "The data is in " + title, DescribeLine (entry.placement->lines) });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Placement::TryPlaceArea
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65Placement::TryPlaceArea (size_t index)
{
    constexpr uint32_t      kMaxAreaSize = 0x7FFFFFFF;
    Ld65Area              & area         = m_program.areas[index];
    const Ld65MemoryArea  & source       = *area.source;
    bool                    isPlaced     = false;



    area.fileOffset = m_program.fileSizes[source.file];
    area.isPlaced   = TryReadAddress (index, source.start, "start address", area.start);

    if (area.isPlaced && source.isDefined)
    {
        //  Before the size, which can refer to it.
        m_program.AddLinkerAddress ("__" + source.name + "_START__", index, 0, source.lines);
    }

    isPlaced = area.isPlaced && TryReadAddress (index, source.size, "size", area.size);

    if (isPlaced && area.size > kMaxAreaSize)
    {
        m_report.AddError (std::format ("The size of the memory area \"{}\" is negative", source.name), { DescribeLine (source.lines) });
        isPlaced = false;
    }

    if (isPlaced)
    {
        PlaceSegments (index);

        if (source.isDefined)
        {
            DefineArea (index);
        }

        if (!area.isOverflowed && source.isFilled)
        {
            m_program.fileSizes[source.file] = area.fileOffset + area.size;
        }
    }

    return isPlaced;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Placement::TryReadAddress
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65Placement::TryReadAddress (size_t area, int32_t expr, const char * what, uint32_t & value)
{
    const Ld65MemoryArea  & source  = *m_program.areas[area].source;
    bool                    isConst = m_evaluator.IsConst (Ld65Program::kLinkerModule, expr);
    std::string             problem = m_evaluator.GetProblem();
    std::string             undefined;



    if (isConst)
    {
        value   = (uint32_t) m_evaluator.Evaluate (Ld65Program::kLinkerModule, expr);
        problem = m_evaluator.GetProblem();
    }
    else
    {
        undefined = m_evaluator.DescribeSymbols (Ld65Program::kLinkerModule, expr, true);
        problem   = !problem.empty()   ? problem
                  : !undefined.empty() ? "These symbols are not defined: " + undefined
                                       : "It depends on an address that is not placed yet.";
    }

    if (!problem.empty())
    {
        m_report.AddError (std::format ("The {} of the memory area \"{}\" can't be calculated", what, source.name),
                           { problem, DescribeLine (source.lines) });
    }

    return problem.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Placement::PlaceSegments
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Placement::PlaceSegments (size_t index)
{
    Ld65Area              & area         = m_program.areas[index];
    const Ld65MemoryArea  & source       = *area.source;
    uint32_t                address      = area.start;
    bool                    hasOverwrite = false;
    std::string             overflowing;



    for (const Ld65AreaEntry & entry : area.entries)
    {
        const Ld65SegmentPlacement  & placement = *entry.placement;
        Ld65Segment                 & segment   = m_program.segments[entry.segment];
        bool                          isLoad    = placement.loadArea == index;
        uint32_t                      before    = address;
        uint32_t                      fillLevel = 0;
        uint32_t                      added     = 0;

        CheckOverwrite (entry, hasOverwrite);

        if (placement.runArea == index)
        {
            PlaceRun (index, entry, address);
        }
        else if (placement.hasLoadAlign)
        {
            address += Ld65Outputs::GetAlignmentFill (address, placement.loadAlign);
        }

        if (isLoad && !placement.hasFillValue)
        {
            segment.fillValue = source.fillValue;
        }

        fillLevel = address + segment.size - area.start;

        if (fillLevel > area.size && !area.isOverflowed)
        {
            area.isOverflowed = true;
            overflowing       = segment.name;
        }

        added          = fillLevel > area.fillLevel ? fillLevel - area.fillLevel : 0;
        area.fillLevel = std::max (area.fillLevel, fillLevel);

        if (placement.isDefined)
        {
            DefineSegment (index, entry, address);
        }

        address += segment.size;

        if (isLoad && (!placement.IsBss() || source.isFilled))
        {
            m_program.fileSizes[source.file] += placement.type == Ld65SegmentType::Overwrite ? added : address - before;
        }
    }

    if (area.isOverflowed)
    {
        ReportOverflow (index, overflowing);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Placement::CheckOverwrite
//
//  Segments of this type are written over the others, so they are last in
//  their memory area and have an address.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Placement::CheckOverwrite (const Ld65AreaEntry & entry, bool & hasOverwrite)
{
    const Ld65SegmentPlacement & placement = *entry.placement;



    if (placement.type != Ld65SegmentType::Overwrite)
    {
        if (hasOverwrite)
        {
            m_report.AddError (std::format ("The segment \"{}\" is after a segment of type overwrite", placement.name), { DescribeLine (placement.lines) });
        }
    }
    else if (placement.hasStart || placement.hasOffset)
    {
        hasOverwrite = true;
    }
    else
    {
        m_report.AddError (std::format ("The segment \"{}\" has type overwrite, and needs START or OFFSET", placement.name), { DescribeLine (placement.lines) });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Placement::PlaceRun
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Placement::PlaceRun (size_t index, const Ld65AreaEntry & entry, uint32_t & address)
{
    Ld65Area                    & area      = m_program.areas[index];
    const Ld65SegmentPlacement  & placement = *entry.placement;
    Ld65Segment                 & segment   = m_program.segments[entry.segment];
    uint32_t                      fill      = 0;



    CheckAlignment (index, entry);

    if (placement.hasAlign)
    {
        fill = Ld65Outputs::GetAlignmentFill (address, placement.align);

        if (area.fillLevel == 0 && fill > 0)
        {
            m_report.AddWarning (std::format ("The first segment in the memory area \"{}\" needs {} byte{} of fill for its alignment", area.source->name, fill, fill == 1 ? "" : "s"),
                                 { DescribeLine (placement.lines) });
        }

        address += fill;
    }
    else if ((placement.hasStart || placement.hasOffset) && !area.isOverflowed)
    {
        MoveToAddress (index, entry, address);
    }

    segment.address = address;
    segment.area    = index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Placement::MoveToAddress
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Placement::MoveToAddress (size_t index, const Ld65AreaEntry & entry, uint32_t & address)
{
    const Ld65Area              & area      = m_program.areas[index];
    const Ld65SegmentPlacement  & placement = *entry.placement;
    uint32_t                      target    = placement.address + (placement.hasOffset ? area.start : 0);
    uint32_t                      lowest    = placement.type == Ld65SegmentType::Overwrite ? area.start : address;



    if (target >= lowest)
    {
        address = target;
    }
    else if (placement.type == Ld65SegmentType::Overwrite)
    {
        m_report.AddError (std::format ("The segment \"{}\" starts before its memory area \"{}\"", placement.name, area.source->name),
                           { DescribeLine (placement.lines) });
    }
    else
    {
        m_report.AddError (std::format ("The {} of the segment \"{}\" is {} byte{} too low in the memory area \"{}\"",
                                        placement.hasOffset ? "offset" : "start address", placement.name,
                                        address - target, address - target == 1 ? "" : "s", area.source->name),
                           { std::format ("The segments before it end at ${:04X}.", address), DescribeLine (placement.lines) });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Placement::CheckAlignment
//
//  The address in the configuration has to suit the alignment that the modules
//  need.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Placement::CheckAlignment (size_t index, const Ld65AreaEntry & entry)
{
    const Ld65SegmentPlacement  & placement = *entry.placement;
    uint32_t                      alignment = m_program.segments[entry.segment].alignment;
    uint32_t                      alignedBy = placement.hasStart  ? placement.address
                                            : placement.hasOffset ? placement.address + m_program.areas[index].start
                                                                  : placement.align;



    if (alignedBy % alignment != 0)
    {
        m_report.AddWarning (std::format ("The segment \"{}\" might not be aligned: its modules need an alignment of ${:X}", placement.name, alignment),
                             { DescribeLine (placement.lines) });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Placement::DefineSegment
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Placement::DefineSegment (size_t index, const Ld65AreaEntry & entry, uint32_t address)
{
    const Ld65SegmentPlacement  & placement = *entry.placement;
    uint32_t                      offset    = address - m_program.areas[index].start;
    std::string                   prefix    = "__" + placement.name;



    if (placement.runArea == index)
    {
        m_program.AddLinkerAddress  (prefix + "_RUN__",  index, offset, placement.lines);
        m_program.AddLinkerConstant (prefix + "_SIZE__", m_program.segments[entry.segment].size, placement.lines);
    }

    if (placement.loadArea == index)
    {
        m_program.AddLinkerAddress (prefix + "_LOAD__", index, offset, placement.lines);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Placement::DefineArea
//
//  __NAME_START__ is defined before the size is calculated.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Placement::DefineArea (size_t index)
{
    const Ld65Area  & area   = m_program.areas[index];
    std::string       prefix = "__" + area.source->name;



    m_program.AddLinkerConstant (prefix + "_SIZE__",     area.size,             area.source->lines);
    m_program.AddLinkerAddress  (prefix + "_LAST__",     index, area.fillLevel, area.source->lines);
    m_program.AddLinkerConstant (prefix + "_FILEOFFS__", (uint32_t) area.fileOffset, area.source->lines);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Placement::ReportOverflow
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Placement::ReportOverflow (size_t index, const std::string & segment)
{
    const Ld65Area  & area  = m_program.areas[index];
    uint32_t          bytes = area.fillLevel - area.size;



    m_report.AddError (std::format ("The memory area \"{}\" is {} byte{} too small", area.source->name, bytes, bytes == 1 ? "" : "s"),
                       { std::format ("The first segment past its end is \"{}\".", segment),
                         std::format ("It has ${:X} bytes from ${:04X}, and its segments need ${:X}.", area.size, area.start, area.fillLevel),
                         DescribeLine (area.source->lines) });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Placement::DescribeLine
//
////////////////////////////////////////////////////////////////////////////////

std::string Ld65Placement::DescribeLine (const std::vector<uint32_t> & lines) const
{
    return "In " + m_program.DescribePlace (Ld65Program::kLinkerModule, lines);
}
