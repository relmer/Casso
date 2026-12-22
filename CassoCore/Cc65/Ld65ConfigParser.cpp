#include "Pch.h"

#include "Cc65/Ld65ConfigParser.h"
#include "Cc65/Cc65ExprOp.h"
#include "Cc65/Ld65Report.h"
#include "Utils.h"



static constexpr uint32_t  kDefaultStartAddress = 0x200;
static constexpr uint32_t  kMaxAlignment        = 0x10000;
static constexpr uint32_t  kMaxSegmentAddress   = 0x1000000;
static constexpr uint32_t  kMaxStartAddress     = 0xFFFFFF;
static constexpr uint32_t  kMaxByte             = 0xFF;
static constexpr size_t    kMaxOperators        = 200;





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::TryParse
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65ConfigParser::TryParse (const std::string & text, const Settings & settings, Ld65Config & config, Ld65Report & report)
{
    Ld65ConfigParser  parser (text, settings, config, report);



    parser.Parse();

    config.startAddress = parser.m_startAddress;

    return !parser.m_hasFailed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::Ld65ConfigParser
//
////////////////////////////////////////////////////////////////////////////////

Ld65ConfigParser::Ld65ConfigParser (const std::string & text, const Settings & settings, Ld65Config & config, Ld65Report & report) :
    m_settings     (settings),
    m_config       (config),
    m_report       (report),
    m_scanner      (text, settings.outputFile),
    m_constants    (settings.constants),
    m_startAddress (settings.hasStartAddress ? settings.startAddress : kDefaultStartAddress)
{
    Cc65SourceFile  file;



    file.name             = config.module.AddString (settings.title);
    config.module.title   = settings.title;

    config.module.files.push_back (file);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::Parse
//
//  Blocks until the end of the text. A block can be repeated.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::Parse()
{
    static constexpr const char *  kBlocks[] = { "MEMORY", "FILES", "SEGMENTS", "FORMATS", "FEATURES", "SYMBOLS" };



    Next();

    do
    {
        std::string  block = ReadKeyword (kBlocks);

        Expect     ('{');
        ParseBlock (block);
        Expect     ('}');
    }
    while (m_token.kind != Ld65ConfigToken::Kind::End);

    if (!m_hasFailed && m_config.areas.empty())
    {
        Fail ("The configuration has no memory areas");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ParseBlock
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::ParseBlock (const std::string & block)
{
    bool  needsAreas = block == "FILES" || block == "SEGMENTS";



    if (needsAreas && m_config.areas.empty())
    {
        Fail (block + " must be after MEMORY");
    }
    else if (block == "MEMORY")
    {
        ParseEntries ([this] { ParseMemoryArea(); });
    }
    else if (block == "FILES")
    {
        ParseEntries ([this] { ParseFile(); });
    }
    else if (block == "SEGMENTS")
    {
        ParseEntries ([this] { ParseSegment(); });
    }
    else if (block == "FORMATS")
    {
        ParseEntries ([this] { ParseFormat(); });
    }
    else if (block == "FEATURES")
    {
        ParseEntries ([this] { ParseFeature(); });
    }
    else if (block == "SYMBOLS")
    {
        ParseEntries ([this] { ParseSymbol(); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ParseEntries
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::ParseEntries (const std::function<void()> & parseEntry)
{
    while (m_token.kind == Ld65ConfigToken::Kind::Name || m_token.kind == Ld65ConfigToken::Kind::Text)
    {
        parseEntry();
        Expect (';');
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ParseMemoryArea
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::ParseMemoryArea()
{
    Ld65MemoryArea  area;
    bool            hasFile = false;



    area.lines = AddLine (m_token.line);
    area.name  = ReadName ("a memory area");

    for (const Ld65MemoryArea & other : m_config.areas)
    {
        if (other.name == area.name)
        {
            Fail (std::format ("The memory area \"{}\" is defined twice", area.name));
        }
    }

    ReadAttributes ([&] (const std::string & attribute) { ParseMemoryValue (area, attribute); });

    Require (area.name, "START");
    Require (area.name, "SIZE");

    hasFile = m_attributes.contains ("FILE");

    if (!hasFile)
    {
        area.file = GetFile (m_settings.outputFile);
    }

    m_config.areas.push_back (std::move (area));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ParseMemoryValue
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::ParseMemoryValue (Ld65MemoryArea & area, const std::string & attribute)
{
    static constexpr const char *  kTypes[] = { "RO", "RW" };



    if (attribute == "START")
    {
        area.start = ReadExpr();
    }
    else if (attribute == "SIZE")
    {
        area.size = ReadExpr();
    }
    else if (attribute == "BANK")
    {
        area.bank = ReadExpr();
    }
    else if (attribute == "TYPE")
    {
        area.isReadOnly = ReadKeyword (kTypes) == "RO";
    }
    else if (attribute == "FILE")
    {
        area.file = GetFile (ReadText());
    }
    else if (attribute == "DEFINE")
    {
        area.isDefined = ReadBoolean();
    }
    else if (attribute == "FILL")
    {
        area.isFilled = ReadBoolean();
    }
    else if (attribute == "FILLVAL")
    {
        area.fillValue = (Byte) ReadConstant (0, kMaxByte);
    }
    else
    {
        Fail (std::format ("Unknown attribute \"{}\" of a memory area", attribute));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ParseFile
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::ParseFile()
{
    std::string  path = ReadText();



    if (std::ranges::find (m_config.files, path) == m_config.files.end())
    {
        Fail (std::format ("No memory area writes to the file \"{}\"", path));
    }

    ReadAttributes ([&] (const std::string & attribute)
    {
        if (attribute != "FORMAT")
        {
            Fail (std::format ("Unknown attribute \"{}\" of a file", attribute));
        }

        ReadFormat();
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ReadFormat
//
//  Casso writes cc65's bin format only.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::ReadFormat()
{
    static constexpr const char *  kFormats[] = { "BIN", "BINARY", "O65", "ATARI" };
    std::string                    format     = ReadKeyword (kFormats);



    if (format == "O65" || format == "ATARI")
    {
        Fail (std::format ("The output format \"{}\" is not supported", format == "O65" ? "o65" : "atari"), "Casso writes only the bin format.");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ParseSegment
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::ParseSegment()
{
    Ld65SegmentPlacement  segment;



    segment.lines = AddLine (m_token.line);
    segment.name  = ReadName ("a segment");

    for (const Ld65SegmentPlacement & other : m_config.segments)
    {
        if (other.name == segment.name)
        {
            Fail (std::format ("The segment \"{}\" is defined twice", segment.name));
        }
    }

    ReadAttributes ([&] (const std::string & attribute) { ParseSegmentValue (segment, attribute); });

    Require (segment.name, "LOAD");

    if (!m_hasFailed)
    {
        CheckSegment (segment, m_attributes.contains ("RUN"));
    }

    m_config.segments.push_back (std::move (segment));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ParseSegmentValue
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::ParseSegmentValue (Ld65SegmentPlacement & segment, const std::string & attribute)
{
    static constexpr const char  * kTypes[] = { "RO", "RW", "BSS", "ZP", "OVERWRITE" };
    size_t                         type     = 0;
    std::string                    keyword;



    if (attribute == "LOAD")
    {
        segment.loadArea = ReadArea();
    }
    else if (attribute == "RUN")
    {
        segment.runArea = ReadArea();
    }
    else if (attribute == "TYPE")
    {
        keyword      = ReadKeyword (kTypes);
        type         = (size_t) (std::ranges::find (kTypes, keyword) - std::begin (kTypes));
        segment.type = m_hasFailed ? Ld65SegmentType::ReadWrite : (Ld65SegmentType) type;
    }
    else if (attribute == "ALIGN")
    {
        segment.align    = ReadConstant (1, kMaxAlignment);
        segment.hasAlign = true;
    }
    else if (attribute == "ALIGN_LOAD")
    {
        segment.loadAlign    = ReadConstant (1, kMaxAlignment);
        segment.hasLoadAlign = true;
    }
    else if (attribute == "START")
    {
        segment.address  = ReadConstant (0, kMaxSegmentAddress);
        segment.hasStart = true;
    }
    else if (attribute == "OFFSET")
    {
        segment.address   = ReadConstant (0, kMaxSegmentAddress);
        segment.hasOffset = true;
    }
    else if (attribute == "DEFINE")
    {
        segment.isDefined = ReadBoolean();
    }
    else if (attribute == "OPTIONAL")
    {
        segment.isOptional = ReadBoolean();
    }
    else if (attribute == "FILLVAL")
    {
        segment.fillValue    = (Byte) ReadConstant (0, kMaxByte);
        segment.hasFillValue = true;
    }
    else
    {
        Fail (std::format ("Unknown attribute \"{}\" of a segment", attribute));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::CheckSegment
//
//  The attributes together. The run area is the load area unless it is given.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::CheckSegment (Ld65SegmentPlacement & segment, bool hasRunArea)
{
    int                       positions = segment.hasAlign + segment.hasStart + segment.hasOffset;
    std::vector<std::string>  place     = { DescribeLine (m_config.module.lineInfos[segment.lines[0]].line) };



    segment.runArea = hasRunArea ? segment.runArea : segment.loadArea;

    if (positions > 1)
    {
        Fail (std::format ("The segment \"{}\" has more than one of ALIGN, START and OFFSET", segment.name));
    }

    if (m_config.areas[segment.runArea].isReadOnly && !segment.IsReadOnly())
    {
        Fail (std::format ("The segment \"{}\" is writable, and its memory area \"{}\" is read-only",
                           segment.name, m_config.areas[segment.runArea].name));
    }

    if (!m_hasFailed && segment.hasLoadAlign && segment.loadArea == segment.runArea)
    {
        m_report.AddWarning (std::format ("ALIGN_LOAD of the segment \"{}\" has no effect, since it loads where it runs", segment.name), place);
        segment.hasLoadAlign = false;
    }

    if (!m_hasFailed && segment.IsBss() && segment.loadArea != segment.runArea)
    {
        m_report.AddWarning (std::format ("The segment \"{}\" has no data to load, and it has separate LOAD and RUN areas", segment.name), place);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ParseFormat
//
//  Settings of cc65's other output formats are not read.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::ParseFormat()
{
    ReadFormat();

    ReadAttributes ([this] (const std::string & attribute)
    {
        Fail (std::format ("Unknown attribute \"{}\" of the bin format", attribute));
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ParseFeature
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::ParseFeature()
{
    static constexpr const char *  kFeatures[] = { "CONDES", "STARTADDRESS" };
    std::string                    feature     = ReadKeyword (kFeatures);



    if (feature == "CONDES")
    {
        ParseCondes();
    }
    else if (feature == "STARTADDRESS")
    {
        ParseStartAddress();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ParseCondes
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::ParseCondes()
{
    static constexpr const char  * kOrders[] = { "INCREASING", "DECREASING" };
    Ld65CondesTable                table;
    size_t                         type      = 0;



    table.lines = AddLine (m_token.line);

    ReadAttributes ([&] (const std::string & attribute)
    {
        if (attribute == "SEGMENT")
        {
            table.segment = ReadName ("a segment");
        }
        else if (attribute == "LABEL")
        {
            table.label = ReadName ("a symbol");
        }
        else if (attribute == "COUNT")
        {
            table.countLabel = ReadName ("a symbol");
        }
        else if (attribute == "IMPORT")
        {
            table.import = ReadName ("a symbol");
        }
        else if (attribute == "ORDER")
        {
            table.isDecreasing = ReadKeyword (kOrders) == "DECREASING";
        }
        else if (attribute == "TYPE")
        {
            ParseCondesType (type);
        }
        else
        {
            Fail (std::format ("Unknown attribute \"{}\" of CONDES", attribute));
        }
    });

    Require ("CONDES", "SEGMENT");
    Require ("CONDES", "LABEL");
    Require ("CONDES", "TYPE");

    if (!m_hasFailed && !m_config.condes[type].segment.empty())
    {
        Fail ("Two CONDES entries have the same type");
    }

    if (!m_hasFailed)
    {
        m_config.condes[type] = std::move (table);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ParseCondesType
//
//  A table's title or its number.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::ParseCondesType (size_t & type)
{
    static constexpr const char  * kTypes[] = { "CONSTRUCTOR", "DESTRUCTOR", "INTERRUPTOR" };
    std::string                    keyword;



    if (m_token.kind == Ld65ConfigToken::Kind::Number)
    {
        type = ReadConstant (0, (uint32_t) Cc65Format::kCondesTypes - 1);
    }
    else
    {
        keyword = ReadKeyword (kTypes);
        type    = m_hasFailed ? 0 : (size_t) (std::ranges::find (kTypes, keyword) - std::begin (kTypes));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ParseStartAddress
//
//  The command line's start address is used instead when there is one.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::ParseStartAddress()
{
    ReadAttributes ([this] (const std::string & attribute)
    {
        uint32_t  address = 0;



        if (attribute != "DEFAULT")
        {
            Fail (std::format ("Unknown attribute \"{}\" of STARTADDRESS", attribute));
        }

        address = ReadConstant (0, kMaxStartAddress);

        if (!m_settings.hasStartAddress)
        {
            m_startAddress = address;
        }
    });

    Require ("STARTADDRESS", "DEFAULT");
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ParseSymbol
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::ParseSymbol()
{
    static constexpr const char  * kTypes[] = { "EXPORT", "IMPORT", "WEAK" };
    Ld65ConfigSymbol               symbol;
    std::string                    type;
    Value                          value;



    symbol.lines = AddLine (m_token.line);
    symbol.name  = ReadName ("a symbol");

    ReadAttributes ([&] (const std::string & attribute)
    {
        if (attribute == "TYPE")
        {
            type = ReadKeyword (kTypes);
        }
        else if (attribute == "VALUE")
        {
            m_operatorCount = 0;
            value           = ParseSum();
        }
        else if (attribute == "ADDRSIZE")
        {
            if (!TryParseAddressSize (ReadName ("an address size"), symbol.addressSize))
            {
                Fail ("Expected an address size: zeropage, absolute, far or long");
            }
        }
        else
        {
            Fail (std::format ("Unknown attribute \"{}\" of a symbol", attribute));
        }
    });

    Require (symbol.name, "TYPE");

    if (!m_hasFailed)
    {
        AddSymbol (type, symbol, m_attributes.contains ("VALUE"), value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::TryParseAddressSize
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65ConfigParser::TryParseAddressSize (const std::string & text, Byte & size)
{
    struct AddressSize
    {
        const char  * keyword;
        Byte          size;
    };

    static constexpr AddressSize  kSizes[] =
    {
        { "ABS",      Cc65Format::kAddressAbsolute },
        { "ABSOLUTE", Cc65Format::kAddressAbsolute },
        { "NEAR",     Cc65Format::kAddressAbsolute },
        { "ZP",       Cc65Format::kAddressZeroPage },
        { "ZEROPAGE", Cc65Format::kAddressZeroPage },
        { "DIRECT",   Cc65Format::kAddressZeroPage },
        { "FAR",      Cc65Format::kAddressFar      },
        { "LONG",     Cc65Format::kAddressLong     },
        { "DWORD",    Cc65Format::kAddressLong     },
    };
    std::string  keyword = Utils::ToUpperCase (text);
    bool         isFound = false;



    for (const AddressSize & entry : kSizes)
    {
        if (keyword == entry.keyword)
        {
            size    = entry.size;
            isFound = true;
        }
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::AddSymbol
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::AddSymbol (const std::string & type, Ld65ConfigSymbol & symbol, bool hasValue, const Value & value)
{
    Cc65Import  import;



    if (type == "IMPORT" && hasValue)
    {
        Fail (std::format ("The import \"{}\" can't have a VALUE", symbol.name));
    }
    else if (type == "IMPORT")
    {
        import.name           = m_config.module.AddString (symbol.name);
        import.addressSize    = symbol.addressSize;
        import.referenceLines = symbol.lines;

        m_config.module.imports.push_back (std::move (import));
    }
    else
    {
        Require (symbol.name, "VALUE");

        symbol.isWeak = type == "WEAK";
        symbol.expr   = AddNode (value);

        if (!symbol.isWeak && value.isConst)
        {
            m_constants.emplace (symbol.name, value.value);
        }

        if (!symbol.isWeak && !value.isConst)
        {
            m_pendingSymbols.push_back (m_config.symbols.size());
        }

        m_config.symbols.push_back (std::move (symbol));
        UpdateConstants();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ReadName
//
////////////////////////////////////////////////////////////////////////////////

std::string Ld65ConfigParser::ReadName (const char * what)
{
    std::string  name;



    if (m_token.kind == Ld65ConfigToken::Kind::Name)
    {
        name = m_token.text;
        Next();
    }
    else
    {
        Fail (std::format ("Expected {}", what));
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ReadKeyword
//
//  Upper case, or empty after an error. Case does not matter in the text.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ld65ConfigParser::ReadKeyword (std::span<const char * const> keywords)
{
    std::string  keyword = m_token.kind == Ld65ConfigToken::Kind::Name ? Utils::ToUpperCase (m_token.text) : std::string();
    std::string  list;
    bool         isFound = false;



    for (const char * candidate : keywords)
    {
        isFound = isFound || keyword == candidate;
        list   += (list.empty() ? "" : ", ") + std::string (candidate);
    }

    if (isFound)
    {
        Next();
    }
    else
    {
        Fail ("Expected one of " + list);
        keyword.clear();
    }

    return keyword;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ReadAttributes
//
//  The colon, then attribute and value pairs. The equals sign and the commas
//  are optional.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::ReadAttributes (const AttributeFn & readValue)
{
    std::string  attribute;



    m_attributes.clear();
    Expect (':');

    while (m_token.kind == Ld65ConfigToken::Kind::Name)
    {
        attribute = Utils::ToUpperCase (m_token.text);

        if (!m_attributes.insert (attribute).second)
        {
            Fail (std::format ("The attribute \"{}\" is given twice", attribute));
        }
        else
        {
            Next();
            Skip ('=');
            readValue (attribute);
            Skip (',');
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::Require
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::Require (const std::string & entry, const char * attribute)
{
    if (!m_attributes.contains (attribute))
    {
        Fail (std::format ("\"{}\" has no {} attribute", entry, attribute));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ReadText
//
////////////////////////////////////////////////////////////////////////////////

std::string Ld65ConfigParser::ReadText()
{
    std::string  text;



    if (m_token.kind == Ld65ConfigToken::Kind::Text)
    {
        text = m_token.text;
        Next();
    }
    else
    {
        Fail ("Expected a file in quotes, or %O");
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ReadBoolean
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65ConfigParser::ReadBoolean()
{
    static constexpr const char  * kWords[] = { "YES", "NO", "TRUE", "FALSE" };
    std::string                    word;
    bool                           value    = false;



    if (m_token.kind == Ld65ConfigToken::Kind::Number)
    {
        value = m_token.value != 0;
        Next();
    }
    else
    {
        word  = ReadKeyword (kWords);
        value = word == "YES" || word == "TRUE";
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ReadExpr
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ld65ConfigParser::ReadExpr()
{
    m_operatorCount = 0;

    return AddNode (ParseSum());
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ReadConstant
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Ld65ConfigParser::ReadConstant (uint32_t lowest, uint32_t highest)
{
    Value  value;



    m_operatorCount = 0;
    value           = ParseSum();

    if (!value.isConst)
    {
        Fail ("Expected a constant");
    }
    else if ((uint32_t) value.value < lowest || (uint32_t) value.value > highest)
    {
        Fail (std::format ("The value must be from ${:X} to ${:X}", lowest, highest));
    }

    return m_hasFailed ? lowest : (uint32_t) value.value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ReadArea
//
////////////////////////////////////////////////////////////////////////////////

size_t Ld65ConfigParser::ReadArea()
{
    std::string  name  = ReadName ("a memory area");
    size_t       index = 0;



    while (index < m_config.areas.size() && m_config.areas[index].name != name)
    {
        index++;
    }

    if (index == m_config.areas.size())
    {
        Fail (std::format ("There is no memory area \"{}\"", name));
        index = 0;
    }

    return index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::GetFile
//
//  The index of an output file, which is added on its first use.
//
////////////////////////////////////////////////////////////////////////////////

size_t Ld65ConfigParser::GetFile (const std::string & path)
{
    size_t  index = (size_t) (std::ranges::find (m_config.files, path) - m_config.files.begin());



    if (index == m_config.files.size())
    {
        m_config.files.push_back (path);
    }

    return index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ParseSum
//
////////////////////////////////////////////////////////////////////////////////

Ld65ConfigParser::Value Ld65ConfigParser::ParseSum()
{
    Value  left = ParseProduct();
    Byte   op   = 0;



    while (m_token.IsMark ('+') || m_token.IsMark ('-'))
    {
        op = m_token.IsMark ('+') ? Cc65ExprOp::kAdd : Cc65ExprOp::kSubtract;

        Next();
        left = Combine (op, left, ParseProduct());
    }

    return left;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ParseProduct
//
////////////////////////////////////////////////////////////////////////////////

Ld65ConfigParser::Value Ld65ConfigParser::ParseProduct()
{
    Value  left = ParseFactor();
    Byte   op   = 0;



    while (m_token.IsMark ('*') || m_token.IsMark ('/'))
    {
        op = m_token.IsMark ('*') ? Cc65ExprOp::kMultiply : Cc65ExprOp::kDivide;

        Next();
        left = Combine (op, left, ParseFactor());
    }

    return left;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ParseFactor
//
////////////////////////////////////////////////////////////////////////////////

Ld65ConfigParser::Value Ld65ConfigParser::ParseFactor()
{
    Value  value;



    m_operatorCount++;

    if (m_operatorCount > kMaxOperators)
    {
        Fail ("The expression is too long");
    }

    if (m_token.kind == Ld65ConfigToken::Kind::Number)
    {
        value.value = (int32_t) m_token.value;
        Next();
    }
    else if (m_token.kind == Ld65ConfigToken::Kind::StartAddress)
    {
        value.value = (int32_t) m_startAddress;
        Next();
    }
    else if (m_token.kind == Ld65ConfigToken::Kind::Name)
    {
        value = ParseSymbolUse();
    }
    else if (m_token.IsMark ('+'))
    {
        Next();
        value = ParseFactor();
    }
    else if (m_token.IsMark ('-'))
    {
        Next();
        value = Combine (Cc65ExprOp::kSubtract, Value(), ParseFactor());
    }
    else if (m_token.IsMark ('('))
    {
        Next();
        value = ParseSum();
        Expect (')');
    }
    else
    {
        Fail ("Expected a number or a symbol");
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::ParseSymbolUse
//
//  The value of a symbol that is already a constant, or a reference that the
//  linker resolves.
//
////////////////////////////////////////////////////////////////////////////////

Ld65ConfigParser::Value Ld65ConfigParser::ParseSymbolUse()
{
    std::map<std::string, int32_t>::const_iterator  found = m_constants.find (m_token.text);
    Value                                           value;
    Cc65Import                                      import;
    Cc65ExprNode                                    node;



    if (found != m_constants.end())
    {
        value.value = found->second;
    }
    else
    {
        node.op               = Cc65Format::kExprSymbol;
        node.number           = (uint32_t) m_config.module.imports.size();
        import.name           = m_config.module.AddString (m_token.text);
        import.referenceLines = AddLine (m_token.line);
        value.isConst         = false;
        value.node            = m_config.module.AddExpr (node);

        m_config.module.imports.push_back (std::move (import));
    }

    Next();

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::Combine
//
////////////////////////////////////////////////////////////////////////////////

Ld65ConfigParser::Value Ld65ConfigParser::Combine (Byte op, const Value & left, const Value & right)
{
    Value         value;
    Cc65ExprNode  node;



    if (left.isConst && right.isConst)
    {
        if (!TryCompute (op, left.value, right.value, value.value))
        {
            Fail ("Division by zero");
        }
    }
    else
    {
        node.op       = op;
        node.left     = AddNode (left);
        node.right    = AddNode (right);
        value.isConst = false;
        value.node    = m_config.module.AddExpr (node);
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::AddNode
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ld65ConfigParser::AddNode (const Value & value)
{
    Cc65ExprNode  node;



    node.op    = Cc65Format::kExprLiteral;
    node.value = value.value;

    return value.isConst ? m_config.module.AddExpr (node) : value.node;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::UpdateConstants
//
//  A symbol can become a constant when a later symbol is defined.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::UpdateConstants()
{
    bool     isChanged = true;
    int32_t  value     = 0;



    while (isChanged)
    {
        isChanged = false;

        for (size_t index : m_pendingSymbols)
        {
            const Ld65ConfigSymbol & symbol = m_config.symbols[index];

            if (!m_constants.contains (symbol.name) && TryFold (symbol.expr, value))
            {
                m_constants.emplace (symbol.name, value);
                isChanged = true;
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::TryFold
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65ConfigParser::TryFold (int32_t index, int32_t & value) const
{
    const Cc65ExprNode                            & node    = m_config.module.exprs[(size_t) index];
    std::map<std::string, int32_t>::const_iterator  found   = m_constants.end();
    int32_t                                         left    = 0;
    int32_t                                         right   = 0;
    bool                                            isConst = false;



    if (node.op == Cc65Format::kExprLiteral)
    {
        value   = node.value;
        isConst = true;
    }
    else if (node.op == Cc65Format::kExprSymbol)
    {
        found   = m_constants.find (m_config.module.GetString (m_config.module.imports[node.number].name));
        isConst = found != m_constants.end();
        value   = isConst ? found->second : 0;
    }
    else
    {
        isConst = TryFold (node.left, left) && TryFold (node.right, right) && TryCompute (node.op, left, right, value);
    }

    return isConst;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::TryCompute
//
//  32-bit arithmetic that wraps, as ld65's does. False for a division by zero.
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65ConfigParser::TryCompute (Byte op, int32_t left, int32_t right, int32_t & value)
{
    bool  isValid = op != Cc65ExprOp::kDivide || right != 0;



    if (op == Cc65ExprOp::kAdd)
    {
        value = (int32_t) ((uint32_t) left + (uint32_t) right);
    }
    else if (op == Cc65ExprOp::kSubtract)
    {
        value = (int32_t) ((uint32_t) left - (uint32_t) right);
    }
    else if (op == Cc65ExprOp::kMultiply)
    {
        value = (int32_t) ((uint32_t) left * (uint32_t) right);
    }
    else if (isValid)
    {
        value = (int32_t) ((int64_t) left / right);
    }

    return isValid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::Next
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::Next()
{
    if (!m_hasFailed)
    {
        m_token = m_scanner.Read();

        if (m_token.kind == Ld65ConfigToken::Kind::Invalid)
        {
            Fail (std::string (m_token.text));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::Expect
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::Expect (char mark)
{
    if (m_token.IsMark (mark))
    {
        Next();
    }
    else
    {
        Fail (std::format ("Expected \"{}\"", mark));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::Skip
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::Skip (char mark)
{
    if (m_token.IsMark (mark))
    {
        Next();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::Fail
//
//  The rest of the text is skipped, and only the first problem is reported.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigParser::Fail (const std::string & problem, const std::string & advice)
{
    if (!m_hasFailed)
    {
        m_report.AddError (problem, { DescribeLine (m_token.line), advice });
    }

    m_hasFailed  = true;
    m_token.kind = Ld65ConfigToken::Kind::End;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::AddLine
//
////////////////////////////////////////////////////////////////////////////////

std::vector<uint32_t> Ld65ConfigParser::AddLine (uint32_t line)
{
    Cc65LineInfo  info;



    info.line = line;
    m_config.module.lineInfos.push_back (info);

    return { (uint32_t) m_config.module.lineInfos.size() - 1 };
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser::DescribeLine
//
////////////////////////////////////////////////////////////////////////////////

std::string Ld65ConfigParser::DescribeLine (uint32_t line) const
{
    return std::format ("In {}({})", m_settings.title, line);
}
