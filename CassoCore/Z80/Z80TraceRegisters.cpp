#include "Pch.h"

#include "Z80/Z80TraceRegisters.h"
#include "Z80/Z80RegisterNames.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80TraceRegisters::Make
//
////////////////////////////////////////////////////////////////////////////////

Z80TraceRegisters Z80TraceRegisters::Make (const Z80Registers & registers)
{
    return { registers.af, registers.bc, registers.de, registers.hl, registers.sp, registers.ix, registers.iy };
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80TraceRegisters::GetRegisters
//
////////////////////////////////////////////////////////////////////////////////

Z80Registers Z80TraceRegisters::GetRegisters (Word pc) const
{
    Z80Registers  registers;



    registers.af = af;
    registers.bc = bc;
    registers.de = de;
    registers.hl = hl;
    registers.sp = sp;
    registers.ix = ix;
    registers.iy = iy;
    registers.pc = pc;

    return registers;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80TraceRegisters::TryGet
//
////////////////////////////////////////////////////////////////////////////////

bool Z80TraceRegisters::TryGet (const std::string & name, Word pc, Word & outValue) const
{
    static constexpr std::string_view    kLeftOut[] = { "AF'", "BC'", "DE'", "HL'", "I", "R", "IM", "IFF1", "IFF2" };



    if (std::ranges::contains (kLeftOut, name))
    {
        return false;
    }

    return Z80RegisterNames::TryGet (GetRegisters (pc), name, outValue);
}
