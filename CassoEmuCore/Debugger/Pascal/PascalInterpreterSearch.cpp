#include "Pch.h"

#include "Debugger/Pascal/PascalInterpreterSearch.h"
#include "Debugger/Pascal/IPascalMemory.h"
#include "Debugger/Pascal/PascalInterpreterTable.h"





//  The 6502 opcodes in the patterns below.
static constexpr Byte s_kJsr        = 0x20;
static constexpr Byte s_kBpl        = 0x10;
static constexpr Byte s_kAsl        = 0x0A;
static constexpr Byte s_kLdyImm     = 0xA0;
static constexpr Byte s_kLdaImm     = 0xA9;
static constexpr Byte s_kLdaIndY    = 0xB1;
static constexpr Byte s_kLdaAbsX    = 0xBD;
static constexpr Byte s_kLdaAbsY    = 0xB9;
static constexpr Byte s_kStaAbs     = 0x8D;
static constexpr Byte s_kReadAuxLow = 0x03;     // $C003, code reads from auxiliary memory





////////////////////////////////////////////////////////////////////////////////
//
//  PascalInterpreterSearch::ReadWord
//
////////////////////////////////////////////////////////////////////////////////

Word PascalInterpreterSearch::ReadWord (const Memory & memory, size_t at)
{
    return (Word) (memory[at % kMemoryBytes] | (memory[(at + 1) % kMemoryBytes] << 8));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalInterpreterSearch::GetRoutine
//
////////////////////////////////////////////////////////////////////////////////

Word PascalInterpreterSearch::GetRoutine (const Memory & memory, Word table, Byte opcode)
{
    return ReadWord (memory, table + (size_t) (opcode - PCodeDialect::kFirstOpcode) * 2);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalInterpreterSearch::IsFetch
//
//  LDA (IPC),Y, a branch back for an opcode under $80, which is a constant,
//  and ASL for the index into the table.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalInterpreterSearch::IsFetch (const Memory & memory, size_t at)
{
    return memory[at] == s_kLdaIndY && memory[at + 2] == s_kBpl && memory[at + 3] >= 0x80 && memory[at + 4] == s_kAsl;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalInterpreterSearch::TryFindTable
//
//  The table fills a page, since its index is an opcode doubled.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalInterpreterSearch::TryFindTable (const IPascalMemory & memory, Word & outTable)
{
    auto  getRoutine = [&memory] (size_t table, int opcode)
    {
        Word  routine = 0;



        memory.TryPeekDataWord ((Word) (table + (size_t) (opcode - PCodeDialect::kFirstOpcode) * 2), routine);
        return routine;
    };



    for (size_t page = 0; page < kMemoryBytes; page += kPageBytes)
    {
        Word  local  = getRoutine (page, (int) PCodeOp::Sldl);
        Word  global = getRoutine (page, (int) PCodeOp::Sldo);
        bool  isIt   = local != global && local >= kPageBytes && global >= kPageBytes;



        for (int i = 1; i < PCodeDialect::kShortLoads && isIt; i++)
        {
            isIt = getRoutine (page, (int) PCodeOp::Sldl + i) == local && getRoutine (page, (int) PCodeOp::Sldo + i) == global;
        }

        if (isIt)
        {
            outTable = (Word) page;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalInterpreterSearch::HasTable
//
////////////////////////////////////////////////////////////////////////////////

bool PascalInterpreterSearch::HasTable (const IPascalMemory & memory)
{
    Word  table = 0;



    return TryFindTable (memory, table);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalInterpreterSearch::TryFindRegisters
//
//  Each short load reads through its frame's register. Every interpreter in
//  the table has the seven registers in a row, BASE first, so the search
//  finds an interpreter only when its MP and IPC are in those places.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalInterpreterSearch::TryFindRegisters (const Memory & memory, Word table, Byte ipc, PascalInterpreterInfo & ioInfo)
{
    auto   findPointer = [&memory] (Word routine) -> int
    {
        for (size_t i = 0; i < 8; i++)
        {
            if (memory[(routine + i) % kMemoryBytes] == s_kLdaIndY)
            {
                return memory[(routine + i + 1) % kMemoryBytes];
            }
        }

        return -1;
    };
    int    mp          = findPointer (GetRoutine (memory, table, (Byte) PCodeOp::Sldl));
    int    base        = findPointer (GetRoutine (memory, table, (Byte) PCodeOp::Sldo));
    bool   isInRow     = base >= 0 && mp == base + 2 && ipc == base + 8;



    if (isInRow)
    {
        ioInfo.base = (Byte) base;
        ioInfo.mp   = (Byte) mp;
        ioInfo.jtab = (Byte) (base + 4);
        ioInfo.seg  = (Byte) (base + 6);
        ioInfo.ipc  = ipc;
        ioInfo.np   = (Byte) (base + 10);
        ioInfo.kp   = (Byte) (base + 12);
    }

    return isInRow;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalInterpreterSearch::TryFindSegments
//
//  LDE indexes the segment table, and CXP calls the segment loader, which
//  begins with the count of calls into the segment.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalInterpreterSearch::TryFindSegments (const Memory & memory, Word table, PascalInterpreterInfo & ioInfo)
{
    Word  external = GetRoutine (memory, table, (Byte) PCodeOp::Lde);
    Word  call     = GetRoutine (memory, table, (Byte) PCodeOp::Cxp);



    for (size_t i = 0; i < kRoutineBytes && ioInfo.segmentTable == 0; i++)
    {
        if (memory[(external + i) % kMemoryBytes] == s_kLdaAbsX)
        {
            ioInfo.segmentTable = ReadWord (memory, external + i + 1);
        }
    }

    for (size_t i = 0; i < kRoutineBytes && ioInfo.loader == 0; i++)
    {
        if (memory[(call + i) % kMemoryBytes] == s_kJsr)
        {
            ioInfo.loader = ReadWord (memory, call + i + 1);
        }
    }

    for (size_t i = 0; i < PascalInterpreterTable::kSignatureBytes && ioInfo.segmentCounts == 0; i++)
    {
        if (memory[(ioInfo.loader + i) % kMemoryBytes] == s_kLdaAbsY)
        {
            ioInfo.segmentCounts = ReadWord (memory, ioInfo.loader + i + 1);
        }
    }

    return ioInfo.segmentTable != 0 && ioInfo.segmentCounts != 0 && ioInfo.segmentCounts < ioInfo.segmentTable;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalInterpreterSearch::FindError
//
//  The routine that every execution error goes to stores the error's number
//  as a word, so it begins STA number, LDA #0, STA number + 1. It is a
//  little before the fetch.
//
////////////////////////////////////////////////////////////////////////////////

Word PascalInterpreterSearch::FindError (const Memory & memory, Word fetch)
{
    size_t  first = (fetch > kErrorSpan) ? fetch - kErrorSpan : 0;



    for (size_t at = first; at + 8 < fetch; at++)
    {
        bool  isIt = memory[at] == s_kStaAbs && memory[at + 3] == s_kLdaImm && memory[at + 4] == 0 && memory[at + 5] == s_kStaAbs &&
                     ReadWord (memory, at + 6) == (Word) (ReadWord (memory, at + 1) + 1);

        if (isIt)
        {
            return (Word) at;
        }
    }

    return 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalInterpreterSearch::TryFind
//
////////////////////////////////////////////////////////////////////////////////

bool PascalInterpreterSearch::TryFind (const IPascalMemory & source, PascalInterpreterInfo & outInfo)
{
    Memory  memory (kMemoryBytes);
    Word    table = 0;



    if (!TryFindTable (source, table))
    {
        return false;
    }

    for (size_t at = 0; at < kMemoryBytes; at++)
    {
        source.TryPeekData ((Word) at, memory[at]);
    }

    for (size_t at = 8; at + 8 < kMemoryBytes; at++)
    {
        PascalInterpreterInfo  info;
        bool                   isFetch = IsFetch (memory, at) && memory[at - 2] == s_kLdyImm && memory[at - 1] == 0;

        if (!isFetch || !TryFindRegisters (memory, table, memory[at + 1], info) || !TryFindSegments (memory, table, info))
        {
            continue;
        }

        info.opcodeTable = table;
        info.fetch       = (Word) at;
        info.is128K      = memory[at - 5] == s_kStaAbs && memory[at - 4] == s_kReadAuxLow && memory[at - 3] == 0xC0;
        info.error       = FindError (memory, info.fetch);

        for (size_t before = at - kSecondFetchSpan; before < at && at > kSecondFetchSpan; before++)
        {
            if (IsFetch (memory, before) && memory[before + 1] == info.ipc)
            {
                info.otherFetches[0] = (Word) before;
            }
        }

        outInfo = info;
        return true;
    }

    return false;
}
