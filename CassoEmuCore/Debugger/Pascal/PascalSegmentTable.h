#pragma once

#include "Pch.h"

#include "Debugger/Pascal/PascalAddress.h"
#include "Debugger/Pascal/PascalCodeImage.h"

class  PascalMachine;
struct PascalCall;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLoadedSegment
//
//  A segment in memory. first is the address of the first byte of
//  code.bytes, so an address is first plus an offset in the segment.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalLoadedSegment
{
    //  Where the 6502 code of an assembly procedure is, up to its attribute table.
    struct Assembly
    {
        int           procedure = 0;
        PCodeAddress  first     = 0;
        PCodeAddress  end       = 0;
    };

    PCodeAddress           first = 0;
    PCodeAddress           last  = 0;     // the address SEG has while the segment runs
    PascalCodeSegment      code;

    std::vector<Assembly>  assembly;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSegmentTable
//
//  The segments the interpreter has in memory, read from its segment table.
//  A segment that was released has a count of 0, and the memory it was in can
//  have other code.
//
////////////////////////////////////////////////////////////////////////////////

class PascalSegmentTable
{
public:
    //  The loaded segments in the order of their numbers.
    static void  Read (const PascalMachine & machine, std::vector<PascalLoadedSegment> & outSegments);

    //  The segment whose last word is at `last`, as SEG has it.
    static bool  TryRead (const PascalMachine & machine, PCodeAddress last, PascalLoadedSegment & outSegment);

    //  The address SEG has while a segment runs. False for one that is not in
    //  memory.
    static bool  TryGetAddress (const PascalMachine & machine, int number, PCodeAddress & outLast);

    //  The first instruction of the assembly procedure a call is to. False for
    //  one of p-code, and for a segment that is not in memory.
    static bool  TryGetAssembly (const PascalMachine & machine, const PascalCall & call, PCodeAddress & outEnter);

private:
    //  An assembly procedure that was moved: which of outSegment.assembly it is, and
    //  its attribute table with the distance in it.
    struct Moved
    {
        int     table = 0;
        Word    back  = 0;
        size_t  index = 0;
    };

    static void          FindEnds (const PascalMachine & machine, std::vector<Moved> & ioMoved, PascalLoadedSegment & ioSegment);
    static PCodeAddress  FindEnd  (const PascalMachine & machine, PCodeAddress first, Word back, int removed);

    //  The longest assembly procedure looked at for its end.
    static constexpr int  kMostAssemblyBytes = 0x4000;

    //  The first address and the one after the last.
    using AddressRange = std::pair<int, int>;

    //  The longest segment the compiler makes.
    static constexpr size_t  kMostBytes = 0xA000;
};
