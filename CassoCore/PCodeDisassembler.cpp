#include "Pch.h"

#include "PCodeDisassembler.h"
#include "Disassembler.h"
#include "Debugger/Pascal/PCodeDialect.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDisassembler::Cursor::ReadByte
//
////////////////////////////////////////////////////////////////////////////////

int PCodeDisassembler::Cursor::ReadByte()
{
    if (at >= end)
    {
        overrun = true;
        return 0;
    }

    return segment[at++];
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDisassembler::Cursor::ReadBig
//
////////////////////////////////////////////////////////////////////////////////

int PCodeDisassembler::Cursor::ReadBig()
{
    int  first = ReadByte();
    int  low   = 0;



    if ((first & 0x80) == 0)
    {
        return first;
    }

    low = ReadByte();

    return ((first & 0x7F) << 8) | low;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDisassembler::Cursor::ReadWord
//
////////////////////////////////////////////////////////////////////////////////

int PCodeDisassembler::Cursor::ReadWord()
{
    int  low  = ReadByte();
    int  high = ReadByte();



    return (int16_t) (low | (high << 8));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDisassembler::Cursor::Align
//
////////////////////////////////////////////////////////////////////////////////

void PCodeDisassembler::Cursor::Align()
{
    if ((at & 1) != 0)
    {
        ReadByte();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDisassembler::IsReturn
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeDisassembler::IsReturn (const PCodeLine & line)
{
    return line.isDefined && !line.bytes.empty() && (line.bytes[0] == (Byte) PCodeOp::Rnp || line.bytes[0] == (Byte) PCodeOp::Rbp) && line.mnemonic != kWordDirective;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDisassembler::FormatOffset
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeDisassembler::FormatOffset (size_t offset)
{
    return std::format ("${:04X}", offset);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDisassembler::FormatJump
//
//  A target the jump table doesn't have is written as the operand itself.
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeDisassembler::FormatJump (std::span<const Byte> segment, int distance, size_t next, size_t attributes, PCodeLine & ioLine)
{
    size_t  back  = (size_t) -distance;
    size_t  entry = 0;
    size_t  word  = 0;



    if (distance >= 0)
    {
        ioLine.target = next + (size_t) distance;
        return FormatOffset (*ioLine.target);
    }

    if (back <= attributes && attributes - back + 1 < segment.size())
    {
        entry = attributes - back;
        word  = (size_t) segment[entry] | ((size_t) segment[entry + 1] << 8);

        if (word <= entry)
        {
            ioLine.target = entry - word;
            return FormatOffset (*ioLine.target);
        }
    }

    return std::format ("table{}", distance);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDisassembler::FormatCompare
//
//  The type compared, and for bytes and words, their count.
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeDisassembler::FormatCompare (Cursor & cursor, PCodeLine & ioLine)
{
    static constexpr const char *  kTypes[] = { nullptr, "REAL", "STRG", "BOOL", "POWR", "BYTE", "WORD" };



    int          type  = cursor.ReadByte();
    int          index = type / 2;
    std::string  text;



    ioLine.first = type;

    if ((type & 1) != 0 || index == 0 || index >= (int) std::size (kTypes))
    {
        return std::to_string (type);
    }

    text = kTypes[index];

    if (type == kCompareByte || type == kCompareWord)
    {
        ioLine.second = cursor.ReadBig();
        text         += ',';
        text         += std::to_string (ioLine.second);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDisassembler::FormatChars
//
//  A count and that many characters, in quotes.
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeDisassembler::FormatChars (Cursor & cursor, PCodeLine & ioLine)
{
    int          count = cursor.ReadByte();
    std::string  text  = "'";



    for (int i = 0; i < count && !cursor.overrun; i++)
    {
        int  c = cursor.ReadByte();

        ioLine.chars += (char) c;
        c            &= 0x7F;
        text         += (c >= 0x20 && c < 0x7F) ? (char) c : '.';
    }

    text += '\'';

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDisassembler::FormatConstant
//
//  A count and, on an even offset, that many words.
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeDisassembler::FormatConstant (Cursor & cursor, PCodeLine & ioLine)
{
    int          count = cursor.ReadByte();
    std::string  text;



    cursor.Align();

    for (int i = 0; i < count && !cursor.overrun; i++)
    {
        int  word = cursor.ReadWord();

        ioLine.words.push_back ((Word) word);
        text += (i == 0) ? "" : ",";
        text += std::to_string (word);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDisassembler::FormatOperand
//
//  outCases is the size of XJP's table, which follows the jump after XJP.
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeDisassembler::FormatOperand (const PCodeDialect & dialect, PCodeOperand operand, Cursor & cursor, size_t attributes, PCodeLine & ioLine, int & outCases)
{
    const char *  name = nullptr;



    switch (operand)
    {
        case PCodeOperand::UByte:
            ioLine.first = cursor.ReadByte();
            return std::to_string (ioLine.first);

        case PCodeOperand::Big:
            ioLine.first = cursor.ReadBig();
            return std::to_string (ioLine.first);

        case PCodeOperand::Word:
            ioLine.first = cursor.ReadWord();
            return std::to_string (ioLine.first);

        case PCodeOperand::LexBig:
        case PCodeOperand::SegBig:
            ioLine.first  = cursor.ReadByte();
            ioLine.second = cursor.ReadBig();
            return std::format ("{},{}", ioLine.first, ioLine.second);

        case PCodeOperand::TwoBytes:
            ioLine.first  = cursor.ReadByte();
            ioLine.second = cursor.ReadByte();
            return std::format ("{},{}", ioLine.first, ioLine.second);

        case PCodeOperand::Jump:
            ioLine.first = (int8_t) cursor.ReadByte();
            return FormatJump (cursor.segment, ioLine.first, cursor.at, attributes, ioLine);

        case PCodeOperand::Chars:
            return FormatChars (cursor, ioLine);

        case PCodeOperand::Constant:
            return FormatConstant (cursor, ioLine);

        case PCodeOperand::Compare:
            return FormatCompare (cursor, ioLine);

        case PCodeOperand::Case:
            cursor.Align();
            ioLine.first  = cursor.ReadWord();
            ioLine.second = cursor.ReadWord();
            outCases      = (ioLine.second >= ioLine.first) ? ioLine.second - ioLine.first + 1 : 0;
            return std::format ("{},{}", ioLine.first, ioLine.second);

        case PCodeOperand::Standard:
            ioLine.first = cursor.ReadByte();
            name         = dialect.GetStandardProcedure ((Byte) ioLine.first);
            return (name != nullptr) ? std::string (name) : std::to_string (ioLine.first);

        default:
            break;
    }

    return {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDisassembler::AddCases
//
//  The words of XJP's table, each written as its target.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeDisassembler::AddCases (Cursor & cursor, int cases, std::vector<PCodeLine> & outLines)
{
    for (int i = 0; i < cases && cursor.at + 2 <= cursor.end; i++)
    {
        PCodeLine  line;
        size_t     at   = cursor.at;
        size_t     word = (size_t) cursor.segment[at] | ((size_t) cursor.segment[at + 1] << 8);

        line.offset    = at;
        line.bytes     = { cursor.segment[at], cursor.segment[at + 1] };
        line.mnemonic  = kWordDirective;
        line.operand   = (word <= at) ? FormatOffset (at - word) : std::to_string (word);
        line.isDefined = true;
        line.isCase    = true;

        if (word <= at)
        {
            line.target = at - word;
        }

        outLines.push_back (std::move (line));
        cursor.at += 2;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDisassembler::Disassemble
//
////////////////////////////////////////////////////////////////////////////////

void PCodeDisassembler::Disassemble (const PCodeDialect      & dialect,
                                     std::span<const Byte>     segment,
                                     size_t                    start,
                                     size_t                    end,
                                     size_t                    attributes,
                                     std::vector<PCodeLine>  & outLines)
{
    Cursor  cursor  = { segment, start, (std::min) (end, segment.size()) };
    int     cases   = 0;
    int     pending = 0;



    while (cursor.at < cursor.end)
    {
        PCodeLine  line;
        size_t     first  = cursor.at;
        Byte       opcode = segment[cursor.at++];

        line.offset    = first;
        line.isDefined = true;
        line.opcode    = opcode;

        if (opcode < PCodeDialect::kFirstOpcode)
        {
            line.mnemonic = "SLDC";
            line.first    = opcode;
            line.operand  = std::to_string (line.first);
        }
        else if (opcode >= (Byte) PCodeOp::Sind)
        {
            line.mnemonic = "SIND";
            line.first    = opcode - (Byte) PCodeOp::Sind;
            line.operand  = std::to_string (line.first);
        }
        else if (opcode >= (Byte) PCodeOp::Sldo)
        {
            line.mnemonic = "SLDO";
            line.first    = opcode - (Byte) PCodeOp::Sldo + 1;
            line.operand  = std::to_string (line.first);
        }
        else if (opcode >= (Byte) PCodeOp::Sldl)
        {
            line.mnemonic = "SLDL";
            line.first    = opcode - (Byte) PCodeOp::Sldl + 1;
            line.operand  = std::to_string (line.first);
        }
        else
        {
            const PCodeOpcode &  entry = dialect.GetOpcode (opcode);

            line.mnemonic  = entry.mnemonic;
            line.operand   = FormatOperand (dialect, entry.operand, cursor, attributes, line, cases);
            line.isDefined = entry.operand != PCodeOperand::Undefined;
        }

        if (cursor.overrun)
        {
            line.mnemonic  = kUndefinedMnemonic;
            line.isDefined = false;
            line.operand.clear();
        }

        line.bytes.assign (segment.begin() + first, segment.begin() + cursor.at);
        outLines.push_back (std::move (line));

        if (cursor.overrun)
        {
            break;
        }

        if (pending > 0)
        {
            AddCases (cursor, pending, outLines);
        }

        pending = cases;
        cases   = 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDisassembler::FormatLine
//
//  Bytes past the column's width are written as two dots.
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeDisassembler::FormatLine (const PCodeLine & line)
{
    constexpr size_t  kBytesColumnWidth    = kListBytes * 3;
    constexpr size_t  kMnemonicColumnWidth = 5;



    std::string  text  = std::format ("{:04X}  ", line.offset);
    std::string  hex;
    size_t       count = (line.bytes.size() > kListBytes) ? kListBytes - 1 : line.bytes.size();



    for (size_t i = 0; i < count; i++)
    {
        hex += Disassembler::FormatHexByte (line.bytes[i]);
        hex += ' ';
    }

    hex += (line.bytes.size() > kListBytes) ? ".." : "";
    hex.resize ((std::max) (hex.size(), kBytesColumnWidth), ' ');

    text += hex;
    text += ' ';
    text += line.mnemonic;

    if (!line.operand.empty())
    {
        text.append ((line.mnemonic.size() < kMnemonicColumnWidth) ? kMnemonicColumnWidth - line.mnemonic.size() : 0, ' ');
        text += ' ';
        text += line.operand;
    }

    return text;
}
