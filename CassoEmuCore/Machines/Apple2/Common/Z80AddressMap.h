#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80AddressMap
//
//  The Apple address for each Z80 address. CP/M needs RAM at 0, where the Apple
//  has the 6502's zero page and stack, so the card moves the Apple's low RAM
//  and its I/O space to the top of the Z80's memory:
//
//      Z80            Apple
//      0000H-AFFFH    $1000-$BFFF    RAM
//      B000H-DFFFH    $D000-$FFFF    ROM or language card
//      E000H-EFFFH    $C000-$CFFF    I/O
//      F000H-FFFFH    $0000-$0FFF    zero page, stack, and text screen
//
//  The map only changes the top four bits, and it is one-to-one.
//
////////////////////////////////////////////////////////////////////////////////

class Z80AddressMap
{
public:
    static Word    ToApple (Word address) { return (Word) ((kApplePages[address >> 12] << 12) | (address & 0x0FFF)); }
    static Word    ToZ80   (Word address) { return (Word) ((kZ80Pages  [address >> 12] << 12) | (address & 0x0FFF)); }

private:
    static constexpr Byte  kApplePages[16] = { 0x1, 0x2, 0x3, 0x4, 0x5, 0x6, 0x7, 0x8,
                                               0x9, 0xA, 0xB, 0xD, 0xE, 0xF, 0xC, 0x0 };
    static constexpr Byte  kZ80Pages[16]   = { 0xF, 0x0, 0x1, 0x2, 0x3, 0x4, 0x5, 0x6,
                                               0x7, 0x8, 0x9, 0xA, 0xE, 0xB, 0xC, 0xD };
};
