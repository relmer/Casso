#include "Pch.h"

#include "Cc65/Ld65Outputs.h"
#include "Cc65/Ld65Evaluator.h"
#include "Cc65/Ld65Program.h"
#include "Cc65/Ld65Report.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Outputs::Ld65Outputs
//
////////////////////////////////////////////////////////////////////////////////

Ld65Outputs::Ld65Outputs (Ld65Program & program, const Ld65Config & config, Ld65Evaluator & evaluator, Ld65Report & report) :
    m_program   (program),
    m_config    (config),
    m_evaluator (evaluator),
    m_report    (report)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Outputs::Write
//
//  A memory area with an empty path is not written, and its segments can
//  be without another place.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Ld65OutputFile> Ld65Outputs::Write()
{
    constexpr uint64_t           kMaxTotalSize = 0x4000000;
    std::vector<Ld65OutputFile>  files;
    size_t                       index         = 0;
    size_t                       area          = 0;
    uint64_t                     total         = 0;



    for (index = 0; index < m_config.files.size() && total <= kMaxTotalSize; index++)
    {
        Ld65OutputFile  file;

        file.path = m_config.files[index];
        total    += file.path.empty() ? 0 : m_program.fileSizes[index];

        for (area = 0; area < m_program.areas.size(); area++)
        {
            if (total <= kMaxTotalSize && m_program.areas[area].source->file == index)
            {
                WriteArea (area, file);
            }
        }

        if (!file.path.empty())
        {
            files.push_back (std::move (file));
        }
    }

    if (total > kMaxTotalSize)
    {
        m_report.AddError (std::format ("The output is larger than ${:X} bytes", kMaxTotalSize));
    }
    else
    {
        CheckSegments();
    }

    return files;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Outputs::WriteArea
//
//  In the order the segments were placed. Segments without data are written
//  as fill in an area that is filled.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Outputs::WriteArea (size_t index, Ld65OutputFile & file)
{
    const Ld65Area        & area     = m_program.areas[index];
    const Ld65MemoryArea  & source   = *area.source;
    bool                    hasFile  = !file.path.empty();
    uint32_t                address  = area.start;



    if (file.bytes.empty())
    {
        file.address = area.start;
    }

    for (const Ld65AreaEntry & entry : area.entries)
    {
        const Ld65SegmentPlacement  & placement = *entry.placement;
        Ld65Segment                 & segment   = m_program.segments[entry.segment];
        bool                          isLoad    = placement.loadArea == index;
        bool                          hasData   = isLoad && !placement.IsBss() && !segment.isWritten;

        if (hasFile)
        {
            WriteFill (index, entry, hasData, address, file);

            if (file.bytes.empty())
            {
                file.address = GetFirstAddress (segment, hasData, area.start);
            }

            if (hasData)
            {
                segment.outputFile   = file.path;
                segment.outputOffset = file.bytes.size();
            }

            if (hasData && placement.type == Ld65SegmentType::Overwrite)
            {
                segment.outputOffset = (size_t) (address - area.start) + area.fileOffset;
                WriteOverwrite (index, entry, address, file);
            }
            else if (hasData)
            {
                WriteSegment (segment, file.bytes);
            }
            else if (source.isFilled)
            {
                file.bytes.insert (file.bytes.end(), segment.size, segment.fillValue);
            }
        }

        segment.isWritten = segment.isWritten || isLoad;
        address          += segment.size;
    }

    if (hasFile && source.isFilled && area.fillLevel < area.size)
    {
        file.bytes.insert (file.bytes.end(), area.size - area.fillLevel, source.fillValue);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Outputs::GetFirstAddress
//
//  Where the first byte of a file loads. That is the start of the memory area,
//  or the address that .org set for a byte assembled in this process.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Ld65Outputs::GetFirstAddress (const Ld65Segment & segment, bool hasData, uint32_t areaStart) const
{
    uint32_t  address = areaStart;



    for (const Ld65SectionId & id : segment.sections)
    {
        const Ld65Section & section = m_program.modules[id.module].sections[id.section];

        if (section.size != 0 || section.fill != 0)
        {
            address = hasData && section.fill == 0 ? section.source->originAddress.value_or (areaStart) : areaStart;
            break;
        }
    }

    return address;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Outputs::WriteFill
//
//  The bytes between two segments. `address` moves as it does in the
//  placement.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Outputs::WriteFill (size_t index, const Ld65AreaEntry & entry, bool hasData, uint32_t & address, Ld65OutputFile & file)
{
    const Ld65SegmentPlacement  & placement = *entry.placement;
    const Ld65Area              & area      = m_program.areas[index];
    uint32_t                      fill      = 0;



    if (placement.runArea == index && placement.hasAlign)
    {
        fill = GetAlignmentFill (address, placement.align);
    }
    else if (placement.runArea == index && (placement.hasStart || placement.hasOffset))
    {
        fill = placement.address + (placement.hasOffset ? area.start : 0) - address;
    }
    else if (placement.runArea != index && placement.hasLoadAlign)
    {
        fill = GetAlignmentFill (address, placement.loadAlign);
    }

    if ((hasData || area.source->isFilled) && placement.type != Ld65SegmentType::Overwrite)
    {
        file.bytes.insert (file.bytes.end(), fill, area.source->fillValue);
    }

    address += fill;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Outputs::WriteOverwrite
//
//  The segment replaces bytes of the segments before it.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Outputs::WriteOverwrite (size_t index, const Ld65AreaEntry & entry, uint32_t address, Ld65OutputFile & file)
{
    const Ld65Area     & area    = m_program.areas[index];
    const Ld65Segment  & segment = m_program.segments[entry.segment];
    size_t               target  = (size_t) (address - area.start) + area.fileOffset;
    std::vector<Byte>    bytes;



    WriteSegment (segment, bytes);

    if (file.bytes.size() < target + bytes.size())
    {
        file.bytes.resize (target + bytes.size(), area.source->fillValue);
    }

    std::ranges::copy (bytes, file.bytes.begin() + (ptrdiff_t) target);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Outputs::WriteSegment
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Outputs::WriteSegment (const Ld65Segment & segment, std::vector<Byte> & bytes)
{
    Byte  areaFill = m_program.areas[segment.area].source->fillValue;
    bool  isFirst  = true;



    for (const Ld65SectionId & id : segment.sections)
    {
        const Ld65Section & section = m_program.modules[id.module].sections[id.section];

        //  Fill before the first section is outside the segment's data.
        bytes.insert (bytes.end(), section.fill, isFirst ? areaFill : segment.fillValue);
        isFirst = false;

        for (const Cc65Fragment & fragment : section.source->fragments)
        {
            if (fragment.expr != Cc65ExprNode::kNone)
            {
                WriteExpr (id.module, fragment, bytes);
            }
            else
            {
                bytes.insert (bytes.end(), fragment.bytes.begin(), fragment.bytes.end());
                bytes.insert (bytes.end(), fragment.fillCount, segment.fillValue);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Outputs::WriteExpr
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Outputs::WriteExpr (size_t module, const Cc65Fragment & fragment, std::vector<Byte> & bytes)
{
    constexpr int  kByteBits = 8;
    int32_t        value     = m_evaluator.Evaluate (module, fragment.expr);
    bool           isSigned  = fragment.type == Cc65Format::kFragmentSignedExpr;
    std::string    problem   = m_evaluator.GetProblem();
    std::string    symbols;
    int            i         = 0;



    if (problem.empty() && !IsInRange (value, fragment.exprBytes, isSigned))
    {
        problem = value < 0 ? std::format ("The value {} does not fit in {} {}byte{}", value, fragment.exprBytes, isSigned ? "signed " : "", fragment.exprBytes == 1 ? "" : "s")
                            : std::format ("The value ${:04X} does not fit in {} {}byte{}", value, fragment.exprBytes, isSigned ? "signed " : "", fragment.exprBytes == 1 ? "" : "s");
    }

    if (!problem.empty())
    {
        symbols = m_evaluator.DescribeSymbols (module, fragment.expr, false);

        m_report.AddError (problem, { "In " + m_program.DescribePlace (module, fragment.lineInfos),
                                      symbols.empty() ? "" : "The expression uses " + symbols });
    }

    for (i = 0; i < fragment.exprBytes; i++)
    {
        bytes.push_back ((Byte) ((uint32_t) value >> (i * kByteBits)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Outputs::CheckSegments
//
//  Each segment with data has to be in a memory area.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Outputs::CheckSegments()
{
    for (const Ld65Segment & segment : m_program.segments)
    {
        std::vector<std::string>  modules;

        if (segment.size != 0 && !segment.isWritten)
        {
            for (const Ld65SectionId & id : segment.sections)
            {
                const Ld65Section & section = m_program.modules[id.module].sections[id.section];

                if (section.size != 0 && id.module != Ld65Program::kLinkerModule)
                {
                    modules.push_back ("In " + m_program.GetModuleTitle (id.module));
                }
            }

            m_report.AddError (std::format ("The configuration does not place the segment \"{}\"", segment.name), modules);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Outputs::IsInRange
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65Outputs::IsInRange (int32_t value, Byte byteCount, bool isSigned)
{
    constexpr int  kByteBits = 8;
    int64_t        limit     = (int64_t) 1 << (byteCount * kByteBits);



    return isSigned ? value >= -limit / 2 && value < limit / 2
                    : (int64_t) (uint32_t) value < limit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Outputs::GetAlignmentFill
//
//  The bytes to the next multiple of the alignment.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Ld65Outputs::GetAlignmentFill (uint32_t address, uint32_t alignment)
{
    return (alignment - address % alignment) % alignment;
}
