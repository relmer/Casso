#include "Pch.h"

#include "Ca65ObjectBuilder.h"
#include "Ca65Context.h"
#include "AssemblerTypes.h"
#include "Cc65/Cc65ObjectWriter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::Ca65ObjectBuilder
//
////////////////////////////////////////////////////////////////////////////////

Ca65ObjectBuilder::Ca65ObjectBuilder (Ca65Context & context) :
    m_context (context),
    m_checks  (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::Build
//
//  The imports are first, because an expression has the index of each import
//  it uses.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ObjectBuilder::Build (AssemblyResult & result)
{
    //  ca65 has the empty string first in every object file.
    m_object.AddString ("");

    m_context.lineInfos.EndAll();

    m_checks.CheckSymbols();
    m_checks.ResolveSizes();
    m_checks.CheckGuesses();
    m_checks.CheckUses();

    AddOptions();
    AddFiles();
    AddImports();
    AddSections (result);
    AddExports();
    AddAssertions();

    if (m_context.hasDebugInfo)
    {
        m_object.flags |= Cc65Format::kFlagDebugInfo;

        AddLineSpans();
        IndexDebugSymbols();
        AddScopes();
        AddDebugSymbols();
    }

    if (m_context.options.generateListing)
    {
        result.listingRows = m_context.listing.Format();
    }

    result.bytes          = Cc65ObjectWriter::Write (m_object);
    result.startAddress   = 0;
    result.endAddress     = 0;
    result.outputFileName = m_context.options.outputFileName;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::AddOptions
//
//  The program that wrote the object, and when.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ObjectBuilder::AddOptions()
{
    constexpr Byte  kTranslator = Cc65Format::kOptionString | 2;
    constexpr Byte  kDateTime   = Cc65Format::kOptionNumber | 0;
    uint32_t        time        = m_context.options.ca65.assemblyTime;



    m_object.options.push_back ({ kTranslator, m_object.AddString ("CassoCli ca65") });

    if (time != 0)
    {
        m_object.options.push_back ({ kDateTime, time });
    }

    for (const Ca65Context::FileOption & option : m_context.fileOptions)
    {
        m_object.options.push_back ({ option.type, m_object.AddString (option.text) });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::AddFiles
//
//  The main source is the first file. The others are in the order they were
//  included.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ObjectBuilder::AddFiles()
{
    uint32_t  index = GetFile ({});



    m_object.files[index].modified = m_context.options.ca65.sourceTime;
    m_object.files[index].size     = m_context.options.ca65.sourceSize;

    for (const Ca65Context::IncludedFile & file : m_context.files)
    {
        index = GetFile (file.name);

        m_object.files[index].modified = file.modified;
        m_object.files[index].size     = file.size;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::GetFile
//
//  An empty name is the main source.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Ca65ObjectBuilder::GetFile (const std::string & name)
{
    std::map<std::string, uint32_t>::const_iterator  found = m_files.find (name);
    Cc65SourceFile                                   file;
    uint32_t                                         index = 0;



    if (found != m_files.end())
    {
        index = found->second;
    }
    else
    {
        index = (uint32_t) m_object.files.size();

        file.name = m_object.AddString (name.empty() ? m_context.options.ca65.sourceName : Ca65SourceLines::GetFileName (name));

        m_object.files.push_back (file);
        m_files[name] = index;
    }

    return index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::GetLineInfo
//
//  One entry for each line that an object table refers to. `info` is an index
//  in Ca65LineInfos. A line that is not in a file is line zero of the main
//  source.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Ca65ObjectBuilder::GetLineInfo (int info)
{
    const Ca65LineInfos::Info                & source  = m_context.lineInfos.GetInfos()[(size_t) info];
    bool                                       hasLine = source.line >= 0;
    std::map<int, uint32_t>::const_iterator    found   = m_lineInfos.find (info);
    Cc65LineInfo                               added;
    uint32_t                                   index   = 0;



    if (found != m_lineInfos.end())
    {
        return found->second;
    }

    index      = (uint32_t) m_object.lineInfos.size();
    added.type = source.type;
    added.file = GetFile (hasLine ? m_context.lines.Get (source.line).file : std::string());

    if (hasLine)
    {
        added.line   = (uint32_t) m_context.lines.Get (source.line).number;
        added.column = source.column;
    }

    m_object.lineInfos.push_back (added);
    m_lineInfos[info] = index;

    return index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::AddLines
//
//  `set` is one from Ca65LineInfos, or -1.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ObjectBuilder::AddLines (std::vector<uint32_t> & lines, int set)
{
    if (set < 0)
    {
        return;
    }

    for (int info : m_context.lineInfos.GetSet (set))
    {
        lines.push_back (GetLineInfo (info));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::GetAddressSize
//
////////////////////////////////////////////////////////////////////////////////

Byte Ca65ObjectBuilder::GetAddressSize (Ca65AddressSize size)
{
    Byte  result = Cc65Format::kAddressAbsolute;



    switch (size)
    {
    case Ca65AddressSize::ZeroPage:  result = Cc65Format::kAddressZeroPage;  break;
    case Ca65AddressSize::Far:       result = Cc65Format::kAddressFar;       break;
    case Ca65AddressSize::Long:      result = Cc65Format::kAddressLong;      break;
    default:                         break;
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::AddSections
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ObjectBuilder::AddSections (AssemblyResult & result)
{
    int  count = m_context.segments.GetCount();
    int  index = 0;



    m_object.sections.resize ((size_t) count + 1);

    for (index = 0; index < count; index++)
    {
        const Ca65Segments::Segment  & segment = m_context.segments.Get (index);
        Cc65Section                  & section = m_object.sections[Ca65Segments::GetSection (index)];

        section.name        = m_object.AddString (segment.name);
        section.size        = segment.size;
        section.alignment   = segment.alignment;
        section.addressSize = GetAddressSize (segment.addressSize);

        for (const Ca65Fragment & fragment : segment.fragments)
        {
            AddFragment (section, fragment);
        }

        if (!segment.fragments.empty() && segment.fragments.front().originAddress.has_value())
        {
            result.segmentOrigins[segment.name] = *segment.fragments.front().originAddress;
        }
    }

    m_object.sections[Ca65Segments::kStandardCount].name = m_object.AddString (kNullSegment);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::AddFragment
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ObjectBuilder::AddFragment (Cc65Section & section, const Ca65Fragment & fragment)
{
    constexpr uint32_t  kBitsPerByte = 8;
    Cc65Fragment        added;
    Ca65ExprSummary     summary;
    std::vector<Byte>   bytes;
    uint32_t            i            = 0;



    AddLines (added.lineInfos, fragment.lineSet);

    if (fragment.isFill)
    {
        added.type      = Cc65Format::kFragmentFill;
        added.fillCount = fragment.size;

        section.fragments.push_back (std::move (added));
        ListUnknown (fragment, 'x');
    }
    else if (fragment.expr == nullptr)
    {
        AddLiteral (section, fragment.bytes, added.lineInfos);
        ListBytes (fragment, fragment.bytes);
    }
    else
    {
        summary = m_context.analyzer.Analyze (*fragment.expr);

        ReportFaults (fragment.position, summary);
        m_checks.CheckValue (fragment, summary, summary.IsConstant() ? summary.value : 0);

        if (summary.IsConstant())
        {
            for (i = 0; i < fragment.size; i++)
            {
                bytes.push_back ((Byte) ((uint32_t) summary.value >> (i * kBitsPerByte)));
            }

            AddLiteral (section, bytes, added.lineInfos);
            ListBytes (fragment, bytes);
        }
        else
        {
            added.type      = fragment.isSigned ? Cc65Format::kFragmentSignedExpr : Cc65Format::kFragmentExpr;
            added.exprBytes = (Byte) fragment.size;
            added.expr      = AddExpr (*fragment.expr, 0);

            section.fragments.push_back (std::move (added));
            ListUnknown (fragment, 'r');
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::ListBytes
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ObjectBuilder::ListBytes (const Ca65Fragment & fragment, std::span<const Byte> bytes)
{
    std::string  cells;



    if (fragment.listingRow < 0)
    {
        return;
    }

    for (Byte value : bytes)
    {
        cells += std::format ("{:02X}", value);
    }

    m_context.listing.AddCells (fragment.listingRow, fragment.order, cells);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::ListUnknown
//
//  ca65 lists `xx` for a filled byte and `rr` for one the linker sets.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ObjectBuilder::ListUnknown (const Ca65Fragment & fragment, char mark)
{
    constexpr size_t  kCellSize = 2;



    if (fragment.listingRow >= 0)
    {
        m_context.listing.AddCells (fragment.listingRow, fragment.order, std::string (fragment.size * kCellSize, mark));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::AddLiteral
//
//  Bytes from the same lines are one fragment.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ObjectBuilder::AddLiteral (Cc65Section & section, std::span<const Byte> bytes, const std::vector<uint32_t> & lineInfos)
{
    bool  canMerge = !section.fragments.empty() &&
                     section.fragments.back().type == Cc65Format::kFragmentLiteral &&
                     section.fragments.back().lineInfos == lineInfos;



    if (!canMerge)
    {
        section.fragments.emplace_back();
        section.fragments.back().lineInfos = lineInfos;
    }

    section.fragments.back().bytes.insert (section.fragments.back().bytes.end(), bytes.begin(), bytes.end());
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::ReportFaults
//
//  A circular definition has been reported already.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ObjectBuilder::ReportFaults (const Ca65Position & position, const Ca65ExprSummary & summary)
{
    if (summary.isTooDeep)
    {
        m_context.diagnostics.AddError (position, "The expression is nested too deeply");
    }
    else if (summary.dividesByZero)
    {
        m_context.diagnostics.AddError (position, "Division by zero");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::AddImports
//
//  An import that nothing refers to is left out, unless it is forced.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ObjectBuilder::AddImports()
{
    for (const Ca65Symbol & symbol : m_context.symbols.GetSymbols())
    {
        Cc65Import  import;

        if (!symbol.isImported || symbol.definition != nullptr || (!symbol.isReferenced && !symbol.isForced))
        {
            continue;
        }

        import.addressSize = GetAddressSize (symbol.addressSize);
        import.name        = m_object.AddString (symbol.name);

        AddSymbolLines (symbol, import.definitionLines, import.referenceLines);

        m_imports[&symbol] = (uint32_t) m_object.imports.size();
        m_object.imports.push_back (std::move (import));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::AddExports
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ObjectBuilder::AddExports()
{
    constexpr int  kTypeShift = 5;
    size_t         type       = 0;



    for (const Ca65Symbol & symbol : m_context.symbols.GetSymbols())
    {
        Cc65Symbol       added;
        Ca65ExprSummary  summary;

        if (!symbol.isExported || !symbol.isDefined || symbol.definition != nullptr)
        {
            continue;
        }

        summary = m_context.analyzer.Analyze (*symbol.value);
        ReportFaults (symbol.definedAt, summary);

        added.flags = Cc65Format::kSymbolIsExport;
        FillSymbol (symbol, added);

        if (symbol.exportSize != Ca65AddressSize::Unknown)
        {
            added.addressSize = GetAddressSize (symbol.exportSize);
        }

        for (type = 0; type < Ca65Symbol::kCondesTypes; type++)
        {
            if (symbol.condes[type] != 0)
            {
                added.condes.push_back ((Byte) ((type << kTypeShift) | (symbol.condes[type] - 1)));
                added.flags++;
            }
        }

        m_exports[&symbol] = (uint32_t) m_object.exports.size();
        m_object.exports.push_back (std::move (added));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::FillSymbol
//
//  What an export and a debug symbol have in common. An import has no value
//  here, and ca65 writes that as an empty expression. A symbol set with .set
//  has its last value.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ObjectBuilder::FillSymbol (const Ca65Symbol & symbol, Cc65Symbol & added)
{
    const Ca65Expr::Ptr  & value    = symbol.isVariable && symbol.variableValue != nullptr ? symbol.variableValue : symbol.value;
    bool                   isMember = symbol.scope != nullptr && symbol.scope->kind == Ca65ScopeKind::Struct;
    Ca65ExprSummary        summary;



    added.flags       |= symbol.isLabel ? Cc65Format::kSymbolIsLabel : 0;
    added.addressSize  = GetAddressSize (symbol.addressSize);
    added.name         = m_object.AddString (symbol.name);

    if (symbol.isImported || value == nullptr)
    {
        added.flags |= Cc65Format::kSymbolIsExpr;
    }
    else
    {
        summary = m_context.analyzer.Analyze (*value);

        if (summary.IsConstant())
        {
            added.value = (uint32_t) summary.value;
        }
        else
        {
            added.flags |= Cc65Format::kSymbolIsExpr;
            added.expr   = AddExpr (*value, 0);
        }
    }

    if (symbol.byteSize.has_value() && (symbol.isLabel || isMember))
    {
        added.flags |= Cc65Format::kSymbolHasSize;
        added.size   = (uint32_t) *symbol.byteSize;
    }

    AddSymbolLines (symbol, added.definitionLines, added.referenceLines);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::AddSymbolLines
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ObjectBuilder::AddSymbolLines (const Ca65Symbol & symbol, std::vector<uint32_t> & definitions, std::vector<uint32_t> & references)
{
    for (int set : symbol.definitionLines)
    {
        AddLines (definitions, set);
    }

    for (const Ca65Position & reference : symbol.references)
    {
        AddLines (references, reference.lineSet);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::AddAssertions
//
//  Every assertion is written for the linker, as ca65 does. One with a
//  constant condition is checked here too, unless its action is for the
//  linker alone.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ObjectBuilder::AddAssertions()
{
    constexpr uint32_t  kWarning    = 0;
    constexpr uint32_t  kError      = 1;
    constexpr uint32_t  kLinkerOnly = 2;    // added to either of the others



    for (const Ca65Context::Assertion & assertion : m_context.assertions)
    {
        Ca65ExprSummary  summary = m_context.analyzer.Analyze (*assertion.expr);
        Cc65Assertion    added;

        ReportFaults (assertion.position, summary);

        added.expr    = AddExpr (*assertion.expr, 0);
        added.action  = (assertion.isError ? kError : kWarning) + (assertion.isLinkerOnly ? kLinkerOnly : 0);
        added.message = m_object.AddString (assertion.linkerMessage);
        AddLines (added.lineInfos, assertion.position.lineSet);

        m_object.assertions.push_back (std::move (added));

        if (!summary.IsConstant() || assertion.isLinkerOnly || summary.value != 0)
        {
            continue;
        }

        if (assertion.isError)
        {
            m_context.diagnostics.AddError (assertion.position, assertion.message);
        }
        else
        {
            m_context.diagnostics.AddWarning (assertion.position, assertion.message, 0);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::AddLiteralExpr
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65ObjectBuilder::AddLiteralExpr (int32_t value)
{
    Cc65ExprNode  node;



    node.op    = Cc65Format::kExprLiteral;
    node.value = value;

    return m_object.AddExpr (node);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::AddLinearExpr
//
//  A number plus a multiple of each section and import.
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65ObjectBuilder::AddLinearExpr (const Ca65ExprSummary & summary)
{
    int32_t  sum = AddLiteralExpr (summary.value);



    for (const std::pair<const int, int> & segment : summary.segments)
    {
        Cc65ExprNode  leaf;

        leaf.op     = Cc65Format::kExprSection;
        leaf.number = Ca65Segments::GetSection (segment.first);
        sum         = AddNode (GetExprOp (Ca65ExprOp::Add), sum, AddNode (GetExprOp (Ca65ExprOp::Multiply), m_object.AddExpr (leaf), AddLiteralExpr (segment.second)));
    }

    for (const std::pair<const Ca65Symbol * const, int> & symbol : summary.symbols)
    {
        Cc65ExprNode  leaf;

        leaf.op     = Cc65Format::kExprSymbol;
        leaf.number = m_imports.at (symbol.first);
        sum         = AddNode (GetExprOp (Ca65ExprOp::Add), sum, AddNode (GetExprOp (Ca65ExprOp::Multiply), m_object.AddExpr (leaf), AddLiteralExpr (symbol.second)));
    }

    return sum;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::AddNode
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65ObjectBuilder::AddNode (Byte op, int32_t left, int32_t right)
{
    Cc65ExprNode  node;



    node.op    = op;
    node.left  = left;
    node.right = right;

    return m_object.AddExpr (node);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::GetExprOp
//
//  The binary operators have the same order in both lists.
//
////////////////////////////////////////////////////////////////////////////////

Byte Ca65ObjectBuilder::GetExprOp (Ca65ExprOp op)
{
    static const std::map<Ca65ExprOp, Byte>  s_kUnary =
    {
        { Ca65ExprOp::Negate,  (Byte) 0x41 },
        { Ca65ExprOp::Not,     (Byte) 0x42 },
        { Ca65ExprOp::Swap,    (Byte) 0x43 },
        { Ca65ExprOp::BoolNot, (Byte) 0x44 },
        { Ca65ExprOp::Bank,    (Byte) 0x45 },
        { Ca65ExprOp::Byte0,   (Byte) 0x48 },
        { Ca65ExprOp::Byte1,   (Byte) 0x49 },
        { Ca65ExprOp::Byte2,   (Byte) 0x4A },
        { Ca65ExprOp::Word0,   (Byte) 0x4C },
        { Ca65ExprOp::Word1,   (Byte) 0x4D },
    };
    constexpr Byte                                     kFirstBinary = 0x01;
    std::map<Ca65ExprOp, Byte>::const_iterator         found        = s_kUnary.find (op);



    return found != s_kUnary.end() ? found->second
                                   : (Byte) (kFirstBinary + ((int) op - (int) Ca65ExprOp::Add));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ObjectBuilder::AddExpr
//
//  A part that is constant is one literal. A reference to a symbol of this
//  source is replaced by the symbol's value, so only imports and sections are
//  left for the linker. A part nested past the limit is added as a sum.
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65ObjectBuilder::AddExpr (const Ca65Expr & expr, int depth)
{
    Ca65ExprSummary  summary = m_context.analyzer.Analyze (expr);
    Cc65ExprNode     leaf;
    Ca65Expr::Ptr    label;
    int32_t          left    = Cc65ExprNode::kNone;
    int32_t          right   = Cc65ExprNode::kNone;
    int32_t          index   = Cc65ExprNode::kNone;



    if (depth > Ca65Expr::kMaxDepth && summary.isLinear)
    {
        index = AddLinearExpr (summary);
    }
    else if (summary.IsConstant() || depth > Ca65Expr::kMaxDepth || summary.circular != nullptr)
    {
        index = AddLiteralExpr (summary.IsConstant() ? summary.value : 0);
    }
    else if (expr.op == Ca65ExprOp::Symbol)
    {
        const Ca65Symbol  & symbol = expr.symbol->Resolve();

        if (m_imports.contains (&symbol))
        {
            leaf.op     = Cc65Format::kExprSymbol;
            leaf.number = m_imports.at (&symbol);
            index       = m_object.AddExpr (leaf);
        }
        else
        {
            index = symbol.value != nullptr ? AddExpr (*symbol.value, depth + 1) : AddLiteralExpr (0);
        }
    }
    else if (expr.op == Ca65ExprOp::Segment)
    {
        leaf.op     = Cc65Format::kExprSection;
        leaf.number = Ca65Segments::GetSection (expr.value);
        index       = m_object.AddExpr (leaf);
    }
    else if (expr.op == Ca65ExprOp::UnnamedLabel)
    {
        label = m_context.labels.Resolve (expr.value);
        index = label != nullptr ? AddExpr (*label, depth + 1) : AddLiteralExpr (0);
    }
    else
    {
        left  = AddExpr (*expr.left, depth + 1);
        right = expr.right != nullptr ? AddExpr (*expr.right, depth + 1) : Cc65ExprNode::kNone;
        index = AddNode (GetExprOp (expr.op), left, right);
    }

    return index;
}
