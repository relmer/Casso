#pragma once

class ElfImage;
struct DwarfFormValue;





////////////////////////////////////////////////////////////////////////////////
//
//  DwarfSections
//
//  The DWARF 5 sections of an image, and the lookups into the string,
//  string offset, address, and list offset tables. Only the 32-bit DWARF
//  format is read, so every section offset is four bytes.
//
//  The spans point into the ElfImage they came from, which must outlive them.
//
////////////////////////////////////////////////////////////////////////////////

class DwarfSections
{
public:
    static constexpr size_t  kOffsetSize = 4;

    static void  FromElf (const ElfImage & elf, DwarfSections & out);

    HRESULT  GetString           (uint64_t offset, std::string & out) const;
    HRESULT  GetLineString       (uint64_t offset, std::string & out) const;
    HRESULT  GetStringByIndex    (uint64_t index, uint64_t strOffsetsBase, std::string & out) const;
    HRESULT  GetAddressByIndex   (uint64_t index, uint64_t addrBase, Byte addressSize, uint32_t & out) const;
    HRESULT  GetListOffset       (std::span<const Byte> section, uint64_t listsBase, uint64_t index, uint64_t & out) const;
    HRESULT  ResolveString       (const DwarfFormValue & value, uint64_t strOffsetsBase, std::string & out) const;
    HRESULT  ResolveAddress      (const DwarfFormValue & value, uint64_t addrBase, Byte addressSize, uint32_t & out) const;

    std::span<const Byte>  info;
    std::span<const Byte>  abbrev;
    std::span<const Byte>  str;
    std::span<const Byte>  strOffsets;
    std::span<const Byte>  line;
    std::span<const Byte>  lineStr;
    std::span<const Byte>  addr;
    std::span<const Byte>  loclists;
    std::span<const Byte>  rnglists;

private:
    static HRESULT  GetStringIn    (std::span<const Byte> section, uint64_t offset, std::string & out);
    static HRESULT  GetEntryOffset (std::span<const Byte> section, uint64_t base, uint64_t index, size_t entrySize, size_t & out);
};
