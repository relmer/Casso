#include "Pch.h"

#include "Debugger/CDebug/ByteCursor.h"
#include "Debugger/CDebug/ElfImage.h"





static constexpr Byte  s_kElfMagic[] = { 0x7f, 'E', 'L', 'F' };





////////////////////////////////////////////////////////////////////////////////
//
//  IsElf
//
////////////////////////////////////////////////////////////////////////////////

bool ElfImage::IsElf (std::span<const Byte> bytes)
{
    if (bytes.size() < sizeof (s_kElfMagic))
    {
        return false;
    }

    return std::equal (std::begin (s_kElfMagic), std::end (s_kElfMagic), bytes.begin());
}





////////////////////////////////////////////////////////////////////////////////
//
//  Parse
//
//  Reads the headers, the PT_LOAD segments, the section table, and the
//  symbols. Any structure outside the buffer fails the parse, and `out` is
//  left empty.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ElfImage::Parse (
    std::span<const Byte>   bytes,
    ElfImage              & out,
    std::string           & error)
{
    HRESULT   hr     = S_OK;
    ElfImage  image;
    Header    header;



    image.m_bytes.assign (bytes.begin(), bytes.end());

    hr = image.ParseHeader (header, error);
    CHR (hr);

    hr = image.ParseSegments (header, error);
    CHR (hr);

    hr = image.ParseSections (header, error);
    CHR (hr);

    hr = image.ParseSymbols (error);
    CHR (hr);

    out = std::move (image);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParseHeader
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ElfImage::ParseHeader (Header & header, std::string & error)
{
    HRESULT     hr          = S_OK;
    ByteCursor  cursor (m_bytes);
    bool  isElf        = IsElf (m_bytes);
    bool  isLongEnough = m_bytes.size() >= kHeaderSize;
    Byte  elfClass     = 0;
    Byte  dataOrder    = 0;



    CBRF (isElf,        error = "The file is not an ELF image: its magic number is wrong.");
    CBRF (isLongEnough, error = "The ELF header is cut short.");

    elfClass  = m_bytes[kClassOffset];
    dataOrder = m_bytes[kDataOffset];

    CBRF (elfClass == kClass32,           error = std::format ("ELF class {} is not supported. Only 32-bit ELF images are read.", elfClass));
    CBRF (dataOrder == kDataLittleEndian, error = "Only little-endian ELF images are read.");

    cursor.SetOffset (kTypeOffset);
    cursor.ReadU16();
    header.machine = cursor.ReadU16();
    cursor.ReadU32();
    header.entry               = cursor.ReadU32();
    header.programHeaderOffset = cursor.ReadU32();
    header.sectionHeaderOffset = cursor.ReadU32();
    cursor.ReadU32();
    cursor.ReadU16();
    header.programHeaderSize  = cursor.ReadU16();
    header.programHeaderCount = cursor.ReadU16();
    header.sectionHeaderSize  = cursor.ReadU16();
    header.sectionHeaderCount = cursor.ReadU16();
    header.sectionNameIndex   = cursor.ReadU16();

    CBRF (header.machine == kMachineMos, error = std::format ("ELF machine {} is not the 6502. Only llvm-mos images (machine {}) are read.", header.machine, kMachineMos));

    m_entry = header.entry;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParseSegments
//
//  Each PT_LOAD entry with its file bytes. A segment with no file bytes, such
//  as .bss, has a memory size and an empty byte vector.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ElfImage::ParseSegments (const Header & header, std::string & error)
{
    HRESULT     hr          = S_OK;
    ByteCursor  cursor;
    ByteCursor  data (m_bytes);
    uint32_t               type        = 0;
    uint32_t               offset      = 0;
    uint32_t               fileSize    = 0;
    ElfSegment             segment;
    bool                   isCut       = false;
    std::span<const Byte>  fileBytes;
    bool                   isEntrySize = header.programHeaderCount == 0 || header.programHeaderSize >= kProgramHeaderSize;



    CBRF (isEntrySize, error = "The ELF program header entries are too small.");

    for (uint16_t i = 0; i < header.programHeaderCount; i++)
    {
        cursor = ByteCursor (m_bytes, (size_t) header.programHeaderOffset + (size_t) i * header.programHeaderSize);

        type    = cursor.ReadU32();
        offset  = cursor.ReadU32();
        segment = ElfSegment();
        segment.virtualAddress  = cursor.ReadU32();
        segment.physicalAddress = cursor.ReadU32();
        fileSize                = cursor.ReadU32();
        segment.memorySize      = cursor.ReadU32();
        segment.flags           = cursor.ReadU32();

        isCut = cursor.HasFailed();
        CBRF (!isCut, error = "An ELF program header lies past the end of the file.");

        if (type != kProgramLoad)
        {
            continue;
        }

        data.SetOffset (offset);
        fileBytes = data.ReadBytes (fileSize);
        isCut     = data.HasFailed();
        CBRF (!isCut, error = std::format ("ELF segment {} lies past the end of the file.", i));

        segment.fileBytes.assign (fileBytes.begin(), fileBytes.end());
        m_segments.push_back (std::move (segment));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParseSections
//
//  The section table and each section's name from the section name table.
//  Every section other than SHT_NOBITS must lie inside the file. A
//  SHT_NOBITS section has no file bytes, so its size becomes 0 and an offset
//  past the end of the file becomes the end of the file.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ElfImage::ParseSections (const Header & header, std::string & error)
{
    HRESULT                hr          = S_OK;
    ByteCursor             cursor;
    std::vector<uint32_t>  nameOffsets;
    ElfSection             section;
    uint32_t               nameOffset  = 0;
    bool                   isEntrySize = header.sectionHeaderCount == 0 || header.sectionHeaderSize >= kSectionHeaderSize;
    bool                   isInFile    = false;
    bool                   isCut       = false;
    bool                   hasNames    = false;
    std::span<const Byte>  names;



    CBRF (isEntrySize, error = "The ELF section header entries are too small.");

    for (uint16_t i = 0; i < header.sectionHeaderCount; i++)
    {
        cursor = ByteCursor (m_bytes, (size_t) header.sectionHeaderOffset + (size_t) i * header.sectionHeaderSize);

        section         = ElfSection();
        nameOffset      = cursor.ReadU32();
        section.type    = cursor.ReadU32();
        cursor.ReadU32();
        section.address = cursor.ReadU32();
        section.offset  = cursor.ReadU32();
        section.size    = cursor.ReadU32();
        section.link    = cursor.ReadU32();

        isCut = cursor.HasFailed();
        CBRF (!isCut, error = "An ELF section header lies past the end of the file.");

        isInFile = section.type == kSectionNoBits || (section.offset <= m_bytes.size() && section.size <= m_bytes.size() - section.offset);
        CBRF (isInFile, error = std::format ("ELF section {} lies past the end of the file.", i));

        if (section.type == kSectionNoBits)
        {
            section.size   = 0;
            section.offset = (uint32_t) std::min ((size_t) section.offset, m_bytes.size());
        }

        nameOffsets.push_back (nameOffset);
        m_sections.push_back (section);
    }

    hasNames = header.sectionNameIndex < m_sections.size();

    if (hasNames)
    {
        names = std::span<const Byte> (m_bytes).subspan (m_sections[header.sectionNameIndex].offset, m_sections[header.sectionNameIndex].size);
    }

    for (size_t i = 0; i < m_sections.size(); i++)
    {
        m_sections[i].name = GetStringAt (names, nameOffsets[i]);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParseSymbols
//
//  Every .symtab entry, with its name from the string table at its sh_link.
//  An image without .symtab has no symbols, which is not an error.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ElfImage::ParseSymbols (std::string & error)
{
    HRESULT                hr        = S_OK;
    const ElfSection     * symtab    = nullptr;
    std::span<const Byte>  strings;
    ByteCursor             cursor;
    ElfSymbol              symbol;
    uint32_t               nameAt    = 0;
    Byte                   info      = 0;
    Byte                   type      = 0;
    Byte                   binding   = 0;
    size_t                 count     = 0;
    bool                   hasLink   = false;



    for (const ElfSection & section : m_sections)
    {
        if (section.type == kSectionSymbolTable)
        {
            symtab = &section;
            break;
        }
    }

    BAIL_OUT_IF (symtab == nullptr, S_OK);

    hasLink = symtab->link < m_sections.size();
    CBRF (hasLink, error = "The ELF symbol table links to a string table that is not there.");

    strings = std::span<const Byte> (m_bytes).subspan (m_sections[symtab->link].offset, m_sections[symtab->link].size);
    cursor  = ByteCursor (std::span<const Byte> (m_bytes).subspan (symtab->offset, symtab->size));
    count   = symtab->size / kSymbolSize;

    for (size_t i = 0; i < count; i++)
    {
        symbol              = ElfSymbol();
        nameAt              = cursor.ReadU32();
        symbol.value        = cursor.ReadU32();
        symbol.size         = cursor.ReadU32();
        info                = cursor.ReadU8();
        cursor.ReadU8();
        symbol.sectionIndex = cursor.ReadU16();
        symbol.name         = GetStringAt (strings, nameAt);

        type    = info & kSymbolTypeMask;
        binding = info >> kSymbolBindShift;

        symbol.isGlobal = binding == kSymbolBindGlobal || binding == kSymbolBindWeak;
        symbol.kind     = type == kSymbolTypeObject   ? ElfSymbolKind::Object   :
                          type == kSymbolTypeFunction ? ElfSymbolKind::Function :
                          type == kSymbolTypeSection  ? ElfSymbolKind::Section  :
                          type == kSymbolTypeFile     ? ElfSymbolKind::File     :
                                                        ElfSymbolKind::Other;

        if (i != 0)
        {
            m_symbols.push_back (std::move (symbol));
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetStringAt
//
//  The zero-terminated string at an offset in a string table, or an empty
//  string for an offset outside it.
//
////////////////////////////////////////////////////////////////////////////////

std::string ElfImage::GetStringAt (std::span<const Byte> table, uint32_t offset)
{
    ByteCursor  cursor (table, offset);
    std::string text   = cursor.ReadCString();



    return cursor.HasFailed() ? std::string() : text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSectionBytes
//
//  A section's bytes, or an empty span when the image has no such section.
//
////////////////////////////////////////////////////////////////////////////////

std::span<const Byte> ElfImage::GetSectionBytes (std::string_view name) const
{
    for (const ElfSection & section : m_sections)
    {
        if (section.name == name)
        {
            return std::span<const Byte> (m_bytes).subspan (section.offset, section.size);
        }
    }

    return {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasSection
//
////////////////////////////////////////////////////////////////////////////////

bool ElfImage::HasSection (std::string_view name) const
{
    return std::any_of (m_sections.begin(), m_sections.end(), [name] (const ElfSection & s) { return s.name == name; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindSymbol
//
////////////////////////////////////////////////////////////////////////////////

const ElfSymbol * ElfImage::FindSymbol (std::string_view name) const
{
    for (const ElfSymbol & symbol : m_symbols)
    {
        if (symbol.name == name)
        {
            return &symbol;
        }
    }

    return nullptr;
}
