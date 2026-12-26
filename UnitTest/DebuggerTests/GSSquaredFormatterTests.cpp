#include "Pch.h"

#include "Debugger/DebugHandlerSet.h"
#include "Debugger/GSSquaredFormatter.h"
#include "EmuTests/FixtureProvider.h"
#include "HandlerTestRig.h"
#include "MockDebugTarget.h"

#include "CppUnitTest.h"
#include "Core/TextEncoding.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  GSSquaredFormatterTests
    //
    //  Each reply kind GSSquared has a layout for, rendered and compared line
    //  for line with its fixture under Fixtures/Debugger/GSSquared, which
    //  records GSSquared's own layout (see the LICENSE note there for how).
    //  The data each test builds is the data the fixture was written for.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (GSSquaredFormatterTests)
    {
    public:
        static std::wstring Widen (const std::string & text)
        {
            return TextEncoding::NarrowToWide (text);
        }

        //  The fixture's lines. The file's last newline ends its last line
        //  rather than starting another, so a blank last line is written as
        //  an empty line before it.
        static std::vector<std::string> ReadFixture (const std::string & name)
        {
            FixtureProvider           provider;
            std::vector<uint8_t>      bytes;
            std::vector<std::string>  lines;
            std::string               text;
            size_t                    start = 0;
            HRESULT                   hr    = provider.OpenFixture ("Debugger/GSSquared/" + name, bytes);



            Assert::AreEqual (S_OK, hr, Widen ("fixture missing: " + name).c_str());

            text.assign (bytes.begin(), bytes.end());
            std::erase (text, '\r');
            Assert::IsFalse (text.empty(), Widen ("fixture empty: " + name).c_str());

            while (start < text.size())
            {
                size_t  end = text.find ('\n', start);

                end = (end == std::string::npos) ? text.size() : end;
                lines.push_back (text.substr (start, end - start));
                start = end + 1;
            }

            return lines;
        }

        static void AssertMatchesFixture (Reply & reply, const std::string & name)
        {
            std::vector<std::string>  expected = ReadFixture (name);



            GSSquaredFormatter::Format (reply);

            for (size_t i = 0; i < std::max (expected.size(), reply.text.size()); ++i)
            {
                std::string  want = i < expected.size()   ? expected[i]   : "<end>";
                std::string  got  = i < reply.text.size() ? reply.text[i] : "<end>";

                Assert::AreEqual (Widen (want), Widen (got), Widen (std::format ("{} line {}", name, i + 1)).c_str());
            }
        }

        static MemoryData MakeMemory (Word first, const std::vector<Byte> & bytes)
        {
            static constexpr size_t  kRowBytes = 8;
            MemoryData               data;



            for (size_t i = 0; i < bytes.size(); i += kRowBytes)
            {
                MemoryRow  row;

                row.address = (Word) (first + i);

                for (size_t j = i; j < std::min (bytes.size(), i + kRowBytes); ++j)
                {
                    row.bytes.push_back (bytes[j]);
                }

                data.rows.push_back (row);
            }

            return data;
        }

        static DisassemblyLine MakeInstruction (Word address, std::vector<Byte> bytes, const char * mnemonic, const char * operand)
        {
            DisassemblyLine  line;



            line.instruction.address  = address;
            line.instruction.bytes    = std::move (bytes);
            line.instruction.mnemonic = mnemonic;
            line.instruction.operand  = operand;
            line.label                = "START";
            return line;
        }



        TEST_METHOD (Examine_OneByte)
        {
            Reply  reply;



            reply.verb = DebugVerb::DumpMemory;
            reply.data = MakeMemory (0x300, { 0xAD });
            AssertMatchesFixture (reply, "examine.txt");
        }

        //  Rows arrive eight bytes long, as AppleWin's D makes them; GSSquared
        //  prints sixteen a line from the first address.
        TEST_METHOD (Dump_SixteenALine_WithCharacters_AndABlankLine)
        {
            Reply  reply;



            reply.verb = DebugVerb::DumpMemory;
            reply.data = MakeMemory (0x300, { 0xAD, 0x19, 0xC0, 0x4C, 0x00, 0x03, 0xC8, 0xC5, 0xCC, 0xCC, 0xCF, 0xA0,
                                              0xD7, 0xCF, 0xD2, 0xCC, 0xC4, 0x00 });
            AssertMatchesFixture (reply, "dump.txt");
        }

        TEST_METHOD (List_WidthsThenInstructions_WithNoLabels)
        {
            Reply            reply;
            DisassemblyData  data;



            data.lines.push_back (MakeInstruction (0x300, { 0xAD, 0x19, 0xC0 }, "LDA", "$C019"));
            data.lines.push_back (MakeInstruction (0x303, { 0x4C, 0x00, 0x03 }, "JMP", "$0300"));

            reply.verb = DebugVerb::Disassemble;
            reply.data = data;
            AssertMatchesFixture (reply, "list.txt");
        }

        TEST_METHOD (BreakpointList_IdKindPlaceAndAccess)
        {
            Reply               reply;
            BreakpointListData  data;
            BreakpointInfo      exec;
            BreakpointInfo      read;
            BreakpointInfo      both;
            BreakpointInfo      range;



            exec.id        = 0;
            exec.address   = 0x300;
            exec.last      = 0x300;

            read.id        = 1;
            read.kind      = BreakpointKind::Memory;
            read.address   = 0xC019;
            read.last      = 0xC019;
            read.access    = WatchAccess::Read;

            both.id        = 2;
            both.kind      = BreakpointKind::Memory;
            both.address   = 0xC010;
            both.last      = 0xC010;
            both.access    = WatchAccess::ReadWrite;

            range.id       = 3;
            range.address  = 0x400;
            range.last     = 0x40F;

            data.breakpoints = { exec, read, both, range };
            reply.verb       = DebugVerb::ListBreakpoints;
            reply.data       = data;
            AssertMatchesFixture (reply, "breakpoints.txt");
        }

        TEST_METHOD (BreakpointList_ListsEveryAddressOfALineBreakpoint)
        {
            Reply                     reply;
            BreakpointListData        data;
            BreakpointInfo            line;
            std::vector<std::string>  lines;



            line.id             = 0;
            line.address        = 0x20FA;
            line.last           = 0x20FA;
            line.moreAddresses  = { 0x2101 };
            data.breakpoints    = { line };
            reply.verb          = DebugVerb::ListBreakpoints;
            reply.data          = data;

            GSSquaredFormatter::Format (reply);

            lines = reply.text;

            Assert::AreEqual ((size_t) 2, lines.size());
            Assert::IsTrue   (lines[1].find (", ") != std::string::npos, TextEncoding::NarrowToWide (lines[1]).c_str());
            Assert::IsTrue   (lines[1].find ("20FA") != std::string::npos && lines[1].find ("2101") != std::string::npos, TextEncoding::NarrowToWide (lines[1]).c_str());
        }

        //  What GSSquared's own list has no column for follows the entry, so a
        //  disabled or conditional entry does not list like a plain one.
        TEST_METHOD (BreakpointList_ShowsStateHitsAndCondition)
        {
            Reply               reply;
            BreakpointListData  data;
            BreakpointInfo      exec;
            BreakpointInfo      before;



            exec.id          = 0;
            exec.address     = 0x300;
            exec.last        = 0x300;
            exec.condition   = "A=1";
            exec.enabled     = false;
            exec.hits        = 2;

            before.id        = 1;
            before.kind      = BreakpointKind::Memory;
            before.address   = 0x400;
            before.last      = 0x400;
            before.access    = WatchAccess::Write;
            before.mode      = WatchMode::Before;
            before.temporary = true;

            data.breakpoints = { exec, before };
            reply.verb       = DebugVerb::ListBreakpoints;
            reply.data       = data;
            GSSquaredFormatter::Format (reply);

            Assert::AreEqual ((size_t) 3, reply.text.size());
            Assert::AreEqual (std::string ("[0] exec 00/0300 if A=1, disabled, hits 2"),        reply.text[1]);
            Assert::AreEqual (std::string ("[1] data 00/0400 w, before the access, temporary"), reply.text[2]);
        }

        TEST_METHOD (BreakpointSet_ById)
        {
            Reply              reply;
            BreakpointSetData  data;



            data.breakpoint.id = 1;
            reply.verb         = DebugVerb::SetBreakpoint;
            reply.data         = data;
            AssertMatchesFixture (reply, "breakpoint-set.txt");
        }

        TEST_METHOD (WatchList_AndWatchesSet)
        {
            Reply          list;
            Reply          added;
            WatchListData  data;



            data.entries = { WatchEntry { 0, 0x0006 }, WatchEntry { 1, 0x0007 } };

            list.verb  = DebugVerb::ListWatches;
            list.data  = data;
            added.verb = DebugVerb::AddWatch;
            added.data = data;

            AssertMatchesFixture (list,  "watches.txt");
            AssertMatchesFixture (added, "watch-set.txt");
        }

        //  Casso's W with no address lists the watches; it sets none.
        TEST_METHOD (WatchWithNoAddress_ListsTheWatches)
        {
            MockDebugTarget            target;
            RecordingNotificationSink  sink;
            DebugSession               session (target, sink, RunState::Paused);
            DebugHandlerSet            handlers;
            Reply                      reply;



            handlers.Attach (session);
            session.ExecuteLine ("MODE GSSQUARED", CommandMode::AppleWin);
            session.ExecuteLine ("watch 6");
            session.ExecuteLine ("watch 7");

            reply = session.ExecuteLine ("W");
            session.FormatReply (reply);

            Assert::AreEqual ((size_t) 3, reply.text.size());
            Assert::AreEqual (std::string ("Current memory watches:"), reply.text[0]);
            Assert::AreEqual (std::string ("[1] 00/0007"),             reply.text[2]);
        }

        //  A typed watch, a register or an expression, lists as its text, not
        //  as the address it does not use.
        TEST_METHOD (WatchList_ATypedWatchListsAsItsText)
        {
            Reply          reply;
            WatchListData  data;
            WatchEntry     reg;
            WatchEntry     sum;
            WatchEntry     address;



            reg.id          = 0;
            reg.expression  = "A";
            sum.id          = 1;
            sum.expression  = "X+Y";
            address.id      = 2;
            address.address = 0x0006;

            data.entries = { reg, sum, address };
            reply.verb   = DebugVerb::ListWatches;
            reply.data   = data;
            GSSquaredFormatter::Format (reply);

            Assert::AreEqual (std::string ("[0] A"),       reply.text.at (1));
            Assert::AreEqual (std::string ("[1] X+Y"),     reply.text.at (2));
            Assert::AreEqual (std::string ("[2] 00/0006"), reply.text.at (3));
        }

        //  What decides whether an entry stops is shown after it, so a
        //  disabled or conditional breakpoint does not list as a plain one.
        TEST_METHOD (BreakpointList_ShowsWhatDecidesTheStop)
        {
            Reply               reply;
            BreakpointListData  data;
            BreakpointInfo      disabled;
            BreakpointInfo      counting;



            disabled.id        = 0;
            disabled.address   = 0x300;
            disabled.last      = 0x300;
            disabled.enabled   = false;
            disabled.condition = "A==1";

            counting.id        = 1;
            counting.kind      = BreakpointKind::Memory;
            counting.address   = 0xC019;
            counting.last      = 0xC019;
            counting.access    = WatchAccess::Read;
            counting.mode      = WatchMode::Before;
            counting.temporary = true;
            counting.stops     = false;

            data.breakpoints = { disabled, counting };
            reply.verb       = DebugVerb::ListBreakpoints;
            reply.data       = data;
            GSSquaredFormatter::Format (reply);

            Assert::AreEqual (std::string ("[0] exec 00/0300 if A==1, disabled"),                               reply.text.at (1));
            Assert::AreEqual (std::string ("[1] data 00/C019 r, before the access, temporary, counts only"), reply.text.at (2));
        }

        TEST_METHOD (Save_Slookup_Sclear)
        {
            Reply       save;
            Reply       lookup;
            Reply       clear;
            FileIoData  file;
            SymbolData  symbols;



            file.path        = "out.bin";
            file.requested   = 16;
            file.transferred = 16;
            save.verb        = DebugVerb::SaveBinary;
            save.data        = file;

            symbols.symbols = { SymbolInfo { "COUT", 0xFDED } };
            lookup.verb     = DebugVerb::LookupSymbol;
            lookup.data     = symbols;

            clear.verb = DebugVerb::ClearSymbols;
            clear.data = MessageData { { "Cleared Main." } };

            AssertMatchesFixture (save,   "save.txt");
            AssertMatchesFixture (lookup, "slookup.txt");
            AssertMatchesFixture (clear,  "sclear.txt");
        }

        TEST_METHOD (Slookup_MarksAConstant)
        {
            Reply       lookup;
            SymbolData  symbols;



            symbols.symbols = { SymbolInfo { "WIDTH", 0x0028, SymbolTableId::User, true } };
            lookup.verb     = DebugVerb::LookupSymbol;
            lookup.data     = symbols;

            GSSquaredFormatter::Format (lookup);
            Assert::AreEqual ((size_t) 1, lookup.text.size());
            Assert::IsTrue   (lookup.text[0].ends_with ("0028: WIDTH (constant)"), TextEncoding::NarrowToWide (lookup.text[0]).c_str());
        }

        //  GSSquared's own deposit prints nothing; here it says what it wrote,
        //  as every change is confirmed.
        TEST_METHOD (Deposit_SaysWhatItWrote)
        {
            Reply  reply;



            reply.verb = DebugVerb::EnterBytes;
            reply.data = MakeMemory (0x300, { 0xA9, 0x41 });
            GSSquaredFormatter::Format (reply);

            Assert::AreEqual ((size_t) 1, reply.text.size());
            Assert::AreEqual (std::string ("Wrote 2 bytes at 00/0300"), reply.text[0]);
        }

        //  GSSquared's own nobp and nowatch print nothing; here they say
        //  which one they cleared.
        TEST_METHOD (ClearingOneBreakpointOrWatch_SaysWhich)
        {
            Reply  breakpoint;
            Reply  watch;



            breakpoint.verb = DebugVerb::ClearBreakpoint;
            breakpoint.data = MessageData { { "Breakpoint #0 cleared." } };
            watch.verb      = DebugVerb::ClearWatch;
            watch.data      = MessageData { { "Watch #0 cleared." } };

            GSSquaredFormatter::Format (breakpoint);
            GSSquaredFormatter::Format (watch);

            Assert::AreEqual (std::string ("Breakpoint #0 cleared."), breakpoint.text.at (0));
            Assert::AreEqual (std::string ("Watch #0 cleared."),      watch.text.at (0));
        }

        //  A reply kind GSSquared has no layout for keeps the AppleWin text,
        //  as the Monitor formatter does; errors too.
        TEST_METHOD (NoGSSquaredLayout_KeepsTheAppleWinText)
        {
            Reply  registers;
            Reply  error;



            registers.verb = DebugVerb::ShowRegisters;
            registers.data = RegistersData { { 0x0300, 0x41, 0, 0, 0xFF, 0x30 } };
            GSSquaredFormatter::Format (registers);

            error.SetError (CommandStatus::NotAvailable, "command not available", "MAP needs a IIgs.");
            GSSquaredFormatter::Format (error);

            Assert::IsTrue   (registers.text.front().starts_with ("A:41"));
            Assert::AreEqual (std::string ("Error: command not available"), error.text.front());
        }
    };
}
