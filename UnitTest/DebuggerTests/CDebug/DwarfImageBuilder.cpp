#include "Pch.h"

#include "DebuggerTests/CDebug/DwarfImageBuilder.h"
#include "Debugger/CDebug/DwarfConstants.h"
#include "Debugger/CDebug/DwarfSections.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AppendUleb
//
////////////////////////////////////////////////////////////////////////////////

void DwarfImageBuilder::AppendUleb (std::vector<Byte> & out, uint64_t value)
{
    constexpr Byte  kMore    = 0x80;
    constexpr Byte  kPayload = 0x7f;
    constexpr int   kBits    = 7;
    Byte            b        = 0;



    do
    {
        b       = (Byte) (value & kPayload);
        value >>= kBits;
        out.push_back (value != 0 ? (Byte) (b | kMore) : b);
    } while (value != 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppendSleb
//
////////////////////////////////////////////////////////////////////////////////

void DwarfImageBuilder::AppendSleb (std::vector<Byte> & out, int64_t value)
{
    constexpr Byte  kMore    = 0x80;
    constexpr Byte  kPayload = 0x7f;
    constexpr Byte  kSign    = 0x40;
    constexpr int   kBits    = 7;
    bool            isMore   = true;
    Byte            b        = 0;



    while (isMore)
    {
        b       = (Byte) (value & kPayload);
        value >>= kBits;
        isMore  = !((value == 0 && (b & kSign) == 0) || (value == -1 && (b & kSign) != 0));
        out.push_back (isMore ? (Byte) (b | kMore) : b);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppendUnsigned
//
////////////////////////////////////////////////////////////////////////////////

void DwarfImageBuilder::AppendUnsigned (std::vector<Byte> & out, uint64_t value, size_t size)
{
    constexpr int  kBitsPerByte = 8;



    for (size_t i = 0; i < size; i++)
    {
        out.push_back ((Byte) (value >> (i * kBitsPerByte)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetUlebSize
//
////////////////////////////////////////////////////////////////////////////////

size_t DwarfImageBuilder::GetUlebSize (uint64_t value)
{
    std::vector<Byte>  bytes;



    AppendUleb (bytes, value);
    return bytes.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSlebSize
//
////////////////////////////////////////////////////////////////////////////////

size_t DwarfImageBuilder::GetSlebSize (int64_t value)
{
    std::vector<Byte>  bytes;



    AppendSleb (bytes, value);
    return bytes.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ELF additions
//
////////////////////////////////////////////////////////////////////////////////

void DwarfImageBuilder::AddSegment (uint32_t address, std::vector<Byte> bytes, uint32_t memorySize, uint32_t flags)
{
    m_segments.push_back ({ address, std::move (bytes), memorySize, flags });
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddSection
//
////////////////////////////////////////////////////////////////////////////////

void DwarfImageBuilder::AddSection (const std::string & name, std::vector<Byte> bytes)
{
    m_sections.emplace_back (name, std::move (bytes));
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddSymbol
//
////////////////////////////////////////////////////////////////////////////////

void DwarfImageBuilder::AddSymbol (const std::string & name, uint32_t value, uint32_t size, Byte type, Byte binding)
{
    m_symbols.push_back ({ name, value, size, type, binding });
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddString
//
//  AddString returns the strx index; AddLineString the .debug_line_str
//  offset; AddAddress the addrx index.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DwarfImageBuilder::AddString (const std::string & text)
{
    m_stringOffsets.push_back ((uint32_t) m_str.size());
    m_str.insert (m_str.end(), text.begin(), text.end());
    m_str.push_back (0);
    return m_stringOffsets.size() - 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddLineString
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DwarfImageBuilder::AddLineString (const std::string & text)
{
    uint32_t  offset = (uint32_t) m_lineStr.size();



    m_lineStr.insert (m_lineStr.end(), text.begin(), text.end());
    m_lineStr.push_back (0);
    return offset;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddAddress
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DwarfImageBuilder::AddAddress (uint32_t address)
{
    m_addresses.push_back (address);
    return m_addresses.size() - 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddAbbrev
//
////////////////////////////////////////////////////////////////////////////////

void DwarfImageBuilder::AddAbbrev (uint64_t code, uint32_t tag, bool hasChildren, std::vector<AttributeSpec> attributes)
{
    m_abbrevs.push_back ({ code, tag, hasChildren, std::move (attributes) });
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddUnit
//
////////////////////////////////////////////////////////////////////////////////

int DwarfImageBuilder::AddUnit (uint64_t code, std::vector<Value> values)
{
    Die  die;



    die.code   = code;
    die.unit   = (int) m_unitRoots.size();
    die.values = std::move (values);

    m_dies.push_back (std::move (die));
    m_unitRoots.push_back ((int) m_dies.size() - 1);
    return (int) m_dies.size() - 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddDie
//
////////////////////////////////////////////////////////////////////////////////

int DwarfImageBuilder::AddDie (int parent, uint64_t code, std::vector<Value> values)
{
    Die  die;



    die.code   = code;
    die.unit   = m_dies[parent].unit;
    die.values = std::move (values);

    m_dies.push_back (std::move (die));
    m_dies[parent].children.push_back ((int) m_dies.size() - 1);
    return (int) m_dies.size() - 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddLineProgram
//
//  A DWARF 5 line program with the directory and file tables from the spec
//  and its program bytes as given. Returns its .debug_line offset.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DwarfImageBuilder::AddLineProgram (const LineProgramSpec & spec)
{
    static constexpr Byte  s_kStandardLengths[] = { 0, 1, 1, 1, 1, 0, 0, 0, 1, 0, 0, 1 };
    constexpr Byte         kFileFormats         = 2;
    constexpr Byte         kFileFormatsWithMd5  = kFileFormats + 1;
    uint64_t               offset               = m_line.size();
    std::vector<Byte>      header;
    std::vector<Byte>      unit;



    header.push_back (1);
    header.push_back (1);
    header.push_back (spec.defaultIsStmt ? (Byte) 1 : (Byte) 0);
    header.push_back ((Byte) spec.lineBase);
    header.push_back (spec.lineRange);
    header.push_back (spec.opcodeBase);

    for (Byte i = 1; i < spec.opcodeBase; i++)
    {
        header.push_back (i - 1 < (int) std::size (s_kStandardLengths) ? s_kStandardLengths[i - 1] : (Byte) 0);
    }

    header.push_back (1);
    AppendUleb (header, DW_LNCT_path);
    AppendUleb (header, DW_FORM_line_strp);
    AppendUleb (header, spec.directories.size());

    for (const std::string & directory : spec.directories)
    {
        AppendUnsigned (header, AddLineString (directory), sizeof (uint32_t));
    }

    header.push_back (spec.hasMd5 ? kFileFormatsWithMd5 : kFileFormats);
    AppendUleb (header, DW_LNCT_path);
    AppendUleb (header, DW_FORM_line_strp);
    AppendUleb (header, DW_LNCT_directory_index);
    AppendUleb (header, DW_FORM_udata);

    if (spec.hasMd5)
    {
        AppendUleb (header, DW_LNCT_MD5);
        AppendUleb (header, DW_FORM_data16);
    }

    AppendUleb (header, spec.files.size());

    for (const LineFile & file : spec.files)
    {
        AppendUnsigned (header, AddLineString (file.name), sizeof (uint32_t));
        AppendUleb (header, file.directory);

        if (spec.hasMd5)
        {
            header.insert (header.end(), kData16Size, (Byte) 0);
        }
    }

    AppendUnsigned (unit, kDwarfVersion, sizeof (uint16_t));
    unit.push_back (m_addressSize);
    unit.push_back (0);
    AppendUnsigned (unit, header.size(), sizeof (uint32_t));
    unit.insert (unit.end(), header.begin(), header.end());
    unit.insert (unit.end(), spec.program.begin(), spec.program.end());

    AppendUnsigned (m_line, unit.size(), sizeof (uint32_t));
    m_line.insert (m_line.end(), unit.begin(), unit.end());
    return offset;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddRangeList
//
//  Entry bytes as given, terminator included. Returns the list's index.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DwarfImageBuilder::AddRangeList (std::vector<Byte> entries)
{
    m_rangeLists.push_back (std::move (entries));
    return m_rangeLists.size() - 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddLocationList
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DwarfImageBuilder::AddLocationList (std::vector<Byte> entries)
{
    m_locationLists.push_back (std::move (entries));
    return m_locationLists.size() - 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetAbbrev
//
////////////////////////////////////////////////////////////////////////////////

const DwarfImageBuilder::Abbrev & DwarfImageBuilder::GetAbbrev (uint64_t code) const
{
    for (const Abbrev & abbrev : m_abbrevs)
    {
        if (abbrev.code == code)
        {
            return abbrev;
        }
    }

    throw std::exception ("DwarfImageBuilder: a DIE uses an abbreviation code that was not added");
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetValueSize
//
//  The bytes a value takes in its form. ref_udata is written as a padded
//  four-byte ULEB, so every reference has a fixed size before layout.
//
////////////////////////////////////////////////////////////////////////////////

size_t DwarfImageBuilder::GetValueSize (const AttributeSpec & spec, const Value & value) const
{
    constexpr size_t  kU24Size = 3;



    switch (spec.form)
    {
        case DW_FORM_addr:           return m_addressSize;
        case DW_FORM_flag_present:
        case DW_FORM_implicit_const: return 0;
        case DW_FORM_data1:
        case DW_FORM_ref1:
        case DW_FORM_flag:
        case DW_FORM_strx1:
        case DW_FORM_addrx1:         return sizeof (uint8_t);
        case DW_FORM_data2:
        case DW_FORM_ref2:
        case DW_FORM_strx2:
        case DW_FORM_addrx2:         return sizeof (uint16_t);
        case DW_FORM_strx3:
        case DW_FORM_addrx3:         return kU24Size;
        case DW_FORM_data4:
        case DW_FORM_ref4:
        case DW_FORM_ref_addr:
        case DW_FORM_strp:
        case DW_FORM_line_strp:
        case DW_FORM_sec_offset:
        case DW_FORM_strx4:
        case DW_FORM_addrx4:         return sizeof (uint32_t);
        case DW_FORM_data8:
        case DW_FORM_ref8:           return sizeof (uint64_t);
        case DW_FORM_data16:         return kData16Size;
        case DW_FORM_ref_udata:      return kPaddedUlebSize;
        case DW_FORM_sdata:          return GetSlebSize (value.signedNumber);
        case DW_FORM_string:         return value.text.size() + 1;
        case DW_FORM_block1:         return sizeof (uint8_t) + value.bytes.size();
        case DW_FORM_exprloc:
        case DW_FORM_block:          return GetUlebSize (value.bytes.size()) + value.bytes.size();
        default:                     return GetUlebSize (value.number);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppendValue
//
////////////////////////////////////////////////////////////////////////////////

void DwarfImageBuilder::AppendValue (
    std::vector<Byte>              & out,
    const AttributeSpec            & spec,
    const Value                    & value,
    const std::vector<uint32_t>    & offsets,
    uint32_t                         unitStart) const
{
    constexpr Byte  kMore = 0x80;
    constexpr int   kBits = 7;
    uint64_t        ref   = 0;
    size_t          size  = GetValueSize (spec, value);



    if (value.die >= 0)
    {
        ref = spec.form == DW_FORM_ref_addr ? offsets[value.die] : offsets[value.die] - unitStart;
    }

    switch (spec.form)
    {
        case DW_FORM_flag_present:
        case DW_FORM_implicit_const:
            break;

        case DW_FORM_ref1:
        case DW_FORM_ref2:
        case DW_FORM_ref4:
        case DW_FORM_ref8:
        case DW_FORM_ref_addr:
            AppendUnsigned (out, ref, size);
            break;

        case DW_FORM_ref_udata:
            for (size_t i = 0; i < kPaddedUlebSize; i++)
            {
                out.push_back ((Byte) (((ref >> (i * kBits)) & (kMore - 1)) | (i + 1 < kPaddedUlebSize ? kMore : 0)));
            }

            break;

        case DW_FORM_sdata:
            AppendSleb (out, value.signedNumber);
            break;

        case DW_FORM_string:
            out.insert (out.end(), value.text.begin(), value.text.end());
            out.push_back (0);
            break;

        case DW_FORM_data16:
            out.insert (out.end(), value.bytes.begin(), value.bytes.end());
            out.resize (out.size() + kData16Size - value.bytes.size());
            break;

        case DW_FORM_block1:
            out.push_back ((Byte) value.bytes.size());
            out.insert (out.end(), value.bytes.begin(), value.bytes.end());
            break;

        case DW_FORM_exprloc:
        case DW_FORM_block:
            AppendUleb (out, value.bytes.size());
            out.insert (out.end(), value.bytes.begin(), value.bytes.end());
            break;

        case DW_FORM_udata:
        case DW_FORM_strx:
        case DW_FORM_addrx:
        case DW_FORM_loclistx:
        case DW_FORM_rnglistx:
            AppendUleb (out, value.number);
            break;

        default:
            AppendUnsigned (out, value.number, size);
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Layout
//
//  Every DIE's .debug_info offset, and each unit's start and end.
//
////////////////////////////////////////////////////////////////////////////////

void DwarfImageBuilder::Layout (
    std::vector<uint32_t>  & offsets,
    std::vector<uint32_t>  & unitStarts,
    std::vector<uint32_t>  & unitEnds) const
{
    uint32_t  at = 0;



    offsets.assign (m_dies.size(), 0);

    for (int root : m_unitRoots)
    {
        unitStarts.push_back (at);
        at = LayoutDie (root, at + (uint32_t) kUnitHeaderSize, offsets);
        unitEnds.push_back (at);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LayoutDie
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DwarfImageBuilder::LayoutDie (int die, uint32_t at, std::vector<uint32_t> & offsets) const
{
    const Abbrev  & abbrev = GetAbbrev (m_dies[die].code);



    offsets[die] = at;
    at          += (uint32_t) GetUlebSize (m_dies[die].code);

    for (size_t i = 0; i < abbrev.attributes.size(); i++)
    {
        at += (uint32_t) GetValueSize (abbrev.attributes[i], i < m_dies[die].values.size() ? m_dies[die].values[i] : Value());
    }

    if (!abbrev.hasChildren)
    {
        return at;
    }

    for (int child : m_dies[die].children)
    {
        at = LayoutDie (child, at, offsets);
    }

    return at + 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetUnitOffsetOf
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DwarfImageBuilder::GetUnitOffsetOf (int die) const
{
    std::vector<uint32_t>  offsets;
    std::vector<uint32_t>  starts;
    std::vector<uint32_t>  ends;



    Layout (offsets, starts, ends);
    return offsets[die] - starts[m_dies[die].unit];
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppendDie
//
////////////////////////////////////////////////////////////////////////////////

void DwarfImageBuilder::AppendDie (std::vector<Byte> & out, int die, const std::vector<uint32_t> & offsets, uint32_t unitStart) const
{
    const Abbrev  & abbrev = GetAbbrev (m_dies[die].code);



    AppendUleb (out, m_dies[die].code);

    for (size_t i = 0; i < abbrev.attributes.size(); i++)
    {
        AppendValue (out, abbrev.attributes[i], i < m_dies[die].values.size() ? m_dies[die].values[i] : Value(), offsets, unitStart);
    }

    if (!abbrev.hasChildren)
    {
        return;
    }

    for (int child : m_dies[die].children)
    {
        AppendDie (out, child, offsets, unitStart);
    }

    out.push_back (0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildInfo
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> DwarfImageBuilder::BuildInfo() const
{
    std::vector<Byte>      out;
    std::vector<uint32_t>  offsets;
    std::vector<uint32_t>  starts;
    std::vector<uint32_t>  ends;



    Layout (offsets, starts, ends);

    for (size_t u = 0; u < m_unitRoots.size(); u++)
    {
        AppendUnsigned (out, ends[u] - starts[u] - sizeof (uint32_t), sizeof (uint32_t));
        AppendUnsigned (out, kDwarfVersion, sizeof (uint16_t));
        out.push_back (DW_UT_compile);
        out.push_back (m_addressSize);
        AppendUnsigned (out, 0, sizeof (uint32_t));
        AppendDie (out, m_unitRoots[u], offsets, starts[u]);
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildAbbrev
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> DwarfImageBuilder::BuildAbbrev() const
{
    std::vector<Byte>  out;



    for (const Abbrev & abbrev : m_abbrevs)
    {
        AppendUleb (out, abbrev.code);
        AppendUleb (out, abbrev.tag);
        out.push_back (abbrev.hasChildren ? (Byte) 1 : (Byte) 0);

        for (const AttributeSpec & spec : abbrev.attributes)
        {
            AppendUleb (out, spec.attribute);
            AppendUleb (out, spec.form);

            if (spec.form == DW_FORM_implicit_const)
            {
                AppendSleb (out, spec.implicitConst);
            }
        }

        out.push_back (0);
        out.push_back (0);
    }

    out.push_back (0);
    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildLists
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> DwarfImageBuilder::BuildLists (const std::vector<std::vector<Byte>> & lists) const
{
    std::vector<Byte>  body;
    std::vector<Byte>  out;
    uint32_t           at = (uint32_t) (lists.size() * sizeof (uint32_t));



    for (const std::vector<Byte> & list : lists)
    {
        AppendUnsigned (body, at, sizeof (uint32_t));
        at += (uint32_t) list.size();
    }

    for (const std::vector<Byte> & list : lists)
    {
        body.insert (body.end(), list.begin(), list.end());
    }

    AppendUnsigned (out, body.size() + kListsBase - sizeof (uint32_t), sizeof (uint32_t));
    AppendUnsigned (out, kDwarfVersion, sizeof (uint16_t));
    out.push_back (m_addressSize);
    out.push_back (0);
    AppendUnsigned (out, lists.size(), sizeof (uint32_t));
    out.insert (out.end(), body.begin(), body.end());
    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildSections
//
//  Every section the image has, by name: the DWARF sections that have
//  content, then the sections added with AddSection.
//
////////////////////////////////////////////////////////////////////////////////

std::map<std::string, std::vector<Byte>> DwarfImageBuilder::BuildSections() const
{
    std::map<std::string, std::vector<Byte>>  out;
    std::vector<Byte>                         bytes;



    if (!m_dies.empty())
    {
        out[".debug_info"] = BuildInfo();
    }

    if (!m_abbrevs.empty())
    {
        out[".debug_abbrev"] = BuildAbbrev();
    }

    if (!m_str.empty())
    {
        out[".debug_str"] = m_str;

        bytes.clear();
        AppendUnsigned (bytes, m_stringOffsets.size() * sizeof (uint32_t) + sizeof (uint32_t), sizeof (uint32_t));
        AppendUnsigned (bytes, kDwarfVersion, sizeof (uint16_t));
        AppendUnsigned (bytes, 0, sizeof (uint16_t));

        for (uint32_t offset : m_stringOffsets)
        {
            AppendUnsigned (bytes, offset, sizeof (uint32_t));
        }

        out[".debug_str_offsets"] = bytes;
    }

    if (!m_addresses.empty())
    {
        bytes.clear();
        AppendUnsigned (bytes, m_addresses.size() * m_addressSize + sizeof (uint32_t), sizeof (uint32_t));
        AppendUnsigned (bytes, kDwarfVersion, sizeof (uint16_t));
        bytes.push_back (m_addressSize);
        bytes.push_back (0);

        for (uint32_t address : m_addresses)
        {
            AppendUnsigned (bytes, address, m_addressSize);
        }

        out[".debug_addr"] = bytes;
    }

    if (!m_line.empty())
    {
        out[".debug_line"]     = m_line;
        out[".debug_line_str"] = m_lineStr;
    }

    if (!m_rangeLists.empty())
    {
        out[".debug_rnglists"] = BuildLists (m_rangeLists);
    }

    if (!m_locationLists.empty())
    {
        out[".debug_loclists"] = BuildLists (m_locationLists);
    }

    for (const auto & [name, content] : m_sections)
    {
        out[name] = content;
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Build
//
//  The ELF image: header, program headers, section headers, then the segment
//  bytes and the section bytes, so a cut at the end of the buffer cuts a
//  section's bytes.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> DwarfImageBuilder::Build() const
{
    constexpr uint16_t  kTypeExec       = 2;
    constexpr uint32_t  kProgramLoad    = 1;
    constexpr uint32_t  kSectionProgram = 1;
    constexpr uint32_t  kSectionSymtab  = 2;
    constexpr uint32_t  kSectionStrtab  = 3;
    constexpr uint16_t  kSectionAbs     = 0xfff1;
    constexpr int       kBindShift      = 4;
    constexpr Byte      kVersionCurrent = 1;
    constexpr size_t    kIdentSize      = 16;



    std::map<std::string, std::vector<Byte>>                 built    = BuildSections();
    std::vector<std::pair<std::string, std::vector<Byte>>>   sections;
    std::vector<std::pair<uint32_t, uint32_t>>               headers;
    std::vector<Byte>                                         symtab;
    std::vector<Byte>                                         strtab   = { 0 };
    std::vector<Byte>                                         shstrtab = { 0 };
    std::vector<uint32_t>                                     nameAt;
    std::vector<Byte>                                         data;
    std::vector<Byte>                                         out;
    std::vector<uint32_t>                                     segmentAt;
    size_t                                                    dataStart = 0;
    size_t                                                    symtabIndex = 0;



    for (auto & [name, content] : built)
    {
        sections.emplace_back (name, content);
    }

    AppendUnsigned (symtab, 0, kSymbolSize);

    for (const Symbol & symbol : m_symbols)
    {
        AppendUnsigned (symtab, strtab.size(), sizeof (uint32_t));
        strtab.insert (strtab.end(), symbol.name.begin(), symbol.name.end());
        strtab.push_back (0);
        AppendUnsigned (symtab, symbol.value, sizeof (uint32_t));
        AppendUnsigned (symtab, symbol.size, sizeof (uint32_t));
        symtab.push_back ((Byte) ((symbol.binding << kBindShift) | symbol.type));
        symtab.push_back (0);
        AppendUnsigned (symtab, kSectionAbs, sizeof (uint16_t));
    }

    symtabIndex = sections.size() + 1;
    sections.emplace_back (".symtab",   symtab);
    sections.emplace_back (".strtab",   strtab);
    sections.emplace_back (".shstrtab", shstrtab);

    for (auto & [name, content] : sections)
    {
        nameAt.push_back ((uint32_t) sections.back().second.size());
        sections.back().second.insert (sections.back().second.end(), name.begin(), name.end());
        sections.back().second.push_back (0);
    }

    dataStart = kElfHeaderSize + m_segments.size() * kProgramHeaderSize + (sections.size() + 1) * kSectionHeaderSize;

    for (const Segment & segment : m_segments)
    {
        segmentAt.push_back ((uint32_t) (dataStart + data.size()));
        data.insert (data.end(), segment.bytes.begin(), segment.bytes.end());
    }

    for (const auto & [name, content] : sections)
    {
        headers.emplace_back ((uint32_t) (dataStart + data.size()), (uint32_t) content.size());
        data.insert (data.end(), content.begin(), content.end());
    }

    out.push_back (0x7f);
    out.push_back ('E');
    out.push_back ('L');
    out.push_back ('F');
    out.push_back (m_elfClass);
    out.push_back (1);
    out.push_back (kVersionCurrent);
    out.resize (kIdentSize, 0);
    AppendUnsigned (out, kTypeExec, sizeof (uint16_t));
    AppendUnsigned (out, m_machine, sizeof (uint16_t));
    AppendUnsigned (out, kVersionCurrent, sizeof (uint32_t));
    AppendUnsigned (out, m_entry, sizeof (uint32_t));
    AppendUnsigned (out, kElfHeaderSize, sizeof (uint32_t));
    AppendUnsigned (out, kElfHeaderSize + m_segments.size() * kProgramHeaderSize, sizeof (uint32_t));
    AppendUnsigned (out, 0, sizeof (uint32_t));
    AppendUnsigned (out, kElfHeaderSize, sizeof (uint16_t));
    AppendUnsigned (out, kProgramHeaderSize, sizeof (uint16_t));
    AppendUnsigned (out, m_segments.size(), sizeof (uint16_t));
    AppendUnsigned (out, kSectionHeaderSize, sizeof (uint16_t));
    AppendUnsigned (out, sections.size() + 1, sizeof (uint16_t));
    AppendUnsigned (out, sections.size(), sizeof (uint16_t));

    for (size_t i = 0; i < m_segments.size(); i++)
    {
        AppendUnsigned (out, kProgramLoad, sizeof (uint32_t));
        AppendUnsigned (out, segmentAt[i], sizeof (uint32_t));
        AppendUnsigned (out, m_segments[i].address, sizeof (uint32_t));
        AppendUnsigned (out, m_segments[i].address, sizeof (uint32_t));
        AppendUnsigned (out, m_segments[i].bytes.size(), sizeof (uint32_t));
        AppendUnsigned (out, m_segments[i].memorySize, sizeof (uint32_t));
        AppendUnsigned (out, m_segments[i].flags, sizeof (uint32_t));
        AppendUnsigned (out, 1, sizeof (uint32_t));
    }

    AppendUnsigned (out, 0, kSectionHeaderSize);

    for (size_t i = 0; i < sections.size(); i++)
    {
        AppendUnsigned (out, nameAt[i], sizeof (uint32_t));
        AppendUnsigned (out, i + 1 == symtabIndex ? kSectionSymtab : (i + 1 > symtabIndex ? kSectionStrtab : kSectionProgram), sizeof (uint32_t));
        AppendUnsigned (out, 0, sizeof (uint32_t));
        AppendUnsigned (out, 0, sizeof (uint32_t));
        AppendUnsigned (out, headers[i].first, sizeof (uint32_t));
        AppendUnsigned (out, headers[i].second, sizeof (uint32_t));
        AppendUnsigned (out, i + 1 == symtabIndex ? symtabIndex + 1 : 0, sizeof (uint32_t));
        AppendUnsigned (out, 0, sizeof (uint32_t));
        AppendUnsigned (out, 1, sizeof (uint32_t));
        AppendUnsigned (out, i + 1 == symtabIndex ? kSymbolSize : 0, sizeof (uint32_t));
    }

    out.insert (out.end(), data.begin(), data.end());
    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FillSections
//
////////////////////////////////////////////////////////////////////////////////

void DwarfImageBuilder::FillSections (const std::map<std::string, std::vector<Byte>> & built, DwarfSections & out)
{
    auto  get = [&built] (const char * name)
    {
        auto  it = built.find (name);
        return it == built.end() ? std::span<const Byte>() : std::span<const Byte> (it->second);
    };



    out            = DwarfSections();
    out.info       = get (".debug_info");
    out.abbrev     = get (".debug_abbrev");
    out.str        = get (".debug_str");
    out.strOffsets = get (".debug_str_offsets");
    out.line       = get (".debug_line");
    out.lineStr    = get (".debug_line_str");
    out.addr       = get (".debug_addr");
    out.loclists   = get (".debug_loclists");
    out.rnglists   = get (".debug_rnglists");
}
