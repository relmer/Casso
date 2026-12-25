#pragma once

#include "Pch.h"

#include "Disassembler.h"
#include "FileTypes/CodeTracer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CodeWalkHints
//
//  Facts about a program that aren't in its bytes. An address outside the
//  program is ignored. A data range has its first and last address, both
//  included, and takes precedence over every other hint.
//
////////////////////////////////////////////////////////////////////////////////

struct CodeWalkHints
{
    std::vector<Word>                   entryPoints;            // followed before the program's first byte
    std::vector<Word>                   executed;               // instructions that ran, from a trace
    std::vector<std::pair<Word, Word>>  dataRanges;

    //  Decode the bytes on no path on trial, and add those that decode as
    //  code to the end of every path.
    bool                                triesGaps  = false;

    //  A BRK on a path is an instruction that ends it, and not data.
    bool                                brkIsCode  = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  UnfollowedJump
//
//  A jump with no code found at its destination: one through a pointer, an
//  RTS straight after a PHA, which goes to an address the program pushed, or
//  a jump, call or branch into the program at an address where no
//  instruction starts.
//
////////////////////////////////////////////////////////////////////////////////

struct UnfollowedJump
{
    enum class Reason  { Pointer, PushedAddress, NoInstruction };

    Word    address = 0;
    Reason  reason  = Reason::Pointer;
    Word    operand = 0;                    // the pointer or the destination; 0 for an RTS
};





////////////////////////////////////////////////////////////////////////////////
//
//  CodeWalk6502
//
//  The code in a 6502 or 65C02 program, found by following it from its start
//  and from the caller's entry points.
//
//  When a branch goes into the middle of an instruction, the bytes it goes
//  past aren't 6502 code, so the code is found again with those bytes left
//  out.
//
////////////////////////////////////////////////////////////////////////////////

class CodeWalk6502
{
public:
    CodeWalk6502 (std::span<const Byte>       bytes,
                  Word                        origin,
                  const Microcode           * instructionSet,
                  const DisassemblyContext  & options,
                  const CodeWalkHints       & hints);

    void  FindCode ();

    //  Each instruction's address.
    const std::map<uint32_t, CodeWidths>  & GetInstructions () const { return m_code; }

    //  The address of each MLI call number.
    const std::set<uint32_t>              & GetMliCalls     () const { return m_mliCalls; }

    //  Bytes a branch goes past, by start, to the branch target.
    const std::map<uint32_t, uint32_t>    & GetSkipped      () const { return m_skipped; }

    //  The addresses in the program that its code and MLI parameter lists
    //  refer to.
    std::set<uint32_t>                      GetReferences   () const;

    //  Whether a line of a listing can start at an address in the program:
    //  anywhere but inside an instruction or an MLI call.
    bool                                    CanStartLine    (uint32_t address) const;

    std::vector<UnfollowedJump>             GetUnfollowedJumps () const;

    bool                                    IsInProgram     (uint32_t address) const { return address >= m_origin && address < m_origin + m_bytes.size(); }

    static bool  IsBranch (const DisassembledInstruction & line);

    //  Whether execution never goes on to the next instruction, as after RTS.
    static bool  EndsPath (const DisassembledInstruction & line);

    static constexpr Byte  kMliBytes = 3;

private:
    //  The program's bytes, as 6502 or 65C02 code, for the CodeTracer.
    class TraceTarget : public ICodeTraceTarget
    {
    public:
        explicit TraceTarget (const CodeWalk6502 & walk) : m_walk (walk) {}

        bool  TryRead (uint32_t address, Byte & outValue) const override;
        bool  TryStep (uint32_t address, CodeWidths & ioWidths, CodeStep & outStep) const override;

    private:
        bool  IsOutsideCall (Word target) const;

        const CodeWalk6502  & m_walk;
    };

    bool  TryDecode  (uint32_t address, DisassembledInstruction & outLine) const;
    void  FollowPath (CodeTracer & ioTracer, uint32_t start) const;
    bool  AddSkips   ();

    static constexpr Byte  kBrk         = 0x00;
    static constexpr Byte  kJsr         = 0x20;
    static constexpr Byte  kBitZeroPage = 0x24;
    static constexpr Byte  kBit         = 0x2C;
    static constexpr Byte  kPha         = 0x48;
    static constexpr Byte  kJmp         = 0x4C;
    static constexpr Byte  kRts         = 0x60;
    static constexpr Byte  kJmpIndirect = 0x6C;
    static constexpr Byte  kJmpIndexed  = 0x7C;
    static constexpr Word  kPage3       = 0x0300;
    static constexpr Word  kPage4       = 0x0400;
    static constexpr Word  kGlobals     = 0xBE00;
    static constexpr Word  kMaxSkip     = 4;

    std::span<const Byte>             m_bytes;
    Word                              m_origin         = 0;
    const Microcode                 * m_instructionSet = nullptr;
    const DisassemblyContext        & m_options;
    const CodeWalkHints             & m_hints;
    std::map<uint32_t, CodeWidths>    m_code;
    std::set<uint32_t>                m_mliCalls;
    std::map<uint32_t, uint32_t>      m_skipped;
};
