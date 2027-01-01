#include "Pch.h"

#include "Debugger/Pascal/PascalTokenizer.h"
#include "Debugger/Pascal/PascalValueText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::GetByte
//
//  A word has its low byte first.
//
////////////////////////////////////////////////////////////////////////////////

Byte PascalValueText::GetByte (std::span<const Word> value, size_t index)
{
    size_t  word = index / 2;



    return (word < value.size()) ? (Byte) (value[word] >> ((index % 2) * PascalTypes::kCharBits)) : (Byte) 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::SetByte
//
////////////////////////////////////////////////////////////////////////////////

void PascalValueText::SetByte (Words & ioValue, size_t index, Byte byte)
{
    int  shift = (int) (index % 2) * PascalTypes::kCharBits;



    ioValue[index / 2] = (Word) ((ioValue[index / 2] & ~(UINT8_MAX << shift)) | (byte << shift));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::GetPart
//
//  The bits of a packed part, at the low end.
//
////////////////////////////////////////////////////////////////////////////////

Word PascalValueText::GetPart (std::span<const Word> value, const PascalPart & part)
{
    return (Word) ((value[(size_t) part.offset] >> part.bitOffset) & ((1 << part.bitWidth) - 1));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::IsCharArray
//
////////////////////////////////////////////////////////////////////////////////

bool PascalValueText::IsCharArray (const PascalTypes & types, int type)
{
    const PascalType  & array = types.Get (type);



    return array.kind == PascalType::Kind::Array && array.perWord == PascalTypes::kCharsPerWord && array.base == PascalTypes::kChar;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::GetReal
//
//  An IEEE single, with the low word first.
//
////////////////////////////////////////////////////////////////////////////////

float PascalValueText::GetReal (std::span<const Word> value)
{
    uint32_t  bits = value[0] | ((uint32_t) value[1] << PascalTypes::kWordBits);



    return std::bit_cast<float> (bits);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::SetReal
//
////////////////////////////////////////////////////////////////////////////////

void PascalValueText::SetReal (float number, Words & outValue)
{
    uint32_t  bits = std::bit_cast<uint32_t> (number);



    outValue = { (Word) bits, (Word) (bits >> PascalTypes::kWordBits) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::FormatReal
//
//  Six digits, and an exponent unless the number is from 1 to 10, as WRITE does.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalValueText::FormatReal (std::span<const Word> value)
{
    float                   number   = GetReal (value);
    std::string             text     = std::format ("{:.5e}", number);
    size_t                  exponent = text.find ('e');
    int                     power    = 0;
    std::from_chars_result  result   = {};



    if (!std::isfinite (number) || exponent == std::string::npos)
    {
        return std::format ("not a number (${:04X}{:04X})", value[1], value[0]);
    }

    //  from_chars takes a minus sign, and not a plus.
    result = std::from_chars (text.data() + exponent + (text[exponent + 1] == '+' ? 2 : 1), text.data() + text.size(), power);
    text.resize (exponent);
    return (power == 0 || result.ec != std::errc()) ? text : std::format ("{}E{}", text, power);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::FormatLong
//
//  The sign byte is $FF for a negative number. The digits are two in a byte.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalValueText::FormatLong (std::span<const Word> value)
{
    std::string  digits;



    for (size_t i = 2; i < value.size() * 2; i++)
    {
        digits += std::format ("{:02X}", GetByte (value, i));
    }

    digits.erase (0, (std::min) (digits.find_first_not_of ('0'), digits.size() - 1));
    return (GetByte (value, 0) == kNegativeSign && digits != "0") ? "-" + digits : digits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::Quote
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalValueText::Quote (std::string_view chars)
{
    constexpr char  kFirstPrint = 0x20;
    constexpr char  kLastPrint  = 0x7E;
    std::string     text        = "'";



    for (char each : chars)
    {
        text += (each == '\'') ? "''" : std::string (1, (each >= kFirstPrint && each <= kLastPrint) ? each : '.');
    }

    return text + "'";
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::GetChars
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalValueText::GetChars (std::span<const Word> value, size_t first, size_t count)
{
    std::string  chars;



    for (size_t i = first; i < first + count; i++)
    {
        chars += (char) GetByte (value, i);
    }

    return chars;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::FormatString
//
//  A string that nothing set yet can have a length past its end.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalValueText::FormatString (const PascalType & type, std::span<const Word> value)
{
    int          length = GetByte (value, 0);
    std::string  text   = Quote (GetChars (value, 1, (size_t) (std::min) (length, type.length)));



    return (length <= type.length) ? text : std::format ("{} (length {})", text, length);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::FormatMembers
//
//  Three members in a row or more are a range.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalValueText::FormatMembers (const PascalTypes & types, int member, std::span<const Word> value)
{
    constexpr int     kRange = 2;
    std::string       text;
    int               count  = (int) value.size() * PascalTypes::kWordBits;
    auto              has    = [&] (int ordinal) { return ordinal < count && ((value[(size_t) ordinal / PascalTypes::kWordBits] >> (ordinal % PascalTypes::kWordBits)) & 1) != 0; };



    for (int first = 0; first < count; first++)
    {
        int  last = first;



        if (!has (first))
        {
            continue;
        }

        while (has (last + 1))
        {
            last++;
        }

        last  = (last - first >= kRange) ? last : first;
        text += (text.empty() ? "" : ", ") + types.GetOrdinalText (member, first) + ((last > first) ? ".." + types.GetOrdinalText (member, last) : "");
        first = last;
    }

    return "[" + text + "]";
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::FormatPart
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalValueText::FormatPart (const PascalTypes & types, const PascalPart & part, std::span<const Word> value)
{
    if (part.bitWidth > 0)
    {
        Word  bits = GetPart (value, part);



        return Format (types, part.type, std::span (&bits, 1));
    }

    return Format (types, part.type, value.subspan ((size_t) part.offset, (size_t) types.Get (part.type).size));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::FormatArray
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalValueText::FormatArray (const PascalTypes & types, int type, std::span<const Word> value)
{
    const PascalType  & array = types.Get (type);
    std::string         text;



    if (IsCharArray (types, type))
    {
        return Quote (GetChars (value, 0, (size_t) (array.last - array.first + 1)));
    }

    for (int i = array.first; i <= array.last; i++)
    {
        text += (text.empty() ? "" : ", ");

        if (text.size() > kMaxChars)
        {
            text += "...";
            break;
        }

        text += FormatPart (types, types.GetElement (type, i), value);
    }

    return "(" + text + ")";
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::FormatRecord
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalValueText::FormatRecord (const PascalTypes & types, const PascalType & type, std::span<const Word> value)
{
    std::string  text;



    for (const PascalField & field : type.fields)
    {
        text += (text.empty() ? "" : ", ");

        if (text.size() > kMaxChars)
        {
            text += "...";
            break;
        }

        text += field.identifier + ": " + FormatPart (types, field.part, value);
    }

    return "(" + text + ")";
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::FormatWord
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalValueText::FormatWord (Word value)
{
    return std::format ("{} (${:04X})", (int16_t) value, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::FormatPointer
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalValueText::FormatPointer (Word address)
{
    return (address == kNil) ? "NIL" : std::format ("^${:04X}", address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::Format
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalValueText::Format (const PascalTypes & types, int type, std::span<const Word> value)
{
    const PascalType  & of = types.Get (type);



    if (value.empty() || value.size() < (size_t) (of.bits > 0 ? 1 : of.size))
    {
        return std::string();
    }

    switch (of.kind)
    {
        case PascalType::Kind::Integer:
        case PascalType::Kind::Subrange:
        case PascalType::Kind::Boolean:
        case PascalType::Kind::Char:
        case PascalType::Kind::Enumeration:
            return types.GetOrdinalText (type, (int16_t) value[0]);

        case PascalType::Kind::LongInteger:  return FormatLong   (value);
        case PascalType::Kind::Real:         return FormatReal   (value);
        case PascalType::Kind::String:       return FormatString (of, value);
        case PascalType::Kind::Set:          return FormatMembers (types, of.base, value);
        case PascalType::Kind::Array:        return FormatArray  (types, type, value);
        case PascalType::Kind::Record:       return FormatRecord (types, of, value);
        case PascalType::Kind::Pointer:      return FormatPointer (value[0]);
        case PascalType::Kind::File:         return (value[(size_t) types.GetFileOpen().offset] & 1) != 0 ? "open" : "closed";
        default:                             return FormatWord (value[0]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::IsEditable
//
////////////////////////////////////////////////////////////////////////////////

bool PascalValueText::IsEditable (const PascalTypes & types, int type)
{
    PascalType::Kind  kind = types.Get (type).kind;



    return IsCharArray (types, type) || (kind != PascalType::Kind::Array && kind != PascalType::Kind::Record && kind != PascalType::Kind::File);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::Trim
//
////////////////////////////////////////////////////////////////////////////////

std::string_view PascalValueText::Trim (std::string_view text)
{
    size_t  first = text.find_first_not_of (" \t");
    size_t  last  = text.find_last_not_of  (" \t");



    return (first == std::string_view::npos) ? std::string_view() : text.substr (first, last - first + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::TryParseQuoted
//
//  A quote in a string is written twice.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalValueText::TryParseQuoted (std::string_view text, std::string & outChars)
{
    bool  isQuoted = text.size() >= 2 && text.front() == '\'' && text.back() == '\'';



    outChars.clear();
    text = isQuoted ? text.substr (1, text.size() - 2) : std::string_view();

    for (size_t i = 0; i < text.size(); i++)
    {
        if (text[i] == '\'')
        {
            i++;

            if (i >= text.size() || text[i] != '\'')
            {
                return false;
            }
        }

        outChars += text[i];
    }

    return isQuoted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::TryParseOrdinal
//
////////////////////////////////////////////////////////////////////////////////

bool PascalValueText::TryParseOrdinal (const PascalTypes & types, int type, std::string_view text, int & outOrdinal)
{
    static constexpr std::string_view  kChr    = "CHR" "(";
    const PascalType                 & of      = types.Get (type);
    const PascalType                 & host    = types.Get (types.GetHost (type));
    std::string                        chars;
    std::string_view                   number  = Trim (text);
    bool                               isValue = false;
    std::from_chars_result             result  = {};



    if (host.kind == PascalType::Kind::Boolean || host.kind == PascalType::Kind::Enumeration)
    {
        std::string  wanted = PascalTokenizer::GetSignificant (number);



        for (outOrdinal = host.first; outOrdinal <= host.last && !isValue; outOrdinal += isValue ? 0 : 1)
        {
            isValue = !wanted.empty() && PascalTokenizer::GetSignificant (types.GetOrdinalText (type, outOrdinal)) == wanted;
        }
    }
    else if (TryParseQuoted (number, chars))
    {
        isValue    = host.kind == PascalType::Kind::Char && chars.size() == 1;
        outOrdinal = isValue ? (Byte) chars[0] : 0;
    }
    else
    {
        if (host.kind == PascalType::Kind::Char)
        {
            bool  isChr = number.size() > kChr.size() && _strnicmp (number.data(), kChr.data(), kChr.size()) == 0 && number.back() == ')';



            number = isChr ? Trim (number.substr (kChr.size(), number.size() - kChr.size() - 1)) : std::string_view();
        }

        number.remove_prefix (number.starts_with ('+') ? 1 : 0);
        result  = std::from_chars (number.data(), number.data() + number.size(), outOrdinal);
        isValue = result.ec == std::errc() && result.ptr == number.data() + number.size();
    }

    return isValue && outOrdinal >= of.first && outOrdinal <= of.last;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::TryParseReal
//
//  A whole number is a value of REAL too, as in an assignment.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalValueText::TryParseReal (std::string_view text, Words & ioValue)
{
    float                   number  = 0;
    bool                    isReal  = !text.empty() && text.find_first_not_of ("0123456789+-.eE") == std::string_view::npos;
    std::from_chars_result  result  = {};



    text.remove_prefix (text.starts_with ('+') ? 1 : 0);
    result = std::from_chars (text.data(), text.data() + text.size(), number);

    if (!isReal || result.ec != std::errc() || result.ptr != text.data() + text.size())
    {
        return false;
    }

    SetReal (number, ioValue);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::TryParseLong
//
////////////////////////////////////////////////////////////////////////////////

bool PascalValueText::TryParseLong (const PascalType & type, std::string_view text, Words & ioValue)
{
    constexpr int  kDigitsPerByte = 2;
    bool           isNegative     = text.starts_with ('-');
    std::string    digits;



    text.remove_prefix ((isNegative || text.starts_with ('+')) ? 1 : 0);

    if (text.empty() || text.find_first_not_of ("0123456789") != std::string_view::npos)
    {
        return false;
    }

    text.remove_prefix ((std::min) (text.find_first_not_of ('0'), text.size()));

    if (text.size() > (size_t) type.length)
    {
        return false;
    }

    digits.assign ((size_t) (type.size - 1) * PascalTypes::kDigitsPerWord - text.size(), '0');
    digits += text;
    ioValue.assign ((size_t) type.size, 0);
    SetByte (ioValue, 0, (isNegative && !text.empty()) ? kNegativeSign : (Byte) 0);

    for (size_t i = 0; i < digits.size(); i += kDigitsPerByte)
    {
        SetByte (ioValue, 2 + i / kDigitsPerByte, (Byte) (((digits[i] - '0') << kDigitBits) | (digits[i + 1] - '0')));
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::TryParseSet
//
//  A list in brackets of ordinals and ranges of them.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalValueText::TryParseSet (const PascalTypes & types, const PascalType & type, std::string_view text, Words & ioValue)
{
    PascalTokenizer           tokenizer;
    std::vector<PascalToken>  tokens;
    Words                     value ((size_t) type.size, 0);
    size_t                    at     = 1;
    auto                      take   = [&] (int & outOrdinal)
    {
        std::string  member;



        while (at < tokens.size() && !tokens[at].Is (",") && !tokens[at].Is ("]") && !tokens[at].Is (".."))
        {
            member += (tokens[at].kind == PascalToken::Kind::String) ? "'" + ((tokens[at].text == "'") ? std::string ("''") : tokens[at].text) + "'" : tokens[at].text;
            at++;
        }

        return TryParseOrdinal (types, type.base, member, outOrdinal);
    };



    tokenizer.Tokenize (text, tokens);

    if (tokens.size() < 2 || !tokens.front().Is ("[") || !tokens.back().Is ("]"))
    {
        return false;
    }

    while (at + 1 < tokens.size())
    {
        int  first = 0;
        int  last  = 0;



        if (!take (first))
        {
            return false;
        }

        last = first;

        if (tokens[at].Is (".."))
        {
            at++;

            if (!take (last))
            {
                return false;
            }
        }

        for (int i = first; i <= last; i++)
        {
            value[(size_t) i / PascalTypes::kWordBits] |= (Word) (1 << (i % PascalTypes::kWordBits));
        }

        if (tokens[at].Is (",") && at + 2 < tokens.size())
        {
            at++;
        }
        else if (at + 1 != tokens.size())
        {
            return false;
        }
    }

    ioValue = std::move (value);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::TryParseChars
//
//  A string, whose bytes past its new end stay, or a packed array of characters,
//  which takes as many as it has.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalValueText::TryParseChars (const PascalTypes & types, int type, std::string_view text, Words & ioValue)
{
    const PascalType  & of       = types.Get (type);
    bool                isString = of.kind == PascalType::Kind::String;
    size_t              length   = (size_t) (isString ? of.length : of.last - of.first + 1);
    std::string         chars;
    bool                isValue  = TryParseQuoted (text, chars) && (isString ? chars.size() <= length : chars.size() == length);



    if (!isValue)
    {
        return false;
    }

    ioValue.resize ((size_t) of.size, 0);

    if (isString)
    {
        SetByte (ioValue, 0, (Byte) chars.size());
    }

    for (size_t i = 0; i < chars.size(); i++)
    {
        SetByte (ioValue, i + (isString ? 1 : 0), (Byte) chars[i]);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::TryParsePointer
//
//  NIL, or ^$ and an address.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalValueText::TryParsePointer (std::string_view text, Words & ioValue)
{
    static constexpr std::string_view  kNilText = "NIL";
    constexpr int                      kHex     = 16;
    Word                               address  = kNil;
    std::from_chars_result             result   = {};



    if (text.size() == kNilText.size() && _strnicmp (text.data(), kNilText.data(), kNilText.size()) == 0)
    {
        ioValue = { kNil };
        return true;
    }

    if (!text.starts_with ("^$"))
    {
        return false;
    }

    text.remove_prefix (2);
    result = std::from_chars (text.data(), text.data() + text.size(), address, kHex);

    if (result.ec != std::errc() || result.ptr != text.data() + text.size())
    {
        return false;
    }

    ioValue = { address };
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText::TryParse
//
////////////////////////////////////////////////////////////////////////////////

bool PascalValueText::TryParse (const PascalTypes & types, int type, std::string_view text, Words & ioValue, std::string & outError)
{
    const PascalType  & of       = types.Get (type);
    std::string_view    trimmed  = Trim (text);
    int                 ordinal  = 0;
    int                 as       = (of.kind == PascalType::Kind::Unknown) ? PascalTypes::kInteger : type;
    bool                isParsed = false;



    if (!IsEditable (types, type))
    {
        outError = std::format ("Change the fields or elements of {} one at a time.", types.GetText (type));
        return false;
    }

    switch (of.kind)
    {
        case PascalType::Kind::LongInteger:  isParsed = TryParseLong    (of, trimmed, ioValue);          break;
        case PascalType::Kind::Real:         isParsed = TryParseReal    (trimmed, ioValue);              break;
        case PascalType::Kind::String:
        case PascalType::Kind::Array:        isParsed = TryParseChars   (types, type, trimmed, ioValue); break;
        case PascalType::Kind::Set:          isParsed = TryParseSet     (types, of, trimmed, ioValue);   break;
        case PascalType::Kind::Pointer:      isParsed = TryParsePointer (trimmed, ioValue);              break;

        default:
            isParsed = TryParseOrdinal (types, as, trimmed, ordinal);

            if (isParsed)
            {
                ioValue = { (Word) ordinal };
            }

            break;
    }

    if (!isParsed)
    {
        outError = std::format ("{} is not a value of type {}.", trimmed.empty() ? "An empty text" : trimmed, types.GetText (as));
    }

    return isParsed;
}
