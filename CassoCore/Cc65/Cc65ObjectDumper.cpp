#include "Pch.h"

#include "Cc65/Cc65ObjectDumper.h"

#include "Cc65/Cc65ByteReader.h"
#include "Cc65/Cc65ObjectReader.h"



//
//  The titles of the header's tables, in the order of the file.
//
static constexpr const char * const  s_kHeaderTables[] =
{
    "Options", "Files", "Segments", "Imports", "Exports", "Debug symbols", "Line infos", "String pool", "Assertions", "Scopes"
};





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::Cc65ObjectDumper
//
////////////////////////////////////////////////////////////////////////////////

Cc65ObjectDumper::Cc65ObjectDumper (std::span<const Byte> data, const FormatTimeFn & formatTime, std::string & text) :
    m_data       (data),
    m_formatTime (formatTime),
    m_text       (text)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::IsObject
//
////////////////////////////////////////////////////////////////////////////////

bool Cc65ObjectDumper::IsObject (std::span<const Byte> data)
{
    Cc65ByteReader  reader (data);



    return reader.Read32() == Cc65Format::kObjectMagic;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::TryDump
//
////////////////////////////////////////////////////////////////////////////////

bool Cc65ObjectDumper::TryDump (std::span<const Byte> data, uint32_t tables, const FormatTimeFn & formatTime, std::string & text, std::string & error)
{
    struct Row
    {
        uint32_t                      table;
        void (Cc65ObjectDumper::*     add) ();
    };

    static constexpr Row  kRows[] =
    {
        { kHeader,       &Cc65ObjectDumper::AddHeader },
        { kOptions,      &Cc65ObjectDumper::AddOptions },
        { kFiles,        &Cc65ObjectDumper::AddFiles },
        { kSegments,     &Cc65ObjectDumper::AddSegments },
        { kImports,      &Cc65ObjectDumper::AddImports },
        { kExports,      &Cc65ObjectDumper::AddExports },
        { kDebugSymbols, &Cc65ObjectDumper::AddDebugSymbols },
        { kLineInfos,    &Cc65ObjectDumper::AddLineInfos },
        { kScopes,       &Cc65ObjectDumper::AddScopes },
        { kSegmentSizes, &Cc65ObjectDumper::AddSegmentSizes },
    };

    Cc65ObjectDumper  dumper (data, formatTime, text);
    bool              isRead = Cc65ObjectReader::TryRead (data, dumper.m_object, error);



    for (const Row & row : kRows)
    {
        if (isRead && (tables & row.table) != 0)
        {
            (dumper.*row.add)();
        }
    }

    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::AddHeader
//
//  The file has a table of spans too, which od65 does not print.
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectDumper::AddHeader()
{
    Cc65ByteReader  reader (m_data);
    uint32_t        magic   = reader.Read32();
    uint32_t        version = reader.Read16();
    uint32_t        flags   = reader.Read16();
    uint32_t        offset  = 0;
    uint32_t        size    = 0;



    m_text += "  Header:\n";
    m_text += std::format ("    Magic:{:17}0x{:08X}\n", "", magic);
    m_text += std::format ("    Version:{:25}\n", version);
    m_text += std::format ("    Flags:{:21}0x{:04X}  ({})\n", "", flags, m_object.HasDebugInfo() ? "OBJ_FLAGS_DBGINFO" : "");

    for (const char * table : s_kHeaderTables)
    {
        offset = reader.Read32();
        size   = reader.Read32();

        m_text += std::format ("    {}:\n", table);
        m_text += std::format ("      Offset:{:24}\n", offset);
        m_text += std::format ("      Size:  {:24}\n", size);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::AddOptions
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectDumper::AddOptions()
{
    size_t  index = 0;



    AddCount ("Options", m_object.options.size());

    for (const Cc65Option & option : m_object.options)
    {
        AddIndex (index++);

        m_text += std::format ("      Type:{:22}0x{:02X}  ({})\n", "", option.type, DescribeOption (option.type));

        if ((option.type & Cc65Format::kOptionArgumentMask) == Cc65Format::kOptionString)
        {
            AddName ("Data", option.value);
        }
        else
        {
            m_text += std::format ("      Data:{:26}{}\n", option.value,
                                   option.type == Cc65Format::kOptionDateTime ? std::format ("  ({})", m_formatTime (option.value)) : "");
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::AddFiles
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectDumper::AddFiles()
{
    size_t  index = 0;



    AddCount ("Files", m_object.files.size());

    for (const Cc65SourceFile & file : m_object.files)
    {
        AddIndex (index++);
        AddName  ("Name", file.name);

        m_text += std::format ("      Size:{:26}\n", file.size);
        m_text += std::format ("      Modification time:{:13}  ({})\n", file.modified, m_formatTime (file.modified));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::AddSegments
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectDumper::AddSegments()
{
    size_t  index = 0;



    AddCount ("Segments", m_object.sections.size());

    for (const Cc65Section & section : m_object.sections)
    {
        AddIndex (index++);
        AddName  ("Name", section.name);

        m_text += std::format ("      Flags:{:25}\n", section.flags);
        m_text += std::format ("      Size:{:26}\n", section.size);
        m_text += std::format ("      Alignment:{:21}\n", section.alignment);

        AddAddressSize (section.addressSize);

        m_text += std::format ("      Fragment count:{:16}\n", section.fragments.size());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::AddImports
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectDumper::AddImports()
{
    size_t  index = 0;



    AddCount ("Imports", m_object.imports.size());

    for (const Cc65Import & import : m_object.imports)
    {
        AddIndex       (index++);
        AddAddressSize (import.addressSize);
        AddName        ("Name", import.name);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::AddExports
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectDumper::AddExports()
{
    size_t  index = 0;



    AddCount ("Exports", m_object.exports.size());

    for (const Cc65Symbol & symbol : m_object.exports)
    {
        AddIndex (index++);

        m_text += std::format ("      Type:{:22}0x{:02X}  ({})\n", "", symbol.flags, FormatFlags (symbol));

        AddAddressSize (symbol.addressSize);
        AddName        ("Name", symbol.name);
        AddValue       (symbol);

        if ((symbol.flags & Cc65Format::kSymbolHasSize) != 0)
        {
            m_text += std::format ("      Size:{:16}0x{:04X}  ({})\n", "", symbol.size, symbol.size);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::AddDebugSymbols
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectDumper::AddDebugSymbols()
{
    size_t  index = 0;



    AddCount ("Debug symbols", m_object.debugSymbols.size());

    for (const Cc65Symbol & symbol : m_object.debugSymbols)
    {
        AddIndex (index++);

        m_text += std::format ("      Type:{:22}0x{:02X}  ({})\n", "", symbol.flags, FormatFlags (symbol));

        AddAddressSize (symbol.addressSize);

        m_text += std::format ("      Owner:{:25}\n", symbol.owner);

        AddName  ("Name", symbol.name);
        AddValue (symbol);

        if ((symbol.flags & Cc65Format::kSymbolHasSize) != 0)
        {
            m_text += std::format ("      Size:{:20}0x{:04X}  ({})\n", "", symbol.size, symbol.size);
        }

        if ((symbol.flags & Cc65Format::kSymbolIsImport) != 0)
        {
            m_text += std::format ("      Import:{:24}\n", symbol.importId);
        }

        if ((symbol.flags & Cc65Format::kSymbolIsExport) != 0)
        {
            m_text += std::format ("      Export:{:24}\n", symbol.exportId);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::AddLineInfos
//
//  The type field has the type in its low bits and the macro depth above them.
//  An object file has a few lines without -g. od65 does not print them.
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectDumper::AddLineInfos()
{
    constexpr uint32_t  kTypeMask = (1u << Cc65Format::kLineDepthShift) - 1;
    size_t              count     = m_object.HasDebugInfo() ? m_object.lineInfos.size() : 0;
    size_t              index     = 0;



    AddCount ("Line info", count);

    for (index = 0; index < count; index++)
    {
        const Cc65LineInfo  & line = m_object.lineInfos[index];

        AddIndex (index);

        m_text += std::format ("      Type:{:26}\n",  line.type & kTypeMask);
        m_text += std::format ("      Count:{:25}\n", line.type >> Cc65Format::kLineDepthShift);
        m_text += std::format ("      Line:{:26}\n",  line.line);
        m_text += std::format ("      Col:{:27}\n",   line.column);
        m_text += std::format ("      Name:{:26}\n",  line.file);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::AddScopes
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectDumper::AddScopes()
{
    size_t  index = 0;



    AddCount ("Scopes", m_object.scopes.size());

    for (const Cc65Scope & scope : m_object.scopes)
    {
        AddIndex (index++);

        m_text += std::format ("      Parent id:{:21}\n",     scope.parent);
        m_text += std::format ("      Lexical level:{:17}\n", scope.lexicalLevel);
        m_text += std::format ("      Flags:{:21}0x{:02X}\n", "", scope.flags);
        m_text += std::format ("      Type:{:>26}\n",         DescribeScopeType (scope.type));

        AddName ("Name", scope.name);

        if ((scope.flags & Cc65Format::kScopeHasSize) != 0)
        {
            m_text += std::format ("      Size:{:20}0x{:04X}  ({})\n", "", scope.size, scope.size);
        }

        if ((scope.flags & Cc65Format::kScopeHasLabel) != 0)
        {
            m_text += std::format ("      Label id:{:22}\n", scope.label);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::AddSegmentSizes
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectDumper::AddSegmentSizes()
{
    m_text += "  Segment sizes:\n";

    for (const Cc65Section & section : m_object.sections)
    {
        const std::string  & name = m_object.GetString (section.name);

        m_text += std::format ("    {}:{}{:6}\n", name, Pad (name), section.size);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::AddCount
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectDumper::AddCount (const char * title, size_t count)
{
    m_text += std::format ("  {}:\n    Count:{:27}\n", title, count);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::AddIndex
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectDumper::AddIndex (size_t index)
{
    m_text += std::format ("    Index:{:27}\n", index);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::AddName
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectDumper::AddName (const char * field, uint32_t string)
{
    const std::string  & name = m_object.GetString (string);



    m_text += std::format ("      {}:{}\"{}\"\n", field, Pad (name), name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::AddAddressSize
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectDumper::AddAddressSize (Byte addressSize)
{
    m_text += std::format ("      Address size:{:14}0x{:02X}  ({})\n", "", addressSize, DescribeSize (addressSize));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::AddValue
//
//  An expression is not printed.
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ObjectDumper::AddValue (const Cc65Symbol & symbol)
{
    if ((symbol.flags & Cc65Format::kSymbolIsExpr) == 0)
    {
        m_text += std::format ("      Value:{:15}0x{:08X}  ({})\n", "", symbol.value, symbol.value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::FormatFlags
//
//  Each byte of a constructor table entry has the table in its high bits and
//  one less than the priority in its low bits.
//
////////////////////////////////////////////////////////////////////////////////

std::string Cc65ObjectDumper::FormatFlags (const Cc65Symbol & symbol)
{
    constexpr int   kTableShift   = 5;
    constexpr Byte  kPriorityMask = 0x1F;
    std::string     text          = (symbol.flags & Cc65Format::kSymbolCheapLocal) != 0 ? "SYM_CHEAP_LOCAL" : "SYM_STD";
    const char    * separator     = ",SYM_CONDES=";



    text += (symbol.flags & Cc65Format::kSymbolIsLabel) != 0 ? ",SYM_LABEL" : ",SYM_EQUATE";
    text += (symbol.flags & Cc65Format::kSymbolIsExpr)  != 0 ? ",SYM_EXPR"  : ",SYM_CONST";
    text += (symbol.flags & Cc65Format::kSymbolHasSize) != 0 ? ",SYM_SIZE"  : "";

    for (Byte entry : symbol.condes)
    {
        text     += std::format ("{}[{},{}]", separator, entry >> kTableShift, (entry & kPriorityMask) + 1);
        separator = ",";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::Pad
//
//  od65 right-aligns a name of up to kWidth characters. For a longer one, it
//  adds a space for each character past that.
//
////////////////////////////////////////////////////////////////////////////////

std::string Cc65ObjectDumper::Pad (const std::string & text)
{
    constexpr size_t  kWidth = 24;



    return std::string (text.size() > kWidth ? text.size() - kWidth : kWidth - text.size(), ' ');
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::DescribeOption
//
////////////////////////////////////////////////////////////////////////////////

const char * Cc65ObjectDumper::DescribeOption (Byte type)
{
    static constexpr const char * const  kStrings[] = { "OPT_COMMENT", "OPT_AUTHOR", "OPT_TRANSLATOR", "OPT_COMPILER", "OPT_OS" };
    const char                         * text       = "OPT_UNKNOWN";



    if (type < std::size (kStrings))
    {
        text = kStrings[type];
    }
    else if (type == Cc65Format::kOptionDateTime)
    {
        text = "OPT_DATETIME";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::DescribeSize
//
////////////////////////////////////////////////////////////////////////////////

const char * Cc65ObjectDumper::DescribeSize (Byte addressSize)
{
    static constexpr const char * const  kSizes[] = { "default", "zeropage", "absolute", "far", "long" };



    return addressSize < std::size (kSizes) ? kSizes[addressSize] : "unknown";
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper::DescribeScopeType
//
////////////////////////////////////////////////////////////////////////////////

const char * Cc65ObjectDumper::DescribeScopeType (uint32_t type)
{
    constexpr uint32_t    kUndefined = 0xFF;
    const char          * text       = "Unknown scope type";



    switch (type)
    {
    case Cc65Format::kScopeGlobal: text = "Global scope";    break;
    case Cc65Format::kScopeFile:   text = "File scope";      break;
    case Cc65Format::kScopeScope:  text = ".SCOPE or .PROC"; break;
    case Cc65Format::kScopeStruct: text = ".STRUCT";         break;
    case Cc65Format::kScopeEnum:   text = ".ENUM";           break;
    case kUndefined:               text = "Undefined";       break;
    }

    return text;
}
