#include "Pch.h"

#include "Debugger/Basic/BusinessBasicRelease.h"
#include "Debugger/Basic/BusinessBasicTokenizer.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicTokenizerTests
//
//  The rules of CRUNCH in Apple's listing of Business BASIC, on lines the
//  tests write. BusinessBasicProgramTests compares a whole program with the
//  bytes the interpreter stored for it.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (BusinessBasicTokenizerTests)
    {
    public:

        using Version = BusinessBasicRelease::Version;


        static void CheckLine (const char * text, std::initializer_list<Byte> stored, Version version = Version::Basic123)
        {
            std::vector<Byte>  body = BusinessBasicTokenizer::TokenizeLine (text, BusinessBasicRelease::Get (version));



            Assert::IsTrue (body == std::vector<Byte> (stored), TextEncoding::Utf8ToWide (text).c_str());
        }


        static std::string GetReason (const char * listing)
        {
            std::vector<Byte>      program;
            ApplesoftListingError  error;
            HRESULT                hr = S_OK;



            hr = BusinessBasicTokenizer::Tokenize (listing, BusinessBasicRelease::Get (Version::Basic123), program, error);
            Assert::IsTrue (FAILED (hr));
            Assert::IsTrue (program.empty());

            return error.reason;
        }


        TEST_METHOD (AWord_IsATokenBetweenSeparators)
        {
            CheckLine ("PRINT A",       { 0xD9, 'A' });
            CheckLine ("print a",       { 0xD9, 'a' });
            CheckLine ("PRINTA",        { 'P', 'R', 'I', 'N', 'T', 'A' });
            CheckLine ("APRINT",        { 'A', 'P', 'R', 'I', 'N', 'T' });
            CheckLine ("A=1:PRINT",     { 'A', '=', '1', ':', 0xD9 });
            CheckLine ("FOR I=1 TO 9",  { 0x81, 'I', '=', '1', 0xFF, 0x81, '9' });
            CheckLine ("FOR I=1TO 9",   { 0x81, 'I', '=', '1', 'T', 'O', '9' });
            CheckLine ("IF A THEN END", { 0xBB, 'A', 0xFF, 0x84, 0x80 });
        }


        TEST_METHOD (AWordEndingInASeparator_NeedsNoneAfterIt)
        {
            CheckLine ("PRINT TAB(2);A",  { 0xD9, 0xFF, 0x80, '2', ')', ';', 'A' });
            CheckLine ("A$=TIME$+B$",     { 'A', '$', '=', 0x9F, '+', 'B', '$' });
            CheckLine ("X=LEN(A$)",       { 'X', '=', 0xFF, 0xC6, 'A', '$', ')' });
            CheckLine ("DEF FN A(X)=X",   { 0xD7, 0xFF, 0x8D, 'A', '(', 'X', ')', '=', 'X' });
            CheckLine ("Y=FNA(2)",        { 'Y', '=', 0xFF, 0x8D, 'A', '(', '2', ')' });
        }


        TEST_METHOD (SpacesAreStoredOnlyInText)
        {
            CheckLine ("A = 6",              { 'A', '=', '6' });
            CheckLine ("PRINT \"A B\" ; C",  { 0xD9, '"', 'A', ' ', 'B', '"', ';', 'C' });
            CheckLine ("REM A B",            { 0xC0, ' ', 'A', ' ', 'B' });
            CheckLine ("DATA A B, PRINT:END", { 0xD4, ' ', 'A', ' ', 'B', ',', ' ', 'P', 'R', 'I', 'N', 'T', ':', 0x80 });
            CheckLine ("DATA \"A:B\",C:END",  { 0xD4, ' ', '"', 'A', ':', 'B', '"', ',', 'C', ':', 0x80 });
            CheckLine ("G O T O 10",         { 0xBA, '1', '0' });
        }


        TEST_METHOD (TheShortForms_AreRemAndPrint)
        {
            CheckLine ("?A",           { 0xD9, 'A' });
            CheckLine ("! PRINT here", { 0xC0, ' ', 'P', 'R', 'I', 'N', 'T', ' ', 'h', 'e', 'r', 'e' });
            CheckLine ("PRINT \"?!\"", { 0xD9, '"', '?', '!', '"' });
        }


        TEST_METHOD (ReleaseOne_EndsAWordAtAPeriodAndAfterData)
        {
            CheckLine ("A.TO=1",     { 'A', '.', 0xFF, 0x81, '=', '1' },                        Version::Basic10);
            CheckLine ("DATAX,TO",   { 0xD4, 'X', ',', 'T', 'O' },                              Version::Basic10);
            CheckLine ("DATA A B:!", { 0xD4, ' ', 'A', ' ', 'B', ':', '!' },                    Version::Basic10);
            CheckLine ("OUTREC=9",   { 'O', 'U', 'T', 'R', 'E', 'C', '=', '9' },                Version::Basic10);
            CheckLine ("X=EXFN.A",   { 'X', '=', 0xA2, 'A' },                                   Version::Basic10);

            for (Version version : { Version::Basic11, Version::Basic12, Version::Basic123, Version::Basic13 })
            {
                CheckLine ("A.TO=1",   { 'A', '.', 'T', 'O', '=', '1' },                        version);
                CheckLine ("DATAX,TO", { 'D', 'A', 'T', 'A', 'X', ',', 0xFF, 0x81 },            version);
                CheckLine ("OUTREC=9", { 0xA4, '=', '9' },                                      version);
                CheckLine ("X=EXFN.A", { 'X', '=', 0xA2, 'A' },                                 version);
            }
        }


        TEST_METHOD (TheShortRemAndBye_AreFrom12)
        {
            for (Version version : { Version::Basic10, Version::Basic11 })
            {
                CheckLine ("! A B", { '!', 'A', 'B' }, version);
                CheckLine ("BYE",   { 'B', 'Y', 'E' }, version);
            }

            for (Version version : { Version::Basic12, Version::Basic123, Version::Basic13 })
            {
                CheckLine ("! A B", { 0xC0, ' ', 'A', ' ', 'B' }, version);
                CheckLine ("BYE",   { 0x8D },                     version);
            }
        }


        TEST_METHOD (AProgram_IsItsLinesInNumberOrder)
        {
            std::vector<Byte>      program;
            ApplesoftListingError  error;
            std::vector<Byte>      stored   = { 0x07, 0x0A, 0x00, 'A', '=', '6', 0x00,
                                                0x06, 0x14, 0x00, 0xD9, 'A', 0x00,
                                                0x00, 0x00, 0x00 };
            HRESULT                hr       = S_OK;



            hr = BusinessBasicTokenizer::Tokenize (" 20   PRINT A\r\n\r\n 10   A=6\r\n", BusinessBasicRelease::Get (Version::Basic123), program, error);
            Assert::IsTrue (SUCCEEDED (hr));
            Assert::IsTrue (program == stored);
        }


        TEST_METHOD (ALineBusinessBasicWouldNotStore_FailsTheListing)
        {
            Assert::AreEqual (std::string ("has no line number, so there is no program line to make of it"),                          GetReason ("10 A=6\nPRINT A\n"));
            Assert::AreEqual (std::string ("is numbered above the highest Business BASIC accepts, which is 63999"),                   GetReason ("64000 A=6\n"));
            Assert::AreEqual (std::string ("has a line number and no statement, which Business BASIC reads as deleting that line"),   GetReason ("10\n"));
            Assert::AreEqual (std::string ("shares its number with another line"),                                                    GetReason ("10 A=6\n10 A=7\n"));
            Assert::AreEqual (std::string ("the listing has no numbered lines"),                                                      GetReason ("\n  \n"));
            Assert::AreEqual (std::string ("is too long for a Business BASIC line once tokenized"),                                  GetReason (("10 REM" + std::string (260, 'X') + "\n").c_str()));
        }
    };
}
