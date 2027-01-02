#include "Pch.h"

#include "Cpu6502.h"
#include "Debugger/CallRecordCopies.h"
#include "Debugger/CallStack.h"
#include "Debugger/DebugAddress.h"
#include "Debugger/DebugMemoryView.h"
#include "Debugger/RunStopHook.h"
#include "Machines/Apple3/Apple3System.h"
#include "Machines/Apple3/Cpu6502Apple3.h"
#include "Shell/MachineHost.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3StackTests
//
//  The debugger follows the stack the program is using on the Apple ///:
//  the stack pane's page, the call record across a move of the stack, step
//  over across the alternate stack bit, and a frame's stack page through a
//  copy of the record.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (Apple3StackTests)
    {
    public:

        static constexpr Byte  kZeroPage    = 0x1A;
        static constexpr Byte  kJsr         = 0x20;
        static constexpr Byte  kRts         = 0x60;
        static constexpr Byte  kNop         = 0xEA;
        static constexpr Byte  kTxs         = 0x9A;
        static constexpr Byte  kSta         = 0x8D;
        static constexpr Byte  kRti         = 0x40;
        static constexpr Byte  kBrk         = 0x00;
        static constexpr Byte  kTsx         = 0xBA;
        static constexpr Byte  kIncAbsX     = 0xFE;
        static constexpr Byte  kSosOpen     = 0xC8;
        static constexpr Byte  kIrq         = 0x00;    // the CPU reports an interrupt as opcode $00
        static constexpr Byte  kValue       = 0x5C;
        static constexpr Byte  kRomFill     = 0xA5;
        static constexpr Byte  kPrimary     = Apple3Mmu::kEnvPrimaryStack;
        static constexpr Byte  kAlternate   = 0;


        //  A 128K Apple /// with its CPU, zero page $1A, and the primary stack.
        struct Rig
        {
            MachineHost        host;
            Apple3System     * apple3 = nullptr;
            DebugMemoryView    view   { host };

            Rig()
            {
                auto                   system = std::make_unique<Apple3System> (host.GetMemoryBus());
                std::vector<Byte>      rom (Apple3Mmu::kRomBytes, kRomFill);
                std::unique_ptr<ICpu>  cpu;
                HRESULT                hr     = S_OK;



                hr = system->Initialize (host.GetInterruptController(), Apple3Mmu::kRam128K, rom);
                Assert::AreEqual (S_OK, hr);

                apple3 = system.get();
                host.SetApple3 (std::move (system));

                cpu = std::make_unique<Cpu6502Apple3> (host.GetMemoryBus(), apple3->GetMmu());
                host.SetCpu (std::make_unique<EmuCpu> (host.GetMemoryBus(), std::move (cpu)));

                Mmu().SetZeroPage (kZeroPage);
                Mmu().SetEnvironment (kPrimary);
            }

            Apple3Mmu & Mmu() { return apple3->GetMmu(); }

            void Load (Word address, std::initializer_list<Byte> bytes)
            {
                for (Byte each : bytes)
                {
                    host.GetMemoryBus().WriteByte (address++, each);
                }
            }

            void SetPcAndSp (Word pc, Byte sp)
            {
                Cpu6502Registers  registers = host.GetCpu()->GetCpu6502()->GetRegisters();



                registers.pc = pc;
                registers.sp = sp;
                host.GetCpu()->GetCpu6502()->SetRegisters (registers);
            }
        };


        TEST_METHOD (StackPane_ReadsTheAlternateStack)
        {
            Rig   rig;
            Word  alternate = (Word) (((kZeroPage ^ 0x01) << 8) | 0x50);



            rig.Mmu().SetEnvironment (kAlternate);

            Assert::IsTrue   (rig.view.ResolveCurrentView (0x0150) == DebugAddress::MakeSystem (alternate), L"the alternate stack page");
            Assert::IsTrue   (rig.view.TryPoke (DebugAddress::MakeSystem (alternate), kValue));
            Assert::AreEqual (kValue, rig.host.GetMemoryBus().ReadByte (0x0150), L"the stack pane's read of $0150");

            rig.Mmu().SetEnvironment (kPrimary);
            Assert::IsTrue (rig.view.ResolveCurrentView (0x0150) == DebugAddress::MakeSystem (0x0150), L"the primary stack page");
        }


        TEST_METHOD (StepOver_RunsTheCallWhileItUsesAnotherStack)
        {
            //  The routine at $B010 runs on the alternate stack, raises SP
            //  above the call's level there and jumps; $B020 runs on the
            //  primary stack again and returns. Only the return on the
            //  primary stack ends the step.
            static constexpr int  kStepLimit = 32;
            Rig                   rig;
            RunStopHook           hook (rig.host, rig.view);
            RunRequest            request;
            int                   steps      = 0;
            Word                  pc         = 0;



            rig.Load (0xB000, { kJsr, 0x10, 0xB0, kNop });
            rig.Load (0xB010, { 0xA2, 0xF2, kTxs, 0x4C, 0x20, 0xB0 });
            rig.Load (0xB020, { 0xA2, 0xEE, kTxs, kRts });
            rig.SetPcAndSp (0xB000, 0xF0);

            request.kind = RunKind::StepOver;
            hook.Begin (request);

            for (steps = 0; steps < kStepLimit; steps++)
            {
                pc = rig.host.GetCpu()->GetPC();

                if (hook.ShouldStopBefore (pc))
                {
                    break;
                }

                if (pc == 0xB010)
                {
                    rig.Mmu().SetEnvironment (kAlternate);
                }

                if (pc == 0xB020)
                {
                    rig.Mmu().SetEnvironment (kPrimary);
                }

                rig.host.GetCpu()->StepOne();
            }

            Assert::AreEqual ((Word) 0xB003, pc, L"the step stopped after the call");
            Assert::AreEqual ((Byte) 0xF0, rig.host.GetCpu()->GetCpu6502()->GetRegisters().sp);
        }


        //  Steps over the instruction at $B000 and returns where the step
        //  stopped.
        static Word StepOverFromB000 (Rig & rig)
        {
            static constexpr int  kStepLimit = 32;
            RunStopHook           hook (rig.host, rig.view);
            RunRequest            request;
            Word                  pc         = 0;



            rig.SetPcAndSp (0xB000, 0xF0);

            request.kind = RunKind::StepOver;
            hook.Begin (request);

            for (int steps = 0; steps < kStepLimit; steps++)
            {
                pc = rig.host.GetCpu()->GetPC();

                if (hook.ShouldStopBefore (pc))
                {
                    break;
                }

                rig.host.GetCpu()->StepOne();
            }

            return pc;
        }


        TEST_METHOD (StepOver_RunsASosCall)
        {
            //  A SOS OPEN at $B000. The handler at the BRK vector's address
            //  moves the return address past the call's bytes, as SOS does,
            //  and returns.
            Rig   rig;
            Word  handler = 0;



            handler = (Word) (rig.host.GetMemoryBus().ReadByte (0xFFFE) | (rig.host.GetMemoryBus().ReadByte (0xFFFF) << 8));

            rig.Load (0xB000,  { kBrk, kSosOpen, 0x40, 0xB0, kNop });
            rig.Load (handler, { kTsx, kIncAbsX, 0x02, 0x01, kIncAbsX, 0x02, 0x01, kRti });

            Assert::AreEqual ((Word) 0xB004, StepOverFromB000 (rig), L"the step stopped after the call's bytes");
            Assert::AreEqual ((Byte) 0xF0, rig.host.GetCpu()->GetCpu6502()->GetRegisters().sp);
        }


        TEST_METHOD (StepOver_ABrkThatIsNotASosCall_IsOneStep)
        {
            static constexpr Byte  kNotACall = 0x01;
            Rig                    rig;
            Word                   handler   = 0;



            handler = (Word) (rig.host.GetMemoryBus().ReadByte (0xFFFE) | (rig.host.GetMemoryBus().ReadByte (0xFFFF) << 8));

            rig.Load (0xB000,  { kBrk, kNotACall, kNop, kNop });
            rig.Load (handler, { kRti });

            Assert::AreEqual (handler, StepOverFromB000 (rig), L"the step stopped in the handler");
        }


        TEST_METHOD (CallRecord_KeepsFramesOfAnotherStack)
        {
            DebugAddress       primary   = DebugAddress::MakeSystem (0x0100);
            DebugAddress       alternate = DebugAddress::MakeSystem (0x1B00);
            DebugAddress       stack     = primary;
            CallStackRecorder  recorder;



            recorder.SetPeek         ([] (Word) { return (Byte) 0; });
            recorder.SetStackLocator ([&stack] { return stack; });
            recorder.Begin (0x0800, kJsr);

            recorder.OnInstruction (0x0800, 0xF0, kJsr);
            recorder.OnInstruction (0x0900, 0xEE, kNop);
            Assert::AreEqual ((size_t) 1, recorder.GetFrames().size(), L"the call");
            Assert::IsTrue   (recorder.GetFrames().back().stack == primary);

            //  The stack moves, then a TXS and an RTS run on the alternate one.
            stack = alternate;
            recorder.OnInstruction (0x0901, 0xEE, kTxs);
            recorder.OnInstruction (0x0902, 0xFD, kRts);
            recorder.OnInstruction (0x1234, 0xFF, kNop);
            Assert::AreEqual ((size_t) 1, recorder.GetFrames().size(), L"the call on the primary stack");

            //  Back on the primary stack, the call's return ends it.
            stack = primary;
            recorder.OnInstruction (0x1235, 0xEE, kRts);
            recorder.OnInstruction (0x0803, 0xF0, kNop);
            Assert::IsTrue (recorder.GetFrames().empty(), L"the call returned");
        }


        //  A call into the bank that is mapped has that bank, whatever is
        //  mapped later, and a call site's key has the call's.
        TEST_METHOD (CallRecord_HasTheBankCalled)
        {
            DebugAddress       bank     = DebugAddress::MakeBank (2, 0);
            CallStackRecorder  recorder;



            recorder.SetPeek         ([] (Word) { return (Byte) 0; });
            recorder.SetSpaceLocator ([&bank] (Word address) { return DebugAddress::MakeInSpace (bank, address); });
            recorder.Begin (0x0800, kJsr);

            recorder.OnInstruction (0x0800, 0xF0, kJsr);
            recorder.OnInstruction (0x3000, 0xEE, kNop);
            bank = DebugAddress::MakeBank (1, 0);
            recorder.OnInstruction (0x3001, 0xEE, kNop);

            Assert::AreEqual ((size_t) 1, recorder.GetFrames().size());
            Assert::IsTrue   (recorder.GetFrames().back().targetSpace.IsSameSpace (DebugAddress::MakeBank (2, 0)));

            Assert::IsTrue   (DebugMemoryView::GetSourceSpace (DebugMemoryView::MakeSourceKey ((MemoryRegion) ((int) MemoryRegion::Bank0 + 2), 0x3000, 0))
                              == DebugAddress::MakeBank (2, 0));
            Assert::IsTrue   (DebugMemoryView::GetSourceSpace (0).IsCurrentView(), L"not known");
        }


        TEST_METHOD (CallRecord_FrameReturningEndsFramesPushedOnAnotherStack)
        {
            DebugAddress       primary   = DebugAddress::MakeSystem (0x0100);
            DebugAddress       alternate = DebugAddress::MakeSystem (0x1B00);
            DebugAddress       stack     = primary;
            CallStackRecorder  recorder;



            recorder.SetPeek         ([] (Word) { return (Byte) 0; });
            recorder.SetStackLocator ([&stack] { return stack; });
            recorder.Begin (0x0800, kJsr);

            recorder.OnInstruction (0x0800, 0xF0, kJsr);
            recorder.OnInstruction (0x0900, 0xEE, kNop);

            stack = alternate;
            recorder.OnInstruction (0x0901, 0xEE, kJsr);
            recorder.OnInstruction (0x0A00, 0xEC, kNop);
            Assert::AreEqual ((size_t) 2, recorder.GetFrames().size());

            //  The primary stack's call returns, abandoning the inner one.
            stack = primary;
            recorder.OnInstruction (0x0A01, 0xEE, kRts);
            recorder.OnInstruction (0x0803, 0xF0, kNop);
            Assert::IsTrue (recorder.GetFrames().empty());
        }


        //  A recorder whose stack page is `stack` and whose memory is `memory`,
        //  with the return address $0803 pushed below SP $F0.
        static void SetUpInterrupt (CallStackRecorder & recorder, DebugAddress & stack, std::map<Word, Byte> & memory)
        {
            memory[0x01EF] = 0x03;
            memory[0x01F0] = 0x08;

            recorder.SetPeek         ([&memory] (Word address) { return memory.contains (address) ? memory.at (address) : (Byte) 0; });
            recorder.SetStackLocator ([&stack] { return stack; });
            recorder.Begin (0x0800, kSta);
        }


        static void AssertInterruptFrameThenRti (CallStackRecorder & recorder, const DebugAddress & stack)
        {
            Assert::AreEqual ((size_t) 1, recorder.GetFrames().size(), L"the interrupt's frame");
            Assert::IsTrue   (recorder.GetFrames().back().kind == CallFrameKind::Irq);
            Assert::IsTrue   (recorder.GetFrames().back().stack == stack, L"on the new stack page");

            recorder.OnInstruction (0xF001, 0xED, kRti);
            recorder.OnInstruction (0x0803, 0xF0, kNop);
            Assert::IsTrue (recorder.GetFrames().empty(), L"the RTI ended it");
        }


        TEST_METHOD (CallRecord_InterruptAfterAStackMove_IsOnTheNewPage)
        {
            //  The store to the zero page register runs, the CPU reports the
            //  interrupt taken in place of the next instruction, and the
            //  handler begins.
            DebugAddress          stack     = DebugAddress::MakeSystem (0x0100);
            DebugAddress          alternate = DebugAddress::MakeSystem (0x1B00);
            std::map<Word, Byte>  memory;
            CallStackRecorder     recorder;



            SetUpInterrupt (recorder, stack, memory);

            recorder.OnInstruction (0x0800, 0xF0, kSta);
            stack = alternate;
            recorder.OnInstruction (0x0803, 0xF0, kIrq);
            recorder.OnInstruction (0xF000, 0xED, kNop);

            AssertInterruptFrameThenRti (recorder, alternate);
        }


        TEST_METHOD (CallRecord_InterruptHeldAcrossAStackMove_IsOnTheNewPage)
        {
            //  The instruction the interrupt replaced was held before the
            //  stack moved, with no report of the interrupt itself.
            DebugAddress          stack     = DebugAddress::MakeSystem (0x0100);
            DebugAddress          alternate = DebugAddress::MakeSystem (0x1B00);
            std::map<Word, Byte>  memory;
            CallStackRecorder     recorder;



            SetUpInterrupt (recorder, stack, memory);

            recorder.OnInstruction (0x0803, 0xF0, kNop);
            stack = alternate;
            recorder.OnInstruction (0xF000, 0xED, kNop);

            AssertInterruptFrameThenRti (recorder, alternate);
        }


        TEST_METHOD (CallRecordCopy_KeepsTheFramesStackPage)
        {
            CallRecord         record;
            CallRecord         copy;
            CallStackFrame     frame;
            std::vector<Byte>  bytes;



            frame.stackLevel = 0xF0;
            frame.stack      = DebugAddress::MakeSystem (0x1B00);
            record.isActive  = true;
            record.frames.push_back (frame);

            CallRecordCopies::Pack (record, bytes);
            Assert::AreEqual (S_OK, CallRecordCopies::Unpack (bytes, copy));
            Assert::AreEqual ((size_t) 1, copy.frames.size());
            Assert::IsTrue   (copy.frames[0].stack == frame.stack);
        }
    };
}





