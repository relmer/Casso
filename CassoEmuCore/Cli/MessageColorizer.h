#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  MessageColorizer
//
//  Adds cc65's colors to the text of errors, warnings, and notes. The severity
//  is red, yellow, or cyan, a name in quotes is green, and the rest is white.
//
////////////////////////////////////////////////////////////////////////////////

class MessageColorizer
{
public:
    static std::string  Colorize (std::string_view text);

private:
    static std::string  ColorizeLine  (std::string_view line);
    static std::string  ColorizeNames (std::string_view text);
    static bool         TryFindLabel  (std::string_view line, size_t & start, size_t & length, const char *& color);
};
