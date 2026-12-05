#pragma once

#include "Pch.h"

#include "FileTypes/DecodedFile.h"
#include "Ui/Debugger/SourceSyntax.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax
//
//  The runs of a line of Pascal or Fortran source to color: keywords,
//  comments, strings, numbers and Fortran's statement labels, in the tokens
//  the assembler source preview uses.
//
//  Pascal's comments are in braces or between (* and *), and can continue
//  over several lines, so a line's runs depend on where the line above it
//  ended. Fortran is in fixed columns: a C or * in column 1 makes the line a
//  comment, and columns 1-5 have the statement's label.
//
////////////////////////////////////////////////////////////////////////////////

class LanguageSyntax
{
public:
    //  Where a line of Pascal starts: outside a comment, or inside one that
    //  started with a brace or with (*.
    enum class State { Normal, BraceComment, StarComment };

    //  The language a file's extension indicates: .PAS for Pascal, and .FOR
    //  or .FTN for Fortran; None for any other.
    static SourceLanguage                  GetLanguageForName (const std::string & fileName);
    static SourceLanguage                  GetLanguageForName (const std::wstring & fileName);

    //  Whether a textfile's lines look like a Pascal program or unit, rather
    //  than prose: a line starts with PROGRAM, UNIT, PROCEDURE, FUNCTION or
    //  SEGMENT.
    static bool                            IsPascalSource     (const std::vector<std::wstring> & lines);

    static std::vector<SourceSyntax::Run>  GetLineRuns        (const std::wstring & line, SourceLanguage language, State & ioState);
    static std::vector<SourceSyntax::Run>  GetPascalRuns      (const std::wstring & line, State & ioState);
    static std::vector<SourceSyntax::Run>  GetFortranRuns     (const std::wstring & line);

private:
    static constexpr size_t  kFortranLabelColumns = 5;

    static size_t  ScanComment       (const std::wstring & line, size_t from, State & ioState);
    static size_t  ScanString        (const std::wstring & line, size_t at);
    static size_t  ScanNumber        (const std::wstring & line, size_t at, const wchar_t * exponents);
    static size_t  ScanWord          (const std::wstring & line, size_t at);
    static size_t  ScanFortranLabel  (const std::wstring & line, std::vector<SourceSyntax::Run> & ioRuns);
    static size_t  ScanHollerith     (const std::wstring & line, size_t at);
    static size_t  ScanDotOperator   (const std::wstring & line, size_t at);
    static bool    IsPascalKeyword   (const std::wstring & word);
    static bool    IsFortranKeyword  (const std::wstring & word);
    static void    AddRun            (std::vector<SourceSyntax::Run> & ioRuns, size_t start, size_t end, SourceSyntax::Token token);
};
