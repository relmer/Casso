#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinText
//
//  The words of an AppleWin-style command line: split on blanks, upper
//  cased, and joined back.
//
////////////////////////////////////////////////////////////////////////////////

class AppleWinText
{
public:
    using Tokens = std::vector<std::string>;

    static Tokens       Split   (const std::string & text);
    static std::string  ToUpper (const std::string & text);
    static std::string  Join    (const Tokens & tokens, size_t first);

    //  Four hex digits, after a $ when the first is a letter, so an address
    //  such as FADD isn't read back as the symbol.
    static std::string  FormatAddress (Word address);
};
