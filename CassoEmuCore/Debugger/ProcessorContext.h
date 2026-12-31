#pragma once

#include "Debugger/DebugProcessor.h"
#include "Debugger/IDebugExpressionContext.h"

class DebugSession;





////////////////////////////////////////////////////////////////////////////////
//
//  ProcessorContext
//
//  The session's expressions read with one processor's registers and memory,
//  whichever processor is current. A breakpoint's condition is evaluated in
//  one.
//
////////////////////////////////////////////////////////////////////////////////

class ProcessorContext : public IDebugExpressionContext
{
public:
    ProcessorContext (const DebugSession & session, DebugProcessor processor);

    bool          TryGetRegister    (const std::string & name, Word & value) const override;
    bool          TryPeek           (Word address, Byte & value) const override;
    bool          TryPeekBank       (Byte bank, Word address, Byte & value) const override;
    bool          TryPeekIo         (Word address, Byte & value) const override;
    bool          IsApple2Emulation () const override;
    bool          TryResolveSymbol  (const std::string & name, Word & address) const override;
    bool          IsZ80             () const override { return m_processor == DebugProcessor::Z80; }
    NumberSyntax  GetNumberSyntax   () const override;
    uint64_t      GetSymbolRevision (const std::string & name) const override;
    bool          IsCExpression     (const std::string & text) const override;
    HRESULT       EvaluateC         (const std::string & text, int32_t & value, std::string & error) const override;

private:
    const DebugSession  & m_session;
    DebugProcessor        m_processor;
};
