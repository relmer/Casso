#pragma once

#include "Pch.h"

#include "Debugger/Reply.h"

class Microcode;
class SymbolTable;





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
    std::vector<bool>  columns;               // searched, by column; empty for every one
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
    static constexpr size_t  kColumns = 7;

    using Cells = std::array<std::wstring, kColumns>;

    TraceRowText (const Microcode * instructionSet, std::shared_ptr<const SymbolTable> symbols);

    //  The record's instruction, length and symbols filled in from its
    //  bytes, not from memory now.
    void  Describe (TraceRecord & record);

    //  The columns of a record Describe filled in: cycles, PC, bytes, label,
    //  instruction, registers and access.
    static void  GetCells (const TraceRecord & record, Cells & outCells);

    //  Whether a record's searched columns, after Describe, have a match.
    //  Set the query first; a regular expression that does not compile
    //  matches nothing.
    void  SetQuery (const TraceFindQuery & query);
    bool  Matches  (const TraceRecord & raw);

private:
    struct Described
    {
        std::string  instruction;
        std::string  symbol;
        Byte         length = 0;
    };

    const std::string  & GetName (Word address);

    const Microcode                        * m_instructionSet = nullptr;
    std::shared_ptr<const SymbolTable>       m_symbols;
    std::unordered_map<uint64_t, Described>  m_described;      // by the PC and the three bytes
    std::unordered_map<Word, std::string>    m_names;
    TraceFindQuery                           m_query;
    std::optional<std::wregex>               m_pattern;
    bool                                     m_isBadPattern   = false;
};
