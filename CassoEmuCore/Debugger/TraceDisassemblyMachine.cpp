#include "Pch.h"

#include "Debugger/TraceDisassemblyMachine.h"

#include "Debugger/DebugAddress.h"
#include "Debugger/Reply.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceDisassemblyMachine::SetRecord
//
//  An indirect instruction whose access the entry recorded in a space other
//  than the current view gets that address as its resolved access.
//
////////////////////////////////////////////////////////////////////////////////

void TraceDisassemblyMachine::SetRecord (const TraceRecord & record)
{
    Byte  column     = (Byte) (record.opcode & kColumnMask);
    bool  isIndirect = column == kIndexedIndirect || column == kIndirectIndexed;



    m_pc.reset();
    m_access.clear();

    if (m_machine == nullptr || !record.hasAccess || !isIndirect || record.accessSpace.IsCurrentView())
    {
        return;
    }

    m_pc     = record.pc;
    m_access = record.accessSpace.Format (DebugAddress::kColon);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceDisassemblyMachine::TryGetResolvedAccess
//
////////////////////////////////////////////////////////////////////////////////

bool TraceDisassemblyMachine::TryGetResolvedAccess (Word address, std::string & outText) const
{
    if (m_pc != address)
    {
        return false;
    }

    outText = m_access;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceDisassemblyMachine::TryGetInlineCall
//
////////////////////////////////////////////////////////////////////////////////

bool TraceDisassemblyMachine::TryGetInlineCall (
    Byte           opcode,
    Byte           callNumber,
    std::string  & outMnemonic,
    std::string  & outName) const
{
    return m_machine != nullptr && m_machine->TryGetInlineCall (opcode, callNumber, outMnemonic, outName);
}




