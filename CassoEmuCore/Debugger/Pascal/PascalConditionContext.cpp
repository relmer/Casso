#include "Pch.h"

#include "Debugger/Pascal/PascalConditionContext.h"
#include "Debugger/Pascal/PascalStopMonitor.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalConditionContext::IsPascalExpression
//
////////////////////////////////////////////////////////////////////////////////

bool PascalConditionContext::IsPascalExpression (const std::string & text) const
{
    return m_monitor.IsExpression (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalConditionContext::TestPascal
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PascalConditionContext::TestPascal (const std::string & text, bool & isTrue, std::string & error) const
{
    return m_monitor.TryTest (text, isTrue, error) ? S_OK : E_FAIL;
}
