#pragma once

#include "Debugger/DebugProcessor.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProcessorAddress
//
//  A memory cell's address for each processor. On a SoftCard or a Z-RAM both
//  processors address the same memory, the Z80 at other addresses. A Premium
//  SoftCard IIe's Z80 has memory that the 6502 only addresses through its
//  auxiliary switches. An address is absent where that processor can't
//  address the cell.
//
////////////////////////////////////////////////////////////////////////////////

struct ProcessorAddress
{
    ProcessorAddress() = default;
    ProcessorAddress (Word address) : m6502 (address) {}
    ProcessorAddress (std::optional<Word> address6502, std::optional<Word> addressZ80) : m6502 (address6502), z80 (addressZ80) {}

    const std::optional<Word> &  Get       (DebugProcessor processor) const { return processor == DebugProcessor::Z80 ? z80 : m6502; }
    bool                         IsInRange (DebugProcessor processor, Word first, Word last) const { return Get (processor).has_value() && *Get (processor) >= first && *Get (processor) <= last; }

    std::optional<Word>  m6502;
    std::optional<Word>  z80;
};
