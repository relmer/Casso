#include "Pch.h"

#include "Ca65Fixture.h"
#include "DiagnosticFormatter.h"
#include "TestCpu65C02.h"
#include "Core/TextEncoding.h"
#include "TestHelpers.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Fixture::Assemble
//
////////////////////////////////////////////////////////////////////////////////

AssemblyResult Ca65Fixture::Assemble (const std::string & source, const AssemblerOptions & options)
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

void Ca65Fixture::AssertError (const std::string & source, int line, const std::string & text)
{
    AssemblyResult  result  = Assemble (source);
    bool            isFound = false;



    for (const AssemblyError & error : result.errors)
    {
        isFound = isFound || (error.lineNumber == line && error.message.find (text) != std::string::npos);
    }

    Assert::IsFalse (result.success, L"The source assembled without errors");
    Assert::IsTrue  (isFound, TextEncoding::Utf8ToWide (FormatErrors (result)).c_str());
}
