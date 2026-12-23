#include "Pch.h"

#include "Ca65Fixture.h"
#include "DiagnosticFormatter.h"
#include "TestCpu65C02.h"
#include "Core/TextEncoding.h"
#include "TestHelpers.h"
#include "Cc65/Cc65ObjectReader.h"
#include "Cc65/Configs/Ld65BuiltInConfigs.h"
#include "Cc65/Ld65ConfigParser.h"
#include "Cc65/Ld65Linker.h"
#include "Cc65/Ld65LinkInput.h"
#include "Cc65/Ld65Report.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Fixture::Assemble
//
////////////////////////////////////////////////////////////////////////////////

AssemblyResult Ca65Fixture::Assemble (const std::string & source, const AssemblerOptions & options)
{
    AssemblyResult  result = AssembleObject (source, options);



    if (result.success)
    {
        Link (options, result);
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Fixture::Link
//
//  Replaces the object file in the result with the linked program.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Fixture::Link (const AssemblerOptions & options, AssemblyResult & result)
{
    const std::string         * text     = Ld65BuiltInConfigs::Find ("apple2-asm.cfg");
    Ld65ConfigParser::Settings  settings;
    Ld65Config                  config;
    Ld65LinkInput               input;
    Ld65LinkOutput              output;
    Ld65Report                  report;
    Cc65Object                  object;
    std::string                 problem;



    Assert::IsNotNull (text);
    Assert::IsTrue (Cc65ObjectReader::TryRead (result.bytes, object, problem), TextEncoding::Utf8ToWide (problem).c_str());

    for (Cc65Section & section : object.sections)
    {
        std::map<std::string, uint32_t>::const_iterator  origin = result.segmentOrigins.find (object.GetString (section.name));

        if (origin != result.segmentOrigins.end())
        {
            section.originAddress = origin->second;
        }
    }

    settings.outputFile      = "game";
    settings.hasStartAddress = options.startAddress.has_value();
    settings.startAddress    = options.startAddress.value_or ((Word) 0);

    input.AddObject (std::move (object));

    Assert::IsTrue (Ld65ConfigParser::TryParse (*text, settings, config, report));

    result.success = Ld65Linker::TryLink (input, config, output, report);
    result.bytes.clear();

    if (result.success)
    {
        Assert::AreEqual ((size_t) 1, output.files.size());

        result.bytes        = output.files[0].bytes;
        result.startAddress = (Word) output.files[0].address;
        result.endAddress   = (Word) (result.startAddress + result.bytes.size());
    }
    else
    {
        AddLinkErrors (report.GetText(), result);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Fixture::AddLinkErrors
//
//  Each line after an error has a place, such as "game.s(2)".
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Fixture::AddLinkErrors (const std::string & report, AssemblyResult & result)
{
    std::istringstream  stream (report);
    std::string         line;
    AssemblyError       error;
    size_t              open = 0;



    while (std::getline (stream, line))
    {
        open = line.rfind ('(');

        if (line.starts_with ("Error: "))
        {
            error         = {};
            error.message = line;
            result.errors.push_back (error);
        }
        else if (!result.errors.empty() && open != std::string::npos && line.ends_with (")"))
        {
            result.errors.back().lineNumber = std::atoi (line.c_str() + open + 1);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Fixture::AssembleObject
//
////////////////////////////////////////////////////////////////////////////////

AssemblyResult Ca65Fixture::AssembleObject (const std::string & source, const AssemblerOptions & options)
{
    TestCpu           cpu;
    TestCpu65C02      cmos;
    AssemblerOptions  ca65 = options;



    cpu.InitForTest();
    ca65.dialect = DialectId::Ca65;

    return Assembler (cpu.GetInstructionSet(), cmos.GetInstructionSet(), ca65).Assemble (source);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Fixture::FormatErrors
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65Fixture::FormatErrors (const AssemblyResult & result)
{
    std::string  text;



    for (const AssemblyError & error : result.errors)
    {
        text += DiagnosticFormatter::Format (error, "test.s", DiagnosticSeverity::Error) + "\n";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Fixture::AssertBytes
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Fixture::AssertBytes (const std::string & source, const std::string & hexBytes, const AssemblerOptions & options)
{
    AssemblyResult  result = Assemble (source, options);
    std::string     actual;



    for (Byte value : result.bytes)
    {
        actual += std::format ("{:02x}", value);
    }

    Assert::IsTrue   (result.success, TextEncoding::Utf8ToWide (FormatErrors (result)).c_str());
    Assert::AreEqual (hexBytes, actual);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Fixture::AssertError
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Fixture::AssertError (const std::string & source, int line, const std::string & text, const AssemblerOptions & options)
{
    AssemblyResult  result  = Assemble (source, options);
    bool            isFound = false;



    for (const AssemblyError & error : result.errors)
    {
        isFound = isFound || (error.lineNumber == line && error.message.find (text) != std::string::npos);
    }

    Assert::IsFalse (result.success, L"The source assembled without errors");
    Assert::IsTrue  (isFound, TextEncoding::Utf8ToWide (FormatErrors (result)).c_str());
}
