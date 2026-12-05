#include "Pch.h"

#include "FileTypes/OmfFile.h"
#include "Core/TextEncoding.h"
#include "FileTypes/AddressNames.h"
#include "FileTypes/AppleWorks.h"
#include "FileTypes/OmfListing.h"
#include "FileTypes/TextCharset.h"
#include "Machines/Apple2/Common/VolumeImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  OmfFile::Reader::ReadByte
//
////////////////////////////////////////////////////////////////////////////////

Byte OmfFile::Reader::ReadByte()
{
    if (at >= bytes.size())
    {
        failed = true;
        return 0;
    }

    return bytes[at++];
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfFile::Reader::ReadNumber
//
//  Low byte first, as the 65816 orders it.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t OmfFile::Reader::ReadNumber (size_t width)
{
    uint32_t  value = 0;



    for (size_t i = 0; i < width; i++)
    {
        uint32_t  b = ReadByte();

        if (i < 4)
        {
            value |= b << (8 * i);
        }
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfFile::Reader::ReadLabel
//
//  Trailing spaces, which pad a fixed-length label, are dropped.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring OmfFile::Reader::ReadLabel()
{
    size_t        length = (labelLen == 0) ? ReadByte() : labelLen;
    std::wstring  text;



    if (failed || at + length > bytes.size())
    {
        failed = true;
        return std::wstring();
    }

    text = TextCharset::DecodeLine (bytes.subspan (at, length), Charset::MacOsRoman);
    at  += length;

    while (!text.empty() && text.back() == L' ')
    {
        text.pop_back();
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfFile::Reader::ReadHex
//
////////////////////////////////////////////////////////////////////////////////

std::wstring OmfFile::Reader::ReadHex (size_t count)
{
    std::wstring  text;



    for (size_t i = 0; i < count && !failed; i++)
    {
        text += std::format (L"{}{:02X}", text.empty() ? L"" : L" ", ReadByte());
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfFile::Matches
//
////////////////////////////////////////////////////////////////////////////////

bool OmfFile::Matches (const FileFacts & facts, std::span<const Byte> bytes)
{
    return facts.IsProDos() && facts.type >= kFirstType && facts.type <= kLastType && Check (bytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfFile::Check
//
//  The first segment's header reads.
//
////////////////////////////////////////////////////////////////////////////////

bool OmfFile::Check (std::span<const Byte> bytes)
{
    Header  header;



    return ReadHeader (bytes, header);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfFile::DescribeKind
//
//  The low five bits are the segment's type, the high byte its attributes.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring OmfFile::DescribeKind (Word kind)
{
    static constexpr std::pair<Word, const wchar_t *>  kAttributes[] =
    {
        { 0x4000, L"private" },                 { 0x2000, L"position independent" },
        { 0x1000, L"skip" },                    { 0x0800, L"reload" },
        { 0x0400, L"absolute bank" },           { 0x0200, L"no special memory" },
        { 0x0100, L"bank relative" },
    };



    std::wstring  text;



    switch (kind & 0x1F)
    {
        case 0x00: text = L"code";                       break;
        case 0x01: text = L"data";                       break;
        case 0x02: text = L"jump table";                 break;
        case 0x04: text = L"pathname";                   break;
        case 0x08: text = L"library dictionary";         break;
        case 0x10: text = L"initialization";             break;
        case 0x12: text = L"direct page and stack";      break;
        default:   text = std::format (L"type ${:02X}", kind & 0x1F); break;
    }

    text += (kind & 0x8000) ? L", dynamic" : L", static";

    for (const auto & [bit, name] : kAttributes)
    {
        if (kind & bit)
        {
            text += std::wstring (L", ") + name;
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfFile::ReadHeader
//
//  Version 1's kind byte has its attributes in the top three bits, which
//  map to the high three of version 2's word. Version 1 has no load name.
//
////////////////////////////////////////////////////////////////////////////////

bool OmfFile::ReadHeader (std::span<const Byte> bytes, Header & outHeader)
{
    Reader  reader;



    if (bytes.size() < kMinHeader)
    {
        return false;
    }

    outHeader.labelLen  = bytes[13];
    outHeader.numberLen = bytes[14];
    outHeader.version   = bytes[15];
    outHeader.length    = AppleWorks::ReadLong (bytes, 0);
    outHeader.reserved  = AppleWorks::ReadLong (bytes, 4);
    outHeader.memory    = AppleWorks::ReadLong (bytes, 8);
    outHeader.bankSize  = AppleWorks::ReadLong (bytes, 16);
    outHeader.kind      = AppleWorks::ReadWord (bytes, 20);
    outHeader.org       = AppleWorks::ReadLong (bytes, 24);
    outHeader.align     = AppleWorks::ReadLong (bytes, 28);
    outHeader.number    = AppleWorks::ReadWord (bytes, 34);
    outHeader.entry     = AppleWorks::ReadLong (bytes, 36);
    outHeader.nameAt    = AppleWorks::ReadWord (bytes, 40);
    outHeader.dataAt    = AppleWorks::ReadWord (bytes, 42);

    if (outHeader.version == 1)
    {
        outHeader.length *= kBlockBytes;
        outHeader.kind    = (Word) ((bytes[12] & 0x1F) | ((bytes[12] & 0xE0) << 8));
    }

    if ((outHeader.version != 1 && outHeader.version != 2) || outHeader.numberLen != 4 || bytes[32] != 0)
    {
        return false;
    }

    if (outHeader.nameAt < kMinHeader || outHeader.dataAt <= outHeader.nameAt || outHeader.length < outHeader.dataAt || outHeader.length > bytes.size())
    {
        return false;
    }

    reader.bytes    = bytes.first (outHeader.dataAt);
    reader.at       = outHeader.nameAt;
    reader.labelLen = outHeader.labelLen;

    if (outHeader.version >= 2)
    {
        reader.labelLen    = kLoadName;
        outHeader.loadName = reader.ReadLabel();
        reader.labelLen    = outHeader.labelLen;
    }

    outHeader.name = reader.ReadLabel();

    return !reader.failed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfFile::ReadExpression
//
//  An expression is postfix: operands and operators to a $00.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring OmfFile::ReadExpression (Reader & reader)
{
    static constexpr const wchar_t *  kOperators[] =
    {
        L"+", L"-", L"*", L"/", L"mod", L"neg", L"shift", L"and", L"or", L"eor", L"not",
        L"<=", L">=", L"<>", L"<", L">", L"=", L"&", L"|", L"^", L"~",
    };



    std::wstring  text;



    while (!reader.failed)
    {
        Byte          op = reader.ReadByte();
        std::wstring  term;

        if (op == 0x00)
        {
            break;
        }

        if (op >= 0x01 && op <= 0x15)
        {
            term = kOperators[op - 1];
        }
        else
        {
            switch (op)
            {
                case 0x80: term = L"*";                                                       break;
                case 0x81: term = std::format (L"${:X}", reader.ReadNumber (reader.numberLen)); break;
                case 0x82: term = L"weak(" + reader.ReadLabel() + L")";                      break;
                case 0x83: term = reader.ReadLabel();                                         break;
                case 0x84: term = L"len(" + reader.ReadLabel() + L")";                       break;
                case 0x85: term = L"type(" + reader.ReadLabel() + L")";                      break;
                case 0x86: term = L"count(" + reader.ReadLabel() + L")";                     break;
                case 0x87: term = std::format (L"rel(${:X})", reader.ReadNumber (reader.numberLen)); break;

                default:
                    reader.failed = true;
                    term          = std::format (L"?${:02X}", op);
                    break;
            }
        }

        text += (text.empty() ? L"" : L" ") + term;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfFile::BuildImage
//
//  A GLOBAL, LOCAL, EQU or GEQU record's length is a byte in version 1 and
//  a word after. An opcode not in the appendix ends the segment's image.
//  CONST and LCONST bytes are copied, DS and expression records are zeros,
//  and each other record is a note at the offset it comes at.
//
////////////////////////////////////////////////////////////////////////////////

void OmfFile::BuildImage (const Header & header, std::span<const Byte> segment, OmfSegmentImage & outImage)
{
    Reader                 reader;
    std::vector<size_t>    fromImage;
    bool                   ended = false;



    reader.bytes     = segment;
    reader.at        = header.dataAt;
    reader.labelLen  = header.labelLen;
    reader.numberLen = header.numberLen;

    while (!reader.failed && !ended && reader.at < segment.size())
    {
        Byte  op = reader.ReadByte();

        if (op == 0x00)
        {
            ended = true;
        }
        else if (op <= 0xDF || op == 0xF2)
        {
            size_t  count = (op == 0xF2) ? reader.ReadNumber (header.numberLen) : op;

            count = std::min (count, segment.size() - std::min (reader.at, segment.size()));
            outImage.bytes.insert (outImage.bytes.end(), segment.begin() + reader.at, segment.begin() + reader.at + count);
            reader.at += count;
        }
        else if (op == 0xF7)
        {
            ReadSuper (reader, outImage, fromImage);
        }
        else if (!TryReadRecord (op, header, reader, outImage))
        {
            AddNote (outImage, std::format ("Opcode ${:02X} isn't an OMF record; the rest of the segment isn't listed.", op));
            ended = true;
        }
    }

    if (!ended)
    {
        AddNote (outImage, "The segment ends before its END record.");
    }

    ResolveRelocations (fromImage, outImage);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfFile::TryReadRecord
//
//  A record other than bytes, END and SUPER; false for an opcode that isn't
//  a record.
//
////////////////////////////////////////////////////////////////////////////////

bool OmfFile::TryReadRecord (Byte op, const Header & header, Reader & reader, OmfSegmentImage & ioImage)
{
    size_t  numberLen = header.numberLen;
    size_t  lengthLen = (header.version == 1) ? 1 : 2;



    switch (op)
    {
        case 0xE0: AddNote (ioImage, std::format ("ALIGN ${:X}", reader.ReadNumber (numberLen))); break;
        case 0xE1: AddNote (ioImage, std::format ("ORG ${:X}", reader.ReadNumber (numberLen)));   break;
        case 0xE4: AddNote (ioImage, "USING " + ReadLabelText (reader));                          break;
        case 0xE5: AddNote (ioImage, "STRONG " + ReadLabelText (reader));                         break;

        case 0xE2:
        case 0xF5:
            ReadRelocation (reader, (op == 0xE2) ? numberLen : 2, false, ioImage);
            break;

        case 0xE3:
        case 0xF6:
            ReadRelocation (reader, (op == 0xE3) ? numberLen : 2, true, ioImage);
            break;

        case 0xE6:
        case 0xE7:
        case 0xEF:
        case 0xF0:
            ReadSymbol (op, reader, lengthLen, ioImage);
            break;

        case 0xE8:
        {
            uint32_t  start = reader.ReadNumber (numberLen);

            AddNote (ioImage, std::format ("MEM ${:X} to ${:X}", start, reader.ReadNumber (numberLen)));
            break;
        }

        case 0xEB:
        case 0xEC:
        case 0xED:
        case 0xEE:
        case 0xF3:
            ReadExpressionRecord (op, reader, ioImage);
            break;

        case 0xF1:
            ioImage.bytes.resize (ioImage.bytes.size() + reader.ReadNumber (numberLen), 0);
            break;

        case 0xF4:
        {
            uint32_t  number = reader.ReadNumber (2);
            uint32_t  offset = reader.ReadNumber (numberLen);

            AddNote (ioImage, std::format ("ENTRY segment {}, at ${:X}, {}", number, offset, ReadLabelText (reader)));
            break;
        }

        default:
            return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfFile::ReadRelocation
//
//  RELOC and cRELOC, INTERSEG and cINTERSEG: the field's size and shift,
//  its offset, for an INTERSEG the file and segment numbers (a cINTERSEG has
//  only a segment byte), and the offset referred to.
//
////////////////////////////////////////////////////////////////////////////////

void OmfFile::ReadRelocation (Reader & reader, size_t numberLen, bool interseg, OmfSegmentImage & ioImage)
{
    OmfRelocation  relocation;



    relocation.size   = reader.ReadByte();
    relocation.shift  = (int8_t) reader.ReadByte();
    relocation.offset = reader.ReadNumber (numberLen);

    if (interseg && numberLen != 2)
    {
        reader.ReadNumber (2);
        relocation.segment = (int) reader.ReadNumber (2);
    }
    else if (interseg)
    {
        relocation.segment = reader.ReadByte();
    }

    relocation.value = reader.ReadNumber (numberLen);
    ioImage.relocations.push_back (relocation);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfFile::ReadSymbol
//
//  A GLOBAL or LOCAL labels the offset it comes at; a GEQU or EQU is a note
//  with its expression.
//
////////////////////////////////////////////////////////////////////////////////

void OmfFile::ReadSymbol (Byte op, Reader & reader, size_t lengthLen, OmfSegmentImage & ioImage)
{
    const char   * name   = (op == 0xE6) ? "GLOBAL" : (op == 0xE7) ? "GEQU" : (op == 0xEF) ? "LOCAL" : "EQU";
    std::string    label  = ReadLabelText (reader);
    uint32_t       length = reader.ReadNumber (lengthLen);
    Byte           type   = reader.ReadByte();
    Byte           priv   = reader.ReadByte();
    std::string    text   = std::format ("{} {}, length {}, type '{}'{}", name, label, length, (char) (type & 0x7F), priv ? ", private" : "");



    if (op == 0xE7 || op == 0xF0)
    {
        AddNote (ioImage, text + " = " + TextEncoding::WideToNarrow (ReadExpression (reader)));
        return;
    }

    ioImage.labels.emplace ((uint32_t) ioImage.bytes.size(), label);
    AddNote (ioImage, text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfFile::ReadExpressionRecord
//
//  EXPR, ZEXPR, BEXPR, LEXPR and RELEXPR: the field's size, for a RELEXPR
//  the offset it is relative to, and the expression. The field is zeros.
//
////////////////////////////////////////////////////////////////////////////////

void OmfFile::ReadExpressionRecord (Byte op, Reader & reader, OmfSegmentImage & ioImage)
{
    const char  * name  = (op == 0xEB) ? "EXPR" : (op == 0xEC) ? "ZEXPR" : (op == 0xED) ? "BEXPR" : (op == 0xEE) ? "RELEXPR" : "LEXPR";
    Byte          count = reader.ReadByte();
    std::string   from;



    if (op == 0xEE)
    {
        from = std::format (", from ${:X}", reader.ReadNumber (reader.numberLen));
    }

    AddNote (ioImage, std::format ("{} {} bytes{}: {}", name, count, from, TextEncoding::WideToNarrow (ReadExpression (reader))));
    ioImage.bytes.resize (ioImage.bytes.size() + count, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfFile::ReadSuper
//
//  A SUPER record is a type and then, for each 256-byte page of the
//  segment, a count less one and that many offsets in the page, or a byte
//  with the high bit set and the pages to skip in its low seven. Type 0 is
//  a two-byte RELOC, type 1 a three-byte RELOC; 2 is a three-byte INTERSEG
//  whose third byte is the segment, 3 to 13 three-byte INTERSEGs to
//  segments 1 to 11, 14 to 25 two-byte INTERSEGs to segments 1 to 12, and
//  26 to 37 the same of the bank. The offset referred to is the field's
//  bytes, read by ResolveRelocations.
//
////////////////////////////////////////////////////////////////////////////////

void OmfFile::ReadSuper (Reader & reader, OmfSegmentImage & ioImage, std::vector<size_t> & ioFromImage)
{
    size_t         length = reader.ReadNumber (4);
    Byte           type   = reader.ReadByte();
    size_t         end    = std::min (reader.at + ((length > 0) ? length - 1 : 0), reader.bytes.size());
    uint32_t       page   = 0;
    size_t         first  = ioFromImage.size();
    OmfRelocation  pattern;



    pattern.size   = (type == 0 || type >= kSuperShortInterseg) ? 2 : 3;
    pattern.shift   = (type >= kSuperBankInterseg) ? -16 : 0;
    pattern.segment = (type >= kSuperBankInterseg) ? type - kSuperBankInterseg + 1 :
                      (type >= kSuperShortInterseg) ? type - kSuperShortInterseg + 1 :
                      (type >= kSuperLongInterseg) ? type - kSuperLongInterseg + 1 : 0;

    while (reader.at < end)
    {
        Byte  count = reader.ReadByte();

        if (count & 0x80)
        {
            page += count & 0x7F;
            continue;
        }

        for (size_t i = 0; i <= count && reader.at < end; i++)
        {
            OmfRelocation  relocation = pattern;

            relocation.offset = page * kPageBytes + reader.ReadByte();
            ioFromImage.push_back (ioImage.relocations.size());
            ioImage.relocations.push_back (relocation);
        }

        page++;
    }

    //  An INTERSEG1 field's third byte is the segment it refers to.
    if (type == kSuperInterseg1)
    {
        for (size_t i = first; i < ioFromImage.size(); i++)
        {
            OmfRelocation  & relocation = ioImage.relocations[ioFromImage[i]];

            relocation.size    = 2;
            relocation.segment = (relocation.offset + 2 < ioImage.bytes.size()) ? ioImage.bytes[relocation.offset + 2] : 0;
        }
    }

    reader.at = end;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfFile::ResolveRelocations
//
//  A SUPER relocation refers to the offset in its field. Each RELOC and
//  cRELOC in this segment is applied as though the segment were loaded at
//  zero, so its field reads as the offset it refers to.
//
////////////////////////////////////////////////////////////////////////////////

void OmfFile::ResolveRelocations (const std::vector<size_t> & fromImage, OmfSegmentImage & ioImage)
{
    std::set<size_t>  super (fromImage.begin(), fromImage.end());



    for (size_t index = 0; index < ioImage.relocations.size(); index++)
    {
        OmfRelocation  & relocation = ioImage.relocations[index];
        uint32_t         shifted    = (relocation.shift < 0) ? relocation.value >> -relocation.shift : relocation.value << relocation.shift;

        if (relocation.offset + relocation.size > ioImage.bytes.size())
        {
            continue;
        }

        if (super.contains (index))
        {
            relocation.value = 0;

            for (size_t i = 0; i < relocation.size; i++)
            {
                relocation.value |= (uint32_t) ioImage.bytes[relocation.offset + i] << (8 * i);
            }

            continue;
        }

        if (relocation.segment != 0)
        {
            continue;
        }

        for (size_t i = 0; i < relocation.size; i++)
        {
            ioImage.bytes[relocation.offset + i] = (Byte) (shifted >> (8 * i));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfFile::AddNote
//
//  A note at the end of the bytes so far.
//
////////////////////////////////////////////////////////////////////////////////

void OmfFile::AddNote (OmfSegmentImage & ioImage, const std::string & text)
{
    ioImage.notes[(uint32_t) ioImage.bytes.size()].push_back (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfFile::ReadLabelText
//
////////////////////////////////////////////////////////////////////////////////

std::string OmfFile::ReadLabelText (Reader & reader)
{
    return TextEncoding::WideToNarrow (reader.ReadLabel());
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfFile::Decode
//
//  Each segment's header is comments, then its bytes are listed: a code
//  segment's as 65816 code, starting with 16-bit registers, as GS/OS starts
//  a program, and any other segment's as hex.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT OmfFile::Decode (std::span<const Byte> bytes, const FileFacts & facts, const DecodeOptions & options, DecodedFile & outFile, std::wstring & outError)
{
    HRESULT             hr    = S_OK;
    size_t              at    = 0;
    size_t              count = 0;
    bool                read  = false;
    DisassemblyOptions  names;



    UNREFERENCED_PARAMETER (facts);
    UNREFERENCED_PARAMETER (options);

    AddressNames::SetOptions (AddressNames::Get (AddressNameOs::None), names);
    outFile.disassembly = true;

    while (at < bytes.size())
    {
        Header           header;
        OmfSegmentImage  image;

        read = ReadHeader (bytes.subspan (at), header) && header.length > 0;

        if (!read)
        {
            break;
        }

        count++;
        outFile.lines.push_back (std::format (L"; Segment {}: \"{}\", load name \"{}\", {}, version {}",
                                              header.number,
                                              header.name,
                                              header.loadName,
                                              DescribeKind (header.kind),
                                              (header.version == 1) ? L"1" : (header.nameAt >= 0x30) ? L"2.1" : L"2.0"));
        outFile.lines.push_back (std::format (L"; Length ${:X}, reserved ${:X}, bank size ${:X}, alignment ${:X}, origin ${:X}, entry ${:X}",
                                              header.memory, header.reserved, header.bankSize, header.align, header.org, header.entry));

        BuildImage (header, bytes.subspan (at, header.length), image);
        OmfListing::List (image, header.org, (header.kind & 0x1F) == 0, names, outFile.lines);
        outFile.lines.push_back (std::wstring());

        at += header.length;
    }

    read = count > 0;
    CBRFEx (read, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), outError = L"The file's first segment header doesn't read.");

    if (at < bytes.size())
    {
        outFile.notes.push_back (std::format (L"The {} bytes after segment {} aren't a segment.", bytes.size() - at, count));
    }

Error:
    return hr;
}





