#include "Pch.h"

#include "ControllerRig.h"
#include "Debugger/DebuggerController.h"
#include "Debugger/DebugSession.h"
#include "Debugger/DebugZ80.h"
#include "Debugger/HeatAccessJump.h"
#include "Debugger/Reverse/ReverseController.h"
#include "Debugger/Reverse/ReverseStopTest.h"
#include "Debugger/Reverse/Z80CallSearch.h"
#include "EmuTests/InlineWorkQueue.h"
#include "EmuTests/ReverseSessionRig.h"
#include "InMemoryPipeTransport.h"
#include "resource.h"
#include "Shell/CpuCommandDispatcher.h"
#include "Shell/EmulatorShell.h"
#include "Shell/MachineBuilder.h"
#include "Shell/ShellDebugger.h"
#include "UiTests/InMemoryFileSystem.h"
#include "HResultAssert.h"
#include "Z80MachineRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerTests
{
    using Card = Z80MachineRig::Card;

    static constexpr Card            s_kCards[] = { Card::SoftCard, Card::ZRam, Card::Premium };
    static constexpr DebugProcessor  s_k6502    = DebugProcessor::M6502;
    static constexpr DebugProcessor  s_kZ80     = DebugProcessor::Z80;





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Z80ReverseProgram
    //
    //  A Z80 loop with a call inside a call, a PUSH and a POP, and a block move.
    //  The inner routine passes control to the 6502, whose loop passes it
    //  back from a routine. On a Premium SoftCard IIe both loops run.
    //
    ////////////////////////////////////////////////////////////////////////////////

    struct Z80ReverseProgram
    {
        static constexpr Word  kLoop       = 0x0003;
        static constexpr Word  kAfterOuter = 0x0006;
        static constexpr Word  kBlock      = 0x0011;
        static constexpr Word  kAfterBlock = 0x0013;
        static constexpr Word  kOuter      = 0x0020;
        static constexpr Word  kInnerCall  = 0x0021;
        static constexpr Word  kAfterInner = 0x0024;
        static constexpr Word  kInner      = 0x0030;
        static constexpr Word  kAfterStore = 0x0034;
        static constexpr Word  kCell       = 0x2000;
        static constexpr Word  kMain       = 0x0300;
        static constexpr Word  k6502After  = 0x0303;
        static constexpr Word  k6502Call   = 0x0310;



        static void Put (MachineHost & machine, Card card, Word address, std::initializer_list<Byte> bytes)
        {
            for (Byte value : bytes)
            {
                if (card == Card::Premium)
                {
                    machine.GetPremiumSoftCard()->WriteMemory (address++, value);
                }
                else
                {
                    machine.GetMemoryBus().WriteByte ((Word) (address++ + 0x1000), value);
                }
            }
        }



        static void Load (MachineHost & machine, Card card)
        {
            Byte  z80Page = (Byte) (card == Card::ZRam ? 0xE7 : card == Card::SoftCard ? 0xE4 : 0x23);
            Word  control = (Word) (card == Card::ZRam ? 0xC700 : card == Card::SoftCard ? 0xC400 : 0x2300);
            Word  address = kMain;



            Put (machine, card, 0x0000, { 0x31, 0x00, 0x30,             // 0000  LD SP,$3000
                                          0xCD, 0x20, 0x00,             // 0003  CALL $0020
                                          0xF5,                         // 0006  PUSH AF
                                          0xF1,                         // 0007  POP AF
                                          0x21, 0x00, 0x21,             // 0008  LD HL,$2100
                                          0x11, 0x00, 0x22,             // 000B  LD DE,$2200
                                          0x01, 0x04, 0x00,             // 000E  LD BC,$0004
                                          0xED, 0xB0,                   // 0011  LDIR
                                          0x18, 0xEE });                // 0013  JR $0003
            Put (machine, card, kOuter, { 0xD5,                         // 0020  PUSH DE
                                          0xCD, 0x30, 0x00,             // 0021  CALL $0030
                                          0xD1,                         // 0024  POP DE
                                          0xC9 });                      // 0025  RET
            Put (machine, card, kInner, { 0x3C,                         // 0030  INC A
                                          0x32, 0x00, 0x20,             // 0031  LD ($2000),A
                                          0x32, 0x00, z80Page,          // 0034  LD ($E400),A
                                          0xC9 });                      // 0037  RET

            for (Byte value : { 0x20, 0x10, 0x03,                       // 0300  JSR $0310
                                0x4C, 0x00, 0x03 })                     // 0303  JMP $0300
            {
                machine.GetMemoryBus().WriteByte (address++, value);
            }

            address = k6502Call;

            for (Byte value : { (Byte) 0x8D, (Byte) control, (Byte) (control >> 8),     // 0310  STA $C400
                                (Byte) 0x60 })                                          // 0313  RTS
            {
                machine.GetMemoryBus().WriteByte (address++, value);
            }

            machine.GetCpu()->SetPC (kMain);

            if (card == Card::Premium)
            {
                machine.GetMemoryBus().WriteByte (PremiumSoftCard::kRegisterAddress, PremiumSoftCard::kRun | PremiumSoftCard::kNotReset);
            }
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Z80CallSearchTests
    //
    //  Where a step back over or out of Z80 code lands, from lists of
    //  instructions, newest first.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Z80CallSearchTests)
    {
    public:

        using Kind   = Z80FlowKind;
        using Result = Z80CallSearch::Result;

        struct Landing
        {
            Result  result = Result::Search;
            size_t  taken  = 0;
        };



        static ReplayStackLevel  At (Word pc, Word sp, Kind kind = Kind::Plain) { return { sp, pc, s_kZ80, kind }; }



        static Landing Run (Z80CallSearch & search, std::initializer_list<ReplayStackLevel> levels)
        {
            Landing  landing;



            for (const ReplayStackLevel & level : levels)
            {
                landing.taken++;
                landing.result = search.TakeEarlier (level);

                if (landing.result != Result::Search)
                {
                    break;
                }
            }

            return landing;
        }



        static void CheckOver (Word pc, Word sp, std::initializer_list<ReplayStackLevel> levels, Result result, size_t taken, const wchar_t * what)
        {
            auto     search  = std::make_unique<Z80CallSearch>();
            Landing  landing;



            search->BeginOver (pc, sp);
            landing = Run (*search, levels);

            Assert::AreEqual ((int) result, (int) landing.result, what);
            Assert::AreEqual (taken, landing.taken, what);
        }



        static void CheckOut (Word sp, std::initializer_list<ReplayStackLevel> levels, Result result, size_t taken, const wchar_t * what)
        {
            auto     search  = std::make_unique<Z80CallSearch>();
            Landing  landing;



            search->BeginOut (sp);
            landing = Run (*search, levels);

            Assert::AreEqual ((int) result, (int) landing.result, what);
            Assert::AreEqual (taken, landing.taken, what);
        }



        TEST_METHOD (Over_AnInstructionThatIsNoReturnIsOneStep)
        {
            CheckOver (0x0101, 0x3000, { At (0x0100, 0x3000) },                          Result::Here, 1, L"a plain instruction");
            CheckOver (0x0101, 0x3000, { At (0x0100, 0x2FFE) },                          Result::Here, 1, L"POP adds two to SP as RET does");
            CheckOver (0x0101, 0x3000, { At (0x0100, 0x3000, Kind::ConditionalReturn) }, Result::Here, 1, L"a return that wasn't taken");
            CheckOver (0x0100, 0x2FFE, { At (0x0010, 0x3000, Kind::Call) },              Result::Here, 1, L"into a routine from its call");
        }



        TEST_METHOD (Over_AReturnGoesToItsCall)
        {
            CheckOver (0x0103, 0x3000, { At (0x0201, 0x2FFE, Kind::Return),
                                         At (0x0200, 0x2FFE),
                                         At (0x0100, 0x3000, Kind::Call) },
                       Result::Here, 3, L"CALL");
            CheckOver (0x0101, 0x3000, { At (0x0009, 0x2FFE, Kind::ConditionalReturn),
                                         At (0x0008, 0x2FFE),
                                         At (0x0100, 0x3000, Kind::Restart) },
                       Result::Here, 3, L"RST and a conditional return");
            CheckOver (0x0103, 0x0000, { At (0x0201, 0xFFFE, Kind::Return),
                                         At (0x0100, 0x0000, Kind::ConditionalCall) },
                       Result::Here, 2, L"a stack at the top of memory");
        }



        //  POP HL, a read of the bytes after the call, PUSH HL, and RET.
        TEST_METHOD (Over_AReturnPastInlineBytesGoesToItsCall)
        {
            CheckOver (0x0110, 0x3000, { At (0x0204, 0x2FFE, Kind::Return),
                                         At (0x0203, 0x3000),
                                         At (0x0202, 0x3000),
                                         At (0x0201, 0x2FFE),
                                         At (0x0100, 0x3000, Kind::Call) },
                       Result::Here, 5, L"the call");
        }



        //  CP/M's BDOS has a stack above the program's.
        TEST_METHOD (Over_AReturnFromCodeWithItsOwnStackGoesToItsCall)
        {
            CheckOver (0x0103, 0x3000, { At (0xD006, 0x2FFE, Kind::Return),
                                         At (0xD005, 0xE000),
                                         At (0xD004, 0xDFFE, Kind::Return),
                                         At (0xD001, 0xE000, Kind::Call),
                                         At (0xD000, 0x2FFE),
                                         At (0x0100, 0x3000, Kind::Call) },
                       Result::Here, 6, L"the call");
        }



        //  PUSH HL and RET jump to the address in HL.
        TEST_METHOD (Over_AReturnWithNoCallIsOneStep)
        {
            CheckOver (0x0110, 0x3000, { At (0x0108, 0x2FFE, Kind::Return),
                                         At (0x0107, 0x3000),
                                         At (0x0201, 0x2FFE, Kind::Return),
                                         At (0x0100, 0x3000, Kind::Call) },
                       Result::First, 3, L"the call before it had returned");
            CheckOver (0x0110, 0x3000, { At (0x0108, 0x2FFE, Kind::Return),
                                         At (0x0107, 0x3000),
                                         At (0x0106, 0x3002) },
                       Result::First, 3, L"the routine began");
            CheckOver (0x0500, 0x3000, { At (0x0108, 0x2FFE, Kind::Return),
                                         At (0x0100, 0x3000, Kind::Call) },
                       Result::First, 2, L"a call that returns somewhere else");
        }



        TEST_METHOD (Over_ABlockInstructionGoesToItsFirstPass)
        {
            CheckOver (0x0102, 0x3000, { At (0x0100, 0x3000, Kind::RepeatingBlock),
                                         At (0x0100, 0x3000, Kind::RepeatingBlock),
                                         At (0x00FE, 0x3000) },
                       Result::Previous, 3, L"the one taken before");
        }



        TEST_METHOD (Out_GoesToTheNewestCallThatHasNotReturned)
        {
            CheckOut (0x2FFC, { At (0x0201, 0x2FFA, Kind::Return),
                                At (0x0300, 0x2FFA),
                                At (0x0200, 0x2FFC, Kind::Call),
                                At (0x01FF, 0x2FFC, Kind::ConditionalCall),
                                At (0x01FE, 0x2FFE),
                                At (0x0100, 0x3000, Kind::Call) },
                      Result::Here, 6, L"past a call that returned, one that wasn't taken, and a PUSH");
        }



        TEST_METHOD (Out_ACallThatTheStackHasPassedIsNotTheCaller)
        {
            CheckOut (0x3002, { At (0x0201, 0x2FFE),
                                At (0x0100, 0x3000, Kind::Call),
                                At (0x00A0, 0x3002),
                                At (0x0090, 0x3004, Kind::Call) },
                      Result::Here, 4, L"LD SP dropped the inner call");
        }



        TEST_METHOD (Out_FromCodeWithItsOwnStackGoesToItsCall)
        {
            CheckOut (0xE000, { At (0xD001, 0xDFFE, Kind::Return),
                                At (0xD010, 0xE000, Kind::Call),
                                At (0xD000, 0x2FFE),
                                At (0x0100, 0x3000, Kind::Call) },
                      Result::Here, 4, L"the call on the program's stack");
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Z80ReverseTests
    //
    //  The reverse commands through Z80 code on each card, compared with the
    //  instructions of the live run.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Z80ReverseTests)
    {
    public:

        using Program = Z80ReverseProgram;

        struct Sample
        {
            uint64_t        position  = 0;
            DebugProcessor  processor = s_k6502;
            Word            pc        = 0;
            uint64_t        checksum  = 0;
        };



        struct Rig : Z80MachineRig
        {
            static constexpr uint64_t  kWarmupCycles = 40'000;
            static constexpr int       kSamples      = 6'000;        // more than a keyframe apart

            ReverseController    controller { machine };
            std::vector<Sample>  samples;
            ReverseResult        result;



            explicit Rig (Card which) : Z80MachineRig (which)
            {
                Program::Load (machine, which);
                AssertSucceeded (controller.Start (ReverseSessionRig::MakeSettings (1)), L"Start");
            }

            ~Rig()
            {
                controller.Stop();
            }

            Sample GetSample()
            {
                DebugZ80  z80 = DebugZ80::Find (machine);



                return { machine.GetRunner().GetPosition(), z80.isNext ? s_kZ80 : s_k6502, z80.isNext ? z80.cpu->GetRegisters().pc : machine.GetCpu()->GetPC() };
            }

            //  Runs, and then adds a sample for each of the last instructions, the
            //  last few with a checksum of the machine, and one for the end.
            void Record (int checksums = 0)
            {
                machine.GetRunner().RunCycles (kWarmupCycles);

                for (int i = 0; i < kSamples; i++)
                {
                    Sample  sample = GetSample();



                    if (i >= kSamples - checksums)
                    {
                        sample.checksum = ReverseSessionRig::Checksum (machine);
                    }

                    samples.push_back (sample);
                    (void) machine.GetRunner().StepOne();
                }

                samples.push_back (GetSample());
            }

            //  The index of the newest sample before one, for a processor and a
            //  PC. A PC of -1 is any.
            size_t FindBefore (size_t before, DebugProcessor processor, int pc = -1) const
            {
                for (size_t i = before; i > 0; i--)
                {
                    if (samples[i - 1].processor == processor && (pc < 0 || samples[i - 1].pc == pc))
                    {
                        return i - 1;
                    }
                }

                Assert::Fail (L"no such sample");
                return 0;
            }

            void SeekTo (size_t index)
            {
                AssertSucceeded (controller.GetSeeker().SeekToPosition (samples[index].position, result), L"SeekToPosition");
            }

            void CheckLanding (size_t index, const char * what)
            {
                std::wstring  where = On (card, what);



                Assert::IsTrue   (result.outcome == ReverseOutcome::Moved, where.c_str());
                Assert::AreEqual (samples[index].position, machine.GetRunner().GetPosition(), where.c_str());
            }
        };



        static std::wstring  On (Card card, const std::string & what) { return TextEncoding::NarrowToWide (std::format ("{} on card {}", what, (int) card)); }



        //  Where one processor runs at a time, a step back is to the
        //  instruction before, of either one. Where both run, it is to the one
        //  before for the current processor.
        static void CheckStepBacks (Card card)
        {
            static constexpr int  kSteps = 26;



            for (DebugProcessor processor : { s_kZ80, s_k6502 })
            {
                Rig     rig (card);
                size_t  at      = Rig::kSamples;
                size_t  crossed = 0;



                rig.Record (Rig::kSamples / 10);
                rig.controller.GetStepper().SetProcessor (processor);

                for (int i = 0; i < kSteps; i++)
                {
                    std::string  what = std::format ("step {} for processor {}", i, (int) processor);



                    at = (card == Card::Premium) ? rig.FindBefore (at, processor) : at - 1;

                    AssertSucceeded (rig.controller.GetStepper().StepBack (rig.result), L"StepBack");
                    rig.CheckLanding (at, what.c_str());

                    Assert::AreEqual (rig.samples[at].checksum, ReverseSessionRig::Checksum (rig.machine), On (card, what).c_str());
                    Assert::IsTrue   (rig.result.processor == rig.samples[at].processor, On (card, what).c_str());

                    crossed += rig.samples[at].processor != rig.samples[at + 1].processor ? 1 : 0;
                }

                Assert::IsTrue (crossed > 1, On (card, "the steps go through both processors' code").c_str());
            }
        }



        TEST_METHOD (StepBack_OnSoftCard_GoesThroughTheLiveInstructions) { CheckStepBacks (Card::SoftCard); }
        TEST_METHOD (StepBack_OnZRam_GoesThroughTheLiveInstructions)     { CheckStepBacks (Card::ZRam); }
        TEST_METHOD (StepBack_OnPremium_GoesThroughTheLiveInstructions)  { CheckStepBacks (Card::Premium); }



        //  From each Z80 instruction of the end of the run.
        static void CheckStepBackOvers (Card card)
        {
            static constexpr int  kStarts = 30;
            Rig                   rig     (card);
            size_t                at      = Rig::kSamples;



            rig.Record();
            rig.controller.GetStepper().SetProcessor (s_kZ80);

            for (int i = 0; i < kStarts; i++)
            {
                size_t  expected = 0;



                at = rig.FindBefore (at, s_kZ80);

                switch (rig.samples[at].pc)
                {
                case Program::kAfterOuter: expected = rig.FindBefore (at, s_kZ80, Program::kLoop);                                                        break;
                case Program::kAfterInner: expected = rig.FindBefore (at, s_kZ80, Program::kInnerCall);                                                   break;
                case Program::kAfterBlock: expected = rig.FindBefore (at, s_kZ80, Program::kBlock - 3);
                                           while (rig.samples[++expected].pc != Program::kBlock || rig.samples[expected].processor != s_kZ80) {}          break;
                default:                   expected = rig.FindBefore (at, s_kZ80);                                                                        break;
                }

                //  From a pass of the block instruction, to the first one.
                if (rig.samples[at].pc == Program::kBlock && rig.samples[expected].pc == Program::kBlock)
                {
                    while (rig.samples[rig.FindBefore (expected, s_kZ80)].pc == Program::kBlock)
                    {
                        expected = rig.FindBefore (expected, s_kZ80);
                    }
                }

                rig.SeekTo (at);
                AssertSucceeded (rig.controller.GetStepper().StepBackOver (rig.result), L"StepBackOver");
                rig.CheckLanding (expected, std::format ("from {:04X}, sample {}", rig.samples[at].pc, at).c_str());
                Assert::IsTrue (rig.result.processor == s_kZ80, On (card, "the stop is the Z80's").c_str());
            }
        }



        TEST_METHOD (StepBackOver_OnSoftCard_GoesToTheCallOrTheInstructionBefore) { CheckStepBackOvers (Card::SoftCard); }
        TEST_METHOD (StepBackOver_OnZRam_GoesToTheCallOrTheInstructionBefore)     { CheckStepBackOvers (Card::ZRam); }
        TEST_METHOD (StepBackOver_OnPremium_GoesToTheCallOrTheInstructionBefore)  { CheckStepBackOvers (Card::Premium); }



        TEST_METHOD (StepBackOut_GoesToTheCallOfTheRoutine)
        {
            static constexpr int  kStarts = 40;



            for (Card card : s_kCards)
            {
                Rig     rig   (card);
                size_t  at    = Rig::kSamples;
                int     inner = 0;
                int     outer = 0;



                rig.Record();
                rig.controller.GetStepper().SetProcessor (s_kZ80);

                for (int i = 0; i < kStarts; i++)
                {
                    bool  isInner = false;
                    bool  isOuter = false;



                    at      = rig.FindBefore (at, s_kZ80);
                    isInner = rig.samples[at].pc >= Program::kInner;
                    isOuter = !isInner && rig.samples[at].pc >= Program::kOuter;
                    inner  += isInner;
                    outer  += isOuter;

                    if (isInner || isOuter)
                    {
                        rig.SeekTo (at);
                        AssertSucceeded (rig.controller.GetStepper().StepBackOut (rig.result), L"StepBackOut");
                        rig.CheckLanding (rig.FindBefore (at, s_kZ80, isInner ? Program::kInnerCall : Program::kLoop), std::format ("from {:04X}", rig.samples[at].pc).c_str());
                    }
                }

                Assert::IsTrue (inner > 0 && outer > 0, On (card, "both routines").c_str());
            }
        }



        //  The Z80's instructions between the 6502's are passed over, and its
        //  stack pointer isn't taken for the 6502's.
        TEST_METHOD (StepBackOverAndOut_InThe6502sCode)
        {
            for (Card card : s_kCards)
            {
                Rig     rig    (card);
                size_t  after  = 0;
                size_t  call   = 0;
                size_t  inside = 0;



                rig.Record();
                rig.controller.GetStepper().SetProcessor (s_k6502);

                after  = rig.FindBefore (Rig::kSamples, s_k6502, Program::k6502After);
                call   = rig.FindBefore (after, s_k6502, Program::kMain);
                inside = rig.FindBefore (after, s_k6502);

                rig.SeekTo (after);
                AssertSucceeded (rig.controller.GetStepper().StepBackOver (rig.result), L"StepBackOver");
                rig.CheckLanding (call, "over the routine");
                Assert::IsTrue (rig.result.processor == s_k6502, On (card, "the stop is the 6502's").c_str());

                rig.SeekTo (inside);
                AssertSucceeded (rig.controller.GetStepper().StepBackOut (rig.result), L"StepBackOut");
                rig.CheckLanding (call, "out of the routine");
            }
        }



        //  With no instruction of the current processor earlier in history, it
        //  is one instruction back.
        TEST_METHOD (StepBackOver_WithNoneEarlierIsOneInstruction)
        {
            for (Card card : { Card::SoftCard, Card::ZRam })
            {
                Rig  rig (card);



                (void) rig.machine.GetRunner().StepOne();
                (void) rig.machine.GetRunner().StepOne();
                Assert::IsTrue (DebugZ80::Find (rig.machine).isNext, On (card, "the Z80's first instruction is next").c_str());

                AssertSucceeded  (rig.controller.GetStepper().StepBackOver (rig.result), L"StepBackOver");
                Assert::AreEqual ((int) Program::k6502Call, (int) rig.machine.GetCpu()->GetPC(), On (card, "the store that passed control").c_str());
                Assert::IsTrue   (rig.result.processor == s_k6502, On (card, "the 6502's").c_str());
            }
        }



        TEST_METHOD (ReverseContinue_StopsAtAZ80Breakpoint)
        {
            for (Card card : s_kCards)
            {
                Rig              rig      (card);
                ReverseStopTest  stopTest (rig.session);
                uint64_t         replayed = 0;



                rig.Record();
                rig.RunOk ("BP Z80:30");

                AssertSucceeded  (rig.controller.GetSeeker().ReverseContinue (stopTest, rig.result), L"ReverseContinue");
                rig.CheckLanding (rig.FindBefore (Rig::kSamples, s_kZ80, Program::kInner), "the breakpoint");
                Assert::IsTrue   (rig.result.processor == s_kZ80, On (card, "it is the Z80's").c_str());
                Assert::AreEqual (0u, rig.session.GetBreakpoints().GetAll().front().hits, On (card, "a replay counts no hit").c_str());

                //  A page where nothing ran has nothing to replay.
                rig.RunOk ("BPC *");
                rig.RunOk ("BP Z80:5000");
                rig.SeekTo (Rig::kSamples - 1);
                replayed = rig.controller.GetReplayer().GetReplayedCount();
                AssertSucceeded (rig.controller.GetSeeker().ReverseContinue (stopTest, rig.result), L"ReverseContinue");
                Assert::IsTrue  (rig.result.outcome == ReverseOutcome::AtHistoryStart, On (card, "nothing stops").c_str());
                Assert::IsTrue  (rig.controller.GetReplayer().GetReplayedCount() - replayed < (uint64_t) Rig::kSamples * 2, On (card, "without a replay of it all").c_str());
            }
        }



        TEST_METHOD (ReverseContinue_StopsAtAZ80Opcode)
        {
            for (Card card : s_kCards)
            {
                Rig              rig      (card);
                ReverseStopTest  stopTest (rig.session);



                rig.Record();
                rig.RunOk ("Z80:BRKOP LDIR");

                AssertSucceeded  (rig.controller.GetSeeker().ReverseContinue (stopTest, rig.result), L"ReverseContinue");
                rig.CheckLanding (rig.FindBefore (Rig::kSamples, s_kZ80, Program::kBlock), "the LDIR");
            }
        }



        //  The other processor's instruction at the same address isn't a stop.
        TEST_METHOD (ReverseContinue_ABreakpointIsForOneProcessor)
        {
            for (Card card : s_kCards)
            {
                Rig              rig      (card);
                ReverseStopTest  stopTest (rig.session);



                rig.Record();
                rig.RunOk ("BP M6502:30");
                rig.RunOk ("BP Z80:303");

                AssertSucceeded (rig.controller.GetSeeker().ReverseContinue (stopTest, rig.result), L"ReverseContinue");
                Assert::IsTrue  (rig.result.outcome == ReverseOutcome::AtHistoryStart, On (card, "nothing stops").c_str());
            }
        }



        TEST_METHOD (ReverseContinue_AConditionUsesTheZ80sRegistersThen)
        {
            for (Card card : s_kCards)
            {
                Rig              rig      (card);
                ReverseStopTest  stopTest (rig.session);
                Z80Registers     then;
                size_t           at       = 0;



                rig.Record();
                at = rig.FindBefore (rig.FindBefore (rig.FindBefore (Rig::kSamples, s_kZ80, Program::kInner), s_kZ80, Program::kInner), s_kZ80, Program::kInner);
                rig.SeekTo (at);
                then = DebugZ80::Find (rig.machine).cpu->GetRegisters();

                rig.RunOk  (std::format ("BP Z80:30 IF A==${:02X}", then.af >> 8));
                rig.SeekTo (Rig::kSamples - 1);
                AssertSucceeded  (rig.controller.GetSeeker().ReverseContinue (stopTest, rig.result), L"ReverseContinue");
                rig.CheckLanding (at, "the pass with that value");
            }
        }



        //  The Z80's write, at the address of either processor, after it and
        //  before it. The debugger's breakpoints count nothing.
        TEST_METHOD (ReverseContinue_StopsAtTheZ80sMemoryAccess)
        {
            for (Card card : s_kCards)
            {
                for (const char * mode : { "", " BEFORE" })
                {
                    for (const char * address : { "Z80:BPMW 2000", "M6502:BPMW 3000" })
                    {
                        Rig              rig      (card);
                        ReverseStopTest  stopTest (rig.session);
                        size_t           after    = 0;
                        std::string      line     = std::string (address) + mode;
                        bool             isZ80    = line.starts_with ("Z80");
                        StopEvent        stop;



                        //  On a Premium SoftCard IIe the Z80's memory isn't at
                        //  a 6502 address.
                        if (card == Card::Premium && line.starts_with ("M6502"))
                        {
                            continue;
                        }

                        rig.Record();
                        rig.RunOk (line);

                        after = rig.FindBefore (Rig::kSamples, s_kZ80, Program::kAfterStore);

                        //  After the store and before what is next, which can
                        //  be the 6502's.
                        after = *mode ? rig.FindBefore (after, s_kZ80) : rig.FindBefore (after, s_kZ80) + 1;

                        AssertSucceeded  (rig.controller.GetSeeker().ReverseContinue (stopTest, rig.result), L"ReverseContinue");
                        rig.CheckLanding (after, line.c_str());
                        Assert::IsTrue   (rig.result.processor == s_kZ80, On (card, line).c_str());

                        Assert::IsTrue   (stopTest.TryTakeStop (rig.result.position, stop) && stop.watch.has_value(), On (card, line).c_str());
                        Assert::AreEqual (rig.session.GetWatchpoints().GetAll().front().id, stop.watch->id, On (card, line).c_str());
                        Assert::AreEqual (isZ80 ? 0x2000 : 0x3000, (int) stop.watch->address, On (card, line).c_str());
                        Assert::IsTrue   (stop.watch->space == (isZ80 ? s_kZ80 : s_k6502), On (card, line).c_str());
                        Assert::IsTrue   (stop.watch->processor == s_kZ80, On (card, line).c_str());

                        Assert::AreEqual (0u, rig.session.GetWatchpoints().GetAll().front().hits, On (card, line).c_str());
                        Assert::IsFalse  (rig.session.GetWatchpoints().HasPendingStop(), On (card, line).c_str());
                    }
                }
            }
        }



        //  The breakpoint at each of a row of landings, one instruction apart. On
        //  a Premium SoftCard IIe some of them are in one 6502 cycle.
        TEST_METHOD (ReverseContinue_EachLandingHasItsBreakpoint)
        {
            static constexpr int  kLandings = 8;



            for (Card card : { Card::SoftCard, Card::Premium })
            {
                Rig                      rig        (card);
                ReverseStopTest          stopTest   (rig.session);
                size_t                   at         = Rig::kSamples;
                int                      id         = 0;
                int                      sameCycles = 0;
                std::optional<uint64_t>  lastCycle;



                rig.Record();
                rig.RunOk ("Z80:BP 0:FFFF");
                id = rig.session.GetBreakpoints().GetAll().front().id;

                for (int i = 0; i < kLandings; i++)
                {
                    std::string  what  = std::format ("landing {}", i);
                    uint64_t     cycle = 0;
                    StopEvent    stop;



                    at = rig.FindBefore (at, s_kZ80);
                    AssertSucceeded  (rig.controller.GetSeeker().ReverseContinue (stopTest, rig.result), L"ReverseContinue");
                    rig.CheckLanding (at, what.c_str());

                    Assert::IsTrue (stopTest.TryTakeStop (rig.result.position, stop), On (card, what).c_str());
                    Assert::IsTrue (stop.reason == StopReason::Breakpoint && stop.breakpointId == id, On (card, what).c_str());

                    cycle       = rig.machine.GetCpu()->GetTotalCycles();
                    sameCycles += (lastCycle == cycle) ? 1 : 0;
                    lastCycle   = cycle;
                }

                Assert::IsTrue (card != Card::Premium || sameCycles > 0, L"two landings were in one cycle");
            }
        }



        //  The fetch of an instruction isn't the program's read.
        TEST_METHOD (ReverseContinue_AFetchIsNoMemoryRead)
        {
            for (Card card : s_kCards)
            {
                Rig              rig      (card);
                ReverseStopTest  stopTest (rig.session);



                rig.Record();
                rig.RunOk ("Z80:BPMR 30:37");

                AssertSucceeded (rig.controller.GetSeeker().ReverseContinue (stopTest, rig.result), L"ReverseContinue");
                Assert::IsTrue  (rig.result.outcome == ReverseOutcome::AtHistoryStart, On (card, "nothing stops").c_str());
            }
        }



        //  The command runs after its line ends, when the current processor can
        //  be another one.
        TEST_METHOD (AStepBackIsForTheProcessorThatWasCurrentAtItsLine)
        {
            Rig             rig  (Card::Premium);
            DebugProcessor  took = s_k6502;



            rig.session.SetReverseRequester ([] (ReverseCommand, uint64_t) { return true; });

            for (DebugProcessor current : { s_k6502, s_kZ80 })
            {
                DebugProcessor  other = (current == s_kZ80) ? s_k6502 : s_kZ80;



                rig.RunOk (current == s_kZ80 ? "CPU Z80" : "CPU 6502");
                rig.RunOk ("T-");
                rig.RunOk (other == s_kZ80 ? "CPU Z80" : "CPU 6502");

                took = rig.session.TakeReverseProcessor();
                Assert::IsTrue (took == current, L"the line's");

                took = rig.session.TakeReverseProcessor();
                Assert::IsTrue (took == other, L"a command from no line is for the current one");
            }
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Z80ReverseShellTests
    //
    //  The stop that the debugger reports after a reverse command that lands in
    //  Z80 code.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Z80ReverseShellTests)
    {
    public:

        struct ShellRig
        {
            static constexpr uint64_t  kOpenAt   = 5000;
            static constexpr int       kBudgetMb = 16;

            InMemoryPipeTransport           transport;
            InMemoryFileSystem              files;
            InlineWorkQueue                 queue;
            std::unique_ptr<EmulatorShell>  shell    = std::make_unique<EmulatorShell>();
            DebuggerController            * debugger = nullptr;
            MachineBuildServices            services;
            MachineBuilder                  builder  { shell->GetMachine(), services };



            explicit ShellRig (Card card)
            {
                MachineHost                          & machine    = shell->GetMachine();
                MachineConfig                          config;
                std::unique_ptr<DebuggerController>    controller;



                TestMachine::LoadConfig (Z80MachineRig::GetMachineId (card), config);
                config.slots.clear();
                Z80MachineRig::With (card) (config, services);

                machine.SetPrng               (std::make_unique<Prng> (TestMachine::kSeed));
                machine.SetVideoTiming        (std::make_unique<VideoTiming>());
                machine.SetCurrentMachineName (TextEncoding::NarrowToWide (Z80MachineRig::GetMachineId (card)));
                machine.GetConfig() = config;

                AssertSucceeded (builder.Build (config), L"the shell's machine builds");
                machine.PowerCycle();
                Z80ReverseProgram::Load (machine, card);

                shell->GetDebugger().PrepareFramebuffers();
                shell->GetDebugger().GetHistory().GetCallReplayer().SetWorkQueue (&queue);

                Dispatch (IDM_DEBUG_REVERSE_OPTIONS, [] (IDebugCommandTarget & debug) { debug.ApplyReverseOptions (true, kBudgetMb); });

                while (machine.GetRunner().GetPosition() < kOpenAt)
                {
                    (void) machine.GetRunner().StepOne();
                }

                controller = std::make_unique<DebuggerController> (machine, ControllerRig::Paused (shell->GetCpuManager()), transport, files, nullptr, 1);
                AssertSucceeded (controller->Open(), L"the debugger opens");

                debugger = controller.get();
                shell->GetDebugger().AttachDebugger (std::move (controller));
            }

            ~ShellRig()
            {
                shell->GetDebugger().CloseDebugger();
                shell.reset();
            }

            void Dispatch (WORD id, DebugCall call)
            {
                EmulatorCommand  command;



                command.id   = id;
                command.call = std::move (call);

                shell->DispatchCpuCommand (command);
            }

            void Reverse (ReverseCommand reverse)
            {
                Dispatch (IDM_DEBUG_REVERSE, [reverse] (IDebugCommandTarget & debug) { debug.RunReverseCommand (reverse, 0); });
            }
        };



        TEST_METHOD (TheStopIsForTheProcessorItLandedOn)
        {
            for (Card card : s_kCards)
            {
                ShellRig        rig     (card);
                DebugSession  & session = rig.debugger->GetSession();
                MachineHost   & machine = rig.shell->GetMachine();
                std::wstring    where   = std::format (L"card {}", (int) card);
                int             id      = 0;



                session.ExecuteLine ("CPU 6502");
                session.ExecuteLine ("BP Z80:30");
                id = session.GetBreakpoints().GetAll().back().id;

                rig.Reverse (ReverseCommand::ReverseContinue);

                Assert::IsTrue   (session.GetProcessor() == s_kZ80, where.c_str());
                Assert::IsTrue   (session.GetLastStopReason() == StopReason::Breakpoint, where.c_str());
                Assert::IsTrue   (session.GetLastStopBreakpoint() == id, where.c_str());
                Assert::AreEqual ((int) Z80ReverseProgram::kInner, (int) DebugZ80::Find (machine).cpu->GetRegisters().pc, where.c_str());

                rig.Reverse (ReverseCommand::StepBackOut);

                Assert::IsTrue   (session.GetProcessor() == s_kZ80, where.c_str());
                Assert::IsTrue   (session.GetLastStopReason() == StopReason::Step, where.c_str());
                Assert::AreEqual ((int) Z80ReverseProgram::kInnerCall, (int) DebugZ80::Find (machine).cpu->GetRegisters().pc, where.c_str());
            }
        }



        //  A Ctrl+click on a cell that the Z80 wrote, and then on the address
        //  that the 6502 writes. Going back to the Z80's write is for the Z80 also
        //  while both processors run.
        TEST_METHOD (AHeatMapAccessIsShownForTheProcessorThatMadeIt)
        {
            static constexpr int  kSteps = 2000;



            for (Card card : s_kCards)
            {
                ShellRig            rig     (card);
                DebugSession      & session = rig.debugger->GetSession();
                MachineHost       & machine = rig.shell->GetMachine();
                std::wstring        where   = std::format (L"card {}", (int) card);
                HeatAccessRequest   request;



                session.GetTarget().SetHeatMapOn (true);

                for (int i = 0; i < kSteps; i++)
                {
                    (void) machine.GetRunner().StepOne();
                }

                request.isWrite = true;
                request.bank    = HeatMapOptions::Bank::Z80;
                request.address = Z80ReverseProgram::kCell;
                session.ExecuteLine ("CPU 6502");
                rig.Dispatch (IDM_DEBUG_VIEW, [request] (IDebugCommandTarget & debug) { debug.RunDebugHeatMapAccess (request); });

                Assert::IsTrue (session.GetProcessor() == s_kZ80, where.c_str());

                request.bank    = HeatMapOptions::Bank::Cpu;
                request.address = (Word) (card == Card::ZRam ? 0xC700 : card == Card::SoftCard ? 0xC400 : 0x2300);
                rig.Dispatch (IDM_DEBUG_VIEW, [request] (IDebugCommandTarget & debug) { debug.RunDebugHeatMapAccess (request); });

                Assert::IsTrue (session.GetProcessor() == s_k6502, where.c_str());

                request.isWrite  = true;
                request.isRewind = true;
                request.bank     = HeatMapOptions::Bank::Z80;
                request.address  = Z80ReverseProgram::kCell;
                rig.Dispatch (IDM_DEBUG_VIEW, [request] (IDebugCommandTarget & debug) { debug.RunDebugHeatMapAccess (request); });

                Assert::IsTrue   (session.GetProcessor() == s_kZ80, where.c_str());
                Assert::AreEqual ((int) Z80ReverseProgram::kAfterStore, (int) DebugZ80::Find (machine).cpu->GetRegisters().pc, where.c_str());
            }
        }



        //  The debugger's call record has the cycle of the 6502's JSR. The Z80
        //  can have instructions at that cycle too.
        TEST_METHOD (A6502StepBackOutUsesTheCallRecord)
        {
            static constexpr Word  kReturn = 0x0313;
            static constexpr int   kStarts = 12;



            for (Card card : s_kCards)
            {
                ShellRig        rig     (card);
                DebugSession  & session = rig.debugger->GetSession();
                MachineHost   & machine = rig.shell->GetMachine();
                std::wstring    where   = std::format (L"card {}", (int) card);



                session.ExecuteLine ("CPU 6502");

                for (int i = 0; i < kStarts; i++)
                {
                    int  budget = Z80MachineRig::kBudget;



                    do
                    {
                        (void) machine.GetRunner().StepOne();
                    }
                    while (--budget > 0 && (machine.GetCpu()->GetPC() != kReturn || DebugZ80::Find (machine).isNext));

                    Assert::IsTrue (budget > 0, where.c_str());

                    rig.Reverse (ReverseCommand::StepBackOut);

                    Assert::AreEqual ((int) Z80ReverseProgram::kMain, (int) machine.GetCpu()->GetPC(), where.c_str());
                    Assert::IsFalse  (DebugZ80::Find (machine).isNext, where.c_str());
                    Assert::IsTrue   (session.GetProcessor() == s_k6502, where.c_str());

                    rig.Reverse (ReverseCommand::GoLive);
                }
            }
        }



        //  Both processors run, so the step back is for the current one.
        TEST_METHOD (OnAPremiumCard_AStepBackIsForTheCurrentProcessor)
        {
            ShellRig        rig     (Card::Premium);
            DebugSession  & session = rig.debugger->GetSession();
            MachineHost   & machine = rig.shell->GetMachine();



            for (DebugProcessor processor : { s_kZ80, s_k6502, s_kZ80 })
            {
                session.ExecuteLine (processor == s_kZ80 ? "CPU Z80" : "CPU 6502");

                for (int i = 0; i < 5; i++)
                {
                    rig.Reverse (ReverseCommand::StepBack);
                    Assert::IsTrue (session.GetProcessor() == processor);
                    Assert::IsTrue (DebugZ80::Find (machine).isNext == (processor == s_kZ80));
                }
            }
        }
    };
}
