#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IigsCalls
//
//  The names of the Apple IIgs toolbox and GS/OS calls, for a disassembly. A
//  toolbox call loads X with its function number in the high byte and its tool
//  set in the low byte, then calls $E10000. A GS/OS or ProDOS 16 call is a
//  JSL to $E100A8 followed by the call number and the parameter block's
//  address.
//
////////////////////////////////////////////////////////////////////////////////

class IigsCalls
{
public:
    //  A toolbox call's name, or its tool set's name and the function's
    //  number when the call isn't in the table.
    static std::string  GetToolCallName (Word call);

    //  A GS/OS call's name ($20xx) or a ProDOS 16 call's ($00xx); empty when
    //  the number isn't a call.
    static std::string  GetOsCallName (Word call);

    static constexpr uint32_t  kToolEntry        = 0xE10000;
    static constexpr uint32_t  kToolEntryAlt     = 0xE10004;
    static constexpr uint32_t  kOsEntry          = 0xE100A8;

private:
    static constexpr Byte      kFirstStandardCall = 0x01;
    static constexpr Byte      kLastStandardCall  = 0x06;
    static constexpr Word      kGsOsClass         = 0x2000;
};
