#include "Pch.h"

#include "Debugger/DebugZ80.h"
#include "Debugger/Handlers/TraceHandlers.h"
#include "Debugger/Reverse/ReverseController.h"
#include "Debugger/Reverse/ReverseHost.h"
#include "Debugger/TraceColumns.h"
#include "Debugger/TraceEntryFilter.h"
#include "Debugger/TraceLookahead.h"
#include "Debugger/TraceRecordContext.h"
#include "Debugger/TraceWrites.h"
#include "HResultAssert.h"
#include "MockExpressionContext.h"
#include "Shell/DebugEventLogs.h"
#include "TestHelpers.h"
#include "Z80MachineRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Z80TraceTests
//
//  The Z80's instructions in the trace: their order among the 6502's, the ones
//  rebuilt from history, the text of a row, and the searches.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (Z80TraceTests)
    {
    public:

        using Card  = Z80MachineRig::Card;
        using Steps = std::vector<std::pair<DebugProcessor, Word>>;

        static constexpr Card  kCards[]  = { Card::SoftCard, Card::ZRam, Card::Premium };
        static constexpr Card  kShared[] = { Card::SoftCard, Card::ZRam };



        struct Rig : Z80MachineRig
        {
            explicit Rig (Card which) : Z80MachineRig (which)
            {
                Byte  slotPage = (Byte) (card == Card::ZRam ? 0xC7 : 0xC4);
                Byte  z80Page  = (Byte) (card == Card::ZRam ? 0xE7 : 0xE4);



                //  On a Premium SoftCard IIe both processors run, so the store
                //  that ends the Z80's turn is to memory.
                if (card == Card::Premium)
                {
                    z80Page = 0x21;
                }

                PutZ80 (0x0000, { 0x3E, 0x01,                   // 0000  LD A,$01
                                  0xC6, 0x05,                   // 0002  ADD A,$05
                                  0x32, 0x00, 0x20,             // 0004  LD ($2000),A
                                  0xDD, 0x21, 0x34, 0x12,       // 0007  LD IX,$1234
                                  0x32, 0x00, z80Page,          // 000B  LD ($E400),A
                                  0x18, 0xF0 });                // 000E  JR $0000

                if (card == Card::Premium)
                {
                    Load (kMain, { 0xE6, 0x06, 0x4C, 0x00, 0x03 }, kMain);
                    machine.GetMemoryBus().WriteByte (PremiumSoftCard::kRegisterAddress, PremiumSoftCard::kRun | PremiumSoftCard::kNotReset);
                }
                else
                {
                    Load (kMain, { 0x8D, 0x00, slotPage,        // 0300  STA $C400
                                   0x4C, 0x00, 0x03 }, kMain);  // 0303  JMP $0300
                }
            }

            CpuTrace & GetTrace() { return machine.GetCpu()->GetCpu6502()->GetTrace(); }

            Steps GetEntries()
            {
                CpuTrace::Entry  entry = {};
                Steps            steps;



                for (size_t i = 0; i < GetTrace().GetSize(); i++)
                {
                    Assert::IsTrue (GetTrace().TryGetEntry (i, entry));
                    steps.emplace_back (entry.processor, entry.pc);
                }

                return steps;
            }

            Reply Step (int count)
            {
                RunOk ("HISTORY ON");

                for (int i = 0; i < count; i++)
                {
                    (void) machine.GetRunner().StepOne();
                }

                return RunOk (std::format ("HISTORY LAST {}", count));
            }
        };



        static std::wstring  On (Card card, const char * what) { return TextEncoding::NarrowToWide (std::format ("{} on card {}", what, (int) card)); }



        static std::string  GetLine (const Reply & reply, const std::string & text)
        {
            for (const std::string & line : reply.text)
            {
                if (line.find (text) != std::string::npos)
                {
                    return line;
                }
            }

            return std::string();
        }



        //  One processor runs at a time, so the instructions of each turn are
        //  together.
        TEST_METHOD (OnASharedBus_TheEntriesAreInTheOrderTheInstructionsRan)
        {
            static constexpr DebugProcessor  k6502 = DebugProcessor::M6502;
            static constexpr DebugProcessor  kZ80  = DebugProcessor::Z80;
            const Steps                      expected =
            {
                { k6502, 0x0300 },
                { kZ80,  0x0000 }, { kZ80,  0x0002 }, { kZ80, 0x0004 }, { kZ80, 0x0007 }, { kZ80, 0x000B },
                { k6502, 0x0303 }, { k6502, 0x0300 },
                { kZ80,  0x000E }, { kZ80,  0x0000 },
            };



            for (Card card : kShared)
            {
                Rig  rig (card);



                (void) rig.Step ((int) expected.size());
                Assert::IsTrue (rig.GetEntries() == expected, On (card, "the order").c_str());
            }
        }



        //  Each step is the instruction that the processor about to run is at.
        TEST_METHOD (EveryStepIsOneEntry_OfTheProcessorThatRan)
        {
            static constexpr int  kSteps = 2000;



            for (Card card : kCards)
            {
                Rig    rig (card);
                Steps  expected;



                rig.RunOk ("HISTORY ON");

                for (int i = 0; i < kSteps; i++)
                {
                    DebugZ80  z80 = DebugZ80::Find (rig.machine);
                    Word      pc  = z80.isNext ? z80.cpu->GetRegisters().pc : rig.machine.GetCpu()->GetPC();



                    expected.emplace_back (z80.isNext ? DebugProcessor::Z80 : DebugProcessor::M6502, pc);
                    (void) rig.machine.GetRunner().StepOne();
                }

                Assert::IsTrue (rig.GetEntries() == expected, On (card, "the order").c_str());

                for (DebugProcessor processor : { DebugProcessor::M6502, DebugProcessor::Z80 })
                {
                    Assert::IsTrue (std::ranges::count (expected, processor, &Steps::value_type::first) > kSteps / 10, On (card, "both processors ran").c_str());
                }
            }
        }



        //  Each entry history rebuilds matches the live one, added as the
        //  instruction ran.
        TEST_METHOD (TheEntriesRebuiltFromHistoryAreTheLiveOnes)
        {
            static constexpr uint64_t  kCycles = 300'000;
            static constexpr size_t    kRing   = 20'000;



            for (Card card : kCards)
            {
                Rig                             rig        (card);
                ReverseController               controller (rig.machine);
                DebugEventLogs                  logs       (rig.machine);
                std::vector<TraceHistoryEntry>  rebuilt;
                CpuTrace::Entry                 live       = {};
                uint64_t                        position   = 0;
                size_t                          z80s       = 0;



                AssertSucceeded (controller.Start (ReverseSettings()), L"Start");
                logs.Start (&controller);
                logs.GetTraceHistory().SetIsStopped ([] { return true; });

                rig.machine.GetCpu()->EnableTrace (kRing);
                rig.machine.GetRunner().RunCycles (kCycles);
                AssertSucceeded (controller.GetKeyframes().WaitForPending(), L"WaitForPending");

                position = rig.machine.GetRunner().GetPosition();
                Assert::IsTrue   (logs.GetTraceHistory().TryGetEntries (position - kRing, position, rebuilt), On (card, "history rebuilds them").c_str());
                Assert::AreEqual (kRing, rebuilt.size());

                for (size_t i = 0; i < kRing; i++)
                {
                    std::wstring  where = On (card, std::format ("entry {}", i).c_str());



                    Assert::IsTrue (rig.GetTrace().TryGetEntry (i, live), where.c_str());
                    Assert::IsTrue (rebuilt[i].isAvailable, where.c_str());
                    Assert::IsTrue (IsSame (live, rebuilt[i].entry), where.c_str());

                    z80s += live.processor == DebugProcessor::Z80 ? 1 : 0;
                }

                Assert::IsTrue (z80s > kRing / 10 && z80s < kRing, On (card, "both processors ran").c_str());

                logs.Stop();
                controller.Stop();
            }
        }



        //  After a seek, the trace pane's rows come from the replay of the
        //  current stretch.
        TEST_METHOD (BehindLive_TheRowsAreTheLiveOnes)
        {
            static constexpr uint64_t  kCycles = 60'000;
            static constexpr size_t    kRing   = 2'000;
            static constexpr size_t    kBack   = 100;
            static constexpr size_t    kRows   = 50;



            for (Card card : kCards)
            {
                Rig                       rig    (card);
                ReverseHost               host   (rig.machine);
                ReverseResult             result;
                std::vector<TraceRecord>  rows;
                CpuTrace::Entry           live[kRows];
                size_t                    z80s   = 0;



                AssertSucceeded (host.StartRecording (ReverseHost::MakeSettings (16, 1)), L"StartRecording");
                rig.machine.GetCpu()->EnableTrace (kRing);
                rig.machine.GetRunner().RunCycles (kCycles);

                for (size_t i = 0; i < kRows; i++)
                {
                    Assert::IsTrue (rig.GetTrace().TryGetEntry (kRing - kBack - kRows + i, live[i]));
                }

                AssertSucceeded (host.Execute (ReverseCommand::Seek, rig.machine.GetRunner().GetPosition() - kBack, nullptr, result), L"Seek");
                host.GetRecentTrace (kRows, rows);
                Assert::AreEqual (kRows, rows.size(), On (card, "the rows").c_str());

                for (size_t i = 0; i < kRows; i++)
                {
                    std::wstring  where = On (card, std::format ("row {}", i).c_str());



                    Assert::AreEqual (live[i].cycles, rows[i].cycles, where.c_str());
                    Assert::AreEqual ((int) live[i].pc, (int) rows[i].pc, where.c_str());
                    Assert::IsTrue   (live[i].processor == rows[i].processor, where.c_str());
                    Assert::AreEqual ((int) live[i].opcode, (int) rows[i].opcode, where.c_str());

                    if (live[i].processor == DebugProcessor::Z80)
                    {
                        z80s++;
                        Assert::AreEqual ((int) live[i].op3, (int) rows[i].op3, where.c_str());
                        Assert::IsTrue   (live[i].z80 == rows[i].z80, where.c_str());
                    }
                }

                Assert::IsTrue (z80s > 0 && z80s < kRows, On (card, "both processors ran").c_str());
            }
        }



        static bool  IsSame (const CpuTrace::Entry & a, const CpuTrace::Entry & b)
        {
            bool  isSame = a.cycles == b.cycles && a.pc == b.pc && a.processor == b.processor && a.opcode == b.opcode && a.op1 == b.op1 && a.op2 == b.op2 && a.op3 == b.op3;



            if (a.processor == DebugProcessor::Z80)
            {
                return isSame && a.z80 == b.z80;
            }

            return isSame && a.m6502.a == b.m6502.a && a.m6502.x == b.m6502.x && a.m6502.y == b.m6502.y && a.m6502.sp == b.m6502.sp && a.m6502.p == b.m6502.p;
        }



        //  LD IX,$1234 is after the ADD, so A is $06.
        TEST_METHOD (ARowHasTheZ80sTextAndRegisters)
        {
            for (Card card : kCards)
            {
                Rig          rig   (card);
                Reply        reply = rig.Step (40);
                std::string  load  = GetLine (reply, "LD IX,$1234");
                std::string  jump  = GetLine (reply, "JMP $0300");



                Assert::IsTrue (load.find ("  Z80    0007  DD 21 34 12  ") != std::string::npos, TextEncoding::NarrowToWide (load).c_str());
                Assert::IsTrue (load.find ("AF=06") != std::string::npos && load.find (" IX=") != std::string::npos, TextEncoding::NarrowToWide (load).c_str());
                Assert::IsTrue (jump.find (card == Card::ZRam ? "  65C02  030" : "  6502   030") != std::string::npos, TextEncoding::NarrowToWide (jump).c_str());
                Assert::IsTrue (jump.find (" Y=")            != std::string::npos, TextEncoding::NarrowToWide (jump).c_str());
            }
        }



        //  An interrupt is the 6502's, so its mark is for the 6502's next
        //  instruction, not a Z80 one ahead of it.
        TEST_METHOD (AZ80EntryDoesNotTakeAnInterruptsMark)
        {
            Rig              rig   (Card::Premium);
            DebugZ80         z80   = DebugZ80::Find (rig.machine);
            CpuTrace       & trace = rig.GetTrace();
            CpuTrace::Entry  entry = {};



            rig.machine.GetCpu()->EnableTrace (8);
            trace.MarkInterrupt (CpuTrace::kIntrIrq);
            trace.PushZ80 (*z80.cpu);
            (void) trace.PushNext();

            Assert::IsTrue   (trace.TryGetEntry (0, entry));
            Assert::IsTrue   (entry.processor == DebugProcessor::Z80);
            Assert::IsTrue   (trace.TryGetEntry (1, entry));
            Assert::AreEqual ((int) CpuTrace::kIntrIrq, (int) entry.m6502.intr);
        }



        //  The Z80's accesses are on the 6502's bus with a SoftCard. None of
        //  them is an access of the 6502 instruction ahead of it.
        TEST_METHOD (TheZ80sAccessesAreNotInAnyEntry)
        {
            Rig    rig   (Card::SoftCard);
            Reply  reply = rig.Step (6);



            for (const TraceRecord & record : std::get<TraceData> (reply.data).entries)
            {
                Assert::AreEqual (record.processor == DebugProcessor::M6502, record.hasAccess);
                Assert::IsTrue   (!record.hasAccess || record.accessAddress == 0xC400);
            }
        }



        //  LD ($2000),A writes the 6502's $3000 on a shared bus. With a Premium
        //  SoftCard IIe the Z80 has separate memory.
        TEST_METHOD (AWriteSearch_FindsTheZ80Instruction)
        {
            for (Card card : kCards)
            {
                Rig          rig    (card);
                std::string  z80;
                std::string  m6502;



                (void) rig.Step (60);

                z80   = rig.RunOk ("Z80:HISTORY FIND BACK WRITE $2000").text.at (0);
                m6502 = rig.RunOk ("M6502:HISTORY FIND BACK WRITE $3000").text.at (0);

                Assert::IsTrue   (z80.find ("LD ($2000),A") != std::string::npos, On (card, z80.c_str()).c_str());
                Assert::AreEqual (card != Card::Premium, m6502.find ("LD ($2000),A") != std::string::npos, On (card, m6502.c_str()).c_str());

                z80 = rig.RunOk ("Z80:HISTORY FIND BACK WRITE $4000").text.back();
                Assert::IsTrue (z80.starts_with ("No instruction wrote Z80:$4000."), On (card, z80.c_str()).c_str());
            }
        }



        TEST_METHOD (IsWriteTo_FollowsTheZ80sRegisters)
        {
            TraceRecord  push;
            TraceRecord  copy;
            TraceRecord  read;



            push.processor = DebugProcessor::Z80;
            push.opcode    = 0xC5;                      // PUSH BC
            push.z80.sp    = 0x3000;

            copy.processor = DebugProcessor::Z80;
            copy.opcode    = 0xED;                      // LDIR
            copy.op1       = 0xB0;
            copy.z80.de    = 0x4000;
            copy.z80.bc    = 0x0002;

            read.processor = DebugProcessor::Z80;
            read.opcode    = 0x3A;                      // LD A,($2000)
            read.op2       = 0x20;

            Assert::IsTrue  (TraceWrites::IsWriteTo (push, { std::nullopt, (Word) 0x2FFF }));
            Assert::IsTrue  (TraceWrites::IsWriteTo (push, { std::nullopt, (Word) 0x2FFE }));
            Assert::IsFalse (TraceWrites::IsWriteTo (push, { std::nullopt, (Word) 0x3000 }));
            Assert::IsFalse (TraceWrites::IsWriteTo (push, (Word) 0x2FFF), L"an address only the 6502 has");
            Assert::IsTrue  (TraceWrites::IsWriteTo (copy, { std::nullopt, (Word) 0x4000 }));
            Assert::IsFalse (TraceWrites::IsWriteTo (read, { std::nullopt, (Word) 0x2000 }));
        }



        //  Between the last two times the Z80 got to the address.
        TEST_METHOD (Hits_AreTheBreakpointsProcessors)
        {
            Rig          rig (Card::SoftCard);
            std::string  text;



            (void) rig.Step (40);
            rig.RunOk ("Z80:BP 0007");
            rig.RunOk ("BP 0007");

            text = rig.RunOk ("HISTORY SAVE trace.txt HITS 0 COLUMNS CPU,PC").text.at (0);
            text = rig.files.PeekContent (L"C:\\Work\\trace.txt");

            Assert::IsTrue  (text.starts_with ("Z80    0007"), TextEncoding::NarrowToWide (text).c_str());
            Assert::IsTrue  (text.find ("0007", 11) == std::string::npos, L"up to the next one");

            rig.RunFails ("HISTORY SAVE trace.txt HITS 1", "too few hits");
        }



        TEST_METHOD (Save_HasOneProcessorsRows)
        {
            for (Card card : kCards)
            {
                Rig          rig (card);
                std::string  both;
                std::string  z80;
                std::string  m6502;



                (void) rig.Step (40);
                rig.RunOk ("HISTORY SAVE both.txt COLUMNS CPU,PC");
                rig.RunOk ("HISTORY SAVE z80.txt COLUMNS CPU,PC CPU Z80");
                rig.RunOk ("HISTORY SAVE 6502.txt COLUMNS CPU,PC CPU 6502");

                both  = rig.files.PeekContent (L"C:\\Work\\both.txt");
                z80   = rig.files.PeekContent (L"C:\\Work\\z80.txt");
                m6502 = rig.files.PeekContent (L"C:\\Work\\6502.txt");

                Assert::IsTrue   (!z80.empty() && !m6502.empty(), On (card, "both have rows").c_str());
                Assert::IsTrue   (z80.find ("65")    == std::string::npos, On (card, z80.c_str()).c_str());
                Assert::IsTrue   (m6502.find ("Z80") == std::string::npos, On (card, m6502.c_str()).c_str());
                Assert::AreEqual (both.size(), z80.size() + m6502.size(), On (card, "every row is in one of them").c_str());
            }

        }



        TEST_METHOD (Save_WithNoZ80_ItsRowsAreAnError)
        {
            HandlerRig<TraceHandlers>  rig;



            rig.target.trace.push_back (TraceRecord());
            rig.RunFails ("HISTORY SAVE z80.txt CPU Z80", "no Z80");
        }



        TEST_METHOD (Filter_TheProcessorIsAppliedWithTheSkippedRoutines)
        {
            TraceSkip         skip;
            TraceRecord       call;
            TraceRecord       inside;
            TraceRecord       z80;
            TraceRecord       after;
            TraceRecord       missing;



            call.opcode         = 0x20;
            call.pc             = 0x0300;
            call.op2            = 0x04;
            call.sp             = 0xF0;
            inside.opcode       = 0xEA;
            inside.pc           = 0x0400;
            inside.sp           = 0xEE;
            z80.processor       = DebugProcessor::Z80;
            after.opcode        = 0xEA;
            after.pc            = 0x0303;
            after.sp            = 0xF0;
            missing.isAvailable = false;

            skip.areCallsSkipped = true;
            skip.processor       = DebugProcessor::M6502;

            {
                TraceEntryFilter  filter (skip);



                Assert::IsTrue  (filter.IsPassed (call));
                Assert::IsFalse (filter.IsPassed (z80));
                Assert::IsFalse (filter.IsPassed (inside));
                Assert::IsTrue  (filter.IsPassed (after));
                Assert::IsTrue  (filter.IsPassed (missing), L"unknown, so it isn't left out");
            }

            skip.processor = DebugProcessor::Z80;

            {
                TraceEntryFilter  filter (skip);



                Assert::IsFalse (filter.IsPassed (call));
                Assert::IsTrue  (filter.IsPassed (z80), L"a Z80 row inside a skipped routine");
                Assert::IsFalse (filter.IsPassed (after));
                Assert::IsTrue  (filter.IsPassed (missing));
            }
        }



        TEST_METHOD (AConditionUsesEachRowsRegisters)
        {
            TraceRecord            record;
            Word                   value   = 0;
            MockExpressionContext  symbols;
            TraceRecordContext  context (record, symbols);



            record.processor = DebugProcessor::Z80;
            record.pc        = 0x0100;
            record.z80.hl    = 0x1234;
            record.z80.af    = 0x5600;

            Assert::IsTrue   (context.IsZ80());
            Assert::IsTrue   (context.TryGetRegister ("HL", value));
            Assert::AreEqual (0x1234, (int) value);
            Assert::IsTrue   (context.TryGetRegister ("A", value));
            Assert::AreEqual (0x56, (int) value);
            Assert::IsTrue   (context.TryGetRegister ("PC", value));
            Assert::AreEqual (0x0100, (int) value);
            Assert::IsFalse  (context.TryGetRegister ("X", value),   L"a register of the 6502");
            Assert::IsFalse  (context.TryGetRegister ("BC'", value), L"the trace doesn't have it");
        }



        TEST_METHOD (WithNoCpuColumn_AZ80AddressHasItsPrefix)
        {
            Rig          rig (Card::SoftCard);
            std::string  text;



            (void) rig.Step (3);
            rig.RunOk ("HISTORY SAVE trace.txt COLUMNS PC,INSTR");
            text = rig.files.PeekContent (L"C:\\Work\\trace.txt");

            Assert::IsTrue (text.starts_with ("0300  STA $C400"), TextEncoding::NarrowToWide (text).c_str());
            Assert::IsTrue (text.find ("\nZ80:0000  LD A,$01\n") != std::string::npos, TextEncoding::NarrowToWide (text).c_str());
        }



        static std::vector<Word>  Walk (std::initializer_list<std::pair<Word, std::vector<Byte>>> code, Byte flags)
        {
            std::vector<Byte>  memory (0x10000);
            std::vector<Word>  addresses;
            Z80Registers       registers;



            for (const auto & [at, bytes] : code)
            {
                std::ranges::copy (bytes, memory.begin() + at);
            }

            registers.pc = 0x0100;
            registers.af = flags;

            for (const DisassembledInstruction & line : TraceLookahead::FindNextZ80 (registers, [&memory] (Word address, Byte & value) { value = memory[address]; return true; }, 6))
            {
                addresses.push_back (line.address);
            }

            return addresses;
        }



        TEST_METHOD (TheLookaheadEndsWhereTheZ80CannotBeFollowed)
        {
            static constexpr Byte  kZero  = 0x40;
            static constexpr Byte  kCarry = 0x01;
            static constexpr Byte  kSign  = 0x80;
            using                  Words  = std::vector<Word>;



            Assert::IsTrue (Walk ({ { 0x0100, { 0xCD, 0x00, 0x02 } }, { 0x0200, { 0x18, 0x0E } }, { 0x0210, { 0xC9 } } }, 0) == Words { 0x0100, 0x0200, 0x0210 }, L"CALL, JR, and RET");
            Assert::IsTrue (Walk ({ { 0x0100, { 0xCA, 0x00, 0x02 } }, { 0x0200, { 0x76 } }, { 0x0103, { 0xE9 } } }, kZero) == Words { 0x0100, 0x0200 }, L"JP Z with Z set");
            Assert::IsTrue (Walk ({ { 0x0100, { 0xCA, 0x00, 0x02 } }, { 0x0200, { 0x76 } }, { 0x0103, { 0xE9 } } }, 0)     == Words { 0x0100, 0x0103 }, L"and clear");
            Assert::IsTrue (Walk ({ { 0x0100, { 0x38, 0x0E } }, { 0x0110, { 0x76 } }, { 0x0102, { 0x76 } } }, kCarry)      == Words { 0x0100, 0x0110 }, L"JR C");
            Assert::IsTrue (Walk ({ { 0x0100, { 0xF4, 0x00, 0x02 } }, { 0x0200, { 0x76 } }, { 0x0103, { 0x76 } } }, kSign) == Words { 0x0100, 0x0103 }, L"CALL P with S set");
            Assert::IsTrue (Walk ({ { 0x0100, { 0xC8, 0x76 } } }, 0)     == Words { 0x0100, 0x0101 }, L"RET Z not taken");
            Assert::IsTrue (Walk ({ { 0x0100, { 0xC8, 0x76 } } }, kZero) == Words { 0x0100 },         L"and taken, to an address in memory");
            Assert::IsTrue (Walk ({ { 0x0100, { 0x3C, 0x28, 0x0E } } }, 0)    == Words { 0x0100, 0x0101 }, L"JR Z after INC A");
            Assert::IsTrue (Walk ({ { 0x0100, { 0x47, 0x28, 0x02 } }, { 0x0103, { 0x76 } } }, 0) == Words { 0x0100, 0x0101, 0x0103 }, L"LD B,A doesn't change the flags");
            Assert::IsTrue (Walk ({ { 0x0100, { 0x10, 0x0E } } }, 0)     == Words { 0x0100 },         L"DJNZ");
            Assert::IsTrue (Walk ({ { 0x0100, { 0xED, 0xB0 } } }, 0)     == Words { 0x0100 },         L"LDIR");
        }
    };
}
