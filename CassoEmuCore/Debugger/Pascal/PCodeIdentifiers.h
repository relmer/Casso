#pragma once

#include "Debugger/Pascal/PCodeComments.h"
#include "Debugger/Pascal/PascalPosition.h"
#include "Debugger/Pascal/PascalSources.h"

struct PascalView;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeIdentifiers
//
//  The identifiers that the p-code of one procedure can have for its words and for
//  the procedures it calls, from a listing or from decompiled Pascal.
//
////////////////////////////////////////////////////////////////////////////////

class PCodeIdentifiers
{
public:
    PCodeIdentifiers (const PascalSourceList & sources, const PascalView & view, const PascalPosition & position);

    //  A word of a variable, by its number. Empty for one that nothing declares.
    std::string  FindVariable  (PCodeComments::Scope scope, int level, int number) const;
    std::string  FindProcedure (int segment, int procedure) const;

private:
    static std::string  FindWord (const PascalDeclarations & declarations, const PascalScope & scope, int number);

    const PascalSourceList                     & m_sources;
    const PascalView                           & m_view;
    std::shared_ptr<const PascalDeclarations>    m_declarations;
    int                                          m_scope = -1;
};
