#include "Pch.h"

#include "Debugger/NumberSyntaxContext.h"





////////////////////////////////////////////////////////////////////////////////
//
//  NumberSyntaxContext::NumberSyntaxContext
//
////////////////////////////////////////////////////////////////////////////////

NumberSyntaxContext::NumberSyntaxContext (const IDebugExpressionContext & inner, NumberSyntax syntax) :
    m_inner  (inner),
    m_syntax (syntax)
{
}
