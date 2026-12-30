#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3IoLabels
//
//  What an access to an Apple /// I/O address does, in a few words: the
//  keyboard ports, the speaker and beeper, the video and A/D switches, the
//  joystick switches, the drive selects and the disk register, the 6551's
//  registers, and the registers of the two VIAs by the function each has on
//  the Apple ///. An address with no function has an empty label.
//
////////////////////////////////////////////////////////////////////////////////

class Apple3IoLabels
{
public:
    //  The label of an address in $C000-$C0FF, or of a VIA register at
    //  $FFD0-$FFEF; empty for any other.
    static std::string  GetLabel    (Word address);

    //  The label of a VIA register at $FFD0-$FFEF.
    static std::string  GetViaLabel (Word address);

private:
    static constexpr Word  kFirstIo   = 0xC000;
    static constexpr Word  kLastIo    = 0xC0FF;
    static constexpr Word  kFirstVia  = 0xFFD0;
    static constexpr Word  kFirstEVia = 0xFFE0;
    static constexpr Word  kLastVia   = 0xFFEF;
};
