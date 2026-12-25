#include "Pch.h"

#include "Cc65/Ld65SectionList.h"
#include "Cc65/Ld65LinkInput.h"
#include "Cc65/Ld65Program.h"
#include "Cc65/Ld65Report.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65SectionList::Ld65SectionList
//
////////////////////////////////////////////////////////////////////////////////

Ld65SectionList::Ld65SectionList (Ld65Program & program, const Ld65LinkInput & input, Ld65Report & report) :
    m_program (program),
    m_input   (input),
    m_report  (report)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65SectionList::Add
//
////////////////////////////////////////////////////////////////////////////////

void Ld65SectionList::Add (size_t module, const Cc65Section & source, const std::string & segmentName)
{
    constexpr uint64_t   kMaxSegmentSize = 0x1000000;
    size_t               index           = m_program.GetSegment (segmentName, source.addressSize);
    Ld65Segment        & segment         = m_program.segments[index];
    Ld65Module         & owner           = m_program.modules[module];
    std::string          title           = module == Ld65Program::kLinkerModule ? "a table that the linker adds" : m_program.GetModuleTitle (module);
    uint64_t             size            = MeasureSection (source);
    uint32_t             alignment       = std::max (source.alignment, 1u);
    Ld65Section          section;



    section.segment = index;
    section.source  = &source;

    if (segment.addressSize != source.addressSize)
    {
        m_report.AddError (std::format ("The segment \"{}\" has different address sizes in different modules", segmentName),
                           { std::format ("The address size in {} differs from the one in the modules before it.", title) });
    }

    if (source.alignment == 0)
    {
        m_report.AddError ("The object file is damaged", { "In " + title });
    }

    section.fill = (alignment - segment.size % alignment) % alignment;

    if (size > kMaxSegmentSize || segment.size + (uint64_t) section.fill + size > kMaxSegmentSize)
    {
        m_report.AddError (std::format ("The segment \"{}\" is larger than ${:X} bytes", segmentName, kMaxSegmentSize), { "In " + title });
    }
    else
    {
        section.offset = segment.size + section.fill;
        section.size   = (uint32_t) size;
        segment.size   = section.offset + section.size;

        segment.sections.push_back ({ module, owner.sections.size() });
        JoinAlignment (index, alignment, title);
    }

    if (m_input.warnsAlignWaste && section.fill != 0)
    {
        m_report.AddWarning (std::format ("Aligning the segment \"{}\" adds {} {}", segmentName, section.fill, section.fill == 1 ? "byte" : "bytes"), { "Before " + title });
    }

    //  The module's section numbers are indices, so one with an error is in
    //  the list too.
    owner.sections.push_back (section);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65SectionList::JoinAlignment
//
//  A segment's alignment is a multiple of the alignment of each section.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65SectionList::JoinAlignment (size_t index, uint32_t alignment, const std::string & title)
{
    constexpr uint64_t    kMaxAlignment   = 0x10000;
    constexpr uint64_t    kLargeAlignment = 0x101;
    Ld65Segment         & segment         = m_program.segments[index];
    uint64_t              joined          = std::lcm ((uint64_t) segment.alignment, (uint64_t) alignment);



    if (joined > kMaxAlignment)
    {
        m_report.AddError (std::format ("The alignment of the segment \"{}\" is ${:X}, and the limit is ${:X}", segment.name, joined, kMaxAlignment),
                           { "The last module that sets it is " + title });
    }
    else
    {
        if (!m_input.allowsLargeAlignment && joined >= kLargeAlignment && joined > segment.alignment && joined > alignment)
        {
            m_report.AddWarning (std::format ("The segment \"{}\" needs an alignment of ${:X}, because its modules' alignments are not multiples of each other", segment.name, joined),
                                 { "The last module that sets it is " + title });
        }

        segment.alignment = (uint32_t) joined;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65SectionList::MeasureSection
//
////////////////////////////////////////////////////////////////////////////////

uint64_t Ld65SectionList::MeasureSection (const Cc65Section & section)
{
    uint64_t  size = 0;



    for (const Cc65Fragment & fragment : section.fragments)
    {
        size += fragment.bytes.size() + fragment.exprBytes + fragment.fillCount;
    }

    return size;
}
