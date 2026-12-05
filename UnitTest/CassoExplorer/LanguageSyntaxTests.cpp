#include "Pch.h"
#include "../EhmTestHelper.h"
#include "CassoExplorer/Model/LanguageSyntax.h"
#include "CassoExplorer/Model/PreviewDecoder.h"
#include "CassoExplorer/Model/PreviewText.h"
#include "Core/MemoryBus.h"
#include "FileTypes/PascalText.h"
#include "Machines/Apple2/Common/VolumeImage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntaxTests
//
//  Pascal and Fortran source colored in the preview: a line's runs, a
//  textfile and a CP/M file tagged with their language, and a preview's
//  rows with their spans.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (LanguageSyntaxTests)
{
public:

    using Token = SourceSyntax::Token;
    using State = LanguageSyntax::State;



    //  Each run as a letter for its token and its text: K keyword, C
    //  comment, D directive, S string, N number, L label.
    static std::vector<std::wstring> DescribeRuns (const std::wstring & line, const std::vector<SourceSyntax::Run> & runs)
    {
        std::vector<std::wstring>  entries;



        for (const SourceSyntax::Run & run : runs)
        {
            wchar_t  letter = (run.token == Token::Mnemonic) ? L'K'
                            : (run.token == Token::Comment)  ? L'C'
                            : (run.token == Token::Directive) ? L'D'
                            : (run.token == Token::String)   ? L'S'
                            : (run.token == Token::Number)   ? L'N'
                            : (run.token == Token::Symbol)   ? L'L'
                                                             : L'?';

            entries.push_back (std::format (L"{}:{}", letter, line.substr ((size_t) run.start, (size_t) run.length)));
        }

        return entries;
    }



    static std::vector<std::wstring> DescribePascal (const std::wstring & line, State & ioState)
    {
        return DescribeRuns (line, LanguageSyntax::GetPascalRuns (line, ioState));
    }



    static std::vector<std::wstring> DescribeFortran (const std::wstring & line)
    {
        return DescribeRuns (line, LanguageSyntax::GetFortranRuns (line));
    }



    static HRESULT RenderCpm (const char * name, const std::string & text, PreviewContent & outContent)
    {
        FileEntry    entry;
        FilePayload  payload;
        MemoryBus    bus;



        entry.name       = name;
        payload.textForm = PayloadTextForm::CpmRecords;
        payload.bytes.assign (text.begin(), text.end());
        payload.bytes.push_back (0x1A);

        return PreviewDecoder::Render (entry, VolumeKind::Cpm, payload, PreviewDecoder::HexForm::Auto, bus, outContent);
    }



    TEST_METHOD (Pascal_ColorsKeywordsStringsNumbersAndComments)
    {
        State  state = State::Normal;



        Assert::IsTrue (DescribePascal (L"  IF Count > 10 THEN WriteLn ('It''s big', $FF) { done }", state)
                        == std::vector<std::wstring> { L"K:IF", L"N:10", L"K:THEN", L"S:'It''s big'", L"N:$FF", L"C:{ done }" },
                        L"Keywords in any case, a string with a quote inside it, a hex number and a brace comment");
        Assert::IsTrue (state == State::Normal);

        Assert::IsTrue (DescribePascal (L"for i := 1 to 2.5E3 do x := #13; (* star *)", state)
                        == std::vector<std::wstring> { L"K:for", L"N:1", L"K:to", L"N:2.5E3", L"K:do", L"S:#13", L"C:(* star *)" },
                        L"Lowercase keywords, an exponent, a character code and a (* comment");

        Assert::IsTrue (DescribePascal (L"a: array [1..10] of Integer;", state)
                        == std::vector<std::wstring> { L"K:array", L"N:1", L"N:10", L"K:of" },
                        L"A range is two numbers, and a word that starts like a keyword is not one");
    }


    TEST_METHOD (Pascal_CommentContinuesOverLines)
    {
        State  state = State::Normal;



        Assert::IsTrue (DescribePascal (L"BEGIN { starts", state) == std::vector<std::wstring> { L"K:BEGIN", L"C:{ starts" });
        Assert::IsTrue (state == State::BraceComment, L"The comment is open at the end of the line");

        Assert::IsTrue (DescribePascal (L"  END inside *)", state) == std::vector<std::wstring> { L"C:  END inside *)" },
                        L"*) doesn't close a brace comment, so END is in the comment");
        Assert::IsTrue (DescribePascal (L"} END.", state) == std::vector<std::wstring> { L"C:}", L"K:END" });
        Assert::IsTrue (state == State::Normal);

        Assert::IsTrue (DescribePascal (L"(* one", state) == std::vector<std::wstring> { L"C:(* one" });
        Assert::IsTrue (state == State::StarComment);
        Assert::IsTrue (DescribePascal (L"two *) VAR", state) == std::vector<std::wstring> { L"C:two *)", L"K:VAR" });
    }


    TEST_METHOD (Pascal_CommentThatStartsWithDollarIsADirective)
    {
        State  state = State::Normal;



        Assert::IsTrue (DescribePascal (L"(*$S+*) {$I DEFS.INC} { $ not one }", state)
                        == std::vector<std::wstring> { L"D:(*$S+*)", L"D:{$I DEFS.INC}", L"C:{ $ not one }" },
                        L"Both comment forms; a $ after a space is an ordinary comment");
        Assert::IsTrue (state == State::Normal);
    }


    TEST_METHOD (Fortran_HollerithConstantIsAString)
    {
        Assert::IsTrue (DescribeFortran (L"  200 FORMAT (1X, 5HHELLO, I3)")
                        == std::vector<std::wstring> { L"L:200", L"K:FORMAT", L"N:1", L"S:5HHELLO" },
                        L"The count covers the characters after the H");

        Assert::IsTrue (DescribeFortran (L"      DATA A /4hAB C/")
                        == std::vector<std::wstring> { L"K:DATA", L"S:4hAB C" },
                        L"A lowercase h, and a space inside the constant");

        Assert::IsTrue (DescribeFortran (L"      X = 9HCUT")
                        == std::vector<std::wstring> { L"S:9HCUT" },
                        L"A constant cut short by the end of the line");
    }


    TEST_METHOD (Fortran_ColorsColumnCommentsLabelsAndStatements)
    {
        Assert::IsTrue (DescribeFortran (L"C THIS IS A COMMENT IF") == std::vector<std::wstring> { L"C:C THIS IS A COMMENT IF" });
        Assert::IsTrue (DescribeFortran (L"* SO IS THIS")           == std::vector<std::wstring> { L"C:* SO IS THIS" });

        Assert::IsTrue (DescribeFortran (L"  100 FORMAT ('X=', F8.2)")
                        == std::vector<std::wstring> { L"L:100", L"K:FORMAT", L"S:'X='" },
                        L"The label in columns 1-5, then the statement's keyword and string; the descriptor is plain");

        Assert::IsTrue (DescribeFortran (L"      IF (X .EQ. 1.5D0) GO TO 100")
                        == std::vector<std::wstring> { L"K:IF", L"K:.EQ.", L"N:1.5D0", L"K:GO", L"K:TO", L"N:100" },
                        L"A dot operator and a double precision exponent");

        Assert::IsTrue (DescribeFortran (L"10\tCALL SUB1(I)")
                        == std::vector<std::wstring> { L"L:10", L"K:CALL" },
                        L"A tab ends the label, and an identifier with a digit isn't a number");

        Assert::IsTrue (DescribeFortran (L"     1  A, B").empty(), L"A continuation mark in column 6 is not colored");
    }


    TEST_METHOD (LanguageForName_FollowsTheExtension)
    {
        Assert::IsTrue (LanguageSyntax::GetLanguageForName ("HELLO.PAS") == SourceLanguage::Pascal);
        Assert::IsTrue (LanguageSyntax::GetLanguageForName ("hello.pas") == SourceLanguage::Pascal);
        Assert::IsTrue (LanguageSyntax::GetLanguageForName ("MAIN.FOR")  == SourceLanguage::Fortran);
        Assert::IsTrue (LanguageSyntax::GetLanguageForName ("MAIN.FTN")  == SourceLanguage::Fortran);
        Assert::IsTrue (LanguageSyntax::GetLanguageForName ("READ.ME")   == SourceLanguage::None);
        Assert::IsTrue (LanguageSyntax::GetLanguageForName ("PAS")       == SourceLanguage::None);
        Assert::IsTrue (LanguageSyntax::GetLanguageForName (L"sort.Ftn") == SourceLanguage::Fortran, L"A host file's wide name");
    }


    TEST_METHOD (PascalTextfile_IsTaggedPascalOnlyWhenItLooksLikeAProgram)
    {
        std::vector<Byte>  bytes;
        DecodedFile        program;
        DecodedFile        prose;
        std::wstring       error;



        AssertSucceeded (PascalText::Encode ({ "(* demo *)", "PROGRAM DEMO;", "BEGIN", "END." }, bytes, error));
        AssertSucceeded (PascalText::Decode (bytes, FileFacts(), DecodeOptions(), program, error));
        Assert::IsTrue (program.language == SourceLanguage::Pascal);

        AssertSucceeded (PascalText::Encode ({ "Notes to self:", "  it's in the begin of the file" }, bytes, error));
        AssertSucceeded (PascalText::Decode (bytes, FileFacts(), DecodeOptions(), prose, error));
        Assert::IsTrue (prose.language == SourceLanguage::None, L"Prose isn't colored as Pascal");
    }


    TEST_METHOD (CpmText_IsTaggedByItsExtension)
    {
        PreviewContent  pascalFile;
        PreviewContent  fortranFile;
        PreviewContent  plainFile;



        AssertSucceeded (RenderCpm ("HELLO.PAS", "PROGRAM HELLO;\r\nBEGIN\r\nEND.\r\n", pascalFile));
        AssertSucceeded (RenderCpm ("MAIN.FOR",  "C MAIN\r\n      STOP\r\n      END\r\n",   fortranFile));
        AssertSucceeded (RenderCpm ("READ.ME",   "PROGRAM NOTES\r\n",                    plainFile));

        Assert::IsTrue (pascalFile.kind == PreviewContent::Kind::Text);
        Assert::IsTrue (pascalFile.language  == SourceLanguage::Pascal);
        Assert::IsTrue (fortranFile.language == SourceLanguage::Fortran);
        Assert::IsTrue (plainFile.language   == SourceLanguage::None);
    }


    TEST_METHOD (TextRows_OfSourceHaveTheirSpans)
    {
        PreviewContent                  preview;
        SourceSyntax::Colors            colors;
        std::vector<DxuiTextView::Row>  rows;



        preview.kind     = PreviewContent::Kind::Text;
        preview.language = SourceLanguage::Pascal;
        preview.lines    = { L"BEGIN { open", L"ends } X := 'S'" };

        colors.mnemonic = 0xFF000001;
        colors.comment  = 0xFF000002;
        colors.string   = 0xFF000003;

        rows = PreviewText::BuildTextRows (preview, false, colors);

        Assert::AreEqual ((size_t) 2, rows.size());
        Assert::AreEqual ((size_t) 2, rows[0].spans.size());
        Assert::AreEqual (colors.mnemonic, rows[0].spans[0].argb);
        Assert::AreEqual (colors.comment,  rows[1].spans[0].argb, L"The second row starts inside the comment");
        Assert::AreEqual (6,               rows[1].spans[0].length);
        Assert::AreEqual (colors.string,   rows[1].spans[1].argb);

        Assert::IsTrue (PreviewText::BuildTextRows (preview, false)[0].spans.empty(), L"Without colors, no spans");
    }
};
