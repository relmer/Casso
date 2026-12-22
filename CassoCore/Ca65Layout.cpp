#include "Pch.h"

#include "Ca65Layout.h"
#include "Ca65Context.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Layout::Ca65Layout
//
////////////////////////////////////////////////////////////////////////////////

Ca65Layout::Ca65Layout (Ca65Context & context) :
    m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Layout::Build
//
//  The load address is the address of the first byte: its .org when it has one.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Layout::Build (AssemblyResult & result)
{
    SavePoint  output;



    PlaceSegments();
    RefuseImports();
    CheckSymbols();
    CheckGuesses();

    for (int segment = 0; segment < Ca65Segments::kSegmentCount; segment++)
    {
        WriteSegment (segment);
    }

    CheckSegments();
    CheckAssertions();

    result.bytes          = m_image;
    result.startAddress   = (Word) m_loadAddress.value_or (m_addresses[Ca65Segments::kCode]);
    result.endAddress     = (Word) (result.startAddress + m_image.size());
    result.outputFileName = m_context.options.outputFileName;

    if (!m_image.empty())
    {
        output.bytes          = m_image;
        output.loadAddress    = result.startAddress;
        output.hasLoadAddress = true;
        output.name           = result.outputFileName;
        result.savePoints.push_back (output);
    }

    AddSymbols (result);

    if (m_context.options.generateListing)
    {
        AddListing (result);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Layout::PlaceSegments
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Layout::PlaceSegments()
{
    uint32_t  address = m_context.options.startAddress.value_or ((Word) kDefaultStart);



    for (int segment = 0; segment <= Ca65Segments::kBss; segment++)
    {
        m_addresses[(size_t) segment] = address;
        address += m_context.segments.Get (segment).size;
    }

    m_addresses[Ca65Segments::kZeroPage] = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Layout::CheckSegments
//
//  ld65 warns when .align cannot have its effect, because the segment itself
//  starts at an address that is not aligned.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Layout::CheckSegments()
{
    constexpr uint32_t  kZeroPageSize = 0x100;
    uint32_t            end           = m_loadAddress.value_or (m_addresses[Ca65Segments::kCode]) + (uint32_t) m_image.size();
    Ca65Position        position;



    for (int index = 0; index < Ca65Segments::kSegmentCount; index++)
    {
        const Ca65Segments::Segment  & segment = m_context.segments.Get (index);

        if (segment.fragments.empty())
        {
            continue;
        }

        position = segment.fragments.front().position;

        if (m_addresses[(size_t) index] % segment.alignment != 0)
        {
            m_context.diagnostics.AddWarning (position, std::format (
                "The {} segment starts at ${:04X}, so .align {} does not align its addresses",
                segment.name, m_addresses[(size_t) index], segment.alignment));
        }
    }

    if (end > kMemorySize)
    {
        m_context.diagnostics.AddError (position, std::format ("The program ends past $FFFF, at ${:X}", end));
    }

    if (m_context.segments.Get (Ca65Segments::kZeroPage).size > kZeroPageSize)
    {
        m_context.diagnostics.AddError (m_context.segments.Get (Ca65Segments::kZeroPage).fragments.back().position,
                                        std::format ("The ZEROPAGE segment has more than {} bytes", kZeroPageSize));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Layout::WriteSegment
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Layout::WriteSegment (int segment)
{
    uint32_t  address = 0;



    for (const Ca65Fragment & fragment : m_context.segments.Get (segment).fragments)
    {
        address = fragment.originAddress.value_or (m_addresses[(size_t) segment] + fragment.offset);

        if (IsInImage (segment))
        {
            WriteFragment (fragment, address);
        }
        else
        {
            ListFragment (fragment, address, {});
        }
    }

    if (!IsInImage (segment))
    {
        CheckUninitialized (segment);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Layout::CheckUninitialized
//
//  BSS and ZEROPAGE are not in the image, so data in them is lost.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Layout::CheckUninitialized (int segment)
{
    int32_t  value = 0;
    bool     isSet = false;



    for (const Ca65Fragment & fragment : m_context.segments.Get (segment).fragments)
    {
        isSet = std::any_of (fragment.bytes.begin(), fragment.bytes.end(), [] (Byte b) { return b != 0; });

        if (fragment.expr != nullptr)
        {
            isSet = TryGetValue (fragment, value) && value != 0;
        }

        if (isSet)
        {
            m_context.diagnostics.AddWarning (fragment.position, std::format (
                "The {} segment is not written to the output, so this value is lost", m_context.segments.Get (segment).name));
            break;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Layout::WriteFragment
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Layout::WriteFragment (const Ca65Fragment & fragment, uint32_t address)
{
    std::vector<Byte>  bytes = fragment.bytes;
    int32_t            value = 0;



    if (fragment.expr != nullptr)
    {
        TryGetValue (fragment, value);

        for (uint32_t i = 0; i < fragment.size; i++)
        {
            bytes.push_back ((Byte) ((uint32_t) value >> (i * kBitsPerByte)));
        }
    }

    if (!m_loadAddress.has_value() && !bytes.empty())
    {
        m_loadAddress = address;
    }

    m_image.insert (m_image.end(), bytes.begin(), bytes.end());
    ListFragment (fragment, address, bytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Layout::TryGetValue
//
//  An undefined symbol and a circular one have been reported already.
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Layout::TryGetValue (const Ca65Fragment & fragment, int32_t & value)
{
    Ca65ExprSummary  summary = m_context.analyzer.Analyze (*fragment.expr);
    bool             isKnown = summary.circular == nullptr && m_context.analyzer.TryEvaluate (*fragment.expr, m_addresses, value);



    if (summary.isTooDeep)
    {
        m_context.diagnostics.AddError (fragment.position, "The expression is nested too deeply");
    }
    else if (isKnown && summary.symbols.empty())
    {
        CheckValue (fragment, summary, value);
    }
    else if (!isKnown && !m_context.diagnostics.HasErrors())
    {
        m_context.diagnostics.AddError (fragment.position, "Division by zero");
    }

    if (!isKnown)
    {
        value = 0;
    }

    return isKnown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Layout::CheckValue
//
//  An address does not fit in one byte, whatever its value turns out to be.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Layout::CheckValue (const Ca65Fragment & fragment, const Ca65ExprSummary & summary, int32_t value)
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
//  Ca65Layout::CheckAssertions
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Layout::CheckAssertions()
{
    int32_t  value   = 0;
    bool     isKnown = false;



    for (const Ca65Context::Assertion & assertion : m_context.assertions)
    {
        isKnown = m_context.analyzer.TryEvaluate (*assertion.expr, m_addresses, value);

        if (!isKnown && !m_context.diagnostics.HasErrors())
        {
            m_context.diagnostics.AddError (assertion.position, "The assertion has no value");
        }
        else if (isKnown && value == 0 && assertion.isError)
        {
            m_context.diagnostics.AddError (assertion.position, assertion.message);
        }
        else if (isKnown && value == 0)
        {
            m_context.diagnostics.AddWarning (assertion.position, assertion.message);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Layout::CheckGuesses
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Layout::CheckGuesses()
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
//  Ca65Layout::RefuseImports
//
//  Declaring an import is harmless. Using one needs its address.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Layout::RefuseImports()
{
    const Ca65BoundaryRow  & row = Ca65SubsetBoundary::GetRow (Ca65Construct::ImportedSymbol);



    for (const Ca65Symbol & symbol : m_context.symbols.GetSymbols())
    {
        if (!symbol.isImported)
        {
            continue;
        }

        for (const Ca65Position & position : symbol.references)
        {
            m_context.diagnostics.AddRefusal (position, row, symbol.name);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Layout::CheckSymbols
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Layout::CheckSymbols()
{
    for (const Ca65Symbol & symbol : m_context.symbols.GetSymbols())
    {
        if (m_context.analyzer.IsCircular (symbol))
        {
            m_context.diagnostics.AddError (symbol.definedAt, "Symbol is defined in terms of itself: " + symbol.name);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Layout::ListFragment
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Layout::ListFragment (const Ca65Fragment & fragment, uint32_t address, std::span<const Byte> bytes)
{
    ListedLine  & line = m_listing[fragment.listingLine];



    if (!line.address.has_value())
    {
        line.address = address;
    }

    line.bytes.insert (line.bytes.end(), bytes.begin(), bytes.end());
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Layout::AddListing
//
//  Bytes from a macro or a .repeat block are listed on the line that starts it.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Layout::AddListing (AssemblyResult & result) const
{
    for (int index = 0; index < m_context.lines.GetCount(); index++)
    {
        const Ca65SourceLines::Line                 & source = m_context.lines.Get (index);
        std::map<int, ListedLine>::const_iterator     found  = m_listing.find (index);
        AssemblyLine                                  line   = {};

        if (source.isBuiltIn)
        {
            continue;
        }

        line.lineNumber  = source.number;
        line.sourceText  = source.text;
        line.outputIndex = 0;

        if (found != m_listing.end())
        {
            line.hasAddress = true;
            line.address    = (Word) found->second.address.value_or (0);
            line.bytes      = found->second.bytes;
        }

        result.listing.push_back (line);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Layout::GetFullName
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65Layout::GetFullName (const Ca65Symbol & symbol)
{
    std::string  name = symbol.name;



    for (const Ca65Scope * scope = symbol.scope; scope != nullptr && scope->parent != nullptr; scope = scope->parent)
    {
        name = scope->name + "::" + name;
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Layout::AddSymbols
//
//  Cheap locals and the constants ca65 defines itself are left out.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Layout::AddSymbols (AssemblyResult & result) const
{
    int32_t      value = 0;
    std::string  name;



    for (const Ca65Symbol & symbol : m_context.symbols.GetSymbols())
    {
        if (!symbol.isDefined || symbol.isBuiltIn || symbol.scope == nullptr ||
            !m_context.analyzer.TryEvaluate (*symbol.value, m_addresses, value))
        {
            continue;
        }

        name = GetFullName (symbol);

        result.symbols[name]     = (Word) value;
        result.symbolKinds[name] = symbol.isVariable ? SymbolKind::Set : symbol.isLabel ? SymbolKind::Label : SymbolKind::Equ;
        result.symbolLines[name] = m_context.lines.Get (symbol.definedAt.line).number;
    }
}
