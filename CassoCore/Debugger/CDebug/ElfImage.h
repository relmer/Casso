#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  ElfSegment, ElfSection, ElfSymbol
//
////////////////////////////////////////////////////////////////////////////////

struct ElfSegment
{
    uint32_t           physicalAddress = 0;
    uint32_t           virtualAddress  = 0;
    uint32_t           memorySize      = 0;
    uint32_t           flags           = 0;
    std::vector<Byte>  fileBytes;
};



struct ElfSection
{
    std::string  name;
    uint32_t     type    = 0;
    uint32_t     address = 0;
    size_t       offset  = 0;
    size_t       size    = 0;
    uint32_t     link    = 0;
};



enum class ElfSymbolKind
{
    Other,
    Object,
    Function,
    Section,
    File,
};



struct ElfSymbol
{
    std::string    name;
    uint32_t       value        = 0;
    uint32_t       size         = 0;
    uint16_t       sectionIndex = 0;
    ElfSymbolKind  kind         = ElfSymbolKind::Other;
    bool           isGlobal     = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ElfImage
//
//  An ELF32 little-endian executable for the 6502 (EM_MOS), as llvm-mos links
//  it: the entry point, the PT_LOAD segments, the sections by name, and the
//  .symtab symbols. The image has a copy of the bytes, so section spans stay
//  valid for the life of the object.
//
////////////////////////////////////////////////////////////////////////////////

class ElfImage
{
public:
    static constexpr uint16_t  kMachineMos     = 6502;
    static constexpr uint32_t  kSegmentExecute = 0x1;
    static constexpr uint32_t  kSegmentWrite   = 0x2;
    static constexpr uint32_t  kSegmentRead    = 0x4;

    static HRESULT  Parse (std::span<const Byte> bytes, ElfImage & out, std::string & error);

    //  Whether the bytes begin with the ELF magic number.
    static bool  IsElf (std::span<const Byte> bytes);

    uint32_t                           GetEntry        () const { return m_entry; }
    const std::vector<ElfSegment>    & GetSegments     () const { return m_segments; }
    const std::vector<ElfSection>    & GetSections     () const { return m_sections; }
    const std::vector<ElfSymbol>     & GetSymbols      () const { return m_symbols; }
    std::span<const Byte>              GetSectionBytes (std::string_view name) const;
    bool                               HasSection      (std::string_view name) const;
    const ElfSymbol                  * FindSymbol      (std::string_view name) const;

private:
    static constexpr size_t    kHeaderSize          = 52;
    static constexpr size_t    kProgramHeaderSize   = 32;
    static constexpr size_t    kSectionHeaderSize   = 40;
    static constexpr size_t    kSymbolSize          = 16;
    static constexpr Byte      kClass32             = 1;
    static constexpr Byte      kDataLittleEndian    = 1;
    static constexpr size_t    kClassOffset         = 4;
    static constexpr size_t    kDataOffset          = 5;
    static constexpr size_t    kTypeOffset          = 16;
    static constexpr uint32_t  kProgramLoad         = 1;
    static constexpr uint32_t  kSectionSymbolTable  = 2;
    static constexpr uint32_t  kSectionNoBits       = 8;
    static constexpr Byte      kSymbolTypeMask      = 0xf;
    static constexpr int       kSymbolBindShift     = 4;
    static constexpr Byte      kSymbolBindGlobal    = 1;
    static constexpr Byte      kSymbolBindWeak      = 2;
    static constexpr Byte      kSymbolTypeObject    = 1;
    static constexpr Byte      kSymbolTypeFunction  = 2;
    static constexpr Byte      kSymbolTypeSection   = 3;
    static constexpr Byte      kSymbolTypeFile      = 4;

    struct Header
    {
        uint32_t  entry                 = 0;
        uint32_t  programHeaderOffset   = 0;
        uint32_t  sectionHeaderOffset   = 0;
        uint16_t  machine               = 0;
        uint16_t  programHeaderSize     = 0;
        uint16_t  programHeaderCount    = 0;
        uint16_t  sectionHeaderSize     = 0;
        uint16_t  sectionHeaderCount    = 0;
        uint16_t  sectionNameIndex      = 0;
    };

    HRESULT             ParseHeader   (Header & header, std::string & error);
    HRESULT             ParseSegments (const Header & header, std::string & error);
    HRESULT             ParseSections (const Header & header, std::string & error);
    HRESULT             ParseSymbols  (std::string & error);
    static std::string  GetStringAt   (std::span<const Byte> table, uint32_t offset);

    std::vector<Byte>        m_bytes;
    uint32_t                 m_entry = 0;
    std::vector<ElfSegment>  m_segments;
    std::vector<ElfSection>  m_sections;
    std::vector<ElfSymbol>   m_symbols;
};
