#pragma once

#include "Debugger/IDebugExpressionContext.h"

class IDebugTarget;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardContext
//
//  Another context with the DISK values of one Disk II card, given by its bay
//  (IDebugTarget::GetDiskBays), for the condition of a breakpoint tested
//  against that card's events.
//
////////////////////////////////////////////////////////////////////////////////

class DiskCardContext : public IDebugExpressionContext
{
public:
    DiskCardContext (const IDebugExpressionContext & inner, const IDebugTarget & target, int bay) : m_inner (inner), m_target (target), m_bay (bay) {}

    bool          TryGetRegister    (const std::string & name, Word & value) const override                         { return m_inner.TryGetRegister (name, value); }
    bool          TryPeek           (Word address, Byte & value) const override                                     { return m_inner.TryPeek (address, value); }
    bool          TryPeekIo         (Word address, Byte & value) const override                                     { return m_inner.TryPeekIo (address, value); }
    bool          TryResolveSymbol  (const std::string & name, Word & address) const override;
    NumberSyntax  GetNumberSyntax   () const override                                                               { return m_inner.GetNumberSyntax(); }
    uint64_t      GetSymbolRevision (const std::string & name) const override                                       { return m_inner.GetSymbolRevision (name); }
    bool          IsCExpression     (const std::string & text) const override                                       { return m_inner.IsCExpression (text); }
    HRESULT       EvaluateC         (const std::string & text, int32_t & value, std::string & error) const override { return m_inner.EvaluateC (text, value, error); }

    bool          IsPascalExpression (const std::string & text) const override                                       { return m_inner.IsPascalExpression (text); }
    HRESULT       TestPascal         (const std::string & text, bool & isTrue, std::string & error) const override   { return m_inner.TestPascal (text, isTrue, error); }

private:
    const IDebugExpressionContext  & m_inner;
    const IDebugTarget             & m_target;
    int                              m_bay = 0;
};
