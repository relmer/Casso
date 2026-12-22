#pragma once

#include "Assembler.h"
#include "MockFileReader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Fixture
//
//  Assembles ca65 source and checks the bytes, or the diagnostics.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65Fixture
{
public:
    static AssemblyResult  Assemble     (const std::string & source, const AssemblerOptions & options = {});

    //  Assembles without errors to these bytes, which are in hexadecimal.
    static void            AssertBytes  (const std::string & source, const std::string & hexBytes, const AssemblerOptions & options = {});

    //  Has an error on this line that contains this text.
    static void            AssertError  (const std::string & source, int line, const std::string & text);

    static std::string     FormatErrors (const AssemblyResult & result);
};
