#include "Pch.h"

#include "FileTypes/Ca65SourceBuilder.h"
#include "Assembler.h"
#include "Cc65/Cc65ObjectReader.h"
#include "Cc65/Configs/Ld65BuiltInConfigs.h"
#include "Cc65/Ld65ConfigParser.h"
#include "Cc65/Ld65Linker.h"
#include "Cc65/Ld65LinkInput.h"
#include "Cc65/Ld65Report.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SourceBuilder::TryBuild
//
//  The instruction set is the program's, for the 6502 and for the 65C02 that
//  .setcpu selects.
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65SourceBuilder::TryBuild (const std::string & source, const Microcode * instructionSet, std::vector<Byte> & program, std::string & problem)
{
    AssemblerOptions  options;
    AssemblyResult    assembled;



    program.clear();

    options.warningMode      = WarningMode::NoWarn;
    options.dialect          = DialectId::Ca65;
    options.dialectSelection = DialectSelection::Stated;
    assembled                = Assembler (instructionSet, instructionSet, options).Assemble (source);

    if (!assembled.success)
    {
        problem = assembled.errors.empty() ? "it does not assemble" : std::format ("line {}: {}", assembled.errors[0].lineNumber, assembled.errors[0].message);
        return false;
    }

    return TryLink (assembled.bytes, program, problem);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SourceBuilder::TryLink
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65SourceBuilder::TryLink (std::span<const Byte> objectFile, std::vector<Byte> & program, std::string & problem)
{
    const std::string         * text     = Ld65BuiltInConfigs::Find (kConfig);
    Ld65ConfigParser::Settings  settings;
    Ld65Config                  config;
    Ld65LinkInput               input;
    Ld65LinkOutput              output;
    Ld65Report                  report;
    Cc65Object                  object;
    bool                        isLinked = false;



    if (!Cc65ObjectReader::TryRead (objectFile, object, problem))
    {
        return false;
    }

    settings.title                   = kConfig;
    settings.hasStartAddress         = true;
    settings.constants[kStackSymbol] = kStackStart;
    input.definitions.push_back ({ kStackSymbol, kStackStart });
    input.AddObject (std::move (object));

    isLinked = text != nullptr && Ld65ConfigParser::TryParse (*text, settings, config, report) && Ld65Linker::TryLink (input, config, output, report);

    if (!isLinked || output.files.empty())
    {
        problem = report.GetText();
        return false;
    }

    program = std::move (output.files[0].bytes);
    return true;
}
