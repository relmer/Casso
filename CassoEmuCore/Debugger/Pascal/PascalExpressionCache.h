#pragma once

#include "Debugger/Pascal/PascalSources.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionCache
//
//  The parsed expressions of the breakpoints. A condition is tested at every
//  pass through its line, and whether its text is a Pascal expression changes only
//  with the sources.
//
////////////////////////////////////////////////////////////////////////////////

class PascalExpressionCache
{
public:
    //  Null for a text that Pascal's grammar doesn't read, or that has no
    //  variable of the sources.
    const PascalSyntax *  Find (const std::shared_ptr<const PascalSourceList> & sources, const std::string & text);

private:
    static constexpr size_t  kLimit = 256;

    std::shared_ptr<const PascalSourceList>                         m_sources;
    std::unordered_map<std::string, std::optional<PascalSyntax>>    m_parsed;
};
