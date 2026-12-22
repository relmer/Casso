#include "Pch.h"

#include "Cc65/Ld65ModuleLoader.h"
#include "Cc65/Ld65CondesTables.h"
#include "Cc65/Ld65LinkInput.h"
#include "Cc65/Ld65Program.h"
#include "Cc65/Ld65Report.h"
#include "Cc65/Ld65SectionList.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ModuleLoader::Ld65ModuleLoader
//
////////////////////////////////////////////////////////////////////////////////

Ld65ModuleLoader::Ld65ModuleLoader (Ld65Program & program, Ld65SectionList & sections, Ld65CondesTables & condes, Ld65Report & report) :
    m_program  (program),
    m_sections (sections),
    m_condes   (condes),
    m_report   (report)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ModuleLoader::Load
//
//  A library outside a group is searched once, at its place on the command line.
//  The libraries of a group are searched together at the end of the group.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ModuleLoader::Load (const Ld65LinkInput & input)
{
    bool  isInGroup = false;



    for (const Ld65LinkStep & step : input.steps)
    {
        if (step.kind == Ld65LinkStep::Kind::Object)
        {
            AddSections (AddSymbols (input.objects[step.index], nullptr));
        }
        else if (step.kind == Ld65LinkStep::Kind::Library)
        {
            const Cc65Library & library = input.libraries[step.index];

            m_open.push_back ({ &library, std::vector<size_t> (library.modules.size(), kNotAdded) });
        }
        else
        {
            isInGroup = step.kind == Ld65LinkStep::Kind::StartGroup;
        }

        if (!isInGroup)
        {
            ResolveLibraries();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ModuleLoader::ResolveLibraries
//
//  A module can need a symbol of a module before it, so the search is repeated
//  until it adds nothing. The sections are in the order of the libraries, and not
//  in the order the modules were needed.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ModuleLoader::ResolveLibraries()
{
    size_t  added = 0;



    do
    {
        added = 0;

        for (OpenLibrary & open : m_open)
        {
            added += AddNeededModules (open);
        }
    } while (added > 0);

    for (const OpenLibrary & open : m_open)
    {
        for (size_t module : open.modules)
        {
            if (module != kNotAdded)
            {
                AddSections (module);
            }
        }
    }

    m_open.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ModuleLoader::AddNeededModules
//
////////////////////////////////////////////////////////////////////////////////

size_t Ld65ModuleLoader::AddNeededModules (OpenLibrary & open)
{
    size_t  added = 0;
    size_t  index = 0;



    for (index = 0; index < open.modules.size(); index++)
    {
        const Cc65Object & object = open.library->modules[index];

        if (open.modules[index] == kNotAdded && IsNeeded (object))
        {
            open.modules[index] = AddSymbols (object, open.library);
            added++;
        }
    }

    return added;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ModuleLoader::IsNeeded
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65ModuleLoader::IsNeeded (const Cc65Object & object) const
{
    return std::ranges::any_of (object.exports, [&] (const Cc65Symbol & symbol)
    {
        return m_program.symbols.IsUnresolved (object.GetString (symbol.name));
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ModuleLoader::AddSymbols
//
////////////////////////////////////////////////////////////////////////////////

size_t Ld65ModuleLoader::AddSymbols (const Cc65Object & object, const Cc65Library * library)
{
    size_t  module = m_program.modules.size();



    m_program.modules.push_back ({ &object, library });
    m_program.modules[module].isValid = IsObjectValid (object);

    if (!m_program.modules[module].isValid)
    {
        m_report.AddError ("The object file is damaged", { "In " + m_program.GetModuleTitle (module) });
    }
    else
    {
        for (const Cc65Import & import : object.imports)
        {
            const std::string      & name  = object.GetString (import.name);
            std::vector<uint32_t>    lines = !import.referenceLines.empty() ? import.referenceLines : import.definitionLines;

            m_program.symbols.AddReference (name, { module, import.addressSize, std::move (lines), &import });
            m_program.modules[module].symbols.push_back (m_program.symbols.GetIndex (name));
        }

        for (const Cc65Symbol & symbol : object.exports)
        {
            AddExport (module, symbol);
            m_condes.AddEntries (module, symbol);
        }
    }

    return module;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ModuleLoader::AddExport
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ModuleLoader::AddExport (size_t module, const Cc65Symbol & symbol)
{
    Ld65Definition  definition;



    definition.module      = module;
    definition.addressSize = symbol.addressSize;
    definition.lines       = symbol.definitionLines;
    definition.isLabel     = (symbol.flags & Cc65Format::kSymbolIsLabel) != 0;
    definition.hasCondes   = !symbol.condes.empty();

    if ((symbol.flags & Cc65Format::kSymbolIsExpr) != 0)
    {
        definition.expr = symbol.expr;
    }
    else
    {
        definition.value = (int32_t) symbol.value;
    }

    m_program.symbols.AddDefinition (m_program.modules[module].object->GetString (symbol.name), std::move (definition));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ModuleLoader::AddSections
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ModuleLoader::AddSections (size_t module)
{
    const Cc65Object & object = *m_program.modules[module].object;



    m_program.linkOrder.push_back (module);

    if (m_program.modules[module].isValid)
    {
        for (const Cc65Section & section : object.sections)
        {
            m_sections.Add (module, section, object.GetString (section.name));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ModuleLoader::IsObjectValid
//
//  Each operand is in the object. Segment and memory area operands are only for
//  the expressions that the linker adds.
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65ModuleLoader::IsObjectValid (const Cc65Object & object)
{
    return std::ranges::all_of (object.exprs, [&] (const Cc65ExprNode & node)
    {
        bool  isSection = node.op == Cc65Format::kExprSection && node.number < object.sections.size();
        bool  isImport  = node.op == Cc65Format::kExprSymbol  && node.number < object.imports.size();
        bool  isOther   = node.op == Cc65Format::kExprLiteral || (node.op & Cc65Format::kExprTypeMask) != Cc65Format::kExprLeaf;

        return isSection || isImport || isOther;
    });
}
