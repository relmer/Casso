#include "Pch.h"

#include "Apple3DisassemblyMachine.h"
#include "Apple3Mmu.h"
#include "SosCallNames.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DisassemblyMachine::SetStop
//
//  The NMOS 6502's indirect instructions are column 1 of the opcode table:
//  (zp,X) in the even rows and (zp),Y in the odd ones. The pointer is read
//  from the zero page in use, and the MMU resolves the access as the CPU
//  will when the instruction runs.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3DisassemblyMachine::SetStop (
    const Apple3Mmu  & mmu,
    Word               pc,
    Byte               x,
    Byte               y,
    const Peek       & peek)
{
    Byte          opcode    = peek (pc);
    Byte          column    = (Byte) (opcode & kColumnMask);
    Byte          pointer   = peek ((Word) (pc + 1));
    Word          effective = 0;
    DebugAddress  access;



    ClearStop();

    if (column != kIndexedIndirect && column != kIndirectIndexed)
    {
        return;
    }

    if (column == kIndexedIndirect)
    {
        pointer = (Byte) (pointer + x);
    }

    effective = (Word) (peek (pointer) | (peek ((Byte) (pointer + 1)) << 8));

    if (column == kIndirectIndexed)
    {
        effective = (Word) (effective + y);
    }

    if (!mmu.TryResolveExtendedAccess ((Byte) (pointer + 1), effective, access))
    {
        return;
    }

    SetStopAccess (pc, access);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DisassemblyMachine::ClearStop
//
////////////////////////////////////////////////////////////////////////////////

void Apple3DisassemblyMachine::ClearStop()
{
    m_stopPc.reset();
    m_stopAccess = DebugAddress();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DisassemblyMachine::TryGetStopAccess
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3DisassemblyMachine::TryGetStopAccess (DebugAddress & outAccess) const
{
    outAccess = m_stopAccess;
    return m_stopPc.has_value();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DisassemblyMachine::TryGetResolvedAccess
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3DisassemblyMachine::TryGetResolvedAccess (Word address, std::string & outText) const
{
    if (m_stopPc != address)
    {
        return false;
    }

    outText = m_stopAccess.Format (m_separator);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DisassemblyMachine::TryGetInlineCall
//
//  A BRK followed by a SOS call number. A BRK followed by any other byte is
//  listed as a BRK.
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3DisassemblyMachine::TryGetInlineCall (
    Byte           opcode,
    Byte           callNumber,
    std::string  & outMnemonic,
    std::string  & outName) const
{
    const char  * name = SosCallNames::GetName (callNumber);



    if (opcode != kBrk || name == nullptr)
    {
        return false;
    }

    outMnemonic = kSosMnemonic;
    outName     = name;
    return true;
}





