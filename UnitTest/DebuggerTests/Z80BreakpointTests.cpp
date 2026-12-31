#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Debugger/AppleWinFormatter.h"
#include "Debugger/ProcessorContext.h"
#include "Debugger/ReplyJson.h"
#include "Debugger/Z80AccessPredictor.h"
#include "Machines/Apple2/Apple2e/PremiumSoftCard.h"
#include "TestHelpers.h"
#include "Z80MachineRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Z80BreakpointTests
//
//  The Z80's breakpoints and both processors' memory breakpoints, on a machine
//  with each card. A SoftCard's and a Z-RAM's Z80 has the 6502's memory at
//  other addresses, and a Premium SoftCard IIe's has separate memory.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (Z80BreakpointTests)
    {
    public:

        using Rig  = Z80MachineRig;
        using Card = Z80MachineRig::Card;

        static constexpr Card  kCards[]  = { Card::SoftCard, Card::ZRam, Card::Premium };
        static constexpr Card  kShared[] = { Card::SoftCard, Card::ZRam };

        static constexpr Word      kMain       = 0x0300;
        static constexpr Word      kFirstStore = 0x0002;
        static constexpr Word      kIncrement  = 0x0005;
        static constexpr Word      kLastStore  = 0x0006;
        static constexpr Word      kLoad       = 0x0009;
        static constexpr Word      kLoop       = 0x000C;
        static constexpr Word      kCell       = 0x2000;
        static constexpr Word      kAppleCell  = 0x3000;



        TEST_METHOD (ABreakpointStopsTheZ80BeforeItsInstruction)
        {
            for (Card card : kCards)
            {
                Rig  rig (card);



                rig.Start();
                rig.RunOk ("BP 0005");

                rig.CheckStop (StopReason::Breakpoint, DebugProcessor::Z80, kIncrement, "breakpoint");

                Assert::IsTrue   (rig.sink.stops.back().z80.has_value());
                Assert::AreEqual (0x5A,       rig.sink.stops.back().z80->af >> 8);
                Assert::AreEqual (kIncrement, rig.target.GetZ80Registers().pc);
                Assert::AreEqual ((int) DebugProcessor::Z80, (int) rig.session.GetProcessor());
            }
        }



        //  Running on from a breakpoint doesn't stop at it again, and a loop back
        //  to it does.
        TEST_METHOD (ResumingPassesTheBreakpoint)
        {
            for (Card card : kCards)
            {
                Rig  rig (card);



                rig.Start();
                rig.RunOk ("BP 0005");
                rig.RunOk ("BP 0009");
                rig.CheckStop (StopReason::Breakpoint, DebugProcessor::Z80, kIncrement, "first");
                rig.CheckStop (StopReason::Breakpoint, DebugProcessor::Z80, kLoad,      "second");

                rig.RunOk ("BP 000C");
                rig.CheckStop (StopReason::Breakpoint, DebugProcessor::Z80, kLoop, "third");
                rig.CheckStop (StopReason::Breakpoint, DebugProcessor::Z80, kLoop, "the loop");
            }
        }



        TEST_METHOD (AConditionReadsEachFlagOfF)
        {
            static constexpr std::pair<const char *, Byte>  kFlags[] =
            {
                { "F.C", 0x01 }, { "F.N", 0x02 }, { "F.P", 0x04 }, { "F.H", 0x10 }, { "F.Z", 0x40 }, { "F.S", 0x80 },
            };
            Rig               rig       (Card::SoftCard);
            ProcessorContext  context   (rig.session, DebugProcessor::Z80);
            Z80Registers      registers = rig.target.GetZ80Registers();



            for (const auto & [name, bit] : kFlags)
            {
                for (Byte f : { bit, (Byte) ~bit })
                {
                    std::string  error;
                    int32_t      value = -1;
                    HRESULT      hr    = S_OK;



                    registers.af = f;
                    rig.target.SetZ80Registers (registers);
                    hr = DebugExpressionEvaluator::ParseAndEvaluate (name, context, value, error);

                    Assert::AreEqual (S_OK, hr, TextEncoding::NarrowToWide (error).c_str());
                    Assert::AreEqual ((f == bit) ? 1 : 0, (int) value, TextEncoding::NarrowToWide (name).c_str());
                }
            }
        }



        //  The same number is a different instruction for each processor.
        TEST_METHOD (ABreakpointIsForOneProcessor)
        {
            for (Card card : kCards)
            {
                Rig  rig (card);



                rig.Start();
                rig.RunOk ("M6502:BP 0005");
                rig.RunOk ("BP 0005 IF A==77");
                rig.RunOk ("BP 0306 IF A==77");
                rig.RunOk ("BP 0300");

                Assert::AreNotEqual ((int) StopReason::Breakpoint, (int) rig.Go().reason);
            }
        }



        TEST_METHOD (AConditionReadsTheZ80sRegisters)
        {
            for (Card card : kCards)
            {
                Rig  rig (card);



                rig.Start();
                rig.RunOk ("BP 0002 IF A==5B");
                rig.RunOk ("BP 0009 IF A==5B");
                rig.CheckStop (StopReason::Breakpoint, DebugProcessor::Z80, kLoad, "condition");
            }

            for (Card card : kCards)
            {
                Rig  rig (card);



                rig.Start();
                rig.RunOk ("BPR A =5B");
                rig.CheckStop (StopReason::Breakpoint, DebugProcessor::Z80, kLastStore, "register");
            }
        }



        //  A run whose first instruction is the Z80's tests the 6502's first
        //  instruction as well. The 6502 runs this one once.
        TEST_METHOD (TheZ80SwitchingBackReachesA6502Breakpoint)
        {
            for (Card card : kShared)
            {
                Rig  rig (card);



                rig.Start();
                rig.PutZ80 (0x0000, { 0x32, 0x00, (Byte) (card == Card::ZRam ? 0xE7 : 0xE4) });     // LD (E400H),A
                rig.RunOk  ("M6502:BP 0303");

                rig.CheckStop (StopReason::Breakpoint, DebugProcessor::M6502, 0x0303, "6502 breakpoint");
                Assert::AreEqual ((int) DebugProcessor::M6502, (int) rig.session.GetProcessor());
                Assert::IsFalse  (rig.sink.stops.back().z80.has_value());
            }
        }



        TEST_METHOD (AMemoryBreakpointStopsAfterTheZ80sWrite)
        {
            for (Card card : kCards)
            {
                Rig               rig (card);
                const StopEvent * stop = nullptr;



                rig.Start();
                rig.RunOk ("BPMW 2000");
                rig.CheckStop (StopReason::Watchpoint, DebugProcessor::Z80, kIncrement, "write");

                stop = &rig.sink.stops.back();
                Assert::IsTrue   (stop->watch.has_value());
                Assert::AreEqual ((int) kCell,               (int) stop->watch->address);
                Assert::AreEqual (0x5A,                      (int) stop->watch->value);
                Assert::AreEqual (0x11,                      (int) stop->watch->previous.value_or (0));
                Assert::AreEqual ((int) kFirstStore,         (int) stop->watch->accessPc);
                Assert::AreEqual ((int) DebugProcessor::Z80, (int) stop->watch->processor);
                Assert::AreEqual ((int) DebugProcessor::Z80, (int) stop->watch->space);

                rig.CheckStop (StopReason::Watchpoint, DebugProcessor::Z80, kLoad, "next write");
            }
        }



        TEST_METHOD (AMemoryBreakpointStopsAfterTheZ80sReadAndNotItsFetches)
        {
            for (Card card : kCards)
            {
                Rig  rig (card);



                rig.Start();
                rig.RunOk ("BPMR 2000");
                rig.RunOk ("BPMR 0000:000B");
                rig.CheckStop (StopReason::Watchpoint, DebugProcessor::Z80, kLoop, "read");
                Assert::AreEqual (0x5B, (int) rig.sink.stops.back().watch->value);
            }
        }



        TEST_METHOD (ABeforeModeBreakpointStopsTheZ80BeforeTheAccess)
        {
            for (Card card : kCards)
            {
                Rig   rig (card);
                Byte  value = 0;



                rig.Start();
                rig.RunOk ("BPMW 2000 BEFORE");
                rig.CheckStop (StopReason::Watchpoint, DebugProcessor::Z80, kFirstStore, "before");
                Assert::IsTrue   (rig.target.TryPeekZ80 (kCell, value));
                Assert::AreEqual (0x11, (int) value);

                rig.CheckStop (StopReason::Watchpoint, DebugProcessor::Z80, kLastStore, "next");
                Assert::IsTrue   (rig.target.TryPeekZ80 (kCell, value));
                Assert::AreEqual (0x5A, (int) value);
            }
        }



        TEST_METHOD (AValueBreakpointStopsAfterTheZ80WritesTheValue)
        {
            for (Card card : kCards)
            {
                Rig  rig (card);



                rig.Start();
                rig.RunOk ("BPMV 2000 5B");
                rig.CheckStop (StopReason::Watchpoint, DebugProcessor::Z80, kLoad, "value");
            }
        }



        //  One byte with an address for each processor: a breakpoint set at either
        //  address stops for either processor's access.
        TEST_METHOD (OnASharedMemoryEitherAddressIsTheSameByte)
        {
            for (Card card : kShared)
            {
                Rig  rig (card);



                rig.Start();
                rig.RunOk ("M6502:BPMW 3000");
                rig.CheckStop (StopReason::Watchpoint, DebugProcessor::Z80, kIncrement, "6502 address");
                Assert::AreEqual ((int) kAppleCell,            (int) rig.sink.stops.back().watch->address);
                Assert::AreEqual ((int) DebugProcessor::M6502, (int) rig.sink.stops.back().watch->space);
                Assert::AreEqual ((int) DebugProcessor::Z80,   (int) rig.sink.stops.back().watch->processor);
            }

            for (Card card : kShared)
            {
                Rig  rig (card);



                rig.Load  (kMain, { 0x8D, 0x00, 0x30, 0x4C, 0x03, 0x03 }, kMain);       // STA $3000
                rig.RunOk ("Z80:BPMW 2000");
                rig.CheckStop (StopReason::Watchpoint, DebugProcessor::M6502, 0x0303, "Z80 address");
                Assert::AreEqual ((int) kCell,                 (int) rig.sink.stops.back().watch->address);
                Assert::AreEqual ((int) DebugProcessor::Z80,   (int) rig.sink.stops.back().watch->space);
                Assert::AreEqual ((int) DebugProcessor::M6502, (int) rig.sink.stops.back().watch->processor);
            }
        }



        //  The Premium card's memory is the auxiliary memory, which the 6502
        //  writes only with RAMWRT on.
        TEST_METHOD (OnAPremiumCardTheMemoryIsTheZ80sUntilTheSwitchesSelectIt)
        {
            for (bool isAux : { false, true })
            {
                Rig  rig (Card::Premium);



                rig.Load  (kMain, { 0x8D, 0x00, 0x20, 0x4C, 0x03, 0x03 }, kMain);       // STA $2000
                rig.RunOk ("Z80:BPMW 2000");

                //  The program is in both memories, since RAMWRT doesn't change reads.
                rig.machine.GetMemoryBus().WriteByte (isAux ? (Word) 0xC005 : (Word) 0xC004, 0);

                if (isAux)
                {
                    rig.CheckStop (StopReason::Watchpoint, DebugProcessor::M6502, 0x0303, "auxiliary");
                }
                else
                {
                    Assert::AreNotEqual ((int) StopReason::Watchpoint, (int) rig.Go().reason);
                }
            }

            {
                Rig  rig (Card::Premium);



                rig.Start();
                rig.RunOk ("M6502:BPMW 2000");
                Assert::AreNotEqual ((int) StopReason::Watchpoint, (int) rig.Go().reason, L"the Z80's write is to other memory");
            }
        }



        TEST_METHOD (TextHasThePrefixForTheZ80Only)
        {
            Rig  rig (Card::SoftCard);



            rig.RunOk ("Z80:BP 0100");
            rig.RunOk ("BP 0100");
            rig.RunOk ("Z80:BPMW 2000:20FF");
            rig.RunOk ("Z80:BPR HL =4000");

            {
                Reply        reply = rig.RunOk ("BPL");
                std::string  text;



                for (const std::string & line : reply.text)
                {
                    text += line + "\n";
                }

                Assert::IsTrue (text.find ("at Z80:$0100")             != std::string::npos, TextEncoding::NarrowToWide (text).c_str());
                Assert::IsTrue (text.find ("at $0100")                 != std::string::npos, TextEncoding::NarrowToWide (text).c_str());
                Assert::IsTrue (text.find ("write of Z80:$2000-$20FF") != std::string::npos, TextEncoding::NarrowToWide (text).c_str());
                Assert::IsTrue (text.find ("on the Z80")               != std::string::npos, TextEncoding::NarrowToWide (text).c_str());
            }

            rig.RunFails ("Z80:BP 0100", "breakpoint already set");
            rig.RunFails ("Z80:BPR X =1",         "invalid arguments");
            rig.RunFails ("BP 0100 IF @HL==1",    "invalid condition");
            rig.RunFails ("Z80:BP 0100 IF @X==1", "invalid condition");
            rig.RunOk    ("Z80:BPR SP =3000");
            rig.RunFails ("BPR HL =1",            "invalid arguments");
        }



        TEST_METHOD (AStopHasTheProcessorInTextAndJson)
        {
            Rig               rig (Card::SoftCard);
            const StopEvent * stop = nullptr;
            std::string       json;



            rig.Start();
            rig.RunOk ("BPMW 2000");
            rig.CheckStop (StopReason::Watchpoint, DebugProcessor::Z80, kIncrement, "write");

            stop = &rig.sink.stops.back();
            json = ReplyJson::WriteStopped (*stop, std::nullopt);
            Assert::IsTrue (AppleWinFormatter::FormatStop (*stop).find (", by Z80:$0002") != std::string::npos,
                            TextEncoding::NarrowToWide (AppleWinFormatter::FormatStop (*stop)).c_str());
            Assert::IsTrue (json.find ("\"cpu\":\"z80\"") != std::string::npos, TextEncoding::NarrowToWide (json).c_str());

            {
                StopEvent  paused;



                paused.pc = 0x0100;
                Assert::IsTrue (AppleWinFormatter::FormatStop (paused).ends_with (" at $0100"));

                paused.processor = DebugProcessor::Z80;
                Assert::IsTrue (AppleWinFormatter::FormatStop (paused).ends_with (" at Z80:$0100"));
            }
        }



        //  A saved line with no prefix is the 6502's, whichever processor is
        //  current when it is loaded.
        TEST_METHOD (SavedBreakpointsLoadForTheirProcessors)
        {
            Rig  rig (Card::SoftCard);



            rig.RunOk ("BP 0310");
            rig.RunOk ("Z80:BP 0100:010F");
            rig.RunOk ("Z80:BPMV 2000 5B");
            rig.RunOk ("BPMR 3000");
            rig.RunOk ("Z80:BPR HL =4000");
            rig.RunOk ("SAVE \"all.txt\"");
            rig.RunOk ("CPU Z80");
            rig.RunOk ("LOAD \"all.txt\"");

            {
                const std::vector<Breakpoint>  & all = rig.session.GetBreakpoints().GetAll();



                Assert::AreEqual ((size_t) 4, all.size());
                Assert::AreEqual ((int) DebugProcessor::M6502, (int) all[0].processor);
                Assert::AreEqual ((int) DebugProcessor::Z80,   (int) all[1].processor);
                Assert::AreEqual (0x010F,                      (int) all[1].last);
                Assert::AreEqual ((int) DebugProcessor::Z80,   (int) all[2].processor);
                Assert::AreEqual ((int) DebugProcessor::Z80,   (int) all[3].processor);
                Assert::AreEqual ((int) DebugProcessor::M6502, (int) rig.session.GetWatchpoints().GetAll().at (0).processor);
                Assert::AreEqual ((int) DebugProcessor::Z80,   (int) rig.session.GetProcessor());
            }
        }



        TEST_METHOD (EditingKeepsTheProcessorUnlessAPrefixChangesIt)
        {
            Rig                              rig (Card::SoftCard);
            const std::vector<Breakpoint>  & all = rig.session.GetBreakpoints().GetAll();
            int                              id  = 0;



            rig.RunOk ("Z80:BP 0100");
            id = all.at (0).id;

            rig.RunOk (std::format ("BPEDIT {} BP 0200", id));
            Assert::AreEqual (0x0200,                    (int) all.at (0).first);
            Assert::AreEqual ((int) DebugProcessor::Z80, (int) all.at (0).processor);

            rig.RunOk (std::format ("BPEDIT {} M6502:BP 0300", id));
            Assert::AreEqual ((int) DebugProcessor::M6502, (int) all.at (0).processor);

            rig.RunOk (std::format ("BPEDIT {} Z80:BP 0300", id));
            Assert::AreEqual ((int) DebugProcessor::Z80, (int) all.at (0).processor);
        }



        TEST_METHOD (AnOpcodeBreakpointStopsBeforeTheOpcodeWithItsPrefix)
        {
            struct Row
            {
                const char  * opcode;
                Word          pc;
            };

            static constexpr Row  kRows[] =
            {
                { "CB 46",    0x0001 },
                { "ED 44",    0x0003 },
                { "DD 21",    0x0005 },
                { "FD 21",    0x0009 },
                { "DD CB 46", 0x000D },
                { "FD CB 46", 0x0011 },
                { "46",       0x0015 },
                { "76",       0x0016 },
            };



            for (Card card : kCards)
            {
                Rig  rig (card);



                rig.Start();
                rig.PutZ80 (0x0000, { 0x00,                         // 0000  NOP
                                      0xCB, 0x46,                   // 0001  BIT 0,(HL)
                                      0xED, 0x44,                   // 0003  NEG
                                      0xDD, 0x21, 0x46, 0x76,       // 0005  LD IX,7646H
                                      0xFD, 0x21, 0xED, 0x44,       // 0009  LD IY,44EDH
                                      0xDD, 0xCB, 0x76, 0x46,       // 000D  BIT 0,(IX+76H)
                                      0xFD, 0xCB, 0x76, 0x46,       // 0011  BIT 0,(IY+76H)
                                      0x46,                         // 0015  LD B,(HL)
                                      0x76,                         // 0016  HALT
                                      0x76 });                      // 0017  HALT

                //  Each stops at its instruction alone, from the start.
                for (const Row & row : kRows)
                {
                    rig.RunOk ("R PC 0000");
                    rig.RunOk (std::string ("BRKOP ") + row.opcode);
                    rig.CheckStop (StopReason::InvalidOpcode, DebugProcessor::Z80, row.pc, row.opcode);
                    Assert::AreEqual (1u, rig.session.GetBreakpoints().GetAll().at (0).hits);
                    rig.RunOk ("BPC *");
                }

                //  A halted Z80 doesn't run the instruction after its HALT.
                rig.RunOk ("BRKOP 76");
                rig.Go();
                Assert::IsFalse (!rig.sink.stops.empty() && rig.sink.stops.back().reason == StopReason::InvalidOpcode, L"halted");
            }
        }



        TEST_METHOD (AnOpcodeBreakpointIsForOneProcessor)
        {
            for (Card card : kCards)
            {
                Rig  rig (card);



                //  LD (nn),A here, and the 6502's program doesn't have its 32.
                rig.Start();
                rig.RunOk ("M6502:BRKOP 32");
                rig.RunOk ("Z80:BRKOP 4C");
                rig.Go();
                Assert::IsFalse (!rig.sink.stops.empty() && rig.sink.stops.back().reason == StopReason::InvalidOpcode);

                rig.RunOk ("Z80:BRKOP 18");
                rig.CheckStop (StopReason::InvalidOpcode, DebugProcessor::Z80, kLoop, "the JR");
            }
        }



        TEST_METHOD (OpcodesAndMnemonicsAreTheCurrentProcessors)
        {
            Rig                              rig (Card::SoftCard);
            const std::vector<Breakpoint>  & all = rig.session.GetBreakpoints().GetAll();



            rig.RunOk ("CPU Z80");
            rig.RunOk ("BRKOP ED B0 76 LDIR DD CB 46");
            Assert::AreEqual ((size_t) 3, all.size(), L"LDIR is ED B0");
            rig.RunOk ("BRKOP DJNZ");
            Assert::AreEqual (0x10, (int) all.at (3).opcode);

            for (const Breakpoint & entry : all)
            {
                Assert::AreEqual ((int) DebugProcessor::Z80, (int) entry.processor);
            }

            rig.RunFails ("BRKOP LDA", "unknown mnemonic");
            Assert::AreEqual ((size_t) 4, all.size());
            Assert::AreEqual ((int) CommandStatus::Error, (int) rig.Run ("BRKOP ED").status);
            Assert::AreEqual ((int) CommandStatus::Error, (int) rig.Run ("BRKOP DD ED B0").status);

            //  00 is a NOP, and the 6502's BRK commands are for its entries.
            rig.RunOk ("BPC *");
            rig.RunOk ("BRKOP 00 02 20");
            Assert::AreEqual ((int) BreakpointKind::Opcode, (int) all.at (0).kind);
            rig.RunOk ("BRK OFF");
            Assert::AreEqual ((size_t) 3, all.size());
            rig.RunOk ("BRK ALL OFF");
            Assert::AreEqual ((size_t) 3, all.size());

            rig.RunOk ("M6502:BRKOP 00");
            Assert::AreEqual ((int) BreakpointKind::Brk, (int) all.at (3).kind);

            rig.RunOk ("M6502:BRKOP JSR");
            Assert::AreEqual (0x20,                        (int) all.at (4).opcode);
            Assert::AreEqual ((int) DebugProcessor::M6502, (int) all.at (4).processor);
        }



        TEST_METHOD (AnOpcodeBreakpointsTextIsReadBack)
        {
            Rig                              rig (Card::SoftCard);
            const std::vector<Breakpoint>  & all = rig.session.GetBreakpoints().GetAll();
            std::string                      json;
            std::string                      text;
            Reply                            list;



            rig.RunOk ("Z80:BRKOP DD CB 46");
            rig.RunOk ("BRKOP EA");

            list = rig.RunOk ("BPL");
            json = ReplyJson::WriteReply (list, std::nullopt);

            for (const std::string & line : list.text)
            {
                text += line + "\n";
            }

            Assert::IsTrue (text.find ("on opcode $DD $CB $46 on the Z80") != std::string::npos, TextEncoding::NarrowToWide (text).c_str());
            Assert::IsTrue (text.find ("on opcode $EA")                    != std::string::npos, TextEncoding::NarrowToWide (text).c_str());
            Assert::IsTrue (json.find ("\"opcode\":70,\"prefix\":56779")   != std::string::npos, TextEncoding::NarrowToWide (json).c_str());

            rig.RunOk ("SAVE \"all.txt\"");
            rig.RunOk ("CPU Z80");
            rig.RunOk ("LOAD \"all.txt\"");
            Assert::AreEqual (0xDDCB,                      (int) all.at (0).opcodePrefix);
            Assert::AreEqual (0x46,                        (int) all.at (0).opcode);
            Assert::AreEqual ((int) DebugProcessor::Z80,   (int) all.at (0).processor);
            Assert::AreEqual (0xEA,                        (int) all.at (1).opcode);
            Assert::AreEqual ((int) DebugProcessor::M6502, (int) all.at (1).processor);

            //  An edit is for the breakpoint's processor, whichever is current.
            rig.RunOk ("CPU 6502");
            rig.RunOk (std::format ("BPEDIT {} BRKOP ED B0", all.at (0).id));
            Assert::AreEqual (0xED, (int) all.at (0).opcodePrefix);
            Assert::AreEqual (0xB0, (int) all.at (0).opcode);
            Assert::AreEqual ((int) CommandStatus::Error, (int) rig.Run (std::format ("BPEDIT {} BRKOP ED B0 76", all.at (0).id)).status);
            Assert::AreEqual ((int) CommandStatus::Error, (int) rig.Run (std::format ("BPEDIT {} BRKOP ED B0", all.at (1).id)).status);
        }



        //  These have only the 6502's instructions.
        TEST_METHOD (OtherKindsAreThe6502sWhileTheZ80IsCurrent)
        {
            Rig  rig (Card::SoftCard);



            rig.RunOk ("CPU Z80");
            rig.RunOk ("BRK ON");
            rig.RunOk ("BRKINT ON");

            for (const Breakpoint & entry : rig.session.GetBreakpoints().GetAll())
            {
                Assert::AreEqual ((int) DebugProcessor::M6502, (int) entry.processor);
            }

            rig.RunFails ("Z80:BRKINT ON", "illegal address");
        }



        //  The hook's filter has only the pages the entries can stop on.
        TEST_METHOD (TheFilterHasThePagesOfTheZ80sEntries)
        {
            Rig  rig (Card::SoftCard);



            Assert::IsFalse (std::ranges::contains (rig.session.GetFilter().z80Pages, true));

            rig.RunOk ("Z80:BP 1234");
            Assert::AreEqual ((ptrdiff_t) 1, std::ranges::count (rig.session.GetFilter().z80Pages, true));
            Assert::IsTrue   (rig.session.GetFilter().z80Pages[0x12]);
            Assert::IsFalse  (rig.session.GetFilter().pages[0x12]);
            Assert::IsFalse  (rig.session.GetFilter().everyInstruction);

            for (const char * line : { "Z80:BPR A =5B", "Z80:BRKOP EA" })
            {
                rig.RunOk ("BPC *");
                rig.RunOk (line);
                Assert::AreEqual ((ptrdiff_t) 0x100, std::ranges::count (rig.session.GetFilter().z80Pages, true));
                Assert::IsFalse  (rig.session.GetFilter().everyInstruction);
                Assert::IsFalse  (rig.session.GetFilter().opcodesStop);
            }
        }



        TEST_METHOD (ThePredictionHasTheOperandsAccessesAlone)
        {
            struct Row
            {
                std::vector<Byte>            bytes;
                std::vector<PredictedTouch>  touches;
            };

            static const Row  kRows[] =
            {
                { { 0x00 },                   {} },                                                                             // NOP
                { { 0x32, 0x00, 0x20 },       { { 0x2000, PredictedAccess::Write } } },                                         // LD (2000H),A
                { { 0x34 },                   { { 0x4000, PredictedAccess::Read }, { 0x4000, PredictedAccess::Write } } },      // INC (HL)
                { { 0xDD, 0xCB, 0x05, 0x46 }, { { 0x5005, PredictedAccess::Read } } },                                          // BIT 0,(IX+5)
                { { 0xC5 },                   { { 0x2FFF, PredictedAccess::Write }, { 0x2FFE, PredictedAccess::Write } } },     // PUSH BC
                { { 0xED, 0xB0 },             { { 0x4000, PredictedAccess::Read }, { 0x6000, PredictedAccess::Write } } },      // LDIR
            };



            for (const Row & row : kRows)
            {
                HandlerRig<RegisterHandlers>  rig;
                ProcessorContext              context (rig.session, DebugProcessor::Z80);
                Z80Registers                  registers;
                AccessPrediction              prediction;
                std::wstring                  where = std::format (L"opcode {:02X}", row.bytes[0]);



                rig.target.hasZ80 = true;
                std::ranges::copy (row.bytes, rig.target.z80Memory.begin() + 0x0100);
                registers.pc = 0x0100;
                registers.hl = 0x4000;
                registers.de = 0x6000;
                registers.bc = 0x0002;
                registers.ix = 0x5000;
                registers.sp = 0x3000;
                rig.target.z80Registers = registers;

                Z80AccessPredictor::Predict (registers, context, prediction);

                Assert::AreEqual (row.touches.size(), prediction.touches.size(), where.c_str());

                for (size_t i = 0; i < row.touches.size(); i++)
                {
                    Assert::AreEqual ((int) row.touches[i].address, (int) prediction.touches[i].address, where.c_str());
                    Assert::AreEqual ((int) row.touches[i].access,  (int) prediction.touches[i].access,  where.c_str());
                }
            }
        }
    };
}
