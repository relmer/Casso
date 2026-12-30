#include "Pch.h"

#include "Debugger/Basic/BusinessBasicProgram.h"





static constexpr size_t  kMaxLines      = 4096;
static constexpr size_t  kMaxEntries    = 4096;
static constexpr Byte    kSignBit       = 0x80;
static constexpr Byte    kDirectLine    = 0xFF;
static constexpr Byte    kTypeReal      = 0x00;
static constexpr Byte    kTypeLong      = 0x40;
static constexpr Byte    kTypeInteger   = 0x80;
static constexpr Byte    kTypeString    = 0xFF;
static constexpr int     kMaxName       = 64;
static constexpr Word    kStackTop      = 0x1C00;
static constexpr uint32_t  kBankBytes   = 0x8000;
static constexpr size_t    kEndBytes    = 3;          // the zero length and number after the last line
static constexpr int     kDigits        = 6;

//  The statement words from $80 and the words after $FF from $80, as the
//  Reference Manual lists them, in the order of the reserved word lists in
//  Apple's listing (research R19); a null is an unused token.
static constexpr const char * s_kStatementWords[] =
{
    "END", "FOR", "NEXT", "INPUT", "OUTPUT", "DIM", "READ", "WRITE", "OPEN", "CLOSE", nullptr, "TEXT", nullptr, "BYE", nullptr, nullptr,
    nullptr, nullptr, nullptr, "WINDOW", "INVOKE", "PERFORM", nullptr, nullptr, "FRE", "HPOS", "VPOS", "ERRLIN", "ERR", "KBD", "EOF", "TIME$",
    "DATE$", "PREFIX$", "EXFN.", "EXFN%.", "OUTREC", "INDENT", "PROGPREFIX$", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, "POP", "HOME", nullptr,
    "SUB$(", "OFF", "TRACE", "NOTRACE", "NORMAL", "INVERSE", "SCALE(", "RESUME", nullptr, "LET", "GOTO", "IF", "RESTORE", "SWAP", "GOSUB", "RETURN",
    "REM", "STOP", "ON", nullptr, "LOAD", "SAVE", "DELETE", "RUN", "RENAME", "LOCK", "UNLOCK", "CREATE", "EXEC", "CHAIN", nullptr, nullptr,
    nullptr, "CATALOG", nullptr, nullptr, "DATA", "IMAGE", "CAT", "DEF", nullptr, "PRINT", "DEL", "ELSE", "CONT", "LIST", "CLEAR", "GET",
    "NEW",
};

static constexpr const char * s_kEscapeWords[] =
{
    "TAB(", "TO", "SPC(", "USING", "THEN", nullptr, "MOD", "STEP", "AND", "OR", "EXTENSION", "DIV", nullptr, "FN", "NOT", nullptr,
    nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, "AS", "SGN(", "INT(", "ABS(",
    nullptr, "TYP(", "REC(", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, "PDL(", "BUTTON(", "SQR(",
    "RND(", "LOG(", "EXP(", "COS(", "SIN(", "TAN(", "ATN(", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
    nullptr, nullptr, nullptr, "STR$(", "HEX$(", "CHR$(", "LEN(", "VAL(", "ASC(", "TEN(", nullptr, nullptr, "CONV(", "CONV&(", "CONV$(", "CONV%(",
    "LEFT$(", "RIGHT$(", "MID$(", "INSTR(",
};

//  Release 1.23's NEWSTT and ERROR, the bytes the release is identified by.
static constexpr Byte  s_kNewSttBytes[] = { 0xA9, 0x00, 0x85, 0xD6, 0xBA, 0x86, 0x97, 0xA5, 0x0F, 0x85, 0x0E };
static constexpr Byte  s_kErrorBytes[]  = { 0xA9, 0x00, 0x85, 0xD6, 0xA5, 0x0F, 0x85, 0x0E, 0x86, 0x95 };

//  The Reference Manual's error code table.
static const std::map<Byte, const char *>  s_kErrors =
{
    {   1, "NEXT WITHOUT FOR"      }, {   2, "SYNTAX"              }, {   3, "RETURN WITHOUT GOSUB" }, {   4, "OUT OF DATA"      },
    {   5, "ILLEGAL QUANTITY"      }, {   6, "OVERFLOW"            }, {   7, "OUT OF MEMORY"        }, {   8, "UNDEFINED STATEMENT" },
    {   9, "BAD SUBSCRIPT"         }, {  10, "RANGE"               }, {  11, "INVOKE"               }, {  12, "STACK OVERFLOW"   },
    {  13, "REDIM'D ARRAY"         }, {  14, "DIVISION BY ZERO"    }, {  15, "ILLEGAL DIRECT"       }, {  16, "TYPE MISMATCH"    },
    {  17, "STRING TOO LONG"       }, {  18, "FORMULA TOO COMPLEX" }, {  19, "CAN'T CONTINUE"       }, {  20, "UNDEF'D FUNCTION" },
    {  22, "SOS CALL"              }, {  23, "FILES BUSY"          }, {  24, "NOT SOS"              }, {  25, "I/O"              },
    {  26, "FILE TOO LARGE"        }, {  27, "WRITE PROTECT"       }, {  29, "BAD PATH"             }, {  30, "FILE NOT FOUND"   },
    {  31, "PATH NOT FOUND"        }, {  32, "VOLUME NOT FOUND"    }, {  33, "DUPLICATE FILE"       }, {  34, "DISK FULL"        },
    {  35, "FILE LOCKED"           }, {  36, "FILE NOT OPEN"       }, {  37, "DEVICE NOT FOUND"     }, { 253, "EXTRA IGNORED"    },
    { 254, "REENTER"               }, { 255, "BREAK"               },
};





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::GetStatementSignature
//
////////////////////////////////////////////////////////////////////////////////

std::span<const Byte> BusinessBasicProgram::GetStatementSignature()
{
    return s_kNewSttBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::GetErrorSignature
//
////////////////////////////////////////////////////////////////////////////////

std::span<const Byte> BusinessBasicProgram::GetErrorSignature()
{
    return s_kErrorBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::IsPresent
//
////////////////////////////////////////////////////////////////////////////////

bool BusinessBasicProgram::IsPresent (const PeekView & view)
{
    bool  isSame = true;



    for (size_t i = 0; i < std::size (s_kNewSttBytes) && isSame; i++)
    {
        isSame = view ((Word) (kNewStt + i)) == s_kNewSttBytes[i];
    }

    for (size_t i = 0; i < std::size (s_kErrorBytes) && isSame; i++)
    {
        isSame = view ((Word) (kError + i)) == s_kErrorBytes[i];
    }

    return isSame;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::IsPresentInBank
//
//  SOS loads the interpreter into the highest switched bank, which is out
//  of the view while SOS runs with another bank switched in, as at the
//  prompt.
//
////////////////////////////////////////////////////////////////////////////////

bool BusinessBasicProgram::IsPresentInBank (const PeekBank & bank)
{
    static constexpr Byte  kMaxBank = 14;
    Byte                   value    = 0;



    for (int highest = kMaxBank; highest >= 0; highest--)
    {
        if (bank ((Byte) highest, 0, value))
        {
            return IsPresent ([&bank, highest] (Word address)
            {
                Byte  peeked = 0;



                bank ((Byte) highest, (Word) (address - 0x2000), peeked);
                return peeked;
            });
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::GetKeyword
//
////////////////////////////////////////////////////////////////////////////////

const char * BusinessBasicProgram::GetKeyword (Byte token, bool isEscape)
{
    size_t  index = (size_t) (token - kSignBit);



    if (token < kSignBit)
    {
        return nullptr;
    }

    if (isEscape)
    {
        return (index < std::size (s_kEscapeWords)) ? s_kEscapeWords[index] : nullptr;
    }

    return (index < std::size (s_kStatementWords)) ? s_kStatementWords[index] : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::ToDouble
//
//  A mantissa of `bits` bits whose top bit is the hidden one, below the
//  binary point, scaled by the exponent less $80. An exponent of zero is
//  zero.
//
////////////////////////////////////////////////////////////////////////////////

double BusinessBasicProgram::ToDouble (Byte exponent, uint32_t mantissa, int bits, bool isNegative)
{
    double  value = 0;



    if (exponent == 0)
    {
        return 0;
    }

    value = std::ldexp ((double) mantissa, exponent - kSignBit - bits);
    return isNegative ? -value : value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::FormatReal
//
////////////////////////////////////////////////////////////////////////////////

std::string BusinessBasicProgram::FormatReal (const std::array<Byte, 4> & bytes)
{
    uint32_t  mantissa = (uint32_t) (((bytes[1] | kSignBit) << 16) | (bytes[2] << 8) | bytes[3]);



    return FormatNumber (ToDouble (bytes[0], mantissa, 24, (bytes[1] & kSignBit) != 0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::FormatNumber
//
//  Six significant digits, per the Reference Manual's account of PRINT: plain
//  for a magnitude from .01 up to 999999.2, with no zero before the point
//  and none after the last nonzero digit; otherwise a mantissa, E, a sign
//  and two digits, which is what PRINT writes for 1E12 and -.0012345678.
//
////////////////////////////////////////////////////////////////////////////////

std::string BusinessBasicProgram::FormatNumber (double value)
{
    double       magnitude = std::fabs (value);
    std::string  text;
    std::string  sign      = (value < 0) ? "-" : "";
    int          exponent  = 0;



    if (magnitude == 0)
    {
        return "0";
    }

    if (magnitude >= 0.01 && magnitude < 999999.2)
    {
        int  decimals = std::max (0, kDigits - 1 - (int) std::floor (std::log10 (magnitude)));



        text = std::format ("{:.{}f}", magnitude, decimals);

        if (text.find ('.') != std::string::npos)
        {
            text.erase (text.find_last_not_of ('0') + 1);

            if (text.back() == '.')
            {
                text.pop_back();
            }
        }

        if (text.starts_with ("0."))
        {
            text.erase (0, 1);
        }

        return sign + text;
    }

    text     = std::format ("{:.{}e}", magnitude, kDigits - 1);
    exponent = std::stoi (text.substr (text.find ('e') + 1));
    text.erase (text.find ('e'));

    if (text.find ('.') != std::string::npos)
    {
        text.erase (text.find_last_not_of ('0') + 1);

        if (text.back() == '.')
        {
            text.pop_back();
        }
    }

    return std::format ("{}{}E{}{:02}", sign, text, (exponent < 0) ? '-' : '+', std::abs (exponent));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::GetListRows
//
//  A space, the line number and spaces to LIST's column, then the body.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> BusinessBasicProgram::GetListRows (const std::vector<BasicLine> & lines)
{
    std::vector<std::string>  rows;



    for (const BasicLine & line : lines)
    {
        std::string  row = " " + std::to_string (line.number);



        row.append ((size_t) std::max (1, kListColumn - (int) row.size()), ' ');
        rows.push_back (row + line.text);
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::TryParseReference
//
////////////////////////////////////////////////////////////////////////////////

bool BusinessBasicProgram::TryParseReference (const std::string & text, BasicReference & reference)
{
    size_t  at = 0;



    reference = {};

    if (text.empty() || !std::isalpha ((unsigned char) text[0]))
    {
        return false;
    }

    while (at < text.size() && (std::isalnum ((unsigned char) text[at]) || text[at] == '.'))
    {
        reference.name += (char) std::toupper ((unsigned char) text[at]);
        at++;
    }

    if (reference.name.size() > kMaxName)
    {
        return false;
    }

    if (at < text.size())
    {
        switch (text[at])
        {
        case '%': reference.type = BasicType::Integer;     at++; break;
        case '$': reference.type = BasicType::String;      at++; break;
        case '&': reference.type = BasicType::LongInteger; at++; break;
        default:                                                  break;
        }
    }

    if (at == text.size())
    {
        return true;
    }

    if (text[at] != '(' || text.back() != ')')
    {
        return false;
    }

    for (size_t start = at + 1; start < text.size(); )
    {
        size_t  end   = text.find_first_of (",)", start);
        int     value = 0;
        auto    found = std::from_chars (text.data() + start, text.data() + end, value);



        if (end == start || found.ptr != text.data() + end || value < 0)
        {
            return false;
        }

        reference.subscripts.push_back (value);
        start = end + 1;
    }

    return !reference.subscripts.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::TryGetListing
//
//  Each line is its length, its number low byte first, its tokens and a
//  zero; a length of zero ends the program. A word is spaced from a letter,
//  digit or quote on either side, as LIST writes it, and TAB( and SPC( are
//  spaced from what comes before them.
//
////////////////////////////////////////////////////////////////////////////////

bool BusinessBasicProgram::TryGetListing (std::vector<BasicLine> & lines) const
{
    Linear  start  = PeekPointer (kTxtTab);
    Linear  end    = PeekPointer (kVarTab);
    Linear  at     = start;
    bool    isDone = false;
    auto    isWordEdge = [] (char ch) { return std::isalnum ((unsigned char) ch) || ch == '"' || ch == ')' || ch == '%' || ch == '$' || ch == '&' || ch == '.'; };



    lines.clear();

    while (!isDone && lines.size() < kMaxLines && at < end)
    {
        Byte       length = PeekFar (at);
        BasicLine  line;



        if (length == 0)
        {
            isDone = true;
            break;
        }

        line.address = (Word) (at - start);
        line.number  = (Word) (PeekFar (at + 1) | (PeekFar (at + 2) << 8));

        for (Linear body = at + 3; body < at + length && PeekFar (body) != 0; body++)
        {
            Byte          ch       = PeekFar (body);
            bool          isEscape = ch == kEscape;
            const char  * keyword  = nullptr;
            std::string   piece;



            if (isEscape)
            {
                body++;
                ch = PeekFar (body);
            }

            keyword = (ch >= kSignBit) ? GetKeyword (ch, isEscape) : nullptr;

            if (keyword == nullptr)
            {
                piece = std::string (1, (char) (ch & ~kSignBit));
            }
            else
            {
                std::string_view  word    = keyword;
                bool              isSpaced = std::string_view (keyword) == "TAB(" || std::string_view (keyword) == "SPC(";
                Byte              next     = PeekFar (body + 1);



                if (!line.text.empty() && (isSpaced || isWordEdge (line.text.back())) && line.text.back() != ' ')
                {
                    piece = " ";
                }

                piece += word;

                if (!word.ends_with ('(') && next != 0 && next < kSignBit && (std::isalnum (next) || next == '.'))
                {
                    piece += ' ';
                }
            }

            line.pieces.push_back (piece);
            line.text += piece;
        }

        lines.push_back (line);
        at += length;
    }

    return isDone;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::GetCurrentLine
//
//  None in direct mode, where CURLIN's high byte is $FF.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> BusinessBasicProgram::GetCurrentLine() const
{
    Word  line = PeekZeroWord (kCurLin);



    return ((line >> 8) == kDirectLine) ? std::nullopt : std::optional<Word> (line);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::IsAtPrompt
//
//  The interpreter is in direct mode at its prompt.
//
////////////////////////////////////////////////////////////////////////////////

bool BusinessBasicProgram::IsAtPrompt (Byte stackPointer) const
{
    (void) stackPointer;
    return !GetCurrentLine().has_value();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::ReadVariables
//
//  Each is its length, its name, its type byte and its value. The name's
//  characters are letters, digits and periods, so the type byte is the one
//  after the name for which name, type byte and value add up to the length.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<BusinessBasicProgram::VariableEntry> BusinessBasicProgram::ReadVariables() const
{
    Linear                      end     = PeekPointer (kStrEnd);
    Linear                      at      = PeekPointer (kVarTab);
    std::vector<VariableEntry>  entries;



    while (at < end && entries.size() < kMaxEntries)
    {
        Byte           length  = PeekFar (at);
        VariableEntry  entry;
        bool           isFound = false;



        for (BasicType candidate : { BasicType::Real, BasicType::Integer, BasicType::String, BasicType::LongInteger })
        {
            int  name = length - 2 - GetWidth (candidate);



            if (!isFound && name >= 1 && name <= kMaxName && PeekFar (at + 1 + (Linear) name) == GetCode (candidate) && IsName (at + 1, name))
            {
                entry.type  = candidate;
                entry.name  = ReadName (at + 1, name);
                entry.value = at + 2 + (Linear) name;
                isFound     = true;
            }
        }

        if (!isFound)
        {
            break;
        }

        entries.push_back (entry);
        at += length;
    }

    return entries;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::ReadArrays
//
//  Each is its length low byte first, its name, its type byte, the count of
//  subscripts, each size high byte first, and the elements, the first
//  subscript varying fastest.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<BusinessBasicProgram::ArrayEntry> BusinessBasicProgram::ReadArrays() const
{
    Linear                   end     = PeekPointer (kVarTab);
    Linear                   at      = PeekPointer (kAryTab);
    std::vector<ArrayEntry>  entries;



    while (at < end && entries.size() < kMaxEntries)
    {
        Word        length = (Word) (PeekFar (at) | (PeekFar (at + 1) << 8));
        Linear      type   = at + 2;
        ArrayEntry  entry;
        int         count  = 0;



        while (type < at + length && IsNameCharacter (PeekFar (type)) && type - at - 2 < kMaxName)
        {
            type++;
        }

        if (length < 6 || type == at + 2 || at + length > end)
        {
            break;
        }

        entry.type   = GetType (PeekFar (type));
        entry.name   = ReadName (at + 2, (int) (type - at - 2));
        entry.at     = at;
        entry.end    = at + length;
        count        = PeekFar (type + 1);
        entry.values = type + 2 + 2 * (Linear) count;

        for (int dim = 0; dim < count; dim++)
        {
            entry.sizes.push_back (PeekFarWord (type + 2 + 2 * (Linear) dim));
        }

        entries.push_back (entry);
        at += length;
    }

    return entries;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::GetVariables
//
////////////////////////////////////////////////////////////////////////////////

void BusinessBasicProgram::GetVariables (std::vector<BasicVariable> & variables) const
{
    variables.clear();

    for (const VariableEntry & entry : ReadVariables())
    {
        BasicVariable  variable;



        variable.name    = entry.name + GetSuffix (entry.type);
        variable.type    = entry.type;
        variable.address = (Word) entry.value;
        variable.value   = FormatValue (entry.value, entry.type);
        variables.push_back (variable);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::GetArrays
//
////////////////////////////////////////////////////////////////////////////////

void BusinessBasicProgram::GetArrays (std::vector<BasicArray> & arrays) const
{
    arrays.clear();

    for (const ArrayEntry & entry : ReadArrays())
    {
        BasicArray  array;
        size_t      total   = 1;
        int         width   = GetWidth (entry.type);
        Linear      element = entry.values;



        array.name    = entry.name + GetSuffix (entry.type);
        array.type    = entry.type;
        array.address = (Word) entry.at;

        for (Word size : entry.sizes)
        {
            array.sizes.push_back (size);
            total *= size;
        }

        for (size_t i = 0; i < total && element + width <= entry.end; i++, element += width)
        {
            array.values.push_back (FormatValue (element, entry.type));
        }

        arrays.push_back (array);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::GetFrames
//
//  From the newest frame down. A GOSUB is its token, its line, and the text
//  offset. A FOR is its token, a type byte, the loop variable as its
//  distance below VARTAB, the step unpacked with its sign byte after, the
//  limit packed, its line and the text offset.
//
////////////////////////////////////////////////////////////////////////////////

void BusinessBasicProgram::GetFrames (std::vector<BasicFrame> & frames) const
{
    Word                        at        = GetStatementStack();
    std::vector<VariableEntry>  variables = ReadVariables();
    Linear                      varTab    = PeekPointer (kVarTab);



    frames.clear();

    while (at < kStackTop)
    {
        Byte        token = m_view (at);
        BasicFrame  frame;
        auto        peek  = [this, at] (int offset) { return m_view ((Word) (at + offset)); };



        frame.address = at;

        if (token == kGosubToken && at + kGosubBytes <= kStackTop)
        {
            frame.kind = BasicFrameKind::Gosub;
            frame.line = (Word) (peek (1) | (peek (2) << 8));
            at         = (Word) (at + kGosubBytes);
        }
        else if (token == kForToken && at + kForBytes <= kStackTop)
        {
            Linear    value = varTab - (Linear) (int16_t) (peek (2) | (peek (3) << 8));
            uint32_t  step  = (uint32_t) ((peek (5) << 24) | (peek (6) << 16) | (peek (7) << 8) | peek (8));
            uint32_t  limit = (uint32_t) (((peek (11) | kSignBit) << 24) | (peek (12) << 16) | (peek (13) << 8) | peek (14));
            auto      found = std::ranges::find_if (variables, [value] (const VariableEntry & entry) { return entry.value == value; });



            frame.kind     = BasicFrameKind::For;
            frame.variable = (found != variables.end()) ? found->name + GetSuffix (found->type) : std::string();
            frame.step     = FormatNumber (ToDouble (peek (4), step, 32, peek (9) == 0xFF));
            frame.limit    = FormatNumber (ToDouble (peek (10), limit, 32, (peek (11) & kSignBit) != 0));
            frame.line     = (Word) (peek (15) | (peek (16) << 8));
            at             = (Word) (at + kForBytes);
        }
        else
        {
            break;
        }

        frames.push_back (frame);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::FindValue
//
//  An element's place counts the first subscript fastest. A subscript past
//  its size returns std::nullopt.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<BusinessBasicProgram::Linear> BusinessBasicProgram::FindValue (const BasicReference & reference) const
{
    if (reference.subscripts.empty())
    {
        for (const VariableEntry & entry : ReadVariables())
        {
            if (entry.type == reference.type && entry.name == reference.name)
            {
                return entry.value;
            }
        }

        return std::nullopt;
    }

    for (const ArrayEntry & entry : ReadArrays())
    {
        size_t  index = 0;
        size_t  scale = 1;



        if (entry.type != reference.type || entry.name != reference.name || entry.sizes.size() != reference.subscripts.size())
        {
            continue;
        }

        for (size_t dim = 0; dim < entry.sizes.size(); dim++)
        {
            if (reference.subscripts[dim] >= entry.sizes[dim])
            {
                return std::nullopt;
            }

            index += reference.subscripts[dim] * scale;
            scale *= entry.sizes[dim];
        }

        return entry.values + (Linear) (index * GetWidth (entry.type));
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::GetTextPointer
//
//  At the statement dispatch TXTPTR is on the statement's first token, and
//  elsewhere it is on the byte before it.
//
////////////////////////////////////////////////////////////////////////////////

Word BusinessBasicProgram::GetTextPointer (bool isAtStatement) const
{
    return (Word) (PeekPointer (kTxtPtr) - PeekPointer (kTxtTab) + (isAtStatement ? 0 : 1));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::GetValueBytes
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> BusinessBasicProgram::GetValueBytes (const BasicReference & reference) const
{
    std::optional<Linear>  at = FindValue (reference);
    std::vector<Byte>      bytes;



    if (!at.has_value())
    {
        return bytes;
    }

    if (reference.type == BasicType::String)
    {
        Byte    length = PeekFar (*at);
        Linear  text   = PeekPointer (kMemSiz) - (Linear) (PeekFar (*at + 1) | (PeekFar (*at + 2) << 8));



        for (Byte i = 0; i < length; i++)
        {
            bytes.push_back (PeekFar (text + i));
        }

        return bytes;
    }

    for (int i = 0; i < GetWidth (reference.type); i++)
    {
        bytes.push_back (PeekFar (*at + i));
    }

    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::GetValueText
//
////////////////////////////////////////////////////////////////////////////////

std::string BusinessBasicProgram::GetValueText (const BasicReference & reference) const
{
    return FormatValueBytes (reference.type, GetValueBytes (reference));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::FormatValueBytes
//
////////////////////////////////////////////////////////////////////////////////

std::string BusinessBasicProgram::FormatValueBytes (BasicType type, const std::vector<Byte> & bytes) const
{
    std::string          text;
    std::array<Byte, 4>  real  = {};
    uint64_t             value = 0;



    if (type == BasicType::String)
    {
        std::ranges::transform (bytes, std::back_inserter (text), [] (Byte ch) { return (char) (ch & ~kSignBit); });
        return text;
    }

    if (bytes.size() < (size_t) GetWidth (type))
    {
        return "0";
    }

    switch (type)
    {
    case BasicType::Integer:
        return std::to_string ((int16_t) ((bytes[0] << 8) | bytes[1]));

    case BasicType::LongInteger:
        for (Byte b : bytes)
        {
            value = (value << 8) | b;
        }

        return std::to_string ((int64_t) value);

    default:
        std::copy_n (bytes.begin(), real.size(), real.begin());
        return FormatReal (real);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::IsAtLineStart
//
//  At a line's first statement the text pointer is on the token after the
//  number's high byte, with the low byte and the length before that, and
//  before those the zero that ends the line before, or for the first line,
//  a byte before the program. After a colon the byte before is the colon.
//
////////////////////////////////////////////////////////////////////////////////

bool BusinessBasicProgram::IsAtLineStart (Word line) const
{
    Linear  text  = PeekPointer (kTxtPtr);
    Linear  start = PeekPointer (kTxtTab);



    if (text == start + 3)
    {
        return PeekFar (text - 1) == (Byte) (line >> 8) && PeekFar (text - 2) == (Byte) line;
    }

    return text > start + 3 &&
           PeekFar (text - 1) == (Byte) (line >> 8) && PeekFar (text - 2) == (Byte) line && PeekFar (text - 4) == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::GetStatementStack
//
//  NEWSTT stores the stack pointer each statement begins with in REMSTK;
//  the newest frame starts just above it.
//
////////////////////////////////////////////////////////////////////////////////

Word BusinessBasicProgram::GetStatementStack() const
{
    return (Word) (kStack + PeekZero (kRemStk) + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::IsErrorHandled
//
////////////////////////////////////////////////////////////////////////////////

bool BusinessBasicProgram::IsErrorHandled() const
{
    return (PeekZero (kErrFlg) & kSignBit) != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::GetErrorMessage
//
////////////////////////////////////////////////////////////////////////////////

std::string BusinessBasicProgram::GetErrorMessage (Byte code) const
{
    auto  found = s_kErrors.find (code);



    return (found != s_kErrors.end()) ? std::string (found->second) : std::format ("ERROR {}", code);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::PeekZeroWord
//
////////////////////////////////////////////////////////////////////////////////

Word BusinessBasicProgram::PeekZeroWord (Byte offset) const
{
    return (Word) (PeekZero (offset) | (PeekZero ((Byte) (offset + 1)) << 8));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::TryMakeLoadWrites
//
//  The arrays are after the program and the variables after the arrays, so
//  ARYTAB, VARTAB and STREND are all the program's end.
//
////////////////////////////////////////////////////////////////////////////////

bool BusinessBasicProgram::TryMakeLoadWrites (std::span<const Byte> tokenized, std::vector<Write> & writes) const
{
    static constexpr Byte  kEndPointers[] = { kAryTab, kVarTab, kStrEnd };
    Linear                 start          = PeekPointer (kTxtTab);
    Linear                 end            = start + (Linear) tokenized.size();



    writes.clear();

    if (end >= PeekPointer (kMemSiz))
    {
        return false;
    }

    for (size_t i = 0; i < tokenized.size(); i++)
    {
        writes.push_back ({ GetFarAddress (start + (Linear) i), tokenized[i] });
    }

    for (Byte pointer : kEndPointers)
    {
        AddPointerWrites (pointer, end, writes);
    }

    AddPointerWrites (kFreTop, PeekPointer (kMemSiz), writes);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::GetProgramBytes
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> BusinessBasicProgram::GetProgramBytes() const
{
    std::vector<Byte>  bytes;
    Linear             at     = PeekPointer (kTxtTab);
    Byte               length = PeekFar (at);
    size_t             lines  = 0;



    while (length != 0 && lines < kMaxLines)
    {
        for (Byte i = 0; i < length; i++)
        {
            bytes.push_back (PeekFar (at + i));
        }

        at     += length;
        length  = PeekFar (at);
        lines++;
    }

    bytes.insert (bytes.end(), kEndBytes, 0);

    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::GetFarAddress
//
//  PeekFar's byte as an address to write.
//
////////////////////////////////////////////////////////////////////////////////

DebugAddress BusinessBasicProgram::GetFarAddress (Linear at) const
{
    Byte  bank   = (Byte) (at / kBankBytes);
    Word  offset = (Word) (at % kBankBytes);
    Byte  value  = 0;



    if (m_bank (bank, offset, value))
    {
        return DebugAddress::MakeBank (bank, (Word) (DebugAddress::kFirstBanked + offset));
    }

    return DebugAddress::MakeSystem ((offset < DebugAddress::kFirstBanked) ? offset : (Word) (offset + kBankBytes));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::AddPointerWrites
//
//  An extended pointer's page is from kFirstPage up, as the interpreter has
//  it: an address in a bank's first pages is written from the bank below.
//
////////////////////////////////////////////////////////////////////////////////

void BusinessBasicProgram::AddPointerWrites (Byte offset, Linear value, std::vector<Write> & writes) const
{
    static constexpr Word  kFirstPage = 0x0200;
    static constexpr Byte  kBankBits  = 0x0F;
    Byte                   bank       = (Byte) (value / kBankBytes);
    Linear                 address    = value % kBankBytes;
    Byte                   extension  = m_view ((Word) (kExtension + offset + 1));



    if (address < kFirstPage && bank > 0)
    {
        bank--;
        address += kBankBytes;
    }

    writes.push_back ({ DebugAddress::MakeSystem ((Word) (kZeroPage + offset)),      (Byte) (address & 0xFF) });
    writes.push_back ({ DebugAddress::MakeSystem ((Word) (kZeroPage + offset + 1)),  (Byte) (address >> 8) });
    writes.push_back ({ DebugAddress::MakeSystem ((Word) (kExtension + offset + 1)), (Byte) ((extension & ~kBankBits) | bank) });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::PeekPointer
//
//  The pointer's extension byte is at $1600 plus the offset of its high
//  byte. Its bank bits select the bank its first $8000 bytes are in.
//
////////////////////////////////////////////////////////////////////////////////

BusinessBasicProgram::Linear BusinessBasicProgram::PeekPointer (Byte offset) const
{
    Byte  extension = m_view ((Word) (kExtension + offset + 1));



    return (Linear) (extension & 0x0F) * kBankBytes + PeekZeroWord (offset);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::PeekFar
//
//  The bank past the last switched bank is the system bank, whose first 8K
//  is at $0000 and the rest from $A000.
//
////////////////////////////////////////////////////////////////////////////////

Byte BusinessBasicProgram::PeekFar (Linear at) const
{
    Byte  bank   = (Byte) (at / kBankBytes);
    Word  offset = (Word) (at % kBankBytes);
    Byte  value  = 0;



    if (!m_bank (bank, offset, value))
    {
        m_bank (kSystemBank, (offset < 0x2000) ? offset : (Word) (offset + 0x8000), value);
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::PeekFarWord
//
////////////////////////////////////////////////////////////////////////////////

Word BusinessBasicProgram::PeekFarWord (Linear at) const
{
    return (Word) ((PeekFar (at) << 8) | PeekFar (at + 1));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::FormatValue
//
////////////////////////////////////////////////////////////////////////////////

std::string BusinessBasicProgram::FormatValue (Linear at, BasicType type) const
{
    std::vector<Byte>  bytes;



    if (type == BasicType::String)
    {
        Byte    length = PeekFar (at);
        Linear  text   = PeekPointer (kMemSiz) - (Linear) (PeekFar (at + 1) | (PeekFar (at + 2) << 8));



        for (Byte i = 0; i < length; i++)
        {
            bytes.push_back (PeekFar (text + i));
        }
    }
    else
    {
        for (int i = 0; i < GetWidth (type); i++)
        {
            bytes.push_back (PeekFar (at + i));
        }
    }

    return FormatValueBytes (type, bytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::IsName
//
////////////////////////////////////////////////////////////////////////////////

bool BusinessBasicProgram::IsName (Linear at, int length) const
{
    bool  isName = std::isalpha (PeekFar (at) & ~kSignBit) != 0;



    for (int i = 0; i < length && isName; i++)
    {
        isName = IsNameCharacter (PeekFar (at + (Linear) i));
    }

    return isName;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::ReadName
//
////////////////////////////////////////////////////////////////////////////////

std::string BusinessBasicProgram::ReadName (Linear at, int length) const
{
    std::string  name;



    for (int i = 0; i < length; i++)
    {
        name += (char) (PeekFar (at + i) & ~kSignBit);
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::GetWidth
//
////////////////////////////////////////////////////////////////////////////////

int BusinessBasicProgram::GetWidth (BasicType type)
{
    switch (type)
    {
    case BasicType::Integer:     return 2;
    case BasicType::String:      return 3;
    case BasicType::LongInteger: return 8;
    default:                     return 4;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::GetType
//
////////////////////////////////////////////////////////////////////////////////

BasicType BusinessBasicProgram::GetType (Byte code)
{
    switch (code)
    {
    case kTypeInteger: return BasicType::Integer;
    case kTypeString:  return BasicType::String;
    case kTypeLong:    return BasicType::LongInteger;
    default:           return BasicType::Real;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::GetCode
//
////////////////////////////////////////////////////////////////////////////////

Byte BusinessBasicProgram::GetCode (BasicType type)
{
    switch (type)
    {
    case BasicType::Integer:     return kTypeInteger;
    case BasicType::String:      return kTypeString;
    case BasicType::LongInteger: return kTypeLong;
    default:                     return kTypeReal;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::IsNameCharacter
//
////////////////////////////////////////////////////////////////////////////////

bool BusinessBasicProgram::IsNameCharacter (Byte ch)
{
    return ch < kSignBit && (std::isalnum (ch) || ch == '.');
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram::GetSuffix
//
////////////////////////////////////////////////////////////////////////////////

const char * BusinessBasicProgram::GetSuffix (BasicType type)
{
    switch (type)
    {
    case BasicType::Integer:     return "%";
    case BasicType::String:      return "$";
    case BasicType::LongInteger: return "&";
    default:                     return "";
    }
}
