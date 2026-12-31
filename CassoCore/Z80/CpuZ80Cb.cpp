#include "Pch.h"

#include "Z80/CpuZ80.h"

#include "Z80/Z80Alu.h"





static constexpr int  s_kMemoryOperand = 6;
static constexpr int  s_kGroupBit      = 1;    // bits 6-7 of the opcode for BIT





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteCb
//
//  The rotates and shifts, BIT, RES, and SET. With a memory operand, BIT takes
//  bits 3 and 5 of F from the high half of WZ.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecuteCb()
{
    Byte  opcode = FetchOpcode();
    int   z      = opcode & 7;
    Byte  flags  = GetF();
    Byte  value  = 0;



    if (z == s_kMemoryOperand)
    {
        value = ReadByte (m_regs.hl);
        Idle (1);
    }
    else
    {
        value = GetRegister (z, m_regs.hl);
    }

    if ((opcode >> 6) == s_kGroupBit)
    {
        Z80Alu::TestBit ((opcode >> 3) & 7, value, z == s_kMemoryOperand ? GetHigh (m_regs.wz) : value, flags);
        SetF (flags);
        return;
    }

    value = ApplyCb (opcode, value);

    if (z == s_kMemoryOperand)
    {
        WriteByte (m_regs.hl, value);
    }
    else
    {
        SetRegister (z, m_regs.hl, value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteIndexedCb
//
//  The DDCB and FDCB groups. The displacement is before the opcode, and the
//  opcode is read as data, so R doesn't count it. Every form uses (IX+d). A form
//  whose low three bits select a register also copies the result there, which
//  is undocumented.
//
////////////////////////////////////////////////////////////////////////////////

void CpuZ80::ExecuteIndexedCb()
{
    Word  address = (Word) (GetIndexRegister() + (SByte) FetchByte());
    Byte  opcode  = FetchByte();
    int   z       = opcode & 7;
    Byte  flags   = GetF();
    Byte  value   = 0;



    Idle (2);
    m_regs.wz = address;
    value     = ReadByte (address);
    Idle (1);

    if ((opcode >> 6) == s_kGroupBit)
    {
        Z80Alu::TestBit ((opcode >> 3) & 7, value, GetHigh (address), flags);
        SetF (flags);
        return;
    }

    value = ApplyCb (opcode, value);
    WriteByte (address, value);

    if (z != s_kMemoryOperand)
    {
        SetRegister (z, m_regs.hl, value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyCb
//
//  A shift, RES, or SET. RES and SET don't change the flags.
//
////////////////////////////////////////////////////////////////////////////////

Byte CpuZ80::ApplyCb (Byte opcode, Byte value)
{
    int   y     = (opcode >> 3) & 7;
    Byte  flags = GetF();



    switch (opcode >> 6)
    {
        case 0:
            value = Z80Alu::Shift (y, value, flags);
            SetF (flags);
            break;

        case 2:
            value = (Byte) (value & ~(1 << y));
            break;

        default:
            value = (Byte) (value | (1 << y));
            break;
    }

    return value;
}
