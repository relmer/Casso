#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Alu
//
//  The Z80's arithmetic. Each function returns the result and sets every bit of
//  F, including the undocumented bits 3 and 5. The flags parameter is F before
//  the instruction, and the function replaces it.
//
////////////////////////////////////////////////////////////////////////////////

class Z80Alu
{
public:
    static constexpr Byte  kCarry     = 0x01;
    static constexpr Byte  kSubtract  = 0x02;
    static constexpr Byte  kParity    = 0x04;    // also overflow
    static constexpr Byte  kBit3      = 0x08;
    static constexpr Byte  kHalfCarry = 0x10;
    static constexpr Byte  kBit5      = 0x20;
    static constexpr Byte  kZero      = 0x40;
    static constexpr Byte  kSign      = 0x80;
    static constexpr Byte  kBits35    = kBit3 | kBit5;

    static bool  HasEvenParity          (Byte value);
    static Byte  GetSignZeroBits35      (Byte value);
    static Byte  GetSignZeroParity      (Byte value);

    static Byte  Add                    (Byte a, Byte b, bool carryIn, Byte & flags);
    static Byte  Subtract               (Byte a, Byte b, bool carryIn, Byte & flags);
    static void  Compare                (Byte a, Byte b, Byte & flags);
    static Byte  And                    (Byte a, Byte b, Byte & flags);
    static Byte  Xor                    (Byte a, Byte b, Byte & flags);
    static Byte  Or                     (Byte a, Byte b, Byte & flags);
    static Byte  Increment              (Byte value, Byte & flags);
    static Byte  Decrement              (Byte value, Byte & flags);
    static Byte  AdjustDecimal          (Byte a, Byte & flags);

    static Word  AddWords               (Word a, Word b, Byte & flags);
    static Word  AddWordsWithCarry      (Word a, Word b, Byte & flags);
    static Word  SubtractWordsWithCarry (Word a, Word b, Byte & flags);

    // operation is bits 3-5 of the CB opcode: RLC, RRC, RL, RR, SLA, SRA, SLL, SRL.
    static Byte  Shift                  (int operation, Byte value, Byte & flags);

    // bits35Source is the byte whose bits 3 and 5 go to F.
    static void  TestBit                (int bit, Byte value, Byte bits35Source, Byte & flags);

    static void  SetBlockLoadFlags      (Byte a, Byte value, bool isCountLeft, Byte & flags);
    static void  SetBlockCompareFlags   (Byte a, Byte value, bool isCountLeft, Byte & flags);

    // otherAddend is the byte the Z80 adds to value: C plus or minus 1 for an
    // input, and L after its change for an output.
    static void  SetBlockIoFlags        (Byte b, Byte value, Byte otherAddend, Byte & flags);
    static void  SetRepeatedIoFlags     (Byte b, Byte value, Byte & flags);
};
