#pragma once

#include "Pch.h"

class  IPascalMemory;
struct PascalInterpreterInfo;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalInterpreterSearch
//
//  Finds a p-code interpreter that isn't in the table, such as a publisher's
//  copy at another address. It looks for the code that fetches an
//  instruction, and then for a table of addresses in which the sixteen short
//  loads of a local have one address and the sixteen of a global another.
//  The registers and the segment table are the operands of the routines the
//  table has. The search reads all of memory, so a caller makes it once after
//  a reset and on request.
//
////////////////////////////////////////////////////////////////////////////////

class PascalInterpreterSearch
{
public:
    static bool  TryFind (const IPascalMemory & memory, PascalInterpreterInfo & outInfo);

    //  Whether memory has a table of p-code routines. It reads a few words of
    //  each page, so it is quick enough for every stop.
    static bool  HasTable (const IPascalMemory & memory);

private:
    using Memory = std::vector<Byte>;

    static constexpr size_t  kPageBytes       = 0x100;
    static constexpr size_t  kMemoryBytes     = 0x10000;
    static constexpr size_t  kRoutineBytes    = 64;
    static constexpr size_t  kSecondFetchSpan = 0x30;
    static constexpr size_t  kErrorSpan       = 0x120;

    static Word  ReadWord         (const Memory & memory, size_t at);
    static bool  IsFetch          (const Memory & memory, size_t at);
    static bool  TryFindTable     (const IPascalMemory & memory, Word & outTable);
    static bool  TryFindRegisters (const Memory & memory, Word table, Byte ipc, PascalInterpreterInfo & ioInfo);
    static bool  TryFindSegments  (const Memory & memory, Word table, PascalInterpreterInfo & ioInfo);
    static Word  GetRoutine       (const Memory & memory, Word table, Byte opcode);
    static Word  FindError        (const Memory & memory, Word fetch);
};
