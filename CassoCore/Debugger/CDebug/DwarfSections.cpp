#include "Pch.h"

#include "Debugger/CDebug/ByteCursor.h"
#include "Debugger/CDebug/DwarfAbbrev.h"
#include "Debugger/CDebug/DwarfSections.h"
#include "Debugger/CDebug/ElfImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FromElf
//
//  The DWARF sections from the ELF sections of the same name. A missing
//  section is an empty span.
//
////////////////////////////////////////////////////////////////////////////////

void DwarfSections::FromElf (const ElfImage & elf, DwarfSections & out)
{
    out            = DwarfSections();
    out.info       = elf.GetSectionBytes (".debug_info");
    out.abbrev     = elf.GetSectionBytes (".debug_abbrev");
    out.str        = elf.GetSectionBytes (".debug_str");
    out.strOffsets = elf.GetSectionBytes (".debug_str_offsets");
    out.line       = elf.GetSectionBytes (".debug_line");
    out.lineStr    = elf.GetSectionBytes (".debug_line_str");
    out.addr       = elf.GetSectionBytes (".debug_addr");
    out.loclists   = elf.GetSectionBytes (".debug_loclists");
    out.rnglists   = elf.GetSectionBytes (".debug_rnglists");
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetStringIn
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfSections::GetStringIn (
    std::span<const Byte>   section,
    uint64_t                offset,
    std::string           & out)
{
    HRESULT     hr     = S_OK;
    ByteCursor  cursor (section, (size_t) offset);
    std::string text   = cursor.ReadCString();
    bool        isCut  = cursor.HasFailed();



    CBR (!isCut);
    out = std::move (text);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetEntryOffset
//
//  The offset of entry `index` in a table of `entrySize`-byte entries that
//  starts at `base`. Fails unless the whole entry is in the section. The base
//  and the index are 64-bit numbers from the file, so their sum could wrap.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfSections::GetEntryOffset (
    std::span<const Byte>   section,
    uint64_t                base,
    uint64_t                index,
    size_t                  entrySize,
    size_t                & out)
{
    HRESULT   hr       = S_OK;
    uint64_t  count    = 0;
    bool      isInside = entrySize != 0 && base <= section.size();



    CBR (isInside);

    count = (section.size() - base) / entrySize;
    CBR (index < count);

    out = (size_t) (base + index * entrySize);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetString
//
//  The strings at an offset in .debug_str and .debug_line_str.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfSections::GetString (uint64_t offset, std::string & out) const
{
    return GetStringIn (str, offset, out);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetLineString
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfSections::GetLineString (uint64_t offset, std::string & out) const
{
    return GetStringIn (lineStr, offset, out);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetStringByIndex
//
//  A DW_FORM_strx string: entry `index` of the unit's .debug_str_offsets
//  contribution, which starts at strOffsetsBase, is an offset in .debug_str.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfSections::GetStringByIndex (
    uint64_t       index,
    uint64_t       strOffsetsBase,
    std::string  & out) const
{
    HRESULT  hr    = S_OK;
    size_t   entry = 0;



    hr = GetEntryOffset (strOffsets, strOffsetsBase, index, kOffsetSize, entry);
    CHR (hr);

    hr = GetString (ByteCursor (strOffsets, entry).ReadU32(), out);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetAddressByIndex
//
//  A DW_FORM_addrx address: entry `index` of the unit's .debug_addr
//  contribution, which starts at addrBase.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfSections::GetAddressByIndex (
    uint64_t    index,
    uint64_t    addrBase,
    Byte        addressSize,
    uint32_t  & out) const
{
    HRESULT     hr      = S_OK;
    ByteCursor  cursor;
    size_t      entry   = 0;
    uint64_t    address = 0;
    bool        isCut   = false;



    hr = GetEntryOffset (addr, addrBase, index, addressSize, entry);
    CHR (hr);

    cursor  = ByteCursor (addr, entry);
    address = cursor.ReadUnsigned (addressSize);
    isCut   = cursor.HasFailed();
    CBR (!isCut);

    out = (uint32_t) address;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetListOffset
//
//  A DW_FORM_loclistx or rnglistx index to the list's offset in its section:
//  the offset table at listsBase contains offsets relative to listsBase.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfSections::GetListOffset (
    std::span<const Byte>   section,
    uint64_t                listsBase,
    uint64_t                index,
    uint64_t              & out) const
{
    HRESULT  hr    = S_OK;
    size_t   entry = 0;



    hr = GetEntryOffset (section, listsBase, index, kOffsetSize, entry);
    CHR (hr);

    out = listsBase + ByteCursor (section, entry).ReadU32();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResolveString
//
//  The text of a string-class value in any of its forms.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfSections::ResolveString (
    const DwarfFormValue  & value,
    uint64_t                strOffsetsBase,
    std::string           & out) const
{
    HRESULT  hr = S_OK;



    switch (value.kind)
    {
        case DwarfValueKind::String:
            out = value.text;
            break;

        case DwarfValueKind::StringOffset:
            hr = GetString (value.unsignedValue, out);
            break;

        case DwarfValueKind::LineStringOffset:
            hr = GetLineString (value.unsignedValue, out);
            break;

        case DwarfValueKind::StringIndex:
            hr = GetStringByIndex (value.unsignedValue, strOffsetsBase, out);
            break;

        default:
            hr = E_FAIL;
            break;
    }

    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResolveAddress
//
//  The address of an address-class value, direct or indexed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfSections::ResolveAddress (
    const DwarfFormValue  & value,
    uint64_t                addrBase,
    Byte                    addressSize,
    uint32_t              & out) const
{
    HRESULT  hr = S_OK;



    switch (value.kind)
    {
        case DwarfValueKind::Address:
            out = (uint32_t) value.unsignedValue;
            break;

        case DwarfValueKind::AddressIndex:
            hr = GetAddressByIndex (value.unsignedValue, addrBase, addressSize, out);
            break;

        default:
            hr = E_FAIL;
            break;
    }

    CHR (hr);

Error:
    return hr;
}
