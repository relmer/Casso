#pragma once

#include "Pch.h"

#include "Core/IMachineState.h"

class CpuZ80;





////////////////////////////////////////////////////////////////////////////////
//
//  Z80StateSection
//
//  The section with a Z80's state, inside the section of the card that the Z80
//  is on.
//
////////////////////////////////////////////////////////////////////////////////

class Z80StateSection
{
public:
    static HRESULT  Save (StateWriter & writer, const CpuZ80 & cpu);
    static HRESULT  Load (StateReader & reader, CpuZ80 & cpu);

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('Z', '8', '0', ' ');
    static constexpr uint16_t  kStateVersion = 1;

private:
    static constexpr Byte  kPrefixDd      = 0xDD;
    static constexpr Byte  kPrefixFd      = 0xFD;
    static constexpr Byte  kLastInterrupt = 2;      // interrupt modes 0 to 2
};
