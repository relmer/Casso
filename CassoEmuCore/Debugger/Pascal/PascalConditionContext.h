#pragma once

#include "Debugger/IDebugExpressionContext.h"

class PascalStopMonitor;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalConditionContext
//
//  What the condition of a Pascal breakpoint is evaluated in: the running
//  procedure, for an expression with a variable of a listing, and the session for
//  any other.
//
////////////////////////////////////////////////////////////////////////////////

class PascalConditionContext : public IDebugExpressionContext
{
public:
    PascalConditionContext (PascalStopMonitor & monitor, const IDebugExpressionContext & inner) : m_monitor (monitor), m_inner (inner) {}

    bool          TryGetRegister     (const std::string & name, Word & value) const override                          { return m_inner.TryGetRegister (name, value); }
    bool          TryPeek            (Word address, Byte & value) const override                                      { return m_inner.TryPeek (address, value); }
    bool          TryPeekIo          (Word address, Byte & value) const override                                      { return m_inner.TryPeekIo (address, value); }
    bool          TryResolveSymbol   (const std::string & name, Word & address) const override                        { return m_inner.TryResolveSymbol (name, address); }
    NumberSyntax  GetNumberSyntax    () const override                                                                { return m_inner.GetNumberSyntax(); }
    uint64_t      GetSymbolRevision  (const std::string & name) const override                                        { return m_inner.GetSymbolRevision (name); }
    bool          IsCExpression      (const std::string & text) const override                                        { return m_inner.IsCExpression (text); }
    HRESULT       EvaluateC          (const std::string & text, int32_t & value, std::string & error) const override  { return m_inner.EvaluateC (text, value, error); }

    bool          IsPascalExpression (const std::string & text) const override;
    HRESULT       TestPascal         (const std::string & text, bool & isTrue, std::string & error) const override;

private:
    PascalStopMonitor              & m_monitor;
    const IDebugExpressionContext  & m_inner;
};
