#include "Pch.h"

#include "Ca65ObjectBuilder.h"
#include "Ca65Context.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::AddLineSpans
//
//  Adds the bytes of each line in one segment to the line's info. With
//  isExpansion, the lines are the ones inside a macro or a repeated block.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ObjectBuilder::AddLineSpans (int segment, bool isExpansion)
{
    constexpr uint32_t  kExpansion = Cc65Format::kLineMacro | (1 << Cc65Format::kLineDepthShift);
    uint32_t            lineType   = isExpansion ? kExpansion : Cc65Format::kLineAssembler;
    uint32_t            section    = GetSection (segment);
    LineRun             run;
    int                 statement  = 0;
    int                 line       = 0;



    for (const Ca65Fragment & fragment : m_context.segments.Get (segment).fragments)
    {
        statement = fragment.listingLine >= 0 ? fragment.listingLine : fragment.position.line;
        line      = statement;

        if (isExpansion)
        {
            line = fragment.position.line != statement ? fragment.position.line : LineRun::kNoLine;
        }

        if (line != run.line || statement != run.statement || fragment.offset != run.offset + run.size)
        {
            AddLineSpan (run, lineType, section);

            run.line      = line;
            run.statement = statement;
            run.offset    = fragment.offset;
            run.size      = 0;
            run.kind      = fragment.dataKind;
        }

        if (fragment.dataKind != run.kind)
        {
            run.kind = Ca65DataKind::None;
        }

        run.size += fragment.size;
    }

    AddLineSpan (run, lineType, section);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::AddLineSpan
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ObjectBuilder::AddLineSpan (const LineRun & run, uint32_t lineType, uint32_t section)
{
    uint32_t  lineInfo = 0;
    uint32_t  span     = 0;



    if (run.line == LineRun::kNoLine || run.size == 0)
    {
        return;
    }

    lineInfo = GetLineInfo (run.line, lineType);
    span     = GetSpan (section, run.offset, run.size, GetSpanType (run.kind, run.size));

    m_object.lineInfos[lineInfo].spans.push_back (span);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::GetSpan
//
//  One span for each range of a section. A type of zero is no type, and it
//  does not replace the type the span has.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Ca65ObjectBuilder::GetSpan (uint32_t section, uint32_t offset, uint32_t size, uint32_t type)
{
    std::array<uint32_t, 3>                                      key   = { section, offset, size };
    std::map<std::array<uint32_t, 3>, uint32_t>::const_iterator  found = m_spans.find (key);
    Cc65Span                                                     span;
    uint32_t                                                     index = 0;



    if (found != m_spans.end())
    {
        index = found->second;
    }
    else
    {
        index        = (uint32_t) m_object.spans.size();
        span.section = section;
        span.offset  = offset;
        span.size    = size;

        m_object.spans.push_back (span);
        m_spans[key] = index;
    }

    if (type != 0)
    {
        m_object.spans[index].type = type;
    }

    return index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::GetSpanType
//
//  The type string of the data a directive wrote: an array of the directive's
//  element. The string is cc65's: the array code with the byte count of the
//  length, the length with its low byte first, then the element.
//
//  Returns the string's index, or zero for no type.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Ca65ObjectBuilder::GetSpanType (Ca65DataKind kind, uint32_t size)
{
    constexpr char      kArray        = (char) 0x80;
    constexpr char      kVoid         = (char) 0x00;
    constexpr char      kByte         = (char) 0x20;
    constexpr char      kWord         = (char) 0x21;
    constexpr char      kPointer      = (char) 0x41;
    constexpr char      kFarPointer   = (char) 0x42;
    constexpr char      kSwappedWord  = (char) 0x51;
    constexpr uint32_t  kSizeMask     = 0x07;
    constexpr uint32_t  kBitsPerByte  = 8;
    constexpr uint32_t  kByteMask     = 0xFF;
    std::string         element;
    std::string         length;
    uint32_t            elementSize   = 0;
    uint32_t            count         = 0;



    switch (kind)
    {
        case Ca65DataKind::Byte:
            element = { kByte };
            break;

        case Ca65DataKind::Word:
            element = { kWord };
            break;

        case Ca65DataKind::Address:
            element = { kPointer, kVoid };
            break;

        case Ca65DataKind::SwappedWord:
            element = { kSwappedWord };
            break;

        case Ca65DataKind::FarAddress:
            element = { kFarPointer, kVoid };
            break;

        default:
            return 0;
    }

    elementSize = ((uint32_t) (Byte) element[0] & kSizeMask) + 1;

    if (size == 0 || size % elementSize != 0)
    {
        return 0;
    }

    count = size / elementSize;

    do
    {
        length.push_back ((char) (count & kByteMask));
        count >>= kBitsPerByte;
    }
    while (count != 0);

    return m_object.AddString (std::string (1, (char) (kArray | (char) (length.size() - 1))) + length + element);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::IsDebugSymbol
//
//  Every symbol with a value, and every import the object has.
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65ObjectBuilder::IsDebugSymbol (const Ca65Symbol & symbol) const
{
    if (symbol.definition != nullptr)
    {
        return false;
    }

    return symbol.isImported ? m_imports.contains (&symbol) : symbol.isDefined && symbol.value != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::IndexDebugSymbols
//
//  The indexes are needed first: a scope has the index of its label, and a
//  cheap local has the index of the symbol it follows. The newest symbol is
//  first, as in ca65's objects.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ObjectBuilder::IndexDebugSymbols()
{
    const std::deque<Ca65Symbol>                   & symbols = m_context.symbols.GetSymbols();
    std::deque<Ca65Symbol>::const_reverse_iterator   symbol;
    uint32_t                                         index   = 0;



    for (symbol = symbols.rbegin(); symbol != symbols.rend(); ++symbol)
    {
        if (IsDebugSymbol (*symbol))
        {
            m_debugSymbols[&*symbol] = index++;
        }

        for (const std::pair<const std::string, Ca65Symbol *> & local : symbol->cheapLocals)
        {
            m_cheapOwners[local.second] = &*symbol;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::AddDebugSymbols
//
//  The owner of a symbol is its scope. The owner of a cheap local is a
//  symbol.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ObjectBuilder::AddDebugSymbols()
{
    const std::deque<Ca65Symbol>                   & symbols = m_context.symbols.GetSymbols();
    std::deque<Ca65Symbol>::const_reverse_iterator   entry;



    for (entry = symbols.rbegin(); entry != symbols.rend(); ++entry)
    {
        const Ca65Symbol                                                  & symbol = *entry;
        Cc65Symbol                                                          added;
        std::map<const Ca65Symbol *, const Ca65Symbol *>::const_iterator    owner  = m_cheapOwners.find (&symbol);

        if (!IsDebugSymbol (symbol))
        {
            continue;
        }

        FillSymbol (symbol, added);

        if (symbol.isImported)
        {
            added.flags    |= Cc65Format::kSymbolIsImport;
            added.importId  = m_imports[&symbol];
        }

        if (m_exports.contains (&symbol))
        {
            added.flags    |= Cc65Format::kSymbolIsExport;
            added.exportId  = m_exports[&symbol];
        }

        if (symbol.scope != nullptr)
        {
            added.owner = m_scopes[symbol.scope];
        }
        else if (owner != m_cheapOwners.end() && m_debugSymbols.contains (owner->second))
        {
            added.flags |= Cc65Format::kSymbolCheapLocal;
            added.owner  = m_debugSymbols[owner->second];
        }

        m_object.debugSymbols.push_back (std::move (added));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::AddScopes
//
//  In the order the scopes were made, so a scope comes after its parent. A
//  .scope with no name has the same name as in ca65's object.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ObjectBuilder::AddScopes()
{
    static constexpr std::string_view  kUnnamedPrefix = ".scope ";
    uint32_t                           unnamed        = 0;



    for (const Ca65Scope & scope : m_context.symbols.GetScopes())
    {
        m_scopes[&scope] = (uint32_t) m_scopes.size();
    }

    for (const Ca65Scope & scope : m_context.symbols.GetScopes())
    {
        Cc65Scope    added;
        std::string  name = scope.name;

        if (scope.parent != nullptr)
        {
            added.parent       = m_scopes[scope.parent];
            added.lexicalLevel = m_object.scopes[added.parent].lexicalLevel + 1;
        }

        if (name.starts_with (kUnnamedPrefix))
        {
            name = std::format ("$anon-SCOPE-{:04}", ++unnamed);
        }

        added.name = m_object.AddString (name);

        switch (scope.kind)
        {
            case Ca65ScopeKind::Global:
                added.type = Cc65Format::kScopeFile;
                break;

            case Ca65ScopeKind::Struct:
                added.type = Cc65Format::kScopeStruct;
                break;

            case Ca65ScopeKind::Enum:
                added.type = Cc65Format::kScopeEnum;
                break;

            default:
                added.type = Cc65Format::kScopeScope;
                break;
        }

        if (scope.byteSize.has_value())
        {
            added.flags |= Cc65Format::kScopeHasSize;
            added.size   = (uint32_t) *scope.byteSize;
        }

        if (scope.label != nullptr && m_debugSymbols.contains (scope.label))
        {
            added.flags |= Cc65Format::kScopeHasLabel;
            added.label  = m_debugSymbols[scope.label];
        }

        AddScopeSpans (scope, added);
        m_object.scopes.push_back (std::move (added));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::AddScopeSpans
//
//  The scope of the whole source has every byte of every segment. As for any
//  scope with bytes, its size is what it has in the segment it starts in, or
//  in the first segment it has bytes in.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ObjectBuilder::AddScopeSpans (const Ca65Scope & scope, Cc65Scope & added)
{
    std::vector<Ca65ScopeSpan>  spans   = scope.spans;
    int                         count   = m_context.segments.GetCount();
    int                         segment = 0;
    uint32_t                    size    = 0;



    if (scope.kind == Ca65ScopeKind::Global)
    {
        for (segment = 0; segment < count; segment++)
        {
            if (m_context.segments.Get (segment).size > 0)
            {
                spans.push_back ({ segment, 0, m_context.segments.Get (segment).size });
            }
        }
    }

    for (const Ca65ScopeSpan & span : spans)
    {
        added.spans.push_back (GetSpan (GetSection (span.segment), span.offset, span.size, 0));

        if (span.segment == scope.startSegment || size == 0)
        {
            size = span.size;
        }
    }

    if (!spans.empty() && scope.kind == Ca65ScopeKind::Global)
    {
        added.flags |= Cc65Format::kScopeHasSize;
        added.size   = size;
    }
}
