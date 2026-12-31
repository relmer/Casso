#pragma once

#include "Cc65/Cc65Object.h"





//  Where a symbol's value is. The expression is in `module`, an index
//  into Ld65Program::modules. A constant has no expression.
struct Ld65Definition
{
    size_t                 module      = 0;
    int32_t                expr        = Cc65ExprNode::kNone;
    int32_t                value       = 0;
    Byte                   addressSize = Cc65Format::kAddressAbsolute;
    std::vector<uint32_t>  lines;
    bool                   isLabel     = false;     // an address, and not another value
    bool                   hasCondes   = false;     // is in a table of constructors or the like
};





struct Ld65Reference
{
    size_t                 module      = 0;
    Byte                   addressSize = Cc65Format::kAddressAbsolute;
    std::vector<uint32_t>  lines;
    const Cc65Import     * source      = nullptr;   // in the module's object
};





struct Ld65Symbol
{
    std::string                  name;
    std::vector<Ld65Definition>  definitions;           // more than one is an error
    std::vector<Ld65Reference>   references;

    //  For Ld65Evaluator.
    int32_t                      value       = 0;
    uint32_t                     visit       = 0;       // the evaluation that last found it not constant
    bool                         isConst     = false;
    bool                         hasValue    = false;
    bool                         isEvaluated = false;   // while its expression is evaluated

    bool  IsDefined() const { return !definitions.empty(); }
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65SymbolTable
//
//  The exports and imports of every module, by symbol.
//
////////////////////////////////////////////////////////////////////////////////

class Ld65SymbolTable
{
public:
    //  Finds the symbol, or adds it. The index stays valid.
    size_t  GetIndex      (const std::string & name);
    void    AddDefinition (const std::string & name, Ld65Definition definition);
    void    AddReference  (const std::string & name, Ld65Reference reference);
    bool    IsUnresolved  (const std::string & name) const;

    //  Ignores every definition of a symbol after the first.
    void    AllowDuplicates () { m_allowsDuplicates = true; }

    Ld65Symbol              &  GetSymbol  (size_t index) { return m_symbols[index]; }
    std::deque<Ld65Symbol>  &  GetSymbols ()             { return m_symbols; }

    //  In alphabetical order.
    std::vector<const Ld65Symbol *>  GetSorted () const;

private:
    std::deque<Ld65Symbol>                   m_symbols;
    std::unordered_map<std::string, size_t>  m_indices;
    bool                                     m_allowsDuplicates = false;
};
