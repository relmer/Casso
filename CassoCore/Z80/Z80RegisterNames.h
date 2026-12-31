#pragma once

#include "Pch.h"

#include "Z80/Z80Registers.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80RegisterNames
//
//  The Z80's registers and flags by the names the debugger's commands and
//  expressions use, in capitals: Zilog's names, with a ' for the alternates,
//  and F.S to F.C for the flags.
//
////////////////////////////////////////////////////////////////////////////////

class Z80RegisterNames
{
public:
    static constexpr const char  * kpszList = "A, F, B, C, D, E, H, L, AF, BC, DE, HL, AF', BC', DE', HL', IX, IY, SP, PC, I, R, IM, IFF1, and IFF2";

    static bool  IsName     (const std::string & name);
    static bool  TryGet     (const Z80Registers & registers, const std::string & name, Word & outValue);

    //  The largest value the register can have, or 0 for a name that isn't
    //  one of the registers in the list, as a flag's isn't.
    static Word  GetMost    (const std::string & name);

    //  False for a flag, a name that isn't a register's, or a value over
    //  GetMost.
    static bool  TrySet     (Z80Registers & registers, const std::string & name, Word value);

    //  A flag's bit in F by its letter: S, Z, Y, H, X, P or V, N, and C.
    static bool  TryGetFlag (char letter, Byte & outBit);

    //  "SZYHXPNC", with a period for each flag that is 0.
    static std::string  FormatFlags (Byte f);

private:
    static constexpr std::string_view  kFlagLetters = "CNPXHYZS";    // from bit 0

    static Word  * FindPair (Z80Registers & registers, const std::string & name);
    static Byte  * FindByte (Z80Registers & registers, const std::string & name);
    static bool  * FindBit  (Z80Registers & registers, const std::string & name);
    static bool    FindHalf (const std::string & name, std::string & outPair, bool & outIsHigh);
};
