#include "Pch.h"

#include "Debugger/LineTable.h"
#include "TestHelpers.h"
#include "Z80MachineRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Z80StepTests
//
//  Step into, step over, step out, and a run to an address in Z80 code, on a
//  machine with each card.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (Z80StepTests)
    {
    public:

        using Card = Z80MachineRig::Card;

        static constexpr Card  kCards[]  = { Card::SoftCard, Card::ZRam, Card::Premium };
        static constexpr Card  kShared[] = { Card::SoftCard, Card::ZRam };
        static constexpr Word  kStack    = 0x3000;



        struct Rig : Z80MachineRig
        {
            explicit Rig (Card which) : Z80MachineRig (which)
            {
                Start();
                session.SetBudget (kBudget);
                SetStack (kStack);
            }

            void SetStack (Word sp)
            {
                Z80Registers  registers = target.GetZ80Registers();



                registers.sp = sp;
                target.SetZ80Registers (registers);
            }

            void SetPc (Word pc)
            {
                Z80Registers  registers = target.GetZ80Registers();



                registers.pc = pc;
                target.SetZ80Registers (registers);
            }

            Byte GetControlPage() const { return (Byte) (card == Card::ZRam ? 0xE7 : 0xE4); }

            void Expect (const char * line, StopReason reason, DebugProcessor processor, Word pc)
            {
                std::wstring  where = TextEncoding::NarrowToWide (std::format ("{} on card {}", line, (int) card));



                sink.stops.clear();
                RunOk (line);

                Assert::IsFalse  (sink.stops.empty(), where.c_str());
                Assert::AreEqual ((int) pc,        (int) sink.stops.back().pc,        where.c_str());
                Assert::AreEqual ((int) reason,    (int) sink.stops.back().reason,    where.c_str());
                Assert::AreEqual ((int) processor, (int) sink.stops.back().processor, where.c_str());
                Assert::AreEqual ((int) processor, (int) session.GetProcessor(),      where.c_str());
            }

            void ExpectStep (const char * line, Word pc)
            {
                Expect (line, StopReason::Step, DebugProcessor::Z80, pc);
            }
        };



        TEST_METHOD (AStepRunsOneInstruction)
        {
            for (Card card : kCards)
            {
                Rig  rig (card);



                rig.ExpectStep ("T", 0x0002);
                rig.ExpectStep ("P", 0x0005);
                rig.ExpectStep ("T 3", 0x000C);
                rig.ExpectStep ("T", 0x000C);
            }
        }



        //  A count of steps over runs as that many steps, each for the processor
        //  of the first.
        TEST_METHOD (ACountOfStepsOverIsForOneProcessor)
        {
            for (Card card : kCards)
            {
                Rig  rig (card);



                rig.ExpectStep ("P 3", 0x0006);
            }

            Rig  premium (Card::Premium);



            premium.RunOk      ("CPU 6502");
            premium.ExpectStep ("Z80:P 3", 0x0006);
        }



        //  The routine calls another one and switches to another stack, as CP/M's
        //  BDOS does. Its return there has a higher stack pointer than
        //  the caller's.
        TEST_METHOD (AStepOverACallStopsAfterTheCall)
        {
            for (Card card : kCards)
            {
                Rig  rig (card);



                rig.PutZ80 (0x0000, { 0xCD, 0x00, 0x01,             // CALL 0100H
                                      0x00 });                      // NOP
                rig.PutZ80 (0x0100, { 0xED, 0x73, 0x00, 0x20,       // LD (2000H),SP
                                      0x31, 0x00, 0x40,             // LD SP,4000H
                                      0xCD, 0x00, 0x02,             // CALL 0200H
                                      0xED, 0x7B, 0x00, 0x20,       // LD SP,(2000H)
                                      0xC9 });                      // RET
                rig.PutZ80 (0x0200, { 0xCD, 0x04, 0x02, 0xC9,       // CALL 0204H / RET
                                      0xC9 });                      // RET

                rig.ExpectStep ("P", 0x0003);
                Assert::AreEqual (kStack, rig.target.GetZ80Registers().sp);
            }
        }



        //  A program that loads SP with 0 has its stack at the top of memory.
        TEST_METHOD (AStepOverACallWorksWithTheStackAtTheTopOfMemory)
        {
            Rig  rig (Card::Premium);



            rig.SetStack (0x0000);
            rig.PutZ80   (0x0000, { 0xCD, 0x00, 0x01, 0x00 });              // CALL 0100H / NOP
            rig.PutZ80   (0x0100, { 0xCD, 0x04, 0x01, 0xC9, 0xC9 });        // CALL 0104H / RET / RET

            rig.ExpectStep ("P", 0x0003);
        }



        TEST_METHOD (AStepOverAConditionalCallTakenOrNot)
        {
            for (Card card : kCards)
            {
                Rig  rig (card);



                rig.PutZ80 (0x0000, { 0xAF,                         // XOR A
                                      0xC4, 0x00, 0x01,             // CALL NZ,0100H
                                      0xCC, 0x00, 0x01,             // CALL Z,0100H
                                      0x00 });                      // NOP
                rig.PutZ80 (0x0100, { 0x00, 0xC0, 0xC8 });          // NOP / RET NZ / RET Z

                rig.ExpectStep ("P", 0x0001);
                rig.ExpectStep ("P", 0x0004);
                rig.ExpectStep ("P", 0x0007);
            }
        }



        //  The routine at 0008 returns past the byte after the restart.
        TEST_METHOD (AStepOverARestartStopsAfterItsInlineByte)
        {
            for (Card card : kCards)
            {
                Rig  rig (card);



                rig.PutZ80 (0x0000, { 0xCF, 0x55, 0x00 });                  // RST 8 / DB 55H / NOP
                rig.PutZ80 (0x0008, { 0xE3, 0x23, 0xE3, 0xC9 });            // EX (SP),HL / INC HL / EX (SP),HL / RET

                rig.ExpectStep ("P", 0x0002);
            }
        }



        //  The inner routine pops its return address and returns to the outer
        //  one's caller.
        TEST_METHOD (AStepOverEndsWhenTheRoutineDiscardsTheCall)
        {
            for (Card card : kCards)
            {
                Rig  rig (card);



                rig.PutZ80 (0x0000, { 0xCD, 0x00, 0x01, 0x00 });            // CALL 0100H / NOP
                rig.PutZ80 (0x0100, { 0xCD, 0x00, 0x02, 0x00 });            // CALL 0200H / NOP
                rig.PutZ80 (0x0200, { 0xE1, 0xC9 });                        // POP HL / RET

                rig.ExpectStep ("T", 0x0100);
                rig.ExpectStep ("P", 0x0003);
            }
        }



        TEST_METHOD (AStepOverARepeatingBlockRunsEveryRepetition)
        {
            for (Card card : kCards)
            {
                Rig           rig (card);
                Z80Registers  registers = rig.target.GetZ80Registers();



                rig.PutZ80 (0x0000, { 0xED, 0xB0, 0x00 });                  // LDIR / NOP
                registers.bc = 5;
                registers.de = 0x2100;
                registers.hl = 0x2000;
                rig.target.SetZ80Registers (registers);

                rig.ExpectStep   ("T", 0x0000);
                Assert::AreEqual ((Word) 4, rig.target.GetZ80Registers().bc);
                rig.ExpectStep   ("P", 0x0002);
                Assert::AreEqual ((Word) 0, rig.target.GetZ80Registers().bc);
            }
        }



        //  The pop raises the stack, and the return after it isn't taken.
        TEST_METHOD (AStepOutStopsAfterTheReturn)
        {
            for (Card card : kCards)
            {
                Rig  rig (card);



                rig.PutZ80 (0x0000, { 0xCD, 0x00, 0x01, 0x00 });            // CALL 0100H / NOP
                rig.PutZ80 (0x0100, { 0xCD, 0x10, 0x01,                     // CALL 0110H
                                      0xAF,                                 // XOR A
                                      0xE1,                                 // POP HL
                                      0xC0,                                 // RET NZ
                                      0xE5,                                 // PUSH HL
                                      0xC9 });                              // RET
                rig.PutZ80 (0x0110, { 0xC9 });                              // RET

                rig.ExpectStep ("T",   0x0100);
                rig.ExpectStep ("RTS", 0x0003);
            }
        }



        TEST_METHOD (ABreakpointInTheRoutineEndsAStepOver)
        {
            for (Card card : kCards)
            {
                Rig  rig (card);



                rig.PutZ80 (0x0000, { 0xCD, 0x00, 0x01, 0x00 });            // CALL 0100H / NOP
                rig.PutZ80 (0x0100, { 0x00, 0xC9 });                        // NOP / RET
                rig.RunOk  ("BP 0101");

                rig.Expect ("P", StopReason::Breakpoint, DebugProcessor::Z80, 0x0101);
            }
        }



        //  The 6502 runs an instruction at the same number first.
        TEST_METHOD (ARunToAnAddressIsForOneProcessor)
        {
            for (Card card : kCards)
            {
                Rig  rig (card);



                rig.PutZ80 (0x0000, { 0xC3, 0x00, 0x03 });                  // JP 0300H
                rig.PutZ80 (0x0300, { 0x00, 0x00 });                        // NOP / NOP

                rig.Expect ("G 0301", StopReason::RunTo, DebugProcessor::Z80, 0x0301);
            }

            Rig  premium (Card::Premium);



            premium.SetPc  (0x0002);
            premium.PutZ80 (0x0300, { 0x18, 0xFE });                        // JR $
            premium.PutZ80 (0x0002, { 0xC3, 0x00, 0x03 });                  // JP 0300H
            premium.Expect ("M6502:G 0300", StopReason::RunTo, DebugProcessor::M6502, 0x0300);
        }



        //  A step into the instruction that passes control stops at the other
        //  processor's next one, both ways.
        TEST_METHOD (AStepIntoFollowsControl)
        {
            for (Card card : kShared)
            {
                Rig   rig  (card);
                Byte  page = (Byte) (rig.GetControlPage() - 0x20);



                rig.PutZ80 (0x0000, { 0x32, 0x00, rig.GetControlPage(),     // LD (nn),A
                                      0x00, 0x00 });                        // NOP / NOP
                rig.machine.GetMemoryBus().WriteByte (0x0303, 0x8D);        // STA nn
                rig.machine.GetMemoryBus().WriteByte (0x0304, 0x00);
                rig.machine.GetMemoryBus().WriteByte (0x0305, page);

                rig.Expect     ("T", StopReason::Step, DebugProcessor::M6502, 0x0303);
                rig.ExpectStep ("T", 0x0003);
                rig.ExpectStep ("T", 0x0004);
            }
        }



        //  A count of steps into goes on in the other processor's code.
        TEST_METHOD (ACountOfStepsIntoFollowsControl)
        {
            for (Card card : kShared)
            {
                Rig  rig (card);



                rig.PutZ80 (0x0000, { 0x00, 0x32, 0x00, rig.GetControlPage() });    // NOP / LD (nn),A
                rig.Expect ("T 3", StopReason::Step, DebugProcessor::M6502, 0x0306);
            }
        }



        //  A step over it runs the other processor's turn.
        TEST_METHOD (AStepOverRunsTheOthersTurn)
        {
            for (Card card : kShared)
            {
                Rig   rig  (card);
                Byte  page = (Byte) (rig.GetControlPage() - 0x20);



                rig.PutZ80 (0x0000, { 0x32, 0x00, rig.GetControlPage(),     // LD (nn),A
                                      0x00,                                 // NOP
                                      0x32, 0x00, rig.GetControlPage() });  // LD (nn),A
                rig.Load   (0x0303, { 0xEA,                                 // NOP
                                      0x8D, 0x00, page,                     // STA nn
                                      0xEA }, 0x0303);                      // NOP

                rig.ExpectStep ("P", 0x0003);
                rig.Expect     ("T 2", StopReason::Step, DebugProcessor::M6502, 0x0307);

                rig.machine.GetMemoryBus().WriteByte (0x0307, 0x8D);        // STA nn
                rig.machine.GetMemoryBus().WriteByte (0x0308, 0x00);
                rig.machine.GetMemoryBus().WriteByte (0x0309, page);
                rig.PutZ80 (0x0007, { 0x32, 0x00, rig.GetControlPage() });  // LD (nn),A
                rig.Expect ("P", StopReason::Step, DebugProcessor::M6502, 0x030A);
            }
        }



        //  With the Z80 selected while the 6502 has control, a step over and a run
        //  to an address can end at the Z80's first instruction.
        TEST_METHOD (ARunForTheZ80CanEndWhenItGetsControl)
        {
            for (Card card : kShared)
            {
                for (const char * line : { "P", "G 0003" })
                {
                    Rig   rig    (card);
                    Byte  page   = (Byte) (rig.GetControlPage() - 0x20);
                    bool  isStep = line[0] == 'P';



                    rig.PutZ80 (0x0000, { 0x32, 0x00, rig.GetControlPage(), 0x00, 0x18, 0xFE });    // LD (nn),A / NOP / JR $
                    rig.Expect ("T", StopReason::Step, DebugProcessor::M6502, 0x0303);
                    rig.Load   (0x0303, { 0xEA, 0x8D, 0x00, page }, 0x0303);                        // NOP / STA nn

                    rig.RunOk  ("CPU Z80");
                    rig.Expect (line, isStep ? StopReason::Step : StopReason::RunTo, DebugProcessor::Z80, 0x0003);
                }
            }
        }



        //  A step into by source line stops in Z80 code only when the line passes
        //  control, and not when a routine without source does.
        TEST_METHOD (ASourceStepIntoStopsInZ80CodeFromItsLine)
        {
            for (bool hasSource : { true, false })
            {
                Rig         rig  (Card::SoftCard);
                DebugFile   file;
                LineTable   table;
                RunRequest  request;



                rig.PutZ80 (0x0000, { 0x32, 0x00, rig.GetControlPage(), 0x00 });    // LD (nn),A / NOP
                rig.Expect ("T", StopReason::Step, DebugProcessor::M6502, 0x0303);

                rig.Load   (0x0310, { 0x20, 0x20, 0x03,                             // JSR $0320
                                      0xEA }, 0x0310);                              // NOP
                rig.Load   (0x0320, { 0x8D, 0x00, 0xC4, 0x60 }, 0x0310);            // STA $C400 / RTS
                rig.PutZ80 (0x0003, { 0x32, 0x00, rig.GetControlPage(), 0x00 });    // LD (nn),A / NOP

                file.files    = { { .id = 0, .name = "test.s" } };
                file.segments = { { .id = 0, .name = "CODE", .start = 0, .size = 0x1000 } };
                file.spans    = { { .id = 0, .segment = 0, .start = 0x0310, .size = 3 },
                                  { .id = 1, .segment = 0, .start = 0x0313, .size = 1 },
                                  { .id = 2, .segment = 0, .start = 0x0320, .size = 3 } };
                file.lines    = { { .id = 0, .file = 0, .line = 1, .spans = { 0 } },
                                  { .id = 1, .file = 0, .line = 2, .spans = { 1 } } };

                if (hasSource)
                {
                    file.lines[0].spans.push_back (2);
                }

                table.Build (file);
                request.kind      = RunKind::StepInto;
                request.lineTable = &table;
                request.budget    = Rig::kBudget;
                rig.sink.stops.clear();
                Assert::AreEqual (S_OK, rig.target.StartRun (request));

                Assert::AreEqual ((int) (hasSource ? DebugProcessor::Z80 : DebugProcessor::M6502), (int) rig.sink.stops.back().processor);
                Assert::AreEqual ((int) (hasSource ? 0x0003 : 0x0313),                             (int) rig.sink.stops.back().pc);
            }
        }



        //  Neither processor's step ends in the other's code, and each runs for
        //  the time the other took.
        TEST_METHOD (OnAPremiumCardAStepIsForTheCurrentProcessor)
        {
            Rig       rig    (Card::Premium);
            uint64_t  cycles = rig.machine.GetCpu()->GetTotalCycles();



            rig.PutZ80 (0x0000, { 0x18, 0xFE });                            // JR $
            rig.ExpectStep ("T 20", 0x0000);
            Assert::IsTrue (rig.machine.GetCpu()->GetTotalCycles() > cycles);

            rig.Load   (0x0310, { 0xEA, 0xEA, 0xEA, 0xEA }, 0x0310);
            rig.PutZ80 (0x0000, { 0x00, 0x23, 0x18, 0xFD });                // NOP / INC HL / JR 0001H
            rig.SetPc  (0x0000);
            rig.RunOk  ("CPU 6502");
            rig.Expect ("T",   StopReason::Step, DebugProcessor::M6502, 0x0311);
            rig.Expect ("T 2", StopReason::Step, DebugProcessor::M6502, 0x0313);
            Assert::AreNotEqual ((Word) 0x0000, rig.target.GetZ80Registers().pc);
        }



        //  A pause selects the processor that runs the program, whichever was
        //  current before.
        TEST_METHOD (APauseSelectsTheActiveProcessor)
        {
            for (Card card : kCards)
            {
                for (const char * before : { "CPU 6502", "CPU Z80" })
                {
                    Rig           rig   (card);
                    std::wstring  where = TextEncoding::NarrowToWide (std::format ("{} on card {}", before, (int) card));



                    rig.RunOk (before);
                    rig.sink.stops.clear();
                    rig.session.OnUserResumed();
                    rig.session.OnUserPaused();

                    Assert::AreEqual ((size_t) 1,                rig.sink.stops.size(),                  where.c_str());
                    Assert::AreEqual ((int) DebugProcessor::Z80, (int) rig.sink.stops.back().processor,  where.c_str());
                    Assert::AreEqual ((int) DebugProcessor::Z80, (int) rig.session.GetProcessor(),       where.c_str());
                    Assert::AreEqual ((int) rig.target.GetZ80Registers().pc, (int) rig.sink.stops.back().pc, where.c_str());
                }
            }
        }



        //  The Premium card's Z80 is in reset, so the 6502 runs alone.
        TEST_METHOD (APauseWithTheZ80StoppedSelectsThe6502)
        {
            Rig  rig (Card::Premium);



            rig.machine.GetMemoryBus().WriteByte (PremiumSoftCard::kRegisterAddress, 0);
            rig.RunOk ("CPU Z80");
            rig.sink.stops.clear();
            rig.session.OnUserResumed();
            rig.session.OnUserPaused();

            Assert::AreEqual ((int) DebugProcessor::M6502, (int) rig.sink.stops.back().processor);
            Assert::AreEqual ((int) DebugProcessor::M6502, (int) rig.session.GetProcessor());
        }



        //  A load of I stops the Premium card's Z80.
        TEST_METHOD (AStepOfAStoppedZ80EndsAtThe6502)
        {
            Rig  rig (Card::Premium);



            rig.PutZ80 (0x0000, { 0xED, 0x47, 0x00 });                      // LD I,A / NOP

            for (const char * step : { "T", "P", "RTS" })
            {
                rig.RunOk  ("CPU Z80");
                rig.Expect (step, StopReason::Step, DebugProcessor::M6502, 0x0300);
            }
        }



        //  The Monitor's step from an address, and its display of the
        //  instruction.
        TEST_METHOD (AMonitorStepFromAnAddressSetsTheZ80sPc)
        {
            for (Card card : kCards)
            {
                Rig    rig (card);
                Reply  reply;



                rig.RunOk ("MODE MONITOR");
                rig.sink.stops.clear();
                reply = rig.RunOk ("0005S");

                Assert::IsTrue   (std::holds_alternative<DisassemblyData> (reply.data));
                Assert::AreEqual (std::string ("INC"), std::get<DisassemblyData> (reply.data).lines.at (0).instruction.mnemonic);
                Assert::AreEqual ((Word) 0x0006, rig.target.GetZ80Registers().pc);
                Assert::AreEqual ((int) DebugProcessor::Z80, (int) rig.sink.stops.back().processor);
            }
        }
    };
}
