#include "Pch.h"

#include "Z80/CpuZ80.h"

#include "Z80/Z80Alu.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteEd
//
//  Every ED opcode without an instruction is a NOP with the eight T-states of
//  its two fetches.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecuteEd()
{
    Byte  opcode      = FetchOpcode();
    int   y           = (opcode >> 3) & 7;
    int   z           = opcode & 7;
    int   step        = (y & 1) == 0 ? 1 : -1;
    bool  isRepeating = y >= 6;



    if ((opcode >> 6) == 1)
    {
        ExecuteEdBlock1 (y, z);
    }
    else if ((opcode >> 6) == 2 && y >= 4)
    {
        switch (z)
        {
            case 0:   ExecuteBlockLoad    (step, isRepeating);  break;
            case 1:   ExecuteBlockCompare (step, isRepeating);  break;
            case 2:   ExecuteBlockInput   (step, isRepeating);  break;
            case 3:   ExecuteBlockOutput  (step, isRepeating);  break;
            default:                                            break;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteEdBlock1
//
//  Opcodes ED 40-7F. NEG, RETN, and IM each have undocumented duplicates in
//  their column. RETI does the same thing as RETN here, because the difference
//  is observed only by Zilog's peripheral chips.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecuteEdBlock1 (int y, int z)
{
    static constexpr int   kNoRegister = 6;
    static constexpr Byte  kModeForY[] = { 0, 0, 1, 2 };
    Byte                   flags       = GetF();
    Byte                   value       = 0;



    switch (z)
    {
        case 0:
            m_regs.wz = (Word) (m_regs.bc + 1);
            value     = ReadPort (m_regs.bc);
            SetF ((Byte) (Z80Alu::GetSignZeroParity (value) | (flags & Z80Alu::kCarry)));

            if (y != kNoRegister)
            {
                SetRegister (y, m_regs.hl, value);
            }

            break;

        case 1:
            m_regs.wz = (Word) (m_regs.bc + 1);
            WritePort (m_regs.bc, y != kNoRegister ? GetRegister (y, m_regs.hl) : 0);
            break;

        case 2:
            Idle (7);
            m_regs.wz = (Word) (m_regs.hl + 1);
            m_regs.hl = (y & 1) == 0 ? Z80Alu::SubtractWordsWithCarry (m_regs.hl, GetPair (y >> 1), flags)
                                     : Z80Alu::AddWordsWithCarry      (m_regs.hl, GetPair (y >> 1), flags);
            SetF (flags);
            break;

        case 3:
            ExecuteWordLoad (y);
            break;

        case 4:
            SetA (Z80Alu::Subtract (0, GetA(), false, flags));
            SetF (flags);
            break;

        case 5:
            m_regs.iff1 = m_regs.iff2;
            m_regs.pc   = Pop();
            m_regs.wz   = m_regs.pc;
            break;

        case 6:
            m_regs.interruptMode = kModeForY[y & 3];
            break;

        default:
            ExecuteEdMiscellaneous (y);
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteWordLoad
//
//  LD between a register pair and memory at an address in the instruction.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecuteWordLoad (int y)
{
    Word    address = FetchWord();
    Word  & pair    = GetPair (y >> 1);
    Byte    low     = 0;



    m_regs.wz = (Word) (address + 1);

    if ((y & 1) == 0)
    {
        WriteByte (address,   GetLow  (pair));
        WriteByte (m_regs.wz, GetHigh (pair));
    }
    else
    {
        low  = ReadByte (address);
        pair = (Word) (low | (ReadByte (m_regs.wz) << 8));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteEdMiscellaneous
//
//  LD between A and I or R, RRD, and RLD.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecuteEdMiscellaneous (int y)
{
    switch (y)
    {
        case 0:
            Idle (1);
            m_regs.i = GetA();
            break;

        case 1:
            Idle (1);
            m_regs.r = GetA();
            break;

        case 2:
            LoadFromInterruptPair (m_regs.i);
            break;

        case 3:
            LoadFromInterruptPair (m_regs.r);
            break;

        case 4:
            RotateDigit (false);
            break;

        case 5:
            RotateDigit (true);
            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadFromInterruptPair
//
//  LD A,I and LD A,R, the only loads that change the flags. P/V is IFF2.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::LoadFromInterruptPair (Byte value)
{
    Idle (1);
    SetA (value);
    SetF ((Byte) (Z80Alu::GetSignZeroBits35 (value)
                  | (m_regs.iff2 ? Z80Alu::kParity : 0)
                  | (GetF() & Z80Alu::kCarry)));

    m_isIff2InParity = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RotateDigit
//
//  RLD and RRD rotate a digit through the low half of A and both halves of
//  (HL).
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::RotateDigit (bool isLeft)
{
    Byte  a      = GetA();
    Byte  value  = ReadByte (m_regs.hl);
    Byte  digit  = (Byte) (isLeft ? value >> 4 : value & 0x0F);
    Byte  result = (Byte) (isLeft ? (value << 4) | (a & 0x0F) : (value >> 4) | (a << 4));



    Idle (4);
    WriteByte (m_regs.hl, result);

    m_regs.wz = (Word) (m_regs.hl + 1);
    SetA ((Byte) ((a & 0xF0) | digit));
    SetF ((Byte) (Z80Alu::GetSignZeroParity (GetA()) | (GetF() & Z80Alu::kCarry)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  RepeatBlock
//
//  A repeating block instruction moves PC back to itself, so each pass is a
//  separate instruction and an interrupt can come between them. Bits 3 and 5
//  of F are then from the high half of PC.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::RepeatBlock()
{
    Idle (5);
    m_regs.pc = (Word) (m_regs.pc - 2);
    m_regs.wz = (Word) (m_regs.pc + 1);

    SetF ((Byte) ((GetF() & ~Z80Alu::kBits35) | (GetHigh (m_regs.pc) & Z80Alu::kBits35)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteBlockLoad
//
//  LDI, LDD, LDIR, and LDDR.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecuteBlockLoad (int step, bool isRepeating)
{
    Byte  flags = GetF();
    Byte  value = ReadByte (m_regs.hl);



    WriteByte (m_regs.de, value);
    Idle (2);

    m_regs.hl = (Word) (m_regs.hl + step);
    m_regs.de = (Word) (m_regs.de + step);
    m_regs.bc--;

    Z80Alu::SetBlockLoadFlags (GetA(), value, m_regs.bc != 0, flags);
    SetF (flags);

    if (isRepeating && m_regs.bc != 0)
    {
        RepeatBlock();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteBlockCompare
//
//  CPI, CPD, CPIR, and CPDR.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecuteBlockCompare (int step, bool isRepeating)
{
    Byte  flags = GetF();
    Byte  value = ReadByte (m_regs.hl);



    Idle (5);

    m_regs.hl = (Word) (m_regs.hl + step);
    m_regs.wz = (Word) (m_regs.wz + step);
    m_regs.bc--;

    Z80Alu::SetBlockCompareFlags (GetA(), value, m_regs.bc != 0, flags);
    SetF (flags);

    if (isRepeating && m_regs.bc != 0 && (flags & Z80Alu::kZero) == 0)
    {
        RepeatBlock();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteBlockInput
//
//  INI, IND, INIR, and INDR. The port has B before its decrement.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecuteBlockInput (int step, bool isRepeating)
{
    Byte  flags = GetF();
    Byte  value = 0;
    Byte  b     = (Byte) (GetHigh (m_regs.bc) - 1);
    Byte  other = (Byte) (GetLow (m_regs.bc) + step);



    Idle (1);
    value     = ReadPort (m_regs.bc);
    m_regs.wz = (Word) (m_regs.bc + step);
    SetHigh (m_regs.bc, b);

    WriteByte (m_regs.hl, value);
    m_regs.hl = (Word) (m_regs.hl + step);

    Z80Alu::SetBlockIoFlags (b, value, other, flags);
    SetF (flags);

    if (isRepeating && b != 0)
    {
        RepeatBlock();
        flags = GetF();
        Z80Alu::SetRepeatedIoFlags (b, value, flags);
        SetF (flags);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteBlockOutput
//
//  OUTI, OUTD, OTIR, and OTDR. The port has B after its decrement.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecuteBlockOutput (int step, bool isRepeating)
{
    Byte  flags = GetF();
    Byte  value = 0;
    Byte  b     = (Byte) (GetHigh (m_regs.bc) - 1);



    Idle (1);
    value = ReadByte (m_regs.hl);
    SetHigh (m_regs.bc, b);
    m_regs.wz = (Word) (m_regs.bc + step);
    WritePort (m_regs.bc, value);
    m_regs.hl = (Word) (m_regs.hl + step);

    Z80Alu::SetBlockIoFlags (b, value, GetLow (m_regs.hl), flags);
    SetF (flags);

    if (isRepeating && b != 0)
    {
        RepeatBlock();
        flags = GetF();
        Z80Alu::SetRepeatedIoFlags (b, value, flags);
        SetF (flags);
    }
}
