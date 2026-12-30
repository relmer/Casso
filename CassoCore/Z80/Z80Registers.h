#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Registers
//
//  The Z80's register file, with the high register of each pair in the high
//  byte. The "Alt" pairs are the ones Zilog writes with a prime.
//
//  wz and q aren't visible to a program. wz is the address latch, which affects
//  bits 3 and 5 of F after BIT n,(HL). q is F if the last instruction set it,
//  and 0 if it didn't, which affects the same bits after SCF and CCF.
//
////////////////////////////////////////////////////////////////////////////////

struct Z80Registers
{
    Word    af            = 0xFFFF;
    Word    bc            = 0;
    Word    de            = 0;
    Word    hl            = 0;
    Word    afAlt         = 0;
    Word    bcAlt         = 0;
    Word    deAlt         = 0;
    Word    hlAlt         = 0;
    Word    ix            = 0;
    Word    iy            = 0;
    Word    sp            = 0xFFFF;
    Word    pc            = 0;
    Word    wz            = 0;
    Byte    i             = 0;
    Byte    r             = 0;
    Byte    q             = 0;
    Byte    interruptMode = 0;
    bool    iff1          = false;
    bool    iff2          = false;
    bool    isHalted      = false;
    bool    isEiPending   = false;

    bool operator== (const Z80Registers &) const = default;
};
