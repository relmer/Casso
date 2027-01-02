#include "Pch.h"

#include "MessageColorizer.h"



static constexpr const char *  s_kpszWhite  = "\x1b[97m";
static constexpr const char *  s_kpszRed    = "\x1b[91m";
static constexpr const char *  s_kpszYellow = "\x1b[93m";
static constexpr const char *  s_kpszCyan   = "\x1b[36m";
static constexpr const char *  s_kpszGreen  = "\x1b[92m";
static constexpr const char *  s_kpszReset  = "\x1b[0m";





////////////////////////////////////////////////////////////////////////////////
//
//  MessageColorizer::Colorize
//
////////////////////////////////////////////////////////////////////////////////

std::string MessageColorizer::Colorize (std::string_view text)
{
    std::string  result;
    size_t       start = 0;
    size_t       end   = 0;



    while (start < text.size())
    {
        end     = std::min (text.find ('\n', start), text.size());
        result += ColorizeLine (text.substr (start, end - start));

        if (end < text.size())
        {
            result += '\n';
        }

        start = end + 1;
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MessageColorizer::ColorizeLine
//
//  A line that is not part of an error, a warning, or a note has no color, such
//  as "Link successful".
//
////////////////////////////////////////////////////////////////////////////////

std::string MessageColorizer::ColorizeLine (std::string_view line)
{
    constexpr std::string_view    kDetailIndent = "       ";
    std::string                   result (line);
    size_t                        start         = 0;
    size_t                        length        = 0;
    const char                  * color         = nullptr;



    if (TryFindLabel (line, start, length, color))
    {
        result = std::format ("{}{}{}{}{}{}{}",
                              s_kpszWhite, line.substr (0, start),
                              color,       line.substr (start, length),
                              s_kpszWhite, ColorizeNames (line.substr (start + length)),
                              s_kpszReset);
    }
    else if (line.starts_with (kDetailIndent))
    {
        result = s_kpszWhite + ColorizeNames (line) + s_kpszReset;
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MessageColorizer::ColorizeNames
//
//  The quotes are white. A quote with no closing quote is plain text.
//
////////////////////////////////////////////////////////////////////////////////

std::string MessageColorizer::ColorizeNames (std::string_view text)
{
    std::string  result;
    size_t       start = 0;
    size_t       open  = text.find ('"');
    size_t       close = 0;



    while (open != std::string_view::npos)
    {
        close = text.find ('"', open + 1);

        if (close == std::string_view::npos)
        {
            break;
        }

        result += text.substr (start, open + 1 - start);
        result += s_kpszGreen;
        result += text.substr (open + 1, close - open - 1);
        result += s_kpszWhite;

        start = close;
        open  = text.find ('"', close + 1);
    }

    result += text.substr (start);

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MessageColorizer::TryFindLabel
//
//  The label is at the start of the line, or after a location, which ends with a
//  digit and a colon. The first one in the line is the label, because the text of
//  a message can have another.
//
////////////////////////////////////////////////////////////////////////////////

bool MessageColorizer::TryFindLabel (std::string_view line, size_t & start, size_t & length, const char *& color)
{
    struct Label
    {
        std::string_view   text;
        const char       * color;
    };

    constexpr Label  kLeadingLabels[] = { { "Error:", s_kpszRed }, { "Warning:", s_kpszYellow } };
    constexpr Label  kLocatedLabels[] = { { ": error:", s_kpszRed }, { ": warning:", s_kpszYellow }, { ": note:", s_kpszCyan } };
    constexpr size_t kSeparatorLength = 2;

    size_t  first = std::string_view::npos;



    for (const Label & label : kLeadingLabels)
    {
        if (line.starts_with (label.text))
        {
            first  = 0;
            start  = 0;
            length = label.text.size();
            color  = label.color;
        }
    }

    for (const Label & label : kLocatedLabels)
    {
        size_t  found = line.find (label.text);

        while (found != std::string_view::npos && (found == 0 || !isdigit ((unsigned char) line[found - 1])))
        {
            found = line.find (label.text, found + 1);
        }

        //  Not true for any label when the line starts with one.
        if (found < first)
        {
            first  = found;
            start  = found + kSeparatorLength;
            length = label.text.size() - kSeparatorLength;
            color  = label.color;
        }
    }

    return first != std::string_view::npos;
}
