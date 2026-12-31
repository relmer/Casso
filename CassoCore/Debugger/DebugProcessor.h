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

    //  The word for it in a command and in saved settings.
    static const char *  GetWord (DebugProcessor processor) { return (processor == DebugProcessor::Z80) ? "Z80" : "6502"; }

    static DebugProcessor  GetOther (DebugProcessor processor) { return (processor == DebugProcessor::Z80) ? DebugProcessor::M6502 : DebugProcessor::Z80; }

    //  Reads the word, in uppercase. 65C02 is the 6502 too.
    static bool  TryParse (const std::string & word, DebugProcessor & outProcessor)
    {
        outProcessor = (word == "Z80") ? DebugProcessor::Z80 : DebugProcessor::M6502;

        return word == "Z80" || word == "6502" || word == "65C02";
    }
};
