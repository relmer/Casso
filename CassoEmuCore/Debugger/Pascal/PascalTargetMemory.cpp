#include "Pch.h"

#include "Debugger/Pascal/PascalTargetMemory.h"
#include "Debugger/IDebugTarget.h"
#include "Debugger/Pascal/PascalInterpreterTable.h"
#include "Debugger/Reply.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::SelectInterpreter
//
////////////////////////////////////////////////////////////////////////////////

void PascalTargetMemory::SelectInterpreter (const PascalInterpreterInfo * info)
{
    bool  is128K = info != nullptr && info->is128K;



    m_dataSpace   = is128K ? "MAIN" : "";
    m_codeSpace   = is128K ? "AUX"  : "";
    m_isApple3    = info != nullptr && info->IsApple3();
    m_dataPointer = (info != nullptr) ? info->mp : (Byte) 0;
    m_interpreterBank.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::FindInterpreterBank
//
////////////////////////////////////////////////////////////////////////////////

Byte PascalTargetMemory::FindInterpreterBank() const
{
    Byte  value = 0;



    for (int bank = DebugAddress::kLastBank; bank > 0 && !m_interpreterBank.has_value(); bank--)
    {
        if (m_target.TryPeek (DebugAddress::MakeBank ((Byte) bank, DebugAddress::kFirstBanked), value))
        {
            m_interpreterBank = (Byte) bank;
        }
    }

    return m_interpreterBank.value_or ((Byte) 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::GetApple3Address
//
//  Where the interpreter has an address, whatever the 6502 has mapped there:
//  SOS and a segment's 6502 code run with other pages and banks.
//
////////////////////////////////////////////////////////////////////////////////

DebugAddress PascalTargetMemory::GetApple3Address (Word address) const
{
    constexpr Word  kPageBytes = 0x0100;
    DebugAddress    result     = DebugAddress::MakeSystem (address);



    if (address < kPageBytes)
    {
        result = DebugAddress::MakeSystem ((Word) (kZeroPage + address));
    }
    else if (address < kPageBytes * 2)
    {
        result = DebugAddress::MakeSystem ((Word) (kStackPage + address - kPageBytes));
    }
    else if (result.IsInBankedRegion())
    {
        result = DebugAddress::MakeBank (FindInterpreterBank(), address);
    }

    return result;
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
//  PascalTargetMemory::TryPeekApple3
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTargetMemory::TryPeekApple3 (Word address, Byte & outValue) const
{
    return m_target.TryPeek (GetApple3Address (address), outValue);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::TryPeekMapped
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTargetMemory::TryPeekMapped (Word address, Byte & outValue) const
{
    return m_target.TryPeek (address, outValue);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::TryPeekSystem
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTargetMemory::TryPeekSystem (Word address, Byte & outValue) const
{
    return m_isApple3 ? TryPeekApple3 (address, outValue) : TryPeekIn (m_dataSpace, address, outValue);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::GetExtension
//
////////////////////////////////////////////////////////////////////////////////

Byte PascalTargetMemory::GetExtension (Byte pointer) const
{
    Byte  extension = 0;



    if (m_isApple3)
    {
        m_target.TryPeek (DebugAddress::MakeSystem ((Word) (kExtensionPage + pointer + 1)), extension);
    }

    return extension;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::TryPeekExtended
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTargetMemory::TryPeekExtended (PCodeAddress first, std::span<Byte> out) const
{
    bool  read = PascalAddress::GetExtension (first) != 0;



    for (size_t i = 0; i < out.size() && read; i++)
    {
        read = m_target.TryPeek (PascalAddress::GetDebugAddress ((PCodeAddress) (first + i)), out[i]);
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
    return TryPeekDataSpan (address, std::span (&outValue, 1));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::TryPeekCode
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTargetMemory::TryPeekCode (PCodeAddress address, Byte & outValue) const
{
    return TryPeekCodeSpan (address, std::span (&outValue, 1));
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
    bool    read      = end <= kAddressCount;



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
    if (m_isApple3)
    {
        return (size_t) first + out.size() <= kAddressCount && TryPeekExtended (PascalAddress::Make (GetExtension (m_dataPointer), first), out);
    }

    return TryPeekSpanIn (m_dataSpace, first, out);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::TryPeekCodeSpan
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTargetMemory::TryPeekCodeSpan (PCodeAddress first, std::span<Byte> out) const
{
    return m_isApple3 ? TryPeekExtended (first, out) : TryPeekSpanIn (m_codeSpace, (Word) first, out);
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
//  PascalTargetMemory::IsSystemMapped
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTargetMemory::IsSystemMapped (Word address) const
{
    return !m_isApple3 || m_target.ResolveCurrentView (address) == GetApple3Address (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::GetMappedPlace
//
////////////////////////////////////////////////////////////////////////////////

uint32_t PascalTargetMemory::GetMappedPlace (Word address) const
{
    return PascalAddress::GetPlace (m_target.ResolveCurrentView (address));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory::TryPokeSystem
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTargetMemory::TryPokeSystem (Word address, Byte value)
{
    bool  isInSpace = !m_dataSpace.empty() && address < kSpaceEnd;
    bool  wrote     = false;



    if (m_isApple3)
    {
        return m_target.TryPoke (GetApple3Address (address), value);
    }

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
