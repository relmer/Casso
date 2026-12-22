#include "Pch.h"

#include "Ca65Checks.h"
#include "Ca65Context.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Checks::Ca65Checks
//
////////////////////////////////////////////////////////////////////////////////

Ca65Checks::Ca65Checks (Ca65Context & context) :
    m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Checks::CheckValue
//
//  An address does not fit in one byte, whatever its value turns out to be.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Checks::CheckValue (const Ca65Fragment & fragment, const Ca65ExprSummary & summary, int32_t value)
{
    constexpr uint32_t  kValueSize = 4;
    int                 bits       = (int) fragment.size * kBitsPerByte;
    int64_t             low        = fragment.isSigned ? -(1LL << (bits - 1)) : 0;
    int64_t             high       = fragment.isSigned ? (1LL << (bits - 1)) - 1 : (1LL << bits) - 1;
    int                 needed     = (int) summary.addressSize - (int) Ca65AddressSize::Unknown;
    bool                isTooWide  = !summary.IsConstant() && !fragment.isSigned && needed > (int) fragment.size;



    if (fragment.size >= kValueSize)
    {
        return;
    }

    if (isTooWide)
    {
        m_context.diagnostics.AddError (fragment.position, std::format (
            "This is a {}-byte address, and only {} {} here. Use < or > to take one byte of it",
            needed, fragment.size, fragment.size == 1 ? "byte fits" : "bytes fit"));
    }
    else if (value < low || value > high)
    {
        m_context.diagnostics.AddError (fragment.position, fragment.isSigned
            ? std::format ("The branch target is out of range: {} bytes away, and the limits are {} and {}", value, low, high)
            : std::format ("The value is out of range: {} is not from {} to {}", value, low, high));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Checks::CheckGuesses
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Checks::CheckGuesses()
{
    for (const Ca65Symbol & symbol : m_context.symbols.GetSymbols())
    {
        if (symbol.Resolve().addressSize != Ca65AddressSize::ZeroPage)
        {
            continue;
        }

        for (const Ca65Position & position : symbol.absoluteGuesses)
        {
            m_context.diagnostics.AddWarning (position, symbol.name +
                " is in zero page but is defined later, so this uses absolute addressing. Define it earlier to use zero page");
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Checks::CheckSymbols
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Checks::CheckSymbols()
{
    for (const Ca65Symbol & symbol : m_context.symbols.GetSymbols())
    {
        if (m_context.analyzer.IsCircular (symbol))
        {
            m_context.diagnostics.AddError (symbol.definedAt, "Symbol is defined in terms of itself: " + symbol.name);
        }
    }
}
