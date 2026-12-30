#include "Pch.h"

#include "Debugger/Pascal/PascalType.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::PascalTypes
//
////////////////////////////////////////////////////////////////////////////////

PascalTypes::PascalTypes()
{
    PascalType  type;



    Add (type);

    type.kind       = PascalType::Kind::Integer;
    type.identifier = "INTEGER";
    type.first      = INT16_MIN;
    type.last       = INT16_MAX;
    Add (type);

    type.kind       = PascalType::Kind::Real;
    type.identifier = "REAL";
    type.first      = 0;
    type.last       = 0;
    type.size       = 2;
    Add (type);

    type.kind       = PascalType::Kind::Boolean;
    type.identifier = "BOOLEAN";
    type.last       = 1;
    type.size       = 1;
    type.bits       = 1;
    Add (type);

    type.kind       = PascalType::Kind::Char;
    type.identifier = "CHAR";
    type.last       = UINT8_MAX;
    type.bits       = kCharBits;
    Add (type);

    constexpr int  kStringLength = 80;

    SetIdentifier (MakeString (kStringLength), "STRING");
    SetIdentifier (MakeFile   (kChar),         "TEXT");
    SetIdentifier (MakeFile   (kChar),         "INTERACTIVE");
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::Add
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypes::Add (PascalType type)
{
    m_types.push_back (std::move (type));
    return (int) m_types.size() - 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::CountBits
//
//  The bits of the largest ordinal, at least one.
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypes::CountBits (int last)
{
    return (std::max) (1, (int) std::bit_width ((unsigned) last));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::MakeUnknown
//
//  The words of a type that couldn't be read.
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypes::MakeUnknown (int size)
{
    PascalType  type;



    type.size = size;
    return Add (std::move (type));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::MakeSubrange
//
//  One with a negative number, or that needs every bit of a word, takes a word.
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypes::MakeSubrange (int base, int first, int last)
{
    PascalType  type;
    int         bits = (first >= 0) ? CountBits (last) : 0;



    if (!IsOrdinal (base) || first > last)
    {
        return kUnknown;
    }

    type.kind  = PascalType::Kind::Subrange;
    type.base  = GetHost (base);
    type.first = first;
    type.last  = last;
    type.bits  = (bits < kWordBits) ? bits : 0;
    return Add (std::move (type));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::MakeEnumeration
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypes::MakeEnumeration (std::vector<std::string> identifiers)
{
    PascalType  type;



    if (identifiers.empty())
    {
        return kUnknown;
    }

    type.kind        = PascalType::Kind::Enumeration;
    type.last        = (int) identifiers.size() - 1;
    type.bits        = CountBits (type.last);
    type.identifiers = std::move (identifiers);
    return Add (std::move (type));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::MakeSet
//
//  A set has a bit for each ordinal from 0, not from the first one of its type.
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypes::MakeSet (int base)
{
    const PascalType  & of   = Get (base);
    PascalType          type;
    int                 bits = of.last + 1;



    if (!IsOrdinal (base) || of.first < 0 || of.last > kMaxSetOrdinal)
    {
        return kUnknown;
    }

    type.kind = PascalType::Kind::Set;
    type.base = base;
    type.size = (bits + kWordBits - 1) / kWordBits;
    type.bits = (bits < kWordBits) ? bits : 0;
    return Add (std::move (type));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::MakeArray
//
//  A packed array has two or more elements in a word, or one in each as an array
//  that is not packed has.
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypes::MakeArray (int index, int element, bool isPacked)
{
    const PascalType  & range = Get (index);
    const PascalType  & of    = Get (element);
    PascalType          type;
    int64_t             count = (int64_t) range.last - range.first + 1;
    int                 fits  = (isPacked && of.bits > 0) ? kWordBits / of.bits : 1;
    int64_t             size  = (fits > 1) ? (count + fits - 1) / fits : count * of.size;



    if (!IsOrdinal (index) || !IsType (element) || size > kMaxSize)
    {
        return kUnknown;
    }

    type.kind     = PascalType::Kind::Array;
    type.first    = range.first;
    type.last     = range.last;
    type.index    = index;
    type.base     = element;
    type.isPacked = isPacked;
    type.perWord  = (fits > 1) ? fits : 0;
    type.size     = (int) size;
    return Add (std::move (type));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::MakeRecord
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypes::MakeRecord (std::vector<PascalField> fields, int size, bool isPacked)
{
    PascalType  type;



    if (size > kMaxSize)
    {
        return kUnknown;
    }

    type.kind     = PascalType::Kind::Record;
    type.size     = size;
    type.isPacked = isPacked;
    type.fields   = std::move (fields);
    return Add (std::move (type));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::MakePointer
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypes::MakePointer (int target)
{
    PascalType  type;



    type.kind = PascalType::Kind::Pointer;
    type.base = target;
    return Add (std::move (type));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::SetApple3
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypes::SetApple3()
{
    m_isApple3 = true;

    for (int type : { kText, kInteractive })
    {
        m_types[(size_t) type].size = GetFileBufferStart() + Get (kChar).size;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::MakeFile
//
//  An element of -1 is a FILE with no type.
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypes::MakeFile (int element)
{
    PascalType  type;



    type.kind = PascalType::Kind::File;
    type.base = element;
    type.size = IsType (element) ? GetFileBufferStart() + Get (element).size : GetFileStateSize();
    return Add (std::move (type));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::MakeString
//
//  A length byte, and then the characters.
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypes::MakeString (int length)
{
    PascalType  type;



    if (length < 1 || length > kMaxStringLength)
    {
        return kUnknown;
    }

    type.kind   = PascalType::Kind::String;
    type.length = length;
    type.size   = length / kCharsPerWord + 1;
    return Add (std::move (type));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::MakeLongInteger
//
//  A word with the sign, and then the digits, four in a word.
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypes::MakeLongInteger (int digits)
{
    PascalType  type;



    if (digits < 1 || digits > kMaxLongDigits)
    {
        return kUnknown;
    }

    type.kind   = PascalType::Kind::LongInteger;
    type.length = digits;
    type.size   = (digits + kDigitsPerWord - 1) / kDigitsPerWord + 1;
    return Add (std::move (type));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::SetIdentifier
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypes::SetIdentifier (int type, const std::string & identifier)
{
    PascalType  copy;



    if (!IsType (type) || type == kUnknown)
    {
        return kUnknown;
    }

    if (m_types[(size_t) type].identifier.empty())
    {
        m_types[(size_t) type].identifier = identifier;
        return type;
    }

    copy            = m_types[(size_t) type];
    copy.identifier = identifier;
    return Add (std::move (copy));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::IsWithin
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTypes::IsWithin (const PascalPart & part, const PascalPart & whole, const PascalTypes & types)
{
    int  at    = part.offset * kWordBits + part.bitOffset;
    int  first = whole.offset * kWordBits + whole.bitOffset;
    int  width = (whole.bitWidth > 0) ? whole.bitWidth : (std::max) (1, types.Get (whole.type).size) * kWordBits;



    return at >= first && at < first + width;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::GetHost
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypes::GetHost (int type) const
{
    //  A subrange's base is a host already.
    return (Get (type).kind == PascalType::Kind::Subrange) ? Get (type).base : type;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::IsOrdinal
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTypes::IsOrdinal (int type) const
{
    PascalType::Kind  kind = IsType (type) ? Get (GetHost (type)).kind : PascalType::Kind::Unknown;



    return kind == PascalType::Kind::Integer || kind == PascalType::Kind::Boolean ||
           kind == PascalType::Kind::Char    || kind == PascalType::Kind::Enumeration;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::IsStructured
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTypes::IsStructured (int type) const
{
    PascalType::Kind  kind = Get (type).kind;



    return kind == PascalType::Kind::String || kind == PascalType::Kind::Array || kind == PascalType::Kind::Record;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::GetElement
//
//  The first element of a packed word has its low bits.
//
////////////////////////////////////////////////////////////////////////////////

PascalPart PascalTypes::GetElement (int array, int ordinal) const
{
    const PascalType  & type   = Get (array);
    PascalPart          part;
    int                 number = ordinal - type.first;



    part.type = type.base;

    if (type.perWord > 0)
    {
        part.offset    = number / type.perWord;
        part.bitWidth  = Get (type.base).bits;
        part.bitOffset = (number % type.perWord) * part.bitWidth;
    }
    else
    {
        part.offset = number * Get (type.base).size;
    }

    return part;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::GetOrdinalText
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalTypes::GetOrdinalText (int type, int ordinal) const
{
    constexpr int       kFirstPrint = 0x20;
    constexpr int       kLastPrint  = 0x7E;
    const PascalType  & host        = Get (GetHost (type));



    switch (host.kind)
    {
        case PascalType::Kind::Boolean:
            return (ordinal == 0) ? "FALSE" : (ordinal == 1) ? "TRUE" : std::format ("{} ({})", (ordinal & 1) ? "TRUE" : "FALSE", ordinal);

        case PascalType::Kind::Char:
            return (ordinal == '\'')                                 ? "''''"
                 : (ordinal >= kFirstPrint && ordinal <= kLastPrint) ? std::format ("'{}'", (char) ordinal)
                 :                                                     std::format ("CHR({})", ordinal);

        case PascalType::Kind::Enumeration:
            return (ordinal >= 0 && ordinal < (int) host.identifiers.size()) ? host.identifiers[(size_t) ordinal] : std::to_string (ordinal);

        default:
            return std::to_string (ordinal);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::GetArrayText
//
//  The dimensions of an array of arrays are in one pair of brackets, as a program
//  can write them.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalTypes::GetArrayText (const PascalType & type) const
{
    const PascalType  * array = &type;
    std::string         text  = type.isPacked ? "PACKED ARRAY[" : "ARRAY[";



    text += GetText (type.index);

    while (Get (array->base).kind == PascalType::Kind::Array && Get (array->base).identifier.empty() && Get (array->base).isPacked == type.isPacked)
    {
        array  = &Get (array->base);
        text  += ", " + GetText (array->index);
    }

    return text + "] OF " + GetText (array->base);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::GetText
//
//  A type is made from types with a lower index, but for a pointer, whose target
//  has an identifier. So this ends.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalTypes::GetText (int type) const
{
    return Get (type).identifier.empty() ? GetDefinition (type) : Get (type).identifier;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypes::GetDefinition
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalTypes::GetDefinition (int type) const
{
    const PascalType  & of = Get (type);
    std::string         list;



    switch (of.kind)
    {
        case PascalType::Kind::LongInteger:
            return std::format ("INTEGER[{}]", of.length);

        case PascalType::Kind::String:
            return std::format ("STRING[{}]", of.length);

        case PascalType::Kind::Subrange:
            return GetOrdinalText (of.base, of.first) + ".." + GetOrdinalText (of.base, of.last);

        case PascalType::Kind::Enumeration:
            for (const std::string & identifier : of.identifiers)
            {
                list += (list.empty() ? "" : ", ") + identifier;
            }

            return "(" + list + ")";

        case PascalType::Kind::Set:
            return "SET OF " + GetText (of.base);

        case PascalType::Kind::Array:
            return GetArrayText (of);

        case PascalType::Kind::Record:
            return of.isPacked ? "PACKED RECORD" : "RECORD";

        case PascalType::Kind::Pointer:
            return "^" + Get (of.base).identifier;

        case PascalType::Kind::File:
            return IsType (of.base) ? "FILE OF " + GetText (of.base) : "FILE";

        default:
            return "word";
    }
}
