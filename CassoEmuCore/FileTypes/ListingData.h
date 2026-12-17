#pragma once

#include "Pch.h"

#include "Disassembler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ListingDataStyle
//
//  How a listing writes data: whether a length byte and that many
//  characters is a Pascal string (STR), whether text with the high bit set
//  is text, and the quotation mark each kind of text is written between.
//  Merlin writes high-bit text between double quotes and plain text between
//  single quotes.
//
////////////////////////////////////////////////////////////////////////////////

struct ListingDataStyle
{
    bool  pascalStrings = false;
    bool  highBitText   = false;
    char  plainQuote    = '"';
    char  highBitQuote  = '"';
};





////////////////////////////////////////////////////////////////////////////////
//
//  ListingData
//
//  Data in a disassembly listing, one line at a time up to a limit, such as
//  the next label or instruction: a Pascal string as STR, a run of zeros as
//  DS, a run of text as ASC, or else up to eight bytes as HEX, ending where
//  a run of zeros or text starts.
//
////////////////////////////////////////////////////////////////////////////////

class ListingData
{
public:
    static DisassembledInstruction  MakeLine (std::span<const Byte>     bytes,
                                       uint32_t                  origin,
                                       uint32_t                & ioAt,
                                       uint32_t                  limit,
                                       const ListingDataStyle  & style);

    //  A length byte, then that many printable characters, none of them a
    //  quotation mark.
    static bool  TryGetPascalString (std::span<const Byte> bytes, uint32_t at, size_t & outLength);

    //  `L1234`, or `L012345` past the first bank.
    static std::string  MakeLabel (uint32_t address);

    //  The operand's first $ and the hex digits after it become `text`.
    static void  ReplaceNumber (std::string & ioOperand, const std::string & text);

    //  The column a label line's text starts in: under the bytes.
    static constexpr const char *  kLabelIndent = "      ";

    static constexpr uint32_t  kWordLimit  = 0x10000;
    static constexpr size_t    kHexPerLine = 8;
    static constexpr size_t    kMinString  = 2;
    static constexpr size_t    kMinZeroRun = 4;
    static constexpr size_t    kMinText    = 5;

private:
    static size_t  CountZeros      (std::span<const Byte> bytes, uint32_t at, uint32_t limit);
    static size_t  CountText       (std::span<const Byte> bytes, uint32_t at, uint32_t limit, bool highBit, char quote);
    static size_t  CountAnyText    (std::span<const Byte> bytes, uint32_t at, uint32_t limit, const ListingDataStyle & style, bool & outHighBit);
    static size_t  CountLikelyText (std::span<const Byte> bytes, uint32_t at, uint32_t limit, const ListingDataStyle & style, bool & outHighBit);

    static constexpr Byte  kFirstPrintable = 0x20;
    static constexpr Byte  kLastPrintable  = 0x7E;
    static constexpr Byte  kHighBit        = 0x80;
};
