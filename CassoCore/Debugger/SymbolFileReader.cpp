#include "Pch.h"

#include "Debugger/SymbolFileReader.h"
#include "Debugger/DebugFileReader.h"
#include "Debugger/DebugFile.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::Detect
//
//  A cc65 debug file is known by its version record, and a Merlin listing by
//  its symbol table heading on a line that is not a comment. Otherwise one of
//  the line forms must fit nearly every line that isn't blank or a comment:
//  NAME=$ADDR is a Casso debug file, `al` leads a VICE label, an address
//  then a name is AppleWin's, and pairs of them are CP/M's. A file of anything else, such as a BASIC
//  listing or prose, doesn't fit any of them closely enough and is no symbol file.
//
////////////////////////////////////////////////////////////////////////////////

SymbolFileFormat SymbolFileReader::Detect (const std::string & content)
{
    std::vector<std::string>      lines;
    size_t                        counted  = 0;
    size_t                        casso    = 0;
    size_t                        vice     = 0;
    size_t                        appleWin = 0;
    size_t                        cpm      = 0;
    std::vector<SymbolFileEntry>  pairs;



    if (DebugFileReader::IsDebugFile (content))
    {
        return SymbolFileFormat::Cc65Debug;
    }

    SplitLines (content, lines);

    for (const std::string & line : lines)
    {
        if (HasMerlinHeading (line))
        {
            return SymbolFileFormat::MerlinListing;
        }
    }

    for (const std::string & line : lines)
    {
        if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '*')
        {
            continue;
        }

        counted++;
        casso    += IsCassoLine    (line) ? 1 : 0;
        vice     += IsViceLine     (line) ? 1 : 0;
        appleWin += IsAppleWinLine (line) ? 1 : 0;
        cpm      += TryReadCpmLine (line, pairs) ? 1 : 0;
    }

    if (IsMostOf (casso, counted))    { return SymbolFileFormat::CassoDebug; }
    if (IsMostOf (vice, counted))     { return SymbolFileFormat::ViceLabels; }
    if (IsMostOf (appleWin, counted)) { return SymbolFileFormat::AppleWinSym; }
    if (IsMostOf (cpm, counted))      { return SymbolFileFormat::CpmSym; }

    return SymbolFileFormat::Unknown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::IsMostOf
//
//  At least kFitPercent of the lines counted, and at least one.
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolFileReader::IsMostOf (size_t fitting, size_t counted)
{
    return fitting > 0 && fitting * 100 >= counted * kFitPercent;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::Read
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SymbolFileReader::Read (const std::string & content, std::vector<SymbolFileEntry> & symbols, SymbolFileFormat & format, std::string & error)
{
    HRESULT                   hr         = S_OK;
    std::vector<std::string>  lines;
    DebugFile                 debugFile;
    bool                      hasSymbols = false;



    symbols.clear();
    format = Detect (content);
    SplitLines (content, lines);

    switch (format)
    {
    case SymbolFileFormat::CassoDebug:    ReadCasso         (lines, symbols); break;

    case SymbolFileFormat::Cc65Debug:
        hr = DebugFileReader::Read (content, debugFile, error);
        CHR (hr);
        ReadCc65 (debugFile, symbols);
        break;

    case SymbolFileFormat::MerlinListing: ReadMerlinListing (lines, symbols); break;
    case SymbolFileFormat::AppleWinSym:   ReadAppleWin      (lines, symbols); break;
    case SymbolFileFormat::ViceLabels:    ReadVice          (lines, symbols); break;
    case SymbolFileFormat::CpmSym:        ReadCpm           (lines, symbols); break;
    default:
        error = "The file is not a symbol file: it is not a Casso or cc65 debug file, a Merlin listing, an AppleWin or CP/M .SYM file, or a VICE label file.";
        break;
    }

    DropDuplicates (symbols);

    hasSymbols = !symbols.empty();

    if (!hasSymbols && error.empty())
    {
        error = "The file holds no symbols.";
    }

    CBREx (hasSymbols, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::SplitLines
//
//  A CP/M text file ends at its first Ctrl+Z.
//
////////////////////////////////////////////////////////////////////////////////

void SymbolFileReader::SplitLines (const std::string & content, std::vector<std::string> & lines)
{
    size_t  start = 0;
    size_t  size  = std::min (content.size(), content.find (kCpmEndOfFile));



    while (start < size)
    {
        size_t  end = std::min (size, content.find ('\n', start));



        lines.push_back (Trim (content.substr (start, end - start)));

        if (end == size)
        {
            break;
        }

        start = end + 1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::IsCassoLine
//
//  NAME=$ADDR, or NAME =$ADDR as a Merlin listing writes it, NAME a symbol's
//  name.
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolFileReader::IsCassoLine (const std::string & line)
{
    size_t  equals = line.find ('=');
    Word    value  = 0;



    if (equals == std::string::npos || equals == 0 || line[0] == ';')
    {
        return false;
    }

    return IsSymbolName (Trim (line.substr (0, equals))) && TryParseHex (Trim (line.substr (equals + 1)), value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::IsAppleWinLine
//
//  ADDR NAME, up to four hex digits then a symbol's name and nothing more but
//  a comment.
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolFileReader::IsAppleWinLine (const std::string & line)
{
    std::istringstream  stream (line.substr (0, line.find (';')));
    std::string         address;
    std::string         name;
    std::string         rest;
    Word                value = 0;



    if (line.empty() || line[0] == ';')
    {
        return false;
    }

    stream >> address >> name >> rest;
    return rest.empty() && TryParseHex (address, value) && IsSymbolName (name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::IsSymbolName
//
//  What assemblers write as a symbol: a letter, digit, `_`, `.`, `@`, `?`, or
//  a Merlin local's `:` or variable's `]` first, then letters, digits and
//  those marks, up to kMaxNameChars, with a letter among them, as Apple's
//  80STOREOFF has.
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolFileReader::IsSymbolName (const std::string & name)
{
    auto  isMark = [] (char c) { return c == '_' || c == '.' || c == '@' || c == '?'; };



    if (name.empty() || name.size() > kMaxNameChars)
    {
        return false;
    }

    if (!isalnum ((unsigned char) name[0]) && !isMark (name[0]) && name[0] != ':' && name[0] != ']')
    {
        return false;
    }

    return std::ranges::all_of (name.substr (1), [&isMark] (char c) { return isalnum ((unsigned char) c) || isMark (c); }) &&
           std::ranges::any_of (name, [] (char c) { return isalpha ((unsigned char) c) != 0; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::IsViceLine
//
//  al ADDR .NAME, where VICE writes ADDR with a memory space (`C:0300`) and
//  ld65 -Ln writes six digits (`000300`).
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolFileReader::IsViceLine (const std::string & line)
{
    std::istringstream  stream (line);
    std::string         al;
    std::string         address;
    std::string         name;
    uint32_t            value      = 0;
    bool                isComputer = false;



    stream >> al >> address >> name;
    return al == "al" && TryParseViceAddress (address, value, isComputer) && name.size() > 1 && name[0] == '.';
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::TryReadCpmLine
//
//  ADDR NAME, one or more to a line, with tabs or spaces between them and each
//  address in four hex digits. MAC and L80 write it this way for SID and ZSID.
//  Adds the symbols of a line that is all pairs, and returns false for any other.
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolFileReader::TryReadCpmLine (const std::string & line, std::vector<SymbolFileEntry> & symbols)
{
    std::istringstream  stream (line);
    std::string         address;
    std::string         name;
    size_t              before = symbols.size();
    Word                value  = 0;



    while (stream >> address)
    {
        if (!(stream >> name) || address.size() != kAddressDigits || address[0] == '$' || !TryParseHex (address, value) || !IsCpmName (name))
        {
            symbols.resize (before);
            return false;
        }

        Add (symbols, name, value);
    }

    return symbols.size() > before;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::IsCpmName
//
//  What a CP/M assembler or linker takes as a symbol: a letter, `$`, `.`, `?`, or
//  `@` first, then letters, digits, and those marks.
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolFileReader::IsCpmName (const std::string & name)
{
    auto  isMark = [] (char c) { return c == '$' || c == '.' || c == '?' || c == '@' || c == '_'; };



    return !name.empty() && name.size() <= kMaxNameChars && !isdigit ((unsigned char) name[0]) &&
           std::ranges::all_of (name, [&isMark] (char c) { return isalnum ((unsigned char) c) || isMark (c); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::HasMerlinHeading
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolFileReader::HasMerlinHeading (const std::string & line)
{
    std::string  upper (line);



    for (char & ch : upper)
    {
        ch = (char) toupper ((unsigned char) ch);
    }

    //  A comment in another format may mention a symbol table.
    if (upper.empty() || upper[0] == ';' || upper[0] == '#')
    {
        return false;
    }

    return upper.find ("SYMBOL TABLE") != std::string::npos;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::TryParseHex
//
//  Up to four hex digits, with or without a leading $.
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolFileReader::TryParseHex (const std::string & text, Word & value)
{
    std::string  digits = text.starts_with ('$') ? text.substr (1) : text;



    if (digits.empty() || digits.size() > kAddressDigits || digits.find_first_not_of ("0123456789ABCDEFabcdef") != std::string::npos)
    {
        return false;
    }

    value = (Word) std::stoul (digits, nullptr, 16);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::TryParseViceAddress
//
//  Up to six hex digits, after an optional memory space and colon. The
//  computer's space is C; the others are disk drives.
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolFileReader::TryParseViceAddress (const std::string & text, uint32_t & value, bool & isComputer)
{
    size_t       colon  = text.find (':');
    std::string  digits = (colon == std::string::npos) ? text : text.substr (colon + 1);



    isComputer = colon == std::string::npos || _stricmp (text.substr (0, colon).c_str(), "C") == 0;

    if (digits.empty() || digits.size() > kViceAddressDigits || digits.find_first_not_of ("0123456789ABCDEFabcdef") != std::string::npos)
    {
        return false;
    }

    value = (uint32_t) std::stoul (digits, nullptr, 16);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::Add
//
////////////////////////////////////////////////////////////////////////////////

void SymbolFileReader::Add (std::vector<SymbolFileEntry> & symbols, const std::string & name, Word address, bool isConstant, Word size)
{
    symbols.push_back ({ name, address, isConstant, size });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::DropDuplicates
//
//  Removes every symbol whose name, in any case, matches an earlier one's;
//  the rest stay in order. The upper-cased keys are sorted once, so a
//  file of many symbols is not compared symbol by symbol against every other.
//
////////////////////////////////////////////////////////////////////////////////

void SymbolFileReader::DropDuplicates (std::vector<SymbolFileEntry> & symbols)
{
    std::vector<std::string>  keys        (symbols.size());
    std::vector<size_t>       order       (symbols.size());
    std::vector<bool>         isDuplicate (symbols.size(), false);
    size_t                    kept        = 0;



    for (size_t i = 0; i < symbols.size(); i++)
    {
        keys[i]  = symbols[i].name;
        order[i] = i;

        std::transform (keys[i].begin(), keys[i].end(), keys[i].begin(), [] (char c) { return (char) toupper ((unsigned char) c); });
    }

    //  Stable, so of the symbols with one name the earliest sorts first.
    std::stable_sort (order.begin(), order.end(), [&keys] (size_t a, size_t b) { return keys[a] < keys[b]; });

    for (size_t i = 1; i < order.size(); i++)
    {
        isDuplicate[order[i]] = keys[order[i]] == keys[order[i - 1]];
    }

    for (size_t i = 0; i < symbols.size(); i++)
    {
        if (!isDuplicate[i])
        {
            symbols[kept++] = std::move (symbols[i]);
        }
    }

    symbols.resize (kept);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::ReadCasso
//
//  The lines after a `; constants` heading are constants, up to the next
//  comment line; every other entry is a label.
//
////////////////////////////////////////////////////////////////////////////////

void SymbolFileReader::ReadCasso (const std::vector<std::string> & lines, std::vector<SymbolFileEntry> & symbols)
{
    bool  isInConstants = false;



    for (const std::string & line : lines)
    {
        size_t  equals = line.find ('=');
        Word    value  = 0;



        if (line.starts_with (';'))
        {
            isInConstants = _stricmp (Trim (line.substr (1)).c_str(), kConstantsHeading) == 0;
            continue;
        }

        if (IsCassoLine (line) && TryParseHex (Trim (line.substr (equals + 1)), value))
        {
            Add (symbols, Trim (line.substr (0, equals)), value, isInConstants);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::ReadCc65
//
//  The symbols in a scope with no parent, which is the module's own; a
//  symbol with no scope at all is taken too. Local labels and the labels
//  macro expansions made sit in scopes below it. An import carries no
//  value; its export elsewhere supplies the address. An equate is a
//  constant. A label with no segment, as `COUT := $FDED` makes, is an
//  address, and the disassembly uses it.
//
////////////////////////////////////////////////////////////////////////////////

void SymbolFileReader::ReadCc65 (const DebugFile & file, std::vector<SymbolFileEntry> & symbols)
{
    static constexpr const char  * kEquate = "equ";
    std::set<int>                  topLevel;



    for (const DebugScope & scope : file.scopes)
    {
        if (scope.parent < 0)
        {
            topLevel.insert (scope.id);
        }
    }

    for (const DebugSymbol & symbol : file.symbols)
    {
        if (symbol.type != "imp" && (symbol.scope < 0 || topLevel.contains (symbol.scope)))
        {
            Add (symbols, symbol.name, (Word) symbol.value, symbol.type == kEquate, (Word) symbol.size);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::ReadMerlinListing
//
//  Only the lines after the symbol table heading count, and each may hold
//  several NAME=$ADDR entries.
//
////////////////////////////////////////////////////////////////////////////////

void SymbolFileReader::ReadMerlinListing (const std::vector<std::string> & lines, std::vector<SymbolFileEntry> & symbols)
{
    bool  isInTable = false;



    for (const std::string & line : lines)
    {
        std::istringstream  stream (line);
        std::string         token;
        std::string         pending;



        if (HasMerlinHeading (line))
        {
            isInTable = true;
            continue;
        }

        if (!isInTable)
        {
            continue;
        }

        // Tokens pair up as NAME =$ADDR, NAME= $ADDR or NAME=$ADDR.
        while (stream >> token)
        {
            size_t  equals = token.find ('=');
            Word    value  = 0;



            if (equals == std::string::npos)
            {
                pending = token;
            }
            else if (equals == 0 && !pending.empty() && TryParseHex (token.substr (1), value))
            {
                Add (symbols, pending, value);
                pending.clear();
            }
            else if (equals == token.size() - 1)
            {
                pending = token.substr (0, equals);
            }
            else if (equals > 0 && TryParseHex (token.substr (equals + 1), value))
            {
                Add (symbols, token.substr (0, equals), value);
                pending.clear();
            }
            else if (!pending.empty() && equals == 0 && token.size() == 1)
            {
                continue;
            }
            else if (!pending.empty() && TryParseHex (token, value))
            {
                Add (symbols, pending, value);
                pending.clear();
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::ReadAppleWin
//
////////////////////////////////////////////////////////////////////////////////

void SymbolFileReader::ReadAppleWin (const std::vector<std::string> & lines, std::vector<SymbolFileEntry> & symbols)
{
    for (const std::string & line : lines)
    {
        std::istringstream  stream (line);
        std::string         address;
        std::string         name;
        Word                value = 0;



        stream >> address >> name;

        if (IsAppleWinLine (line) && TryParseHex (address, value))
        {
            Add (symbols, name, value);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::ReadVice
//
//  Only the computer's memory space, and only addresses the CPU reaches.
//
////////////////////////////////////////////////////////////////////////////////

void SymbolFileReader::ReadVice (const std::vector<std::string> & lines, std::vector<SymbolFileEntry> & symbols)
{
    for (const std::string & line : lines)
    {
        std::istringstream  stream (line);
        std::string         al;
        std::string         address;
        std::string         name;
        uint32_t            value      = 0;
        bool                isComputer = false;



        stream >> al >> address >> name;

        if (IsViceLine (line) && TryParseViceAddress (address, value, isComputer) && isComputer && value <= 0xFFFF)
        {
            Add (symbols, name.substr (1), (Word) value);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::Trim
//
////////////////////////////////////////////////////////////////////////////////

std::string SymbolFileReader::Trim (const std::string & text)
{
    size_t  first = text.find_first_not_of (" \t\r");
    size_t  last  = text.find_last_not_of  (" \t\r");



    return (first == std::string::npos) ? std::string() : text.substr (first, last - first + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReader::ReadCpm
//
////////////////////////////////////////////////////////////////////////////////

void SymbolFileReader::ReadCpm (const std::vector<std::string> & lines, std::vector<SymbolFileEntry> & symbols)
{
    for (const std::string & line : lines)
    {
        (void) TryReadCpmLine (line, symbols);
    }
}
