#include "Pch.h"

#include "Core/JsonParser.h"
#include "Debugger/Handlers/TraceHandlers.h"
#include "Debugger/ReplyJson.h"
#include "HandlerTestRig.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceWindowTests
//
//  The windows HISTORY lists by index, and the index to go on from in the
//  reply's JSON.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (TraceWindowTests)
    {
    public:

        using Rig = HandlerRig<TraceHandlers>;

        //  Entry i at the cycle three times i.
        static void  Fill (Rig & rig, size_t count)
        {
            TraceRecord  record;



            for (size_t i = 0; i < count; i++)
            {
                record.cycles = i * 3;
                record.opcode = 0xEA;
                rig.target.trace.push_back (record);
            }
        }

        static std::vector<uint64_t>  GetCycles (const Reply & reply)
        {
            const TraceData        * data   = std::get_if<TraceData> (&reply.data);
            std::vector<uint64_t>    cycles;



            Assert::IsNotNull (data);

            for (const TraceRecord & record : data->entries)
            {
                cycles.push_back (record.cycles);
            }

            return cycles;
        }

        //  The reply's first and next as JSON has them, -1 for null.
        static std::pair<int, int>  GetFirstAndNext (const Reply & reply)
        {
            JsonValue          root;
            JsonParseError     error;
            const JsonValue  * data  = nullptr;
            int                first = -1;
            int                next  = -1;
            HRESULT            hr    = JsonParser::Parse (ReplyJson::WriteReply (reply, std::nullopt), root, error);



            AssertSucceeded (hr, L"the reply is JSON");
            Assert::IsTrue  (root.HasObject ("data", data));
            Assert::IsTrue  (data->HasInt ("first", first));
            (void) data->HasInt ("next", next);
            return { first, next };
        }



        TEST_METHOD (AtAnIndexListsFromIt)
        {
            Rig  rig;



            Fill (rig, 50);

            Assert::IsTrue (GetCycles (rig.RunOk ("HISTORY AT 0 2"))   == std::vector<uint64_t> { 0, 3 },     L"the oldest");
            Assert::IsTrue (GetCycles (rig.RunOk ("HISTORY AT 10 2"))  == std::vector<uint64_t> { 30, 33 });
            Assert::IsTrue (GetCycles (rig.RunOk ("HISTORY AT 48 10")) == std::vector<uint64_t> { 144, 147 }, L"cut at the newest");
            Assert::IsTrue (GetCycles (rig.RunOk ("HISTORY AT 500")).empty(),                                 L"nothing past the newest");
            Assert::IsTrue (GetCycles (rig.RunOk ("HISTORY LAST 2"))   == std::vector<uint64_t> { 144, 147 });
        }



        TEST_METHOD (NextIsTheIndexToGoOnFrom)
        {
            Rig  rig;



            Fill (rig, 50);

            Assert::IsTrue (GetFirstAndNext (rig.RunOk ("HISTORY AT 10 5")) == std::pair (10, 15));
            Assert::IsTrue (GetFirstAndNext (rig.RunOk ("HISTORY 30 5"))    == std::pair (10, 15), L"from a cycle");
            Assert::IsTrue (GetFirstAndNext (rig.RunOk ("HISTORY LAST 5"))  == std::pair (45, -1), L"none after the newest");
            Assert::IsTrue (GetFirstAndNext (rig.RunOk ("HISTORY AT 99"))   == std::pair (50, -1));
        }



        //  A client reads each entry once, so none is a placeholder for one
        //  being rebuilt.
        TEST_METHOD (EntriesAreRebuiltBeforeTheReply)
        {
            Rig  rig;



            Fill (rig, 50);
            (void) rig.RunOk ("HISTORY AT 10 5");

            Assert::AreEqual (1, rig.target.traceNowReads);
        }



        TEST_METHOD (ABadIndexOrCountIsAnError)
        {
            Rig  rig;



            Fill (rig, 5);

            for (const char * line : { "HISTORY AT", "HISTORY AT x", "HISTORY AT 1 0", "HISTORY AT 1 2 3", "HISTORY LAST 0", "HISTORY LAST 1 2" })
            {
                (void) rig.RunFails (line, "invalid arguments");
            }
        }
    };
}
