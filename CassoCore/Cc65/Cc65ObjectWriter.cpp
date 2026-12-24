#include "Pch.h"

#include "Cc65/Cc65ObjectWriter.h"
#include "Cc65/Cc65ExprCodec.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectWriter::Cc65ObjectWriter
//
////////////////////////////////////////////////////////////////////////////////

Cc65ObjectWriter::Cc65ObjectWriter (const Cc65Object & object) :
    m_object (object)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectWriter::Write
//
//  The header is written first with empty table entries, and each table fills
//  in its entry.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> Cc65ObjectWriter::Write (const Cc65Object & object)
{
    Cc65ObjectWriter  writer (object);
    size_t            i = 0;



    writer.m_writer.Write32 (Cc65Format::kObjectMagic);
    writer.m_writer.Write16 (Cc65Format::kObjectVersion);
    writer.m_writer.Write16 (object.flags);

    for (i = 0; i < kTableCount; i++)
    {
        writer.m_writer.Write32 (0);
        writer.m_writer.Write32 (0);
    }

    writer.WriteTable (kOptions,      &Cc65ObjectWriter::WriteOptions);
    writer.WriteTable (kFiles,        &Cc65ObjectWriter::WriteFiles);
    writer.WriteTable (kSections,     &Cc65ObjectWriter::WriteSections);
    writer.WriteTable (kImports,      &Cc65ObjectWriter::WriteImports);
    writer.WriteTable (kExports,      &Cc65ObjectWriter::WriteExports);
    writer.WriteTable (kDebugSymbols, &Cc65ObjectWriter::WriteDebugSymbols);
    writer.WriteTable (kScopes,       &Cc65ObjectWriter::WriteScopes);
    writer.WriteTable (kLineInfos,    &Cc65ObjectWriter::WriteLineInfos);
    writer.WriteTable (kStrings,      &Cc65ObjectWriter::WriteStrings);
    writer.WriteTable (kAssertions,   &Cc65ObjectWriter::WriteAssertions);
    writer.WriteTable (kSpans,        &Cc65ObjectWriter::WriteSpans);

    return writer.m_writer.GetBytes();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectWriter::WriteTable
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectWriter::WriteTable (TableId id, void (Cc65ObjectWriter::* write) ())
{
    size_t  start = m_writer.GetPosition();
    size_t  entry = kTablesOffset + kTableEntry * (size_t) id;



    (this->*write) ();

    m_writer.Patch32 (entry,     (uint32_t) start);
    m_writer.Patch32 (entry + 4, (uint32_t) (m_writer.GetPosition() - start));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectWriter::WriteIndexList
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectWriter::WriteIndexList (const std::vector<uint32_t> & list)
{
    m_writer.WriteVar ((uint32_t) list.size());

    for (uint32_t index : list)
    {
        m_writer.WriteVar (index);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectWriter::WriteOptions
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectWriter::WriteOptions()
{
    m_writer.WriteVar ((uint32_t) m_object.options.size());

    for (const Cc65Option & option : m_object.options)
    {
        m_writer.Write8   (option.type);
        m_writer.WriteVar (option.value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectWriter::WriteFiles
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectWriter::WriteFiles()
{
    m_writer.WriteVar ((uint32_t) m_object.files.size());

    for (const Cc65SourceFile & file : m_object.files)
    {
        m_writer.WriteVar (file.name);
        m_writer.Write32  (file.modified);
        m_writer.WriteVar (file.size);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectWriter::WriteSections
//
//  Each section starts with the byte size of what follows it.
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectWriter::WriteSections()
{
    size_t  sizeAt = 0;



    m_writer.WriteVar ((uint32_t) m_object.sections.size());

    for (const Cc65Section & section : m_object.sections)
    {
        sizeAt = m_writer.GetPosition();

        m_writer.Write32  (0);
        m_writer.WriteVar (section.name);
        m_writer.WriteVar (section.flags);
        m_writer.WriteVar (section.size);
        m_writer.WriteVar (section.alignment);
        m_writer.Write8   (section.addressSize);
        m_writer.WriteVar ((uint32_t) section.fragments.size());

        for (const Cc65Fragment & fragment : section.fragments)
        {
            WriteFragment (fragment);
        }

        m_writer.Patch32 (sizeAt, (uint32_t) (m_writer.GetPosition() - sizeAt - sizeof (uint32_t)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectWriter::WriteFragment
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectWriter::WriteFragment (const Cc65Fragment & fragment)
{
    switch (fragment.type)
    {
    case Cc65Format::kFragmentExpr:
    case Cc65Format::kFragmentSignedExpr:
        m_writer.Write8 ((Byte) (fragment.type | fragment.exprBytes));
        Cc65ExprCodec::Write (m_writer, m_object, fragment.expr);
        break;

    case Cc65Format::kFragmentFill:
        m_writer.Write8   (fragment.type);
        m_writer.WriteVar (fragment.fillCount);
        break;

    default:
        m_writer.Write8     (Cc65Format::kFragmentLiteral);
        m_writer.WriteVar   ((uint32_t) fragment.bytes.size());
        m_writer.WriteBytes (fragment.bytes);
        break;
    }

    WriteIndexList (fragment.lineInfos);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectWriter::WriteImports
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectWriter::WriteImports()
{
    m_writer.WriteVar ((uint32_t) m_object.imports.size());

    for (const Cc65Import & import : m_object.imports)
    {
        m_writer.Write8   (import.addressSize);
        m_writer.WriteVar (import.name);

        WriteIndexList (import.definitionLines);
        WriteIndexList (import.referenceLines);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectWriter::WriteExports
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectWriter::WriteExports()
{
    m_writer.WriteVar ((uint32_t) m_object.exports.size());

    for (const Cc65Symbol & symbol : m_object.exports)
    {
        WriteSymbol (symbol, false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectWriter::WriteSymbol
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectWriter::WriteSymbol (const Cc65Symbol & symbol, bool isDebugSymbol)
{
    m_writer.WriteVar (symbol.flags);
    m_writer.Write8   (symbol.addressSize);

    if (isDebugSymbol)
    {
        m_writer.WriteVar (symbol.owner);
    }
    else
    {
        m_writer.WriteBytes (symbol.condes);
    }

    m_writer.WriteVar (symbol.name);

    if ((symbol.flags & Cc65Format::kSymbolIsExpr) != 0)
    {
        Cc65ExprCodec::Write (m_writer, m_object, symbol.expr);
    }
    else
    {
        m_writer.Write32 (symbol.value);
    }

    if ((symbol.flags & Cc65Format::kSymbolHasSize) != 0)
    {
        m_writer.WriteVar (symbol.size);
    }

    if (isDebugSymbol && (symbol.flags & Cc65Format::kSymbolIsImport) != 0)
    {
        m_writer.WriteVar (symbol.importId);
    }

    if (isDebugSymbol && (symbol.flags & Cc65Format::kSymbolIsExport) != 0)
    {
        m_writer.WriteVar (symbol.exportId);
    }

    WriteIndexList (symbol.definitionLines);
    WriteIndexList (symbol.referenceLines);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectWriter::WriteDebugSymbols
//
//  The assembler's symbols, then the C compiler's.
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectWriter::WriteDebugSymbols()
{
    uint32_t  storage = 0;



    m_writer.WriteVar ((uint32_t) m_object.debugSymbols.size());

    for (const Cc65Symbol & symbol : m_object.debugSymbols)
    {
        WriteSymbol (symbol, true);
    }

    m_writer.WriteVar ((uint32_t) m_object.hllSymbols.size());

    for (const Cc65HllSymbol & symbol : m_object.hllSymbols)
    {
        storage = symbol.flags & Cc65Format::kHllStorageMask;

        m_writer.WriteVar (symbol.flags);
        m_writer.WriteVar (symbol.name);

        if ((symbol.flags & Cc65Format::kHllHasSymbol) != 0)
        {
            m_writer.WriteVar (symbol.symbol);
        }

        if (storage == Cc65Format::kHllAuto || storage == Cc65Format::kHllRegister)
        {
            m_writer.WriteVar (symbol.offset);
        }

        m_writer.WriteVar (symbol.type);
        m_writer.WriteVar (symbol.scope);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectWriter::WriteScopes
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectWriter::WriteScopes()
{
    m_writer.WriteVar ((uint32_t) m_object.scopes.size());

    for (const Cc65Scope & scope : m_object.scopes)
    {
        m_writer.WriteVar (scope.parent);
        m_writer.WriteVar (scope.lexicalLevel);
        m_writer.WriteVar (scope.flags);
        m_writer.WriteVar (scope.type);
        m_writer.WriteVar (scope.name);

        if ((scope.flags & Cc65Format::kScopeHasSize) != 0)
        {
            m_writer.WriteVar (scope.size);
        }

        if ((scope.flags & Cc65Format::kScopeHasLabel) != 0)
        {
            m_writer.WriteVar (scope.label);
        }

        WriteIndexList (scope.spans);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectWriter::WriteLineInfos
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectWriter::WriteLineInfos()
{
    m_writer.WriteVar ((uint32_t) m_object.lineInfos.size());

    for (const Cc65LineInfo & info : m_object.lineInfos)
    {
        m_writer.WriteVar (info.line);
        m_writer.WriteVar (info.column);
        m_writer.WriteVar (info.file);
        m_writer.WriteVar (info.type);

        WriteIndexList (info.spans);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectWriter::WriteStrings
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectWriter::WriteStrings()
{
    m_writer.WriteVar ((uint32_t) m_object.strings.size());

    for (const std::string & text : m_object.strings)
    {
        m_writer.WriteString (text);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectWriter::WriteAssertions
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectWriter::WriteAssertions()
{
    m_writer.WriteVar ((uint32_t) m_object.assertions.size());

    for (const Cc65Assertion & assertion : m_object.assertions)
    {
        Cc65ExprCodec::Write (m_writer, m_object, assertion.expr);

        m_writer.WriteVar (assertion.action);
        m_writer.WriteVar (assertion.message);

        WriteIndexList (assertion.lineInfos);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectWriter::WriteSpans
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectWriter::WriteSpans()
{
    m_writer.WriteVar ((uint32_t) m_object.spans.size());

    for (const Cc65Span & span : m_object.spans)
    {
        m_writer.WriteVar (span.section);
        m_writer.WriteVar (span.offset);
        m_writer.WriteVar (span.size);
        m_writer.WriteVar (span.type);
    }
}
