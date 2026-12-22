#include "Pch.h"

#include "Cc65/Cc65ObjectReader.h"
#include "Cc65/Cc65ExprCodec.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectReader::Cc65ObjectReader
//
////////////////////////////////////////////////////////////////////////////////

Cc65ObjectReader::Cc65ObjectReader (std::span<const Byte> data, Cc65Object & object) :
    m_reader (data),
    m_object (object)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectReader::TryRead
//
////////////////////////////////////////////////////////////////////////////////

bool Cc65ObjectReader::TryRead (std::span<const Byte> data, Cc65Object & object, std::string & error)
{
    Cc65ObjectReader  reader (data, object);
    bool              isRead = false;



    error.clear();

    if (reader.ReadHeader (error))
    {
        //  The strings and the line infos are first, because the other tables
        //  have indices into them.
        reader.ReadStrings();
        reader.ReadOptions();
        reader.ReadFiles();
        reader.ReadSpans();
        reader.ReadLineInfos();
        reader.ReadSections();
        reader.ReadImports();
        reader.ReadExports();
        reader.ReadDebugSymbols();
        reader.ReadAssertions();
        reader.ReadScopes();

        isRead = !reader.m_reader.HasFailed() && reader.AreIndicesValid();

        if (!isRead)
        {
            error = "The object file is damaged";
        }
    }

    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectReader::ReadHeader
//
////////////////////////////////////////////////////////////////////////////////

bool Cc65ObjectReader::ReadHeader (std::string & error)
{
    uint32_t  magic   = m_reader.Read32();
    uint16_t  version = m_reader.Read16();
    size_t    size    = m_reader.GetPosition() + m_reader.GetRemaining();



    m_object.flags = m_reader.Read16();

    for (Table & table : m_tables)
    {
        table.offset = m_reader.Read32();
        table.size   = m_reader.Read32();
    }

    if (m_reader.HasFailed() || magic != Cc65Format::kObjectMagic)
    {
        error = "The file is not a cc65 object file";
    }
    else if (version != Cc65Format::kObjectVersion)
    {
        error = std::format ("The object file has format version {}, and Casso reads version {}", version, Cc65Format::kObjectVersion);
    }
    else
    {
        for (const Table & table : m_tables)
        {
            if (table.offset > size || table.size > size - table.offset)
            {
                error = "The object file is damaged";
            }
        }
    }

    return error.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectReader::ReadStrings
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectReader::ReadStrings()
{
    uint32_t  count = 0;
    uint32_t  i     = 0;



    m_reader.Seek (m_tables[kStrings].offset);
    count = m_reader.ReadCount();

    for (i = 0; i < count && !m_reader.HasFailed(); i++)
    {
        m_object.strings.push_back (m_reader.ReadString());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectReader::ReadOptions
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectReader::ReadOptions()
{
    uint32_t  count = 0;
    uint32_t  i     = 0;



    m_reader.Seek (m_tables[kOptions].offset);
    count = m_reader.ReadCount();

    for (i = 0; i < count && !m_reader.HasFailed(); i++)
    {
        Cc65Option  option;

        option.type  = m_reader.Read8();
        option.value = m_reader.ReadVar();

        m_object.options.push_back (option);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectReader::ReadFiles
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectReader::ReadFiles()
{
    uint32_t  count = 0;
    uint32_t  i     = 0;



    m_reader.Seek (m_tables[kFiles].offset);
    count = m_reader.ReadCount();

    for (i = 0; i < count && !m_reader.HasFailed(); i++)
    {
        Cc65SourceFile  file;

        file.name     = m_reader.ReadVar();
        file.modified = m_reader.Read32();
        file.size     = m_reader.ReadVar();

        m_object.files.push_back (file);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectReader::ReadIndexList
//
//  A count, then that many indices.
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectReader::ReadIndexList (std::vector<uint32_t> & list)
{
    uint32_t  count = m_reader.ReadCount();
    uint32_t  i     = 0;



    for (i = 0; i < count && !m_reader.HasFailed(); i++)
    {
        list.push_back (m_reader.ReadVar());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectReader::ReadSections
//
//  Each section starts with the byte size of its data, which is not needed to
//  read it.
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectReader::ReadSections()
{
    uint32_t  count     = 0;
    uint32_t  fragments = 0;
    uint32_t  i         = 0;
    uint32_t  j         = 0;



    m_reader.Seek (m_tables[kSections].offset);
    count = m_reader.ReadCount();

    for (i = 0; i < count && !m_reader.HasFailed(); i++)
    {
        Cc65Section  section;

        m_reader.Read32();

        section.name        = m_reader.ReadVar();
        section.flags       = m_reader.ReadVar();
        section.size        = m_reader.ReadVar();
        section.alignment   = m_reader.ReadVar();
        section.addressSize = m_reader.Read8();
        fragments           = m_reader.ReadCount();

        for (j = 0; j < fragments && !m_reader.HasFailed(); j++)
        {
            ReadFragment (section);
        }

        m_object.sections.push_back (std::move (section));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectReader::ReadFragment
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectReader::ReadFragment (Cc65Section & section)
{
    Cc65Fragment  fragment;
    Byte          tag = m_reader.Read8();



    fragment.type = tag & Cc65Format::kFragmentTypeMask;

    switch (fragment.type)
    {
    case Cc65Format::kFragmentLiteral:
        m_reader.ReadBytes (m_reader.ReadVar(), fragment.bytes);
        break;

    case Cc65Format::kFragmentExpr:
    case Cc65Format::kFragmentSignedExpr:
        fragment.exprBytes = tag & Cc65Format::kFragmentSizeMask;
        fragment.expr      = Cc65ExprCodec::Read (m_reader, m_object);

        if (fragment.exprBytes < 1 || fragment.exprBytes > 4 || fragment.expr == Cc65ExprNode::kNone)
        {
            m_reader.Fail();
        }

        break;

    case Cc65Format::kFragmentFill:
        fragment.fillCount = m_reader.ReadVar();
        break;

    default:
        m_reader.Fail();
        break;
    }

    ReadIndexList (fragment.lineInfos);
    section.fragments.push_back (std::move (fragment));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectReader::ReadImports
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectReader::ReadImports()
{
    uint32_t  count = 0;
    uint32_t  i     = 0;



    m_reader.Seek (m_tables[kImports].offset);
    count = m_reader.ReadCount();

    for (i = 0; i < count && !m_reader.HasFailed(); i++)
    {
        Cc65Import  import;

        import.addressSize = m_reader.Read8();
        import.name        = m_reader.ReadVar();

        ReadIndexList (import.definitionLines);
        ReadIndexList (import.referenceLines);

        m_object.imports.push_back (std::move (import));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectReader::ReadExports
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectReader::ReadExports()
{
    uint32_t  count = 0;
    uint32_t  i     = 0;



    m_reader.Seek (m_tables[kExports].offset);
    count = m_reader.ReadCount();

    for (i = 0; i < count && !m_reader.HasFailed(); i++)
    {
        Cc65Symbol  symbol;

        ReadSymbol (symbol, false);
        m_object.exports.push_back (std::move (symbol));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectReader::ReadSymbol
//
//  An export and a debug symbol have the same fields in the same order. A debug
//  symbol also has its owner, and the index of its import or export.
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectReader::ReadSymbol (Cc65Symbol & symbol, bool isDebugSymbol)
{
    symbol.flags       = m_reader.ReadVar();
    symbol.addressSize = m_reader.Read8();

    if (isDebugSymbol)
    {
        symbol.owner = m_reader.ReadVar();
    }
    else
    {
        m_reader.ReadBytes (symbol.flags & Cc65Format::kSymbolCondesMask, symbol.condes);
    }

    symbol.name = m_reader.ReadVar();

    if ((symbol.flags & Cc65Format::kSymbolIsExpr) != 0)
    {
        symbol.expr = Cc65ExprCodec::Read (m_reader, m_object);
    }
    else
    {
        symbol.value = m_reader.Read32();
    }

    if ((symbol.flags & Cc65Format::kSymbolHasSize) != 0)
    {
        symbol.size = m_reader.ReadVar();
    }

    if (isDebugSymbol && (symbol.flags & Cc65Format::kSymbolIsImport) != 0)
    {
        symbol.importId = m_reader.ReadVar();
    }

    if (isDebugSymbol && (symbol.flags & Cc65Format::kSymbolIsExport) != 0)
    {
        symbol.exportId = m_reader.ReadVar();
    }

    ReadIndexList (symbol.definitionLines);
    ReadIndexList (symbol.referenceLines);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectReader::ReadDebugSymbols
//
//  The assembler's symbols, then the C compiler's.
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectReader::ReadDebugSymbols()
{
    uint32_t  count   = 0;
    uint32_t  storage = 0;
    uint32_t  i       = 0;



    m_reader.Seek (m_tables[kDebugSymbols].offset);
    count = m_reader.ReadCount();

    for (i = 0; i < count && !m_reader.HasFailed(); i++)
    {
        Cc65Symbol  symbol;

        ReadSymbol (symbol, true);
        m_object.debugSymbols.push_back (std::move (symbol));
    }

    count = m_reader.ReadCount();

    for (i = 0; i < count && !m_reader.HasFailed(); i++)
    {
        Cc65HllSymbol  symbol;

        symbol.flags = m_reader.ReadVar();
        symbol.name  = m_reader.ReadVar();
        storage      = symbol.flags & Cc65Format::kHllStorageMask;

        if ((symbol.flags & Cc65Format::kHllHasSymbol) != 0)
        {
            symbol.symbol = m_reader.ReadVar();
        }

        if (storage == Cc65Format::kHllAuto || storage == Cc65Format::kHllRegister)
        {
            symbol.offset = m_reader.ReadVar();
        }

        symbol.type  = m_reader.ReadVar();
        symbol.scope = m_reader.ReadVar();

        m_object.hllSymbols.push_back (symbol);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectReader::ReadLineInfos
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectReader::ReadLineInfos()
{
    uint32_t  count = 0;
    uint32_t  i     = 0;



    m_reader.Seek (m_tables[kLineInfos].offset);
    count = m_reader.ReadCount();

    for (i = 0; i < count && !m_reader.HasFailed(); i++)
    {
        Cc65LineInfo  info;

        info.line   = m_reader.ReadVar();
        info.column = m_reader.ReadVar();
        info.file   = m_reader.ReadVar();
        info.type   = m_reader.ReadVar();

        ReadIndexList (info.spans);
        m_object.lineInfos.push_back (std::move (info));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectReader::ReadAssertions
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectReader::ReadAssertions()
{
    uint32_t  count = 0;
    uint32_t  i     = 0;



    m_reader.Seek (m_tables[kAssertions].offset);
    count = m_reader.ReadCount();

    for (i = 0; i < count && !m_reader.HasFailed(); i++)
    {
        Cc65Assertion  assertion;

        assertion.expr    = Cc65ExprCodec::Read (m_reader, m_object);
        assertion.action  = m_reader.ReadVar();
        assertion.message = m_reader.ReadVar();

        ReadIndexList (assertion.lineInfos);
        m_object.assertions.push_back (std::move (assertion));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectReader::ReadScopes
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectReader::ReadScopes()
{
    uint32_t  count = 0;
    uint32_t  i     = 0;



    m_reader.Seek (m_tables[kScopes].offset);
    count = m_reader.ReadCount();

    for (i = 0; i < count && !m_reader.HasFailed(); i++)
    {
        Cc65Scope  scope;

        scope.parent       = m_reader.ReadVar();
        scope.lexicalLevel = m_reader.ReadVar();
        scope.flags        = m_reader.ReadVar();
        scope.type         = m_reader.ReadVar();
        scope.name         = m_reader.ReadVar();

        if ((scope.flags & Cc65Format::kScopeHasSize) != 0)
        {
            scope.size = m_reader.ReadVar();
        }

        if ((scope.flags & Cc65Format::kScopeHasLabel) != 0)
        {
            scope.label = m_reader.ReadVar();
        }

        ReadIndexList (scope.spans);
        m_object.scopes.push_back (std::move (scope));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectReader::ReadSpans
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectReader::ReadSpans()
{
    uint32_t  count = 0;
    uint32_t  i     = 0;



    m_reader.Seek (m_tables[kSpans].offset);
    count = m_reader.ReadCount();

    for (i = 0; i < count && !m_reader.HasFailed(); i++)
    {
        Cc65Span  span;

        span.section = m_reader.ReadVar();
        span.offset  = m_reader.ReadVar();
        span.size    = m_reader.ReadVar();
        span.type    = m_reader.ReadVar();

        m_object.spans.push_back (span);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectReader::IsListValid
//
////////////////////////////////////////////////////////////////////////////////

bool Cc65ObjectReader::IsListValid (const std::vector<uint32_t> & list, size_t limit) const
{
    return std::ranges::all_of (list, [limit] (uint32_t index) { return index < limit; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectReader::IsSymbolValid
//
////////////////////////////////////////////////////////////////////////////////

bool Cc65ObjectReader::IsSymbolValid (const Cc65Symbol & symbol) const
{
    size_t  lines   = m_object.lineInfos.size();
    bool    isValid = symbol.name < m_object.strings.size();



    isValid = isValid && IsListValid (symbol.definitionLines, lines) && IsListValid (symbol.referenceLines, lines);

    return isValid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectReader::AreIndicesValid
//
//  Checks every index that one table has into another, so the linker can use
//  them without a check.
//
////////////////////////////////////////////////////////////////////////////////

bool Cc65ObjectReader::AreIndicesValid() const
{
    size_t  strings  = m_object.strings.size();
    size_t  lines    = m_object.lineInfos.size();
    size_t  spans    = m_object.spans.size();
    size_t  sections = m_object.sections.size();
    size_t  scopes   = m_object.scopes.size();
    size_t  symbols  = m_object.debugSymbols.size();
    bool    isValid  = !m_object.files.empty();



    for (const Cc65ExprNode & node : m_object.exprs)
    {
        isValid = isValid && (node.op != Cc65Format::kExprSymbol  || node.number < m_object.imports.size());
        isValid = isValid && (node.op != Cc65Format::kExprSection || node.number < sections);
    }

    for (const Cc65Option & option : m_object.options)
    {
        isValid = isValid && ((option.type & Cc65Format::kOptionArgumentMask) != Cc65Format::kOptionString || option.value < strings);
    }

    for (const Cc65SourceFile & file : m_object.files)
    {
        isValid = isValid && file.name < strings;
    }

    for (const Cc65Span & span : m_object.spans)
    {
        isValid = isValid && span.section < sections && span.type < std::max<size_t> (strings, 1);
    }

    for (const Cc65LineInfo & info : m_object.lineInfos)
    {
        isValid = isValid && info.file < m_object.files.size() && IsListValid (info.spans, spans);
    }

    for (const Cc65Section & section : m_object.sections)
    {
        isValid = isValid && section.name < strings;

        for (const Cc65Fragment & fragment : section.fragments)
        {
            isValid = isValid && IsListValid (fragment.lineInfos, lines);
        }
    }

    for (const Cc65Import & import : m_object.imports)
    {
        isValid = isValid && import.name < strings;
        isValid = isValid && IsListValid (import.definitionLines, lines) && IsListValid (import.referenceLines, lines);
    }

    for (const Cc65Symbol & symbol : m_object.exports)
    {
        //  An imported symbol's debug entry has a null expression. An export
        //  always has a value.
        isValid = isValid && IsSymbolValid (symbol);
        isValid = isValid && ((symbol.flags & Cc65Format::kSymbolIsExpr) == 0 || symbol.expr != Cc65ExprNode::kNone);
    }

    for (const Cc65Symbol & symbol : m_object.debugSymbols)
    {
        isValid = isValid && IsSymbolValid (symbol);
        isValid = isValid && ((symbol.flags & Cc65Format::kSymbolIsImport) == 0 || symbol.importId < m_object.imports.size());
        isValid = isValid && ((symbol.flags & Cc65Format::kSymbolIsExport) == 0 || symbol.exportId < m_object.exports.size());
        isValid = isValid && symbol.owner < ((symbol.flags & Cc65Format::kSymbolCheapLocal) != 0 ? symbols : scopes);
    }

    for (const Cc65HllSymbol & symbol : m_object.hllSymbols)
    {
        isValid = isValid && symbol.name < strings && symbol.type < strings && symbol.scope < scopes;
        isValid = isValid && ((symbol.flags & Cc65Format::kHllHasSymbol) == 0 || symbol.symbol < symbols);
    }

    for (const Cc65Assertion & assertion : m_object.assertions)
    {
        isValid = isValid && assertion.expr != Cc65ExprNode::kNone && assertion.message < strings;
        isValid = isValid && IsListValid (assertion.lineInfos, lines);
    }

    for (const Cc65Scope & scope : m_object.scopes)
    {
        isValid = isValid && scope.name < strings && scope.parent < scopes && IsListValid (scope.spans, spans);
        isValid = isValid && ((scope.flags & Cc65Format::kScopeHasLabel) == 0 || scope.label < symbols);
    }

    return isValid;
}
