#include "Pch.h"

#include "Cc65/Ld65CondesTables.h"
#include "Cc65/Ld65Program.h"
#include "Cc65/Ld65SectionList.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65CondesTables::Ld65CondesTables
//
////////////////////////////////////////////////////////////////////////////////

Ld65CondesTables::Ld65CondesTables (Ld65Program & program, const Ld65Config & config, Ld65SectionList & sections) :
    m_program  (program),
    m_config   (config),
    m_sections (sections)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65CondesTables::AddEntries
//
//  Each byte has a table in its top bits and a priority in the others.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65CondesTables::AddEntries (size_t module, const Cc65Symbol & symbol)
{
    constexpr int        kTypeShift    = 5;
    constexpr Byte       kPriorityMask = 0x1F;
    const std::string  & name          = m_program.modules[module].object->GetString (symbol.name);
    size_t               type          = 0;
    Ld65Reference        reference;



    reference.module = module;
    reference.lines  = symbol.definitionLines;

    for (Byte entry : symbol.condes)
    {
        type = (size_t) (entry >> kTypeShift);

        if (type < Cc65Format::kCondesTypes)
        {
            m_entries[type].push_back ({ (Byte) (entry & kPriorityMask), name });

            if (!m_config.condes[type].import.empty())
            {
                m_program.symbols.AddReference (m_config.condes[type].import, reference);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65CondesTables::Create
//
////////////////////////////////////////////////////////////////////////////////

void Ld65CondesTables::Create()
{
    size_t  type = 0;



    for (type = 0; type < m_entries.size(); type++)
    {
        const Ld65CondesTable & table = m_config.condes[type];

        if (!table.segment.empty() && m_program.symbols.IsUnresolved (table.label))
        {
            CreateTable (type);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65CondesTables::CreateTable
//
//  The table is a section of the linker's module, with an expression for each
//  entry.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65CondesTables::CreateTable (size_t type)
{
    constexpr Byte          kEntryBytes = 2;
    const Ld65CondesTable & table       = m_config.condes[type];
    Ld65Module            & linker      = m_program.modules[Ld65Program::kLinkerModule];
    std::vector<Entry>    & entries     = m_entries[type];
    Cc65Section             section;
    Ld65Definition          label;



    std::ranges::sort (entries, [&table] (const Entry & left, const Entry & right)
    {
        const Entry & first  = table.isDecreasing ? right : left;
        const Entry & second = table.isDecreasing ? left  : right;

        return std::tie (first.priority, first.symbol) < std::tie (second.priority, second.symbol);
    });

    for (const Entry & entry : entries)
    {
        Cc65Fragment  fragment;

        fragment.type      = Cc65Format::kFragmentExpr;
        fragment.exprBytes = kEntryBytes;
        fragment.expr      = m_program.AddLinkerNode (Cc65Format::kExprSymbol, linker.symbols.size());

        linker.symbols.push_back (m_program.symbols.GetIndex (entry.symbol));
        section.fragments.push_back (std::move (fragment));
    }

    label.isLabel = true;
    label.lines   = table.lines;
    label.expr    = m_program.AddLinkerNode (Cc65Format::kExprSection, linker.sections.size());

    m_program.linkerSections.push_back (std::move (section));
    m_sections.Add (Ld65Program::kLinkerModule, m_program.linkerSections.back(), table.segment);
    m_program.symbols.AddDefinition (table.label, std::move (label));

    if (!table.countLabel.empty())
    {
        m_program.AddLinkerConstant (table.countLabel, (uint32_t) entries.size(), table.lines);
    }
}
