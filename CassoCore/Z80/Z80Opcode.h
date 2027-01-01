#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Opcode
//
//  One opcode with the prefix before it: none, CB, ED, DD, FD, DD CB, or FD CB. In
//  the last two the instruction's displacement is between the prefix and the
//  opcode, and isn't part of either.
//
////////////////////////////////////////////////////////////////////////////////

struct Z80Opcode
{
    Word  prefix = 0;
    Byte  opcode = 0;

    auto  operator<=> (const Z80Opcode &) const = default;

    //  "ED B0", with the mark before each byte.
    std::string  Format (const char * mark = "") const;

    //  The opcode of the instruction in these bytes. False when they end inside it.
    static bool  TryRead       (std::span<const Byte> bytes, Z80Opcode & outOpcode);

    //  Opcodes as they are written, one after another and without displacements:
    //  ED B0 76 DD CB 46 is three of them.
    static bool  TryParse      (std::span<const Byte> values, std::vector<Z80Opcode> & outOpcodes, std::string & outError);

    //  Each documented opcode of a mnemonic, or each undocumented one when it has no
    //  others. Empty for a word that isn't a Z80 mnemonic.
    static std::vector<Z80Opcode>  Find (const std::string & mnemonic);

    static constexpr Byte  kCb = 0xCB;
    static constexpr Byte  kDd = 0xDD;
    static constexpr Byte  kEd = 0xED;
    static constexpr Byte  kFd = 0xFD;
};
