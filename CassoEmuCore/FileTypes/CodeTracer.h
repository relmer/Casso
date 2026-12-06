#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CodeWidths
//
//  A 65816's accumulator and index register widths, which set the length of
//  an immediate operand. A 6502 or 65C02 target ignores them.
//
////////////////////////////////////////////////////////////////////////////////

struct CodeWidths
{
    bool  wideM = true;
    bool  wideX = true;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CodeStep
//
//  One instruction, as far as following code goes: its length, the data
//  bytes after it that execution skips (a ProDOS MLI or GS/OS call's
//  number and parameter list), whether execution stops at it (a return, a
//  jump or a call that doesn't return), and the addresses it can go to.
//
//  `looksLikeData` is set for an instruction that real code rarely has here,
//  such as an address the code can't refer to. It ends a trial, and has no
//  effect on code followed from a known start.
//
////////////////////////////////////////////////////////////////////////////////

struct CodeStep
{
    uint32_t               length        = 0;
    uint32_t               inlineData    = 0;
    bool                   stops         = false;
    bool                   looksLikeData = false;
    std::vector<uint32_t>  targets;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ICodeTraceTarget
//
//  The bytes and the processor a CodeTracer follows code through. TryRead
//  returns false for an address with no byte, or one that must not be read,
//  such as I/O. TryStep decodes the instruction at an address, returning
//  false for an opcode the processor doesn't have, an instruction across a
//  label, or one that is never code, such as BRK.
//
////////////////////////////////////////////////////////////////////////////////

class ICodeTraceTarget
{
public:
    virtual ~ICodeTraceTarget() = default;

    virtual bool  TryRead   (uint32_t address, Byte & outValue) const = 0;
    virtual bool  TryStep   (uint32_t address, CodeWidths & ioWidths, CodeStep & outStep) const = 0;
    virtual bool  IsNotCode (uint32_t address) const { (void) address; return false; }
};





////////////////////////////////////////////////////////////////////////////////
//
//  CodeTracer
//
//  Finds the code in a range of addresses by following it: from each known
//  start along every branch and call, to a return, a jump or code already
//  found. Every instruction on one of those paths is code.
//
//  Code that only a pointer leads to, such as a callback or a jump table, is
//  found by trial: FollowGaps decodes each run of bytes on no path yet, from
//  its start, its first byte that isn't zero, and each extra start in it
//  from the caller. A trial's code is added only if every path from it ends
//  in a return, a jump or code already found, and no step looks like data.
//
//  The result is the instructions' addresses with the widths each was
//  decoded with, and the inline data after calls; formatting is the
//  caller's.
//
////////////////////////////////////////////////////////////////////////////////

class CodeTracer
{
public:
    CodeTracer (const ICodeTraceTarget & target, uint32_t begin, uint32_t end);

    //  Bytes known to be data, such as pointers and strings, which code
    //  never runs into.
    void  MarkData   (uint32_t address, uint32_t length);

    void  Follow     (uint32_t start, CodeWidths widths = {});
    bool  TryFollow  (uint32_t start, CodeWidths widths = {});
    void  FollowGaps (const std::set<uint32_t> & starts = {});

    const std::map<uint32_t, CodeWidths>  & GetInstructions () const { return m_code; }
    const std::map<uint32_t, uint32_t>    & GetInlineData   () const { return m_inlineData; }
    bool                                    IsCovered       (uint32_t address) const;

private:
    struct Pending
    {
        uint32_t    address = 0;
        CodeWidths  widths;
    };

    //  One attempt at following code: the code it found, added to the
    //  tracer's only if the attempt succeeds.
    struct Trace
    {
        std::vector<bool>               covered;
        std::map<uint32_t, CodeWidths>  code;
        std::map<uint32_t, uint32_t>    inlineData;
        std::vector<Pending>            pending;
        size_t                          count = 0;
    };

    bool                   Run            (uint32_t start, CodeWidths widths, bool trial);
    bool                   FollowPath     (const Pending & from, bool trial, Trace & ioTrace) const;
    std::vector<uint32_t>  GetTrialStarts (const std::set<uint32_t> & starts) const;
    bool                   IsInRange      (uint32_t address) const { return address >= m_begin && address < m_end; }

    static constexpr size_t  kMaxTrialSteps = 4096;

    const ICodeTraceTarget          & m_target;
    uint32_t                          m_begin = 0;
    uint32_t                          m_end   = 0;
    std::vector<bool>                 m_covered;
    std::map<uint32_t, CodeWidths>    m_code;
    std::map<uint32_t, uint32_t>      m_inlineData;
};
