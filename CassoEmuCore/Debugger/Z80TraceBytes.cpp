#include "Pch.h"

#include "Debugger/Z80TraceBytes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80TraceBytes::GetRegisters
//
////////////////////////////////////////////////////////////////////////////////

Z80Registers Z80TraceBytes::GetRegisters() const
{
    return m_record.z80.GetRegisters (m_record.pc);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80TraceBytes::TryPeek
//
////////////////////////////////////////////////////////////////////////////////

bool Z80TraceBytes::TryPeek (Word address, Byte & value) const
{
    const Byte  bytes[] = { m_record.opcode, m_record.op1, m_record.op2, m_record.op3 };
    Word        offset  = (Word) (address - m_record.pc);
    bool        isKept  = offset < std::size (bytes);



    value = isKept ? bytes[offset] : (Byte) 0;
    return isKept;
}
