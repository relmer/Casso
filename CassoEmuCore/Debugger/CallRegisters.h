#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  CallRegisters
//
//  The llvm-mos registers at a call: A, X, Y, P, and the RC registers in
//  zero page from RC0 up, read as the JSR ran. A caller's variable in one of
//  them is read from these.
//
////////////////////////////////////////////////////////////////////////////////

struct CallRegisters
{
    static constexpr size_t  kRcCount = 32;

    Byte                        a  = 0;
    Byte                        x  = 0;
    Byte                        y  = 0;
    Byte                        p  = 0;
    std::array<Byte, kRcCount>  rc = {};
};
