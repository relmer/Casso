#include "Pch.h"

#include "Debugger/Pascal/PascalSyntax.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSyntax::IsVariable
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSyntax::IsVariable() const
{
    return kind == Kind::Identifier || ((kind == Kind::Index || kind == Kind::Field || kind == Kind::Deref) && parts.front().IsVariable());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSyntax::AddIdentifiers
//
////////////////////////////////////////////////////////////////////////////////

void PascalSyntax::AddIdentifiers (std::vector<std::string> & ioIdentifiers) const
{
    if (kind == Kind::Identifier)
    {
        ioIdentifiers.push_back (identifier);
    }

    for (const PascalSyntax & part : parts)
    {
        part.AddIdentifiers (ioIdentifiers);
    }
}
