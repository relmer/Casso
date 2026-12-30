#pragma once

#include "Pch.h"

#include "Debugger/Pascal/PascalCodeImage.h"

class PascalMachine;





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
    Word               first = 0;
    Word               last  = 0;     // the address SEG has while the segment runs
    PascalCodeSegment  code;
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
    static bool  TryRead (const PascalMachine & machine, Word last, PascalLoadedSegment & outSegment);

private:
    //  The first address and the one after the last.
    using AddressRange = std::pair<int, int>;

    //  The longest segment the compiler makes.
    static constexpr size_t  kMostBytes = 0xA000;
};
