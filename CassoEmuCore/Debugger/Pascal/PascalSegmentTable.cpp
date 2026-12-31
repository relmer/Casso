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

bool PascalSegmentTable::TryRead (const PascalMachine & machine, PCodeAddress last, PascalLoadedSegment & outSegment)
{
    const IPascalMemory      & memory = machine.GetMemory();
    Word                       word   = 0;
    int                        first  = (int) last;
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

    if (count == 0 || count * 2 > (int) (Word) last)
    {
        return false;
    }

    for (int i = 1; i <= count; i++)
    {
        int   pointer  = (int) last - i * 2;
        Word  distance = 0;
        Word  back     = 0;
        Word  number   = 0;
        int   table    = 0;
        bool  isMoved  = false;

        if (!memory.TryPeekCodeWord ((PCodeAddress) pointer, distance))
        {
            return false;
        }

        table = pointer - distance;

        if (distance == 0)
        {
            continue;
        }

        if (table < 2 || !memory.TryPeekCodeWord ((PCodeAddress) (table - 2), back) || !memory.TryPeekCodeWord ((PCodeAddress) table, number))
        {
            return false;
        }

        isMoved = (number & 0xFF) == 0 && back > (int) (Word) table - 2;

        if (!isMoved && back > (int) (Word) table - 2)
        {
            return false;
        }

        if ((number & 0xFF) == 0)
        {
            PCodeAddress  enter = PascalAddress::Make (PascalAddress::GetExtension ((PCodeAddress) table), (Word) (table - 2 - back));

            outSegment.assembly.push_back ({ i, enter, (PCodeAddress) (table - 2) });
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

    if (first == (int) last || (size_t) ((int) last - first) > kMostBytes)
    {
        return false;
    }

    bytes.resize ((size_t) ((int) last - first) + 2);
    ranges.push_back ({ (int) last - count * 2, (int) last + 2 });

    for (const auto & [from, to] : ranges)
    {
        if (to > (int) last + 2 || !memory.TryPeekCodeSpan ((PCodeAddress) from, std::span (bytes).subspan ((size_t) (from - first), (size_t) (to - from))))
        {
            return false;
        }
    }

    if (!PascalCodeImage::TryReadSegment (std::move (bytes), outSegment.code))
    {
        return false;
    }

    outSegment.first = (PCodeAddress) first;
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
        removed       += (int) (procedure.end - procedure.first);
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

PCodeAddress PascalSegmentTable::FindEnd (const PascalMachine & machine, PCodeAddress first, Word back, int removed)
{
    const IPascalMemory  & memory = machine.GetMemory();
    PCodeAddress           end    = first;



    for (int distance = 1; distance < kMostAssemblyBytes && (Word) first + distance < 0xFFFC && end == first; distance++)
    {
        Word  found  = 0;
        Word  number = 0;



        if (memory.TryPeekDataWord ((Word) (first + distance), found) && (found == back || found == (Word) (back - removed)) &&
            memory.TryPeekDataWord ((Word) (first + distance + 2), number) && (number & 0xFF) == 0)
        {
            end = first + (PCodeAddress) distance;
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
        Word                 counts = (Word) (machine.GetInterpreter().segmentCounts + number * 2);
        Word                 count  = 0;
        PCodeAddress         last   = 0;
        PascalLoadedSegment  segment;



        if (!machine.GetMemory().TryPeekSystemWord (counts, count) || !TryGetAddress (machine, number, last) || (count == 0 && last != registers.seg))
        {
            continue;
        }

        if (TryRead (machine, last, segment) && segment.code.number == number)
        {
            outSegments.push_back (std::move (segment));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSegmentTable::TryGetAddress
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSegmentTable::TryGetAddress (const PascalMachine & machine, int number, PCodeAddress & outLast)
{
    const PascalInterpreterInfo  & info      = machine.GetInterpreter();
    const IPascalMemory          & memory    = machine.GetMemory();
    Word                           last      = 0;
    Byte                           extension = 0;
    bool                           isRead    = memory.TryPeekSystemWord ((Word) (info.segmentTable + number * 2), last);



    if (isRead && info.IsApple3())
    {
        isRead = memory.TryPeekSystem ((Word) (info.GetExtensions() + number), extension);
    }

    outLast = PascalAddress::Make (extension, last);

    return isRead && last != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSegmentTable::TryGetAssembly
//
//  The attribute table of an assembly procedure has 0 for its number.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSegmentTable::TryGetAssembly (const PascalMachine & machine, const PascalCall & call, PCodeAddress & outEnter)
{
    const IPascalMemory  & memory   = machine.GetMemory();
    Word                   last     = 0;
    Word                   distance = 0;
    Word                   back     = 0;
    Word                   number   = 0;
    PCodeAddress           pointer  = call.seg - (PCodeAddress) call.procedure * 2;
    PCodeAddress           table    = 0;
    bool                   isThere  = memory.TryPeekCodeWord (call.seg, last) && (last & 0xFF) == call.segment && (last >> 8) >= call.procedure &&
                                      memory.TryPeekCodeWord (pointer, distance);



    table    = pointer - distance;
    isThere  = isThere && memory.TryPeekCodeWord (table, number) && memory.TryPeekCodeWord (table - 2, back) && (number & 0xFF) == 0;
    outEnter = PascalAddress::Make (PascalAddress::GetExtension (table), (Word) (table - 2 - back));
    return isThere;
}
