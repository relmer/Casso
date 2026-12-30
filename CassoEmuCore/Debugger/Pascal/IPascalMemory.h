#pragma once

#include "Pch.h"
#include "Debugger/Pascal/PascalAddress.h"

struct PascalInterpreterInfo;





////////////////////////////////////////////////////////////////////////////////
//
//  IPascalMemory
//
//  The memory the p-machine is read from, which is in three parts:
//
//  - system: the interpreter, its tables, the zero page, and the 6502's stack;
//  - data: the frames and the heap;
//  - code: the segments.
//
//  On a 64K Apple II the three are the memory the CPU has mapped. On a 128K
//  system the code is in auxiliary memory and everything else in main memory.
//  On the Apple ///, the system part is in the system bank and the highest
//  switched bank, with the zero page and the stack in pages the interpreter
//  selects, and the data and the code are in extended memory.
//  SelectInterpreter sets which of these the other calls read.
//
////////////////////////////////////////////////////////////////////////////////

class IPascalMemory
{
public:
    virtual ~IPascalMemory() = default;

    //  Null for the memory the CPU has mapped.
    virtual void  SelectInterpreter (const PascalInterpreterInfo * info) = 0;

    virtual bool  TryPeekSystem   (Word address, Byte & outValue) const = 0;
    virtual bool  TryPeekData     (Word address, Byte & outValue) const = 0;
    virtual bool  TryPeekCode     (PCodeAddress address, Byte & outValue) const = 0;
    virtual bool  TryPeekDataSpan (Word first, std::span<Byte> out) const = 0;
    virtual bool  TryPeekCodeSpan (PCodeAddress first, std::span<Byte> out) const = 0;
    virtual bool  TryPokeSystem   (Word address, Byte value)            = 0;

    //  What TryPeekSystem reads with an Apple /// interpreter, whichever is
    //  selected. False on another machine.
    virtual bool  TryPeekApple3   (Word address, Byte & outValue) const = 0;

    //  What the 6502 reads now.
    virtual bool  TryPeekMapped   (Word address, Byte & outValue) const = 0;

    //  The extension byte of a zero-page pointer, 0 on the Apple II.
    virtual Byte  GetExtension    (Byte pointer) const = 0;

    //  Whether the 6502 has the system part mapped at an address, and where an
    //  address is, as PascalAddress::GetPlace has it.
    virtual bool      IsSystemMapped (Word address) const = 0;
    virtual uint32_t  GetMappedPlace (Word address) const = 0;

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

    bool  TryPeekSystemWord (Word address, Word & outValue) const
    {
        Byte  low  = 0;
        Byte  high = 0;
        bool  read = TryPeekSystem (address, low) && TryPeekSystem ((Word) (address + 1), high);



        outValue = (Word) (low | (high << 8));

        return read;
    }

    bool  TryPeekMappedWord (Word address, Word & outValue) const
    {
        Byte  low  = 0;
        Byte  high = 0;
        bool  read = TryPeekMapped (address, low) && TryPeekMapped ((Word) (address + 1), high);



        outValue = (Word) (low | (high << 8));

        return read;
    }

    bool  TryPeekCodeWord (PCodeAddress address, Word & outValue) const
    {
        Byte  low  = 0;
        Byte  high = 0;
        bool  read = TryPeekCode (address, low) && TryPeekCode (address + 1, high);



        outValue = (Word) (low | (high << 8));

        return read;
    }

    bool  TryPokeSystemWord (Word address, Word value)
    {
        return TryPokeSystem (address, (Byte) value) && TryPokeSystem ((Word) (address + 1), (Byte) (value >> 8));
    }
};
