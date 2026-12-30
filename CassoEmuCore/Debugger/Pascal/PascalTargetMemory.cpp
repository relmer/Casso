#include "Pch.h"

#include "Debugger/Pascal/PascalTargetMemory.h"
#include "Debugger/IDebugTarget.h"
#include "Debugger/Reply.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::SelectBanks
//
////////////////////////////////////////////////////////////////////////////////

void PascalTargetMemory::SelectBanks (const char * dataSpace, const char * codeSpace)
{
    m_dataSpace = dataSpace;
    m_codeSpace = codeSpace;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::TryPeekIn
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTargetMemory::TryPeekIn (const std::string & space, Word address, Byte & outValue) const
{
    bool  isInSpace = !space.empty() && address < kSpaceEnd;
    bool  read      = false;



    if (isInSpace && !m_target.TrySelectMemorySpace (space))
    {
        return false;
    }

    read = m_target.TryPeek (address, outValue);

    if (isInSpace)
    {
        m_target.TrySelectMemorySpace ({});
    }

    return read;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::TryPeekData
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTargetMemory::TryPeekData (Word address, Byte & outValue) const
{
    return TryPeekIn (m_dataSpace, address, outValue);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::TryPeekCode
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTargetMemory::TryPeekCode (Word address, Byte & outValue) const
{
    return TryPeekIn (m_codeSpace, address, outValue);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::TryPeekSpanIn
//
//  The space is selected once for the whole span, which matters for a
//  segment of several thousand bytes.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTargetMemory::TryPeekSpanIn (const std::string & space, Word first, std::span<Byte> out) const
{
    size_t  end       = (size_t) first + out.size();
    bool    isInSpace = !space.empty() && end <= kSpaceEnd;
    bool    read      = end <= 0x10000;



    if (!read || (isInSpace && !m_target.TrySelectMemorySpace (space)))
    {
        return false;
    }

    for (size_t i = 0; i < out.size() && read; i++)
    {
        read = m_target.TryPeek ((Word) (first + i), out[i]);
    }

    if (isInSpace)
    {
        m_target.TrySelectMemorySpace ({});
    }

    return read;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::TryPeekDataSpan
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTargetMemory::TryPeekDataSpan (Word first, std::span<Byte> out) const
{
    return TryPeekSpanIn (m_dataSpace, first, out);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::TryPeekCodeSpan
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTargetMemory::TryPeekCodeSpan (Word first, std::span<Byte> out) const
{
    return TryPeekSpanIn (m_codeSpace, first, out);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::IsRom
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTargetMemory::IsRom (Word address) const
{
    return m_target.GetRegion (address) == MemoryRegion::Rom;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::TryPokeData
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTargetMemory::TryPokeData (Word address, Byte value)
{
    bool  isInSpace = !m_dataSpace.empty() && address < kSpaceEnd;
    bool  wrote     = false;



    if (isInSpace && !m_target.TrySelectMemorySpace (m_dataSpace))
    {
        return false;
    }

    wrote = m_target.TryPoke (address, value);

    if (isInSpace)
    {
        m_target.TrySelectMemorySpace ({});
    }

    return wrote;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::GetPc
//
////////////////////////////////////////////////////////////////////////////////

Word PascalTargetMemory::GetPc() const
{
    return m_target.GetRegisters().pc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::GetStackPointer
//
////////////////////////////////////////////////////////////////////////////////

Byte PascalTargetMemory::GetStackPointer() const
{
    return m_target.GetRegisters().sp;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::SetStackPointer
//
////////////////////////////////////////////////////////////////////////////////

void PascalTargetMemory::SetStackPointer (Byte value)
{
    Cpu6502Registers  registers = m_target.GetRegisters();



    registers.sp = value;
    m_target.SetRegisters (registers);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::GetAccumulator
//
////////////////////////////////////////////////////////////////////////////////

Byte PascalTargetMemory::GetAccumulator() const
{
    return m_target.GetRegisters().a;
}
