#pragma once

#include "Pch.h"

#include "Dialect.h"
#include "FileTypes/CodeWalk6502.h"
#include "OpcodeTable.h"


class  ExecutionTrace;
struct DisassemblySyntax;





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassemblyRequest
//
//  One program to disassemble. `labels` has the caller's name for an address,
//  in the program or outside it. `trace` is optional. `dialect` is the assembler
//  the source is for.
//
////////////////////////////////////////////////////////////////////////////////

struct SourceDisassemblyRequest
{
    std::span<const Byte>               bytes;
    Word                                origin         = 0;
    const Microcode                   * instructionSet = nullptr;
    bool                                isCmos         = false;
    DialectId                           dialect        = DialectId::As65;
    std::vector<Word>                   entryPoints;
    std::vector<std::pair<Word, Word>>  dataRanges;
    std::map<Word, std::string>         labels;
    const ExecutionTrace              * trace          = nullptr;
    std::string                         title;                       // the comment on the first line
};





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembly
//
//  A program as source. `matches` is whether the source assembled to the
//  program's bytes; when it is false, `problem` has the reason and the source
//  must not be used.
//
////////////////////////////////////////////////////////////////////////////////

struct SourceDisassembly
{
    std::string               source;
    std::vector<std::string>  unfollowed;                            // one line of text per jump
    size_t                    codeBytes       = 0;
    size_t                    tracedInProgram = 0;                   // addresses the trace added or confirmed
    size_t                    tracedDifferent = 0;                   // addresses that ran with other bytes
    bool                      matches         = false;
    std::string               problem;
};





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler
//
//  Writes a 6502 or 65C02 program as source that assembles to the same bytes.
//  Every byte on no path is data.
//
//  An instruction the assembler can't produce is data too, with the
//  instruction in a comment: an undocumented opcode, whose mnemonic isn't in
//  the assembler's table, or an absolute operand in zero page, which the
//  assembler writes in the shorter form. ca65 has mnemonics for most
//  undocumented opcodes, and a prefix for the absolute form.
//
//  The source is assembled before it is returned, and its bytes are compared
//  with the program's.
//
////////////////////////////////////////////////////////////////////////////////

class SourceDisassembler
{
public:
    static SourceDisassembly  Disassemble (const SourceDisassemblyRequest & request);

    //  `L1234` for each address the code refers to, with a `_` added when that
    //  is the caller's label for another address.
    static std::string        MakeLabel   (Word address, const std::map<Word, std::string> & callerLabels);

private:
    explicit SourceDisassembler (const SourceDisassemblyRequest & request);

    void         ReadTrace          ();
    void         AddLabels          ();
    void         FindUnfollowed     ();
    void         WriteHeader        ();
    void         WriteEquates       ();
    void         WriteBody          ();
    void         WriteInstruction   (uint32_t & ioAddress);
    void         WriteMliCall       (uint32_t & ioAddress);
    void         WriteData          (uint32_t & ioAddress);
    void         WriteLabel         (const std::string & label);
    void         WriteLine          (const std::string & text, const std::string & comment = std::string());
    void         Verify             ();

    bool         DoesAssemble       (const DisassembledInstruction & line) const;
    bool         HasShortForm       (const DisassembledInstruction & line) const;
    bool         HasUndocumented    () const;
    std::string  GetMnemonic        (const DisassembledInstruction & line) const;
    std::string  FormatOperand      (const DisassembledInstruction & line) const;
    std::string  DescribeUnfollowed (const UnfollowedJump & jump) const;
    std::string  DescribeAddress    (Word address) const;
    uint32_t     GetDataLimit       (uint32_t address) const;
    uint32_t     GetEnd             () const { return m_request.origin + (uint32_t) m_request.bytes.size(); }

    static OpcodeTable  MakeOpcodes     (const SourceDisassemblyRequest & request);
    static std::string  FormatStatement (const std::string & operation, const std::string & operand);
    static std::string  FormatBytes     (std::span<const Byte> bytes);
    static std::string  FormatText      (std::span<const Byte> bytes);

    static constexpr size_t    kBytesPerLine   = 8;
    static constexpr size_t    kOperandColumn  = 6;
    static constexpr size_t    kCommentColumn  = 48;
    static constexpr size_t    kMinText        = 4;
    static constexpr uint32_t  kPageSize       = 0x100;
    static constexpr uint32_t  kMemorySize     = 0x10000;
    static constexpr Word      kMliEntry       = 0xBF00;
    static constexpr Byte      kFirstPrintable = 0x20;
    static constexpr Byte      kLastPrintable  = 0x7E;
    static constexpr Byte      kHighBit        = 0x80;

    static constexpr const char  * kAccumulator = "A";

    const SourceDisassemblyRequest    & m_request;
    const DisassemblySyntax           & m_syntax;
    OpcodeTable                         m_opcodes;
    DisassemblyContext                  m_options;
    CodeWalkHints                       m_hints;
    CodeWalk6502                        m_walk;
    std::map<uint32_t, std::string>     m_labels;                    // where a line starts
    std::map<uint32_t, std::string>     m_equates;                   // everywhere else
    std::map<uint32_t, UnfollowedJump>  m_unfollowed;
    std::string                         m_nextLabel;                 // for the start of the next line
    SourceDisassembly                   m_result;
};
