#pragma once

#include "Pch.h"

#include "FileTypes/DecodedFile.h"
#include "Ui/Debugger/SourceSyntax.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax
//
//  The runs of a line of Pascal, Fortran, 8080 or Z80 assembly, C or
//  Microsoft BASIC source to color, in the tokens the assembler source
//  preview uses. It scans words and does not parse: a keyword is one by its
//  text, and nothing checks that a line is valid.
//
//  A comment in Pascal or C can continue over several lines, as can a string
//  and an #asm block in C, so a line's runs depend on the state the line
//  above it ended in.
//
////////////////////////////////////////////////////////////////////////////////

class LanguageSyntax
{
public:
    //  Where a line starts: in ordinary code, in a comment that started with
    //  a brace, (* or /*, in a C string, or in a C file's #asm block.
    enum class State { Normal, BraceComment, StarComment, SlashComment, OpenString, InlineAssembly };

    //  The language a file's extension indicates: .PAS for Pascal, .FOR or
    //  .FTN for Fortran, .C or .H for C, and .BAS for BASIC; None for any
    //  other.
    static SourceLanguage                  GetLanguageForName    (const std::string & fileName);
    static SourceLanguage                  GetLanguageForName    (const std::wstring & fileName);

    //  The same for a file on a CP/M disk, where .ASM, .MAC and .Z80 are 8080
    //  or Z80 assembly. Anywhere else, .ASM and .MAC are 6502 assembly.
    static SourceLanguage                  GetLanguageForCpmName (const std::string & fileName);

    //  Whether a textfile's lines look like a Pascal program or unit, rather
    //  than prose: a line starts with PROGRAM, UNIT, PROCEDURE, FUNCTION or
    //  SEGMENT.
    static bool                            IsPascalSource        (const std::vector<std::wstring> & lines);

    static std::vector<SourceSyntax::Run>  GetLineRuns           (const std::wstring & line, SourceLanguage language, State & ioState);
    static std::vector<SourceSyntax::Run>  GetPascalRuns         (const std::wstring & line, State & ioState);
    static std::vector<SourceSyntax::Run>  GetFortranRuns        (const std::wstring & line);
    static std::vector<SourceSyntax::Run>  GetZ80Runs            (const std::wstring & line);
    static std::vector<SourceSyntax::Run>  GetCRuns              (const std::wstring & line, State & ioState);
    static std::vector<SourceSyntax::Run>  GetBasicRuns          (const std::wstring & line);

private:
    static constexpr size_t  kFortranLabelColumns = 5;

    static std::wstring         GetExtension      (const std::wstring & fileName);
    static size_t               SkipBlanks        (const std::wstring & line, size_t at);
    static size_t               ScanComment       (const std::wstring & line, size_t from, State & ioState);
    static size_t               ScanString        (const std::wstring & line, size_t at);
    static size_t               ScanNumber        (const std::wstring & line, size_t at, const wchar_t * exponents);
    static size_t               ScanWord          (const std::wstring & line, size_t at);
    static size_t               ScanFortranLabel  (const std::wstring & line, std::vector<SourceSyntax::Run> & ioRuns);
    static size_t               ScanHollerith     (const std::wstring & line, size_t at);
    static size_t               ScanDotOperator   (const std::wstring & line, size_t at);
    static size_t               ScanZ80Word       (const std::wstring & line, size_t at);
    static size_t               ScanZ80Opcode     (const std::wstring & line, size_t at, bool & outFound, std::vector<SourceSyntax::Run> & ioRuns);
    static size_t               ScanCString       (const std::wstring & line, size_t from, wchar_t quote, State & ioState);
    static size_t               ScanCDirective    (const std::wstring & line, size_t at, State & ioState, std::vector<SourceSyntax::Run> & ioRuns);
    static size_t               ScanBasicWord     (const std::wstring & line, size_t at);
    static size_t               ScanBasicNumber   (const std::wstring & line, size_t at);
    static bool                 IsDigitAt         (const std::wstring & line, size_t at);
    static bool                 IsZ80WordStart    (wchar_t ch);
    static bool                 IsListed          (std::span<const wchar_t * const> words, const std::wstring & word);
    static SourceSyntax::Token  GetCommentToken   (const std::wstring & line, size_t textStart);
    static void                 AddRun            (std::vector<SourceSyntax::Run> & ioRuns, size_t start, size_t end, SourceSyntax::Token token);
};
