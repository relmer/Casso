#include "Pch.h"

#include "Debugger/TraceRecordContext.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRecordContext::TraceRecordContext
//
////////////////////////////////////////////////////////////////////////////////

TraceRecordContext::TraceRecordContext (const TraceRecord & record, const IDebugExpressionContext & symbols) :
    m_record  (record),
    m_symbols (symbols)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRecordContext::TryGetRegister
//
////////////////////////////////////////////////////////////////////////////////

bool TraceRecordContext::TryGetRegister (const std::string & name, Word & value) const
{
    bool  isKnown = true;



    if      (name == "A")  { value = m_record.a;  }
    else if (name == "X")  { value = m_record.x;  }
    else if (name == "Y")  { value = m_record.y;  }
    else if (name == "P")  { value = m_record.p;  }
    else if (name == "S")  { value = m_record.sp; }
    else if (name == "PC") { value = m_record.pc; }
    else                   { isKnown = false;     }

    return isKnown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRecordContext::TryPeek
//
////////////////////////////////////////////////////////////////////////////////

bool TraceRecordContext::TryPeek (Word address, Byte & value) const
{
    (void) address;
    value = 0;
    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRecordContext::TryResolveSymbol
//
////////////////////////////////////////////////////////////////////////////////

bool TraceRecordContext::TryResolveSymbol (const std::string & name, Word & address) const
{
    return m_symbols.TryResolveSymbol (name, address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRecordContext::GetSymbolRevision
//
////////////////////////////////////////////////////////////////////////////////

uint64_t TraceRecordContext::GetSymbolRevision (const std::string & name) const
{
    return m_symbols.GetSymbolRevision (name);
}
