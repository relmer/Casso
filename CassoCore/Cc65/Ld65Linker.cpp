#include "Pch.h"

#include "Cc65/Ld65Linker.h"
#include "Cc65/Ld65CondesTables.h"
#include "Cc65/Ld65Config.h"
#include "Cc65/Ld65Evaluator.h"
#include "Cc65/Ld65Placement.h"
#include "Cc65/Ld65Report.h"
#include "Cc65/Ld65SectionList.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Linker::TryLink
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65Linker::TryLink (const Ld65LinkInput & input, const Ld65Config & config, std::vector<Ld65OutputFile> & files, Ld65Report & report)
{
    Ld65Linker  linker (input, config, report);
    bool        isLinked = linker.TryLink (files);



    if (!isLinked)
    {
        files.clear();
    }

    return isLinked;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Linker::Ld65Linker
//
////////////////////////////////////////////////////////////////////////////////

Ld65Linker::Ld65Linker (const Ld65LinkInput & input, const Ld65Config & config, Ld65Report & report) :
    m_input  (input),
    m_config (config),
    m_report (report)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Linker::TryLink
//
//  The addresses are calculated even with a duplicate symbol, so one link
//  reports as many of the errors as it can.
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65Linker::TryLink (std::vector<Ld65OutputFile> & files)
{
    Ld65SectionList   sections  (m_program, m_report);
    Ld65CondesTables  condes    (m_program, m_config, sections);
    Ld65Evaluator     evaluator (m_program);
    Ld65Placement     placement (m_program, m_config, evaluator, m_report);
    Ld65Outputs       outputs   (m_program, m_config, evaluator, m_report);



    m_program.linkerObject = m_config.module;
    m_program.modules.reserve (m_input.objects.size() + 1);
    m_program.modules.push_back ({ &m_program.linkerObject });

    AddCommandLine();
    AddConfigSymbols (false);

    for (const Cc65Object & object : m_input.objects)
    {
        AddObject (object, sections, condes);
    }

    condes.Create();
    AddConfigSymbols (true);

    if (!m_report.HasErrors() && placement.TryPlace())
    {
        ReportDuplicates();

        if (HasOutput())
        {
            ReportUnresolved();
        }

        CheckAssertions (evaluator);
        CheckAddressSizes();
    }
    else
    {
        ReportDuplicates();
    }

    if (!m_report.HasErrors())
    {
        files = outputs.Write();
    }

    return !m_report.HasErrors();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Linker::AddCommandLine
//
//  The symbols of the command line and the configuration's references.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Linker::AddCommandLine()
{
    Ld65Module & linker = m_program.modules[Ld65Program::kLinkerModule];



    for (const Ld65SymbolValue & definition : m_input.definitions)
    {
        m_program.AddLinkerConstant (definition.name, (uint32_t) definition.value, {});
    }

    for (const Ld65ForcedImport & forced : m_input.forcedImports)
    {
        m_program.symbols.AddReference (forced.name, { Ld65Program::kLinkerModule, forced.addressSize });
    }

    for (const Cc65Import & import : m_config.module.imports)
    {
        const std::string & name = m_config.module.GetString (import.name);

        m_program.symbols.AddReference (name, { Ld65Program::kLinkerModule, import.addressSize, import.referenceLines });
        linker.symbols.push_back (m_program.symbols.GetIndex (name));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Linker::AddConfigSymbols
//
//  A weak symbol is added only when nothing else defines it.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Linker::AddConfigSymbols (bool isWeak)
{
    for (const Ld65ConfigSymbol & symbol : m_config.symbols)
    {
        if (symbol.isWeak == isWeak && !(isWeak && m_program.symbols.GetSymbol (m_program.symbols.GetIndex (symbol.name)).IsDefined()))
        {
            m_program.symbols.AddDefinition (symbol.name, { Ld65Program::kLinkerModule, symbol.expr, 0, symbol.addressSize, symbol.lines });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Linker::AddObject
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Linker::AddObject (const Cc65Object & object, Ld65SectionList & sections, Ld65CondesTables & condes)
{
    size_t  module = m_program.modules.size();



    m_program.modules.push_back ({ &object });

    if (!IsObjectValid (object))
    {
        m_report.AddError ("The object file is damaged", { "In " + object.title });
    }
    else
    {
        for (const Cc65Import & import : object.imports)
        {
            const std::string      & name  = object.GetString (import.name);
            std::vector<uint32_t>    lines = !import.referenceLines.empty() ? import.referenceLines : import.definitionLines;

            m_program.symbols.AddReference (name, { module, import.addressSize, std::move (lines) });
            m_program.modules[module].symbols.push_back (m_program.symbols.GetIndex (name));
        }

        for (const Cc65Symbol & symbol : object.exports)
        {
            AddExport (module, symbol);
            condes.AddEntries (module, symbol);
        }

        for (const Cc65Section & section : object.sections)
        {
            sections.Add (module, section, object.GetString (section.name));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Linker::AddExport
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Linker::AddExport (size_t module, const Cc65Symbol & symbol)
{
    Ld65Definition  definition;



    definition.module      = module;
    definition.addressSize = symbol.addressSize;
    definition.lines       = symbol.definitionLines;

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
//  Ld65Linker::IsObjectValid
//
//  Each operand is in the object. Segment and memory area operands are only for
//  the expressions that the linker adds.
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65Linker::IsObjectValid (const Cc65Object & object)
{
    return std::ranges::all_of (object.exprs, [&] (const Cc65ExprNode & node)
    {
        bool  isSection = node.op == Cc65Format::kExprSection && node.number < object.sections.size();
        bool  isImport  = node.op == Cc65Format::kExprSymbol  && node.number < object.imports.size();
        bool  isOther   = node.op == Cc65Format::kExprLiteral || (node.op & Cc65Format::kExprTypeMask) != Cc65Format::kExprLeaf;

        return isSection || isImport || isOther;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Linker::CheckAssertions
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Linker::CheckAssertions (Ld65Evaluator & evaluator)
{
    size_t  module = 0;



    for (module = 0; module < m_program.modules.size(); module++)
    {
        const Cc65Object & object = *m_program.modules[module].object;

        for (const Cc65Assertion & assertion : object.assertions)
        {
            std::string  text      = object.GetString (assertion.message);
            std::string  place     = "In " + m_program.DescribePlace (module, assertion.lineInfos);
            bool         isConst   = evaluator.IsConst (module, assertion.expr);
            bool         isPassed  = isConst && evaluator.Evaluate (module, assertion.expr) != 0;
            bool         isWarning = assertion.action == kWarning || assertion.action == kLinkWarning;

            if (!evaluator.GetProblem().empty())
            {
                m_report.AddError (evaluator.GetProblem(), { place });
            }
            else if (!isConst)
            {
                m_report.AddWarning ("An assertion can't be evaluated: " + text, { place });
            }
            else if (assertion.action > kLinkError)
            {
                m_report.AddError ("The object file is damaged", { place });
            }
            else if (!isPassed && isWarning)
            {
                m_report.AddWarning ("Assertion failed: " + text, { place });
            }
            else if (!isPassed)
            {
                m_report.AddError ("Assertion failed: " + text, { place });
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Linker::CheckAddressSizes
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Linker::CheckAddressSizes()
{
    for (const Ld65Symbol & symbol : m_program.symbols.GetSymbols())
    {
        for (const Ld65Reference & reference : symbol.references)
        {
            if (symbol.IsDefined() && symbol.definitions.front().addressSize != reference.addressSize)
            {
                const Ld65Definition & definition = symbol.definitions.front();

                m_report.AddWarning (std::format ("The symbol \"{}\" has two address sizes", symbol.name),
                                     { std::format ("Exported as {} in {}",  DescribeAddressSize (definition.addressSize),
                                                    m_program.DescribePlace (definition.module, definition.lines)),
                                       std::format ("Imported as {} in {}", DescribeAddressSize (reference.addressSize),
                                                    m_program.DescribePlace (reference.module, reference.lines)) });
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Linker::ReportDuplicates
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Linker::ReportDuplicates()
{
    for (const Ld65Symbol & symbol : m_program.symbols.GetSymbols())
    {
        std::vector<std::string>  places;

        if (symbol.definitions.size() > 1)
        {
            for (const Ld65Definition & definition : symbol.definitions)
            {
                places.push_back ("In " + m_program.DescribePlace (definition.module, definition.lines));
            }

            m_report.AddError (std::format ("The symbol \"{}\" is defined more than once", symbol.name), places);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Linker::ReportUnresolved
//
//  In alphabetical order.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Linker::ReportUnresolved()
{
    std::map<std::string, std::vector<std::string>>  unresolved;



    for (const Ld65Symbol & symbol : m_program.symbols.GetSymbols())
    {

        if (!symbol.IsDefined() && !symbol.references.empty())
        {
            for (const Ld65Reference & reference : symbol.references)
            {
                unresolved[symbol.name].push_back ("Used in " + m_program.DescribePlace (reference.module, reference.lines));
            }
        }
    }

    for (const auto & [name, places] : unresolved)
    {
        m_report.AddError (std::format ("The symbol \"{}\" is not defined", name), places);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Linker::HasOutput
//
//  An undefined symbol matters only when a file is written.
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65Linker::HasOutput() const
{
    return std::ranges::any_of (m_config.files, [] (const std::string & path) { return !path.empty(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Linker::DescribeAddressSize
//
////////////////////////////////////////////////////////////////////////////////

const char * Ld65Linker::DescribeAddressSize (Byte size)
{
    const char * text = "default";



    switch (size)
    {
    case Cc65Format::kAddressZeroPage:  text = "zeropage";  break;
    case Cc65Format::kAddressAbsolute:  text = "absolute";  break;
    case Cc65Format::kAddressFar:       text = "far";       break;
    case Cc65Format::kAddressLong:      text = "long";      break;
    default:                                                break;
    }

    return text;
}
