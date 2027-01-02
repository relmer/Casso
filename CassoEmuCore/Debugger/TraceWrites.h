#pragma once

#include "Pch.h"

#include "Debugger/ProcessorAddress.h"

struct TraceRecord;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceWrites
//
//  Whether an instruction in the trace wrote an address. An entry stores
//  only the instruction's last data access. The one other place an
//  instruction writes is the stack, and those addresses follow from the
//  opcode and the stack pointer, so a second access isn't stored: JSR
//  pushes two bytes, BRK three, and an interrupt three before its handler's
//  first instruction, which is the entry that matches for them.
//
//  A Z80 instruction's entry has no access at all. Where it wrote follows from
//  its bytes and its registers, so running it again finds every address.
//
////////////////////////////////////////////////////////////////////////////////

class TraceWrites
{
public:
    static bool  IsWriteTo (const TraceRecord & record, const ProcessorAddress & address);

private:
    static constexpr Byte  kBrk            = 0x00;
    static constexpr Byte  kJsr            = 0x20;
    static constexpr Byte  kJsrPushes      = 2;
    static constexpr Byte  kInterruptBytes = 3;

    static bool  Is6502WriteTo (const TraceRecord & record, Word address);
    static bool  IsZ80WriteTo  (const TraceRecord & record, Word address);

    //  Whether count pushes from the stack pointer sp write address.
    static bool  IsPushedTo (Word address, Byte sp, Byte count);
};
