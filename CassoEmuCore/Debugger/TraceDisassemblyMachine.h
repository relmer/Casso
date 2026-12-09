#pragma once

#include "Pch.h"

#include "IDisassemblyMachine.h"

struct TraceRecord;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceDisassemblyMachine
//
//  The machine's part of a disassembly of a trace entry. Inline calls come
//  from the live machine. The resolved access of an indirect instruction is
//  the space and bank the entry recorded for its access, since the machine
//  has moved on from that instruction.
//
////////////////////////////////////////////////////////////////////////////////

class TraceDisassemblyMachine : public IDisassemblyMachine
{
public:
    explicit TraceDisassemblyMachine (const IDisassemblyMachine * machine) : m_machine (machine) {}

    void  SetRecord (const TraceRecord & record);

    // IDisassemblyMachine
    bool  TryGetResolvedAccess (Word address, std::string & outText) const override;
    bool  TryGetInlineCall     (Byte opcode, Byte callNumber, std::string & outMnemonic, std::string & outName) const override;

private:
    static constexpr Byte  kColumnMask      = 0x1F;
    static constexpr Byte  kIndexedIndirect = 0x01;    // (zp,X)
    static constexpr Byte  kIndirectIndexed = 0x11;    // (zp),Y

    const IDisassemblyMachine  * m_machine = nullptr;
    std::optional<Word>          m_pc;
    std::string                  m_access;
};