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
//  Source colored in the preview: a line's runs in each language, a
//  textfile and a CP/M file tagged with their language, and a preview's rows
//  with their spans.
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



    static std::vector<std::wstring> DescribeZ80 (const std::wstring & line)
    {
        return DescribeRuns (line, LanguageSyntax::GetZ80Runs (line));
    }



    static std::vector<std::wstring> DescribeC (const std::wstring & line, State & ioState)
    {
        return DescribeRuns (line, LanguageSyntax::GetCRuns (line, ioState));
    }



    static std::vector<std::wstring> DescribeBasic (const std::wstring & line)
    {
        return DescribeRuns (line, LanguageSyntax::GetBasicRuns (line));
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


    TEST_METHOD (Z80_ColorsLabelsOpcodesAndOperands)
    {
        Assert::IsTrue (DescribeZ80 (L"START:  LXI     SP,STACK+0FFH   ;set up")
                        == std::vector<std::wstring> { L"L:START", L"K:LXI", L"L:STACK", L"N:0FFH", L"C:;set up" },
                        L"8080: a register is plain, and a hex number starts with a digit");

        Assert::IsTrue (DescribeZ80 (L"loop\tld\ta,(ix+5)")
                        == std::vector<std::wstring> { L"L:loop", L"K:ld", L"N:5" },
                        L"Z80 in lowercase, and a label in column 1 with no colon");

        Assert::IsTrue (DescribeZ80 (L"  MOV A,M ! JNZ LOOP")
                        == std::vector<std::wstring> { L"K:MOV", L"K:JNZ", L"L:LOOP" },
                        L"Two statements on a line");

        Assert::IsTrue (DescribeZ80 (L"* Written for ASM") == std::vector<std::wstring> { L"C:* Written for ASM" });
    }


    TEST_METHOD (Z80_ApostropheIsAStringOrTheAlternateRegisters)
    {
        Assert::IsTrue (DescribeZ80 (L"  EX AF,AF' ;swap")
                        == std::vector<std::wstring> { L"K:EX", L"C:;swap" },
                        L"AF' doesn't start a string");

        Assert::IsTrue (DescribeZ80 (L"MSG: DB 'It''s; on',\"x\",'$'")
                        == std::vector<std::wstring> { L"L:MSG", L"D:DB", L"S:'It''s; on'", L"S:\"x\"", L"S:'$'" },
                        L"A semicolon in a string isn't a comment");
    }


    TEST_METHOD (Z80_ColorsDirectivesAndLeavesMacrosPlain)
    {
        Assert::IsTrue (DescribeZ80 (L"  BDOS EQU 5")
                        == std::vector<std::wstring> { L"L:BDOS", L"D:EQU", L"N:5" },
                        L"An indented symbol before EQU is a label");

        Assert::IsTrue (DescribeZ80 (L"  .Z80")          == std::vector<std::wstring> { L"D:.Z80" });
        Assert::IsTrue (DescribeZ80 (L"  PRTMSG HELLO")  == std::vector<std::wstring> { L"L:HELLO" }, L"A macro's name is plain");
        Assert::IsTrue (DescribeZ80 (L"  JMP $+3")       == std::vector<std::wstring> { L"K:JMP", L"N:3" }, L"$ alone is the current address");
        Assert::IsTrue (DescribeZ80 (L"  TITLE Bob's BIOS")
                        == std::vector<std::wstring> { L"D:TITLE", L"S:Bob's BIOS" },
                        L"A title without quotes");
    }


    TEST_METHOD (C_ColorsKeywordsStringsNumbersAndComments)
    {
        State  state = State::Normal;



        Assert::IsTrue (DescribeC (L"for (i = 0x1F; c != '\\''; x = 1.5e3) /* go */ return 10L; // end", state)
                        == std::vector<std::wstring> { L"K:for", L"N:0x1F", L"S:'\\''", L"N:1.5e3", L"C:/* go */", L"K:return", L"N:10L", L"C:// end" },
                        L"An escaped quote is part of its character");

        Assert::IsTrue (DescribeC (L"printf (\"a \\\"b\\\" /* c\\n\"); FOR int4;", state)
                        == std::vector<std::wstring> { L"S:\"a \\\"b\\\" /* c\\n\"" },
                        L"A comment mark in a string is text, and keywords are lowercase whole words");
        Assert::IsTrue (state == State::Normal);
    }


    TEST_METHOD (C_CommentAndStringContinueOverLines)
    {
        State  state = State::Normal;



        Assert::IsTrue (DescribeC (L"int a; /* one", state) == std::vector<std::wstring> { L"K:int", L"C:/* one" });
        Assert::IsTrue (state == State::SlashComment);
        Assert::IsTrue (DescribeC (L"#if *) \"", state)     == std::vector<std::wstring> { L"C:#if *) \"" }, L"A # in a comment is no directive");
        Assert::IsTrue (DescribeC (L"/* two */ if", state)  == std::vector<std::wstring> { L"C:/* two */", L"K:if" }, L"Comments don't nest");

        Assert::IsTrue (DescribeC (L"s = \"one\\", state)   == std::vector<std::wstring> { L"S:\"one\\" });
        Assert::IsTrue (state == State::OpenString);
        Assert::IsTrue (DescribeC (L"if\"; else", state)    == std::vector<std::wstring> { L"S:if\"", L"K:else" });
        Assert::IsTrue (state == State::Normal);

        Assert::IsTrue (DescribeC (L"s = \"open", state)    == std::vector<std::wstring> { L"S:\"open" });
        Assert::IsTrue (state == State::Normal, L"A string without a backslash ends with its line");
    }


    TEST_METHOD (C_ColorsPreprocessorLines)
    {
        State  state = State::Normal;



        Assert::IsTrue (DescribeC (L"#include <stdio.h>", state)     == std::vector<std::wstring> { L"D:#include", L"S:<stdio.h>" });
        Assert::IsTrue (DescribeC (L"#include \"bdscio.h\"", state)  == std::vector<std::wstring> { L"D:#include", L"S:\"bdscio.h\"" });
        Assert::IsTrue (DescribeC (L"  # define MAX 10 /* n */", state)
                        == std::vector<std::wstring> { L"D:# define", L"N:10", L"C:/* n */" });
        Assert::IsTrue (DescribeC (L"#", state) == std::vector<std::wstring> { L"D:#" });
        Assert::IsTrue (DescribeC (L"", state).empty());
    }


    TEST_METHOD (C_AsmBlockIsAssembly)
    {
        State  state = State::Normal;



        Assert::IsTrue (DescribeC (L"#asm", state)              == std::vector<std::wstring> { L"D:#asm" });
        Assert::IsTrue (DescribeC (L"  call 5 ;don't", state)   == std::vector<std::wstring> { L"K:call", L"N:5", L"C:;don't" });
        Assert::IsTrue (DescribeC (L"", state).empty());
        Assert::IsTrue (state == State::InlineAssembly, L"An empty line doesn't end the block");
        Assert::IsTrue (DescribeC (L"#endasm", state)           == std::vector<std::wstring> { L"D:#endasm" });
        Assert::IsTrue (DescribeC (L"return;", state)           == std::vector<std::wstring> { L"K:return" });
    }


    TEST_METHOD (Basic_ColorsLineNumbersKeywordsStringsAndNumbers)
    {
        Assert::IsTrue (DescribeBasic (L"10 PRINT \"HI: REM\";A$:goto 20")
                        == std::vector<std::wstring> { L"L:10", L"K:PRINT", L"S:\"HI: REM\"", L"K:goto", L"N:20" });

        Assert::IsTrue (DescribeBasic (L"20 X#=1.5D3+&H1F+&17+.5!:B$=LEFT$(A$,2)")
                        == std::vector<std::wstring> { L"L:20", L"N:1.5D3", L"N:&H1F", L"N:&17", L"N:.5!", L"K:LEFT$", L"N:2" });

        Assert::IsTrue (DescribeBasic (L"30 FORI=1TO10").size() == 2, L"Keywords run together with their text are plain");
        Assert::IsTrue (DescribeBasic (L"PRINT").size() == 1, L"A line without a number");
        Assert::IsTrue (DescribeBasic (L"40 PRINT.X=1 & 2")
                        == std::vector<std::wstring> { L"L:40", L"N:1", L"N:2" },
                        L"A dot is part of a variable, and an & without digits is no number");
    }


    TEST_METHOD (Basic_ColorsRemarksAndLeavesDataPlain)
    {
        Assert::IsTrue (DescribeBasic (L"10 REM FOR \"X\"")  == std::vector<std::wstring> { L"L:10", L"C:REM FOR \"X\"" });
        Assert::IsTrue (DescribeBasic (L"20 A=1 ' FOR")     == std::vector<std::wstring> { L"L:20", L"N:1", L"C:' FOR" });

        Assert::IsTrue (DescribeBasic (L"30 DATA DON'T,END,5:END")
                        == std::vector<std::wstring> { L"L:30", L"K:DATA", L"N:5", L"K:END" },
                        L"The text of DATA is plain up to the colon");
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
        Assert::IsTrue (LanguageSyntax::GetLanguageForName ("main.c")    == SourceLanguage::C);
        Assert::IsTrue (LanguageSyntax::GetLanguageForName ("BDSCIO.H")  == SourceLanguage::C);
        Assert::IsTrue (LanguageSyntax::GetLanguageForName ("GAME.BAS")  == SourceLanguage::Basic);
    }


    TEST_METHOD (Assembly_IsZ80OnlyOnACpmDisk)
    {
        for (const char * name : { "BIOS.ASM", "bios.mac", "BIOS.Z80" })
        {
            Assert::IsTrue (LanguageSyntax::GetLanguageForCpmName (name) == SourceLanguage::Z80);
            Assert::IsTrue (LanguageSyntax::GetLanguageForName    (name) == SourceLanguage::None, L"Elsewhere .ASM and .MAC are 6502 assembly");
        }

        Assert::IsTrue (LanguageSyntax::GetLanguageForCpmName ("HELLO.PAS") == SourceLanguage::Pascal);
        Assert::IsTrue (LanguageSyntax::GetLanguageForCpmName ("READ.ME")   == SourceLanguage::None);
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
        PreviewContent  assemblyFile;
        PreviewContent  plainFile;



        AssertSucceeded (RenderCpm ("HELLO.PAS", "PROGRAM HELLO;\r\nBEGIN\r\nEND.\r\n", pascalFile));
        AssertSucceeded (RenderCpm ("MAIN.FOR",  "C MAIN\r\n      STOP\r\n      END\r\n",   fortranFile));
        AssertSucceeded (RenderCpm ("BIOS.ASM",  "\tORG 100H\r\n",                        assemblyFile));
        AssertSucceeded (RenderCpm ("READ.ME",   "PROGRAM NOTES\r\n",                    plainFile));

        Assert::IsTrue (pascalFile.kind == PreviewContent::Kind::Text);
        Assert::IsTrue (pascalFile.language   == SourceLanguage::Pascal);
        Assert::IsTrue (fortranFile.language  == SourceLanguage::Fortran);
        Assert::IsTrue (assemblyFile.language == SourceLanguage::Z80);
        Assert::IsTrue (plainFile.language    == SourceLanguage::None);
    }


    TEST_METHOD (CpmText_ExpandsTabsToStopsOfEight)
    {
        PreviewContent  preview;



        AssertSucceeded (RenderCpm ("BIOS.ASM", "START:\tLXI\tSP,1\r\n\tRET\r\n", preview));

        Assert::AreEqual ((size_t) 2, preview.lines.size());
        Assert::AreEqual (std::wstring (L"START:  LXI     SP,1"), preview.lines[0]);
        Assert::AreEqual (std::wstring (L"        RET"),          preview.lines[1]);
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
