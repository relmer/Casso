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
    std::vector<Moved>         moved;



    outSegment.assembly.clear();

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
        Word  number   = 0;
        int   table    = 0;
        bool  isMoved  = false;

        if (!memory.TryPeekCodeWord ((Word) pointer, distance))
        {
            return false;
        }

        table = pointer - distance;

        if (distance == 0)
        {
            continue;
        }

        if (table < 2 || !memory.TryPeekCodeWord ((Word) (table - 2), back) || !memory.TryPeekCodeWord ((Word) table, number))
        {
            return false;
        }

        isMoved = (number & 0xFF) == 0 && back > table - 2;

        if (!isMoved && back > table - 2)
        {
            return false;
        }

        if ((number & 0xFF) == 0)
        {
            Word  enter = (Word) (table - 2 - back);

            outSegment.assembly.push_back ({ i, enter, (Word) (table - 2) });
        }

        if (isMoved)
        {
            moved.push_back ({ table, back, outSegment.assembly.size() - 1 });
        }

        back  = isMoved ? (Word) 0 : back;
        first = (std::min) (first, table - 2 - back);
        ranges.push_back ({ table - 2 - back, table + 2 });
    }

    FindEnds (machine, moved, outSegment);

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
//  PascalSegmentTable::FindEnds
//
//  In 1.3 the code that was moved is taken out of the segment, so a table is nearer
//  the end by the size of the code after it.
//
////////////////////////////////////////////////////////////////////////////////

void PascalSegmentTable::FindEnds (const PascalMachine & machine, std::vector<Moved> & ioMoved, PascalLoadedSegment & ioSegment)
{
    int  removed = 0;



    std::ranges::sort (ioMoved, std::greater(), &Moved::table);

    for (const Moved & moved : ioMoved)
    {
        PascalLoadedSegment::Assembly  & procedure = ioSegment.assembly[moved.index];



        procedure.end  = FindEnd (machine, procedure.first, moved.back, removed);
        removed       += procedure.end - procedure.first;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSegmentTable::FindEnd
//
//  An assembly procedure's attribute table is moved with its code. It has the
//  distance that the table in the segment had then, and 0 for the procedure's
//  number.
//
////////////////////////////////////////////////////////////////////////////////

Word PascalSegmentTable::FindEnd (const PascalMachine & machine, Word first, Word back, int removed)
{
    const IPascalMemory  & memory = machine.GetMemory();
    Word                   end    = first;



    for (int distance = 1; distance < kMostAssemblyBytes && first + distance < 0xFFFC && end == first; distance++)
    {
        Word  found  = 0;
        Word  number = 0;



        if (memory.TryPeekDataWord ((Word) (first + distance), found) && (found == back || found == (Word) (back - removed)) &&
            memory.TryPeekDataWord ((Word) (first + distance + 2), number) && (number & 0xFF) == 0)
        {
            end = (Word) (first + distance);
        }
    }

    return end;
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
