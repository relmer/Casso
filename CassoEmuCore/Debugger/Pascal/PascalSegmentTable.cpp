#include "Pch.h"

#include "Debugger/Pascal/PascalSegmentTable.h"
#include "Debugger/Pascal/IPascalMemory.h"
#include "Debugger/Pascal/PascalMachine.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSegmentTable::TryRead
//
//  The bytes are from the lowest first instruction of the segment's
//  procedures to its end. Each procedure is read alone, since the operating
//  system's segment is in two parts, one on each side of the I/O page.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSegmentTable::TryRead (const PascalMachine & machine, Word last, PascalLoadedSegment & outSegment)
{
    const IPascalMemory      & memory = machine.GetMemory();
    Word                       word   = 0;
    int                        first  = last;
    int                        count  = 0;
    std::vector<Byte>          bytes;
    std::vector<AddressRange>  ranges;



    if (last < 2 || !memory.TryPeekCodeWord (last, word))
    {
        return false;
    }

    count = word >> 8;

    if (count == 0 || count * 2 > last)
    {
        return false;
    }

    for (int i = 1; i <= count; i++)
    {
        int   pointer  = last - i * 2;
        Word  distance = 0;
        Word  back     = 0;
        int   table    = 0;

        if (!memory.TryPeekCodeWord ((Word) pointer, distance))
        {
            return false;
        }

        table = pointer - distance;

        if (distance == 0)
        {
            continue;
        }

        if (table < 2 || !memory.TryPeekCodeWord ((Word) (table - 2), back) || back > table - 2)
        {
            return false;
        }

        first = (std::min) (first, table - 2 - back);
        ranges.push_back ({ table - 2 - back, table + 2 });
    }

    if (first == last || (size_t) (last - first) > kMostBytes)
    {
        return false;
    }

    bytes.resize ((size_t) (last - first) + 2);
    ranges.push_back ({ last - count * 2, last + 2 });

    for (const auto & [from, to] : ranges)
    {
        if (to > last + 2 || !memory.TryPeekCodeSpan ((Word) from, std::span (bytes).subspan ((size_t) (from - first), (size_t) (to - from))))
        {
            return false;
        }
    }

    if (!PascalCodeImage::TryReadSegment (std::move (bytes), outSegment.code))
    {
        return false;
    }

    outSegment.first = (Word) first;
    outSegment.last  = last;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSegmentTable::Read
//
////////////////////////////////////////////////////////////////////////////////

void PascalSegmentTable::Read (const PascalMachine & machine, std::vector<PascalLoadedSegment> & outSegments)
{
    PascalRegisters  registers;



    outSegments.clear();

    if (!machine.TryGetRegisters (registers))
    {
        return;
    }

    for (int number = 0; number < machine.GetInterpreter().GetSegmentCount(); number++)
    {
        const PascalInterpreterInfo  & info  = machine.GetInterpreter();
        Word                           count = 0;
        Word                           last  = 0;
        PascalLoadedSegment            segment;

        bool  isRead = machine.GetMemory().TryPeekDataWord ((Word) (info.segmentCounts + number * 2), count) &&
                       machine.GetMemory().TryPeekDataWord ((Word) (info.segmentTable  + number * 2), last);

        if (!isRead || last == 0 || (count == 0 && last != registers.seg))
        {
            continue;
        }

        if (TryRead (machine, last, segment) && segment.code.number == number)
        {
            outSegments.push_back (std::move (segment));
        }
    }
}
