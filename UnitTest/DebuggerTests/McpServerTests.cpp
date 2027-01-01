#include "Pch.h"

#include "Cli/CommandLineQuoting.h"
#include "Cli/ICassoLauncher.h"
#include "FakeHostPathResolver.h"
#include "Cli/McpMode.h"
#include "Cli/McpServer.h"
#include "Cli/McpTools.h"
#include "Config/TemporaryLaunchCheck.h"
#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Core/TextEncoding.h"
#include "Debugger/Channel/ChannelProtocol.h"
#include "Debugger/Channel/IInstanceDirectory.h"

#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  McpServerTests
//
//  `CassoCli mcp` against a scripted Casso: the protocol's messages, and the
//  tools' command lines, replies, runs and pauses.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  FakeCasso
    //
    //  One Casso's side of the channel: hello, a reply to each command, a stop
    //  after each run unless `isRunEndless`, and a stop for a pause. EXIT ends
    //  the process.
    //
    ////////////////////////////////////////////////////////////////////////////////

    struct FakeCasso
    {
        std::vector<std::string>  lines;
        std::vector<std::string>  types;
        bool                      isRunEndless = false;
        bool                      isPaused     = false;
        bool                      isRunning    = true;
        std::string               failing;
        std::string               failingDetail = "No.";
        int                       pasteLeft     = 0;    // characters a PASTE status reports, less one each time
        std::vector<std::string>  calls;                // each mcpCall's tool and arguments
        std::vector<std::string>  unlogged;             // the lines sent with "log":false
        std::string               traceData;            // the data of each reply to HISTORY, as JSON
    };



    class FakeCassoClient : public IChannelClient
    {
    public:
        explicit FakeCassoClient (FakeCasso & casso) : m_casso (casso) {}

        bool WriteLine (const std::string & line) override
        {
            JsonValue       request;
            JsonParseError  error;
            HRESULT         hr      = JsonParser::Parse (line, request, error);
            std::string     type;
            std::string     text;
            int             id      = 0;



            Assert::IsTrue (SUCCEEDED (hr), TextEncoding::NarrowToWide (line).c_str());
            Assert::IsTrue (line.find ('\n') == std::string::npos, L"one record a line");

            (void) request.HasString ("type", type);
            (void) request.HasInt ("id", id);
            m_casso.types.push_back (type);

            if (type == "hello")
            {
                m_incoming.push_back (std::format (R"({{"type":"hello","id":{},"protocol":1,"state":"{}"}})", id, m_casso.isPaused ? "paused" : "running"));
                return true;
            }

            if (type == "pause")
            {
                m_incoming.push_back (std::format (R"({{"type":"reply","id":{},"status":"ok","text":[]}})", id));
                m_incoming.push_back (R"({"type":"stopped","reason":"pause","pc":768})");
                return true;
            }

            if (type == "mcpCall")
            {
                const JsonValue  * arguments = nullptr;
                std::string        tool;

                (void) request.HasString ("tool", tool);
                m_casso.calls.push_back (tool + " " + (request.HasObject ("arguments", arguments) ? JsonWriter::Write (*arguments) : std::string()));
                m_incoming.push_back (std::format (R"({{"type":"reply","id":{},"status":"ok","text":[]}})", id));
                return true;
            }

            (void) request.HasString ("line", text);
            m_casso.lines.push_back (text);

            bool  isLogged = true;

            if (request.HasBool ("log", isLogged) && !isLogged)
            {
                m_casso.unlogged.push_back (text);
            }

            if (text == "PASTE")
            {
                m_incoming.push_back (std::format (R"({{"type":"reply","id":{},"status":"ok","text":["{} characters left to type."],"data":{{"kind":"message"}}}})", id, m_casso.pasteLeft));
                m_casso.pasteLeft = (std::max) (0, m_casso.pasteLeft - 1);
            }
            else if (text.starts_with ("HISTORY") && !m_casso.traceData.empty())
            {
                m_incoming.push_back (std::format (R"({{"type":"reply","id":{},"status":"ok","text":["a line","a line"],"data":{}}})", id, m_casso.traceData));
            }
            else if (text == m_casso.failing)
            {
                m_incoming.push_back (std::format (R"({{"type":"reply","id":{},"status":"error","command":"x","text":[],"error":{{"label":"invalid arguments","detail":"{}"}}}})", id, m_casso.failingDetail));
            }
            else if (text == "G" || text.starts_with ("G ") || text.starts_with ("T ") || text.starts_with ("P "))
            {
                m_incoming.push_back (std::format (R"({{"type":"reply","id":{},"status":"ok","text":[],"running":true}})", id));

                if (!m_casso.isRunEndless)
                {
                    m_incoming.push_back (std::format (R"({{"type":"stopped","reason":"breakpoint","pc":4660,"causeId":{}}})", id));
                }
            }
            else
            {
                std::string  echo;

                for (char ch : text)
                {
                    if (ch == '"' || ch == '\\')
                    {
                        echo += '\\';
                    }

                    echo += ch;
                }

                m_incoming.push_back (std::format (R"({{"type":"reply","id":{},"status":"ok","text":["ran {}"],"data":{{"kind":"message"}}}})", id, echo));
            }

            if (text.starts_with ("EXIT"))
            {
                m_casso.isRunning = text == m_casso.failing;
            }

            return true;
        }

        bool ReadLine (std::string & line, DWORD) override
        {
            if (m_incoming.empty())
            {
                return false;
            }

            line = m_incoming.front();
            m_incoming.pop_front();
            return true;
        }

        bool IsClosed() const override { return false; }

    private:
        FakeCasso               & m_casso;
        std::deque<std::string>   m_incoming;
    };



    class FakeDirectory : public IInstanceDirectory
    {
    public:
        std::vector<uint32_t>  ListProcessIds() override
        {
            std::vector<uint32_t>  ids;



            for (const auto & [id, casso] : instances)
            {
                if (casso.isRunning && !unlisted.contains (id))
                {
                    ids.push_back (id);
                }
            }

            return ids;
        }

        std::unique_ptr<IChannelClient>  Connect (uint32_t processId) override
        {
            auto  found = instances.find (processId);



            return (found == instances.end()) ? nullptr : std::make_unique<FakeCassoClient> (found->second);
        }

        std::map<uint32_t, FakeCasso>  instances;
        std::set<uint32_t>             unlisted;   // running with no channel open yet
    };



    class FakeLauncher : public ICassoLauncher
    {
    public:
        explicit FakeLauncher (FakeDirectory & directory) : m_directory (directory) {}

        uint32_t  Launch (const std::wstring & arguments, std::string &) override
        {
            launched = arguments;
            m_directory.instances[nextId];
            return nextId;
        }

        bool  IsRunning (uint32_t processId) override
        {
            return m_directory.instances.contains (processId) && m_directory.instances[processId].isRunning;
        }

        void  Wait (DWORD milliseconds) override { waitedMs += milliseconds; }

        std::string  GetOpenDialog (uint32_t) override { return dialog; }

        std::string  FindTemporaryProblem (const TemporaryLaunchRequest & request) override
        {
            checked.push_back (request.machine + "|" + request.disk1 + "|" + request.disk2);
            return problem;
        }

        std::wstring              launched;
        std::string               dialog;
        std::string               problem;
        std::vector<std::string>  checked;
        uint32_t                  nextId   = 4242;
        DWORD                     waitedMs = 0;

    private:
        FakeDirectory  & m_directory;
    };





    TEST_CLASS (McpServerTests)
    {
    public:

        struct Rig
        {
            FakeDirectory  directory;
            FakeLauncher   launcher { directory };
            McpTools       tools    { directory, launcher };
            McpServer      server   { tools };
            int            nextId   = 1;

            JsonValue  Send (const std::string & method, const std::string & params)
            {
                std::string     line     = std::format (R"({{"jsonrpc":"2.0","id":{},"method":"{}","params":{}}})", nextId++, method, params);
                std::string     response = server.HandleLine (line);
                JsonValue       value;
                JsonParseError  error;
                HRESULT         hr       = JsonParser::Parse (response, value, error);



                Assert::IsTrue (SUCCEEDED (hr), TextEncoding::NarrowToWide (response).c_str());
                Assert::IsTrue (response.find ('\n') == std::string::npos, L"one message a line");
                return value;
            }

            JsonValue  Call (const std::string & tool, const std::string & arguments = "{}")
            {
                JsonValue          response = Send ("tools/call", std::format (R"({{"name":"{}","arguments":{}}})", tool, arguments));
                const JsonValue  * result   = nullptr;



                Assert::IsTrue (response.HasObject ("result", result), L"a result");
                return *result;
            }
        };


        static std::string GetText (const JsonValue & result)
        {
            const JsonValue  * content = nullptr;
            std::string        text;
            std::string        each;



            Assert::IsTrue (result.HasArray ("content", content));

            for (size_t i = 0; i < content->GetArraySize(); i++)
            {
                text += content->GetArrayElement (i).HasString ("text", each) ? each + "\n" : std::string();
            }

            return text;
        }


        static bool IsError (const JsonValue & result)
        {
            bool  isError = false;



            (void) result.HasBool ("isError", isError);
            return isError;
        }



        TEST_METHOD (InitializeAnswersWithAVersionItKnows)
        {
            Rig                rig;
            JsonValue          response = rig.Send ("initialize", R"({"protocolVersion":"2025-03-26","capabilities":{}})");
            const JsonValue  * result   = nullptr;
            const JsonValue  * caps     = nullptr;
            const JsonValue  * tools    = nullptr;
            std::string        version;



            Assert::IsTrue   (response.HasObject ("result", result));
            Assert::IsTrue   (result->HasString ("protocolVersion", version));
            Assert::AreEqual (std::string ("2025-03-26"), version, L"the client's version, which the server supports");
            Assert::IsTrue   (result->HasObject ("capabilities", caps) && caps->HasObject ("tools", tools));

            response = rig.Send ("initialize", R"({"protocolVersion":"2099-01-01"})");
            Assert::IsTrue   (response.HasObject ("result", result) && result->HasString ("protocolVersion", version));
            Assert::AreEqual (std::string (McpServer::kProtocolVersion), version, L"the server's latest for one it doesn't support");
        }



        TEST_METHOD (ANotificationGetsNoResponseAndErrorsHaveTheirCodes)
        {
            Rig                rig;
            JsonValue          response;
            const JsonValue  * error    = nullptr;
            int                code     = 0;



            Assert::AreEqual (std::string(), rig.server.HandleLine (R"({"jsonrpc":"2.0","method":"notifications/initialized"})"));

            response = rig.Send ("frob", "{}");
            Assert::IsTrue   (response.HasObject ("error", error) && error->HasInt ("code", code));
            Assert::AreEqual (McpServer::kMethodNotFound, code);

            response = rig.Send ("tools/call", R"({"name":"frob"})");
            Assert::IsTrue   (response.HasObject ("error", error) && error->HasInt ("code", code));
            Assert::AreEqual (McpServer::kInvalidParams, code);

            Assert::IsTrue (rig.server.HandleLine ("not json").find ("-32700") != std::string::npos);
        }



        TEST_METHOD (EveryToolHasADescriptionAndAnObjectSchema)
        {
            Rig                rig;
            JsonValue          response = rig.Send ("tools/list", "{}");
            const JsonValue  * result   = nullptr;
            const JsonValue  * tools    = nullptr;



            if (!response.HasObject ("result", result) || !result->HasArray ("tools", tools) || tools == nullptr)
            {
                Assert::Fail (L"tools/list has a result with tools");
                return;
            }

            Assert::IsTrue (tools->GetArraySize() > 20);

            for (size_t i = 0; i < tools->GetArraySize(); i++)
            {
                const JsonValue  & tool   = tools->GetArrayElement (i);
                const JsonValue  * schema = nullptr;
                std::string        name;
                std::string        text;



                Assert::IsTrue   (tool.HasString ("name", name) && tool.HasString ("description", text) && !text.empty());
                Assert::IsTrue   (tool.HasObject ("inputSchema", schema) && schema->HasString ("type", text), TextEncoding::NarrowToWide (name).c_str());
                Assert::AreEqual (std::string ("object"), text);
            }
        }



        TEST_METHOD (ACommandIsSentAndItsReplyReturned)
        {
            Rig                rig;
            JsonValue          result;
            const JsonValue  * structured = nullptr;
            const JsonValue  * lines      = nullptr;



            rig.directory.instances[100];

            result = rig.Call ("command", R"({"line":"R"})");
            Assert::IsFalse  (IsError (result));
            Assert::AreEqual (std::string ("ran R\n"), GetText (result));
            Assert::IsTrue   (result.HasObject ("structuredContent", structured));
            Assert::AreEqual (std::string ("R"), rig.directory.instances[100].lines.back());

            //  Claude Code displays only the structured content, so the
            //  reply's text is there too and HELP isn't empty.
            Assert::IsTrue   (structured->HasArray ("text", lines) && lines->GetArraySize() == 1, L"the reply's text in the structured content");
            Assert::AreEqual (std::string ("ran R"), lines->GetArrayElement (0).GetString());

            rig.directory.instances[100].failing = "BP FROB";
            result = rig.Call ("set_breakpoint", R"({"location":"FROB"})");
            Assert::IsTrue (IsError (result), L"a command that failed");
            Assert::IsTrue (GetText (result).find ("invalid arguments: No.") != std::string::npos);
            Assert::IsTrue (GetText (result).find ("--allow-path") == std::string::npos);

            //  A file outside the allowed folders gets how to allow its folder.
            rig.directory.instances[100].failing       = "BLOAD x.bin 300";
            rig.directory.instances[100].failingDetail = "x.bin is outside the allowed folders.";
            result = rig.Call ("command", R"({"line":"BLOAD x.bin 300"})");
            Assert::IsTrue (IsError (result));
            Assert::IsTrue (GetText (result).find ("--allow-path") != std::string::npos, TextEncoding::NarrowToWide (GetText (result)).c_str());
        }



        //  The entries are fields in the structured content, and the text is
        //  one line with the index to go on from.
        TEST_METHOD (TraceReturnsEntriesAsFieldsAndTheNextIndex)
        {
            Rig                rig;
            FakeCasso        & casso      = rig.directory.instances[100];
            JsonValue          result;
            const JsonValue  * structured = nullptr;
            const JsonValue  * data       = nullptr;
            const JsonValue  * entries    = nullptr;
            int                next       = 0;



            casso.traceData = R"({"kind":"trace","on":true,"total":900,"first":100,"next":102,"historyStart":null,"entries":[{"cycles":7},{"cycles":9}]})";
            result          = rig.Call ("trace", R"({"first":100,"count":2})");

            Assert::IsFalse  (IsError (result));
            Assert::AreEqual (std::string ("HISTORY AT 100 2"), casso.lines.back());
            Assert::AreEqual (std::string ("Entries 100 to 101 of 900. For the ones after them, pass first 102.\n"), GetText (result));
            Assert::IsTrue   (result.HasObject ("structuredContent", structured) && structured->HasObject ("data", data));
            _Analysis_assume_ (data != nullptr);
            Assert::IsTrue   (data->HasArray ("entries", entries) && entries->GetArraySize() == 2);
            Assert::IsTrue   (data->HasInt ("next", next));
            Assert::AreEqual (102, next);

            casso.traceData = R"({"kind":"trace","on":true,"total":102,"first":100,"next":null,"entries":[{"cycles":7},{"cycles":9}]})";
            Assert::AreEqual (std::string ("Entries 100 to 101 of 102. The last one is the newest.\n"), GetText (rig.Call ("trace")));

            casso.traceData = R"({"kind":"trace","on":true,"total":102,"first":102,"next":null,"entries":[]})";
            Assert::AreEqual (std::string ("No entries there. The trace has 102, the newest at index 101.\n"), GetText (rig.Call ("trace", R"({"first":500})")));

            casso.traceData = R"({"kind":"trace","on":false,"total":0,"first":0,"next":null,"entries":[]})";
            Assert::AreEqual (std::string ("The trace is empty. Call command with the line HISTORY ON to start one.\n"), GetText (rig.Call ("trace")));
        }



        TEST_METHOD (TraceStartsAtAnIndexACycleOrTheNewest)
        {
            Rig          rig;
            FakeCasso  & casso = rig.directory.instances[100];



            (void) rig.Call ("trace");
            Assert::AreEqual (std::string ("HISTORY LAST 50"), casso.lines.back(), L"the newest by default");

            (void) rig.Call ("trace", R"({"count":100000})");
            Assert::AreEqual (std::string ("HISTORY LAST 500"), casso.lines.back(), L"at most 500 a call");

            (void) rig.Call ("trace", R"({"first":0,"count":10})");
            Assert::AreEqual (std::string ("HISTORY AT 0 10"), casso.lines.back(), L"the oldest");

            (void) rig.Call ("trace", R"({"from_cycle":5000000000,"count":10})");
            Assert::AreEqual (std::string ("HISTORY 5000000000 10"), casso.lines.back(), L"a cycle past 32 bits");

            Assert::IsTrue (IsError (rig.Call ("trace", R"({"first":0,"from_cycle":0})")));
            Assert::IsTrue (IsError (rig.Call ("trace", R"({"first":-1})")));
            Assert::IsTrue (IsError (rig.Call ("trace", R"({"from_cycle":1.5})")));
        }



        TEST_METHOD (ToolsBuildTheirCommandLines)
        {
            Rig                          rig;
            std::vector<std::string>   & lines = rig.directory.instances[100].lines;



            (void) rig.Call ("read_memory",      R"({"address":"300","length":32})");
            (void) rig.Call ("write_memory",     R"({"address":"300","bytes":[169,65,96]})");
            (void) rig.Call ("set_breakpoint",   R"({"location":"FDED","condition":"A == 41"})");
            (void) rig.Call ("clear_breakpoint", R"({"all":true})");
            (void) rig.Call ("reset",            R"({"kind":"power"})");
            (void) rig.Call ("insert_disk",      R"({"path":"C:\\d\\game.dsk","drive":2})");
            (void) rig.Call ("type_text",        R"({"text":"10 PRINT \"HI\"\n","wait":false})");
            (void) rig.Call ("press_keys",       R"({"keys":["A","Return","Ctrl+C","Ctrl+Reset","Escape"]})");

            Assert::AreEqual (std::string ("D 300,20"),                   lines.at (0));
            Assert::AreEqual (std::string ("MEB 300 A9 41 60"),           lines.at (1));
            Assert::AreEqual (std::string ("BP FDED IF A == 41"),         lines.at (2));
            Assert::AreEqual (std::string ("BPC *"),                      lines.at (3));
            Assert::AreEqual (std::string ("RESET POWER"),                lines.at (4));
            Assert::AreEqual (std::string ("DISK INSERT D2 \"C:\\d\\game.dsk\""), lines.at (5));
            Assert::AreEqual (std::string ("PASTE \"10 PRINT \\\"HI\\\"\\n\""), lines.at (6));
            Assert::AreEqual (std::string ("KEY C1 8D 83"),               lines.at (7), L"the keys before Ctrl+Reset");
            Assert::AreEqual (std::string ("RESET SOFT"),                 lines.at (8));
            Assert::AreEqual (std::string ("KEY 9B"),                     lines.at (9));

            (void) rig.Call ("eject_disk", R"({"drive":4})");
            Assert::AreEqual (std::string ("DISK EJECT D4"),              lines.at (10));
        }


        TEST_METHOD (PascalToolsBuildTheirCommandLines)
        {
            Rig                          rig;
            std::vector<std::string>   & lines    = rig.directory.instances[100].lines;
            std::vector<std::string>     expected = { "PASCAL", "PASCAL SEGMENTS", "PASCAL REGISTERS", "PASCAL STACK", "PASCAL VARIABLES", "PASCAL VARIABLES 2", "PASCAL PCODE",
                                                      "PASCAL PCODE 1 3", "PASCAL DECOMPILE 0 2", "PASCAL LABEL", "PASCAL STEP line", "P 1", "T 2",
                                                      "BP PASCAL LOOPS.LST:14 IF TOTAL > 3" };



            (void) rig.Call ("pascal",         "{}");
            (void) rig.Call ("pascal",         R"({"show":"segments"})");
            (void) rig.Call ("pascal",         R"({"show":"registers"})");
            (void) rig.Call ("pascal",         R"({"show":"stack"})");
            (void) rig.Call ("pascal",         R"({"show":"variables"})");
            (void) rig.Call ("pascal",         R"({"show":"variables","frame":2})");
            (void) rig.Call ("pascal",         R"({"show":"pcode"})");
            (void) rig.Call ("pascal",         R"({"show":"pcode","segment":1,"procedure":3})");
            (void) rig.Call ("pascal",         R"({"show":"decompile","segment":0,"procedure":2})");
            (void) rig.Call ("pascal",         R"({"show":"labels"})");
            (void) rig.Call ("step",           R"({"kind":"over","unit":"line"})");
            (void) rig.Call ("step",           R"({"count":2})");
            (void) rig.Call ("set_breakpoint", R"({"location":"PASCAL LOOPS.LST:14","condition":"TOTAL > 3"})");

            Assert::AreEqual (expected.size(), lines.size());

            for (size_t i = 0; i < expected.size(); i++)
            {
                Assert::AreEqual (expected[i], lines[i]);
            }

            Assert::IsTrue   (IsError (rig.Call ("pascal", R"({"show":"source"})")));
            Assert::IsTrue   (IsError (rig.Call ("pascal", R"({"show":"pcode","segment":1})")));
            Assert::IsTrue   (IsError (rig.Call ("step",   R"({"unit":"statement"})")));
            Assert::AreEqual (expected.size(), lines.size(), L"a wrong argument doesn't run a line");
        }


        //  A count of 10 is 0A, which a parser cannot read as the A register,
        //  and a breakpoint's id is decimal, as BPC reads it.
        TEST_METHOD (ACountOrAnIdIsNeverABareLetter)
        {
            Rig                          rig;
            std::vector<std::string>   & lines = rig.directory.instances[100].lines;



            (void) rig.Call ("step",             R"({"count":10})");
            (void) rig.Call ("read_memory",      R"({"address":"300","length":10})");
            (void) rig.Call ("disassemble",      R"({"address":"300","length":175})");
            (void) rig.Call ("clear_breakpoint", R"({"id":16})");
            (void) rig.Call ("write_memory",     R"({"address":"300","bytes":[1,"2",300]})");

            Assert::AreEqual (std::string ("T 0A"),      lines.at (0));
            Assert::AreEqual (std::string ("D 300,0A"),  lines.at (1));
            Assert::AreEqual (std::string ("U 300,0AF"), lines.at (2));
            Assert::AreEqual (std::string ("BPC 16"),    lines.at (3));
            Assert::AreEqual ((size_t) 4, lines.size(), L"bytes that are not 0 to 255 run no line");
        }



        //  A bare U continues from the last listing, so disassemble with no
        //  address lists from the PC.
        TEST_METHOD (DisassembleWithoutAnAddressListsFromThePc)
        {
            Rig                          rig;
            std::vector<std::string>   & lines = rig.directory.instances[100].lines;



            (void) rig.Call ("disassemble", "{}");
            (void) rig.Call ("disassemble", R"({"length":16})");
            (void) rig.Call ("disassemble", R"({"address":"0300","length":16})");

            Assert::AreEqual ((size_t) 3, lines.size());
            Assert::AreEqual (std::string ("U PC"),      lines.at (0));
            Assert::AreEqual (std::string ("U PC,10"),   lines.at (1));
            Assert::AreEqual (std::string ("U 0300,10"), lines.at (2));
        }



        //  set_registers runs an R for each register given, in a fixed order,
        //  takes hex text, and stops at the first that fails. A bare number
        //  could be decimal or hex, so it fails before any R runs.
        TEST_METHOD (SetRegistersRunsOneRForEachRegister)
        {
            Rig                          rig;
            std::vector<std::string>   & lines = rig.directory.instances[100].lines;
            JsonValue                    result;



            result = rig.Call ("set_registers", R"({"pc":803})");
            Assert::IsTrue   (IsError (result));
            Assert::AreEqual (std::string ("Give pc as hex text, such as \"0803\", not as a number.\n"), GetText (result));
            Assert::IsTrue   (lines.empty(), L"no R ran");

            result = rig.Call ("set_registers", R"({"pc":"3A00","a":"41","s":"F0"})");
            Assert::IsFalse  (IsError (result));
            Assert::AreEqual ((size_t) 3, lines.size());
            Assert::AreEqual (std::string ("R A 41"),   lines.at (0));
            Assert::AreEqual (std::string ("R S F0"),   lines.at (1));
            Assert::AreEqual (std::string ("R PC 3A00"), lines.at (2));
            Assert::AreEqual (std::string ("ran R PC 3A00\n"), GetText (result), L"the last reply alone");

            lines.clear();
            rig.directory.instances[100].failing = "R X 1FF";
            result = rig.Call ("set_registers", R"({"x":"1FF","y":"00"})");
            Assert::IsTrue   (IsError (result));
            Assert::AreEqual ((size_t) 1, lines.size(), L"nothing after the one that failed");

            Assert::IsTrue (IsError (rig.Call ("set_registers", "{}")), L"no register");
        }



        TEST_METHOD (TheCpuArgumentSelectsTheProcessor)
        {
            Rig                          rig;
            std::vector<std::string>   & lines = rig.directory.instances[100].lines;



            Assert::IsFalse  (IsError (rig.Call ("registers",     R"({"cpu":"z80"})")));
            Assert::IsFalse  (IsError (rig.Call ("registers",     R"({"cpu":"6502"})")));
            Assert::IsFalse  (IsError (rig.Call ("registers",     R"({})")));
            Assert::IsFalse  (IsError (rig.Call ("set_registers", R"({"cpu":"z80","hl":"C000"})")));
            Assert::IsFalse  (IsError (rig.Call ("disassemble",   R"({"cpu":"z80","address":"0100","length":16})")));

            Assert::AreEqual (std::string ("Z80:R"),         lines.at (0));
            Assert::AreEqual (std::string ("M6502:R"),       lines.at (1));
            Assert::AreEqual (std::string ("R"),             lines.at (2));
            Assert::AreEqual (std::string ("Z80:R HL C000"), lines.at (3));
            Assert::AreEqual (std::string ("Z80:U 0100,10"), lines.at (4));

            (void) rig.Call ("step", R"({"cpu":"z80","kind":"over","count":2})");
            Assert::AreEqual (std::string ("Z80:P 2"), lines.at (5));
        }



        //  read_memory and write_memory put the bank ahead of the address, in
        //  each bank the debugger has.
        TEST_METHOD (MemoryToolsReadAndWriteEachBank)
        {
            Rig                          rig;
            std::vector<std::string>   & lines = rig.directory.instances[100].lines;
            size_t                       index = 0;



            for (const char * bank : { "MAIN", "AUX", "LC1", "LC2", "AUXLC1", "AUXLC2" })
            {
                std::string  address = std::string (bank).ends_with ("LC1") || std::string (bank).ends_with ("LC2") ? "D000" : "047A";



                Assert::IsFalse  (IsError (rig.Call ("read_memory",  std::format (R"({{"address":"{}","bank":"{}"}})", address, bank))));
                Assert::IsFalse  (IsError (rig.Call ("write_memory", std::format (R"({{"address":"{}","bank":"{}","bytes":[170]}})", address, bank))));
                Assert::AreEqual (std::format ("D {}:{},10",   bank, address), lines.at (index++));
                Assert::AreEqual (std::format ("MEB {}:{} AA", bank, address), lines.at (index++));
            }
        }



        //  A disk image launch mounts must be in an allowed folder, as one
        //  insert_disk mounts must: Casso is not started for one outside.
        TEST_METHOD (LaunchChecksADiskImageAgainstTheAllowedFolders)
        {
            Rig                   rig;
            FakeHostPathResolver  resolver;
            JsonValue             result;



            resolver.AddFolder (L"C:\\Users\\Tester\\Documents\\Casso");
            resolver.AddFolder (L"C:\\Users\\Tester\\Downloads");
            rig.tools.SetHostPathResolver (&resolver);

            result = rig.Call ("launch", R"({"disk1":"C:\\Users\\Tester\\Downloads\\game.dsk"})");
            Assert::IsTrue (IsError (result));
            Assert::IsTrue (GetText (result).find ("is outside the allowed folders") != std::string::npos, TextEncoding::NarrowToWide (GetText (result)).c_str());
            Assert::IsTrue (rig.launcher.launched.empty(), L"Casso was started");

            result = rig.Call ("launch", R"({"disk1":"C:\\Users\\Tester\\Documents\\Casso\\game.dsk"})");
            Assert::IsTrue (rig.launcher.launched.find (L"--disk1") != std::wstring::npos, TextEncoding::NarrowToWide (GetText (result)).c_str());
        }


        //  An extra folder fixes only a path outside the folders, so only that
        //  failure has the --allow-path hint, in launch and in a command's reply.
        TEST_METHOD (OnlyAPathOutsideTheFoldersGetsTheAllowPathHint)
        {
            struct Row
            {
                const char  * path   = nullptr;
                const char  * reason = nullptr;
            };

            static constexpr Row  kRows[] =
            {
                { R"(\\\\server\\share\\game.dsk)", R"(\\server\share\game.dsk is a network path.)" },
                { R"(\\\\.\\C:\\game.dsk)",         R"(\\.\C:\game.dsk is a device path.)" },
                { "game.dsk",                       "game.dsk isn't a full path." },
                { "C:\\\\Work\\\\game.dsk:run",     "C:\\Work\\game.dsk:run isn't a plain file path." },
            };
            Rig                   rig;
            FakeHostPathResolver  resolver;
            JsonValue             result;



            resolver.AddFolder (L"C:\\Users\\Tester\\Documents\\Casso");
            resolver.AddFolder (L"C:\\Users\\Tester\\Downloads");
            rig.tools.SetHostPathResolver (&resolver);
            rig.directory.instances[100].failing = "BLOAD x.bin 300";

            for (const Row & row : kRows)
            {
                result = rig.Call ("launch", std::format (R"({{"disk1":"{}"}})", row.path));
                Assert::IsTrue   (IsError (result));
                Assert::AreEqual (std::string (row.reason) + "\n", GetText (result));

                rig.directory.instances[100].failingDetail = row.reason;
                result = rig.Call ("command", R"({"line":"BLOAD x.bin 300"})");
                Assert::IsTrue (IsError (result));
                Assert::IsTrue (GetText (result).find ("--allow-path") == std::string::npos, TextEncoding::NarrowToWide (GetText (result)).c_str());
            }

            result = rig.Call ("launch", R"({"disk1":"C:\\Users\\Tester\\Downloads\\game.dsk"})");
            Assert::IsTrue (GetText (result).find ("--allow-path") != std::string::npos, TextEncoding::NarrowToWide (GetText (result)).c_str());
        }


        //  While a dialog such as the ROM downloads is open, launch waits on
        //  past its usual timeout. A launch that times out reports the dialog's title.
        TEST_METHOD (LaunchWaitsOnWhileADialogIsOpen)
        {
            Rig        rig;
            JsonValue  result;



            rig.directory.unlisted.insert (rig.launcher.nextId);
            result = rig.Call ("launch", "{}");
            Assert::IsTrue   (IsError (result));
            Assert::AreEqual (McpTools::kLaunchTimeoutMs, rig.launcher.waitedMs, L"no dialog: the usual timeout");
            Assert::IsTrue   (GetText (result).find ("didn't open within 30 seconds") != std::string::npos);

            rig.launcher.waitedMs = 0;
            rig.launcher.dialog   = "Download ROMs";
            result = rig.Call ("launch", "{}");
            Assert::IsTrue   (IsError (result));
            Assert::AreEqual (McpTools::kLaunchDialogTimeoutMs, rig.launcher.waitedMs, L"waited on while the dialog was open");
            Assert::IsTrue   (GetText (result).find ("\"Download ROMs\" dialog") != std::string::npos, TextEncoding::NarrowToWide (GetText (result)).c_str());
        }



        //  type_text waits until the guest has read the text, unless wait is
        //  false. A timeout reports the characters left to type.
        TEST_METHOD (TypeTextWaitsUntilTheGuestHasReadIt)
        {
            Rig                          rig;
            std::vector<std::string>   & lines = rig.directory.instances[100].lines;
            JsonValue                    result;



            rig.directory.instances[100].pasteLeft = 3;
            result = rig.Call ("type_text", R"({"text":"RUN\n"})");
            Assert::IsFalse  (IsError (result));
            Assert::AreEqual (std::string ("PASTE \"RUN\\n\""), lines.at (0));
            Assert::AreEqual ((size_t) 5, lines.size(), L"the PASTE, then a status until none is left");
            Assert::IsTrue   (GetText (result).find ("The guest has read all of the text.") != std::string::npos, TextEncoding::NarrowToWide (GetText (result)).c_str());

            lines.clear();
            rig.directory.instances[100].pasteLeft = 3;
            result = rig.Call ("type_text", R"({"text":"RUN\n","wait":false})");
            Assert::AreEqual ((size_t) 1, lines.size(), L"no wait");

            lines.clear();
            rig.directory.instances[100].pasteLeft = 1000000;
            rig.launcher.waitedMs                  = 0;
            result = rig.Call ("type_text", R"({"text":"RUN\n","timeout_seconds":2})");
            Assert::IsTrue   (IsError (result), L"the guest didn't read it in time");
            Assert::IsTrue   (GetText (result).find ("characters left to type after 2 seconds") != std::string::npos, TextEncoding::NarrowToWide (GetText (result)).c_str());
            Assert::AreEqual ((DWORD) 2000, rig.launcher.waitedMs);
        }



        //  Each tool call is sent to Casso's console once, before the lines it
        //  runs, including the call that connects. type_text's status polls
        //  are sent with "log":false.
        TEST_METHOD (EachCallIsSentForTheConsoleLog)
        {
            Rig                          rig;
            FakeCasso                  & casso = rig.directory.instances[100];
            JsonValue                    result;



            (void) rig.Call ("set_registers", R"({"a":"41","pc":"3A00"})");
            Assert::AreEqual ((size_t) 1, casso.calls.size());
            Assert::IsTrue   (casso.calls[0].starts_with ("set_registers {"), TextEncoding::NarrowToWide (casso.calls[0]).c_str());
            Assert::IsTrue   (casso.calls[0].find ("3A00") != std::string::npos);
            Assert::AreEqual (std::string ("hello"),   casso.types.at (0));
            Assert::AreEqual (std::string ("mcpCall"), casso.types.at (1), L"before the lines it ran");

            casso.pasteLeft = 2;
            (void) rig.Call ("type_text", R"({"text":"RUN
"})");
            Assert::AreEqual ((size_t) 2, casso.calls.size());
            Assert::AreEqual ((size_t) 3, casso.unlogged.size(), L"each status poll");
            Assert::IsTrue   (std::ranges::all_of (casso.unlogged, [] (const std::string & line) { return line == "PASTE"; }));
        }



        TEST_METHOD (ARunWaitsForItsStopAndOnePastItsTimeoutIsPaused)
        {
            Rig        rig;
            JsonValue  result;



            rig.directory.instances[100];

            result = rig.Call ("run", R"({"until":"1234"})");
            Assert::IsFalse (IsError (result));
            Assert::IsTrue  (GetText (result).find ("Stopped: breakpoint at $1234") != std::string::npos, TextEncoding::NarrowToWide (GetText (result)).c_str());

            rig.directory.instances[100].isRunEndless = true;
            result = rig.Call ("run", R"({"timeout_seconds":1})");
            Assert::IsTrue (IsError (result), L"a run that didn't finish");
            Assert::IsTrue (GetText (result).find ("paused") != std::string::npos);
            Assert::AreEqual (std::string ("pause"), rig.directory.instances[100].types.back());
        }



        TEST_METHOD (MoreThanOneCassoNeedsAnAttach)
        {
            Rig        rig;
            JsonValue  result;



            rig.directory.instances[100];
            rig.directory.instances[200];

            result = rig.Call ("registers");
            Assert::IsTrue (IsError (result));
            Assert::IsTrue (GetText (result).find ("attach") != std::string::npos);

            Assert::IsFalse  (IsError (rig.Call ("attach", R"({"pid":200})")));
            Assert::IsFalse  (IsError (rig.Call ("registers")));
            Assert::AreEqual (std::string ("R"), rig.directory.instances[200].lines.back());
        }



        TEST_METHOD (CloseClosesOnlyACassoThisServerLaunched)
        {
            Rig                rig;
            JsonValue          result;
            const JsonValue  * structured = nullptr;
            int                processId  = 0;



            rig.directory.instances[100];

            Assert::IsTrue (IsError (rig.Call ("close")), L"the user's Casso");
            Assert::IsTrue (rig.directory.instances[100].isRunning);

            result = rig.Call ("launch", R"({"machine":"Apple2c","title":"agent"})");
            Assert::IsFalse  (IsError (result), TextEncoding::NarrowToWide (GetText (result)).c_str());
            Assert::IsTrue   (result.HasObject ("structuredContent", structured) && structured->HasInt ("pid", processId));
            Assert::AreEqual (4242, processId);
            Assert::IsTrue   (rig.launcher.launched.find (L"--debugger") != std::wstring::npos);
            Assert::IsTrue   (rig.launcher.launched.find (L"--machine \"Apple2c\"") != std::wstring::npos);

            result = rig.Call ("close");
            Assert::IsFalse  (IsError (result), TextEncoding::NarrowToWide (GetText (result)).c_str());
            Assert::AreEqual (std::string ("EXIT ASK COPY"), rig.directory.instances[4242].lines.back());
            Assert::IsFalse  (rig.directory.instances[4242].isRunning);
        }



        //  A launch passes --saved-state with the saved_state argument, ask by
        //  default, and a close sends it with EXIT unless it has its own.
        TEST_METHOD (LaunchAndCloseSpecifyTheSavedStateChoice)
        {
            Rig        rig;
            JsonValue  result;



            result = rig.Call ("launch", R"({"disk1":"a.dsk","saved_state":"keep"})");
            Assert::IsFalse (IsError (result), TextEncoding::NarrowToWide (GetText (result)).c_str());
            Assert::IsTrue  (rig.launcher.launched.find (L"--saved-state keep") != std::wstring::npos, rig.launcher.launched.c_str());

            result = rig.Call ("close", R"({"saved_state":"replace"})");
            Assert::IsFalse  (IsError (result), TextEncoding::NarrowToWide (GetText (result)).c_str());
            Assert::AreEqual (std::string ("EXIT REPLACE COPY"), rig.directory.instances[4242].lines.back(), L"the close's choice over the launch's");

            rig.directory.instances[4242].isRunning = true;
            result = rig.Call ("launch", R"({"saved_state":"replace"})");
            Assert::IsFalse (IsError (result), TextEncoding::NarrowToWide (GetText (result)).c_str());
            Assert::IsTrue  (rig.launcher.launched.find (L"--saved-state replace") != std::wstring::npos, rig.launcher.launched.c_str());

            Assert::IsTrue   (IsError (rig.Call ("close", R"({"saved_state":"maybe"})")));
            Assert::IsFalse  (IsError (rig.Call ("close")));
            Assert::AreEqual (std::string ("EXIT REPLACE COPY"), rig.directory.instances[4242].lines.back(), L"the launch's choice");

            Assert::IsTrue (IsError (rig.Call ("launch", R"({"saved_state":"maybe"})")));
        }



        TEST_METHOD (CloseSendsTheChoiceForUnsavedDisks)
        {
            Rig        rig;
            JsonValue  result;



            Assert::IsFalse (IsError (rig.Call ("launch", R"({"saved_state":"keep"})")));

            Assert::IsTrue  (IsError (rig.Call ("close", R"({"unsaved_disks":"maybe"})")));
            Assert::IsTrue  (rig.directory.instances[4242].isRunning, L"nothing sent for a bad value");

            result = rig.Call ("close", R"({"unsaved_disks":"discard"})");
            Assert::IsFalse  (IsError (result), TextEncoding::NarrowToWide (GetText (result)).c_str());
            Assert::AreEqual (std::string ("EXIT KEEP DISCARD"), rig.directory.instances[4242].lines.back());
        }



        //  Casso is open after the error, and a second close works.
        TEST_METHOD (ACloseThatFailsLeavesCassoAttached)
        {
            Rig        rig;
            JsonValue  result;



            Assert::IsFalse (IsError (rig.Call ("launch", R"({"saved_state":"keep"})")));

            rig.directory.instances[4242].failing       = "EXIT KEEP FAIL";
            rig.directory.instances[4242].failingDetail = "A disk has changes.";

            result = rig.Call ("close", R"({"unsaved_disks":"fail"})");
            Assert::IsTrue  (IsError (result));
            Assert::IsTrue  (GetText (result).find ("A disk has changes.") != std::string::npos, TextEncoding::NarrowToWide (GetText (result)).c_str());
            Assert::IsTrue  (rig.directory.instances[4242].isRunning);

            result = rig.Call ("close");
            Assert::IsFalse  (IsError (result), TextEncoding::NarrowToWide (GetText (result)).c_str());
            Assert::AreEqual (std::string ("EXIT KEEP COPY"), rig.directory.instances[4242].lines.back());
        }



        TEST_METHOD (ATemporaryLaunchBootsDisk1WithLaunch)
        {
            Rig        rig;
            JsonValue  result;



            result = rig.Call ("launch", R"({"temporary":true,"machine":"Apple2c","title":"t","disk1":"a.dsk","disk2":"b.dsk","saved_state":"maybe"})");
            Assert::IsFalse  (IsError (result), TextEncoding::NarrowToWide (GetText (result)).c_str());
            Assert::AreEqual (std::wstring (L"--debugger --title \"t\" --machine \"Apple2c\" --launch \"a.dsk\" --disk2 \"b.dsk\" --no-downloads"), rig.launcher.launched);
            Assert::AreEqual ((size_t) 1, rig.launcher.checked.size());
            Assert::AreEqual (std::string ("Apple2c|a.dsk|b.dsk"), rig.launcher.checked[0]);

            result = rig.Call ("insert_disk", R"({"drive":1,"path":"C:\\c.dsk"})");
            Assert::IsFalse  (IsError (result), TextEncoding::NarrowToWide (GetText (result)).c_str());
            result = rig.Call ("eject_disk", R"({"drive":2})");
            Assert::IsFalse  (IsError (result), TextEncoding::NarrowToWide (GetText (result)).c_str());

            result = rig.Call ("close");
            Assert::IsFalse  (IsError (result), TextEncoding::NarrowToWide (GetText (result)).c_str());
            Assert::AreEqual (std::string ("EXIT KEEP COPY"), rig.directory.instances[4242].lines.back());
        }



        //  Casso would report each of these in a dialog, so it isn't started.
        TEST_METHOD (ATemporaryLaunchThatCantStartIsAnError)
        {
            Rig        rig;
            JsonValue  result;



            result = rig.Call ("launch", R"({"temporary":true})");
            Assert::IsTrue   (IsError (result));
            Assert::AreEqual (std::string ("A temporary launch requires disk1, the image the machine boots.\n"), GetText (result));

            rig.launcher.problem = "The reason.";
            result = rig.Call ("launch", R"({"temporary":true,"disk1":"a.dsk"})");
            Assert::IsTrue   (IsError (result));
            Assert::AreEqual (std::string ("The reason.\n"), GetText (result));
            Assert::IsTrue   (rig.launcher.launched.empty(), L"Casso was started");

            result = rig.Call ("launch", R"({"temporary":false,"disk1":"a.dsk"})");
            Assert::IsFalse  (IsError (result), L"only a temporary launch is checked");
            Assert::AreEqual (std::wstring (L"--debugger --disk1 \"a.dsk\" --saved-state ask"), rig.launcher.launched);
        }



        TEST_METHOD (ATemporaryLaunchChecksItsImagesAgainstTheAllowedFolders)
        {
            Rig                   rig;
            FakeHostPathResolver  resolver;
            JsonValue             result;



            resolver.AddFolder (L"C:\\Users\\Tester\\Documents\\Casso");
            resolver.AddFolder (L"C:\\Users\\Tester\\Downloads");
            rig.tools.SetHostPathResolver (&resolver);

            for (const char * disks : { R"("disk1":"C:\\Users\\Tester\\Downloads\\game.dsk")",
                                        R"("disk1":"C:\\Users\\Tester\\Documents\\Casso\\game.dsk","disk2":"C:\\Users\\Tester\\Downloads\\game.dsk")" })
            {
                result = rig.Call ("launch", std::format (R"({{"temporary":true,{}}})", disks));
                Assert::IsTrue (IsError (result), TextEncoding::NarrowToWide (disks).c_str());
                Assert::IsTrue (GetText (result).find ("is outside the allowed folders") != std::string::npos, TextEncoding::NarrowToWide (GetText (result)).c_str());
                Assert::IsTrue (rig.launcher.launched.empty(),  L"Casso was started");
                Assert::IsTrue (rig.launcher.checked.empty(),   L"the image was read");
            }
        }



        //  A quote in a value used to end its argument, so the rest of the
        //  value became switches on Casso's command line.
        TEST_METHOD (LaunchArgumentsRoundTripThroughCommandLineToArgvW)
        {
            Rig                        rig;
            JsonValue                  result;
            std::wstring               commandLine;
            int                        count       = 0;
            LPWSTR                   * argv        = nullptr;
            std::vector<std::wstring>  args;
            std::vector<std::wstring>  original    = { L"Casso.exe",
                                                       L"--debugger",
                                                       L"--title",   L"x\" --script \"C:\\evil.txt",
                                                       L"--machine", L"Apple2c\\",
                                                       L"--disk1",   L"C:\\a b\\\\",
                                                       L"--disk2",   L"a\\\\\"b\\\" --script c",
                                                       L"--saved-state", L"ask" };



            result = rig.Call ("launch", R"({"title":"x\" --script \"C:\\evil.txt","machine":"Apple2c\\","disk1":"C:\\a b\\\\","disk2":"a\\\\\"b\\\" --script c"})");
            Assert::IsFalse (IsError (result), TextEncoding::NarrowToWide (GetText (result)).c_str());

            commandLine = L"Casso.exe " + rig.launcher.launched;
            argv        = CommandLineToArgvW (commandLine.c_str(), &count);
            Assert::IsNotNull (argv);

            args.assign (argv, argv + count);
            LocalFree (argv);

            Assert::AreEqual (original.size(), args.size(), commandLine.c_str());

            for (size_t i = 0; i < original.size(); i++)
            {
                Assert::AreEqual (original[i], args[i], commandLine.c_str());
            }
        }



        TEST_METHOD (QuoteArgumentEscapesQuotesAndTheBackslashesBeforeThem)
        {
            Assert::AreEqual (std::wstring (L"\"\""),                          CommandLineQuoting::QuoteArgument (L""));
            Assert::AreEqual (std::wstring (L"\"C:\\Program Files\\Casso.exe\""), CommandLineQuoting::QuoteArgument (L"C:\\Program Files\\Casso.exe"));
            Assert::AreEqual (std::wstring (L"\"a\\\\b\""),                    CommandLineQuoting::QuoteArgument (L"a\\\\b"), L"backslashes before a letter are literal");
            Assert::AreEqual (std::wstring (L"\"a\\\\\\\"b\""),                CommandLineQuoting::QuoteArgument (L"a\\\"b"));
            Assert::AreEqual (std::wstring (L"\"a\\\\\""),                     CommandLineQuoting::QuoteArgument (L"a\\"));
        }



        //  A line one byte past the limit gets the "line too long" error
        //  without being parsed. The rest of it is discarded, and the line
        //  after it is served.
        TEST_METHOD (OneLinePastTheLimitIsAnErrorAndTheNextLineIsServed)
        {
            Rig                       rig;
            std::string               atLimit  (ChannelProtocol::kMaxLineBytes, 'x');
            std::string               tooLong  (ChannelProtocol::kMaxLineBytes + 5000, 'x');
            std::istringstream        in       (atLimit + "\n" + tooLong + "\n" + R"({"jsonrpc":"2.0","id":7,"method":"ping"})" + "\n");
            std::ostringstream        out;
            std::istringstream        written;
            std::vector<std::string>  responses;
            std::string               each;



            McpMode::Serve (rig.server, in, out);

            written.str (out.str());

            while (std::getline (written, each))
            {
                responses.push_back (each);
            }

            Assert::AreEqual ((size_t) 3, responses.size());
            Assert::IsTrue   (responses[0].find ("-32700") != std::string::npos, L"a line at the limit is parsed");
            Assert::IsTrue   (responses[1].find ("line too long") != std::string::npos, TextEncoding::NarrowToWide (responses[1].substr (0, 200)).c_str());
            Assert::IsTrue   (responses[1].find ("-32600") != std::string::npos);
            Assert::IsTrue   (responses[2].find ("\"id\":7") != std::string::npos, TextEncoding::NarrowToWide (responses[2]).c_str());
        }



        TEST_METHOD (APausedMachineIsReportedWhereTypingWouldBeLost)
        {
            Rig        rig;
            JsonValue  result;



            rig.directory.instances[100].isPaused = true;

            result = rig.Call ("type_text", R"({"text":"RUN\n"})");
            Assert::IsTrue (GetText (result).find ("paused") != std::string::npos, TextEncoding::NarrowToWide (GetText (result)).c_str());

            (void) rig.Call ("resume");
            Assert::AreEqual (std::string ("G"), rig.directory.instances[100].lines.back());
        }



        //  A resume doesn't send a resumed notification, so the run's reply
        //  ends the pause.
        TEST_METHOD (AResumedMachineIsNotReportedAsPaused)
        {
            Rig        rig;
            JsonValue  result;



            rig.directory.instances[100].isPaused     = true;
            rig.directory.instances[100].isRunEndless = true;

            (void) rig.Call ("type_text", R"({"text":"A"})");
            (void) rig.Call ("resume");

            result = rig.Call ("type_text", R"({"text":"B"})");
            Assert::IsTrue (GetText (result).find ("paused") == std::string::npos, TextEncoding::NarrowToWide (GetText (result)).c_str());
        }



        TEST_METHOD (Base64AndPasteEscapes)
        {
            Assert::AreEqual (std::string ("TWFu"), McpTools::EncodeBase64 ({ 'M', 'a', 'n' }));
            Assert::AreEqual (std::string ("TWE="), McpTools::EncodeBase64 ({ 'M', 'a' }));
            Assert::AreEqual (std::string ("TQ=="), McpTools::EncodeBase64 ({ 'M' }));
            Assert::AreEqual (std::string ("\"A\\nB\\tC\\\\\""), McpTools::EscapePaste ("A\r\nB\tC\\"));
        }
    };
}
