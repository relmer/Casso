#pragma once

#include "Pch.h"

#include "Z80/Z80Registers.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80InstructionSemantics
//
//  The registers and flags each Z80 instruction reads and writes, by the bit
//  fields CpuZ80 decodes. It is what the instruction uses, and not what changed:
//  XOR A reads A, and INC HL writes H when only L changes.
//
//  SP is listed only where it is an operand. A push, a pop, a call, and a return
//  have usesStack. Bits 3 and 5 of F, which have no names in Zilog's manual, are
//  not listed.
//
//  A table beside a CPU can differ from it, so a test runs every opcode on
//  CpuZ80 and compares.
//
////////////////////////////////////////////////////////////////////////////////

class Z80InstructionSemantics
{
public:
    static constexpr uint32_t  kA        = 0x0001;
    static constexpr uint32_t  kF        = 0x0002;    // F as half of AF, as in PUSH AF
    static constexpr uint32_t  kB        = 0x0004;
    static constexpr uint32_t  kC        = 0x0008;
    static constexpr uint32_t  kD        = 0x0010;
    static constexpr uint32_t  kE        = 0x0020;
    static constexpr uint32_t  kH        = 0x0040;
    static constexpr uint32_t  kL        = 0x0080;
    static constexpr uint32_t  kIX       = 0x0100;    // either half too
    static constexpr uint32_t  kIY       = 0x0200;
    static constexpr uint32_t  kSP       = 0x0400;
    static constexpr uint32_t  kI        = 0x0800;
    static constexpr uint32_t  kR        = 0x1000;
    static constexpr uint32_t  kAfAlt    = 0x2000;
    static constexpr uint32_t  kOtherAlt = 0x4000;    // BC', DE', and HL'
    static constexpr uint32_t  kAF       = kA | kF;
    static constexpr uint32_t  kBC       = kB | kC;
    static constexpr uint32_t  kDE       = kD | kE;
    static constexpr uint32_t  kHL       = kH | kL;

    static constexpr Byte      kCarry      = 0x01;
    static constexpr Byte      kSubtract   = 0x02;
    static constexpr Byte      kParity     = 0x04;
    static constexpr Byte      kHalfCarry  = 0x10;
    static constexpr Byte      kZero       = 0x40;
    static constexpr Byte      kSign       = 0x80;
    static constexpr Byte      kNamedFlags = kCarry | kSubtract | kParity | kHalfCarry | kZero | kSign;

    struct Use
    {
        uint32_t  readsRegisters  = 0;
        uint32_t  writesRegisters = 0;
        Byte      readsFlags      = 0;
        Byte      writesFlags     = 0;
        bool      usesStack       = false;
    };

    //  Nothing is used when the bytes end inside the instruction.
    static Use  Find (std::span<const Byte> bytes);

    struct Name
    {
        uint32_t      bits = 0;
        const char  * name = nullptr;
    };

    //  The registers of a set, as Z80RegisterNames has them: a pair where the set
    //  has both halves, and the half alone otherwise.
    static std::vector<Name>  GetNames (uint32_t registers);

private:
    static uint32_t  GetRegister     (int code, uint32_t index, bool isMemoryForm);
    static uint32_t  GetPair         (int code, uint32_t index);
    static Byte      GetCondition    (int code);

    static Use  FindBlock0        (Byte opcode, uint32_t index);
    static Use  FindLoad          (Byte opcode, uint32_t index);
    static Use  FindAccumulator   (int y);
    static Use  FindAlu           (int operation, uint32_t value);
    static Use  FindBlock3        (Byte opcode, uint32_t index);
    static Use  FindCb            (Byte opcode, bool isIndexed, uint32_t index);
    static Use  FindEd            (Byte opcode);
    static Use  FindEdAccumulator (int y);
    static Use  FindEdBlock       (int z);
};
