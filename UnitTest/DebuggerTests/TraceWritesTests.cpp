#include "Pch.h"

#include "Debugger/AppleWinFormatter.h"
#include "Debugger/Handlers/TraceHandlers.h"
#include "Debugger/TraceRowText.h"
#include "Debugger/TraceWrites.h"
#include "HandlerTestRig.h"
#include "Ui/Debugger/SessionActions.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceWritesTests
//
//  Finding the instruction that wrote an address, through HISTORY FIND
//  WRITE: a store, and the stack writes of JSR, BRK and an interrupt.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (TraceWritesTests)
    {
    public:

        using Rig        = HandlerRig<TraceHandlers>;
        using MachineRig = MachineHandlerRig<TraceHandlers>;

        static constexpr Byte  kNop = 0xEA;
        static constexpr Byte  kBrk = 0x00;
        static constexpr Byte  kJsr = 0x20;

        static TraceRecord  MakeStacked (Byte opcode, Byte sp, TraceInterrupt interrupt = TraceInterrupt::None)
        {
            TraceRecord  record;



            record.opcode    = opcode;
            record.sp        = sp;
            record.interrupt = interrupt;
            return record;
        }

        static TraceRecord  MakeAccess (Word address, bool isWrite, uint64_t cycle = 0)
        {
            TraceRecord  record;



            record.cycles        = cycle;
            record.opcode        = kNop;
            record.hasAccess     = true;
            record.accessIsWrite = isWrite;
            record.accessAddress = address;
            return record;
        }

        //  Whether a record writes exactly the addresses in the stack page
        //  listed.
        static void  AssertPushes (const TraceRecord & record, std::vector<Word> expected, const wchar_t * what)
        {
            std::vector<Word>  written;



            for (Word address = 0x0100; address < 0x0200; address++)
            {
                if (TraceWrites::IsWriteTo (record, address))
                {
                    written.push_back (address);
                }
            }

            Assert::IsTrue (written == expected, what);
        }

        //  Reads and writes of $0300 and $0301, at the cycles 0, 10, 20...
        static void  Fill (Rig & rig)
        {
            rig.target.trace = { MakeAccess (0x0300, true,  0),
                                 MakeAccess (0x0301, true,  10),
                                 MakeAccess (0x0300, true,  20),
                                 MakeAccess (0x0300, false, 30) };
        }



        TEST_METHOD (AWriteMatchesAndAReadDoesNot)
        {
            TraceRecord  gone = MakeAccess (0x0300, true);



            gone.isAvailable = false;

            Assert::IsTrue  (TraceWrites::IsWriteTo (MakeAccess (0x0300, true),  0x0300));
            Assert::IsFalse (TraceWrites::IsWriteTo (MakeAccess (0x0300, true),  0x0301));
            Assert::IsFalse (TraceWrites::IsWriteTo (MakeAccess (0x0300, false), 0x0300));
            Assert::IsFalse (TraceWrites::IsWriteTo (gone,                       0x0300));
        }



        TEST_METHOD (EachPushIsAWrite)
        {
            AssertPushes (MakeStacked (kNop, 0xFF),                      {},                         L"no push");
            AssertPushes (MakeStacked (kJsr, 0xFF),                      { 0x01FE, 0x01FF },         L"JSR");
            AssertPushes (MakeStacked (kBrk, 0xFF),                      { 0x01FD, 0x01FE, 0x01FF }, L"BRK");
            AssertPushes (MakeStacked (kNop, 0xF0, TraceInterrupt::Irq), { 0x01F1, 0x01F2, 0x01F3 }, L"the interrupt before the handler's first instruction");
            AssertPushes (MakeStacked (kJsr, 0x00),                      { 0x0100, 0x01FF },         L"the stack pointer wraps");

            Assert::IsFalse (TraceWrites::IsWriteTo (MakeStacked (kJsr, 0xFF), 0x02FF), L"only in the stack page");
        }



        TEST_METHOD (AFindForAWriterIgnoresTheText)
        {
            TraceRowText    text  (nullptr, std::make_shared<const SymbolTable>());
            TraceFindQuery  query;



            query.writeAddress = 0x0300;
            text.SetQuery (query);

            Assert::IsTrue  (text.Matches (MakeAccess (0x0300, true)));
            Assert::IsFalse (text.Matches (MakeAccess (0x0300, false)));
        }



        TEST_METHOD (BackFindsTheNewestWriteAndListsTheNextCommand)
        {
            Rig                       rig;
            std::vector<std::string>  lines;



            Fill (rig);
            lines = rig.RunOk ("HISTORY FIND BACK WRITE $0300").text;

            Assert::AreEqual ((size_t) 2, lines.size());
            Assert::AreEqual (AppleWinFormatter::FormatTraceLine (rig.target.trace[2]), lines[0]);
            Assert::AreEqual (std::string ("To find the write before it, use HISTORY FIND BACK FROM 20 WRITE $0300."), lines[1]);
        }



        TEST_METHOD (OptionsCanFollowTheAddress)
        {
            Rig  rig;



            Fill (rig);

            Assert::AreEqual (AppleWinFormatter::FormatTraceLine (rig.target.trace[0]), rig.RunOk ("HISTORY FIND WRITE $0300 BACK FROM 20").text.at (0));
            Assert::AreEqual (AppleWinFormatter::FormatTraceLine (rig.target.trace[2]), rig.RunOk ("HISTORY FIND FROM 10 WRITE $0300").text.at (0));
        }



        TEST_METHOD (NoWriterIsReported)
        {
            Rig  rig;



            Fill (rig);

            Assert::AreEqual (std::string ("No instruction wrote $0400. Searched back to the start of history."), rig.RunOk ("HISTORY FIND BACK WRITE $0400").text.at (0));
            Assert::AreEqual (std::string ("No other instruction wrote $0300. Searched up to the newest instruction."), rig.RunOk ("HISTORY FIND MAX 5 WRITE $0300").text.back());
        }



        //  WRITE alone is text; after an address there is no text.
        TEST_METHOD (WriteAloneIsText)
        {
            Rig  rig;



            Fill (rig);

            Assert::AreEqual (std::string ("No matches"), rig.RunOk ("HISTORY FIND WRITE").text.at (0).substr (0, 10));
            (void) rig.RunFails ("HISTORY FIND WRITE $0300 JSR", "invalid arguments");
        }



        TEST_METHOD (TheMenusActionIsTheTypedCommand)
        {
            Rig             rig;
            DebuggerAction  action = SessionActions::GetFindWriter (0x0300, CommandMode::AppleWin);
            Reply           reply;



            Fill (rig);
            reply = rig.session.Execute (action.command);
            rig.session.FormatReply (reply);

            Assert::AreEqual (std::string ("HISTORY FIND BACK WRITE $0300"), action.echo);
            Assert::IsTrue   (action.isResult, L"the reply is listed");
            Assert::IsTrue   (reply.text == rig.RunOk (action.echo).text);
        }



        //  On a real machine: STA and STX to one address, then a JSR, whose
        //  return address is two writes in the stack page.
        TEST_METHOD (TheWriterIsFoundOnARealMachine)
        {
            MachineRig  rig;



            //  LDX #$FF, TXS, LDA #$41, STA $0400, STX $0400, JSR $0310
            rig.Load (0x0300, { 0xA2, 0xFF, 0x9A, 0xA9, 0x41, 0x8D, 0x00, 0x04, 0x8E, 0x00, 0x04, 0x20, 0x10, 0x03 }, 0x0300);
            rig.RunOk ("HISTORY ON");
            rig.RunOk ("T 6");

            Assert::IsTrue (rig.RunOk ("HISTORY FIND WRITE $0400").text.at (0).find      ("STA") != std::string::npos, L"the oldest");
            Assert::IsTrue (rig.RunOk ("HISTORY FIND BACK WRITE $0400").text.at (0).find ("STX") != std::string::npos, L"the newest");
            Assert::IsTrue (rig.RunOk ("HISTORY FIND BACK WRITE $01FF").text.at (0).find ("JSR") != std::string::npos, L"the first push");
            Assert::IsTrue (rig.RunOk ("HISTORY FIND BACK WRITE $01FE").text.at (0).find ("JSR") != std::string::npos, L"the second push");
        }
    };
}
