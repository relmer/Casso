#pragma once

#include "Debugger/Pascal/PascalTree.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalRoutine
//
//  A predeclared procedure or function, as the decompiler has it: its identifier,
//  its result, and what each parameter is. The code to call one is a CSP, an
//  instruction such as ABI, or a call to the operating system or a library unit.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalRoutine
{
    static constexpr size_t  kMaxParameters = 6;

    const char                                   * identifier = nullptr;
    PascalValueClass                               result     = PascalValueClass::None;
    std::array<PascalValueClass, kMaxParameters>   parameters {};

    static const PascalRoutine *  Find (std::string_view identifier);
};
