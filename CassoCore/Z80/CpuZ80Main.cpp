#include "Pch.h"

#include "Z80/CpuZ80.h"

#include "Z80/Z80Alu.h"





static constexpr int       s_kMemoryOperand     = 6;    // the register code that means (HL)
static constexpr uint32_t  s_kIndexAddTStates   = 5;    // the time to add a displacement





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteMain
//
//  The unprefixed instructions, and the DD and FD ones by way of m_index.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecuteMain (Byte opcode)
{
    static constexpr Byte  kHalt = 0x76;
    int                    y     = (opcode >> 3) & 7;
    int                    z     = opcode & 7;



    switch (opcode >> 6)
    {
        case 0:
            ExecuteBlock0 (opcode);
            break;

        case 1:
            if (opcode == kHalt)
            {
                m_regs.isHalted = true;
            }
            else
            {
                ExecuteLoad (y, z);
            }

            break;

        case 2:
            ApplyAlu (y, z == s_kMemoryOperand ? ReadByte (GetOperandAddress (s_kIndexAddTStates))
                                               : GetRegister (z, GetIndexRegister()));
            break;

        default:
            ExecuteBlock3 (opcode);
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteBlock0
//
//  Opcodes 00-3F.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecuteBlock0 (Byte opcode)
{
    int     y     = (opcode >> 3) & 7;
    int     z     = opcode & 7;
    Word  & pair  = GetPair (y >> 1);
    Word  & hl    = GetIndexRegister();
    Byte    flags = GetF();



    switch (z)
    {
        case 0:
            ExecuteRelativeGroup (y);
            break;

        case 1:
            if ((y & 1) == 0)
            {
                pair = FetchWord();
            }
            else
            {
                Idle (7);
                m_regs.wz = (Word) (hl + 1);
                hl        = Z80Alu::AddWords (hl, pair, flags);
                SetF (flags);
            }

            break;

        case 2:
            ExecuteIndirectLoad (y);
            break;

        case 3:
            Idle (2);
            pair = (Word) ((y & 1) == 0 ? pair + 1 : pair - 1);
            break;

        case 7:
            ExecuteAccumulatorGroup (y);
            break;

        default:
            ExecuteIncrementGroup (y, z);
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteRelativeGroup
//
//  NOP, EX AF,AF', DJNZ, JR, and JR with a condition.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecuteRelativeGroup (int y)
{
    Byte  displacement = 0;
    bool  isTaken      = true;



    if (y == 0)
    {
        return;
    }

    if (y == 1)
    {
        std::swap (m_regs.af, m_regs.afAlt);
        return;
    }

    if (y == 2)
    {
        Idle (1);
        SetHigh (m_regs.bc, (Byte) (GetHigh (m_regs.bc) - 1));
        isTaken = GetHigh (m_regs.bc) != 0;
    }
    else if (y >= 4)
    {
        isTaken = IsConditionTrue (y - 4);
    }

    displacement = FetchByte();

    if (isTaken)
    {
        JumpRelative (displacement);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  JumpRelative
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::JumpRelative (Byte displacement)
{
    Idle (5);
    m_regs.pc = (Word) (m_regs.pc + (SByte) displacement);
    m_regs.wz = m_regs.pc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteIndirectLoad
//
//  LD between A or HL and memory at (BC), (DE), or an address in the
//  instruction. After a store of A, the high half of WZ is A.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecuteIndirectLoad (int y)
{
    bool    isRead  = (y & 1) != 0;
    bool    isWord  = (y >> 1) == 2;
    Word  & hl      = GetIndexRegister();
    Word    address = 0;
    Word    next    = 0;
    Byte    low     = 0;



    switch (y >> 1)
    {
        case 0:   address = m_regs.bc;    break;
        case 1:   address = m_regs.de;    break;
        default:  address = FetchWord();  break;
    }

    next      = (Word) (address + 1);
    m_regs.wz = next;

    if (isWord && isRead)
    {
        low = ReadByte (address);
        hl  = (Word) (low | (ReadByte (next) << 8));
    }
    else if (isWord)
    {
        WriteByte (address, GetLow  (hl));
        WriteByte (next,    GetHigh (hl));
    }
    else if (isRead)
    {
        SetA (ReadByte (address));
    }
    else
    {
        WriteByte (address, GetA());
        m_regs.wz = (Word) ((next & 0x00FF) | (GetA() << 8));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteAccumulatorGroup
//
//  RLCA, RRCA, RLA, RRA, DAA, CPL, SCF, and CCF. The rotates don't
//  change S, Z, or P/V, unlike the CB forms. Bits 3 and 5 after SCF and CCF
//  depend on whether the instruction before set the flags.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecuteAccumulatorGroup (int y)
{
    static constexpr Byte  kPreserved = Z80Alu::kSign | Z80Alu::kZero | Z80Alu::kParity;
    Byte                   flags      = GetF();
    Byte                   shiftFlags = flags;
    Byte                   bits35     = (Byte) (((m_lastQ ^ flags) | GetA()) & Z80Alu::kBits35);



    switch (y)
    {
        case 4:
            SetA (Z80Alu::AdjustDecimal (GetA(), flags));
            break;

        case 5:
            SetA ((Byte) ~GetA());
            flags = (Byte) ((flags & (kPreserved | Z80Alu::kCarry))
                            | Z80Alu::kHalfCarry
                            | Z80Alu::kSubtract
                            | (GetA() & Z80Alu::kBits35));
            break;

        case 6:
            flags = (Byte) ((flags & kPreserved) | bits35 | Z80Alu::kCarry);
            break;

        case 7:
            flags = (Byte) ((flags & kPreserved)
                            | bits35
                            | ((flags & Z80Alu::kCarry) != 0 ? Z80Alu::kHalfCarry : Z80Alu::kCarry));
            break;

        default:
            SetA (Z80Alu::Shift (y, GetA(), shiftFlags));
            flags = (Byte) ((flags & kPreserved) | (shiftFlags & (Z80Alu::kBits35 | Z80Alu::kCarry)));
            break;
    }

    SetF (flags);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteIncrementGroup
//
//  INC, DEC, and LD with an immediate byte, for a register or memory operand.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecuteIncrementGroup (int y, int z)
{
    static constexpr int       kLoadImmediate      = 6;
    static constexpr uint32_t  kIndexAddUnderFetch = 2;
    Word                     & hl                  = GetIndexRegister();
    Byte                       flags               = GetF();
    Word                       address             = 0;
    Byte                       value               = 0;



    if (z == kLoadImmediate)
    {
        if (y == s_kMemoryOperand)
        {
            address = GetOperandAddress (kIndexAddUnderFetch);
            WriteByte (address, FetchByte());
        }
        else
        {
            SetRegister (y, hl, FetchByte());
        }

        return;
    }

    if (y == s_kMemoryOperand)
    {
        address = GetOperandAddress (s_kIndexAddTStates);
        value   = ReadByte (address);
        Idle (1);
    }
    else
    {
        value = GetRegister (y, hl);
    }

    value = z == 4 ? Z80Alu::Increment (value, flags) : Z80Alu::Decrement (value, flags);
    SetF (flags);

    if (y == s_kMemoryOperand)
    {
        WriteByte (address, value);
    }
    else
    {
        SetRegister (y, hl, value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteLoad
//
//  LD between registers and memory. When one operand is (IX+d), H and L in the
//  other are the real H and L, not halves of IX.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecuteLoad (int y, int z)
{
    Word  & hl = GetIndexRegister();



    if (z == s_kMemoryOperand)
    {
        SetRegister (y, m_regs.hl, ReadByte (GetOperandAddress (s_kIndexAddTStates)));
    }
    else if (y == s_kMemoryOperand)
    {
        WriteByte (GetOperandAddress (s_kIndexAddTStates), GetRegister (z, m_regs.hl));
    }
    else
    {
        SetRegister (y, hl, GetRegister (z, hl));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyAlu
//
//  ADD, ADC, SUB, SBC, AND, XOR, OR, and CP with A.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ApplyAlu (int operation, Byte value)
{
    Byte  flags = GetF();
    bool  carry = (flags & Z80Alu::kCarry) != 0;



    switch (operation)
    {
        case 0:   SetA (Z80Alu::Add      (GetA(), value, false, flags));  break;
        case 1:   SetA (Z80Alu::Add      (GetA(), value, carry, flags));  break;
        case 2:   SetA (Z80Alu::Subtract (GetA(), value, false, flags));  break;
        case 3:   SetA (Z80Alu::Subtract (GetA(), value, carry, flags));  break;
        case 4:   SetA (Z80Alu::And      (GetA(), value, flags));         break;
        case 5:   SetA (Z80Alu::Xor      (GetA(), value, flags));         break;
        case 6:   SetA (Z80Alu::Or       (GetA(), value, flags));         break;
        default:  Z80Alu::Compare        (GetA(), value, flags);          break;
    }

    SetF (flags);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteBlock3
//
//  Opcodes C0-FF.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecuteBlock3 (Byte opcode)
{
    int   y       = (opcode >> 3) & 7;
    Word  address = 0;



    switch (opcode & 7)
    {
        case 0:
            Idle (1);

            if (IsConditionTrue (y))
            {
                m_regs.pc = Pop();
                m_regs.wz = m_regs.pc;
            }

            break;

        case 1:
            ExecutePopGroup (y);
            break;

        case 2:
            address   = FetchWord();
            m_regs.wz = address;
            m_regs.pc = IsConditionTrue (y) ? address : m_regs.pc;
            break;

        case 3:
            ExecuteJumpGroup (y);
            break;

        case 4:
            CallIf (IsConditionTrue (y));
            break;

        case 5:
            ExecutePushGroup (y);
            break;

        case 6:
            ApplyAlu (y, FetchByte());
            break;

        default:
            Idle (1);
            Push (m_regs.pc);
            m_regs.pc = (Word) (y * 8);
            m_regs.wz = m_regs.pc;
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecutePopGroup
//
//  POP, RET, EXX, JP (HL), and LD SP,HL.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecutePopGroup (int y)
{
    switch (y)
    {
        case 1:
            m_regs.pc = Pop();
            m_regs.wz = m_regs.pc;
            break;

        case 3:
            std::swap (m_regs.bc, m_regs.bcAlt);
            std::swap (m_regs.de, m_regs.deAlt);
            std::swap (m_regs.hl, m_regs.hlAlt);
            break;

        case 5:
            m_regs.pc = GetIndexRegister();
            break;

        case 6:
            m_regs.af = Pop();
            break;

        case 7:
            Idle (2);
            m_regs.sp = GetIndexRegister();
            break;

        default:
            GetPair (y >> 1) = Pop();
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteJumpGroup
//
//  JP, OUT (n),A, IN A,(n), EX (SP),HL, EX DE,HL, DI, and EI. EX DE,HL uses HL
//  whatever the prefix.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecuteJumpGroup (int y)
{
    Word  port = 0;



    switch (y)
    {
        case 0:
            m_regs.pc = FetchWord();
            m_regs.wz = m_regs.pc;
            break;

        case 2:
            port      = (Word) (FetchByte() | (GetA() << 8));
            m_regs.wz = (Word) (((port + 1) & 0x00FF) | (GetA() << 8));
            WritePort (port, GetA());
            break;

        case 3:
            port      = (Word) (FetchByte() | (GetA() << 8));
            m_regs.wz = (Word) (port + 1);
            SetA (ReadPort (port));
            break;

        case 4:
            ExchangeStackTop();
            break;

        case 5:
            std::swap (m_regs.de, m_regs.hl);
            break;

        case 6:
            m_regs.iff1 = false;
            m_regs.iff2 = false;
            break;

        case 7:
            m_regs.iff1        = true;
            m_regs.iff2        = true;
            m_regs.isEiPending = true;
            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExchangeStackTop
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExchangeStackTop()
{
    Word  & hl    = GetIndexRegister();
    Word    value = Pop();



    Idle (1);
    Push (hl);
    Idle (2);

    hl        = value;
    m_regs.wz = value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecutePushGroup
//
//  PUSH and CALL. The prefixes in this column are handled in ExecuteNext. They
//  get here only as the byte of a mode 0 interrupt, where they do nothing.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecutePushGroup (int y)
{
    static constexpr int  kPushAf = 6;



    if (y == 1)
    {
        CallIf (true);
    }
    else if ((y & 1) == 0)
    {
        Idle (1);
        Push (y == kPushAf ? m_regs.af : GetPair (y >> 1));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallIf
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::CallIf (bool isTaken)
{
    m_regs.wz = FetchWord();

    if (isTaken)
    {
        Idle (1);
        Push (m_regs.pc);
        m_regs.pc = m_regs.wz;
    }
}
