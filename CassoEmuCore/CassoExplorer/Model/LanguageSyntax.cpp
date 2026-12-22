#include "Pch.h"

#include "CassoExplorer/Model/LanguageSyntax.h"
#include "Core/TextEncoding.h"





//  Apple Pascal's reserved words and Turbo Pascal's additions.
static constexpr const wchar_t * s_kpszPascalKeywords[] =
{
    L"ABSOLUTE", L"AND", L"ARRAY", L"BEGIN", L"CASE", L"CONST", L"DIV", L"DO",
    L"DOWNTO", L"ELSE", L"END", L"EXTERNAL", L"FILE", L"FOR", L"FORWARD",
    L"FUNCTION", L"GOTO", L"IF", L"IMPLEMENTATION", L"IN", L"INLINE",
    L"INTERFACE", L"LABEL", L"MOD", L"NIL", L"NOT", L"OF", L"OR", L"OVERLAY",
    L"PACKED", L"PROCEDURE", L"PROGRAM", L"RECORD", L"REPEAT", L"SEGMENT",
    L"SET", L"SHL", L"SHR", L"STRING", L"THEN", L"TO", L"TYPE", L"UNIT",
    L"UNTIL", L"USES", L"VAR", L"WHILE", L"WITH", L"XOR",
};



//  The statement keywords and types of FORTRAN-80, which is FORTRAN 66 with
//  some of FORTRAN 77.
static constexpr const wchar_t * s_kpszFortranKeywords[] =
{
    L"ASSIGN", L"BACKSPACE", L"BLOCK", L"BYTE", L"CALL", L"CHARACTER",
    L"CLOSE", L"COMMON", L"COMPLEX", L"CONTINUE", L"DATA", L"DIMENSION", L"DO",
    L"DOUBLE", L"ELSE", L"END", L"ENDFILE", L"ENDIF", L"ENTRY", L"EQUIVALENCE",
    L"EXTERNAL", L"FORMAT", L"FUNCTION", L"GO", L"GOTO", L"IF", L"IMPLICIT",
    L"INTEGER", L"INTRINSIC", L"LOGICAL", L"OPEN", L"PARAMETER", L"PAUSE",
    L"PRECISION", L"PRINT", L"PROGRAM", L"READ", L"REAL", L"RETURN", L"REWIND",
    L"SAVE", L"STOP", L"SUBROUTINE", L"THEN", L"TO", L"WRITE",
};



//  The words a line of a Pascal program or unit can start with that a line
//  of prose is unlikely to.
static constexpr const wchar_t * s_kpszPascalOpeners[] =
{
    L"PROGRAM", L"UNIT", L"PROCEDURE", L"FUNCTION", L"SEGMENT",
};


//  The 8080's mnemonics, then the Z80's that the 8080 doesn't have.
static constexpr const wchar_t * s_kpszZ80Mnemonics[] =
{
    L"ACI", L"ADC", L"ADD", L"ADI", L"ANA", L"ANI", L"CALL", L"CC", L"CM",
    L"CMA", L"CMC", L"CMP", L"CNC", L"CNZ", L"CP", L"CPE", L"CPI", L"CPO",
    L"CZ", L"DAA", L"DAD", L"DCR", L"DCX", L"DI", L"EI", L"HLT", L"IN", L"INR",
    L"INX", L"JC", L"JM", L"JMP", L"JNC", L"JNZ", L"JP", L"JPE", L"JPO", L"JZ",
    L"LDA", L"LDAX", L"LHLD", L"LXI", L"MOV", L"MVI", L"NOP", L"ORA", L"ORI",
    L"OUT", L"PCHL", L"POP", L"PUSH", L"RAL", L"RAR", L"RC", L"RET", L"RLC",
    L"RM", L"RNC", L"RNZ", L"RP", L"RPE", L"RPO", L"RRC", L"RST", L"RZ", L"SBB",
    L"SBI", L"SHLD", L"SPHL", L"STA", L"STAX", L"STC", L"SUB", L"SUI", L"XCHG",
    L"XRA", L"XRI", L"XTHL",

    L"AND", L"BIT", L"CCF", L"CPD", L"CPDR", L"CPIR", L"CPL", L"DEC", L"DJNZ",
    L"EX", L"EXX", L"HALT", L"IM", L"INC", L"IND", L"INDR", L"INI", L"INIR",
    L"JR", L"LD", L"LDD", L"LDDR", L"LDI", L"LDIR", L"NEG", L"OR", L"OTDR",
    L"OTIR", L"OUTD", L"OUTI", L"RES", L"RETI", L"RETN", L"RL", L"RLA", L"RLCA",
    L"RLD", L"RR", L"RRA", L"RRCA", L"RRD", L"SBC", L"SCF", L"SET", L"SLA",
    L"SRA", L"SRL", L"XOR",
};



//  The directives of Digital Research's ASM and MAC and Microsoft's M80.
static constexpr const wchar_t * s_kpszZ80Directives[] =
{
    L"ASEG", L"ASET", L"BYTE", L"COMMON", L"COND", L"CSEG", L"DB", L"DC",
    L"DEFB", L"DEFL", L"DEFM", L"DEFS", L"DEFW", L"DS", L"DSEG", L"DW", L"ELSE",
    L"END", L"ENDC", L"ENDIF", L"ENDM", L"ENTRY", L"EQU", L"EXITM", L"EXT",
    L"EXTERNAL", L"EXTRN", L"GLOBAL", L"IF", L"IF1", L"IF2", L"IFB", L"IFDEF",
    L"IFDIF", L"IFE", L"IFF", L"IFIDN", L"IFNB", L"IFNDEF", L"IFT", L"INCLUDE",
    L"INPAGE", L"IRP", L"IRPC", L"LOCAL", L"MACLIB", L"MACRO", L"NAME", L"ORG",
    L"PAGE", L"PUBLIC", L"REPT", L"SET", L"STKLN", L"SUBTTL", L"TITLE",
    L".8080", L".COMMENT", L".CREF", L".DEPHASE", L".LALL", L".LFCOND",
    L".LIST", L".PHASE", L".PRINTX", L".RADIX", L".REQUEST", L".SALL",
    L".SFCOND", L".TFCOND", L".XALL", L".XCREF", L".XLIST", L".Z80",
};



//  The words of an operand that are not symbols: registers, conditions and
//  operators.
static constexpr const wchar_t * s_kpszZ80OperandWords[] =
{
    L"A", L"AF", L"B", L"BC", L"C", L"D", L"DE", L"E", L"H", L"HL", L"I", L"IX",
    L"IXH", L"IXL", L"IY", L"IYH", L"IYL", L"L", L"M", L"NC", L"NZ", L"P",
    L"PE", L"PO", L"PSW", L"R", L"SP", L"Z", L"AND", L"EQ", L"GE", L"GT",
    L"HIGH", L"LE", L"LOW", L"LT", L"MOD", L"NE", L"NOT", L"NUL", L"OR", L"SHL",
    L"SHR", L"TYPE", L"XOR",
};



//  The keywords of C as BDS C and Aztec C have them, and the later ones a
//  file on the PC can have.
static constexpr const wchar_t * s_kpszCKeywords[] =
{
    L"auto", L"break", L"case", L"char", L"const", L"continue", L"default",
    L"do", L"double", L"else", L"enum", L"extern", L"float", L"for", L"goto",
    L"if", L"inline", L"int", L"long", L"register", L"restrict", L"return",
    L"short", L"signed", L"sizeof", L"static", L"struct", L"switch", L"typedef",
    L"union", L"unsigned", L"void", L"volatile", L"while",
};



//  MBASIC's statements, functions and operators, and the SoftCard's
//  additions for the Apple II.
static constexpr const wchar_t * s_kpszBasicKeywords[] =
{
    L"ABS", L"AND", L"AS", L"ASC", L"ATN", L"AUTO", L"BEEP", L"BUTTON", L"CALL",
    L"CDBL", L"CHAIN", L"CHR$", L"CINT", L"CLEAR", L"CLOSE", L"COLOR",
    L"COMMON", L"CONT", L"COS", L"CSNG", L"CVD", L"CVI", L"CVS", L"DATA",
    L"DEF", L"DEFDBL", L"DEFINT", L"DEFSNG", L"DEFSTR", L"DELETE", L"DIM",
    L"EDIT", L"ELSE", L"END", L"EOF", L"EQV", L"ERASE", L"ERL", L"ERR",
    L"ERROR", L"EXP", L"FIELD", L"FILES", L"FIX", L"FN", L"FOR", L"FRE", L"GET",
    L"GOSUB", L"GOTO", L"GR", L"HCOLOR", L"HEX$", L"HGR", L"HLIN", L"HOME",
    L"HPLOT", L"HSCRN", L"HTAB", L"IF", L"IMP", L"INKEY$", L"INP", L"INPUT",
    L"INPUT$", L"INSTR", L"INT", L"INVERSE", L"KILL", L"LEFT$", L"LEN", L"LET",
    L"LINE", L"LIST", L"LLIST", L"LOAD", L"LOC", L"LOF", L"LOG", L"LPOS",
    L"LPRINT", L"LSET", L"MERGE", L"MID$", L"MKD$", L"MKI$", L"MKS$", L"MOD",
    L"NAME", L"NEW", L"NEXT", L"NORMAL", L"NOT", L"NULL", L"OCT$", L"ON",
    L"OPEN", L"OPTION", L"OR", L"OUT", L"PDL", L"PEEK", L"PLOT", L"POKE",
    L"POP", L"POS", L"PRINT", L"PUT", L"RANDOMIZE", L"READ", L"REM", L"RENUM",
    L"RESET", L"RESTORE", L"RESUME", L"RETURN", L"RIGHT$", L"RND", L"RSET",
    L"RUN", L"SAVE", L"SGN", L"SIN", L"SPACE$", L"SPC", L"SQR", L"STEP",
    L"STOP", L"STR$", L"STRING$", L"SWAP", L"SYSTEM", L"TAB", L"TAN", L"THEN",
    L"TO", L"TROFF", L"TRON", L"USING", L"USR", L"VAL", L"VARPTR", L"VLIN",
    L"VTAB", L"WAIT", L"WEND", L"WHILE", L"WIDTH", L"WRITE", L"XOR",
};





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::GetLanguageForName
//
////////////////////////////////////////////////////////////////////////////////

SourceLanguage LanguageSyntax::GetLanguageForName (const std::string & fileName)
{
    return GetLanguageForName (TextEncoding::NarrowToWide (fileName));
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::GetLanguageForName
//
////////////////////////////////////////////////////////////////////////////////

SourceLanguage LanguageSyntax::GetLanguageForName (const std::wstring & fileName)
{
    struct Entry { const wchar_t * extension; SourceLanguage language; };

    static constexpr Entry  kEntries[] =
    {
        { L"PAS", SourceLanguage::Pascal  },
        { L"FOR", SourceLanguage::Fortran },
        { L"FTN", SourceLanguage::Fortran },
        { L"C",   SourceLanguage::C       },
        { L"H",   SourceLanguage::C       },
        { L"BAS", SourceLanguage::Basic   },
    };

    std::wstring  extension = GetExtension (fileName);



    for (const Entry & entry : kEntries)
    {
        if (_wcsicmp (entry.extension, extension.c_str()) == 0)
        {
            return entry.language;
        }
    }

    return SourceLanguage::None;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::GetLanguageForCpmName
//
////////////////////////////////////////////////////////////////////////////////

SourceLanguage LanguageSyntax::GetLanguageForCpmName (const std::string & fileName)
{
    static constexpr const wchar_t  * kpszAssembly[] = { L"ASM", L"MAC", L"Z80" };
    std::wstring                      wideName       = TextEncoding::NarrowToWide (fileName);



    return IsListed (kpszAssembly, GetExtension (wideName)) ? SourceLanguage::Z80 : GetLanguageForName (wideName);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::GetExtension
//
//  The text after a file name's last dot, or empty for a name with no dot.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LanguageSyntax::GetExtension (const std::wstring & fileName)
{
    size_t  dot = fileName.rfind (L'.');



    return (dot == std::wstring::npos) ? std::wstring() : fileName.substr (dot + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::IsPascalSource
//
////////////////////////////////////////////////////////////////////////////////

bool LanguageSyntax::IsPascalSource (const std::vector<std::wstring> & lines)
{
    for (const std::wstring & line : lines)
    {
        size_t        start = line.find_first_not_of (L' ');
        std::wstring  word  = (start == std::wstring::npos) ? std::wstring() : line.substr (start, ScanWord (line, start) - start);

        if (word.empty())
        {
            continue;
        }

        if (IsListed (s_kpszPascalOpeners, word))
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::GetLineRuns
//
////////////////////////////////////////////////////////////////////////////////

std::vector<SourceSyntax::Run> LanguageSyntax::GetLineRuns (const std::wstring & line, SourceLanguage language, State & ioState)
{
    switch (language)
    {
        case SourceLanguage::Pascal:   return GetPascalRuns  (line, ioState);
        case SourceLanguage::Fortran:  return GetFortranRuns (line);
        case SourceLanguage::Z80:      return GetZ80Runs     (line);
        case SourceLanguage::C:        return GetCRuns       (line, ioState);
        case SourceLanguage::Basic:    return GetBasicRuns   (line);
        case SourceLanguage::None:     break;
    }

    return {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::GetPascalRuns
//
//  A string is between single quotes, two of them in a row a quote inside
//  it, and a # and a number is a character as Turbo Pascal writes one. A
//  number is decimal, with a fraction and an exponent, or $ and hex digits.
//  A comment that starts with $, such as (*$S+*) or {$I FILE}, is a
//  compiler directive.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<SourceSyntax::Run> LanguageSyntax::GetPascalRuns (const std::wstring & line, State & ioState)
{
    std::vector<SourceSyntax::Run>  runs;
    size_t                          at     = 0;
    size_t                          end    = 0;
    size_t                          opener = 0;
    wchar_t                         ch     = 0;
    wchar_t                         next   = 0;



    if (ioState != State::Normal)
    {
        at = ScanComment (line, 0, ioState);
        AddRun (runs, 0, at, SourceSyntax::Token::Comment);
    }

    while (at < line.size())
    {
        ch   = line[at];
        next = (at + 1 < line.size()) ? line[at + 1] : L'\0';

        if (ch == L'{' || (ch == L'(' && next == L'*'))
        {
            ioState = (ch == L'{') ? State::BraceComment : State::StarComment;
            opener  = at + ((ch == L'{') ? 1 : 2);
            end     = ScanComment (line, opener, ioState);
            AddRun (runs, at, end, GetCommentToken (line, opener));
        }
        else if (ch == L'\'')
        {
            end = ScanString (line, at);
            AddRun (runs, at, end, SourceSyntax::Token::String);
        }
        else if (ch == L'#' && iswdigit (next))
        {
            end = ScanNumber (line, at + 1, L"");
            AddRun (runs, at, end, SourceSyntax::Token::String);
        }
        else if (iswdigit (ch))
        {
            end = ScanNumber (line, at, L"E");
            AddRun (runs, at, end, SourceSyntax::Token::Number);
        }
        else if (ch == L'$' && iswxdigit (next))
        {
            end = at + 1;

            while (end < line.size() && iswxdigit (line[end]))
            {
                end++;
            }

            AddRun (runs, at, end, SourceSyntax::Token::Number);
        }
        else if (iswalpha (ch) || ch == L'_')
        {
            end = ScanWord (line, at);

            if (IsListed (s_kpszPascalKeywords, line.substr (at, end - at)))
            {
                AddRun (runs, at, end, SourceSyntax::Token::Mnemonic);
            }
        }
        else
        {
            end = at + 1;
        }

        at = end;
    }

    return runs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::GetFortranRuns
//
//  After the label, column 6 marks a continuation line, and the statement
//  follows. A line that starts with a tab has its statement after the tab.
//  An operator or a logical constant is between dots, as .EQ. and .TRUE.
//  are. A format's descriptor, such as F8.2, is plain. A Hollerith
//  constant, such as 5HHELLO, is a string.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<SourceSyntax::Run> LanguageSyntax::GetFortranRuns (const std::wstring & line)
{
    std::vector<SourceSyntax::Run>  runs;
    size_t                          at  = 0;
    size_t                          end = 0;
    wchar_t                         ch  = 0;



    if (line.empty())
    {
        return runs;
    }

    if (towupper (line[0]) == L'C' || line[0] == L'*')
    {
        AddRun (runs, 0, line.size(), SourceSyntax::Token::Comment);
        return runs;
    }

    at = ScanFortranLabel (line, runs);

    while (at < line.size())
    {
        ch = line[at];

        if (ch == L'\'')
        {
            end = ScanString (line, at);
            AddRun (runs, at, end, SourceSyntax::Token::String);
        }
        else if (iswdigit (ch) && ScanHollerith (line, at) > at)
        {
            end = ScanHollerith (line, at);
            AddRun (runs, at, end, SourceSyntax::Token::String);
        }
        else if (iswdigit (ch) || (ch == L'.' && at + 1 < line.size() && iswdigit (line[at + 1])))
        {
            end = ScanNumber (line, at, L"ED");
            AddRun (runs, at, end, SourceSyntax::Token::Number);
        }
        else if (ch == L'.' && ScanDotOperator (line, at) > at)
        {
            end = ScanDotOperator (line, at);
            AddRun (runs, at, end, SourceSyntax::Token::Mnemonic);
        }
        else if (iswalpha (ch))
        {
            end = ScanWord (line, at);

            if (IsListed (s_kpszFortranKeywords, line.substr (at, end - at)))
            {
                AddRun (runs, at, end, SourceSyntax::Token::Mnemonic);
            }
            else if (end + 1 < line.size() && line[end] == L'.' && iswdigit (line[end + 1]))
            {
                end = ScanWord (line, end + 1);
            }
        }
        else
        {
            end = at + 1;
        }

        at = end;
    }

    return runs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::GetZ80Runs
//
//  A statement is a label, an opcode, its operands and a comment that starts
//  at a semicolon. A star in column 1 makes the line a comment, and an
//  exclamation mark starts another statement on the same line, both as
//  Digital Research's ASM and MAC read them. A title's text is to the end of
//  the line, with or without quotes.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<SourceSyntax::Run> LanguageSyntax::GetZ80Runs (const std::wstring & line)
{
    std::vector<SourceSyntax::Run>  runs;
    size_t                          at        = 0;
    size_t                          end       = 0;
    bool                            hasOpcode = false;
    wchar_t                         ch        = 0;



    if (!line.empty() && line[0] == L'*')
    {
        AddRun (runs, 0, line.size(), SourceSyntax::Token::Comment);
        return runs;
    }

    while (at < line.size())
    {
        ch  = line[at];
        end = at + 1;

        if (ch == L';')
        {
            end = line.size();
            AddRun (runs, at, end, SourceSyntax::Token::Comment);
        }
        else if (ch == L'\'' || ch == L'"')
        {
            end = ScanString (line, at);
            AddRun (runs, at, end, SourceSyntax::Token::String);
        }
        else if (iswdigit (ch))
        {
            //  A number's base is its last letter, as in 0FFH and 1010B, and
            //  a $ can separate its digits.
            end = ScanZ80Word (line, at);
            AddRun (runs, at, end, SourceSyntax::Token::Number);
        }
        else if (ch == L'!')
        {
            hasOpcode = false;
        }
        else if (IsZ80WordStart (ch) && !hasOpcode)
        {
            end = ScanZ80Opcode (line, at, hasOpcode, runs);
        }
        else if (IsZ80WordStart (ch))
        {
            end = ScanZ80Word (line, at);

            if (!IsListed (s_kpszZ80OperandWords, line.substr (at, end - at)) && line.substr (at, end - at) != L"$")
            {
                AddRun (runs, at, end, SourceSyntax::Token::Symbol);
            }
            else if (_wcsicmp (line.substr (at, end - at).c_str(), L"AF") == 0 && end < line.size() && line[end] == L'\'')
            {
                //  The alternate register pair AF', not a string.
                end++;
            }
        }

        at = end;
    }

    return runs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::GetCRuns
//
//  A # that starts a line starts a preprocessor directive. The lines between
//  #asm and #endasm are 8080 or Z80 assembly, as Aztec C has them. Keywords
//  are lowercase only.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<SourceSyntax::Run> LanguageSyntax::GetCRuns (const std::wstring & line, State & ioState)
{
    std::vector<SourceSyntax::Run>  runs;
    size_t                          at    = 0;
    size_t                          end   = 0;
    size_t                          start = SkipBlanks (line, 0);
    wchar_t                         ch    = 0;
    wchar_t                         next  = 0;



    if (ioState == State::InlineAssembly && (start >= line.size() || line[start] != L'#'))
    {
        return GetZ80Runs (line);
    }

    if (ioState == State::SlashComment)
    {
        at = ScanComment (line, 0, ioState);
        AddRun (runs, 0, at, SourceSyntax::Token::Comment);
    }
    else if (ioState == State::OpenString)
    {
        at = ScanCString (line, 0, L'"', ioState);
        AddRun (runs, 0, at, SourceSyntax::Token::String);
    }
    else if (start < line.size() && line[start] == L'#')
    {
        at = ScanCDirective (line, start, ioState, runs);
    }

    while (at < line.size())
    {
        ch   = line[at];
        next = (at + 1 < line.size()) ? line[at + 1] : L'\0';
        end  = at + 1;

        if (ch == L'/' && next == L'*')
        {
            ioState = State::SlashComment;
            end     = ScanComment (line, at + 2, ioState);
            AddRun (runs, at, end, SourceSyntax::Token::Comment);
        }
        else if (ch == L'/' && next == L'/')
        {
            end = line.size();
            AddRun (runs, at, end, SourceSyntax::Token::Comment);
        }
        else if (ch == L'"' || ch == L'\'')
        {
            end = ScanCString (line, at + 1, ch, ioState);
            AddRun (runs, at, end, SourceSyntax::Token::String);
        }
        else if (iswdigit (ch) || (ch == L'.' && iswdigit (next)))
        {
            //  The word after the digits is the rest of a hex number, or a
            //  suffix such as L.
            end = ScanWord (line, ScanNumber (line, at, L"E"));
            AddRun (runs, at, end, SourceSyntax::Token::Number);
        }
        else if (iswalpha (ch) || ch == L'_')
        {
            end = ScanWord (line, at);

            if (std::find (std::begin (s_kpszCKeywords), std::end (s_kpszCKeywords), line.substr (at, end - at)) != std::end (s_kpszCKeywords))
            {
                AddRun (runs, at, end, SourceSyntax::Token::Mnemonic);
            }
        }

        at = end;
    }

    return runs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::GetBasicRuns
//
//  A line starts with its number. REM or an apostrophe starts a comment. The
//  items of a DATA statement are text up to a colon, so a word there is not a
//  keyword and an apostrophe is not a comment. A keyword run together with
//  the text after it, as in FORI=1TO10, is plain.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<SourceSyntax::Run> LanguageSyntax::GetBasicRuns (const std::wstring & line)
{
    std::vector<SourceSyntax::Run>  runs;
    std::wstring                    word;
    size_t                          at     = SkipBlanks (line, 0);
    size_t                          end    = at;
    bool                            inData = false;
    wchar_t                         ch     = 0;



    while (IsDigitAt (line, end))
    {
        end++;
    }

    AddRun (runs, at, end, SourceSyntax::Token::Symbol);
    at = end;

    while (at < line.size())
    {
        ch  = line[at];
        end = at + 1;

        if (ch == L'"')
        {
            end = ScanString (line, at);
            AddRun (runs, at, end, SourceSyntax::Token::String);
        }
        else if (ch == L':')
        {
            inData = false;
        }
        else if (ch == L'\'' && !inData)
        {
            end = line.size();
            AddRun (runs, at, end, SourceSyntax::Token::Comment);
        }
        else if (ScanBasicNumber (line, at) > at)
        {
            end = ScanBasicNumber (line, at);
            AddRun (runs, at, end, SourceSyntax::Token::Number);
        }
        else if (iswalpha (ch))
        {
            end  = ScanBasicWord (line, at);
            word = line.substr (at, end - at);

            if (!inData && _wcsicmp (word.c_str(), L"REM") == 0)
            {
                end = line.size();
                AddRun (runs, at, end, SourceSyntax::Token::Comment);
            }
            else if (!inData && IsListed (s_kpszBasicKeywords, word))
            {
                AddRun (runs, at, end, SourceSyntax::Token::Mnemonic);
                inData = _wcsicmp (word.c_str(), L"DATA") == 0;
            }
        }

        at = end;
    }

    return runs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::ScanFortranLabel
//
//  Adds a run for the digits of the label in columns 1-5, and returns where
//  the statement starts: after a tab in those columns, or column 7.
//
////////////////////////////////////////////////////////////////////////////////

size_t LanguageSyntax::ScanFortranLabel (const std::wstring & line, std::vector<SourceSyntax::Run> & ioRuns)
{
    size_t  tab       = line.find (L'\t');
    bool    tabbed    = tab != std::wstring::npos && tab <= kFortranLabelColumns;
    size_t  labelEnd  = tabbed ? tab : (std::min) (line.size(), kFortranLabelColumns);
    size_t  statement = tabbed ? tab + 1 : (std::min) (line.size(), kFortranLabelColumns + 1);
    size_t  start     = line.find_first_not_of (L' ');
    size_t  end       = start;



    while (end < labelEnd && iswdigit (line[end]))
    {
        end++;
    }

    if (start < labelEnd)
    {
        AddRun (ioRuns, start, end, SourceSyntax::Token::Symbol);
    }

    return statement;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::ScanDotOperator
//
//  Where a dot operator such as .AND. ends, past its second dot, or `at`
//  for a dot that doesn't start one.
//
////////////////////////////////////////////////////////////////////////////////

size_t LanguageSyntax::ScanDotOperator (const std::wstring & line, size_t at)
{
    size_t  end = at + 1;



    while (end < line.size() && iswalpha (line[end]))
    {
        end++;
    }

    return (end > at + 1 && end < line.size() && line[end] == L'.') ? end + 1 : at;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::ScanHollerith
//
//  Where a Hollerith constant that starts with the count at `at` ends: the
//  digits of the count, an H, and that many characters, or the end of the
//  line for a constant cut short. Returns `at` for digits not followed by
//  an H.
//
////////////////////////////////////////////////////////////////////////////////

size_t LanguageSyntax::ScanHollerith (const std::wstring & line, size_t at)
{
    size_t  end   = at;
    size_t  count = 0;



    while (end < line.size() && iswdigit (line[end]))
    {
        count = count * 10 + (size_t) (line[end] - L'0');
        end++;
    }

    if (count == 0 || end >= line.size() || towupper (line[end]) != L'H')
    {
        return at;
    }

    return (std::min) (line.size(), end + 1 + count);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::ScanZ80Opcode
//
//  Adds the runs of the label or the opcode at `at`, and returns where the
//  rest of the line starts. outFound is whether the opcode was found, and
//  false after a label. A word is a label when a colon follows it, or when it
//  is not an opcode and either is in column 1 or has a directive such as EQU
//  after it. Any other word is a macro's name, which is plain.
//
////////////////////////////////////////////////////////////////////////////////

size_t LanguageSyntax::ScanZ80Opcode (const std::wstring & line, size_t at, bool & outFound, std::vector<SourceSyntax::Run> & ioRuns)
{
    static constexpr const wchar_t  * kpszTitles[] = { L"TITLE", L"SUBTTL", L".PRINTX" };
    size_t                            end          = ScanZ80Word (line, at);
    size_t                            next         = SkipBlanks (line, end);
    std::wstring                      word         = line.substr (at, end - at);
    std::wstring                      nextWord     = line.substr (next, ScanZ80Word (line, next) - next);
    bool                              isMnemonic   = IsListed (s_kpszZ80Mnemonics, word);
    bool                              isDirective  = !isMnemonic && IsListed (s_kpszZ80Directives, word);
    bool                              hasColon     = end < line.size() && line[end] == L':';



    outFound = false;

    if (hasColon || (!isMnemonic && !isDirective && (at == 0 || IsListed (s_kpszZ80Directives, nextWord))))
    {
        AddRun (ioRuns, at, end, SourceSyntax::Token::Symbol);
        return end;
    }

    outFound = true;

    if (isMnemonic || isDirective)
    {
        AddRun (ioRuns, at, end, isMnemonic ? SourceSyntax::Token::Mnemonic : SourceSyntax::Token::Directive);
    }

    if (IsListed (kpszTitles, word))
    {
        AddRun (ioRuns, next, line.size(), SourceSyntax::Token::String);
        end = line.size();
    }

    return end;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::ScanZ80Word
//
//  Where a symbol, an opcode or a number ends. ASM allows a $ in a symbol or
//  a number, and M80 the other marks, and a dot starts some of M80's
//  directives.
//
////////////////////////////////////////////////////////////////////////////////

size_t LanguageSyntax::ScanZ80Word (const std::wstring & line, size_t at)
{
    size_t  end = at;



    while (end < line.size() && (iswdigit (line[end]) || IsZ80WordStart (line[end])))
    {
        end++;
    }

    return end;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::IsZ80WordStart
//
////////////////////////////////////////////////////////////////////////////////

bool LanguageSyntax::IsZ80WordStart (wchar_t ch)
{
    return iswalpha (ch) || (ch != L'\0' && wcschr (L"._$?@", ch) != nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::ScanCDirective
//
//  Adds the runs of the preprocessor directive that starts with the # at
//  `at`, and of the file an #include has in angle brackets, and returns where
//  the rest of the line starts. The state is set for the lines after #asm and
//  #endasm.
//
////////////////////////////////////////////////////////////////////////////////

size_t LanguageSyntax::ScanCDirective (const std::wstring & line, size_t at, State & ioState, std::vector<SourceSyntax::Run> & ioRuns)
{
    size_t        start  = SkipBlanks (line, at + 1);
    size_t        end    = ScanWord (line, start);
    size_t        file   = SkipBlanks (line, end);
    size_t        closer = line.find (L'>', file);
    std::wstring  word   = line.substr (start, end - start);



    AddRun (ioRuns, at, end, SourceSyntax::Token::Directive);

    if (word == L"asm")
    {
        ioState = State::InlineAssembly;
    }
    else if (word == L"endasm")
    {
        ioState = State::Normal;
    }
    else if (word == L"include" && file < line.size() && line[file] == L'<' && closer != std::wstring::npos)
    {
        end = closer + 1;
        AddRun (ioRuns, file, end, SourceSyntax::Token::String);
    }

    return end;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::ScanCString
//
//  Where the text of a string or a character that starts at `from` ends, past
//  its closing quote, with a backslash and the character after it part of the
//  text. A string whose line ends in a backslash continues on the next line,
//  which the state indicates.
//
////////////////////////////////////////////////////////////////////////////////

size_t LanguageSyntax::ScanCString (const std::wstring & line, size_t from, wchar_t quote, State & ioState)
{
    size_t  end = from;



    if (ioState == State::OpenString)
    {
        ioState = State::Normal;
    }

    while (end < line.size())
    {
        if (line[end] == quote)
        {
            return end + 1;
        }

        if (line[end] == L'\\' && end + 1 == line.size() && quote == L'"')
        {
            ioState = State::OpenString;
        }

        end += (line[end] == L'\\') ? 2 : 1;
    }

    return line.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::ScanBasicWord
//
//  Where a keyword or a variable ends: letters, digits and dots, and the $ of
//  a string function or variable.
//
////////////////////////////////////////////////////////////////////////////////

size_t LanguageSyntax::ScanBasicWord (const std::wstring & line, size_t at)
{
    size_t  end = at;



    while (end < line.size() && (iswalnum (line[end]) || line[end] == L'.'))
    {
        end++;
    }

    return (end < line.size() && line[end] == L'$') ? end + 1 : end;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::ScanBasicNumber
//
//  Where a number ends, or `at` for text that isn't one: decimal, with a
//  fraction, an exponent and a type mark, or &H and hex digits, or &O or & and
//  octal digits.
//
////////////////////////////////////////////////////////////////////////////////

size_t LanguageSyntax::ScanBasicNumber (const std::wstring & line, size_t at)
{
    size_t   end    = at;
    size_t   digits = at + 1;
    wchar_t  base   = (digits < line.size()) ? (wchar_t) towupper (line[digits]) : L'\0';



    if (line[at] == L'&')
    {
        digits += (base == L'H' || base == L'O') ? 1 : 0;
        end     = digits;

        while (end < line.size() && ((base == L'H') ? iswxdigit (line[end]) : iswdigit (line[end])))
        {
            end++;
        }

        return (end > digits) ? end : at;
    }

    if (!IsDigitAt (line, at) && (line[at] != L'.' || !IsDigitAt (line, at + 1)))
    {
        return at;
    }

    end = ScanNumber (line, at, L"ED");

    return (end < line.size() && wcschr (L"%!#", line[end]) != nullptr) ? end + 1 : end;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::ScanComment
//
//  Where a comment that continues from `from` ends, past its closing brace,
//  *) or */, with the state set back to Normal; or the end of the line, with
//  the state left as it is, for a comment that continues on the next line.
//
////////////////////////////////////////////////////////////////////////////////

size_t LanguageSyntax::ScanComment (const std::wstring & line, size_t from, State & ioState)
{
    const wchar_t  * closer = (ioState == State::BraceComment) ? L"}"
                            : (ioState == State::SlashComment) ? L"*/"
                                                               : L"*)";
    size_t           found  = line.find (closer, (std::min) (from, line.size()));



    if (found == std::wstring::npos)
    {
        return line.size();
    }

    ioState = State::Normal;

    return found + wcslen (closer);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::ScanString
//
//  Where a string that starts with the quote at `at` ends, past the next of
//  the same quote, two quotes in a row a quote inside it; or the end of the line for
//  a string left open.
//
////////////////////////////////////////////////////////////////////////////////

size_t LanguageSyntax::ScanString (const std::wstring & line, size_t at)
{
    wchar_t  quote = line[at];
    size_t   end   = at + 1;



    for (;;)
    {
        end = line.find (quote, end);

        if (end == std::wstring::npos)
        {
            return line.size();
        }

        if (end + 1 < line.size() && line[end + 1] == quote)
        {
            end += 2;
            continue;
        }

        return end + 1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::ScanNumber
//
//  Digits, a fraction of a dot and digits, and an exponent of one of the
//  letters in `exponents`, a sign and digits. A dot followed by anything
//  but a digit isn't part of it, so the range 1..10 is two numbers.
//
////////////////////////////////////////////////////////////////////////////////

size_t LanguageSyntax::ScanNumber (const std::wstring & line, size_t at, const wchar_t * exponents)
{
    size_t  end      = at;
    size_t  exponent = 0;



    while (end < line.size() && iswdigit (line[end]))
    {
        end++;
    }

    if (end + 1 < line.size() && line[end] == L'.' && iswdigit (line[end + 1]))
    {
        end++;

        while (end < line.size() && iswdigit (line[end]))
        {
            end++;
        }
    }

    if (end < line.size() && *exponents != L'\0' && wcschr (exponents, towupper (line[end])) != nullptr)
    {
        exponent = end + 1;

        if (exponent < line.size() && (line[exponent] == L'+' || line[exponent] == L'-'))
        {
            exponent++;
        }

        if (exponent < line.size() && iswdigit (line[exponent]))
        {
            end = exponent;

            while (end < line.size() && iswdigit (line[end]))
            {
                end++;
            }
        }
    }

    return end;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::ScanWord
//
//  Where an identifier of letters, digits and underscores ends.
//
////////////////////////////////////////////////////////////////////////////////

size_t LanguageSyntax::ScanWord (const std::wstring & line, size_t at)
{
    size_t  end = at;



    while (end < line.size() && (iswalnum (line[end]) || line[end] == L'_'))
    {
        end++;
    }

    return end;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::IsListed
//
//  Whether a list has the word, in any case.
//
////////////////////////////////////////////////////////////////////////////////

bool LanguageSyntax::IsListed (std::span<const wchar_t * const> words, const std::wstring & word)
{
    return std::any_of (words.begin(), words.end(), [&word] (const wchar_t * listed) { return _wcsicmp (listed, word.c_str()) == 0; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::IsDigitAt
//
////////////////////////////////////////////////////////////////////////////////

bool LanguageSyntax::IsDigitAt (const std::wstring & line, size_t at)
{
    return at < line.size() && iswdigit (line[at]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::SkipBlanks
//
//  Where the first character at or after `at` that isn't a space or a tab is,
//  or the end of the line.
//
////////////////////////////////////////////////////////////////////////////////

size_t LanguageSyntax::SkipBlanks (const std::wstring & line, size_t at)
{
    return (std::min) (line.find_first_not_of (L" \t", at), line.size());
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::GetCommentToken
//
//  A Pascal comment whose text starts with $ is a compiler directive.
//
////////////////////////////////////////////////////////////////////////////////

SourceSyntax::Token LanguageSyntax::GetCommentToken (const std::wstring & line, size_t textStart)
{
    return (textStart < line.size() && line[textStart] == L'$') ? SourceSyntax::Token::Directive : SourceSyntax::Token::Comment;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::AddRun
//
//  An empty run is dropped, and a run that continues the one before it in
//  the same token joins it, so a string with a quote inside it is one run.
//
////////////////////////////////////////////////////////////////////////////////

void LanguageSyntax::AddRun (std::vector<SourceSyntax::Run> & ioRuns, size_t start, size_t end, SourceSyntax::Token token)
{
    if (end <= start)
    {
        return;
    }

    if (!ioRuns.empty() && ioRuns.back().token == token && (size_t) (ioRuns.back().start + ioRuns.back().length) == start)
    {
        ioRuns.back().length += (int) (end - start);
        return;
    }

    ioRuns.push_back ({ (int) start, (int) (end - start), token });
}
