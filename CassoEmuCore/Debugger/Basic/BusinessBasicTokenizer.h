#pragma once

#include "Pch.h"

#include "ApplesoftTokenizer.h"

class BusinessBasicRelease;





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicTokenizer
//
//  A listing as the Apple ///'s Business BASIC stores a typed program, by
//  the rules of CRUNCH in Apple's source listing of the interpreter. A word
//  is a token only between separators: `FOR I=1 TO 9` has three tokens and
//  `FORI=1TO9` is stored as its letters and digits. Spaces are not stored
//  outside a string, a REM and a DATA statement. Each line is its length,
//  its number low byte first, its tokens and a zero; a line of zero length
//  and number ends the program. The words, and some of the rules, differ by
//  release.
//
////////////////////////////////////////////////////////////////////////////////

class BusinessBasicTokenizer
{
public:
    static constexpr uint32_t  kMaxLineNumber = 63999;
    static constexpr size_t    kMaxLineBytes  = 255;     // a line's length is one byte
    static constexpr size_t    kHeaderBytes   = 3;       // the length and the number

    //  The error's reasons are worded as ApplesoftTokenizer's are.
    static HRESULT            Tokenize     (const std::string & listing, const BusinessBasicRelease & release, std::vector<Byte> & program, ApplesoftListingError & error);

    //  A line's statements, without its number and the zero after them.
    static std::vector<Byte>  TokenizeLine (std::string_view text, const BusinessBasicRelease & release);

private:
    struct Line
    {
        uint32_t           number = 0;
        std::vector<Byte>  body;
    };

    static constexpr Byte  kEscape     = 0xFF;
    static constexpr Byte  kFirstToken = 0x80;
    static constexpr Byte  kRem        = 0xC0;
    static constexpr Byte  kData       = 0xD4;
    static constexpr Byte  kCat        = 0xD6;     // DATA, IMAGE and CAT are followed by text
    static constexpr Byte  kPrint      = 0xD9;
    static constexpr Byte  kExfn       = 0xA2;     // EXFN. and EXFN%. end in a period
    static constexpr Byte  kExfnInt    = 0xA3;
    static constexpr Byte  kFn         = 0x8D;     // after kEscape
    static constexpr Byte  kLowBits    = 0x7F;
    static constexpr Byte  kFirstShown = 0x21;     // a space and below is skipped

    static bool    TryParseLine    (std::string_view text, size_t index, const BusinessBasicRelease & release, Line & line, ApplesoftListingError & error);
    static bool    TryMatchAnyWord (std::string_view text, size_t at, const BusinessBasicRelease & release, Byte & token, bool & isEscape, size_t & end);
    static bool    TryMatchWord    (std::string_view text, size_t at, std::string_view word, size_t & end);
    static bool    IsSeparator     (Byte ch, const BusinessBasicRelease & release);
    static size_t  CopyThrough     (std::string_view text, size_t at, char last, std::vector<Byte> & body);
};
