#include "Pch.h"

#include "Debugger/Pascal/PCodeEffectText.h"

#include "Debugger/Pascal/PascalValueText.h"
#include "Debugger/Pascal/PascalWatchContext.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffectText::FormatInputs
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeEffectText::FormatInputs (const PascalWatchContext & context, const PCodeEffect::Result & effect)
{
    return FormatValues (context, effect.inputs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffectText::FormatResult
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeEffectText::FormatResult (const PascalWatchContext & context, const PCodeEffect::Result & effect)
{
    if (!effect.isKnown)
    {
        return std::string();
    }

    if (effect.target.has_value())
    {
        return std::format ("jump to {}", *effect.target);
    }

    return effect.isJump ? std::string ("no jump") : FormatValues (context, effect.results);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffectText::FormatValues
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeEffectText::FormatValues (const PascalWatchContext & context, const std::vector<PCodeEffect::Value> & values)
{
    std::string  text;



    for (size_t i = 0; i < (std::min) (values.size(), kMaxValues); i++)
    {
        text += std::format ("{}{}={}", text.empty() ? "" : "  ", FormatLabel (context, values[i]), FormatWords (context, values[i]));
    }

    return (values.size() > kMaxValues) ? text + " ..." : text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffectText::FormatLabel
//
//  Part of a variable has the variable's identifier and the part's address.
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeEffectText::FormatLabel (const PascalWatchContext & context, const PCodeEffect::Value & value)
{
    std::string  identifier;
    size_t       words = (value.format == PCodeEffect::Format::String) ? 0 : value.words.size();



    if (value.kind == PCodeEffect::Kind::Stack)
    {
        return std::format ("stack {}", value.number);
    }

    identifier = context.FindIdentifierAt (value.address);

    if (!identifier.empty() && value.format != PCodeEffect::Format::Byte && FindWhole (context, value.address, words).has_value())
    {
        return identifier;
    }

    switch (value.kind)
    {
        case PCodeEffect::Kind::Local:   return std::format ("word {}",   value.number);
        case PCodeEffect::Kind::Global:  return std::format ("global {}", value.number);
        default:                         return identifier.empty() ? std::format ("${:04X}", value.address) : std::format ("{} (${:04X})", identifier, value.address);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffectText::FindWhole
//
//  A string is as many words as its characters take, so its count isn't compared.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<PascalPlace> PCodeEffectText::FindWhole (const PascalWatchContext & context, Word address, size_t words)
{
    std::string  identifier = context.FindIdentifierAt (address);
    std::string  error;
    PascalPlace  place;



    if (identifier.empty() || !context.TryFindVariable (identifier, place, error) || place.address != address || place.bitWidth != 0)
    {
        return std::nullopt;
    }

    return (words == 0 || context.GetDeclarations()->types.Get (place.type).size == (int) words) ? std::optional<PascalPlace> (place) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffectText::FormatByte
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeEffectText::FormatByte (Word value)
{
    Byte  character = (Byte) (value & 0x7F);



    return (character >= 0x20 && character < 0x7F) ? std::format ("{} ('{}')", value & 0xFF, (char) character) : std::to_string (value & 0xFF);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffectText::FormatWords
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeEffectText::FormatWords (const PascalWatchContext & context, const PCodeEffect::Value & value)
{
    std::optional<PascalPlace>  place = (value.typeAddress.has_value() && value.format != PCodeEffect::Format::String) ? FindWhole (context, *value.typeAddress, value.words.size()) : std::nullopt;
    std::string                 text;



    if (place.has_value() && !value.words.empty())
    {
        return PascalValueText::Format (context.GetDeclarations()->types, place->type, value.words);
    }

    switch (value.format)
    {
        case PCodeEffect::Format::Integer:  return std::to_string ((int16_t) value.words.front());
        case PCodeEffect::Format::Address:  return (value.words.front() == PascalValueText::kNil) ? "NIL" : std::format ("${:04X}", value.words.front());
        case PCodeEffect::Format::Boolean:  return ((value.words.front() & 1) != 0) ? "TRUE" : "FALSE";
        case PCodeEffect::Format::Byte:     return FormatByte (value.words.front());
        case PCodeEffect::Format::Real:     return std::format ("{:g}", PascalValueText::GetReal (value.words));
        case PCodeEffect::Format::Set:      return PascalValueText::FormatMembers (PascalTypes(), PascalTypes::kUnknown, value.words);
        case PCodeEffect::Format::String:   return PascalValueText::Quote (PascalValueText::GetChars (value.words, 1, value.words.front() & 0xFF));
        default:                            break;
    }

    for (size_t i = 0; i < (std::min) (value.words.size(), kMaxWords); i++)
    {
        text += std::format ("{}{}", text.empty() ? "" : ",", (int16_t) value.words[i]);
    }

    return (value.words.size() > kMaxWords) ? text + ",..." : text;
}
