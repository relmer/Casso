#pragma once

class DwarfSections;





////////////////////////////////////////////////////////////////////////////////
//
//  DwarfImageBuilder
//
//  Builds an ELF32 llvm-mos image in memory for unit tests: program headers,
//  sections, .symtab, and the DWARF 5 sections from calls that add
//  abbreviations, DIEs, strings, addresses, line programs, range lists, and
//  location lists. References between DIEs are by the id AddDie returns and
//  are resolved when the image is built.
//
////////////////////////////////////////////////////////////////////////////////

class DwarfImageBuilder
{
public:
    static constexpr uint64_t  kStrOffsetsBase = 8;
    static constexpr uint64_t  kAddrBase       = 8;
    static constexpr uint64_t  kListsBase      = 12;
    static constexpr uint16_t  kMachineMos     = 6502;
    static constexpr size_t    kUnitHeaderSize = 12;
    static constexpr uint16_t  kSectionAbs     = 0xfff1;

    struct AttributeSpec
    {
        uint32_t  attribute     = 0;
        uint32_t  form          = 0;
        int64_t   implicitConst = 0;
    };

    //  One attribute value. The abbreviation's form determines how it is
    //  written: number for the constant, index, and address forms, signedNumber
    //  for sdata, die for references, bytes for blocks and exprloc, text for
    //  DW_FORM_string.
    struct Value
    {
        uint64_t           number       = 0;
        int64_t            signedNumber = 0;
        int                die          = -1;
        std::vector<Byte>  bytes;
        std::string        text;

        static Value  MakeNumber (uint64_t n)               { Value v; v.number = n; v.signedNumber = (int64_t) n; return v; }
        static Value  MakeSigned (int64_t n)                { Value v; v.signedNumber = n; v.number = (uint64_t) n; return v; }
        static Value  MakeRef    (int die)                  { Value v; v.die = die; return v; }
        static Value  MakeBlock  (std::vector<Byte> bytes)  { Value v; v.bytes = std::move (bytes); return v; }
        static Value  MakeText   (std::string text)         { Value v; v.text = std::move (text); return v; }
        static Value  MakeNone   ()                         { return Value(); }
    };

    struct LineFile
    {
        std::string  name;
        uint64_t     directory = 0;
    };

    struct LineProgramSpec
    {
        std::vector<std::string>  directories;
        std::vector<LineFile>     files;
        std::vector<Byte>         program;
        bool                      hasMd5        = false;
        Byte                      md5Fill       = 0;
        bool                      defaultIsStmt = true;
        int8_t                    lineBase      = -5;
        Byte                      lineRange     = 14;
        Byte                      opcodeBase    = 13;
    };

    //  ELF
    void  SetEntry      (uint32_t entry)     { m_entry = entry; }
    void  SetMachine    (uint16_t machine)   { m_machine = machine; }
    void  SetElfClass   (Byte elfClass)      { m_elfClass = elfClass; }
    void  AddSegment    (uint32_t address, std::vector<Byte> bytes, uint32_t memorySize, uint32_t flags);
    void  AddSection    (const std::string & name, std::vector<Byte> bytes);
    void  AddSymbol     (const std::string & name, uint32_t value, uint32_t size, Byte type, Byte binding, uint16_t section = kSectionAbs);

    //  DWARF
    void      SetAddressSize   (Byte size) { m_addressSize = size; }
    Byte      GetAddressSize   () const    { return m_addressSize; }
    uint64_t  AddString        (const std::string & text);
    uint32_t  GetStringOffset  (uint64_t index) const { return m_stringOffsets[(size_t) index]; }
    uint32_t  AddLineString    (const std::string & text);
    uint64_t  AddAddress       (uint32_t address);
    void      AddAbbrev        (uint64_t code, uint32_t tag, bool hasChildren, std::vector<AttributeSpec> attributes);
    int       AddUnit          (uint64_t code, std::vector<Value> values);
    int       AddDie           (int parent, uint64_t code, std::vector<Value> values);
    uint64_t  AddLineProgram   (const LineProgramSpec & spec);
    uint64_t  AddRangeList     (std::vector<Byte> entries);
    uint64_t  AddLocationList  (std::vector<Byte> entries);

    //  A DIE's offset from the start of its unit, from the DIEs added so far.
    uint32_t  GetUnitOffsetOf  (int die) const;

    std::map<std::string, std::vector<Byte>>  BuildSections () const;
    std::vector<Byte>                         Build         () const;

    //  DwarfSections over sections from BuildSections, which must outlive it.
    static void  FillSections (const std::map<std::string, std::vector<Byte>> & built, DwarfSections & out);

    static void  AppendUleb     (std::vector<Byte> & out, uint64_t value);
    static void  AppendSleb     (std::vector<Byte> & out, int64_t value);
    static void  AppendUnsigned (std::vector<Byte> & out, uint64_t value, size_t size);

private:
    static constexpr size_t    kElfHeaderSize     = 52;
    static constexpr size_t    kProgramHeaderSize = 32;
    static constexpr size_t    kSectionHeaderSize = 40;
    static constexpr size_t    kSymbolSize        = 16;
    static constexpr uint16_t  kDwarfVersion      = 5;
    static constexpr size_t    kPaddedUlebSize    = 4;
    static constexpr size_t    kData16Size        = 16;

    struct Abbrev
    {
        uint64_t                    code        = 0;
        uint32_t                    tag         = 0;
        bool                        hasChildren = false;
        std::vector<AttributeSpec>  attributes;
    };

    struct Die
    {
        uint64_t            code   = 0;
        int                 unit   = -1;
        std::vector<Value>  values;
        std::vector<int>    children;
    };

    struct Segment
    {
        uint32_t           address    = 0;
        std::vector<Byte>  bytes;
        uint32_t           memorySize = 0;
        uint32_t           flags      = 0;
    };

    struct Symbol
    {
        std::string  name;
        uint32_t     value   = 0;
        uint32_t     size    = 0;
        Byte         type    = 0;
        Byte         binding = 0;
        uint16_t     section = kSectionAbs;
    };

    const Abbrev       & GetAbbrev    (uint64_t code) const;
    size_t               GetValueSize (const AttributeSpec & spec, const Value & value) const;
    void                 AppendValue  (std::vector<Byte> & out, const AttributeSpec & spec, const Value & value, const std::vector<uint32_t> & offsets, uint32_t unitStart) const;
    void                 Layout       (std::vector<uint32_t> & offsets, std::vector<uint32_t> & unitStarts, std::vector<uint32_t> & unitEnds) const;
    uint32_t             LayoutDie    (int die, uint32_t at, std::vector<uint32_t> & offsets) const;
    void                 AppendDie    (std::vector<Byte> & out, int die, const std::vector<uint32_t> & offsets, uint32_t unitStart) const;
    std::vector<Byte>    BuildInfo    () const;
    std::vector<Byte>    BuildAbbrev  () const;
    std::vector<Byte>    BuildLists   (const std::vector<std::vector<Byte>> & lists) const;
    static size_t        GetUlebSize  (uint64_t value);
    static size_t        GetSlebSize  (int64_t value);

    uint32_t                         m_entry       = 0;
    uint16_t                         m_machine     = kMachineMos;
    Byte                             m_elfClass    = 1;
    Byte                             m_addressSize = sizeof (uint32_t);
    std::vector<Segment>             m_segments;
    std::vector<std::pair<std::string, std::vector<Byte>>>  m_sections;
    std::vector<Symbol>              m_symbols;
    std::vector<Byte>                m_str;
    std::vector<uint32_t>            m_stringOffsets;
    std::vector<Byte>                m_lineStr;
    std::vector<uint32_t>            m_addresses;
    std::vector<Abbrev>              m_abbrevs;
    std::vector<Die>                 m_dies;
    std::vector<int>                 m_unitRoots;
    std::vector<Byte>                m_line;
    std::vector<std::vector<Byte>>   m_rangeLists;
    std::vector<std::vector<Byte>>   m_locationLists;
};
