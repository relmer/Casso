#pragma once

#include "Debugger/CWatchRow.h"
#include "Debugger/Pascal/PascalSources.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTips
//
//  The tip for each variable of the active procedures, for the source view. A
//  variable in a line is the one the line's procedure has in scope, so an
//  identifier in two procedures has a tip in each.
//
////////////////////////////////////////////////////////////////////////////////

class PascalTips
{
public:
    bool         IsEmpty () const { return m_sources.empty(); }

    //  A scope's variables. The first rows added for a scope are used.
    bool         HasScope (int source, int scope) const;
    void         AddScope (const std::shared_ptr<const PascalSource> & source, int scope, const std::vector<CWatchRow> & rows);

    //  The tip for the variable at a column of a line's text, empty for none.
    std::string  Get      (int source, int line, std::string_view text, size_t column) const;

private:
    using Texts = std::map<std::string, std::string>;     // by PascalTokenizer::GetKey of the variable

    struct Source
    {
        std::shared_ptr<const PascalSource>  source;
        std::map<int, Texts>                 scopes;
    };

    std::map<int, Source>  m_sources;     // by the source's id
};
