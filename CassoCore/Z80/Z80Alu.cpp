#include "Pch.h"

#include "Z80/Z80Alu.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HasEvenParity
//
////////////////////////////////////////////////////////////////////////////////

bool Z80Alu::HasEvenParity (Byte value)
{
    value ^= value >> 4;
    value ^= value >> 2;
    value ^= value >> 1;

    return (value & 1) == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSignZeroBits35
//
//  S, Z and bits 3 and 5 for a result.
//
////////////////////////////////////////////////////////////////////////////////

Byte Z80Alu::GetSignZeroBits35 (Byte value)
{
    return (Byte) ((value & (kSign | kBits35)) | (value == 0 ? kZero : 0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSignZeroParity
//
////////////////////////////////////////////////////////////////////////////////

Byte Z80Alu::GetSignZeroParity (Byte value)
{
    return (Byte) (GetSignZeroBits35 (value) | (HasEvenParity (value) ? kParity : 0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Add
//
////////////////////////////////////////////////////////////////////////////////

Byte Z80Alu::Add (Byte a, Byte b, bool carryIn, Byte & flags)
{
    int   sum      = a + b + (carryIn ? 1 : 0);
    Byte  result   = (Byte) sum;
    bool  overflow = ((a ^ result) & (b ^ result) & 0x80) != 0;



    flags = (Byte) (GetSignZeroBits35 (result)
                    | ((a ^ b ^ result) & kHalfCarry)
                    | (overflow ? kParity : 0)
                    | (sum > 0xFF ? kCarry : 0));

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Subtract
//
////////////////////////////////////////////////////////////////////////////////

Byte Z80Alu::Subtract (Byte a, Byte b, bool carryIn, Byte & flags)
{
    int   difference = a - b - (carryIn ? 1 : 0);
    Byte  result     = (Byte) difference;
    bool  overflow   = ((a ^ b) & (a ^ result) & 0x80) != 0;



    flags = (Byte) (GetSignZeroBits35 (result)
                    | ((a ^ b ^ result) & kHalfCarry)
                    | (overflow ? kParity : 0)
                    | kSubtract
                    | (difference < 0 ? kCarry : 0));

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Compare
//
//  A subtraction without the result. Bits 3 and 5 come from the operand.
//
////////////////////////////////////////////////////////////////////////////////

void Z80Alu::Compare (Byte a, Byte b, Byte & flags)
{
    Subtract (a, b, false, flags);

    flags = (Byte) ((flags & ~kBits35) | (b & kBits35));
}





////////////////////////////////////////////////////////////////////////////////
//
//  And
//
////////////////////////////////////////////////////////////////////////////////

Byte Z80Alu::And (Byte a, Byte b, Byte & flags)
{
    Byte  result = a & b;



    flags = (Byte) (GetSignZeroParity (result) | kHalfCarry);

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Xor
//
////////////////////////////////////////////////////////////////////////////////

Byte Z80Alu::Xor (Byte a, Byte b, Byte & flags)
{
    Byte  result = a ^ b;



    flags = GetSignZeroParity (result);

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Or
//
////////////////////////////////////////////////////////////////////////////////

Byte Z80Alu::Or (Byte a, Byte b, Byte & flags)
{
    Byte  result = a | b;



    flags = GetSignZeroParity (result);

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Increment
//
////////////////////////////////////////////////////////////////////////////////

Byte Z80Alu::Increment (Byte value, Byte & flags)
{
    Byte  result = (Byte) (value + 1);



    flags = (Byte) ((flags & kCarry)
                    | GetSignZeroBits35 (result)
                    | ((value ^ result) & kHalfCarry)
                    | (result == 0x80 ? kParity : 0));

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Decrement
//
////////////////////////////////////////////////////////////////////////////////

Byte Z80Alu::Decrement (Byte value, Byte & flags)
{
    Byte  result = (Byte) (value - 1);



    flags = (Byte) ((flags & kCarry)
                    | GetSignZeroBits35 (result)
                    | ((value ^ result) & kHalfCarry)
                    | (value == 0x80 ? kParity : 0)
                    | kSubtract);

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AdjustDecimal
//
//  DAA. The correction depends on N, H, and C from the addition or subtraction
//  before it, and on both digits of A.
//
////////////////////////////////////////////////////////////////////////////////

Byte Z80Alu::AdjustDecimal (Byte a, Byte & flags)
{
    Byte  correction = 0;
    Byte  result     = 0;
    bool  carry      = (flags & kCarry) != 0;



    if ((flags & kHalfCarry) != 0 || (a & 0x0F) > 0x09)
    {
        correction |= 0x06;
    }

    if (carry || a > 0x99)
    {
        correction |= 0x60;
        carry       = true;
    }

    result = (Byte) ((flags & kSubtract) != 0 ? a - correction : a + correction);
    flags  = (Byte) (GetSignZeroParity (result)
                     | ((a ^ result) & kHalfCarry)
                     | (flags & kSubtract)
                     | (carry ? kCarry : 0));

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddWords
//
//  ADD HL,rr. S, Z, and P/V don't change.
//
////////////////////////////////////////////////////////////////////////////////

Word Z80Alu::AddWords (Word a, Word b, Byte & flags)
{
    uint32_t  sum    = (uint32_t) a + b;
    Word      result = (Word) sum;



    flags = (Byte) ((flags & (kSign | kZero | kParity))
                    | ((result >> 8) & kBits35)
                    | (((a ^ b ^ result) >> 8) & kHalfCarry)
                    | (sum > 0xFFFF ? kCarry : 0));

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddWordsWithCarry
//
////////////////////////////////////////////////////////////////////////////////

Word Z80Alu::AddWordsWithCarry (Word a, Word b, Byte & flags)
{
    uint32_t  sum      = (uint32_t) a + b + (flags & kCarry);
    Word      result   = (Word) sum;
    bool      overflow = ((a ^ result) & (b ^ result) & 0x8000) != 0;



    flags = (Byte) (((result >> 8) & (kSign | kBits35))
                    | (result == 0 ? kZero : 0)
                    | (((a ^ b ^ result) >> 8) & kHalfCarry)
                    | (overflow ? kParity : 0)
                    | (sum > 0xFFFF ? kCarry : 0));

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SubtractWordsWithCarry
//
////////////////////////////////////////////////////////////////////////////////

Word Z80Alu::SubtractWordsWithCarry (Word a, Word b, Byte & flags)
{
    int   difference = (int) a - b - (flags & kCarry);
    Word  result     = (Word) difference;
    bool  overflow   = ((a ^ b) & (a ^ result) & 0x8000) != 0;



    flags = (Byte) (((result >> 8) & (kSign | kBits35))
                    | (result == 0 ? kZero : 0)
                    | (((a ^ b ^ result) >> 8) & kHalfCarry)
                    | (overflow ? kParity : 0)
                    | kSubtract
                    | (difference < 0 ? kCarry : 0));

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Shift
//
//  The CB group's rotates and shifts. SLL is undocumented: it shifts left and
//  sets bit 0.
//
////////////////////////////////////////////////////////////////////////////////

Byte Z80Alu::Shift (int operation, Byte value, Byte & flags)
{
    Byte  carryIn = flags & kCarry;
    bool  isRight = (operation & 1) != 0;
    bool  carry   = (value & (isRight ? 0x01 : 0x80)) != 0;
    Byte  result  = (Byte) (isRight ? value >> 1 : value << 1);



    switch (operation)
    {
        case 0:  result |= carry ? 0x01 : 0;          break;    // RLC
        case 1:  result |= carry ? 0x80 : 0;          break;    // RRC
        case 2:  result |= carryIn;                   break;    // RL
        case 3:  result |= (Byte) (carryIn << 7);     break;    // RR
        case 5:  result |= value & 0x80;              break;    // SRA
        case 6:  result |= 0x01;                      break;    // SLL
        default:                                      break;    // SLA, SRL
    }

    flags = (Byte) (GetSignZeroParity (result) | (carry ? kCarry : 0));

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestBit
//
////////////////////////////////////////////////////////////////////////////////

void Z80Alu::TestBit (int bit, Byte value, Byte bits35Source, Byte & flags)
{
    Byte  tested = (Byte) (value & (1 << bit));



    flags = (Byte) ((flags & kCarry)
                    | kHalfCarry
                    | (tested & kSign)
                    | (tested == 0 ? kZero | kParity : 0)
                    | (bits35Source & kBits35));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetBlockLoadFlags
//
//  LDI and LDD. Bits 3 and 5 are bits 3 and 1 of A plus the byte copied.
//
////////////////////////////////////////////////////////////////////////////////

void Z80Alu::SetBlockLoadFlags (Byte a, Byte value, bool isCountLeft, Byte & flags)
{
    Byte  sum = (Byte) (a + value);



    flags = (Byte) ((flags & (kSign | kZero | kCarry))
                    | (sum & kBit3)
                    | ((sum << 4) & kBit5)
                    | (isCountLeft ? kParity : 0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetBlockCompareFlags
//
//  CPI and CPD. Bits 3 and 5 are bits 3 and 1 of the difference less H.
//
////////////////////////////////////////////////////////////////////////////////

void Z80Alu::SetBlockCompareFlags (Byte a, Byte value, bool isCountLeft, Byte & flags)
{
    Byte  result    = (Byte) (a - value);
    Byte  halfCarry = (Byte) ((a ^ value ^ result) & kHalfCarry);
    Byte  adjusted  = (Byte) (result - (halfCarry != 0 ? 1 : 0));



    flags = (Byte) ((flags & kCarry)
                    | (result & kSign)
                    | (result == 0 ? kZero : 0)
                    | halfCarry
                    | (adjusted & kBit3)
                    | ((adjusted << 4) & kBit5)
                    | (isCountLeft ? kParity : 0)
                    | kSubtract);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetBlockIoFlags
//
//  INI, IND, OUTI, and OUTD. b is B after its decrement.
//
////////////////////////////////////////////////////////////////////////////////

void Z80Alu::SetBlockIoFlags (Byte b, Byte value, Byte otherAddend, Byte & flags)
{
    int  sum = value + otherAddend;



    flags = (Byte) (GetSignZeroBits35 (b)
                    | ((value & 0x80) != 0 ? kSubtract : 0)
                    | (sum > 0xFF ? kHalfCarry | kCarry : 0)
                    | (HasEvenParity ((Byte) ((sum & 7) ^ b)) ? kParity : 0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetRepeatedIoFlags
//
//  INIR, INDR, OTIR, and OTDR when they repeat. The Z80 adjusts B again in the
//  cycles that move PC back, which changes H and P/V.
//
////////////////////////////////////////////////////////////////////////////////

void Z80Alu::SetRepeatedIoFlags (Byte b, Byte value, Byte & flags)
{
    Byte  adjusted  = b;
    bool  halfCarry = false;



    if ((flags & kCarry) != 0)
    {
        if ((value & 0x80) != 0)
        {
            adjusted  = (Byte) (b - 1);
            halfCarry = (b & 0x0F) == 0;
        }
        else
        {
            adjusted  = (Byte) (b + 1);
            halfCarry = (b & 0x0F) == 0x0F;
        }
    }

    if (!HasEvenParity (adjusted & 7))
    {
        flags ^= kParity;
    }

    flags = (Byte) ((flags & ~kHalfCarry) | (halfCarry ? kHalfCarry : 0));
}
