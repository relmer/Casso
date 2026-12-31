#include "Pch.h"

#include "Z80/Z80InstructionSemantics.h"

#include "Z80/Z80Disassembler.h"





static constexpr Byte  s_kAddFlags    = Z80InstructionSemantics::kHalfCarry | Z80InstructionSemantics::kSubtract | Z80InstructionSemantics::kCarry;
static constexpr Byte  s_kResultFlags = Z80InstructionSemantics::kSign | Z80InstructionSemantics::kZero | Z80InstructionSemantics::kHalfCarry |
                                        Z80InstructionSemantics::kParity | Z80InstructionSemantics::kSubtract;
static constexpr Byte  s_kBlockFlags  = Z80InstructionSemantics::kHalfCarry | Z80InstructionSemantics::kParity | Z80InstructionSemantics::kSubtract;





////////////////////////////////////////////////////////////////////////////////
//
//  Z80InstructionSemantics::Find
//
////////////////////////////////////////////////////////////////////////////////

Z80InstructionSemantics::Use Z80InstructionSemantics::Find (std::span<const Byte> bytes)
{
    static constexpr Byte  kCb       = 0xCB;
    static constexpr Byte  kDd       = 0xDD;
    static constexpr Byte  kEd       = 0xED;
    static constexpr Byte  kFd       = 0xFD;
    size_t                 length    = Z80Disassembler::GetLength (bytes);
    bool                   isIndexed = length > 1 && (bytes[0] == kDd || bytes[0] == kFd);
    uint32_t               index     = !isIndexed ? kHL : (bytes[0] == kDd) ? kIX : kIY;
    size_t                 at        = isIndexed ? 1 : 0;
    Byte                   opcode    = 0;



    if (length == 0)
    {
        return {};
    }

    opcode = bytes[at];

    //  A prefix alone does nothing.
    if (opcode == kDd || opcode == kFd)
    {
        return {};
    }

    if (opcode == kCb)
    {
        return FindCb (bytes[length - 1], isIndexed, index);
    }

    if (opcode == kEd)
    {
        return FindEd (bytes[at + 1]);
    }

    switch (opcode >> 6)
    {
    case 0:  return FindBlock0 (opcode, index);
    case 2:  return FindAlu ((opcode >> 3) & 7, GetRegister (opcode & 7, index, false));
    case 3:  return FindBlock3 (opcode, index);
    default: return FindLoad (opcode, index);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80InstructionSemantics::FindLoad
//
//  LD r,r'. In a form with memory, H and L are not halves of the index register.
//
////////////////////////////////////////////////////////////////////////////////

Z80InstructionSemantics::Use Z80InstructionSemantics::FindLoad (Byte opcode, uint32_t index)
{
    static constexpr Byte  kHalt    = 0x76;
    static constexpr int   kMemory  = 6;
    int                    to       = (opcode >> 3) & 7;
    int                    from     = opcode & 7;
    bool                   isMemory = to == kMemory || from == kMemory;
    Use                    use;



    if (opcode == kHalt)
    {
        return use;
    }

    use.readsRegisters  = GetRegister (from, index, isMemory) | ((to == kMemory) ? index : 0);
    use.writesRegisters = (to == kMemory) ? 0 : GetRegister (to, index, isMemory);

    return use;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80InstructionSemantics::GetNames
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Z80InstructionSemantics::Name> Z80InstructionSemantics::GetNames (uint32_t registers)
{
    //  Each pair is before its halves.
    static constexpr Name  kNames[] =
    {
        { kAF, "AF" }, { kA, "A" }, { kF, "F" },
        { kBC, "BC" }, { kB, "B" }, { kC, "C" },
        { kDE, "DE" }, { kD, "D" }, { kE, "E" },
        { kHL, "HL" }, { kH, "H" }, { kL, "L" },
        { kIX, "IX" }, { kIY, "IY" }, { kSP, "SP" }, { kI, "I" }, { kR, "R" },
        { kAfAlt, "AF'" }, { kOtherAlt, "BC'" }, { kOtherAlt, "DE'" }, { kOtherAlt, "HL'" },
    };
    uint32_t               left     = registers;
    std::vector<Name>      names;



    for (const Name & each : kNames)
    {
        if ((left & each.bits) == each.bits)
        {
            names.push_back (each);
            left &= (each.bits == kOtherAlt) ? ~0u : ~each.bits;
        }
    }

    return names;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80InstructionSemantics::GetRegister
//
//  A register field of an opcode. Its memory form reads the register with the
//  address.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Z80InstructionSemantics::GetRegister (int code, uint32_t index, bool isMemoryForm)
{
    static constexpr uint32_t  kHalves[] = { kB, kC, kD, kE, kH, kL, 0, kA };
    static constexpr int       kMemory   = 6;
    bool                       isHalf    = (kHalves[code] & kHL) != 0;



    return (code == kMemory || (isHalf && !isMemoryForm && index != kHL)) ? index : kHalves[code];
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80InstructionSemantics::GetPair
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Z80InstructionSemantics::GetPair (int code, uint32_t index)
{
    const uint32_t  kPairs[] = { kBC, kDE, index, kSP };



    return kPairs[code];
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80InstructionSemantics::GetCondition
//
//  The flag of NZ, Z, NC, C, PO, PE, P, or M.
//
////////////////////////////////////////////////////////////////////////////////

Byte Z80InstructionSemantics::GetCondition (int code)
{
    static constexpr Byte  kConditions[] = { kZero, kCarry, kParity, kSign };



    return kConditions[code >> 1];
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80InstructionSemantics::FindBlock0
//
////////////////////////////////////////////////////////////////////////////////

Z80InstructionSemantics::Use Z80InstructionSemantics::FindBlock0 (Byte opcode, uint32_t index)
{
    static constexpr int  kMemory = 6;
    int                   y       = (opcode >> 3) & 7;
    int                   z       = opcode & 7;
    bool                  isOdd   = (y & 1) != 0;
    uint32_t              pair    = GetPair (y >> 1, index);
    uint32_t              one     = GetRegister (y, index, false);
    Use                   use;



    switch (z)
    {
    case 0:     // NOP, EX AF,AF', DJNZ, JR, JR cc
        use.readsRegisters  = (y == 1) ? (kAF | kAfAlt) : (y == 2) ? kB : 0;
        use.writesRegisters = use.readsRegisters;
        use.readsFlags      = (y >= 4) ? GetCondition (y - 4) : (Byte) 0;
        break;

    case 1:     // LD rp,nn and ADD HL,rp
        use.readsRegisters  = isOdd ? (index | pair) : 0;
        use.writesRegisters = isOdd ? index : pair;
        use.writesFlags     = isOdd ? s_kAddFlags : (Byte) 0;
        break;

    case 2:     // the loads through BC, DE, and an address
        use.readsRegisters  = (y < 4) ? ((y < 2) ? kBC : kDE) : 0;
        use.writesRegisters = !isOdd ? 0 : (y == 5) ? index : kA;
        use.readsRegisters |= isOdd ? 0 : (y == 4) ? index : kA;
        break;

    case 3:     // INC rp and DEC rp
        use.readsRegisters  = pair;
        use.writesRegisters = pair;
        break;

    case 4:     // INC r and DEC r
    case 5:
        use.readsRegisters  = one;
        use.writesRegisters = (y == kMemory) ? 0 : one;
        use.writesFlags     = s_kResultFlags;
        break;

    case 6:     // LD r,n
        use.readsRegisters  = (y == kMemory) ? one : 0;
        use.writesRegisters = (y == kMemory) ? 0 : one;
        break;

    default:
        use = FindAccumulator (y);
        break;
    }

    return use;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80InstructionSemantics::FindAccumulator
//
//  The instructions with no operand, on A and the carry.
//
////////////////////////////////////////////////////////////////////////////////

Z80InstructionSemantics::Use Z80InstructionSemantics::FindAccumulator (int y)
{
    static constexpr Use  kUses[] =
    {
        { kA, kA, 0,                               s_kAddFlags                             },    // RLCA
        { kA, kA, 0,                               s_kAddFlags                             },    // RRCA
        { kA, kA, kCarry,                          s_kAddFlags                             },    // RLA
        { kA, kA, kCarry,                          s_kAddFlags                             },    // RRA
        { kA, kA, kCarry | kHalfCarry | kSubtract, kSign | kZero | kHalfCarry | kParity | kCarry },    // DAA
        { kA, kA, 0,                               kHalfCarry | kSubtract                  },    // CPL
        { 0,  0,  0,                               s_kAddFlags                             },    // SCF
        { 0,  0,  kCarry,                          s_kAddFlags                             },    // CCF
    };



    return kUses[y];
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80InstructionSemantics::FindAlu
//
////////////////////////////////////////////////////////////////////////////////

Z80InstructionSemantics::Use Z80InstructionSemantics::FindAlu (int operation, uint32_t value)
{
    static constexpr int  kAdc = 1;
    static constexpr int  kSbc = 3;
    static constexpr int  kCp  = 7;
    Use                   use;



    use.readsRegisters  = kA | value;
    use.writesRegisters = (operation == kCp) ? 0 : kA;
    use.readsFlags      = (operation == kAdc || operation == kSbc) ? kCarry : (Byte) 0;
    use.writesFlags     = kNamedFlags;

    return use;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80InstructionSemantics::FindBlock3
//
////////////////////////////////////////////////////////////////////////////////

Z80InstructionSemantics::Use Z80InstructionSemantics::FindBlock3 (Byte opcode, uint32_t index)
{
    static constexpr int  kAfCode = 3;
    int                   y       = (opcode >> 3) & 7;
    int                   z       = opcode & 7;
    bool                  isOdd   = (y & 1) != 0;
    uint32_t              pair    = ((y >> 1) == kAfCode) ? kAF : GetPair (y >> 1, index);
    Use                   use;



    switch (opcode)
    {
    case 0xD3:  use.readsRegisters = kA;                              return use;    // OUT (n),A
    case 0xDB:  use.readsRegisters = kA;  use.writesRegisters = kA;   return use;    // IN A,(n)
    case 0xE9:  use.readsRegisters = index;                           return use;    // JP (HL)

    case 0xD9:  // EXX
        use.readsRegisters  = kBC | kDE | kHL | kOtherAlt;
        use.writesRegisters = use.readsRegisters;
        return use;

    case 0xE3:  // EX (SP),HL
        use.readsRegisters  = index | kSP;
        use.writesRegisters = index;
        return use;

    case 0xEB:  // EX DE,HL, which has no form with IX or IY
        use.readsRegisters  = kDE | kHL;
        use.writesRegisters = use.readsRegisters;
        return use;

    case 0xF9:  // LD SP,HL
        use.readsRegisters  = index;
        use.writesRegisters = kSP;
        return use;

    default:
        break;
    }

    switch (z)
    {
    case 0:     // RET cc
    case 4:     // CALL cc
        use.readsFlags = GetCondition (y);
        use.usesStack  = true;
        break;

    case 1:     // POP and RET
        use.writesRegisters = isOdd ? 0 : pair;
        use.writesFlags     = (!isOdd && pair == kAF) ? kNamedFlags : (Byte) 0;
        use.usesStack       = true;
        break;

    case 2:     // JP cc
        use.readsFlags = GetCondition (y);
        break;

    case 5:     // PUSH and CALL
        use.readsRegisters = isOdd ? 0 : pair;
        use.usesStack      = true;
        break;

    case 6:
        use = FindAlu (y, 0);
        break;

    case 7:     // RST
        use.usesStack = true;
        break;

    default:    // JP, DI, and EI
        break;
    }

    return use;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80InstructionSemantics::FindCb
//
//  With an index register, the operand is always memory, and any code but 6 is a
//  register that gets a copy of the result.
//
////////////////////////////////////////////////////////////////////////////////

Z80InstructionSemantics::Use Z80InstructionSemantics::FindCb (Byte opcode, bool isIndexed, uint32_t index)
{
    static constexpr int  kMemory  = 6;
    int                   x        = opcode >> 6;
    int                   y        = (opcode >> 3) & 7;
    int                   z        = opcode & 7;
    bool                  isMemory = isIndexed || z == kMemory;
    uint32_t              value    = isMemory ? index : GetRegister (z, kHL, true);
    uint32_t              copy     = (z == kMemory) ? 0 : GetRegister (z, kHL, true);
    Use                   use;



    use.readsRegisters  = value;
    use.writesRegisters = (x == 1) ? 0 : copy;

    if (x == 0)
    {
        use.readsFlags  = (y == 2 || y == 3) ? kCarry : (Byte) 0;
        use.writesFlags = kNamedFlags;
    }
    else if (x == 1)
    {
        use.writesFlags = s_kResultFlags;
    }

    return use;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80InstructionSemantics::FindEd
//
////////////////////////////////////////////////////////////////////////////////

Z80InstructionSemantics::Use Z80InstructionSemantics::FindEd (Byte opcode)
{
    static constexpr int  kNoRegister = 6;
    int                   x           = opcode >> 6;
    int                   y           = (opcode >> 3) & 7;
    int                   z           = opcode & 7;
    bool                  isOdd       = (y & 1) != 0;
    uint32_t              pair        = GetPair (y >> 1, kHL);
    uint32_t              one         = (y == kNoRegister) ? 0 : GetRegister (y, kHL, true);
    Use                   use;



    if (x == 2 && y >= 4 && z < 4)
    {
        return FindEdBlock (z);
    }

    if (x != 1)
    {
        return use;
    }

    switch (z)
    {
    case 0:     // IN r,(C)
        use.readsRegisters  = kBC;
        use.writesRegisters = one;
        use.writesFlags     = s_kResultFlags;
        break;

    case 1:     // OUT (C),r
        use.readsRegisters = kBC | one;
        break;

    case 2:     // SBC HL,rp and ADC HL,rp
        use.readsRegisters  = kHL | pair;
        use.writesRegisters = kHL;
        use.readsFlags      = kCarry;
        use.writesFlags     = kNamedFlags;
        break;

    case 3:     // LD (nn),rp and LD rp,(nn)
        use.readsRegisters  = isOdd ? 0 : pair;
        use.writesRegisters = isOdd ? pair : 0;
        break;

    case 4:     // NEG
        use.readsRegisters  = kA;
        use.writesRegisters = kA;
        use.writesFlags     = kNamedFlags;
        break;

    case 5:     // RETN and RETI
        use.usesStack = true;
        break;

    case 7:
        use = FindEdAccumulator (y);
        break;

    default:    // IM
        break;
    }

    return use;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80InstructionSemantics::FindEdAccumulator
//
////////////////////////////////////////////////////////////////////////////////

Z80InstructionSemantics::Use Z80InstructionSemantics::FindEdAccumulator (int y)
{
    static constexpr Use  kUses[] =
    {
        { kA,       kI, 0, 0              },    // LD I,A
        { kA,       kR, 0, 0              },    // LD R,A
        { kI,       kA, 0, s_kResultFlags },    // LD A,I
        { kR,       kA, 0, s_kResultFlags },    // LD A,R
        { kA | kHL, kA, 0, s_kResultFlags },    // RRD
        { kA | kHL, kA, 0, s_kResultFlags },    // RLD
        {},
        {},
    };



    return kUses[y];
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80InstructionSemantics::FindEdBlock
//
//  The forms that count down or repeat use the same registers.
//
////////////////////////////////////////////////////////////////////////////////

Z80InstructionSemantics::Use Z80InstructionSemantics::FindEdBlock (int z)
{
    static constexpr Use  kUses[] =
    {
        { kBC | kDE | kHL, kBC | kDE | kHL, 0, s_kBlockFlags  },    // LDI
        { kA | kBC | kHL,  kBC | kHL,       0, s_kResultFlags },    // CPI
        { kBC | kHL,       kB | kHL,        0, kNamedFlags    },    // INI
        { kBC | kHL,       kB | kHL,        0, kNamedFlags    },    // OUTI
    };



    return kUses[z];
}
