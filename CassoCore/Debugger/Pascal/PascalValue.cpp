#include "Pch.h"

#include "Debugger/Pascal/PascalValue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValue::MakeOrdinal
//
//  A word of 16 bits, as the p-machine has it.
//
////////////////////////////////////////////////////////////////////////////////

PascalValue PascalValue::MakeOrdinal (int type, int ordinal)
{
    PascalValue  value;



    value.type    = type;
    value.ordinal = (int16_t) ordinal;
    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValue::MakeReal
//
//  A REAL is a single, so each result is rounded to one.
//
////////////////////////////////////////////////////////////////////////////////

PascalValue PascalValue::MakeReal (double real)
{
    PascalValue  value;



    value.kind = Kind::Real;
    value.type = PascalTypes::kReal;
    value.real = (float) real;
    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValue::MakeLong
//
////////////////////////////////////////////////////////////////////////////////

PascalValue PascalValue::MakeLong (const PascalLongInteger & number)
{
    PascalValue  value;



    value.kind   = Kind::LongInteger;
    value.number = number;
    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValue::MakeString
//
////////////////////////////////////////////////////////////////////////////////

PascalValue PascalValue::MakeString (std::string_view text)
{
    PascalValue  value;



    value.kind = Kind::String;
    value.type = PascalTypes::kString;
    value.text = text;
    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValue::AddMember
//
////////////////////////////////////////////////////////////////////////////////

void PascalValue::AddMember (int member)
{
    size_t  word = (size_t) member / PascalTypes::kWordBits;



    words.resize ((std::max) (words.size(), word + 1));
    words[word] |= (Word) (1 << (member % PascalTypes::kWordBits));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValue::GetText
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalValue::GetText (const PascalTypes & types) const
{
    PascalValueText::Words  value;



    switch (kind)
    {
        case Kind::Real:
            PascalValueText::SetReal (real, value);
            return PascalValueText::Format (types, PascalTypes::kReal, value);

        case Kind::LongInteger:  return number.GetText();
        case Kind::String:       return PascalValueText::Quote (text);
        case Kind::Set:          return PascalValueText::FormatMembers (types, type, words);
        case Kind::Structure:    return PascalValueText::Format (types, type, words);
        case Kind::Pointer:      return PascalValueText::FormatPointer ((Word) ordinal);

        default:
            return (type == PascalTypes::kUnknown) ? PascalValueText::FormatWord ((Word) ordinal) : types.GetOrdinalText (type, ordinal);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValue::GetTypeText
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalValue::GetTypeText (const PascalTypes & types) const
{
    switch (kind)
    {
        case Kind::LongInteger:  return std::format ("INTEGER[{}]", number.GetLength());
        case Kind::Set:          return (type == PascalTypes::kUnknown) ? std::string ("SET") : "SET OF " + types.GetText (types.GetHost (type));
        case Kind::Pointer:      return (type == PascalTypes::kUnknown) ? std::string ("NIL") : types.GetText (type);
        default:                 return types.GetText (type);
    }
}
