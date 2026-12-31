#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ITraceBankSource
//
//  The memory an address resolves to on a machine with banked memory, for
//  the trace. ResolveTraceAddress returns the address in that memory and
//  sets the debugger's address space value and bank number, both 0 for the
//  current view. A machine without banks sets no source, and its trace
//  entries have space 0.
//
////////////////////////////////////////////////////////////////////////////////

class ITraceBankSource
{
public:
    virtual ~ITraceBankSource() = default;

    virtual Word  ResolveTraceAddress (Word address, Byte & space, Byte & bank) const = 0;
};
