#include "Pch.h"

#include "Debugger/CDebug/ByteCursor.h"
#include "Debugger/CDebug/DwarfAbbrev.h"
#include "Debugger/CDebug/DwarfConstants.h"
#include "Debugger/CDebug/DwarfSections.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Parse
//
//  The abbreviation table at `offset` in .debug_abbrev, up to its zero code.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfAbbrev::Parse (
    std::span<const Byte>   section,
    uint64_t                offset,
    DwarfAbbrev           & out,
    std::string           & error)
{
    HRESULT             hr       = S_OK;
    ByteCursor          cursor (section, (size_t) offset);
    DwarfAbbrev         table;
    DwarfAbbreviation   entry;
    DwarfAttributeSpec  spec;
    uint64_t            code     = 0;
    bool                isCut    = cursor.HasFailed();



    CBRF (!isCut, error = std::format ("Abbreviation table offset {:#x} is past the end of .debug_abbrev.", offset));

    for (;;)
    {
        code  = cursor.ReadUleb128();
        isCut = cursor.HasFailed();
        CBRF (!isCut, error = "The abbreviation table has no end.");

        if (code == 0)
        {
            break;
        }

        entry             = DwarfAbbreviation();
        entry.code        = code;
        entry.tag         = (uint32_t) cursor.ReadUleb128();
        entry.hasChildren = cursor.ReadU8() != 0;

        for (;;)
        {
            spec           = DwarfAttributeSpec();
            spec.attribute = (uint32_t) cursor.ReadUleb128();
            spec.form      = (uint32_t) cursor.ReadUleb128();

            if (spec.form == DW_FORM_implicit_const)
            {
                spec.implicitConst = cursor.ReadSleb128();
            }

            isCut = cursor.HasFailed();
            CBRF (!isCut, error = std::format ("Abbreviation {} is cut short.", code));

            if (spec.attribute == 0 && spec.form == 0)
            {
                break;
            }

            entry.attributes.push_back (spec);
        }

        table.m_byCode[code] = std::move (entry);
    }

    out = std::move (table);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Find
//
////////////////////////////////////////////////////////////////////////////////

const DwarfAbbreviation * DwarfAbbrev::Find (uint64_t code) const
{
    auto  it = m_byCode.find (code);



    return it == m_byCode.end() ? nullptr : &it->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadValue
//
//  One attribute value in its form. A form outside DWARF 5's list fails,
//  since its size, and so the position of everything after it, is unknown.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfAbbrev::ReadValue (
    ByteCursor                & cursor,
    const DwarfAttributeSpec  & spec,
    uint64_t                    unitOffset,
    Byte                        addressSize,
    DwarfFormValue            & out,
    std::string               & error)
{
    HRESULT   hr      = S_OK;
    uint32_t  form    = spec.form;
    bool      isKnown = false;
    bool      isCut   = false;



    out = DwarfFormValue();

    if (form == DW_FORM_indirect)
    {
        form = (uint32_t) cursor.ReadUleb128();
    }

    out.form = form;

    if (form == DW_FORM_implicit_const)
    {
        out.kind        = DwarfValueKind::Signed;
        out.signedValue = spec.implicitConst;
        out.unsignedValue = (uint64_t) spec.implicitConst;
        isKnown         = true;
    }
    else
    {
        isKnown = TryReadFixedValue (cursor, form, unitOffset, addressSize, out);
    }

    CBRF (isKnown, error = std::format ("DWARF form {:#x} is not supported.", form));

    isCut = cursor.HasFailed();
    CBRF (!isCut, error = std::format ("A value in DWARF form {:#x} runs past the end of its unit.", form));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryReadFixedValue
//
//  Every form other than implicit_const and indirect. Returns false for a
//  form outside DWARF 5's list.
//
////////////////////////////////////////////////////////////////////////////////

bool DwarfAbbrev::TryReadFixedValue (
    ByteCursor      & cursor,
    uint32_t          form,
    uint64_t          unitOffset,
    Byte              addressSize,
    DwarfFormValue  & out)
{
    bool  isKnown = true;



    switch (form)
    {
        case DW_FORM_addr:      out.kind = DwarfValueKind::Address;      out.unsignedValue = cursor.ReadUnsigned (addressSize); break;
        case DW_FORM_addrx:     out.kind = DwarfValueKind::AddressIndex; out.unsignedValue = cursor.ReadUleb128(); break;
        case DW_FORM_addrx1:    out.kind = DwarfValueKind::AddressIndex; out.unsignedValue = cursor.ReadU8();  break;
        case DW_FORM_addrx2:    out.kind = DwarfValueKind::AddressIndex; out.unsignedValue = cursor.ReadU16(); break;
        case DW_FORM_addrx3:    out.kind = DwarfValueKind::AddressIndex; out.unsignedValue = cursor.ReadU24(); break;
        case DW_FORM_addrx4:    out.kind = DwarfValueKind::AddressIndex; out.unsignedValue = cursor.ReadU32(); break;
        case DW_FORM_data1:     out.kind = DwarfValueKind::Unsigned;     out.unsignedValue = cursor.ReadU8();  break;
        case DW_FORM_data2:     out.kind = DwarfValueKind::Unsigned;     out.unsignedValue = cursor.ReadU16(); break;
        case DW_FORM_data4:     out.kind = DwarfValueKind::Unsigned;     out.unsignedValue = cursor.ReadU32(); break;
        case DW_FORM_data8:     out.kind = DwarfValueKind::Unsigned;     out.unsignedValue = cursor.ReadU64(); break;
        case DW_FORM_data16:    out.kind = DwarfValueKind::Block;        out.block = cursor.ReadBytes (kData16Size); break;
        case DW_FORM_udata:     out.kind = DwarfValueKind::Unsigned;     out.unsignedValue = cursor.ReadUleb128(); break;
        case DW_FORM_sdata:     out.kind = DwarfValueKind::Signed;       out.signedValue   = cursor.ReadSleb128(); break;
        case DW_FORM_flag:      out.kind = DwarfValueKind::Flag;         out.unsignedValue = cursor.ReadU8();  break;
        case DW_FORM_flag_present: out.kind = DwarfValueKind::Flag;      out.unsignedValue = 1;                break;
        case DW_FORM_string:    out.kind = DwarfValueKind::String;       out.text = cursor.ReadCString();      break;
        case DW_FORM_strp:      out.kind = DwarfValueKind::StringOffset; out.unsignedValue = cursor.ReadU32(); break;
        case DW_FORM_line_strp: out.kind = DwarfValueKind::LineStringOffset; out.unsignedValue = cursor.ReadU32(); break;
        case DW_FORM_strx:      out.kind = DwarfValueKind::StringIndex;  out.unsignedValue = cursor.ReadUleb128(); break;
        case DW_FORM_strx1:     out.kind = DwarfValueKind::StringIndex;  out.unsignedValue = cursor.ReadU8();  break;
        case DW_FORM_strx2:     out.kind = DwarfValueKind::StringIndex;  out.unsignedValue = cursor.ReadU16(); break;
        case DW_FORM_strx3:     out.kind = DwarfValueKind::StringIndex;  out.unsignedValue = cursor.ReadU24(); break;
        case DW_FORM_strx4:     out.kind = DwarfValueKind::StringIndex;  out.unsignedValue = cursor.ReadU32(); break;
        case DW_FORM_ref1:      out.kind = DwarfValueKind::Reference;    out.unsignedValue = GetReferenceOffset (unitOffset, cursor.ReadU8());  break;
        case DW_FORM_ref2:      out.kind = DwarfValueKind::Reference;    out.unsignedValue = GetReferenceOffset (unitOffset, cursor.ReadU16()); break;
        case DW_FORM_ref4:      out.kind = DwarfValueKind::Reference;    out.unsignedValue = GetReferenceOffset (unitOffset, cursor.ReadU32()); break;
        case DW_FORM_ref8:      out.kind = DwarfValueKind::Reference;    out.unsignedValue = GetReferenceOffset (unitOffset, cursor.ReadU64()); break;
        case DW_FORM_ref_udata: out.kind = DwarfValueKind::Reference;    out.unsignedValue = GetReferenceOffset (unitOffset, cursor.ReadUleb128()); break;
        case DW_FORM_ref_addr:  out.kind = DwarfValueKind::Reference;    out.unsignedValue = cursor.ReadU32(); break;
        case DW_FORM_sec_offset: out.kind = DwarfValueKind::SectionOffset; out.unsignedValue = cursor.ReadU32(); break;
        case DW_FORM_loclistx:  out.kind = DwarfValueKind::LocationListIndex; out.unsignedValue = cursor.ReadUleb128(); break;
        case DW_FORM_rnglistx:  out.kind = DwarfValueKind::RangeListIndex;    out.unsignedValue = cursor.ReadUleb128(); break;
        case DW_FORM_exprloc:   out.kind = DwarfValueKind::Block;        out.block = cursor.ReadBytes ((size_t) cursor.ReadUleb128()); break;
        case DW_FORM_block:     out.kind = DwarfValueKind::Block;        out.block = cursor.ReadBytes ((size_t) cursor.ReadUleb128()); break;
        case DW_FORM_block1:    out.kind = DwarfValueKind::Block;        out.block = cursor.ReadBytes (cursor.ReadU8());  break;
        case DW_FORM_block2:    out.kind = DwarfValueKind::Block;        out.block = cursor.ReadBytes (cursor.ReadU16()); break;
        case DW_FORM_block4:    out.kind = DwarfValueKind::Block;        out.block = cursor.ReadBytes (cursor.ReadU32()); break;
        default:                isKnown  = false;                        break;
    }

    if (out.kind == DwarfValueKind::Unsigned || out.kind == DwarfValueKind::Flag)
    {
        out.signedValue = (int64_t) out.unsignedValue;
    }
    else if (out.kind == DwarfValueKind::Signed)
    {
        out.unsignedValue = (uint64_t) out.signedValue;
    }

    return isKnown;
}
