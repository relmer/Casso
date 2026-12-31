#include "Pch.h"

#include "Cli/CliOutput.h"
#include "Cli/IErrorConsole.h"
#include "Cli/MessageColorizer.h"
#include "Cli/MessageColorScope.h"

#include "CppUnitTest.h"




using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace MessageColorTests
{
    using Color = CommandLineOptions::MessageColor;

    static constexpr DWORD  s_kPlainMode    = ENABLE_PROCESSED_OUTPUT;
    static constexpr DWORD  s_kSequenceMode = ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING;





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  MockErrorConsole
    //
    ////////////////////////////////////////////////////////////////////////////////

    class MockErrorConsole : public IErrorConsole
    {
    public:
        bool TryGetMode (DWORD & outMode) override
        {
            outMode = isTerminal ? mode : 0;

            return isTerminal;
        }

        bool TrySetMode (DWORD newMode) override
        {
            modesSet.push_back (newMode);

            if (canSetMode)
            {
                mode = newMode;
            }

            return canSetMode;
        }

        bool                isTerminal = true;
        bool                canSetMode = true;
        DWORD               mode       = s_kPlainMode;
        std::vector<DWORD>  modesSet;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  CapturedErrors
    //
    //  The text written to std::cerr, in memory.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class CapturedErrors
    {
    public:
        CapturedErrors() : m_saved (std::cerr.rdbuf (m_text.rdbuf())) {}
        ~CapturedErrors() { std::cerr.rdbuf (m_saved); }

        CapturedErrors             (const CapturedErrors &) = delete;
        CapturedErrors & operator= (const CapturedErrors &) = delete;

        std::string  GetText() const { return m_text.str(); }

    private:
        std::ostringstream    m_text;
        std::streambuf      * m_saved = nullptr;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  MessageColorScopeTests
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (MessageColorScopeTests)
    {
    public:
        TEST_METHOD (AutoIsOnInATerminal_AndTheModeIsRestored)
        {
            MockErrorConsole  console;



            {
                MessageColorScope  scope (Color::Auto, console);

                Assert::IsTrue   (MessageColorScope::IsColorOn());
                Assert::AreEqual (s_kSequenceMode, console.mode);
            }

            Assert::IsFalse  (MessageColorScope::IsColorOn());
            Assert::AreEqual (s_kPlainMode, console.mode);
        }

        TEST_METHOD (AutoIsOffInAFileOrPipe)
        {
            MockErrorConsole  console;



            console.isTerminal = false;

            MessageColorScope  scope (Color::Auto, console);

            Assert::IsFalse (MessageColorScope::IsColorOn());
            Assert::IsTrue  (console.modesSet.empty());
        }

        TEST_METHOD (AutoIsOffInATerminalWithoutEscapeSequences)
        {
            MockErrorConsole  console;



            console.canSetMode = false;

            {
                MessageColorScope  scope (Color::Auto, console);

                Assert::IsFalse (MessageColorScope::IsColorOn());
            }

            Assert::AreEqual ((size_t) 1, console.modesSet.size(), L"A mode that was not set is not restored");
        }

        TEST_METHOD (OnIsOnInAFileOrPipe)
        {
            MockErrorConsole  console;



            console.isTerminal = false;

            MessageColorScope  scope (Color::On, console);

            Assert::IsTrue (MessageColorScope::IsColorOn());
            Assert::IsTrue (console.modesSet.empty());
        }

        TEST_METHOD (OffIsOffInATerminal)
        {
            MockErrorConsole   console;
            MessageColorScope  scope (Color::Off, console);



            Assert::IsFalse (MessageColorScope::IsColorOn());
            Assert::IsTrue  (console.modesSet.empty());
        }

        TEST_METHOD (AModeWithEscapeSequencesIsNotSetAgain)
        {
            MockErrorConsole  console;



            console.mode = s_kSequenceMode;

            {
                MessageColorScope  scope (Color::Auto, console);

                Assert::IsTrue (MessageColorScope::IsColorOn());
            }

            Assert::IsTrue (console.modesSet.empty());
        }

        TEST_METHOD (PrintMessageHasColorOnlyInAScopeWithColor)
        {
            CapturedErrors    errors;
            MockErrorConsole  console;



            console.isTerminal = false;

            CliOutput::PrintMessage ("Error: one\n");

            {
                MessageColorScope  scope (Color::Auto, console);

                CliOutput::PrintMessage ("Error: two\n");
            }

            {
                MessageColorScope  scope (Color::On, console);

                CliOutput::PrintMessage ("Error: three\n");
            }

            CliOutput::PrintMessage ("Error: four\n");

            Assert::AreEqual (std::string ("Error: one\nError: two\n\x1b[97m\x1b[91mError:\x1b[97m three\x1b[0m\nError: four\n"), errors.GetText());
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  MessageColorizerTests
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (MessageColorizerTests)
    {
    public:
        static void Check (const char * text, const char * expected)
        {
            Assert::AreEqual (std::string (expected), MessageColorizer::Colorize (text));
        }

        TEST_METHOD (TheSeverityHasTheColorOfCc65)
        {
            Check ("a.s:3:5: error: Bad\n",   "\x1b[97ma.s:3:5: \x1b[91merror:\x1b[97m Bad\x1b[0m\n");
            Check ("a.s:3: warning: Odd\n",   "\x1b[97ma.s:3: \x1b[93mwarning:\x1b[97m Odd\x1b[0m\n");
            Check ("a.s:3:5: note: Here\n",   "\x1b[97ma.s:3:5: \x1b[36mnote:\x1b[97m Here\x1b[0m\n");
            Check ("Error: Bad\n",            "\x1b[97m\x1b[91mError:\x1b[97m Bad\x1b[0m\n");
            Check ("Warning: Odd\n",          "\x1b[97m\x1b[93mWarning:\x1b[97m Odd\x1b[0m\n");
        }

        TEST_METHOD (ANameInQuotesIsGreen)
        {
            Check ("Error: \"x\" and \"y\" clash\n", "\x1b[97m\x1b[91mError:\x1b[97m \"\x1b[92mx\x1b[97m\" and \"\x1b[92my\x1b[97m\" clash\x1b[0m\n");
            Check ("Error: \"x\n",                   "\x1b[97m\x1b[91mError:\x1b[97m \"x\x1b[0m\n");
        }

        TEST_METHOD (TheLinesUnderAnErrorAreWhite)
        {
            Check ("Error: Bad\n       In \"m.o\"\n", "\x1b[97m\x1b[91mError:\x1b[97m Bad\x1b[0m\n\x1b[97m       In \"\x1b[92mm.o\x1b[97m\"\x1b[0m\n");
        }

        TEST_METHOD (TheFirstLabelIsTheSeverity)
        {
            Check ("C:\\s\\a.s:1:2: warning: b:3: error: c", "\x1b[97mC:\\s\\a.s:1:2: \x1b[93mwarning:\x1b[97m b:3: error: c\x1b[0m");
            Check ("Error: a:3: note: b",                    "\x1b[97m\x1b[91mError:\x1b[97m a:3: note: b\x1b[0m");
        }

        TEST_METHOD (OtherTextIsNotChanged)
        {
            const char *  text = "Link successful\n  Output:  a.out\n\nAssembly failed with 1 error\nin: error: x\n: error: x";



            Check (text, text);
            Check ("", "");
        }
    };
}
