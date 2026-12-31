#include "Pch.h"

#include "Z80/CpuZ80.h"

#include "IZ80AccessSink.h"
#include "IZ80Bus.h"
#include "Z80/Z80Alu.h"





static constexpr Byte  s_kPrefixCb = 0xCB;
static constexpr Byte  s_kPrefixDd = 0xDD;
static constexpr Byte  s_kPrefixEd = 0xED;
static constexpr Byte  s_kPrefixFd = 0xFD;





////////////////////////////////////////////////////////////////////////////////
//
//  CpuZ80
//
////////////////////////////////////////////////////////////////////////////////

CpuZ80::CpuZ80 (IZ80Bus & bus)
    : m_bus (bus)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
//  The registers that a real reset doesn't touch don't change here either.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CpuZ80::Reset()
{
    m_regs.pc            = 0;
    m_regs.i             = 0;
    m_regs.r             = 0;
    m_regs.wz            = 0;
    m_regs.q             = 0;
    m_regs.sp            = 0xFFFF;
    m_regs.af            = 0xFFFF;
    m_regs.interruptMode = 0;
    m_regs.iff1          = false;
    m_regs.iff2          = false;
    m_regs.isHalted      = false;
    m_regs.isEiPending   = false;
    m_pendingPrefix      = 0;
    m_isNmiPending       = false;
    m_isIff2InParity     = false;
    m_totalTStates       = 0;

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetRegisters
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::SetRegisters (const Z80Registers & registers)
{
    m_regs           = registers;
    m_pendingPrefix  = 0;
    m_isIff2InParity = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PeekMemory
//
////////////////////////////////////////////////////////////////////////////////

Byte CpuZ80::PeekMemory (Word address)
{
    return m_bus.PeekMemory (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetState
//
////////////////////////////////////////////////////////////////////////////////

Z80State CpuZ80::GetState() const
{
    Z80State  state;



    state.registers      = m_regs;
    state.pendingPrefix  = m_pendingPrefix;
    state.totalTStates   = m_totalTStates;
    state.isIntAsserted  = m_isIntAsserted;
    state.isNmiAsserted  = m_isNmiAsserted;
    state.isNmiPending   = m_isNmiPending;
    state.isIff2InParity = m_isIff2InParity;

    return state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetState
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::SetState (const Z80State & state)
{
    m_regs           = state.registers;
    m_pendingPrefix  = state.pendingPrefix;
    m_totalTStates   = state.totalTStates;
    m_isIntAsserted  = state.isIntAsserted;
    m_isNmiAsserted  = state.isNmiAsserted;
    m_isNmiPending   = state.isNmiPending;
    m_isIff2InParity = state.isIff2InParity;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetInterruptLine
//
//  INT is level-sensitive. NMI is edge-triggered, so its assertion is latched
//  until it is accepted.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::SetInterruptLine (CpuInterruptKind kind, bool asserted)
{
    if (kind == CpuInterruptKind::kMaskable)
    {
        m_isIntAsserted = asserted;
    }
    else
    {
        m_isNmiPending  = m_isNmiPending || (asserted && !m_isNmiAsserted);
        m_isNmiAsserted = asserted;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Step
//
//  Interrupts are accepted between instructions, but not between a prefix and
//  its instruction. EI delays a maskable interrupt by one instruction, and not
//  a non-maskable one. A halted Z80 fetches and discards the byte at PC
//  until an interrupt or a reset.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CpuZ80::Step (uint32_t & outCycles)
{
    bool  isInPrefix = m_pendingPrefix != 0;
    bool  isAfterEi  = m_regs.isEiPending;



    m_tStates          = 0;
    m_lastQ            = m_regs.q;
    m_regs.q           = 0;
    m_regs.isEiPending = false;

    if (m_isNmiPending && !isInPrefix)
    {
        AcceptNonMaskable();
    }
    else if (m_isIntAsserted && m_regs.iff1 && !isInPrefix && !isAfterEi)
    {
        AcceptMaskable();
    }
    else if (m_regs.isHalted)
    {
        ReadOpcode();
        m_regs.pc--;
    }
    else
    {
        m_isIff2InParity = false;

        if (m_accessSink != nullptr)
        {
            m_accessSink->OnZ80Instruction (m_regs.pc);
        }

        ExecuteNext();
    }

    m_totalTStates += m_tStates;
    outCycles       = m_tStates;

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteNext
//
//  A prefix followed by another DD or FD ends the step there, with the second
//  prefix pending. Memory filled with prefixes would otherwise never finish the
//  step.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecuteNext()
{
    Byte  prefix = m_pendingPrefix != 0 ? m_pendingPrefix : FetchOpcode();
    Byte  opcode = prefix;



    m_pendingPrefix = 0;
    m_index         = Index::kHL;

    if (prefix == s_kPrefixDd || prefix == s_kPrefixFd)
    {
        // SCF and CCF after a prefix set bits 3 and 5 as they do after an
        // instruction that doesn't change the flags.
        m_lastQ = 0;
        m_index = prefix == s_kPrefixDd ? Index::kIX : Index::kIY;
        opcode  = FetchOpcode();

        if (opcode == s_kPrefixDd || opcode == s_kPrefixFd)
        {
            m_pendingPrefix = opcode;
            return;
        }
    }

    if (opcode == s_kPrefixEd)
    {
        m_index = Index::kHL;
        ExecuteEd();
    }
    else if (opcode == s_kPrefixCb && m_index == Index::kHL)
    {
        ExecuteCb();
    }
    else if (opcode == s_kPrefixCb)
    {
        ExecuteIndexedCb();
    }
    else
    {
        ExecuteMain (opcode);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AcceptNonMaskable
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::AcceptNonMaskable()
{
    static constexpr Word  kNmiVector = 0x0066;



    // The Z80 fetches an opcode and discards it.
    ReadOpcode();
    Idle (1);
    m_regs.pc--;

    m_isNmiPending   = false;
    m_isIff2InParity = false;
    m_regs.isHalted  = false;
    m_regs.iff1      = false;

    Push (m_regs.pc);
    m_regs.pc = kNmiVector;
    m_regs.wz = kNmiVector;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AcceptMaskable
//
//  Mode 0 executes the byte that the interrupting device puts on the bus. Mode
//  1 executes RST 38H whatever the byte is. Mode 2 uses the byte as the low half
//  of a vector's address. The acknowledge cycle has two wait states.
//
//  An NMOS Z80 clears P/V if it accepts the interrupt right after LD A,I or
//  LD A,R, though IFF2 was set when the instruction read it.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::AcceptMaskable()
{
    static constexpr Byte      kRst38          = 0xFF;
    static constexpr uint32_t  kAcknowledge    = 6;
    static constexpr Byte      kInterruptMode2 = 2;
    Byte                       value           = 0;



    if (m_isIff2InParity)
    {
        SetLow (m_regs.af, (Byte) (GetF() & ~Z80Alu::kParity));
    }

    m_isIff2InParity = false;
    m_regs.isHalted  = false;
    m_regs.iff1      = false;
    m_regs.iff2      = false;
    m_regs.r         = (Byte) ((m_regs.r & 0x80) | ((m_regs.r + 1) & 0x7F));
    m_index          = Index::kHL;

    value = m_bus.AcknowledgeInterrupt();
    Idle (kAcknowledge);

    if (m_regs.interruptMode == kInterruptMode2)
    {
        Idle (1);
        Push (m_regs.pc);
        m_regs.wz = (Word) ((m_regs.i << 8) | value);
        value     = ReadByte (m_regs.wz);
        m_regs.pc = (Word) (value | (ReadByte ((Word) (m_regs.wz + 1)) << 8));
        m_regs.wz = m_regs.pc;
    }
    else
    {
        ExecuteMain (m_regs.interruptMode == 0 ? value : kRst38);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOpcode
//
////////////////////////////////////////////////////////////////////////////////

Byte CpuZ80::FetchOpcode()
{
    if (m_accessSink != nullptr)
    {
        m_accessSink->OnZ80Fetch (m_regs.pc);
    }

    return ReadOpcode();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadOpcode
//
//  An opcode fetch refreshes a row of memory, which increments the low seven
//  bits of R.
//
////////////////////////////////////////////////////////////////////////////////

Byte CpuZ80::ReadOpcode()
{
    Byte  opcode = m_bus.ReadMemory (m_regs.pc++);



    m_regs.r   = (Byte) ((m_regs.r & 0x80) | ((m_regs.r + 1) & 0x7F));
    m_tStates += 4;

    return opcode;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchByte
//
////////////////////////////////////////////////////////////////////////////////

Byte CpuZ80::FetchByte()
{
    m_tStates += 3;

    if (m_accessSink != nullptr)
    {
        m_accessSink->OnZ80Fetch (m_regs.pc);
    }

    return m_bus.ReadMemory (m_regs.pc++);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchWord
//
////////////////////////////////////////////////////////////////////////////////

Word CpuZ80::FetchWord()
{
    Byte  low  = FetchByte();
    Byte  high = FetchByte();



    return (Word) (low | (high << 8));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadByte
//
////////////////////////////////////////////////////////////////////////////////

Byte CpuZ80::ReadByte (Word address)
{
    m_tStates += 3;

    if (m_accessSink != nullptr)
    {
        m_accessSink->OnZ80Read (address);
    }

    return m_bus.ReadMemory (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteByte
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::WriteByte (Word address, Byte value)
{
    m_tStates += 3;

    if (m_accessSink != nullptr)
    {
        m_accessSink->OnZ80Write (address, m_bus.PeekMemory (address), value);
    }

    m_bus.WriteMemory (address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadPort
//
////////////////////////////////////////////////////////////////////////////////

Byte CpuZ80::ReadPort (Word port)
{
    m_tStates += 4;

    return m_bus.ReadPort (port);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WritePort
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::WritePort (Word port, Byte value)
{
    m_tStates += 4;
    m_bus.WritePort (port, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Push
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::Push (Word value)
{
    WriteByte (--m_regs.sp, GetHigh (value));
    WriteByte (--m_regs.sp, GetLow  (value));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Pop
//
////////////////////////////////////////////////////////////////////////////////

Word CpuZ80::Pop()
{
    Byte  low  = ReadByte (m_regs.sp++);
    Byte  high = ReadByte (m_regs.sp++);



    return (Word) (low | (high << 8));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetF
//
//  For an instruction that computes flags. POP AF and EX AF,AF' replace F
//  without this, because they don't change Q.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::SetF (Byte value)
{
    SetLow (m_regs.af, value);
    m_regs.q = value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetIndexRegister
//
////////////////////////////////////////////////////////////////////////////////

Word & CpuZ80::GetIndexRegister()
{
    switch (m_index)
    {
        case Index::kIX:  return m_regs.ix;
        case Index::kIY:  return m_regs.iy;
        default:          return m_regs.hl;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRegister
//
//  The register for a three-bit code. hl is HL, IX, or IY, and codes 4 and 5
//  are its halves. Code 6 is a memory operand, which the caller handles.
//
////////////////////////////////////////////////////////////////////////////////

Byte CpuZ80::GetRegister (int code, Word & hl)
{
    switch (code)
    {
        case 0:   return GetHigh (m_regs.bc);
        case 1:   return GetLow  (m_regs.bc);
        case 2:   return GetHigh (m_regs.de);
        case 3:   return GetLow  (m_regs.de);
        case 4:   return GetHigh (hl);
        case 5:   return GetLow  (hl);
        default:  return GetA();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetRegister
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::SetRegister (int code, Word & hl, Byte value)
{
    switch (code)
    {
        case 0:   SetHigh (m_regs.bc, value);  break;
        case 1:   SetLow  (m_regs.bc, value);  break;
        case 2:   SetHigh (m_regs.de, value);  break;
        case 3:   SetLow  (m_regs.de, value);  break;
        case 4:   SetHigh (hl, value);         break;
        case 5:   SetLow  (hl, value);         break;
        default:  SetA    (value);             break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPair
//
////////////////////////////////////////////////////////////////////////////////

Word & CpuZ80::GetPair (int code)
{
    switch (code)
    {
        case 0:   return m_regs.bc;
        case 1:   return m_regs.de;
        case 2:   return GetIndexRegister();
        default:  return m_regs.sp;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsConditionTrue
//
//  NZ, Z, NC, C, PO, PE, P, M.
//
////////////////////////////////////////////////////////////////////////////////

bool CpuZ80::IsConditionTrue (int condition) const
{
    static constexpr Byte  kFlagForCondition[] = { Z80Alu::kZero, Z80Alu::kCarry, Z80Alu::kParity, Z80Alu::kSign };
    bool                   isSet               = (GetF() & kFlagForCondition[condition >> 1]) != 0;



    return isSet == ((condition & 1) != 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetOperandAddress
//
//  The address of the (HL) operand. With an index register it is (IX+d), and
//  the displacement is fetched here. idleTStates is the time the Z80 takes for
//  the addition, which part of the next bus cycle hides in some instructions.
//
////////////////////////////////////////////////////////////////////////////////

Word CpuZ80::GetOperandAddress (uint32_t idleTStates)
{
    if (m_index == Index::kHL)
    {
        return m_regs.hl;
    }

    m_regs.wz = (Word) (GetIndexRegister() + (SByte) FetchByte());
    Idle (idleTStates);

    return m_regs.wz;
}
