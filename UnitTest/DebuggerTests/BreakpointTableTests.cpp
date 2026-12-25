#include "Pch.h"

#include "Debugger/BreakpointTable.h"
#include "MockExpressionContext.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTableTests
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (BreakpointTableTests)
    {
    public:

        static constexpr Byte  kNop = 0xEA;
        static constexpr Byte  kLda = 0xA9;
        static constexpr Byte  kBrk = 0x00;



        static Expression Parse (const std::string & text)
        {
            Expression   expression;
            std::string  error;



            Assert::AreEqual (S_OK, DebugExpressionEvaluator::Parse (text, expression, error));
            return expression;
        }



        TEST_METHOD (AddressAndRange_Match)
        {
            int                    nextId = 0;
            BreakpointTable        table (nextId);
            MockExpressionContext  context;
            int                    hitId  = -1;



            table.AddAddress (0x0300, 0x0300);
            table.AddAddress (0x0400, 0x040F);

            Assert::IsTrue   (table.IsAddressHit (0x0300));
            Assert::IsTrue   (table.IsAddressHit (0x0405));
            Assert::IsFalse  (table.IsAddressHit (0x0410));
            Assert::IsTrue   (table.TryMatchBeforeInstruction (0x0405, kNop, context, hitId));
            Assert::AreEqual (1, hitId);
            Assert::IsFalse  (table.TryMatchBeforeInstruction (0x0301, kNop, context, hitId));
        }



        TEST_METHOD (SeveralAddresses_OneEntryStopsAtEach)
        {
            int                    nextId = 0;
            BreakpointTable        table (nextId);
            MockExpressionContext  context;
            Breakpoint             entry;
            int                    id     = table.AddAddresses ({ 0x2101, 0x20FA, 0x2101 });
            int                    hitId  = -1;



            Assert::AreEqual ((size_t) 1, table.GetAll().size());
            Assert::IsTrue   (table.TryFind (id, entry));
            Assert::AreEqual ((Word) 0x20FA, entry.first, L"the lowest address is first");
            Assert::AreEqual ((size_t) 1, entry.moreAddresses.size(), L"a repeated address is kept once");
            Assert::AreEqual ((Word) 0x2101, entry.moreAddresses[0]);
            Assert::IsTrue   (table.IsAddressHit (0x2101));
            Assert::IsFalse (table.IsAddressHit (0x20FD));
            Assert::IsTrue   (table.TryMatchBeforeInstruction (0x2101, kNop, context, hitId));
            Assert::IsTrue   (table.TryMatchBeforeInstruction (0x20FA, kNop, context, hitId));
            Assert::AreEqual ((uint32_t) 2, table.GetAll()[0].hits, L"one hit count for both addresses");
        }


        TEST_METHOD (Ids_SharedCounter_NotReused)
        {
            int              nextId = 5;
            BreakpointTable  table (nextId);
            int              first  = 0;
            int              second = 0;
            int              third  = 0;



            first  = table.AddAddress (0x0300, 0x0300);
            second = table.AddOpcode  (kLda);

            Assert::IsTrue (table.TryClear (first));
            Assert::IsFalse (table.TryClear (first));

            third = table.AddBrk();

            Assert::AreEqual (5, first);
            Assert::AreEqual (6, second);
            Assert::AreEqual (7, third);
            Assert::AreEqual (8, nextId);
        }



        TEST_METHOD (EnableDisable_UpdatesBitmap)
        {
            int                    nextId = 0;
            BreakpointTable        table (nextId);
            MockExpressionContext  context;
            int                    id     = table.AddAddress (0x0300, 0x0300);
            int                    hitId  = -1;



            Assert::IsTrue  (table.TrySetEnabled (id, false));
            Assert::IsFalse (table.IsAddressHit (0x0300));
            Assert::IsFalse (table.TryMatchBeforeInstruction (0x0300, kNop, context, hitId));
            Assert::IsFalse (table.HasEnabledStopCondition());

            Assert::IsTrue  (table.TrySetEnabled (id, true));
            Assert::IsTrue  (table.IsAddressHit (0x0300));
            Assert::IsTrue  (table.HasEnabledStopCondition());
            Assert::IsFalse (table.TrySetEnabled (99, true));
        }



        TEST_METHOD (HitCount_Increments)
        {
            int                    nextId = 0;
            BreakpointTable        table (nextId);
            MockExpressionContext  context;
            int                    hitId  = -1;



            table.AddAddress (0x0300, 0x0300);
            table.TryMatchBeforeInstruction (0x0300, kNop, context, hitId);
            table.TryMatchBeforeInstruction (0x0300, kNop, context, hitId);

            Assert::AreEqual ((uint32_t) 2, table.GetAll()[0].hits);
        }



        //  A condition with a C variable in it is evaluated as C, even when
        //  035's grammar reads it too, and one only C's grammar reads is kept
        //  for C.
        TEST_METHOD (CCondition_EvaluatesAsC)
        {
            int                    nextId  = 0;
            BreakpointTable        table (nextId);
            MockExpressionContext  context;
            Expression             cOnly;
            std::string            error;
            int                    hitId   = -1;



            Assert::AreEqual (S_OK, DebugExpressionEvaluator::ParseCondition ("grid[1][2] == 60", cOnly, error));
            Assert::IsTrue   (cOnly.isC);
            Assert::IsTrue   (cOnly.postfix.empty());
            Assert::IsFalse  (Parse ("10 + 5").isC);

            table.AddAddress (0x1000, 0x1000, Parse ("bounces > 10"));
            table.AddAddress (0x2000, 0x2000, cOnly);

            context.cValues["bounces > 10"]     = 0;
            context.cValues["grid[1][2] == 60"] = 1;
            Assert::IsFalse  (table.TryMatchBeforeInstruction (0x1000, kNop, context, hitId), L"read as C, not as 035's symbol and hex");
            Assert::IsTrue   (table.TryMatchBeforeInstruction (0x2000, kNop, context, hitId));
            Assert::AreEqual (1, table.GetLastConditionValue().value_or (0));

            context.cValues["bounces > 10"] = 1;
            Assert::IsTrue   (table.TryMatchBeforeInstruction (0x1000, kNop, context, hitId));
        }



        //  A C condition that can't be evaluated stops, with the reason.
        TEST_METHOD (CConditionThatFails_StopsWithTheReason)
        {
            int                    nextId  = 0;
            BreakpointTable        table (nextId);
            MockExpressionContext  context;
            int                    id      = table.AddAddress (0x1000, 0x1000, Parse ("b > 1"));
            int                    hitId   = -1;



            context.cErrors["b > 1"] = "The expression divides by zero.";
            Assert::IsTrue   (table.TryMatchBeforeInstruction (0x1000, kNop, context, hitId));
            Assert::AreEqual (id, hitId);
            Assert::AreEqual (std::string ("The expression divides by zero."), table.GetLastConditionError());
            Assert::IsFalse  (table.GetLastConditionValue().has_value());

            context.cErrors.clear();
            context.cValues["b > 1"] = 1;
            Assert::IsTrue   (table.TryMatchBeforeInstruction (0x1000, kNop, context, hitId));
            Assert::IsTrue   (table.GetLastConditionError().empty());
        }



        //  A C variable out of scope at the hit is a condition not met. One
        //  message has the reason, however many times the address is passed,
        //  and another after the condition is set again.
        TEST_METHOD (CConditionOutOfScope_DoesNotStopAndHasOneMessage)
        {
            int                       nextId  = 0;
            BreakpointTable           table (nextId);
            MockExpressionContext     context;
            int                       id      = table.AddAddress (0x1000, 0x1000, Parse ("b > 1"));
            int                       hitId   = -1;
            std::vector<std::string>  logs;



            context.cErrors["b > 1"] = "'b' isn't in scope here";
            context.cError           = IDebugExpressionContext::kNotInScope;

            Assert::IsFalse  (table.TryMatchBeforeInstruction (0x1000, kNop, context, hitId));
            Assert::IsFalse  (table.TryMatchBeforeInstruction (0x1000, kNop, context, hitId));
            Assert::AreEqual (0u, table.GetAll().at (0).hits);

            logs = table.TakeLogs();
            Assert::AreEqual ((size_t) 1, logs.size());
            Assert::AreEqual (std::string ("Breakpoint #0 didn't stop: IF b > 1 can't be evaluated: 'b' isn't in scope here."), logs.at (0));

            Assert::IsTrue   (table.TrySetCondition (id, Parse ("b > 1")));
            Assert::IsFalse  (table.TryMatchBeforeInstruction (0x1000, kNop, context, hitId));
            Assert::AreEqual ((size_t) 1, table.TakeLogs().size());

            context.cErrors.clear();
            context.cValues["b > 1"] = 1;
            Assert::IsTrue   (table.TryMatchBeforeInstruction (0x1000, kNop, context, hitId));
        }



        //  A condition only C's grammar reads, with the C debug information
        //  it was written for not loaded, stops with the reason too.
        TEST_METHOD (CConditionWithNoDebugInformation_StopsWithTheReason)
        {
            int                    nextId  = 0;
            BreakpointTable        table (nextId);
            MockExpressionContext  context;
            Expression             cOnly;
            std::string            error;
            int                    hitId   = -1;



            Assert::AreEqual (S_OK, DebugExpressionEvaluator::ParseCondition ("grid[1][2] == 60", cOnly, error));
            Assert::IsTrue   (cOnly.isC);

            table.AddAddress (0x1000, 0x1000, cOnly);

            Assert::IsTrue   (table.TryMatchBeforeInstruction (0x1000, kNop, context, hitId));
            Assert::AreEqual (std::string ("It is a C expression, and no C debug information for it is loaded."), table.GetLastConditionError());
        }



        TEST_METHOD (OpcodeBrkAndCondition_Match)
        {
            int                    nextId  = 0;
            BreakpointTable        table (nextId);
            MockExpressionContext  context;
            int                    opcodeId = table.AddOpcode (kLda);
            int                    brkId    = table.AddBrk();
            int                    condId   = table.AddCondition (Parse ("A=0"));
            int                    hitId    = -1;



            Assert::IsTrue   (table.TryMatchBeforeInstruction (0x1234, kLda, context, hitId));
            Assert::AreEqual (opcodeId, hitId);

            Assert::IsTrue   (table.TryMatchBeforeInstruction (0x1234, kBrk, context, hitId));
            Assert::AreEqual (brkId, hitId);

            Assert::IsFalse  (table.TryMatchBeforeInstruction (0x1234, kNop, context, hitId));

            context.registers["A"] = 0;
            Assert::IsTrue   (table.TryMatchBeforeInstruction (0x1234, kNop, context, hitId));
            Assert::AreEqual (condId, hitId);
        }



        //  An opcode, BRK or interrupt entry with an IF expression stops only
        //  while the expression is true.
        TEST_METHOD (OpcodeBrkAndInterrupt_TakeACondition)
        {
            int                    nextId   = 0;
            BreakpointTable        table (nextId);
            MockExpressionContext  context;
            int                    opcodeId = table.AddOpcode (kLda);
            int                    brkId    = table.AddBrk();
            int                    irqId    = table.AddInterrupt();
            int                    hitId    = -1;



            table.TrySetCondition (opcodeId, Parse ("A=1"));
            table.TrySetCondition (brkId,    Parse ("A=1"));
            table.TrySetCondition (irqId,    Parse ("A=1"));

            context.registers["A"] = 0;
            Assert::IsFalse (table.TryMatchBeforeInstruction (0x1234, kLda, context, hitId));
            Assert::IsFalse (table.TryMatchBeforeInstruction (0x1234, kBrk, context, hitId));
            Assert::IsFalse (table.TryMatchInterrupt (context, hitId));

            context.registers["A"] = 1;
            Assert::IsTrue   (table.TryMatchBeforeInstruction (0x1234, kLda, context, hitId));
            Assert::AreEqual (opcodeId, hitId);
            Assert::IsTrue   (table.TryMatchBeforeInstruction (0x1234, kBrk, context, hitId));
            Assert::AreEqual (brkId, hitId);
            Assert::IsTrue   (table.TryMatchInterrupt (context, hitId));
            Assert::AreEqual (irqId, hitId);
        }



        TEST_METHOD (AddressChecked_BeforeOpcode)
        {
            int                    nextId = 0;
            BreakpointTable        table (nextId);
            MockExpressionContext  context;
            int                    hitId  = -1;



            table.AddOpcode (kLda);
            table.AddAddress (0x0300, 0x0300);

            Assert::IsTrue   (table.TryMatchBeforeInstruction (0x0300, kLda, context, hitId));
            Assert::AreEqual (1, hitId);
        }



        TEST_METHOD (Interrupt_NeverMatchesBeforeInstruction)
        {
            int                    nextId = 0;
            BreakpointTable        table (nextId);
            MockExpressionContext  context;
            int                    hitId  = -1;



            table.AddInterrupt();

            Assert::IsTrue   (table.HasEnabledStopCondition());
            Assert::IsFalse  (table.TryMatchBeforeInstruction (0xC000, kNop, context, hitId));
            Assert::AreEqual ((size_t) 1, table.GetAll().size());
        }



        TEST_METHOD (CountsOnlyEntriesAfterAStop_StillCount)
        {
            int                    nextId  = 0;
            BreakpointTable        table (nextId);
            MockExpressionContext  context;
            int                    hitId   = -1;
            int                    stopper = table.AddAddress (0x0300, 0x0300);
            int                    counter = table.AddAddress (0x0300, 0x0300);
            int                    opcode  = table.AddOpcode (kNop);



            table.TrySetFlags (counter, false, false);
            table.TrySetFlags (opcode,  false, false);

            Assert::IsTrue   (table.TryMatchBeforeInstruction (0x0300, kNop, context, hitId));
            Assert::AreEqual (stopper, hitId);
            Assert::AreEqual ((uint32_t) 1, table.GetAll()[1].hits, L"the counts-only address entry");
            Assert::AreEqual ((uint32_t) 1, table.GetAll()[2].hits, L"the counts-only opcode entry");
        }



        TEST_METHOD (UnreadableOpcode_MatchesNoBrkEntry)
        {
            int                    nextId = 0;
            BreakpointTable        table (nextId);
            MockExpressionContext  context;
            int                    hitId  = -1;



            table.AddBrk();

            Assert::IsFalse  (table.TryMatchBeforeInstruction (0xC000, std::nullopt, context, hitId));
            Assert::AreEqual ((uint32_t) 0, table.GetAll()[0].hits);
        }



        TEST_METHOD (ClearAll_EmptiesBitmap)
        {
            int              nextId = 0;
            BreakpointTable  table (nextId);



            table.AddAddress (0x0000, 0xFFFF);
            table.ClearAll();

            Assert::IsFalse (table.IsAddressHit (0x8000));
            Assert::IsFalse (table.HasEnabledStopCondition());
        }



        static DiskBreakSpec MakeRead (Byte sector)
        {
            DiskBreakSpec  spec;



            spec.event  = DiskEvent::SectorRead;
            spec.track  = 0x11;
            spec.sector = sector;
            return spec;
        }



        //  Every disk entry the event matches counts the hit; the lowest id
        //  of the ones that stop is reported, and a count-only entry counts
        //  and does not stop.
        TEST_METHOD (DiskEntries_CountEveryMatch_AndReportTheLowestStoppingId)
        {
            int                     nextId  = 0;
            BreakpointTable         table (nextId);
            MockExpressionContext   context;
            int                     hitId   = -1;
            std::optional<int32_t>  value;
            int                     counts  = 0;
            int                     first   = 0;
            int                     second  = 0;
            int                     other   = 0;
            auto                    isZero  = [] (const Breakpoint & entry) { return entry.disk->sector == 0; };



            counts = table.AddDisk (MakeRead (0));
            first  = table.AddDisk (MakeRead (0));
            second = table.AddDisk (MakeRead (0));
            other  = table.AddDisk (MakeRead (1));
            Assert::IsTrue (table.TrySetFlags (counts, false, false));

            Assert::IsTrue   (table.TryMatchDisk (isZero, context, hitId, value));
            Assert::AreEqual (first, hitId, L"the lowest id that stops");

            for (const Breakpoint & entry : table.GetAll())
            {
                Assert::AreEqual (entry.id == other ? 0u : 1u, entry.hits, L"each match counted once");
            }

            Assert::IsTrue (table.IsDiskStop (isZero, context));
            Assert::AreEqual (1u, table.GetAll()[1].hits, L"a replay counts nothing");
            (void) second;
        }

        TEST_METHOD (DiskEntries_AFalseConditionNeitherStopsNorCounts)
        {
            int                     nextId = 0;
            BreakpointTable         table (nextId);
            MockExpressionContext   context;
            int                     hitId  = -1;
            std::optional<int32_t>  value;



            table.AddDisk (MakeRead (0), Parse ("1 == 2"));

            Assert::IsFalse  (table.TryMatchDisk ([] (const Breakpoint &) { return true; }, context, hitId, value));
            Assert::AreEqual (0u, table.GetAll()[0].hits);
        }

        //  A copy, an adoption and a find have the spec; an RWTS
        //  breakpoint takes the routine its vector leads to, and no other
        //  disk kind does.
        TEST_METHOD (DiskEntries_KeepTheirSpec_AndOnlyCallsResolve)
        {
            int              nextId = 0;
            BreakpointTable  table (nextId);
            DiskBreakSpec    rwts;
            Breakpoint       found;
            int              read   = 0;
            int              call   = 0;
            int              copy   = 0;



            rwts.event   = DiskEvent::RwtsCall;
            rwts.command = 1;

            read = table.AddDisk (MakeRead (5));
            call = table.AddDisk (rwts);

            Assert::IsTrue  (table.TrySetResolved (call, (Word) 0xBD00));
            Assert::IsFalse (table.TrySetResolved (read, (Word) 0xBD00), L"a sector read has no routine");

            Assert::IsTrue (table.TryFind (call, found));
            Assert::IsTrue (found.disk == rwts && found.resolved == (Word) 0xBD00);

            copy = table.AddCopy (found);
            Assert::IsTrue (table.TryFind (copy, found));
            Assert::IsTrue (found.disk == rwts, L"a copy has the spec");

            Assert::IsTrue  (table.TryClear (read));
            found.id = read;
            found.disk = MakeRead (5);
            Assert::IsTrue  (table.TryAdopt (found));
            Assert::IsTrue  (table.TryFind (read, found));
            Assert::IsTrue  (found.disk == MakeRead (5), L"an adopted entry has the spec");
        }
    };
}
