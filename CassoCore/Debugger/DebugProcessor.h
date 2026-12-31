#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProcessor
//
//  The processor a debugger command, breakpoint, or step is for, on a machine
//  with a Z80 card.
//
////////////////////////////////////////////////////////////////////////////////

enum class DebugProcessor : Byte
{
    M6502,
    Z80,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProcessorText
//
//  A Z80 address in text always has a prefix, and a 6502 address never does.
//
////////////////////////////////////////////////////////////////////////////////

class DebugProcessorText
{
public:
    static std::string  GetPrefix (DebugProcessor processor, char separator = ':')
    {
        return (processor == DebugProcessor::Z80) ? std::string ("Z80") + separator : std::string();
    }
};
