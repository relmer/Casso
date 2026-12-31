#include "Pch.h"

#include "Cc65/Ld65SymbolTable.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65SymbolTable::GetIndex
//
////////////////////////////////////////////////////////////////////////////////

size_t Ld65SymbolTable::GetIndex (const std::string & name)
{
    auto  [entry, isNew] = m_indices.try_emplace (name, m_symbols.size());



    if (isNew)
    {
        m_symbols.emplace_back();
        m_symbols.back().name = name;
    }

    return entry->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65SymbolTable::AddDefinition
//
////////////////////////////////////////////////////////////////////////////////

void Ld65SymbolTable::AddDefinition (const std::string & name, Ld65Definition definition)
{
    Ld65Symbol  & symbol = m_symbols[GetIndex (name)];



    if (!m_allowsDuplicates || !symbol.IsDefined())
    {
        symbol.definitions.push_back (std::move (definition));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65SymbolTable::AddReference
//
////////////////////////////////////////////////////////////////////////////////

void Ld65SymbolTable::AddReference (const std::string & name, Ld65Reference reference)
{
    m_symbols[GetIndex (name)].references.push_back (std::move (reference));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65SymbolTable::IsUnresolved
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65SymbolTable::IsUnresolved (const std::string & name) const
{
    std::unordered_map<std::string, size_t>::const_iterator  found = m_indices.find (name);



    return found != m_indices.end() && !m_symbols[found->second].IsDefined() && !m_symbols[found->second].references.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65SymbolTable::GetSorted
//
////////////////////////////////////////////////////////////////////////////////

std::vector<const Ld65Symbol *> Ld65SymbolTable::GetSorted() const
{
    std::vector<const Ld65Symbol *>  sorted;



    for (const Ld65Symbol & symbol : m_symbols)
    {
        sorted.push_back (&symbol);
    }

    std::ranges::sort (sorted, {}, [] (const Ld65Symbol * symbol) { return std::string_view (symbol->name); });

    return sorted;
}
