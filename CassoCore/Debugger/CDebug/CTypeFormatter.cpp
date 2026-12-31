#include "Pch.h"

#include "Debugger/CDebug/CTypeFormatter.h"
#include "Debugger/CDebug/CDebugInfo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::GetUnderlyingType
//
////////////////////////////////////////////////////////////////////////////////

int CTypeFormatter::GetUnderlyingType (const CDebugInfo & info, int type)
{
    size_t  guard = 0;



    while (type >= 0 && type < (int) info.types.size() && guard++ < info.types.size())
    {
        CType::Kind  kind = info.types[type].kind;

        if (kind != CType::Kind::Typedef && kind != CType::Kind::Const && kind != CType::Kind::Volatile)
        {
            break;
        }

        type = info.types[type].target;
    }

    return (type >= 0 && type < (int) info.types.size()) ? type : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::GetTypeName
//
//  C's declarator syntax: `struct ball *`, `const char *`, `unsigned int
//  [3]`, `int (*)(int, int)`. A typedef is written as its name. A name that
//  does not end, such as a pointer to itself, is `<unknown>`.
//
////////////////////////////////////////////////////////////////////////////////

std::string CTypeFormatter::GetTypeName (const CDebugInfo & info, int type)
{
    Nesting      nesting;
    std::string  name    = GetNestedName (info, type, nesting);



    return nesting.isCut ? kpszUnknownName : name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::TryEnter
//
//  One level deeper into a type, unless it is past the limits.
//
////////////////////////////////////////////////////////////////////////////////

bool CTypeFormatter::TryEnter (Nesting & nesting)
{
    if (nesting.isCut || nesting.depth >= Nesting::kMaxDepth || nesting.parts >= Nesting::kMaxParts)
    {
        nesting.isCut = true;
        return false;
    }

    nesting.depth++;
    nesting.parts++;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::GetNestedName
//
////////////////////////////////////////////////////////////////////////////////

std::string CTypeFormatter::GetNestedName (const CDebugInfo & info, int type, Nesting & nesting)
{
    std::string  name = GetDeclaratorName (info, type, "", nesting);



    while (!name.empty() && name.back() == ' ')
    {
        name.pop_back();
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::GetDeclaratorName
//
//  A type's name around an inner declarator: a pointer adds `*` to the
//  inner part, and an array or function adds its suffix, in parentheses
//  when the inner part is a pointer.
//
////////////////////////////////////////////////////////////////////////////////

std::string CTypeFormatter::GetDeclaratorName (const CDebugInfo & info, int type, const std::string & inner, Nesting & nesting)
{
    const CType  * t        = nullptr;
    std::string    name;
    std::string    suffix;
    std::string    wrapped  = inner.starts_with ("*") ? "(" + inner + ")" : inner;



    if (type < 0 || type >= (int) info.types.size())
    {
        return inner.empty() ? "void" : "void " + inner;
    }

    if (!TryEnter (nesting))
    {
        return kpszUnknownName;
    }

    t = &info.types[type];

    switch (t->kind)
    {
        case CType::Kind::Pointer:
            name = GetDeclaratorName (info, t->target, "*" + inner, nesting);
            break;

        case CType::Kind::Const:
        case CType::Kind::Volatile:
            name = std::string (t->kind == CType::Kind::Const ? "const " : "volatile ") + GetDeclaratorName (info, t->target, inner, nesting);
            break;

        case CType::Kind::Array:
            for (uint32_t count : t->dimensions)
            {
                suffix += count == 0 ? std::string ("[]") : std::format ("[{}]", count);
            }

            name = GetDeclaratorName (info, t->target, wrapped.empty() ? suffix : wrapped + suffix, nesting);
            break;

        case CType::Kind::Function:
            name = GetDeclaratorName (info, t->target, wrapped + GetParameterList (info, *t, nesting), nesting);
            break;

        case CType::Kind::Enum:
            name = "enum " + (t->name.empty() ? std::string ("<anonymous>") : t->name) + (inner.empty() ? "" : " " + inner);
            break;

        case CType::Kind::Struct:
        case CType::Kind::Union:
            name = (t->kind == CType::Kind::Struct ? "struct " : "union ") + (t->name.empty() ? std::string ("<anonymous>") : t->name) +
                   (inner.empty() ? "" : " " + inner);
            break;

        default:
            name = (t->name.empty() ? std::string (kpszUnknownName) : t->name) + (inner.empty() ? "" : " " + inner);
            break;
    }

    nesting.depth--;
    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::GetParameterList
//
////////////////////////////////////////////////////////////////////////////////

std::string CTypeFormatter::GetParameterList (const CDebugInfo & info, const CType & function, Nesting & nesting)
{
    std::string  list = "(";



    for (size_t i = 0; i < function.parameterTypes.size() && !nesting.isCut; i++)
    {
        list += (i == 0 ? "" : ", ") + GetNestedName (info, function.parameterTypes[i], nesting);
    }

    if (function.isVariadic)
    {
        list += function.parameterTypes.empty() ? "..." : ", ...";
    }

    return list + ")";
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::GetSize
//
//  At most CValueBytes::kMaxSize. The size of an array with a byteSize of 0 is
//  its dimensions times its element's size, through arrays of arrays. An array
//  that contains itself has no size.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t CTypeFormatter::GetSize (const CDebugInfo & info, int type)
{
    int       underlying = GetUnderlyingType (info, type);
    uint64_t  elements   = 1;
    uint32_t  size       = 0;
    size_t    guard      = 0;



    while (underlying >= 0 && info.types[underlying].kind == CType::Kind::Array && info.types[underlying].byteSize == 0)
    {
        if (info.types[underlying].dimensions.empty() || guard++ >= info.types.size())
        {
            return 0;
        }

        for (uint32_t count : info.types[underlying].dimensions)
        {
            elements = std::min (elements * count, (uint64_t) CValueBytes::kMaxSize);
        }

        underlying = GetUnderlyingType (info, info.types[underlying].target);
    }

    if (underlying < 0)
    {
        return 0;
    }

    size = info.types[underlying].byteSize;

    if (info.types[underlying].kind == CType::Kind::Pointer && size == 0)
    {
        size = kPointerSize;
    }

    return (uint32_t) std::min (elements * size, (uint64_t) CValueBytes::kMaxSize);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::GetElementSize
//
////////////////////////////////////////////////////////////////////////////////

uint32_t CTypeFormatter::GetElementSize (const CDebugInfo & info, int arrayType, uint32_t & count)
{
    int               underlying = GetUnderlyingType (info, arrayType);
    const CType     * array      = nullptr;
    uint64_t          size       = 0;



    count = 0;

    if (underlying < 0 || info.types[underlying].kind != CType::Kind::Array)
    {
        return 0;
    }

    array = &info.types[underlying];
    size  = GetSize (info, array->target);
    count = array->dimensions.empty() ? 0 : array->dimensions[0];

    for (size_t i = 1; i < array->dimensions.size(); i++)
    {
        size = std::min (size * array->dimensions[i], (uint64_t) CValueBytes::kMaxSize);
    }

    return (uint32_t) size;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::IsExpandable
//
////////////////////////////////////////////////////////////////////////////////

bool CTypeFormatter::IsExpandable (const CDebugInfo & info, int type)
{
    int  underlying = GetUnderlyingType (info, type);
    int  target     = -1;



    if (underlying < 0)
    {
        return false;
    }

    switch (info.types[underlying].kind)
    {
        case CType::Kind::Struct:
        case CType::Kind::Union:
        case CType::Kind::Array:
            return true;

        case CType::Kind::Pointer:
            target = GetUnderlyingType (info, info.types[underlying].target);
            return target >= 0 && info.types[target].kind != CType::Kind::Function && GetSize (info, target) > 0;

        default:
            return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::GetMissingText
//
//  Optimized out comes before not available: a value the compiler dropped
//  cannot be read back from the machine at all.
//
////////////////////////////////////////////////////////////////////////////////

std::string CTypeFormatter::GetMissingText (const CValueBytes & value)
{
    bool  isOptimizedOut = std::ranges::any_of (value.states, [] (CByteState state) { return state == CByteState::OptimizedOut; });
    bool  isNotAvailable = std::ranges::any_of (value.states, [] (CByteState state) { return state == CByteState::NotAvailable; });



    if (isOptimizedOut && !value.missingText.empty())
    {
        return kpszNotLive;
    }

    return isOptimizedOut ? kpszOptimizedOut : isNotAvailable ? kpszNotAvailable : "";
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::GetMissingDetail
//
////////////////////////////////////////////////////////////////////////////////

std::string CTypeFormatter::GetMissingDetail (const CValueBytes & value)
{
    bool  isOptimizedOut = std::ranges::any_of (value.states, [] (CByteState state) { return state == CByteState::OptimizedOut; });



    return isOptimizedOut ? value.missingText : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::GetNotLiveDetail
//
//  The place is the first location list entry with a piece in a register or
//  memory. A variable the list never puts anywhere has no detail.
//
////////////////////////////////////////////////////////////////////////////////

std::string CTypeFormatter::GetNotLiveDetail (const CVariableLocation & location, uint32_t pc)
{
    std::string  where;



    for (const CLocationListEntry & entry : location.list.entries)
    {
        where = GetPlaceText (entry.expression);

        if (!where.empty() && !(pc >= entry.begin && pc < entry.end))
        {
            return std::format (kpszNotLiveFormat, where, entry.begin, entry.end);
        }
    }

    return std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::GetPlaceText
//
//  The registers and memory of an expression's pieces, `RC4 and X`; empty
//  when every piece is empty or has no place.
//
////////////////////////////////////////////////////////////////////////////////

std::string CTypeFormatter::GetPlaceText (const CLocationExpression & expression)
{
    std::string  text;



    for (const CLocationPiece & piece : expression.pieces)
    {
        std::string  place;

        switch (piece.kind)
        {
            case CPieceKind::Register:
                place = CRegisterMap::GetName (piece.reg);
                break;

            case CPieceKind::Address:
                place = std::format ("${:04X}", piece.address);
                break;

            case CPieceKind::FrameOffset:
            case CPieceKind::RegisterOffset:
            case CPieceKind::ComputedAddress:
                place = "the stack";
                break;

            default:
                break;
        }

        if (!place.empty() && text.find (place) == std::string::npos)
        {
            text += (text.empty() ? "" : " and ") + place;
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::FormatValue
//
//  A struct, union, or array is a summary of its parts, each part's
//  missing bytes reading as that part's state; anything else reads as its
//  state when any byte is missing.
//
////////////////////////////////////////////////////////////////////////////////

std::string CTypeFormatter::FormatValue (const CDebugInfo & info, int type, const CValueBytes & value, const SymbolLookup & lookup)
{
    Nesting  nesting;



    return FormatNested (info, type, value, lookup, nesting);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::FormatNested
//
//  FormatValue for a value or one of its parts. A part past the nesting
//  limits is `{...}`.
//
////////////////////////////////////////////////////////////////////////////////

std::string CTypeFormatter::FormatNested (const CDebugInfo & info, int type, const CValueBytes & value, const SymbolLookup & lookup, Nesting & nesting)
{
    int          underlying = GetUnderlyingType (info, type);
    std::string  missing    = GetMissingText (value);
    std::string  text;
    uint32_t     size       = 0;



    if (underlying >= 0)
    {
        switch (info.types[underlying].kind)
        {
            case CType::Kind::Struct:
            case CType::Kind::Union:
            case CType::Kind::Array:
                if (!TryEnter (nesting))
                {
                    return "{...}";
                }

                text = info.types[underlying].kind == CType::Kind::Array ? FormatArray     (info, underlying, value, lookup, nesting)
                                                                         : FormatAggregate (info, info.types[underlying], value, lookup, nesting);
                nesting.depth--;
                return text;

            case CType::Kind::Unsupported:
            case CType::Kind::Function:
                return missing.empty() ? FormatRawBytes (value) : missing;

            default:
                break;
        }
    }

    if (!missing.empty())
    {
        return missing;
    }

    size = (uint32_t) value.bytes.size();

    if (underlying < 0 || size == 0 || size > kMaxIntegerBytes)
    {
        return FormatRawBytes (value);
    }

    return FormatScalar (info, type, GetUnsigned (value.bytes), size * kBitsPerByte, lookup);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::FormatScalar
//
//  `raw` is the value's `bitCount` bits. A character type is formatted as
//  its code and the character, except through a typedef such as uint8_t,
//  which is formatted as a number.
//
////////////////////////////////////////////////////////////////////////////////

std::string CTypeFormatter::FormatScalar (const CDebugInfo & info, int type, uint64_t raw, uint32_t bitCount, const SymbolLookup & lookup)
{
    int             underlying = GetUnderlyingType (info, type);
    const CType   & t          = info.types[underlying];
    int64_t         signedRaw  = SignExtend (raw, bitCount);
    std::string     symbol;
    int             outer      = type;
    size_t          guard      = 0;



    while (outer >= 0 && guard++ < info.types.size() && (info.types[outer].kind == CType::Kind::Const || info.types[outer].kind == CType::Kind::Volatile))
    {
        outer = info.types[outer].target;
    }

    switch (t.kind)
    {
        case CType::Kind::Pointer:
            if (raw != 0 && lookup && lookup ((Word) raw, symbol))
            {
                return std::format ("${:04X} {}", raw, symbol);
            }

            return std::format ("${:04X}", raw);

        case CType::Kind::Enum:
            for (const CEnumerator & enumerator : t.enumerators)
            {
                if (enumerator.value == signedRaw || (uint64_t) enumerator.value == raw)
                {
                    return enumerator.name;
                }
            }

            return std::to_string (raw);

        case CType::Kind::Base:
            break;

        default:
            return std::to_string (raw);
    }

    switch (t.encoding)
    {
        case CBaseEncoding::Signed:
            return std::to_string (signedRaw);

        case CBaseEncoding::SignedChar:
        case CBaseEncoding::UnsignedChar:
            if (outer >= 0 && info.types[outer].kind == CType::Kind::Typedef)
            {
                return t.encoding == CBaseEncoding::SignedChar ? std::to_string (signedRaw) : std::to_string (raw);
            }

            return FormatCharacter (t.encoding == CBaseEncoding::SignedChar ? signedRaw : (int64_t) raw);

        case CBaseEncoding::Boolean:
            return raw != 0 ? "true" : "false";

        case CBaseEncoding::Address:
            return std::format ("${:04X}", raw);

        case CBaseEncoding::Float:
        case CBaseEncoding::None:
        {
            CValueBytes  bytes;

            for (uint32_t i = 0; i < bitCount / kBitsPerByte; i++)
            {
                bytes.bytes.push_back ((Byte) (raw >> (i * kBitsPerByte)));
            }

            return FormatRawBytes (bytes);
        }

        default:
            return std::to_string (raw);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::FormatCharacter
//
////////////////////////////////////////////////////////////////////////////////

std::string CTypeFormatter::FormatCharacter (int64_t code)
{
    constexpr int  kByteMask = 0xFF;
    char           ch        = (char) (code & kByteMask);



    if (ch >= kFirstPrintable && ch <= kLastPrintable && ch != '\'' && ch != '\\')
    {
        return std::format ("{} '{}'", code, ch);
    }

    return std::format ("{} '\\x{:02X}'", code, code & kByteMask);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::FormatRawBytes
//
////////////////////////////////////////////////////////////////////////////////

std::string CTypeFormatter::FormatRawBytes (const CValueBytes & value)
{
    std::string  text;



    for (Byte byte : value.bytes)
    {
        text += std::format ("{}{:02X}", text.empty() ? "" : " ", byte);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::FormatAggregate
//
//  `{x=5, y=3}`: each member by its type, a bit field by its bits.
//
////////////////////////////////////////////////////////////////////////////////

std::string CTypeFormatter::FormatAggregate (const CDebugInfo & info, const CType & type, const CValueBytes & value, const SymbolLookup & lookup, Nesting & nesting)
{
    std::string  text = "{";



    for (size_t i = 0; i < type.members.size(); i++)
    {
        const CMember  & member = type.members[i];
        uint32_t         size   = member.bitSize != 0 ? (member.bitOffset + member.bitSize + kBitsPerByte - 1) / kBitsPerByte
                                                      : GetSize (info, member.type);
        CValueBytes      part   = Slice (value, member.offset, size);



        if (i == kMaxSummaryItems)
        {
            text += ", ...";
            break;
        }

        text += std::format ("{}{}=", i == 0 ? "" : ", ", member.name);
        text += member.bitSize != 0 ? FormatBitField (info, member, part) : FormatNested (info, member.type, part, lookup, nesting);
    }

    return text + "}";
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::FormatArray
//
////////////////////////////////////////////////////////////////////////////////

std::string CTypeFormatter::FormatArray (const CDebugInfo & info, int arrayType, const CValueBytes & value, const SymbolLookup & lookup, Nesting & nesting)
{
    uint32_t       count       = 0;
    uint32_t       elementSize = GetElementSize (info, arrayType, count);
    const CType  & array       = info.types[GetUnderlyingType (info, arrayType)];
    std::string    text        = "{";
    int            element     = array.target;
    std::string    rowType;



    if (elementSize == 0 || count == 0)
    {
        return "{...}";
    }

    //  A dimension after the first makes each element an array itself, which
    //  reads as a summary: `{3 x uint8_t[4]}`.
    if (array.dimensions.size() > 1)
    {
        rowType = GetTypeName (info, array.target);

        for (size_t i = 1; i < array.dimensions.size(); i++)
        {
            rowType += std::format ("[{}]", array.dimensions[i]);
        }

        return std::format ("{{{} x {}}}", count, rowType);
    }

    for (uint32_t i = 0; i < count; i++)
    {
        if (i == kMaxSummaryItems)
        {
            text += ", ...";
            break;
        }

        text += (i == 0 ? "" : ", ") + FormatNested (info, element, Slice (value, i * elementSize, elementSize), lookup, nesting);
    }

    return text + "}";
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::FormatBitField
//
////////////////////////////////////////////////////////////////////////////////

std::string CTypeFormatter::FormatBitField (const CDebugInfo & info, const CMember & member, const CValueBytes & storage)
{
    std::string  missing = GetMissingText (storage);
    uint64_t     raw     = 0;



    if (!missing.empty())
    {
        return missing;
    }

    raw = GetBits (storage.bytes, member.bitOffset, member.bitSize);

    if (GetUnderlyingType (info, member.type) < 0)
    {
        return std::to_string (raw);
    }

    return FormatScalar (info, member.type, raw, member.bitSize, nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::GetBits
//
//  Bits count from the low bit of the first byte. Bits past the 64th are
//  left out.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t CTypeFormatter::GetBits (std::span<const Byte> storage, uint32_t bitOffset, uint32_t bitSize)
{
    uint64_t  value = 0;



    for (uint32_t i = 0; i < bitSize && i < kMaxIntegerBits; i++)
    {
        uint32_t  bit  = bitOffset + i;
        size_t    byte = bit / kBitsPerByte;

        if (byte < storage.size() && (storage[byte] >> (bit % kBitsPerByte)) & 1)
        {
            value |= (uint64_t) 1 << i;
        }
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::SetBits
//
////////////////////////////////////////////////////////////////////////////////

void CTypeFormatter::SetBits (std::span<Byte> storage, uint32_t bitOffset, uint32_t bitSize, uint64_t value)
{
    for (uint32_t i = 0; i < bitSize && i < kMaxIntegerBits; i++)
    {
        uint32_t  bit  = bitOffset + i;
        size_t    byte = bit / kBitsPerByte;
        Byte      mask = (Byte) (1 << (bit % kBitsPerByte));

        if (byte >= storage.size())
        {
            break;
        }

        storage[byte] = ((value >> i) & 1) ? (Byte) (storage[byte] | mask) : (Byte) (storage[byte] & ~mask);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::Slice
//
//  Bytes past the value's end are not available.
//
////////////////////////////////////////////////////////////////////////////////

CValueBytes CTypeFormatter::Slice (const CValueBytes & value, uint32_t offset, uint32_t size)
{
    CValueBytes  part;



    part.missingText = value.missingText;

    for (size_t i = offset; i < (size_t) offset + size; i++)
    {
        part.bytes.push_back (i < value.bytes.size() ? value.bytes[i] : 0);
        part.states.push_back (i < value.states.size() ? value.states[i] : CByteState::NotAvailable);
    }

    return part;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::GetUnsigned
//
////////////////////////////////////////////////////////////////////////////////

uint64_t CTypeFormatter::GetUnsigned (std::span<const Byte> bytes)
{
    uint64_t  value = 0;



    for (size_t i = 0; i < bytes.size() && i < kMaxIntegerBytes; i++)
    {
        value |= (uint64_t) bytes[i] << (i * kBitsPerByte);
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::SignExtend
//
////////////////////////////////////////////////////////////////////////////////

int64_t CTypeFormatter::SignExtend (uint64_t value, uint32_t bitCount)
{
    constexpr uint32_t  kAllBits = sizeof (uint64_t) * kBitsPerByte;
    uint32_t            shift    = 0;



    if (bitCount == 0 || bitCount >= kAllBits)
    {
        return (int64_t) value;
    }

    shift = kAllBits - bitCount;
    return ((int64_t) (value << shift)) >> shift;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::IsSignedType
//
////////////////////////////////////////////////////////////////////////////////

bool CTypeFormatter::IsSignedType (const CDebugInfo & info, int type)
{
    int  underlying = GetUnderlyingType (info, type);



    if (underlying < 0)
    {
        return false;
    }

    if (info.types[underlying].kind == CType::Kind::Enum)
    {
        return std::ranges::any_of (info.types[underlying].enumerators, [] (const CEnumerator & e) { return e.value < 0; });
    }

    return info.types[underlying].kind == CType::Kind::Base &&
           (info.types[underlying].encoding == CBaseEncoding::Signed || info.types[underlying].encoding == CBaseEncoding::SignedChar);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::TryParseInteger
//
//  A value typed for an integer, character, Boolean, enum, or pointer type.
//  A number above INT64_MAX is accepted only for an unsigned 8-byte type, and
//  `value` has its 64 bits.
//
////////////////////////////////////////////////////////////////////////////////

bool CTypeFormatter::TryParseInteger (const CDebugInfo & info, int type, const std::string & text, int64_t & value, std::string & error)
{
    constexpr int           kHex       = 16;
    constexpr int           kDecimal   = 10;
    constexpr size_t        kQuoted    = 3;   // 'c'
    constexpr uint64_t      kMaxSigned = (uint64_t) INT64_MAX;
    int                     underlying = GetUnderlyingType (info, type);
    std::string             trimmed    = text;
    std::string_view        digits;
    int                     base       = kDecimal;
    bool                    isNegative = false;
    bool                    isWide     = GetSize (info, type) == kMaxIntegerBytes && !IsSignedType (info, type);
    uint64_t                magnitude  = 0;
    uint64_t                limit      = 0;
    std::from_chars_result  parsed     = {};



    trimmed.erase (0, std::min (trimmed.size(), trimmed.find_first_not_of (" \t")));
    trimmed.erase (trimmed.find_last_not_of (" \t") + 1);

    if (underlying >= 0 && info.types[underlying].kind == CType::Kind::Enum)
    {
        for (const CEnumerator & enumerator : info.types[underlying].enumerators)
        {
            if (enumerator.name == trimmed)
            {
                value = enumerator.value;
                return true;
            }
        }
    }

    if (trimmed == "true" || trimmed == "false")
    {
        value = trimmed == "true" ? 1 : 0;
        return true;
    }

    if (trimmed.size() == kQuoted && trimmed.front() == '\'' && trimmed.back() == '\'')
    {
        value = (unsigned char) trimmed[1];
        return true;
    }

    digits     = trimmed;
    isNegative = digits.starts_with ("-");
    digits.remove_prefix (isNegative ? 1 : 0);

    if (digits.starts_with ("0x") || digits.starts_with ("0X"))
    {
        digits.remove_prefix (2);
        base = kHex;
    }
    else if (digits.starts_with ("$"))
    {
        digits.remove_prefix (1);
        base = kHex;
    }

    parsed = std::from_chars (digits.data(), digits.data() + digits.size(), magnitude, base);
    limit  = isNegative ? kMaxSigned + 1 : isWide ? UINT64_MAX : kMaxSigned;

    if (digits.empty() || parsed.ptr != digits.data() + digits.size())
    {
        error = std::format ("'{}' isn't a value for {}.", trimmed, GetTypeName (info, type));
        return false;
    }

    if (parsed.ec == std::errc::result_out_of_range || magnitude > limit)
    {
        error = std::format ("{} is out of range for {}.", trimmed, GetTypeName (info, type));
        return false;
    }

    value = (int64_t) (isNegative ? 0 - magnitude : magnitude);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter::TryParseValue
//
//  The value's bytes, little-endian, when it fits the type: within the
//  signed range for a signed type, the unsigned range for any other.
//
////////////////////////////////////////////////////////////////////////////////

bool CTypeFormatter::TryParseValue (const CDebugInfo & info, int type, const std::string & text, std::vector<Byte> & bytes, std::string & error)
{
    int          underlying = GetUnderlyingType (info, type);
    uint32_t     size       = GetSize (info, type);
    int64_t      value      = 0;
    bool         isSigned   = IsSignedType (info, type);
    uint32_t     bits       = size * kBitsPerByte;
    int64_t      lowest     = 0;
    int64_t      highest    = 0;
    bool         isWide     = size == kMaxIntegerBytes;
    bool         isNegative = text.find ('-') < text.find_first_not_of (" \t-");
    CType::Kind  kind       = underlying >= 0 ? info.types[underlying].kind : CType::Kind::Unsupported;



    bytes.clear();

    if (kind == CType::Kind::Struct || kind == CType::Kind::Union || kind == CType::Kind::Array)
    {
        error = "Edit one of its members instead.";
        return false;
    }

    if (kind == CType::Kind::Unsupported || kind == CType::Kind::Function || size == 0 || size > kMaxIntegerBytes ||
        (kind == CType::Kind::Base && (info.types[underlying].encoding == CBaseEncoding::Float || info.types[underlying].encoding == CBaseEncoding::None)))
    {
        error = std::format ("A {} value can't be edited.", GetTypeName (info, type));
        return false;
    }

    if (!TryParseInteger (info, type, text, value, error))
    {
        return false;
    }

    //  TryParseInteger has checked the range of an 8-byte type, except for a
    //  negative number for an unsigned one.
    lowest  = isWide ? (isSigned || !isNegative ? INT64_MIN : 0) : isSigned ? -((int64_t) 1 << (bits - 1)) : 0;
    highest = isWide ? INT64_MAX : isSigned ? ((int64_t) 1 << (bits - 1)) - 1 : ((int64_t) 1 << bits) - 1;

    if (value < lowest || value > highest)
    {
        error = std::format ("{} is out of range for {}.", value, GetTypeName (info, type));
        return false;
    }

    for (uint32_t i = 0; i < size; i++)
    {
        bytes.push_back ((Byte) ((uint64_t) value >> (i * kBitsPerByte)));
    }

    return true;
}
