#include "Pch.h"

#include "Cc65/Ld65Linker.h"
#include "Cc65/Ld65CondesTables.h"
#include "Cc65/Ld65Config.h"
#include "Cc65/Ld65Evaluator.h"
#include "Cc65/Ld65DebugFile.h"
#include "Cc65/Ld65LabelFile.h"
#include "Cc65/Ld65LinkInput.h"
#include "Cc65/Ld65MapFile.h"
#include "Cc65/Ld65ModuleLoader.h"
#include "Cc65/Ld65Placement.h"
#include "Cc65/Ld65Report.h"
#include "Cc65/Ld65SectionList.h"
#include "Debugger/DebugFile.h"
#include "Debugger/DebugFileWriter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Linker::TryLink
//
//  A program that is too large has a map and no other output.
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65Linker::TryLink (const Ld65LinkInput & input, const Ld65Config & config, Ld65LinkOutput & output, Ld65Report & report)
{
    Ld65Linker  linker (input, config, report);
    bool        isLinked = linker.TryLink (output);



    if (!isLinked)
    {
        output.files.clear();
        output.labels.clear();
        output.debug.clear();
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

bool Ld65Linker::TryLink (Ld65LinkOutput & output)
{
    Ld65SectionList   sections  (m_program, m_input, m_report);
    Ld65CondesTables  condes    (m_program, m_config, sections);
    Ld65ModuleLoader  loader    (m_program, sections, condes, m_report);
    Ld65Evaluator     evaluator (m_program);
    Ld65Placement     placement (m_program, m_config, evaluator, m_report);
    Ld65Outputs       outputs   (m_program, m_config, evaluator, m_report);



    if (m_input.allowsDuplicates)
    {
        m_program.symbols.AllowDuplicates();
    }

    m_program.linkerObject = m_config.module;
    m_program.modules.push_back ({ &m_program.linkerObject });

    AddCommandLine();
    AddConfigSymbols (false);
    loader.Load (m_input);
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

    output.hasUndefinedSymbols = std::ranges::any_of (m_program.symbols.GetSymbols(), [] (const Ld65Symbol & symbol)
    {
        return !symbol.IsDefined() && !symbol.references.empty();
    });

    if (m_input.hasMapFile && IsOnlyTooLarge())
    {
        output.map = Ld65MapFile (m_program, evaluator, m_input.configPath, m_input.isVerboseMap).WriteShort();
    }

    if (!m_report.HasErrors())
    {
        output.files        = outputs.Write();
        output.startAddress = m_config.startAddress;
    }

    if (!m_report.HasErrors() && !output.hasUndefinedSymbols && (m_input.hasMapFile || m_input.hasLabelFile))
    {
        CheckExportValues (evaluator);
    }

    if (!m_report.HasErrors())
    {
        WriteTexts (evaluator, output);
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
//  Ld65Linker::CheckAssertions
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Linker::CheckAssertions (Ld65Evaluator & evaluator)
{
    for (size_t module : m_program.linkOrder)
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

                m_report.AddWarning (std::format ("The symbol \"{}\" is exported and imported with different address sizes", symbol.name),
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
//  Ld65Linker::CheckExportValues
//
//  A map and a label file list exports that no output file uses, so an export
//  without a value is found here.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Linker::CheckExportValues (Ld65Evaluator & evaluator)
{
    for (const Ld65Symbol & symbol : m_program.symbols.GetSymbols())
    {
        if (!symbol.IsDefined())
        {
            continue;
        }

        const Ld65Definition & definition = symbol.definitions.front();

        if (definition.expr != Cc65ExprNode::kNone)
        {
            evaluator.Evaluate (definition.module, definition.expr);

            if (!evaluator.GetProblem().empty())
            {
                m_report.AddError (evaluator.GetProblem(), { "In " + m_program.DescribePlace (definition.module, definition.lines) });
            }
        }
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





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Linker::WriteTexts
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Linker::WriteTexts (Ld65Evaluator & evaluator, Ld65LinkOutput & output)
{
    if (m_input.hasMapFile)
    {
        output.map = Ld65MapFile (m_program, evaluator, m_input.configPath, m_input.isVerboseMap).Write();
    }

    if (m_input.hasLabelFile)
    {
        output.labels = Ld65LabelFile (m_program, evaluator).Write();
    }

    if (m_input.hasDebugFile)
    {
        output.debug = DebugFileWriter::FormatLinked (Ld65DebugFile (m_program, m_input, evaluator).Build());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Linker::IsOnlyTooLarge
//
//  ld65 writes the map of a program that does not fit, so its segments can be
//  moved. A program with another error has no map.
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65Linker::IsOnlyTooLarge()
{
    bool  isTooLarge = std::ranges::any_of (m_program.areas, [] (const Ld65Area & area) { return area.isOverflowed; });
    bool  isPlaced   = std::ranges::all_of (m_program.areas, [] (const Ld65Area & area) { return area.isPlaced; });
    bool  hasSymbols = std::ranges::all_of (m_program.symbols.GetSymbols(), [&] (const Ld65Symbol & symbol)
    {
        return symbol.definitions.size() == 1 || (symbol.definitions.empty() && (symbol.references.empty() || !HasOutput()));
    });



    return isTooLarge && isPlaced && hasSymbols;
}
