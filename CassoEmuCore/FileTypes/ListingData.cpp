#include "Pch.h"

#include "FileTypes/ListingData.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ListingData::MakeLine
//
////////////////////////////////////////////////////////////////////////////////

DisassembledInstruction ListingData::MakeLine (
    std::span<const Byte>     bytes,
    uint32_t                  origin,
    uint32_t                & ioAt,
    uint32_t                  limit,
    const ListingDataStyle  & style)
{
    DisassembledInstruction  line;
    size_t                   length  = 0;
    bool                     highBit = false;
    uint32_t                 end     = ioAt + 1;
    std::string              text;



    limit        = (std::min) (limit, (uint32_t) bytes.size());
    line.address = (Word) (origin + ioAt);

    if (style.pascalStrings && TryGetPascalString (bytes, ioAt, length) && length >= kMinText && ioAt + 1 + length <= limit)
    {
        line.mnemonic = "STR";
        line.operand  = "\"" + std::string (bytes.begin() + ioAt + 1, bytes.begin() + ioAt + 1 + length) + "\"";
        ioAt += 1 + (uint32_t) length;
        return line;
    }

    if ((length = CountZeros (bytes, ioAt, limit)) >= kMinZeroRun)
    {
        line.mnemonic = "DS";
        line.operand  = std::to_string (length);
        ioAt += (uint32_t) length;
        return line;
    }

    if ((length = CountLikelyText (bytes, ioAt, limit, style, highBit)) > 0)
    {
        char  quote = highBit ? style.highBitQuote : style.plainQuote;

        for (uint32_t at = ioAt; at < ioAt + length; at++)
        {
            text += (char) (bytes[at] & ~kHighBit);
        }

        line.mnemonic = "ASC";
        line.operand  = quote + text + quote;
        ioAt += (uint32_t) length;
        return line;
    }

    for (; end < limit && end - ioAt < kHexPerLine; end++)
    {
        if (CountZeros (bytes, end, limit) >= kMinZeroRun || CountLikelyText (bytes, end, limit, style, highBit) > 0)
        {
            break;
        }
    }

    line.mnemonic = "HEX";

    for (; ioAt < end; ioAt++)
    {
        line.operand += Disassembler::FormatHexByte (bytes[ioAt]);
    }

    return line;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ListingData::TryGetPascalString
//
////////////////////////////////////////////////////////////////////////////////

bool ListingData::TryGetPascalString (std::span<const Byte> bytes, uint32_t at, size_t & outLength)
{
    size_t  length = (at < bytes.size()) ? bytes[at] : 0;



    if (length < kMinString || at + 1 + length > bytes.size())
    {
        return false;
    }

    if (CountText (bytes, at + 1, (uint32_t) (at + 1 + length), false, '"') != length)
    {
        return false;
    }

    outLength = length;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ListingData::CountZeros
//
////////////////////////////////////////////////////////////////////////////////

size_t ListingData::CountZeros (std::span<const Byte> bytes, uint32_t at, uint32_t limit)
{
    uint32_t  end = at;



    for (; end < limit && bytes[end] == 0; end++)
    {
    }

    return end - at;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ListingData::CountText
//
//  Printable characters, with the high bit set or clear, other than `quote`.
//
////////////////////////////////////////////////////////////////////////////////

size_t ListingData::CountText (std::span<const Byte> bytes, uint32_t at, uint32_t limit, bool highBit, char quote)
{
    uint32_t  end = at;



    for (; end < limit; end++)
    {
        Byte  value = bytes[end];

        if (((value & kHighBit) != 0) != highBit)
        {
            break;
        }

        value &= (Byte) ~kHighBit;

        if (value < kFirstPrintable || value > kLastPrintable || value == (Byte) quote)
        {
            break;
        }
    }

    return end - at;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ListingData::CountAnyText
//
//  The run of plain text at `at`, or of high-bit text when the style takes it.
//
////////////////////////////////////////////////////////////////////////////////

size_t ListingData::CountAnyText (std::span<const Byte> bytes, uint32_t at, uint32_t limit, const ListingDataStyle & style, bool & outHighBit)
{
    size_t  length = CountText (bytes, at, limit, false, style.plainQuote);



    outHighBit = false;

    if (length == 0 && style.highBitText)
    {
        length     = CountText (bytes, at, limit, true, style.highBitQuote);
        outHighBit = length > 0;
    }

    return length;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ListingData::CountLikelyText
//
//  A run of text at least kMinText long that is mostly letters, digits and
//  spaces, or 0. Code and tables decode as short runs of punctuation, such
//  as `EL/#`, that are not text.
//
////////////////////////////////////////////////////////////////////////////////

size_t ListingData::CountLikelyText (std::span<const Byte> bytes, uint32_t at, uint32_t limit, const ListingDataStyle & style, bool & outHighBit)
{
    size_t  length = CountAnyText (bytes, at, limit, style, outHighBit);
    size_t  words  = 0;



    if (length < kMinText)
    {
        return 0;
    }

    for (size_t i = at; i < at + length; i++)
    {
        Byte  value = (Byte) (bytes[i] & ~kHighBit);

        words += (std::isalnum (value) != 0 || value == ' ') ? 1 : 0;
    }

    return (words * 2 > length) ? length : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ListingData::MakeLabel
//
////////////////////////////////////////////////////////////////////////////////

std::string ListingData::MakeLabel (uint32_t address)
{
    return (address < kWordLimit) ? std::format ("L{:04X}", address) : std::format ("L{:06X}", address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ListingData::ReplaceNumber
//
//  The operand's last $ and the hex digits after it become `text`. The last
//  number in BBR0 $12,$3456 is the branch address.
//
////////////////////////////////////////////////////////////////////////////////

void ListingData::ReplaceNumber (std::string & ioOperand, const std::string & text)
{
    size_t  start = ioOperand.rfind ('$');
    size_t  end   = start;



    if (start == std::string::npos)
    {
        return;
    }

    for (end = start + 1; end < ioOperand.size() && std::isxdigit ((unsigned char) ioOperand[end]); end++)
    {
    }

    ioOperand.replace (start, end - start, text);
}
