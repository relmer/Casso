#include "Pch.h"

#include "Debugger/SymbolFileReader.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolFileReaderTests
//
//  The six symbol file formats, detection from content, and an error for
//  a file in none of them. Every read asserts a non-zero count first.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (SymbolFileReaderTests)
    {
    public:

        static std::vector<SymbolFileEntry> ReadOk (const std::string & content, SymbolFileFormat expected)
        {
            std::vector<SymbolFileEntry>  symbols;
            SymbolFileFormat              format = SymbolFileFormat::Unknown;
            std::string                   error;
            HRESULT                       hr     = SymbolFileReader::Read (content, symbols, format, error);



            Assert::AreEqual (S_OK, hr, TextEncoding::NarrowToWide (error).c_str());
            Assert::AreEqual ((int) expected, (int) format);
            Assert::IsTrue   (!symbols.empty(), L"a symbol file yields symbols");
            return symbols;
        }

        static SymbolFileEntry FindEntry (const std::vector<SymbolFileEntry> & symbols, const std::string & name)
        {
            for (const SymbolFileEntry & symbol : symbols)
            {
                if (symbol.name == name)
                {
                    return symbol;
                }
            }

            Assert::Fail ((L"missing " + TextEncoding::NarrowToWide (name)).c_str());
            return {};
        }

        static Word Find (const std::vector<SymbolFileEntry> & symbols, const std::string & name)
        {
            return FindEntry (symbols, name).address;
        }



        TEST_METHOD (CassoDebug_BothSections_OneSymbolEach)
        {
            static constexpr const char * kFile =
                "; by address\n"
                "zebra=$0300\n"
                "mid=$0308\n"
                "ALPHA=$0310\n"
                "\n"
                "; by symbol\n"
                "ALPHA=$0310\n"
                "mid=$0308\n"
                "zebra=$0300\n";

            std::vector<SymbolFileEntry>  symbols = ReadOk (kFile, SymbolFileFormat::CassoDebug);



            Assert::AreEqual ((size_t) 3,    symbols.size(), L"the second section repeats the first");
            Assert::AreEqual ((Word) 0x0300, Find (symbols, "zebra"));
            Assert::AreEqual ((Word) 0x0310, Find (symbols, "ALPHA"));
        }



        //  The file L80 3.43 writes with /Y: a record of 128 bytes, filled with
        //  Ctrl+Z after the text.
        TEST_METHOD (CpmSym_FourPairsToALine)
        {
            std::string  file = "0103 START\t0106 LOOP\t010C DONE\t010D MSG\t\r\n010F BUF\t0111 PUTC\t0112 GETC\t0113 A\t\r\n"
                                "0114 XYZZY\t0115 CRLF\t0116 HEX\t0117 NUM\t\r\n\r\n";



            file.resize (128, (char) 0x1A);

            std::vector<SymbolFileEntry>  symbols = ReadOk (file, SymbolFileFormat::CpmSym);



            Assert::AreEqual ((size_t) 12,   symbols.size());
            Assert::AreEqual ((Word) 0x0103, Find (symbols, "START"));
            Assert::AreEqual ((Word) 0x010D, Find (symbols, "MSG"));
            Assert::AreEqual ((Word) 0x0113, Find (symbols, "A"));
            Assert::AreEqual ((Word) 0x0117, Find (symbols, "NUM"));
            Assert::IsFalse  (FindEntry (symbols, "START").isConstant);
        }



        TEST_METHOD (CpmSym_NamesWithTheMarksAnAssemblerTakes)
        {
            std::vector<SymbolFileEntry>  symbols = ReadOk ("0005 BDOS\t0100 ?EXIT\t0103 @MOVE\n0110 .LOOP\t0112 A$B\n", SymbolFileFormat::CpmSym);



            Assert::AreEqual ((size_t) 5,    symbols.size());
            Assert::AreEqual ((Word) 0x0100, Find (symbols, "?EXIT"));
            Assert::AreEqual ((Word) 0x0103, Find (symbols, "@MOVE"));
            Assert::AreEqual ((Word) 0x0110, Find (symbols, ".LOOP"));
            Assert::AreEqual ((Word) 0x0112, Find (symbols, "A$B"));
        }



        //  A hex dump and a line with a word left over are not symbols.
        TEST_METHOD (CpmSym_OnlyPairs)
        {
            for (const char * pszText : { "0100 3E 5A 32 00\n0105 20 3C 32 00\n", "0100 START 0103\n0106 LOOP 0109\n", "0100 1234 0103 5678\n0106 9ABC 0109 DEF0\n" })
            {
                std::vector<SymbolFileEntry>  symbols;
                SymbolFileFormat              format = SymbolFileFormat::Unknown;
                std::string                   error;
                HRESULT                       hr     = SymbolFileReader::Read (pszText, symbols, format, error);



                Assert::IsTrue (FAILED (hr), TextEncoding::NarrowToWide (pszText).c_str());
                Assert::IsTrue (symbols.empty());
            }
        }



        TEST_METHOD (Cc65Debug_TopLevelSymbolsOnly)
        {
            static constexpr const char * kFile =
                "version\tmajor=2,minor=0\n"
                "file\tid=0,name=\"main.a65\",size=10,mtime=0,mod=0\n"
                "mod\tid=0,name=\"main\",file=0\n"
                "seg\tid=0,name=\"CODE\",start=0x0300,size=4,addrsize=absolute,type=rw\n"
                "sym\tid=0,name=\"start\",addrsize=absolute,scope=0,val=0x0300,seg=0,type=lab\n"
                "sym\tid=1,name=\"start.loop\",addrsize=absolute,scope=1,val=0x0302,seg=0,type=lab\n"
                "sym\tid=2,name=\"limit\",addrsize=absolute,scope=0,val=0x0007,type=equ\n"
                "scope\tid=0,name=\"\",mod=0\n"
                "scope\tid=1,name=\"local\",mod=0,parent=0\n";

            std::vector<SymbolFileEntry>  symbols = ReadOk (kFile, SymbolFileFormat::Cc65Debug);



            Assert::AreEqual ((size_t) 2,    symbols.size(), L"the local label stays out");
            Assert::AreEqual ((Word) 0x0300, Find (symbols, "start"));
            Assert::AreEqual ((Word) 0x0007, Find (symbols, "limit"));
            Assert::IsTrue   (FindEntry (symbols, "limit").isConstant, L"type=equ is a constant");
            Assert::IsFalse  (FindEntry (symbols, "start").isConstant, L"type=lab is an address");
        }



        //  `COUT := $FDED` in ca65 is a label with no segment: an address,
        //  which the disassembly uses, and not a constant.
        TEST_METHOD (Cc65Debug_ALabelWithNoSegmentIsAnAddress)
        {
            static constexpr const char * kFile =
                "version\tmajor=2,minor=0\n"
                "file\tid=0,name=\"main.s\",size=10,mtime=0,mod=0\n"
                "mod\tid=0,name=\"main\",file=0\n"
                "sym\tid=0,name=\"COUT\",addrsize=absolute,scope=0,val=0xFDED,type=lab\n"
                "scope\tid=0,name=\"\",mod=0\n";

            std::vector<SymbolFileEntry>  symbols = ReadOk (kFile, SymbolFileFormat::Cc65Debug);



            Assert::AreEqual ((Word) 0xFDED, Find (symbols, "COUT"));
            Assert::IsFalse  (FindEntry (symbols, "COUT").isConstant);
        }


        TEST_METHOD (CassoDebug_ConstantsSection)
        {
            static constexpr const char * kFile =
                "; by address\n"
                "start=$0300\n"
                "; constants\n"
                "WIDTH=$0028\n"
                "; by symbol\n"
                "later=$0310\n";

            std::vector<SymbolFileEntry>  symbols = ReadOk (kFile, SymbolFileFormat::CassoDebug);



            Assert::AreEqual ((size_t) 3, symbols.size());
            Assert::IsFalse  (FindEntry (symbols, "start").isConstant);
            Assert::IsTrue   (FindEntry (symbols, "WIDTH").isConstant, L"under the constants heading");
            Assert::IsFalse  (FindEntry (symbols, "later").isConstant, L"the next heading ends the section");
        }



        TEST_METHOD (Cc65Debug_ImportsAndCaseDuplicatesStayOut)
        {
            static constexpr const char * kFile =
                "version\tmajor=2,minor=0\n"
                "file\tid=0,name=\"main.a65\",size=10,mtime=0,mod=0\n"
                "mod\tid=0,name=\"main\",file=0\n"
                "seg\tid=0,name=\"CODE\",start=0x0300,size=4,addrsize=absolute,type=rw\n"
                "sym\tid=0,name=\"print\",addrsize=absolute,scope=0,type=imp\n"
                "sym\tid=1,name=\"print\",addrsize=absolute,scope=0,val=0x0310,seg=0,type=lab\n"
                "sym\tid=2,name=\"Loop\",addrsize=absolute,scope=0,val=0x0300,seg=0,type=lab\n"
                "sym\tid=3,name=\"LOOP\",addrsize=absolute,scope=0,val=0x0302,seg=0,type=lab\n"
                "scope\tid=0,name=\"\",mod=0\n";

            std::vector<SymbolFileEntry>  symbols = ReadOk (kFile, SymbolFileFormat::Cc65Debug);



            Assert::AreEqual ((size_t) 2,    symbols.size());
            Assert::AreEqual ((Word) 0x0310, Find (symbols, "print"), L"the import has no value");
            Assert::AreEqual ((Word) 0x0300, Find (symbols, "Loop"));
        }




        TEST_METHOD (Cc65Debug_WrongVersionSaysWhich)
        {
            std::vector<SymbolFileEntry>  symbols;
            SymbolFileFormat              format = SymbolFileFormat::Unknown;
            std::string                   error;
            HRESULT                       hr     = SymbolFileReader::Read ("version\tmajor=3,minor=0\n", symbols, format, error);



            Assert::IsTrue   (FAILED (hr));
            Assert::AreEqual ((int) SymbolFileFormat::Cc65Debug, (int) format);
            Assert::IsTrue   (error.find ("version 3") != std::string::npos);
        }


        TEST_METHOD (AppleWinSym_AddressThenName)
        {
            static constexpr const char * kFile =
                "; IO Map\n"
                "C000 KEYBOARD\n"
                "FDED COUT\r\n"
                "\n"
                "FC58 HOME\n";

            std::vector<SymbolFileEntry>  symbols = ReadOk (kFile, SymbolFileFormat::AppleWinSym);



            Assert::AreEqual ((size_t) 3,    symbols.size());
            Assert::AreEqual ((Word) 0xC000, Find (symbols, "KEYBOARD"));
            Assert::AreEqual ((Word) 0xFDED, Find (symbols, "COUT"));
        }



        //  A file that isn't a symbol file is no symbol file, though a few of
        //  its lines fit a line form: a BASIC listing's "2  REM" passes for an
        //  AppleWin line and "D$ = CHR$ (4)" nearly for a Casso one. A line
        //  form has to fit nearly every line, and a name has to be a symbol's.
        TEST_METHOD (AFileOfSomethingElseIsNoSymbolFile)
        {
            static constexpr const char * kListing =
                "1  REM ======\n"
                "2  REM\n"
                "10 TEXT : HOME : D$ = CHR$ (4)\n"
                "20 SW = PEEK (49248)\n"
                "30 PRINT\n"
                "40 IF SW > 127 THEN PRINT D$;\"PR#3\": GOTO 70\n";
            static constexpr const char * kProse =
                "The quick brown fox\n"
                "C000 is the keyboard\n"
                "jumps over the lazy dog\n";

            Assert::IsTrue (SymbolFileReader::Detect (kListing) == SymbolFileFormat::Unknown, L"a BASIC listing");
            Assert::IsTrue (SymbolFileReader::Detect (kProse)   == SymbolFileFormat::Unknown, L"prose with one address in it");
            Assert::IsTrue (SymbolFileReader::Detect ("C000 KBD\nC010 KBDSTRB\nC050 80STOREOFF\n") == SymbolFileFormat::AppleWinSym,
                            L"Apple's symbols, which can start with a digit");
        }


        //  Not in the sanitized build. The file is large only for the time
        //  limit, and under the sanitizer the time is mostly its overhead.
#ifndef __SANITIZE_ADDRESS__
        //  A large file reads in far less than quadratic time:
        //  duplicates in any case are found with one sort, not a scan per
        //  symbol, and the first of a name is the one taken.
        TEST_METHOD (ALargeFileReadsQuicklyAndTakesTheFirstOfEachName)
        {
            constexpr int  kNames = 40000;

            std::string                   file;
            std::vector<SymbolFileEntry>  symbols;
            ULONGLONG                     start   = 0;
            ULONGLONG                     elapsed = 0;



            file.reserve (kNames * 2 * 16);

            for (int i = 0; i < kNames; i++)
            {
                file += std::format ("{:04X} name{}\n", i & 0xFFFF, i);
            }

            for (int i = 0; i < kNames; i++)
            {
                file += std::format ("{:04X} NAME{}\n", (i + 1) & 0xFFFF, i);
            }

            start   = GetTickCount64();
            symbols = ReadOk (file, SymbolFileFormat::AppleWinSym);
            elapsed = GetTickCount64() - start;

            Assert::AreEqual ((size_t) kNames,  symbols.size(), L"a name in another case is the same name");
            Assert::AreEqual (std::string ("name0"), symbols.front().name, L"in the file's order");
            Assert::AreEqual ((Word) 0x0005, Find (symbols, "name5"), L"the first of a name is taken");
            Assert::IsTrue   (elapsed < 5000, std::format (L"{} ms", elapsed).c_str());
        }
#endif



        TEST_METHOD (ViceLabels_AlAddressDotName)
        {
            static constexpr const char * kFile =
                "al C:0300 .start\n"
                "al 0310 .loop\n"
                "al FDED .cout\n";

            std::vector<SymbolFileEntry>  symbols = ReadOk (kFile, SymbolFileFormat::ViceLabels);



            Assert::AreEqual ((size_t) 3,    symbols.size());
            Assert::AreEqual ((Word) 0x0300, Find (symbols, "start"), L"VICE writes the C: memory space");
            Assert::AreEqual ((Word) 0x0310, Find (symbols, "loop"));
            Assert::AreEqual ((Word) 0xFDED, Find (symbols, "cout"));
        }



        //  ld65 -Ln writes six hex digits and no memory space. Only the
        //  computer's memory space and addresses up to $FFFF are taken.
        TEST_METHOD (ViceLabels_Ld65SixDigitsAndOtherSpaces)
        {
            std::vector<SymbolFileEntry>  ld65  = ReadOk ("al 000300 .start\nal 00FDED .cout\n", SymbolFileFormat::ViceLabels);
            std::vector<SymbolFileEntry>  mixed = ReadOk ("al C:0300 .start\nal 8:0300 .drive\nal 010300 .far\n", SymbolFileFormat::ViceLabels);



            Assert::AreEqual ((size_t) 2,    ld65.size());
            Assert::AreEqual ((Word) 0x0300, Find (ld65, "start"));
            Assert::AreEqual ((Word) 0xFDED, Find (ld65, "cout"));
            Assert::AreEqual ((size_t) 1,    mixed.size());
            Assert::AreEqual ((Word) 0x0300, Find (mixed, "start"));
        }



        //  Merlin Pro 2.23 assembling LABELS.S, captured off the emulated screen.
        //  The layout is recorded in research R-009.
        //
        //  An earlier version of this test carried a `]LOOP` entry, which no
        //  Merlin listing can contain: Merlin lists no `]` variable and no local
        //  label. The reader accepted it, so the test passed while documenting a
        //  format that does not exist.
        TEST_METHOD (MerlinListing_EntriesAfterTheHeading)
        {
            static constexpr const char * kFile =
                "83D7: 00        113  END      BRK              ;table end\n"
                "\n"
                "--End assembly, 984 bytes, Errors: 0\n"
                "\n"
                "Symbol table - alphabetical order:\n"
                "\n"
                "   END     =$83D7      LABTBL  =$8000\n"
                "\n"
                "Symbol table - numerical order:\n"
                "\n"
                "   LABTBL  =$8000      END     =$83D7\n";

            std::vector<SymbolFileEntry>  symbols = ReadOk (kFile, SymbolFileFormat::MerlinListing);



            Assert::AreEqual ((size_t) 2,    symbols.size(), L"the numerical section repeats the alphabetical one");
            Assert::AreEqual ((Word) 0x83D7, Find (symbols, "END"));
            Assert::AreEqual ((Word) 0x8000, Find (symbols, "LABTBL"));
        }





        //  A real listing carries a two-character flag field before the name:
        //  `MD` for a macro definition, `M ` for a label a macro expansion
        //  produced. Rows from Merlin Pro 2.23 assembling MAKE DUMP.S.
        //
        //  THE FLAG MUST NOT BECOME A SYMBOL. It is a bare token sitting exactly
        //  where a name sits, so a reader pairing tokens off has every chance of
        //  binding `MD` to the address that follows it.
        TEST_METHOD (MerlinListing_FlagFieldIsNotASymbol)
        {
            static constexpr const char * kFile =
                "Symbol table - alphabetical order:\n"
                "\n"
                "   CALLMAIN=$0A92      ZPFLAGA =$0AA5   MD MOV     =$8000   MD MOVD    =$8000\n"
                "MD INCD    =$8000   MD DECD    =$8000      AMPER   =$03F5   M  ND      =$09C4\n";

            std::vector<SymbolFileEntry>  symbols = ReadOk (kFile, SymbolFileFormat::MerlinListing);



            //  The names on either side of a flag both survive it.
            Assert::AreEqual ((Word) 0x0A92, Find (symbols, "CALLMAIN"));
            Assert::AreEqual ((Word) 0x0AA5, Find (symbols, "ZPFLAGA"));
            Assert::AreEqual ((Word) 0x03F5, Find (symbols, "AMPER"));

            //  Including the flagged entries themselves, under their own names.
            Assert::AreEqual ((Word) 0x8000, Find (symbols, "MOV"));
            Assert::AreEqual ((Word) 0x8000, Find (symbols, "INCD"));
            Assert::AreEqual ((Word) 0x09C4, Find (symbols, "ND"));

            //  And the flags are not symbols.
            for (const SymbolFileEntry & entry : symbols)
            {
                Assert::AreNotEqual (std::string ("MD"), entry.name, L"MD is a flag, not a symbol");
                Assert::AreNotEqual (std::string ("M"),  entry.name, L"M is a flag, not a symbol");
            }
        }



        TEST_METHOD (Unrecognized_IsAnError)
        {
            std::vector<SymbolFileEntry>  symbols;
            SymbolFileFormat              format = SymbolFileFormat::CassoDebug;
            std::string                   error;
            HRESULT                       hr     = SymbolFileReader::Read ("hello world\nnot a symbol file\n", symbols, format, error);



            Assert::IsTrue   (FAILED (hr));
            Assert::AreEqual ((int) SymbolFileFormat::Unknown, (int) format);
            Assert::IsFalse  (error.empty());
            Assert::IsTrue   (symbols.empty());

            hr = SymbolFileReader::Read ("", symbols, format, error);
            Assert::IsTrue   (FAILED (hr), L"an empty file is not a symbol file");
        }



        TEST_METHOD (CommentMentioningSymbolTable_IsNotAMerlinListing)
        {
            static constexpr const char * kFile =
                "; symbol table for the demo\n"
                "0300 START\n"
                "0308 LOOP\n";

            std::vector<SymbolFileEntry>  symbols = ReadOk (kFile, SymbolFileFormat::AppleWinSym);



            Assert::AreEqual ((Word) 0x0308, Find (symbols, "LOOP"));
        }



        TEST_METHOD (RecognizedFormatWithNoSymbols_GivesAnError)
        {
            std::vector<SymbolFileEntry>  symbols;
            SymbolFileFormat              format = SymbolFileFormat::Unknown;
            std::string                   error;
            HRESULT                       hr     = SymbolFileReader::Read ("Symbol table - alphabetical order:\n", symbols, format, error);



            Assert::IsTrue  (FAILED (hr));
            Assert::IsFalse (error.empty(), L"a recognized file with no symbols says why");
        }
    };
}
