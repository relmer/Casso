#include "Pch.h"

#include "Debugger/Pascal/PCodeIdentifiers.h"

#include "Debugger/Pascal/PascalCodeImage.h"
#include "Debugger/Pascal/PascalView.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeIdentifiers::PCodeIdentifiers
//
//  A listing is ahead of the decompiled Pascal of the same code.
//
////////////////////////////////////////////////////////////////////////////////

PCodeIdentifiers::PCodeIdentifiers (const PascalSourceList & sources, const PascalView & view, const PascalPosition & position) :
    m_sources (sources),
    m_view    (view)
{
    for (const std::shared_ptr<const PascalSource> & source : sources)
    {
        int  scope = source->FindScope (position);



        if (scope >= 0 && source->GetDeclarations (position.segmentHash) != nullptr)
        {
            m_declarations = source->GetDeclarations (position.segmentHash);
            m_scope        = scope;
            break;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeIdentifiers::FindWord
//
//  The word of a VAR parameter has the address of a variable, and so does the one
//  that a structured value parameter is copied from.
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeIdentifiers::FindWord (const PascalDeclarations & declarations, const PascalScope & scope, int number)
{
    for (const PascalVariable & variable : scope.variables)
    {
        int  size = variable.isByReference ? 1 : declarations.types.Get (variable.type).size;



        if (!variable.isPlaced)
        {
            continue;
        }

        if (variable.source != 0 && number == variable.source)
        {
            return std::format ("the address of {}", variable.identifier);
        }

        if (number >= variable.offset && number < variable.offset + size)
        {
            return variable.isByReference    ? std::format ("the address of {}", variable.identifier)
                 : number == variable.offset ? variable.identifier
                 :                             std::format ("word {} of {}", number - variable.offset + 1, variable.identifier);
        }
    }

    return std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeIdentifiers::FindVariable
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeIdentifiers::FindVariable (PCodeComments::Scope scope, int level, int number) const
{
    std::string  found;
    int          at    = m_scope;



    if (m_declarations == nullptr)
    {
        return std::string();
    }

    while (at >= 0 && ((scope == PCodeComments::Scope::Global) ? !m_declarations->scopes[(size_t) at].isGlobal : level > 0))
    {
        at = m_declarations->scopes[(size_t) at].parent;
        level--;
    }

    found = (at >= 0) ? FindWord (*m_declarations, m_declarations->scopes[(size_t) at], number) : std::string();

    for (size_t i = 0; i < m_declarations->extraScopes.size() && found.empty() && scope == PCodeComments::Scope::Global; i++)
    {
        found = FindWord (*m_declarations, m_declarations->scopes[(size_t) m_declarations->extraScopes[i]], number);
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeIdentifiers::FindProcedure
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeIdentifiers::FindProcedure (int segment, int procedure) const
{
    const PascalSegmentView  * found = m_view.FindSegment (segment);
    PascalPosition             position;



    if (found == nullptr || found->code == nullptr)
    {
        return std::string();
    }

    position.segment     = segment;
    position.segmentHash = found->code->hash;
    position.procedure   = procedure;

    for (const std::shared_ptr<const PascalSource> & source : m_sources)
    {
        std::string  identifier = source->FindProcedure (position);



        if (!identifier.empty())
        {
            return identifier;
        }
    }

    return std::string();
}
