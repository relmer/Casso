#pragma once

#include "Debugger/IDebugExpressionContext.h"





////////////////////////////////////////////////////////////////////////////////
//
//  NumberSyntaxContext
//
//  Another context read with a mode's number syntax, so a line typed in
//  WinDbg or GSSquared mode is evaluated as typed.
//
////////////////////////////////////////////////////////////////////////////////

class NumberSyntaxContext : public IDebugExpressionContext
{
public:
    NumberSyntaxContext (const IDebugExpressionContext & inner, NumberSyntax syntax);

    bool          TryGetRegister    (const std::string & name, Word & value) const override                         { return m_inner.TryGetRegister (name, value); }
    bool          TryPeek           (Word address, Byte & value) const override                                     { return m_inner.TryPeek (address, value); }
    bool          TryPeekIo         (Word address, Byte & value) const override                                     { return m_inner.TryPeekIo (address, value); }
    bool          TryResolveSymbol  (const std::string & name, Word & address) const override                       { return m_inner.TryResolveSymbol (name, address); }
    NumberSyntax  GetNumberSyntax   () const override                                                               { return m_syntax; }
    uint64_t      GetSymbolRevision (const std::string & name) const override                                       { return m_inner.GetSymbolRevision (name); }
    bool          IsCExpression     (const std::string & text) const override                                       { return m_inner.IsCExpression (text); }
    HRESULT       EvaluateC         (const std::string & text, int32_t & value, std::string & error) const override { return m_inner.EvaluateC (text, value, error); }

private:
    const IDebugExpressionContext  & m_inner;
    NumberSyntax                     m_syntax;
};
