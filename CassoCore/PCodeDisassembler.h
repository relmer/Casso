#pragma once

#include "Pch.h"

#include "Debugger/Pascal/PCodeDialect.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeLine
//
//  One p-code instruction: its offset in the segment, its bytes, and its
//  mnemonic and operand. `isDefined` is false for an opcode that isn't in
//  the table and for an instruction cut off by the end of the code.
//
//  first and second are the operand's numbers in the order they are written:
//  a level or segment and an offset, a segment and a procedure, a compare's
//  type and size, or a case's least and greatest value. target is the offset
//  in the segment that a jump, or a case's word, goes to.
//
////////////////////////////////////////////////////////////////////////////////

struct PCodeLine
{
    size_t             offset    = 0;
    std::vector<Byte>  bytes;
    std::string        mnemonic;
    std::string        operand;
    bool               isDefined = false;
    bool               isCase    = false;     // a word of XJP's table, which isn't an instruction

    Byte                   opcode = 0;
    int                    first  = 0;
    int                    second = 0;
    std::optional<size_t>  target;
    std::vector<Word>      words;             // LDC's constant
    std::string            chars;             // LSA's and LPA's, as they are in the code
};





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDisassembler
//
//  The p-code Apple Pascal compiles, version II.1 of the UCSD P-machine,
//  with words stored low byte first. A PCodeDialect has the opcodes and
//  their operands.
//
//  A "big" operand is one byte below 128, or two bytes, the first with its
//  high bit set and the high seven bits of the value. A jump's operand is a
//  distance forward, or a negative offset from the procedure's attribute
//  table to a word of the jump table. A word of the jump table, like a case
//  of XJP, is the distance back from the word to its target. LDC and XJP
//  align their words on an even offset in the segment.
//
////////////////////////////////////////////////////////////////////////////////

class PCodeDisassembler
{
public:
    //  The instructions from `start` up to `end`, both offsets in the
    //  segment. `attributes` is the offset of the procedure's attribute
    //  table, the word with the procedure number.
    static void  Disassemble (const PCodeDialect      & dialect,
                              std::span<const Byte>     segment,
                              size_t                    start,
                              size_t                    end,
                              size_t                    attributes,
                              std::vector<PCodeLine>  & outLines);

    //  `0012  C7 FF 00     LDCI  255`
    static std::string  FormatLine (const PCodeLine & line);

    static bool  IsReturn (const PCodeLine & line);

    static constexpr const char *  kUndefinedMnemonic = PCodeDialect::kpszUndefined;
    static constexpr const char *  kWordDirective     = "DW";

private:
    static constexpr Byte    kCompareByte = 10;
    static constexpr Byte    kCompareWord = 12;
    static constexpr size_t  kListBytes   = 4;

    //  The reader of one instruction's operands.
    struct Cursor
    {
        std::span<const Byte>  segment;
        size_t                 at       = 0;
        size_t                 end      = 0;
        bool                   overrun  = false;

        int   ReadByte ();
        int   ReadBig  ();
        int   ReadWord ();
        void  Align    ();
    };

    static std::string  FormatOffset   (size_t offset);
    static std::string  FormatJump     (std::span<const Byte> segment, int distance, size_t next, size_t attributes, PCodeLine & ioLine);
    static std::string  FormatCompare  (Cursor & cursor, PCodeLine & ioLine);
    static std::string  FormatChars    (Cursor & cursor, PCodeLine & ioLine);
    static std::string  FormatConstant (Cursor & cursor, PCodeLine & ioLine);
    static std::string  FormatOperand  (const PCodeDialect & dialect, PCodeOperand operand, Cursor & cursor, size_t attributes, PCodeLine & ioLine, int & outCases);
    static void         AddCases       (Cursor & cursor, int cases, std::vector<PCodeLine> & outLines);
};
