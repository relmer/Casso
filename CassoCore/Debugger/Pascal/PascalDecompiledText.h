#pragma once

#include "Debugger/Pascal/PascalDeclarations.h"
#include "Debugger/Pascal/PascalSourceMap.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DecompiledProcedure
//
//  A procedure's lines in the decompiled text, from 1, and why it is there as p-code,
//  or nothing for one that is Pascal.
//
////////////////////////////////////////////////////////////////////////////////

struct DecompiledProcedure
{
    int          segment   = 0;
    int          procedure = 0;
    int          first     = 0;
    int          last      = 0;
    std::string  failure;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDecompiledText
//
//  A code file as Pascal: its lines, the p-code each was made from, and the
//  variables and types it declares.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalDecompiledText
{
    std::vector<std::string>          lines;
    std::vector<PascalLineRange>      ranges;
    std::vector<DecompiledProcedure>  procedures;
    PascalDeclarations                declarations;
    PascalDeclarations                generated;        // as they are with none of the user's labels
    std::vector<int>                  inexact;          // the lines whose p-code no Pascal makes

    const DecompiledProcedure *  Find (int segment, int procedure) const;
};
