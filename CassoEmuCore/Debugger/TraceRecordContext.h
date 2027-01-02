#pragma once

#include "Pch.h"

#include "Debugger/IDebugExpressionContext.h"
#include "Debugger/Reply.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRecordContext
//
//  What HISTORY SAVE's IF expression is evaluated in: a trace entry's
//  registers, as they were before its instruction ran, and the symbols of
//  the session. Memory is not available, since the trace stores only each
//  instruction's last data access, so a read of memory fails and the
//  condition is not met.
//
////////////////////////////////////////////////////////////////////////////////

class TraceRecordContext : public IDebugExpressionContext
{
public:
    TraceRecordContext (const TraceRecord & record, const IDebugExpressionContext & symbols);

    bool      TryGetRegister    (const std::string & name, Word & value) const override;
    bool      TryPeek           (Word address, Byte & value) const override;
    bool      TryResolveSymbol  (const std::string & name, Word & address) const override;
    uint64_t  GetSymbolRevision (const std::string & name) const override;
    bool      IsZ80             () const override;

private:
    const TraceRecord              & m_record;
    const IDebugExpressionContext  & m_symbols;
};
