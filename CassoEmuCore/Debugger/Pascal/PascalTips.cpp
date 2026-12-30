#include "Pch.h"

#include "Debugger/CWatchTipText.h"
#include "Debugger/Pascal/PascalTips.h"
#include "Debugger/Pascal/PascalTokenizer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTips::HasScope
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTips::HasScope (int source, int scope) const
{
    auto  found = m_sources.find (source);



    return found != m_sources.end() && found->second.scopes.contains (scope);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTips::AddScope
//
////////////////////////////////////////////////////////////////////////////////

void PascalTips::AddScope (const std::shared_ptr<const PascalSource> & source, int scope, const std::vector<CWatchRow> & rows)
{
    Source  & of = m_sources[source->id];



    of.source = source;

    if (of.scopes.contains (scope))
    {
        return;
    }

    Texts & texts = of.scopes[scope];

    for (size_t i = 0; i < rows.size(); i++)
    {
        texts.try_emplace (PascalTokenizer::GetKey (rows[i].path), CWatchTipText::Build (std::span (rows).subspan (i)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTips::Get
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalTips::Get (int source, int line, std::string_view text, size_t column) const
{
    auto                                      found = m_sources.find (source);
    std::string                               key   = PascalTokenizer::GetVariableAt (text, column);
    std::optional<PascalDeclarations::Found>  variable;



    if (found == m_sources.end() || key.empty())
    {
        return std::string();
    }

    const PascalDeclarations  & declarations = *found->second.source->declarations;
    variable = declarations.FindVariable (found->second.source->FindScopeAt (line), key.substr (0, key.find_first_of (".^[")));

    if (!variable.has_value())
    {
        return std::string();
    }

    auto  texts = found->second.scopes.find ((int) (variable->scope - declarations.scopes.data()));

    if (texts == found->second.scopes.end() || !texts->second.contains (key))
    {
        return std::string();
    }

    return texts->second.at (key);
}
