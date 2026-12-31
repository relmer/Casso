#include "Pch.h"

#include "Debugger/DiskCardContext.h"
#include "Debugger/DiskValueSymbols.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardContext::TryResolveSymbol
//
////////////////////////////////////////////////////////////////////////////////

bool DiskCardContext::TryResolveSymbol (const std::string & name, Word & address) const
{
    if (DiskValueSymbols::IsDiskValue (name))
    {
        return DiskValueSymbols::TryResolve (name, m_target, m_bay, address);
    }

    return m_inner.TryResolveSymbol (name, address);
}
