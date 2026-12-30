#include "Pch.h"

#include "Debugger/Pascal/PascalExpressionCache.h"
#include "Debugger/Pascal/PascalExpressionParser.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionCache::Find
//
////////////////////////////////////////////////////////////////////////////////

const PascalSyntax * PascalExpressionCache::Find (const std::shared_ptr<const PascalSourceList> & sources, const std::string & text)
{
    auto  found = m_parsed.end();



    if (sources != m_sources || m_parsed.size() >= kLimit)
    {
        m_parsed.clear();
        m_sources = sources;
    }

    found = m_parsed.find (text);

    if (found == m_parsed.end())
    {
        PascalSyntax  syntax;
        std::string   error;
        bool          isPascal = PascalExpressionParser::TryParse (text, syntax, error) && PascalSources::HasVariable (*sources, syntax);



        found = m_parsed.emplace (text, isPascal ? std::optional<PascalSyntax> (std::move (syntax)) : std::nullopt).first;
    }

    return found->second.has_value() ? &*found->second : nullptr;
}
