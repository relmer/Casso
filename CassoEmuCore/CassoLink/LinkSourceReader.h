#pragma once

#include "Pch.h"

#include "AssemblerTypes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkSourceReader
//
//  The assembler's include files for the link program's sources, which are
//  compiled into the core and not read from disk: DiagCommon.s, the code
//  every diagnostics module includes. Any other file is a failed read.
//
////////////////////////////////////////////////////////////////////////////////

class LinkSourceReader : public FileReader
{
public:
    static constexpr const char * kpszDiagCommon = "DiagCommon.s";

    FileReadResult  ReadFile (const std::string & filename, const std::string & baseDir) override;
};
