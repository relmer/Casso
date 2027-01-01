#include "Pch.h"

#include "Debugger/NumberSyntaxContext.h"





////////////////////////////////////////////////////////////////////////////////
//
//  NumberSyntaxContext::NumberSyntaxContext
//
////////////////////////////////////////////////////////////////////////////////

NumberSyntaxContext::NumberSyntaxContext (const IDebugExpressionContext & inner, NumberSyntax syntax, Names names) :
    m_inner  (inner),
    m_syntax (syntax),
    m_names  (names)
{
}
