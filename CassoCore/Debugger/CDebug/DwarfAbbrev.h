#pragma once

class ByteCursor;





////////////////////////////////////////////////////////////////////////////////
//
//  DwarfAttributeSpec, DwarfAbbreviation
//
//  One entry of .debug_abbrev: the tag, whether the DIE has children, and the
//  attribute and form of each value that follows the DIE's code.
//
////////////////////////////////////////////////////////////////////////////////

struct DwarfAttributeSpec
{
    uint32_t  attribute     = 0;
    uint32_t  form          = 0;
    int64_t   implicitConst = 0;
};



struct DwarfAbbreviation
{
    uint64_t                         code        = 0;
    uint32_t                         tag         = 0;
    bool                             hasChildren = false;
    std::vector<DwarfAttributeSpec>  attributes;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DwarfFormValue
//
//  An attribute value as read, before string and address indexes are
//  resolved: those need the unit's bases, which the unit DIE supplies after
//  some of the unit DIE's values.
//
////////////////////////////////////////////////////////////////////////////////

enum class DwarfValueKind
{
    None,
    Unsigned,
    Signed,
    Flag,
    Address,
    AddressIndex,
    String,
    StringOffset,
    LineStringOffset,
    StringIndex,
    Reference,
    SectionOffset,
    LocationListIndex,
    RangeListIndex,
    Block,
};



struct DwarfFormValue
{
    DwarfValueKind         kind          = DwarfValueKind::None;
    uint32_t               form          = 0;
    uint64_t               unsignedValue = 0;
    int64_t                signedValue   = 0;
    std::span<const Byte>  block;
    std::string            text;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DwarfAbbrev
//
//  One abbreviation table, by code, and the reading of a value in each form
//  llvm-mos writes. References come back as .debug_info offsets, whether the
//  form is unit-relative or not.
//
////////////////////////////////////////////////////////////////////////////////

class DwarfAbbrev
{
public:
    //  The offset of a reference that points outside 64 bits: no DIE is there.
    static constexpr uint64_t  kNoReference = UINT64_MAX;

    static HRESULT  Parse     (std::span<const Byte> section, uint64_t offset, DwarfAbbrev & out, std::string & error);
    static HRESULT  ReadValue (ByteCursor & cursor, const DwarfAttributeSpec & spec, uint64_t unitOffset, Byte addressSize, DwarfFormValue & out, std::string & error);

    //  A unit-relative reference as a .debug_info offset, or kNoReference when
    //  the sum does not fit in 64 bits.
    static uint64_t  GetReferenceOffset (uint64_t unitOffset, uint64_t relative) { return relative <= kNoReference - unitOffset ? unitOffset + relative : kNoReference; }

    const DwarfAbbreviation  * Find     (uint64_t code) const;
    size_t                     GetCount () const { return m_byCode.size(); }

private:
    static constexpr size_t  kData16Size = 16;

    static bool  TryReadFixedValue (ByteCursor & cursor, uint32_t form, uint64_t unitOffset, Byte addressSize, DwarfFormValue & out);

    std::unordered_map<uint64_t, DwarfAbbreviation>  m_byCode;
};
