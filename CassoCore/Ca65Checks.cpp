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
//  An address does not fit in one byte, whatever its value turns out to be, and
//  neither does the distance to one the linker sets. --relax-checks turns both
//  off.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Checks::CheckValue (const Ca65Fragment & fragment, const Ca65ExprSummary & summary, int32_t value)
{
    constexpr uint32_t  kValueSize = 4;
    int                 bits       = (int) fragment.size * kBitsPerByte;
    int64_t             low        = fragment.isSigned ? -(1LL << (bits - 1)) : 0;
    int64_t             high       = fragment.isSigned ? (1LL << (bits - 1)) - 1 : (1LL << bits) - 1;
    bool                isChecked  = !m_context.options.ca65.relaxChecks;
    int                 needed     = (int) summary.addressSize - (int) Ca65AddressSize::Unknown;
    bool                isTooWide  = isChecked && !summary.IsConstant() && needed > (int) fragment.size;



    if (fragment.size >= kValueSize)
    {
        return;
    }

    if (isTooWide && fragment.isSigned)
    {
        m_context.diagnostics.AddError (fragment.position,
            "The branch target is in another file or segment, so the distance is not known here. With --relax-checks, the linker checks it");
    }
    else if (isTooWide)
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
//  A symbol has one warning, at its first use. As in ca65, a symbol defined in
//  an enclosing scope does not have a warning.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Checks::CheckGuesses()
{
    for (const Ca65Symbol & symbol : m_context.symbols.GetSymbols())
    {
        if (symbol.absoluteGuess.has_value() && symbol.definition == nullptr && symbol.addressSize == Ca65AddressSize::ZeroPage)
        {
            //  ca65 has the line of the macro here, and not the one that uses it.
            m_context.diagnostics.AddWarningWithoutNotes (*symbol.absoluteGuess, symbol.name +
                " is in zero page but is defined later, so this uses absolute addressing. Define it earlier to use zero page", 0);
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
            m_context.diagnostics.AddError (symbol.definedAt, "Circular definition: " + symbol.name);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Checks::ResolveSizes
//
//  A symbol that is equal to one defined later has no size until the end.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Checks::ResolveSizes()
{
    for (Ca65Symbol & symbol : m_context.symbols.GetSymbols())
    {
        if (symbol.definition == nullptr && symbol.isDefined && symbol.value != nullptr && symbol.addressSize == Ca65AddressSize::Unknown)
        {
            symbol.addressSize = m_context.analyzer.Analyze (*symbol.value).addressSize;
            m_context.symbols.CheckExportSize (symbol, symbol.definedAt);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Checks::CheckUses
//
//  The constants Casso defines before the source are not reported.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Checks::CheckUses()
{
    constexpr int  kLevel = 2;



    for (const Ca65Symbol & symbol : m_context.symbols.GetSymbols())
    {
        if (symbol.isReferenced || symbol.isBuiltIn || symbol.definition != nullptr)
        {
            continue;
        }

        if (symbol.isDefined)
        {
            m_context.diagnostics.AddWarning (symbol.definedAt, "Symbol is defined but never used: " + symbol.name, kLevel);
        }
        else if (symbol.isImported && !symbol.isForced)
        {
            m_context.diagnostics.AddWarning (symbol.definedAt, "Symbol is imported but never used: " + symbol.name, kLevel);
        }
    }
}
