#include "Pch.h"

#include "Debugger/Channel/McpConsoleLog.h"

#include "CppUnitTest.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  McpConsoleLogTests
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (McpConsoleLogTests)
    {
    public:
        using Lines = std::vector<std::string>;



        static void Append (Lines & all, const Lines & more)
        {
            all.insert (all.end(), more.begin(), more.end());
        }



        //  A call is its tool and arguments under the client's name, then each
        //  line it ran after an MCP prompt, with the line's output indented.
        TEST_METHOD (ACallIsLoggedWithItsLinesAndOutput)
        {
            McpConsoleLog  log;
            Lines          lines;



            Append (lines, log.AddCall ("MCP client", "set_registers", R"({"a":"41","pc":"3A00"})"));
            Append (lines, log.AddLine ("R A 41", {}));
            Append (lines, log.AddLine ("R PC 3A00", { "A=41 PC=3A00" }));

            Assert::AreEqual ((size_t) 4, lines.size());
            Assert::AreEqual (std::string (R"([MCP client] set_registers {"a":"41","pc":"3A00"})"), lines[0]);
            Assert::AreEqual (std::string ("MCP> R A 41"),                                         lines[1]);
            Assert::AreEqual (std::string ("MCP> R PC 3A00"),                                      lines[2]);
            Assert::AreEqual (std::string ("        A=41 PC=3A00"),                                lines[3]);
        }



        //  A long output is cut off with a count of the lines left out.
        TEST_METHOD (ALongOutputIsCutOff)
        {
            McpConsoleLog  log;
            Lines          output (McpConsoleLog::kMaxOutputLines + 5, "x");
            Lines          lines;



            (void) log.AddCall ("MCP client", "read_memory", "{}");
            lines = log.AddLine ("D 300,400", output);

            Assert::AreEqual (McpConsoleLog::kMaxOutputLines + 2, lines.size());
            Assert::AreEqual (std::string ("        (5 more lines)"), lines.back());
        }



        //  A call the same as the one before it, lines and output included,
        //  isn't logged again; the count appears once a different call does.
        TEST_METHOD (ARepeatedCallIsCounted)
        {
            McpConsoleLog  log;
            Lines          lines;



            for (int i = 0; i < 3; i++)
            {
                Append (lines, log.AddCall ("MCP client", "read_memory", R"({"address":"300"})"));
                Append (lines, log.AddLine ("D 300", { "0300: 00" }));
            }

            Assert::AreEqual ((size_t) 3, lines.size(), L"the first call only");

            lines = log.AddCall ("MCP client", "registers", "{}");
            Assert::AreEqual ((size_t) 2, lines.size());
            Assert::AreEqual (std::string ("    Repeated 2 more times."), lines[0]);
            Assert::AreEqual (std::string ("[MCP client] registers {}"),  lines[1]);
        }



        //  A call that starts the same as the one before it but whose output
        //  differs is logged in full, after the count of those that matched.
        TEST_METHOD (ARepeatWhoseOutputChangesIsLogged)
        {
            McpConsoleLog  log;
            Lines          lines;



            (void) log.AddCall ("MCP client", "read_memory", R"({"address":"300"})");
            (void) log.AddLine ("D 300", { "0300: 00" });
            (void) log.AddCall ("MCP client", "read_memory", R"({"address":"300"})");
            (void) log.AddLine ("D 300", { "0300: 00" });

            Append (lines, log.AddCall ("MCP client", "read_memory", R"({"address":"300"})"));
            Assert::IsTrue (lines.empty(), L"nothing until its output differs");

            Append (lines, log.AddLine ("D 300", { "0300: 01" }));
            Assert::AreEqual ((size_t) 4, lines.size());
            Assert::AreEqual (std::string ("    Repeated 1 more time."),                     lines[0]);
            Assert::AreEqual (std::string (R"([MCP client] read_memory {"address":"300"})"), lines[1]);
            Assert::AreEqual (std::string ("        0300: 01"),                              lines[3]);
        }



        //  A call with no lines, such as a wait, repeats as any other does.
        TEST_METHOD (ACallWithNoLinesRepeats)
        {
            McpConsoleLog  log;
            Lines          lines;



            Append (lines, log.AddCall ("MCP client", "wait", R"({"seconds":1})"));
            Append (lines, log.AddCall ("MCP client", "wait", R"({"seconds":1})"));
            Append (lines, log.AddCall ("MCP client", "wait", R"({"seconds":2})"));

            Assert::AreEqual ((size_t) 3, lines.size());
            Assert::AreEqual (std::string ("    Repeated 1 more time."), lines[1]);
        }
    };
}
