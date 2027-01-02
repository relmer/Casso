#pragma once

#include "Pch.h"

#include "IDisassemblyMachine.h"
#include "Debugger/DebugAddress.h"

class Apple3Mmu;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DisassemblyMachine
//
//  The Apple ///'s part of a disassembly of live memory: a SOS call, a BRK
//  with a known call number, is one line; and the indirect instruction at
//  the stop is listed with the bank and address its extended access goes
//  to.
//
////////////////////////////////////////////////////////////////////////////////

class Apple3DisassemblyMachine : public IDisassemblyMachine
{
public:
    using Peek = std::function<Byte (Word)>;

    //  Sets the stop to list the resolved access for. peek reads the CPU's view,
    //  which has the moved zero page, with no side effects.
    void  SetStop      (const Apple3Mmu & mmu, Word pc, Byte x, Byte y, const Peek & peek);
    void  ClearStop    ();

    //  The same with an access resolved earlier, and the access set.
    void  SetStopAccess    (Word pc, const DebugAddress & access) { m_stopPc = pc; m_stopAccess = access; }
    bool  TryGetStopAccess (DebugAddress & outAccess) const;

    //  The separator the resolved address is written with: ':' or '/'.
    void  SetSeparator (char separator) { m_separator = separator; }

    // IDisassemblyMachine
    bool  TryGetResolvedAccess (Word address, std::string & outText) const override;
    bool  TryGetInlineCall     (Byte opcode, Byte callNumber, std::string & outMnemonic, std::string & outName) const override;

private:
    static constexpr Byte          kBrk               = 0x00;
    static constexpr Byte          kColumnMask        = 0x1F;
    static constexpr Byte          kIndexedIndirect   = 0x01;    // (zp,X)
    static constexpr Byte          kIndirectIndexed   = 0x11;    // (zp),Y
    static constexpr const char *  kSosMnemonic       = "SOS";

    std::optional<Word>  m_stopPc;
    DebugAddress         m_stopAccess;
    char                 m_separator = DebugAddress::kColon;
};
