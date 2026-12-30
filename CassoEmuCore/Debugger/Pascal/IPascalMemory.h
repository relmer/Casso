#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IPascalMemory
//
//  The memory the p-machine is read from. On a 128K system the code is in
//  auxiliary memory and everything else in main memory, so the two are read
//  through separate calls. SelectBanks sets the space each call reads; an
//  empty word is the memory the CPU has mapped.
//
////////////////////////////////////////////////////////////////////////////////

class IPascalMemory
{
public:
    virtual ~IPascalMemory() = default;

    virtual void  SelectBanks     (const char * dataSpace, const char * codeSpace) = 0;

    virtual bool  TryPeekData     (Word address, Byte & outValue) const = 0;
    virtual bool  TryPeekCode     (Word address, Byte & outValue) const = 0;
    virtual bool  TryPeekDataSpan (Word first, std::span<Byte> out) const = 0;
    virtual bool  TryPeekCodeSpan (Word first, std::span<Byte> out) const = 0;
    virtual bool  TryPokeData     (Word address, Byte value)            = 0;

    //  True where ROM is mapped, as it is over the language card during a call
    //  to the Monitor.
    virtual bool  IsRom           (Word address) const = 0;

    //  The 6502's PC and stack pointer. The p-machine's SP is the 6502's.
    virtual Word  GetPc           () const         = 0;
    virtual Byte  GetStackPointer () const         = 0;
    virtual void  SetStackPointer (Byte value)     = 0;
    virtual Byte  GetAccumulator  () const         = 0;

    bool  TryPeekDataWord (Word address, Word & outValue) const
    {
        Byte  low  = 0;
        Byte  high = 0;
        bool  read = TryPeekData (address, low) && TryPeekData ((Word) (address + 1), high);



        outValue = (Word) (low | (high << 8));

        return read;
    }

    bool  TryPeekCodeWord (Word address, Word & outValue) const
    {
        Byte  low  = 0;
        Byte  high = 0;
        bool  read = TryPeekCode (address, low) && TryPeekCode ((Word) (address + 1), high);



        outValue = (Word) (low | (high << 8));

        return read;
    }

    bool  TryPokeDataWord (Word address, Word value)
    {
        return TryPokeData (address, (Byte) value) && TryPokeData ((Word) (address + 1), (Byte) (value >> 8));
    }
};
