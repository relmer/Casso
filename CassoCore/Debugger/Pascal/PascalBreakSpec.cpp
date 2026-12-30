#include "Pch.h"

#include "Debugger/Pascal/PascalBreakSpec.h"

#include "Debugger/AppleWinText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalBreakSpec::TryParseNumber
//
////////////////////////////////////////////////////////////////////////////////

bool PascalBreakSpec::TryParseNumber (std::string_view text, int & outValue)
{
    std::from_chars_result  result = std::from_chars (text.data(), text.data() + text.size(), outValue);



    return !text.empty() && result.ec == std::errc() && result.ptr == text.data() + text.size() && outValue >= 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalBreakSpec::TryParsePlace
//
//  `1.3+14` or `DEMO.3`: decimal numbers, as the compiler's listing has them.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalBreakSpec::TryParsePlace (std::string_view text, PascalBreakSpec & ioSpec)
{
    size_t            dot       = text.find ('.');
    size_t            plus      = text.find ('+');
    std::string_view  segment   = text.substr (0, dot);
    std::string_view  procedure = (dot == std::string_view::npos) ? std::string_view() : text.substr (dot + 1, (plus == std::string_view::npos) ? plus : plus - dot - 1);
    bool              isNumber  = false;



    if (segment.empty() || !TryParseNumber (procedure, ioSpec.position.procedure) || ioSpec.position.procedure == 0)
    {
        return false;
    }

    if (plus != std::string_view::npos && !TryParseNumber (text.substr (plus + 1), ioSpec.position.offset))
    {
        return false;
    }

    isNumber           = TryParseNumber (segment, ioSpec.position.segment);
    ioSpec.segmentName = isNumber ? std::string() : AppleWinText::ToUpper (std::string (segment));
    ioSpec.hasPosition = true;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalBreakSpec::TryTakeWord
//
//  Takes ` <word> <argument>` off the end of the text.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalBreakSpec::TryTakeWord (std::string & ioText, const char * word, std::string & outArgument)
{
    std::string  upper = AppleWinText::ToUpper (ioText);
    std::string  key   = std::string (" ") + word + " ";
    size_t       at    = upper.rfind (key);



    if (at == std::string::npos)
    {
        return false;
    }

    outArgument = ioText.substr (at + key.size());
    ioText      = ioText.substr (0, at);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalBreakSpec::TryParse
//
////////////////////////////////////////////////////////////////////////////////

bool PascalBreakSpec::TryParse (const std::string & text, PascalBreakSpec & outSpec, std::string & outError)
{
    static constexpr const char * kpszForms = "Use BP PASCAL <segment>.<procedure>[+offset], <file>:<line>, CHANGE <expression>, or ERROR [number].";
    PascalBreakSpec               spec;
    std::string                   place     = text;
    std::string                   argument;
    std::string                   hash;
    std::string                   first     = AppleWinText::ToUpper (text.substr (0, text.find (' ')));
    std::string                   rest      = (text.find (' ') == std::string::npos) ? std::string() : text.substr (text.find (' ') + 1);
    size_t                        colon     = 0;
    int                           number    = 0;



    outError = kpszForms;

    if (first == "CHANGE")
    {
        spec.kind = Kind::Change;

        //  IN is an operator too, so the hash is looked for after AT only.
        if (TryTakeWord (rest, "AT", argument))
        {
            if (TryTakeWord (argument, "IN", hash))
            {
                spec.position.segmentHash = hash;
            }

            if (!TryParsePlace (argument, spec))
            {
                return false;
            }
        }

        spec.expression = rest;
        outSpec         = spec;
        return !rest.empty();
    }

    if (first == "ERROR")
    {
        spec.kind = Kind::Error;

        if (!rest.empty())
        {
            if (!TryParseNumber (rest, number))
            {
                return false;
            }

            spec.error = number;
        }

        outSpec = spec;
        return true;
    }

    if (TryTakeWord (place, "IN", hash))
    {
        spec.position.segmentHash = hash;
    }

    colon = place.rfind (':');

    if (colon != std::string::npos)
    {
        spec.kind = Kind::Line;

        if (TryTakeWord (place, "AT", argument) && !TryParsePlace (argument, spec))
        {
            return false;
        }

        colon     = place.rfind (':');
        spec.file = place.substr (0, colon);

        if (colon == std::string::npos || spec.file.empty() || !TryParseNumber (place.substr (colon + 1), spec.line) || spec.line == 0)
        {
            return false;
        }
    }
    else if (!TryParsePlace (place, spec))
    {
        return false;
    }

    outSpec = spec;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalBreakSpec::FormatPosition
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalBreakSpec::FormatPosition (const PascalPosition & position)
{
    return std::format ("{}.{}+{}", position.segment, position.procedure, position.offset);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalBreakSpec::GetPlace
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalBreakSpec::GetPlace() const
{
    switch (kind)
    {
    case Kind::Line:    return std::format ("{}:{}", file, line);
    case Kind::Change:  return expression;
    case Kind::Error:   return error.has_value() ? std::to_string (*error) : std::string ("any");
    default:            return FormatPosition (position);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalBreakSpec::Format
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalBreakSpec::Format() const
{
    std::string  text;



    switch (kind)
    {
    case Kind::Change:
        text = "CHANGE " + expression;

        if (!hasPosition)
        {
            return text;
        }

        text += std::format (" AT {}.{}", position.segment, position.procedure);
        break;

    case Kind::Error:
        return error.has_value() ? std::format ("ERROR {}", *error) : std::string ("ERROR");

    case Kind::Line:
        text = GetPlace();

        if (hasPosition)
        {
            text += " AT " + FormatPosition (position);
        }

        break;

    default:
        text = FormatPosition (position);
        break;
    }

    return position.segmentHash.empty() ? text : text + " IN " + position.segmentHash;
}
