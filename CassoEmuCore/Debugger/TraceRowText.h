#pragma once

#include "Pch.h"

#include "Debugger/ProcessorAddress.h"
#include "Debugger/Reply.h"
#include "Debugger/TraceColumns.h"

class IDisassemblyMachine;
class Microcode;
class SymbolTable;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceLayout
//
//  The columns of a trace row: Casso's, or GSSquared's trace window's for
//  the GSSquared command mode.
//
////////////////////////////////////////////////////////////////////////////////

enum class TraceLayout
{
    Casso,
    GSSquared,
};





////////////////////////////////////////////////////////////////////////////////
//
//  TraceFindQuery
//
//  What a search of the trace's rows looks for: the find bar's text and
//  options, and the columns searched.
//
////////////////////////////////////////////////////////////////////////////////

struct TraceFindQuery
{
    std::wstring       needle;
    bool               matchCase = false;
    bool               wholeWord = false;
    bool               isRegex   = false;
    TraceLayout        layout    = TraceLayout::Casso;
    std::vector<bool>  columns;               // searched, by column of the layout; empty for every one

    //  Found in place of the needle: the instructions that wrote this address.
    std::optional<ProcessorAddress>  writeAddress;
};





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowText
//
//  The text of a trace row: an entry's instruction and symbols, and its
//  columns as the trace pane writes them, and whether a find matches them.
//  The instruction, its length and the symbols at an address are cached after
//  the first time, since a trace runs the same instructions over and over.
//  An instance is used on one thread; a copy can go to another as long as
//  the tables it was made with are not changed.
//
////////////////////////////////////////////////////////////////////////////////

class TraceRowText
{
public:
    static constexpr size_t  kMaxColumns = TraceColumns::kCount + 1;

    using Cells = std::array<std::wstring, kMaxColumns>;

    //  Casso's columns, by TraceColumn: cycles, PC, bytes, label,
    //  instruction, registers, access, then A, X, Y, SP, the flags, the
    //  processor, and the Z80's register pairs. The bank is after them, on a
    //  machine with banks.
    static constexpr size_t  kCassoPcColumn          = 1;
    static constexpr size_t  kCassoBytesColumn       = 2;
    static constexpr size_t  kCassoInstructionColumn = 4;
    static constexpr size_t  kCassoAccessColumn      = 6;
    static constexpr size_t  kCassoBankColumn        = TraceColumns::kCount;
    static constexpr size_t  kFirstZ80Column         = (size_t) TraceColumn::Cpu;

    //  GSSquared's: cycles, A, X, Y, SP, P, PC, bytes, instruction, access
    //  and label, and one that GSSquared doesn't have, for the processor.
    static constexpr size_t  kGsPcColumn          = 6;
    static constexpr size_t  kGsBytesColumn       = 7;
    static constexpr size_t  kGsInstructionColumn = 8;
    static constexpr size_t  kGsAccessColumn      = 9;
    static constexpr size_t  kGsLabelColumn       = 10;
    static constexpr size_t  kGsCpuColumn         = 11;     // only on a machine with a Z80

    static size_t  GetColumnCount       (TraceLayout layout);
    static size_t  GetPcColumn          (TraceLayout layout);
    static size_t  GetBytesColumn       (TraceLayout layout);
    static size_t  GetInstructionColumn (TraceLayout layout);

    TraceRowText (const Microcode * instructionSet, std::shared_ptr<const SymbolTable> symbols, std::shared_ptr<const SymbolTable> symbolsZ80 = nullptr);

    //  The machine's part of a disassembly: the Apple ///'s SOS calls and
    //  the bank an indirect access went to. Null on an Apple II. Only its
    //  inline call lookup is used, which is a table read.
    void  SetMachine (const IDisassemblyMachine * machine) { m_machine = machine; }

    //  The record's instruction, length and symbols filled in from its
    //  bytes, not from memory now.
    void  Describe (TraceRecord & record);

    //  The columns of a record Describe filled in, in the layout's order.
    //  The interrupt marks follow markColumn's text.
    static void    GetCells      (const TraceRecord & record, TraceLayout layout, Cells & outCells, size_t markColumn);
    static size_t  GetMarkColumn (TraceLayout layout, const std::vector<bool> & visible = {});

    //  Whether a record's searched columns, after Describe, have a match.
    //  Set the query first; a regular expression that does not compile
    //  matches nothing.
    void  SetQuery (const TraceFindQuery & query);
    bool  Matches  (const TraceRecord & raw);

private:
    struct Described
    {
        std::string  instruction;
        std::string  plainInstruction;
        std::string  symbol;
        std::string  operandSymbol;
        Byte         length = 0;
    };

    void                 DescribeZ80 (TraceRecord & record);
    const std::string  & GetName     (Word address, const DebugAddress & resolved);
    std::string          GetZ80Name  (Word address) const;
    void                 Disassemble (const TraceRecord & record, bool isAccessListed, Described & outDescribed) const;

    static uint64_t      GetSpaceBits   (const DebugAddress & address) { return ((uint64_t) address.GetSpace() << 4) | address.GetBank(); }
    static DebugAddress  ResolveOperand (const TraceRecord & record, Word operand);

    static void  GetCassoCells     (const TraceRecord & record, Cells & outCells);
    static void  GetGSSquaredCells (const TraceRecord & record, Cells & outCells);

    const Microcode                            * m_instructionSet = nullptr;
    const IDisassemblyMachine                  * m_machine        = nullptr;
    std::shared_ptr<const SymbolTable>           m_symbols;
    std::shared_ptr<const SymbolTable>           m_symbolsZ80;     // null for no symbols
    std::unordered_map<uint64_t, Described>      m_described;      // by the PC, the three bytes, and the banks of the PC and the access
    std::unordered_map<uint64_t, Described>      m_describedZ80;   // by the PC and the four bytes
    std::unordered_map<uint64_t, std::string>    m_names;          // by the address and the memory it was mapped to
    TraceFindQuery                               m_query;
    size_t                                       m_markColumn     = kCassoAccessColumn;
    std::optional<std::wregex>                   m_pattern;
    bool                                         m_isBadPattern   = false;
};
