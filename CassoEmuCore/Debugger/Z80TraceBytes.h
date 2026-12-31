#pragma once

#include "Pch.h"

#include "Debugger/IDebugExpressionContext.h"
#include "Debugger/Reply.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80TraceBytes
//
//  The memory a Z80 instruction in the trace ran from, for Z80AccessPredictor: the
//  bytes in its entry. The rest of memory can't be read, since it can have
//  changed.
//
////////////////////////////////////////////////////////////////////////////////

class Z80TraceBytes : public IDebugExpressionContext
{
public:
    explicit Z80TraceBytes (const TraceRecord & record) : m_record (record) {}

    //  The registers before the instruction, 0 for those not in the trace.
    Z80Registers  GetRegisters() const;

    // IDebugExpressionContext
    bool  TryGetRegister   (const std::string & name, Word & value) const override   { return m_record.z80.TryGet (name, m_record.pc, value); }
    bool  TryPeek          (Word address, Byte & value) const override;
    bool  TryResolveSymbol (const std::string & name, Word & address) const override { (void) name; address = 0; return false; }
    bool  IsZ80            () const override                                         { return true; }

private:
    const TraceRecord  & m_record;
};
