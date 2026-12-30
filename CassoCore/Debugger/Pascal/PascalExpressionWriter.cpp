#include "Pch.h"

#include "Debugger/Pascal/PascalExpressionWriter.h"
#include "Debugger/Pascal/PascalLibrary.h"
#include "Debugger/Pascal/PascalRoutine.h"
#include "Debugger/Pascal/PascalValueText.h"





static constexpr int   s_kShortConstants = 128;       // the least number that takes an LDCI
static constexpr char  s_kFirstPrintable = ' ';
static constexpr char  s_kLastPrintable  = '~';





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetType
//
//  The type a word's value has with nothing done to it, or kAnyType for a constant.
//
////////////////////////////////////////////////////////////////////////////////

int PascalExpressionWriter::GetType (const Expression & value)
{
    PascalOptionUse               range     = m_range;
    bool                          isInexact = m_isInexact;
    const PascalLibraryRoutine  * routine   = nullptr;
    int                           procedure = 0;
    int                           type      = PascalTypes::kInteger;



    switch (value.kind)
    {
        case Kind::Number:
        case Kind::Nil:
            type = kAnyType;
            break;

        case Kind::Check:
            type = GetType (*value.a);
            break;

        case Kind::Compare:
            type = PascalTypes::kBoolean;
            break;

        case Kind::Unary:
        case Kind::Binary:
        case Kind::Routine:
            type = GetClassType (value.value);
            break;

        case Kind::Load:
            type        = GetPlace (*value.a, { Want::Kind::Word }).type;
            m_range     = range;
            m_isInexact = isInexact;
            break;

        case Kind::Call:
            procedure = m_tree.Find (value.segment, value.procedure);
            routine   = PascalLibraryRoutine::Find (value.segment, value.procedure);

            if (procedure >= 0 && !m_declarations.scopes[(size_t) procedure].variables.empty())
            {
                type = m_declarations.scopes[(size_t) procedure].variables.front().type;
            }
            else if (routine != nullptr)
            {
                type = GetClassType (routine->result);
            }

            break;

        default:
            break;
    }

    return type;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetOrdinal
//
//  A constant of a type.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalExpressionWriter::GetOrdinal (int type, int ordinal) const
{
    const PascalType  & host = Get (m_declarations.types.GetHost (type));



    switch (GetScalar (type))
    {
        case Scalar::Char:
            return (ordinal >= s_kFirstPrintable && ordinal <= s_kLastPrintable) ? Quote (std::string (1, (char) ordinal)) : std::format ("CHR" " ({})", ordinal);

        case Scalar::Boolean:
            return (ordinal == 0) ? "FALSE" : (ordinal == 1) ? "TRUE" : std::format ("ODD ({})", ordinal);

        case Scalar::Enumeration:
            return (ordinal >= 0 && ordinal < (int) host.identifiers.size()) ? host.identifiers[(size_t) ordinal] : std::to_string (ordinal);

        default:
            return std::to_string (ordinal);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetNumber
//
////////////////////////////////////////////////////////////////////////////////

PascalExpressionWriter::Text PascalExpressionWriter::GetNumber (const Expression & number, int want)
{
    int  type = (want == kAnyType) ? PascalTypes::kInteger : want;



    m_isInexact = m_isInexact || GetScalar (type) == Scalar::Pointer;

    return { GetOrdinal (type, number.number), (number.number < 0) ? Level::Sum : Level::Factor };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetConstant
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalExpressionWriter::GetConstant (std::string prefix, const std::string & text)
{
    auto  found = m_constants.find (text);



    return (found != m_constants.end()) ? found->second : m_constants.emplace (text, std::move (prefix)).first->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetNegated
//
//  A negative constant. The code of a small one depends on whether the program declares it
//  or has it in the expression.
//
////////////////////////////////////////////////////////////////////////////////

PascalExpressionWriter::Text PascalExpressionWriter::GetNegated (const Expression & value)
{
    const Expression  & number = *value.a;



    if (number.IsNumber() && number.isLong && number.number >= 0 && number.number < s_kShortConstants)
    {
        return { GetConstant (std::format ("NEG{}", number.number), std::format ("-{}", number.number)), Level::Factor };
    }

    return { "-" + Enclose (GetWord (number, PascalTypes::kInteger), Level::Term), Level::Sum };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::Convert
//
//  The functions that change a value's type and make no code.
//
////////////////////////////////////////////////////////////////////////////////

PascalExpressionWriter::Text PascalExpressionWriter::Convert (Text text, int have, int want)
{
    Scalar  from = (have == kAnyType) ? Scalar::Integer : GetScalar (have);
    Scalar  to   = (want == kAnyType) ? from : GetScalar (want);



    if (from == to || have == kAnyType)
    {
        return text;
    }

    if (from != Scalar::Integer)
    {
        text = { "ORD (" + text.text + ")" };
    }

    switch (to)
    {
        case Scalar::Char:    return { "CHR" " (" + text.text + ")" };
        case Scalar::Boolean: return { "ODD (" + text.text + ")" };
        case Scalar::Integer: return text;

        default:
            m_isInexact = true;
            return text;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetNatural
//
//  A word's value as the type it has.
//
////////////////////////////////////////////////////////////////////////////////

PascalExpressionWriter::Text PascalExpressionWriter::GetNatural (const Expression & value)
{
    switch (value.kind)
    {
        case Kind::Number:
            return GetNumber (value, PascalTypes::kInteger);

        case Kind::Nil:
            return { "NIL" };

        case Kind::Check:
            m_isInexact = true;
            return GetNatural (*value.a);

        case Kind::Unary:
            if (value.op == PascalOperator::Negate)
            {
                return GetNegated (value);
            }

            return { "NOT " + Enclose (GetWord (*value.a, PascalTypes::kBoolean), Level::Factor), Level::Factor };

        case Kind::Binary:
            if (value.op == PascalOperator::In)
            {
                int          element = GetSetElement (*value.b);
                int          type    = (element != kAnyType) ? element : GetType (*value.a);
                std::string  left    = Enclose (GetWord (*value.a, type), Level::Sum);

                return { left + " IN " + Enclose (GetSet (*value.b, type), Level::Sum), Level::Relation };
            }

            return GetOperation (value, [&] (const Expression & operand) { return GetWord (operand, GetClassType (value.value)); });

        case Kind::Compare:
            return GetCompare (value);

        case Kind::Load:
            if (value.a->kind == Kind::Byte && !value.a->isChecked && value.a->b->IsNumber (0))
            {
                std::vector<Place>  strings;

                Search (GetPlace (*value.a->a), { Want::Kind::String }, 0, strings);

                if (!strings.empty())
                {
                    return { "LENGTH (" + strings.front().text + ")" };
                }
            }

            return { GetPlace (*value.a, { Want::Kind::Word }).text };

        case Kind::Call:
            return GetProcedureCall (value);

        case Kind::Routine:
            return GetRoutine (value);

        case Kind::Address:
            m_isInexact = true;
            return { GetPlace (*value.a).text };

        default:
            m_isInexact = true;
            return { "0" };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetWord
//
////////////////////////////////////////////////////////////////////////////////

PascalExpressionWriter::Text PascalExpressionWriter::GetWord (const Expression & value, int want)
{
    bool  isLength = value.kind == Kind::Load && value.a->kind == Kind::Byte && !value.a->isChecked && value.a->b->IsNumber (0);



    if (value.IsNumber())
    {
        return GetNumber (value, want);
    }

    //  An enumeration has no other arithmetic.
    if (want != kAnyType && GetScalar (want) == Scalar::Enumeration && value.kind == Kind::Binary && (value.op == PascalOperator::Add || value.op == PascalOperator::Subtract) && value.b->IsNumber (1))
    {
        return { std::string ((value.op == PascalOperator::Add) ? "SUCC (" : "PRED (") + GetWord (*value.a, want).text + ")" };
    }

    if (value.kind == Kind::Load && !isLength && want != kAnyType)
    {
        Place  place = GetPlace (*value.a, { Want::Kind::Word }, want);

        return Convert ({ place.text }, place.type, want);
    }

    if (isLength)
    {
        Text  text = GetNatural (value);

        return Convert (text, text.text.starts_with ("LENGTH") ? PascalTypes::kInteger : GetType (value), want);
    }

    return Convert (GetNatural (value), GetType (value), want);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetOperation
//
////////////////////////////////////////////////////////////////////////////////

PascalExpressionWriter::Text PascalExpressionWriter::GetOperation (const Expression & value, const std::function<Text (const Expression &)> & operand)
{
    Level        level = GetLevel (value.op);
    std::string  left;



    if (value.kind == Kind::Unary)
    {
        return { "-" + Enclose (operand (*value.a), Level::Term), Level::Sum };
    }

    left = Enclose (operand (*value.a), level);
    return { std::format ("{} {} {}", left, PascalOperators::GetText (value.op), Enclose (operand (*value.b), (Level) ((int) level + 1))), level };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetRealText
//
//  The shortest number that is the constant.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalExpressionWriter::GetRealText (const std::vector<Word> & words)
{
    constexpr int    kMostDigits = 9;
    constexpr float  kMostWhole  = 1.0E7F;
    float            number      = PascalValueText::GetReal (words);
    std::string      text;
    size_t           exponent    = 0;



    for (int digits = 1; digits <= kMostDigits; digits++)
    {
        text = std::format ("{:.{}G}", number, digits);

        if (std::strtof (text.c_str(), nullptr) == number)
        {
            break;
        }
    }

    //  Without an exponent when the number has all its digits before the point.
    if (std::strtof (std::format ("{:.1f}", number).c_str(), nullptr) == number && std::abs (number) < kMostWhole)
    {
        text = std::format ("{:.1f}", number);
    }

    exponent = text.find ('E');

    if (text.find ('.') == std::string::npos)
    {
        text.insert ((exponent != std::string::npos) ? exponent : text.size(), ".0");
    }

    if (exponent != std::string::npos)
    {
        std::erase (text, '+');
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetReal
//
////////////////////////////////////////////////////////////////////////////////

PascalExpressionWriter::Text PascalExpressionWriter::GetReal (const Expression & value)
{
    std::string  text;



    switch (value.kind)
    {
        case Kind::Float:
            return GetWord (*value.a, PascalTypes::kInteger);

        case Kind::Words:
            text = GetRealText (value.constant);
            return { text.starts_with ('-') ? GetConstant (std::format ("REAL{}", m_constants.size() + 1), text) : text };

        case Kind::Unary:
        case Kind::Binary:
            return GetOperation (value, [this] (const Expression & operand) { return GetReal (operand); });

        case Kind::Load:
            return { GetPlace (*value.a, { Want::Kind::Real }).text };

        case Kind::Call:
            return GetProcedureCall (value);

        case Kind::Routine:
            return GetRoutine (value);

        default:
            m_isInexact = true;
            return GetNatural (value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetLongDigits
//
//  The digits of a long constant whose code is more than one integer, or nothing. The
//  first integer has as many digits as fit, and the others have four, but for the last,
//  each added to 10 to the power of its digits times what is before it.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalExpressionWriter::GetLongDigits (const Expression & value)
{
    const Expression  * product = value.a;
    std::string         left;
    std::string         right;
    int                 digits  = 0;
    bool                isChunk = value.kind == Kind::Binary && value.op == PascalOperator::Add && value.b->kind == Kind::Lengthen && value.b->a->IsNumber() && value.b->a->number >= 0 && product->kind == Kind::Binary && product->op == PascalOperator::Multiply && product->b->kind == Kind::Lengthen && product->b->a->IsNumber();



    if (value.kind == Kind::Lengthen)
    {
        return (value.a->IsNumber() && value.a->number >= 0) ? std::to_string (value.a->number) : std::string();
    }

    if (!isChunk)
    {
        return std::string();
    }

    for (int power = 1; power < product->b->a->number; power *= 10)
    {
        digits++;
    }

    left  = GetLongDigits (*product->a);
    right = std::to_string (value.b->a->number);

    if (left.empty() || digits == 0 || (int) right.size() > digits || product->b->a->number != GetPower (digits))
    {
        return std::string();
    }

    return left + std::string ((size_t) digits - right.size(), '0') + right;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetPower
//
////////////////////////////////////////////////////////////////////////////////

int PascalExpressionWriter::GetPower (int digits)
{
    int  power = 1;



    while (digits > 0)
    {
        power *= 10;
        digits--;
    }

    return power;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::TryFoldLong
//
//  A long constant, when the code is what the compiler makes of its digits.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionWriter::TryFoldLong (const Expression & value, std::string & outText)
{
    const Expression  * rest  = &value;
    std::string         text  = GetLongDigits (value);
    size_t              at    = 0;
    size_t              count = 0;
    std::vector<int>    chunks;
    int                 first = 0;



    if (value.kind == Kind::Lengthen || text.empty())
    {
        outText = text;
        return !text.empty();
    }

    while (at < text.size() && first * 10 + (text[at] - '0') <= INT16_MAX)
    {
        first = first * 10 + (text[at++] - '0');
    }

    while (at < text.size())
    {
        count = (std::min) (text.size() - at, (size_t) kLongDigits);
        chunks.push_back ((int) count);
        at += count;
    }

    for (auto chunk = chunks.rbegin(); chunk != chunks.rend(); ++chunk)
    {
        if (rest->kind != Kind::Binary || !rest->a->b->a->IsNumber (GetPower (*chunk)))
        {
            return false;
        }

        rest = rest->a->a;
    }

    outText = text;
    return rest->kind == Kind::Lengthen;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetLong
//
////////////////////////////////////////////////////////////////////////////////

PascalExpressionWriter::Text PascalExpressionWriter::GetLong (const Expression & value)
{
    std::string  text;



    switch (value.kind)
    {
        case Kind::Adjust:
            return GetLong (*value.a);

        case Kind::Lengthen:
            return GetWord (*value.a, PascalTypes::kInteger);

        case Kind::Unary:
        case Kind::Binary:
            if (TryFoldLong (value, text))
            {
                return { text };
            }

            return GetOperation (value, [this] (const Expression & operand) { return GetLong (operand); });

        case Kind::Load:
            return { GetPlace (*value.a, { Want::Kind::LongInteger, value.words }).text };

        default:
            m_isInexact = true;
            return GetNatural (value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetString
//
//  A string with one character is in the code as the character.
//
////////////////////////////////////////////////////////////////////////////////

PascalExpressionWriter::Text PascalExpressionWriter::GetString (const Expression & value)
{
    switch (value.kind)
    {
        case Kind::Chars:
            return { Quote (value.text) };

        case Kind::Number:
            return GetNumber (value, PascalTypes::kChar);

        case Kind::Routine:
            return GetRoutine (value);

        case Kind::Load:
        case Kind::Address:
            return { GetPlace (*value.a, { Want::Kind::String }).text };

        default:
            return GetNatural (value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetSetElement
//
//  The type of a set's elements, from the first variable in it, or of its elements'
//  values when they are all it has.
//
////////////////////////////////////////////////////////////////////////////////

int PascalExpressionWriter::GetSetElement (const Expression & value)
{
    int  type = kAnyType;



    if (value.kind == Kind::Load)
    {
        PascalOptionUse  range = m_range;

        type    = GetPlace (*value.a, { Want::Kind::Set, value.words }).type;
        m_range = range;

        return (Get (type).kind == PascalType::Kind::Set) ? Get (type).base : kAnyType;
    }

    if (value.kind == Kind::SetOne || value.kind == Kind::SetRange)
    {
        return GetType (*value.a);
    }

    for (const Expression * part : { value.a, value.b })
    {
        type = (type == kAnyType && part != nullptr && value.kind != Kind::Words) ? GetSetElement (*part) : type;
    }

    return type;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetSetElements
//
//  What is between the brackets of a set, or nothing for one that isn't made of
//  elements. The code has the constant ones last.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalExpressionWriter::GetSetElements (const Expression & value, int element)
{
    constexpr int  kFewest = 3;        // the shortest run with an `..`
    std::string    text;
    std::string    last;
    int            bits    = (int) value.constant.size() * PascalTypes::kWordBits;



    auto  isIn = [&] (int bit) { return bit < bits && ((value.constant[(size_t) (bit / PascalTypes::kWordBits)] >> (bit % PascalTypes::kWordBits)) & 1) != 0; };

    switch (value.kind)
    {
        case Kind::SetOne:
            return GetWord (*value.a, element).text;

        case Kind::SetRange:
            return GetWord (*value.a, element).text + ".." + GetWord (*value.b, element).text;

        case Kind::Binary:
            if (value.op != PascalOperator::Add || value.a->kind == Kind::Words)
            {
                return std::string();
            }

            text = GetSetElements (*value.a, element);
            last = (value.b->kind == Kind::Binary) ? std::string() : GetSetElements (*value.b, element);
            return (text.empty() || last.empty()) ? std::string() : text + ", " + last;

        case Kind::Words:
            for (int bit = 0; bit < bits; bit++)
            {
                int  end = bit;

                if (!isIn (bit))
                {
                    continue;
                }

                while (isIn (end + 1))
                {
                    end++;
                }

                end   = (end - bit + 1 >= kFewest) ? end : bit;
                text += (text.empty() ? "" : ", ") + GetOrdinal (element, bit) + ((end > bit) ? ".." + GetOrdinal (element, end) : std::string());
                bit   = end;
            }

            return text;

        default:
            return std::string();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetSet
//
////////////////////////////////////////////////////////////////////////////////

PascalExpressionWriter::Text PascalExpressionWriter::GetSet (const Expression & value, int element)
{
    PascalOptionUse  range     = m_range;
    bool             isInexact = m_isInexact;
    std::string      elements;



    if (value.kind == Kind::Adjust)
    {
        return GetSet (*value.a, element);
    }

    //  One of 16 elements or fewer can be in the code as an integer.
    if (value.kind == Kind::Number)
    {
        Expression  words;

        words.kind     = Kind::Words;
        words.constant = { (Word) value.number };

        return GetSet (words, element);
    }

    elements = GetSetElements (value, (element == kAnyType) ? PascalTypes::kInteger : element);

    if (!elements.empty() || value.kind == Kind::Words)
    {
        return { "[" + elements + "]" };
    }

    m_range     = range;
    m_isInexact = isInexact;

    if (value.kind == Kind::Load)
    {
        return { GetPlace (*value.a, { Want::Kind::Set, value.words }).text };
    }

    if (value.kind != Kind::Binary)
    {
        m_isInexact = true;
        return { "[]" };
    }

    return GetOperation (value, [&] (const Expression & operand) { return GetSet (operand, element); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetStructure
//
//  A record or an array as a whole.
//
////////////////////////////////////////////////////////////////////////////////

PascalExpressionWriter::Text PascalExpressionWriter::GetStructure (const Expression & value, const Want & want, int preferred)
{
    if (value.kind == Kind::Chars)
    {
        return { Quote (value.text) };
    }

    if (value.kind == Kind::Load || value.kind == Kind::Address)
    {
        return { GetPlace (*value.a, want, preferred).text };
    }

    return GetNatural (value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetCompare
//
//  Two words of different types are compared as integers, and so are two Booleans,
//  since the code to compare those as Booleans is another.
//
////////////////////////////////////////////////////////////////////////////////

PascalExpressionWriter::Text PascalExpressionWriter::GetCompare (const Expression & value)
{
    std::function<Text (const Expression &)>  operand;
    Want                                      size  = { Want::Kind::Size, value.low };
    int                                       a     = kAnyType;
    int                                       b     = kAnyType;
    int                                       type  = kAnyType;
    std::string                               left;



    switch (value.value)
    {
        case Class::Real:
            operand = [this] (const Expression & one) { return GetReal (one); };
            break;

        case Class::String:
            operand = [this] (const Expression & one) { return GetString (one); };
            break;

        case Class::LongInteger:
            operand = [this] (const Expression & one) { return GetLong (one); };
            break;

        case Class::Set:
            a       = GetSetElement (*value.a);
            type    = (a != kAnyType) ? a : GetSetElement (*value.b);
            operand = [this, type] (const Expression & one) { return GetSet (one, type); };
            break;

        case Class::PackedChars:
            size    = { Want::Kind::Bytes };
            operand = [this, size] (const Expression & one) { return GetStructure (one, size, kAnyType); };
            break;

        case Class::Structure:
            operand = [this, size] (const Expression & one) { return GetStructure (one, size, kAnyType); };
            break;

        case Class::Boolean:
            operand = [this] (const Expression & one) { return GetWord (one, PascalTypes::kBoolean); };
            break;

        default:
            if (value.a->kind == Kind::Nil || value.b->kind == Kind::Nil)
            {
                operand = [this] (const Expression & one) { return (one.kind == Kind::Load) ? Text { GetPointer (GetPlace (*one.a)).text } : GetNatural (one); };
                break;
            }

            a       = GetType (*value.a);
            b       = GetType (*value.b);
            type    = (a == kAnyType) ? b : (b == kAnyType || GetScalar (a) == GetScalar (b)) ? a : PascalTypes::kInteger;
            type    = (type == kAnyType || GetScalar (type) == Scalar::Boolean || (GetScalar (type) == Scalar::Pointer && (value.a->IsNumber() || value.b->IsNumber()))) ? PascalTypes::kInteger : type;
            operand = [this, type] (const Expression & one) { return GetWord (one, type); };
            break;
    }

    left = Enclose (operand (*value.a), Level::Sum);
    return { std::format ("{} {} {}", left, PascalOperators::GetText (value.op), Enclose (operand (*value.b), Level::Sum)), Level::Relation };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetChecked
//
//  A word's value that goes to a variable or a parameter of a type. The code checks
//  its range when the type is a subrange.
//
////////////////////////////////////////////////////////////////////////////////

PascalExpressionWriter::Text PascalExpressionWriter::GetChecked (const Expression & value, int type)
{
    const PascalType  & of      = Get (type);
    bool                isRange = of.kind == PascalType::Kind::Subrange;
    bool                isCheck = value.kind == Kind::Check;



    m_range.has   = m_range.has || (isCheck && isRange);
    m_range.lacks = m_range.lacks || (!isCheck && isRange);
    m_isInexact   = m_isInexact || (isCheck && (!isRange || value.low != of.first || value.high != of.last));

    return GetWord (isCheck ? *value.a : value, type);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetValue
//
//  A value that goes to a variable or a parameter of a type.
//
////////////////////////////////////////////////////////////////////////////////

PascalExpressionWriter::Text PascalExpressionWriter::GetValue (const Expression & value, int type)
{
    const PascalType  & of = Get (type);



    switch (of.kind)
    {
        case PascalType::Kind::Real:        return GetReal (value);
        case PascalType::Kind::LongInteger: return GetLong (value);
        case PascalType::Kind::String:      return GetString (value);
        case PascalType::Kind::Set:         return GetSet (value, of.base);

        case PascalType::Kind::Array:
        case PascalType::Kind::Record:
            return GetStructure (value, { Want::Kind::Size, of.size }, type);

        default:
            return GetChecked (value, type);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetClassValue
//
//  An argument of a predeclared routine or of one in Apple's library.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalExpressionWriter::GetClassValue (const Expression & value, Class type)
{
    std::vector<Place>  found;
    Place               place;



    switch (type)
    {
        case Class::Real:        return GetReal   (value).text;
        case Class::String:      return value.IsPlace() ? GetPlace (value, { Want::Kind::String }).text : GetString (value).text;
        case Class::LongInteger: return GetLong   (value).text;
        case Class::File:        return GetFile   (value);
        case Class::Char:        return GetWord   (value, PascalTypes::kChar).text;
        case Class::Boolean:     return GetWord   (value, PascalTypes::kBoolean).text;

        case Class::Variable:
        case Class::PackedChars:
            place = GetAddressed (value);

            if (place.offset == 0 && !place.text.empty())
            {
                return place.text;
            }

            return Resolve (place, { Want::Kind::Any }).text;

        case Class::Color:
            if (value.IsNumber() && PascalLibraryRoutine::FindColor (value.number) != nullptr)
            {
                return PascalLibraryRoutine::FindColor (value.number);
            }

            return GetNatural (value).text;

        case Class::Pointer:
            return value.IsPlace() ? GetPlace (value, { Want::Kind::Word }).text : GetNatural (value).text;

        case Class::Word:
            return GetNatural (value).text;

        default:
            return value.IsPlace() ? GetPlace (value, { Want::Kind::Word }, PascalTypes::kInteger).text : GetWord (value, PascalTypes::kInteger).text;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetArgument
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalExpressionWriter::GetArgument (const Expression & argument, const PascalVariable & parameter)
{
    const PascalType    & type        = Get (parameter.type);
    bool                  isStructure = type.kind == PascalType::Kind::String || type.kind == PascalType::Kind::Array || type.kind == PascalType::Kind::Record;
    bool                  isPointer   = isStructure && argument.kind == Kind::Load && argument.words == 1;
    std::vector<Place>    found;
    Place                 place;



    //  A structure's value is passed by its address.
    if (!parameter.isByReference && !isPointer)
    {
        return GetValue (argument, parameter.type).text;
    }

    place = GetAddressed (argument);
    Search (place, { Want::Kind::Type, 0, 0, 0, parameter.type }, 0, found);

    if (!found.empty())
    {
        return found.front().text;
    }

    if (type.kind == PascalType::Kind::String)
    {
        Search (place, { Want::Kind::String }, 0, found);
        m_isLoose = m_isLoose || parameter.isByReference;
    }

    if (found.empty())
    {
        Search (place, { Want::Kind::Size, type.size }, 0, found);
    }

    m_isInexact = m_isInexact || (found.empty() && place.offset != 0);

    return found.empty() ? place.text : found.front().text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetProcedureCall
//
////////////////////////////////////////////////////////////////////////////////

PascalExpressionWriter::Text PascalExpressionWriter::GetProcedureCall (const Expression & call)
{
    int                                   procedure = m_tree.Find (call.segment, call.procedure);
    const PascalLibraryRoutine          * routine   = (procedure < 0) ? PascalLibraryRoutine::Find (call.segment, call.procedure) : nullptr;
    std::string                           text;
    std::string                           arguments;
    std::vector<const PascalVariable *>   parameters;



    if (procedure >= 0)
    {
        for (const PascalVariable & variable : m_declarations.scopes[(size_t) procedure].variables)
        {
            if (variable.isParameter)
            {
                parameters.push_back (&variable);
            }
        }

        text = m_declarations.scopes[(size_t) procedure].identifier;
    }
    else
    {
        text = (routine != nullptr) ? routine->identifier : std::format ("S{}P{}", call.segment, call.procedure);
    }

    for (size_t i = 0; i < call.arguments.size(); i++)
    {
        const Expression  & argument = *call.arguments[i];

        arguments += arguments.empty() ? "" : ", ";
        arguments += (i < parameters.size()) ? GetArgument (argument, *parameters[i]) :
                     (routine != nullptr && i < routine->parameters.size()) ? GetClassValue (argument, routine->parameters[i]) :
                     (argument.words == 1) ? GetNatural (argument).text : GetStructure (argument, { Want::Kind::Any }, kAnyType).text;
    }

    return { arguments.empty() ? text : text + " (" + arguments + ")" };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetExit
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalExpressionWriter::GetExit (const Expression & call) const
{
    int  procedure = m_tree.Find (call.segment, call.procedure);



    if (procedure < 0 || m_declarations.scopes[(size_t) procedure].isGlobal)
    {
        return "EXIT (PROGRAM)";
    }

    return "EXIT (" + m_declarations.scopes[(size_t) procedure].identifier + ")";
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetRoutine
//
//  A call of a predeclared routine, without the last arguments when they are what
//  the compiler adds for a program that doesn't have them.
//
////////////////////////////////////////////////////////////////////////////////

PascalExpressionWriter::Text PascalExpressionWriter::GetRoutine (const Expression & call)
{
    std::string_view  identifier = call.routine->identifier;
    size_t            count      = call.arguments.size();
    std::string       arguments;
    bool              isBlocks   = identifier == "BLOCKREAD" || identifier == "BLOCKWRITE";
    bool              isScan     = identifier == "SCAN";



    if (identifier == "EXIT")
    {
        return { GetExit (call) };
    }

    if (isBlocks)
    {
        m_io.has   = m_io.has || call.isChecked;
        m_io.lacks = m_io.lacks || !call.isChecked;
    }

    if ((identifier == "EOF" || identifier == "EOLN") && GetFile (*call.arguments[0]) == "INPUT")
    {
        return { std::string (identifier) };
    }

    while ((identifier == "UNITREAD" || identifier == "UNITWRITE") && count > 3 && call.arguments[count - 1]->IsNumber (0))
    {
        count--;
    }

    for (size_t i = 0; i < count; i++)
    {
        const Expression  & argument = *call.arguments[i];
        Class               type     = (identifier == "CONCAT") ? Class::String : call.routine->parameters[(std::min) (i, call.routine->parameters.size() - 1)];

        if (identifier == "ABS" || identifier == "SQR")
        {
            type = call.value;
        }
        else if (type == Class::Word)
        {
            type = Class::Char;
        }

        if (identifier == "TRUNC" && argument.value == Class::LongInteger)
        {
            type = Class::LongInteger;
        }

        arguments += arguments.empty() ? "" : ", ";
        arguments += (isScan && i == 1) ? ((call.low != 0) ? "<> " : "= ") : "";
        arguments += GetClassValue (argument, type);
    }

    if (!call.text.empty())
    {
        arguments += ", " + call.text;
    }

    return { arguments.empty() ? std::string (identifier) : std::string (identifier) + " (" + arguments + ")" };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetAssignment
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalExpressionWriter::GetAssignment (const PascalStatement & statement)
{
    const Expression    & value   = *statement.value;
    Place                 from    = GetPlace (*statement.target);
    bool                  isPart  = statement.target->kind == Kind::Bits || statement.target->kind == Kind::PackedElement || statement.target->kind == Kind::Byte;
    std::vector<Place>    targets;
    std::vector<Place>    sources;
    Want                  want;
    Place                 target;



    if (isPart)
    {
        return from.text + " := " + GetValue (value, from.type).text;
    }

    if (statement.words == 0)
    {
        Search (from, { Want::Kind::String }, 0, targets);

        auto  same = std::ranges::find_if (targets, [&] (const Place & place) { return Get (place.type).length == statement.low; });

        target      = (same != targets.end()) ? *same : Resolve (from, { Want::Kind::String });
        m_isInexact = m_isInexact || same == targets.end();

        return target.text + " := " + GetString (value).text;
    }

    if (value.kind == Kind::Chars)
    {
        return Resolve (from, { Want::Kind::Bytes }).text + " := " + Quote (value.text);
    }

    switch (value.GetClass())
    {
        case Class::Real:        return Resolve (from, { Want::Kind::Real }).text + " := " + GetReal (value).text;
        case Class::LongInteger: return Resolve (from, { Want::Kind::LongInteger, statement.words }).text + " := " + GetLong (value).text;

        case Class::Set:
            target = Resolve (from, { Want::Kind::Set, statement.words });
            return target.text + " := " + GetSet (value, (Get (target.type).kind == PascalType::Kind::Set) ? Get (target.type).base : kAnyType).text;

        default:
            break;
    }

    //  Both have to be of one type.
    if (statement.words > 1 || value.value == Class::Structure)
    {
        want = { Want::Kind::Size, statement.words };
        Search (from, want, 0, targets);

        if (value.kind == Kind::Load)
        {
            Search (GetPlace (*value.a), want, 0, sources);
        }

        for (const Place & one : targets)
        {
            auto  same = std::ranges::find (sources, one.type, &Place::type);

            if (same != sources.end())
            {
                return one.text + " := " + same->text;
            }
        }

        target = Resolve (from, want);
        return target.text + " := " + (sources.empty() ? GetValue (value, target.type).text : sources.front().text);
    }

    target = (value.kind == Kind::Nil) ? GetPointer (from) : Resolve (from, { Want::Kind::Word }, GetType (value));
    return target.text + " := " + GetChecked (value, target.type).text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetTransfer
//
//  OUTPUT and INPUT are the files of a WRITE and a READ that don't have one.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalExpressionWriter::GetTransfer (const PascalStatement & statement)
{
    bool         isWrite = statement.kind == PascalStatement::Kind::Write;
    std::string  text    = isWrite ? "WRITE" : "READ";
    std::string  file    = GetFile (*statement.target);
    std::string  items   = (file == (isWrite ? "OUTPUT" : "INPUT")) ? std::string() : file;



    text += statement.isLine ? "LN" : "";

    for (const PascalWriteItem & item : statement.items)
    {
        std::string  value;

        if (!isWrite)
        {
            Want  want = (item.type == Class::Real)        ? Want { Want::Kind::Real } :
                         (item.type == Class::String)      ? Want { Want::Kind::String } :
                         (item.type == Class::LongInteger) ? Want { Want::Kind::LongInteger } : Want { Want::Kind::Word };

            value = GetPlace (*item.value, want, GetClassType (item.type)).text;
        }
        else if (item.type == Class::PackedChars)
        {
            value = (item.value->kind == Kind::Chars) ? Quote (item.value->text) : GetPlace (*item.value, { Want::Kind::Bytes }).text;
        }
        else
        {
            value = GetClassValue (*item.value, item.type);
        }

        value += (item.width != nullptr) ? ":" + Enclose (GetWord (*item.width, PascalTypes::kInteger), Level::Sum) : "";
        value += (item.digits != nullptr) ? ":" + Enclose (GetWord (*item.digits, PascalTypes::kInteger), Level::Sum) : "";
        items += (items.empty() ? "" : ", ") + value;
    }

    m_io.has   = m_io.has || statement.isChecked;
    m_io.lacks = m_io.lacks || !statement.isChecked;

    return items.empty() ? text : text + " (" + items + ")";
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetWith
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalExpressionWriter::GetWith (const PascalStatement & statement)
{
    auto   with  = m_withs.find (statement.temporary);
    int    type  = (with != m_withs.end()) ? with->second : kAnyType;
    Place  place = GetAddressed (*statement.value);



    return "WITH " + Resolve (place, { Want::Kind::Type, 0, 0, 0, type }, type).text + " DO";
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetFor
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalExpressionWriter::GetFor (const PascalStatement & statement)
{
    Place        target = GetPlace (*statement.target, { Want::Kind::Word });
    std::string  texts[2];
    size_t       next   = 0;



    for (const Expression * value : { statement.value, statement.limit })
    {
        bool  isCheck = value->kind == Kind::Check;

        m_range.has   = m_range.has || isCheck;
        texts[next++] = GetWord (isCheck ? *value->a : *value, target.type).text;
    }

    return std::format ("FOR {} := {} {} {} DO", target.text, texts[0], statement.isDown ? "DOWNTO" : "TO", texts[1]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter::GetSelector
//
//  The compiler makes a Boolean 0 or 1 before its table.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalExpressionWriter::GetSelector (const Expression & value, int & outType)
{
    if (value.IsOrdinalBoolean())
    {
        outType = PascalTypes::kBoolean;
        return GetWord (*value.a, outType).text;
    }

    outType = GetType (value);
    outType = (outType == kAnyType || GetScalar (outType) == Scalar::Boolean || GetScalar (outType) == Scalar::Pointer) ? PascalTypes::kInteger : outType;

    return GetWord (value, outType).text;
}
