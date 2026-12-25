#include "Pch.h"

#include "Cpu6502.h"
#include "ICpu.h"
#include "TestHelpers.h"
#include "TestCpu65C02.h"
#include "Core/Cpu65C02.h"
#include "Core/InterruptController.h"
#include "Core/MemoryBus.h"
#include "Core/MemoryBusCpu.h"
#include "Devices/Via6522.h"
#include "Machines/Apple2/Common/MockingboardCard.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CpuIrqTests
//
//  Drives Cpu6502's IRQ/NMI vectored-dispatch logic exclusively through the
//  CPU-family-agnostic ICpu::SetInterruptLine surface plus ICpu::Step.
//  All scenarios honor constitution §II Test Isolation by setting up CPU
//  state via TestCpu::InitForTest — no host filesystem, registry, or
//  network access.
//
//  Vectors:
//    $FFFE/$FFFF — IRQ
//    $FFFA/$FFFB — NMI
//
////////////////////////////////////////////////////////////////////////////////

namespace Apple2eFidelity
{
    static constexpr Word   kIrqHandler = 0x9000;
    static constexpr Word   kNmiHandler = 0xA000;
    static constexpr Word   kStartPc    = 0x8000;

    // Via6522Timer1IrqReachesCpuThroughHostLoop bounds.
    static constexpr Word   kNopFieldBytes = 64;    // NOP scratch the CPU runs before the IRQ fires
    static constexpr int    kMaxHostSteps  = 200;   // host-loop iterations before we give up

    static constexpr Byte   kOpPlp    = 0x28;
    static constexpr Byte   kOpRti    = 0x40;
    static constexpr Byte   kOpCli    = 0x58;
    static constexpr Byte   kOpSei    = 0x78;
    static constexpr Byte   kOpNop    = 0xEA;
    static constexpr Byte   kIFlagBit = 0x04;


    template <typename TCpu>
    static void SeedVectors (TCpu & cpu)
    {
        cpu.PokeWord (0xFFFA, kNmiHandler);
        cpu.PokeWord (0xFFFC, kStartPc);
        cpu.PokeWord (0xFFFE, kIrqHandler);
    }


    TEST_CLASS (CpuIrqTests)
    {
    public:
        TEST_METHOD (AssertedIrqWithIClearDispatchesViaFFFE)
        {
            TestCpu     cpu;
            ICpu      & iface  = cpu;
            uint32_t    cycles = 0;
            HRESULT     hr     = S_OK;



            cpu.InitForTest (kStartPc);
            SeedVectors (cpu);
            cpu.Status().flags.interruptDisable = 0;

            iface.SetInterruptLine (CpuInterruptKind::kMaskable, true);

            hr = iface.Step (cycles);
            Assert::AreEqual (S_OK, hr);
            Assert::AreEqual (kIrqHandler, cpu.RegPC(),
                              L"PC should be loaded from $FFFE/$FFFF");
            Assert::AreEqual (static_cast<uint32_t> (7), cycles,
                              L"IRQ dispatch should consume 7 cycles");
        }


        TEST_METHOD (AssertedIrqWithISetIsIgnored)
        {
            TestCpu     cpu;
            ICpu      & iface  = cpu;
            uint32_t    cycles = 0;
            HRESULT     hr     = S_OK;



            cpu.InitForTest (kStartPc);
            SeedVectors (cpu);
            cpu.Poke (kStartPc, 0xEA);  // NOP
            cpu.Status().flags.interruptDisable = 1;

            iface.SetInterruptLine (CpuInterruptKind::kMaskable, true);

            hr = iface.Step (cycles);
            Assert::AreEqual (S_OK, hr);

            Assert::AreEqual (static_cast<Word> (kStartPc + 1), cpu.RegPC(),
                              L"With I=1, IRQ must be ignored and NOP must run");
        }


        TEST_METHOD (IrqPushesCorrectPCAndStatus)
        {
            TestCpu     cpu;
            ICpu      & iface     = cpu;
            uint32_t    cycles    = 0;
            Byte        spBefore  = 0;
            Byte        pushedHi  = 0;
            Byte        pushedLo  = 0;
            Byte        pushedP   = 0;
            HRESULT     hr        = S_OK;



            cpu.InitForTest (kStartPc);
            SeedVectors (cpu);

            cpu.RegSP() = 0xFF;
            cpu.Status().status               = 0;
            cpu.Status().flags.alwaysOne      = 1;
            cpu.Status().flags.carry          = 1;
            cpu.Status().flags.zero           = 1;
            cpu.Status().flags.interruptDisable = 0;

            spBefore = cpu.RegSP();

            iface.SetInterruptLine (CpuInterruptKind::kMaskable, true);

            hr = iface.Step (cycles);
            Assert::AreEqual (S_OK, hr);

            // Stack frame: PCH at $01FF, PCL at $01FE, P at $01FD; SP=$FC.
            pushedHi = cpu.Peek (0x0100 + spBefore);
            pushedLo = cpu.Peek (0x0100 + spBefore - 1);
            pushedP  = cpu.Peek (0x0100 + spBefore - 2);

            Assert::AreEqual (static_cast<Byte> (kStartPc >> 8), pushedHi,
                              L"PCH must be pushed first");
            Assert::AreEqual (static_cast<Byte> (kStartPc & 0xFF), pushedLo,
                              L"PCL must be pushed second");
            Assert::AreEqual (static_cast<Byte> (spBefore - 3), cpu.RegSP(),
                              L"SP should drop by 3 (PCH + PCL + P)");

            // B (0x10) cleared on hardware IRQ; U (0x20) always set on push;
            // C (0x01) and Z (0x02) preserved from before.
            Assert::AreEqual (static_cast<Byte> (0x00), static_cast<Byte> (pushedP & 0x10),
                              L"B flag must be CLEAR on hardware IRQ");
            Assert::AreEqual (static_cast<Byte> (0x20), static_cast<Byte> (pushedP & 0x20),
                              L"U flag must be SET on pushed status");
            Assert::AreEqual (static_cast<Byte> (0x01), static_cast<Byte> (pushedP & 0x01),
                              L"Carry preserved on pushed status");
            Assert::AreEqual (static_cast<Byte> (0x02), static_cast<Byte> (pushedP & 0x02),
                              L"Zero preserved on pushed status");
        }


        TEST_METHOD (IrqSetsIFlagOnEntry)
        {
            TestCpu     cpu;
            ICpu      & iface  = cpu;
            uint32_t    cycles = 0;
            HRESULT     hr     = S_OK;



            cpu.InitForTest (kStartPc);
            SeedVectors (cpu);
            cpu.Status().flags.interruptDisable = 0;

            iface.SetInterruptLine (CpuInterruptKind::kMaskable, true);

            hr = iface.Step (cycles);
            Assert::AreEqual (S_OK, hr);

            Assert::AreEqual (static_cast<Byte> (1),
                              static_cast<Byte> (cpu.Status().flags.interruptDisable),
                              L"I flag must be set after IRQ entry");
        }


        TEST_METHOD (ClearIrqBeforeDispatchIsNoop)
        {
            TestCpu     cpu;
            ICpu      & iface  = cpu;
            uint32_t    cycles = 0;
            HRESULT     hr     = S_OK;



            cpu.InitForTest (kStartPc);
            SeedVectors (cpu);
            cpu.Poke (kStartPc, 0xEA);  // NOP
            cpu.Status().flags.interruptDisable = 0;

            iface.SetInterruptLine (CpuInterruptKind::kMaskable, true);
            iface.SetInterruptLine (CpuInterruptKind::kMaskable, false);

            hr = iface.Step (cycles);
            Assert::AreEqual (S_OK, hr);

            Assert::AreEqual (static_cast<Word> (kStartPc + 1), cpu.RegPC(),
                              L"Cleared IRQ must not dispatch — NOP must execute");
        }


        TEST_METHOD (NmiEdgeDispatchesViaFFFAEvenWithISet)
        {
            TestCpu     cpu;
            ICpu      & iface  = cpu;
            uint32_t    cycles = 0;
            HRESULT     hr     = S_OK;



            cpu.InitForTest (kStartPc);
            SeedVectors (cpu);
            cpu.Status().flags.interruptDisable = 1;

            iface.SetInterruptLine (CpuInterruptKind::kNonMaskable, true);

            hr = iface.Step (cycles);
            Assert::AreEqual (S_OK, hr);

            Assert::AreEqual (kNmiHandler, cpu.RegPC(),
                              L"NMI must dispatch via $FFFA regardless of I flag");
            Assert::AreEqual (static_cast<uint32_t> (7), cycles,
                              L"NMI dispatch should consume 7 cycles");
        }


        // Host-loop dispatch (TryStepInterrupt + StepOne).
        //
        // The shell run loop drives the CPU with StepOne -- which does NOT
        // check interrupts -- gated on TryStepInterrupt. These tests exercise
        // that gating directly. Without it the loop silently dropped every
        // maskable IRQ, the regression that hid until the Mockingboard became
        // the first device in Casso to assert one.

        TEST_METHOD (HostStepLoopServicesAssertedIrq)
        {
            TestCpu     cpu;
            ICpu      & iface   = cpu;
            bool        tookIrq = false;



            cpu.InitForTest (kStartPc);
            SeedVectors (cpu);
            cpu.Poke (kStartPc, 0xEA);   // NOP -- must NOT run; IRQ pre-empts it
            cpu.Status().flags.interruptDisable = 0;

            iface.SetInterruptLine (CpuInterruptKind::kMaskable, true);

            // One iteration of the shell's exact stepping pattern.
            tookIrq = cpu.TryStepInterrupt();
            if (!tookIrq)
            {
                cpu.StepOne();
            }

            Assert::IsTrue (tookIrq,
                            L"Host step loop must dispatch the asserted IRQ");
            Assert::AreEqual (kIrqHandler, cpu.RegPC(),
                              L"PC must vector to the IRQ handler via the StepOne loop");
            Assert::AreEqual (static_cast<Byte> (7), cpu.GetLastInstructionCycles(),
                              L"Interrupt step must report 7 cycles for host cycle accounting");
        }


        TEST_METHOD (HostStepLoopHonorsIFlag)
        {
            TestCpu     cpu;
            ICpu      & iface   = cpu;
            bool        tookIrq = false;



            cpu.InitForTest (kStartPc);
            SeedVectors (cpu);
            cpu.Poke (kStartPc, 0xEA);   // NOP -- must run because I=1 masks the IRQ
            cpu.Status().flags.interruptDisable = 1;

            iface.SetInterruptLine (CpuInterruptKind::kMaskable, true);

            tookIrq = cpu.TryStepInterrupt();
            if (!tookIrq)
            {
                cpu.StepOne();
            }

            Assert::IsFalse (tookIrq, L"IRQ must not dispatch while I=1");
            Assert::AreEqual (static_cast<Word> (kStartPc + 1), cpu.RegPC(),
                              L"With I=1 the NOP must run instead of vectoring");
        }


        TEST_METHOD (HostStepLoopServicesNmiEdge)
        {
            TestCpu     cpu;
            ICpu      & iface  = cpu;
            bool        took   = false;



            cpu.InitForTest (kStartPc);
            SeedVectors (cpu);
            cpu.Status().flags.interruptDisable = 1;   // NMI ignores I

            iface.SetInterruptLine (CpuInterruptKind::kNonMaskable, true);

            took = cpu.TryStepInterrupt();
            if (!took)
            {
                cpu.StepOne();
            }

            Assert::IsTrue (took, L"Host step loop must dispatch the NMI edge");
            Assert::AreEqual (kNmiHandler, cpu.RegPC(),
                              L"NMI must vector via $FFFA through the StepOne loop");
        }


        // A 6502 samples IRQ before the last cycle of an instruction, so CLI,
        // SEI and PLP change the I flag too late for the poll that follows
        // them. RTI restores it in time.

        TEST_METHOD (CliDelaysIrqOneInstruction)
        {
            std::unique_ptr<TestCpu>       nmos = std::make_unique<TestCpu>();
            std::unique_ptr<TestCpu65C02>  cmos = std::make_unique<TestCpu65C02>();



            CheckIrqIsDelayedOneInstruction (*nmos, kOpCli);
            CheckIrqIsDelayedOneInstruction (*cmos, kOpCli);
        }


        TEST_METHOD (PlpThatClearsIDelaysIrqOneInstruction)
        {
            std::unique_ptr<TestCpu>       nmos = std::make_unique<TestCpu>();
            std::unique_ptr<TestCpu65C02>  cmos = std::make_unique<TestCpu65C02>();



            CheckIrqIsDelayedOneInstruction (*nmos, kOpPlp);
            CheckIrqIsDelayedOneInstruction (*cmos, kOpPlp);
        }


        TEST_METHOD (SeiDoesNotMaskAnIrqThatIsAlreadyPending)
        {
            std::unique_ptr<TestCpu>       nmos = std::make_unique<TestCpu>();
            std::unique_ptr<TestCpu65C02>  cmos = std::make_unique<TestCpu65C02>();



            CheckIrqIsTakenAfterIIsSet (*nmos, kOpSei);
            CheckIrqIsTakenAfterIIsSet (*cmos, kOpSei);
        }


        TEST_METHOD (PlpThatSetsIDoesNotMaskAnIrqThatIsAlreadyPending)
        {
            std::unique_ptr<TestCpu>       nmos = std::make_unique<TestCpu>();
            std::unique_ptr<TestCpu65C02>  cmos = std::make_unique<TestCpu65C02>();



            CheckIrqIsTakenAfterIIsSet (*nmos, kOpPlp);
            CheckIrqIsTakenAfterIIsSet (*cmos, kOpPlp);
        }


        TEST_METHOD (SeiMasksAnIrqAssertedAnInstructionLater)
        {
            std::unique_ptr<TestCpu>  cpu = std::make_unique<TestCpu>();



            PrepareForIrqDelay (*cpu, kOpSei, 0);

            StepHostLoop (*cpu);   // SEI
            StepHostLoop (*cpu);   // NOP
            cpu->SetInterruptLine (CpuInterruptKind::kMaskable, true);
            StepHostLoop (*cpu);   // NOP

            Assert::AreEqual (static_cast<Word> (kStartPc + 3), cpu->RegPC(),
                              L"The flag from before SEI applies to one poll only");
        }


        TEST_METHOD (RtiThatClearsIDoesNotDelayIrq)
        {
            std::unique_ptr<TestCpu>       nmos = std::make_unique<TestCpu>();
            std::unique_ptr<TestCpu65C02>  cmos = std::make_unique<TestCpu65C02>();



            CheckRtiDoesNotDelayIrq (*nmos);
            CheckRtiDoesNotDelayIrq (*cmos);
        }


        TEST_METHOD (NmiAfterSeiDoesNotLeaveIrqUnmasked)
        {
            std::unique_ptr<TestCpu>  cpu = std::make_unique<TestCpu>();



            PrepareForIrqDelay (*cpu, kOpSei, 0);
            cpu->Poke (kNmiHandler, kOpNop);

            StepHostLoop (*cpu);   // SEI
            cpu->SetInterruptLine (CpuInterruptKind::kMaskable, true);
            cpu->SetInterruptLine (CpuInterruptKind::kNonMaskable, true);

            StepHostLoop (*cpu);
            Assert::AreEqual (kNmiHandler, cpu->RegPC(), L"NMI has priority over the pending IRQ");

            StepHostLoop (*cpu);
            Assert::AreEqual (static_cast<Word> (kNmiHandler + 1), cpu->RegPC(),
                              L"The NMI handler runs with IRQ masked");
        }


        TEST_METHOD (CliDelaysIrqThroughStep)
        {
            std::unique_ptr<TestCpu>  cpu    = std::make_unique<TestCpu>();
            ICpu                    & iface  = *cpu;
            uint32_t                  cycles = 0;



            PrepareForIrqDelay (*cpu, kOpCli, kIFlagBit);
            iface.SetInterruptLine (CpuInterruptKind::kMaskable, true);

            Assert::AreEqual (S_OK, iface.Step (cycles));
            Assert::AreEqual (S_OK, iface.Step (cycles));
            Assert::AreEqual (static_cast<Word> (kStartPc + 2), cpu->RegPC(),
                              L"The instruction after CLI must run");

            Assert::AreEqual (S_OK, iface.Step (cycles));
            Assert::AreEqual (kIrqHandler, cpu->RegPC());
        }


        TEST_METHOD (Via6522Timer1IrqReachesCpuThroughHostLoop)
        {
            Via6522               via;
            bool                  reachedHandler = false;
            Word                  a              = 0;
            int                   i              = 0;



            // End-to-end reproduction of the Rescue Raiders "won't start" hang:
            // a Mockingboard VIA Timer1 IRQ must actually vector the CPU when
            // the shell drives it with the StepOne loop. Wires
            // Via6522 -> InterruptController -> 6502 exactly as MachineManager
            // does, then runs the host loop until (or fails to reach) the
            // handler.
            TestCpu               cpu;
            InterruptController   ic  (&cpu);



            cpu.InitForTest (kStartPc);
            SeedVectors (cpu);
            for (a = kStartPc; a < kStartPc + kNopFieldBytes; ++a)
            {
                cpu.Poke (a, 0xEA);      // NOP field so StepOne makes progress
            }

            cpu.Status().flags.interruptDisable = 0;

            Assert::AreEqual (S_OK, via.AttachInterruptController (&ic),
                              L"VIA must bind to the interrupt controller");

            // Timer1 continuous mode, T1 IRQ enabled, short latch so it
            // underflows within a handful of NOPs.
            via.WriteRegister (Via6522::kRegAcr,  Via6522::kAcrT1Continuous);
            via.WriteRegister (Via6522::kRegIer,  Via6522::kIerSetClear | Via6522::kIrqTimer1);
            via.WriteRegister (Via6522::kRegT1LL, 0x10);
            via.WriteRegister (Via6522::kRegT1CH, 0x00);   // load+arm, count = 0x0010

            for (i = 0; i < kMaxHostSteps && !reachedHandler; ++i)
            {
                if (!cpu.TryStepInterrupt())
                {
                    cpu.StepOne();
                }

                via.Tick (cpu.GetLastInstructionCycles());

                if (cpu.RegPC() == kIrqHandler)
                {
                    reachedHandler = true;
                }
            }

            Assert::IsTrue (reachedHandler,
                            L"Timer1 IRQ must vector the CPU to its handler via the host StepOne loop");
        }


        // An IRQ with a known cycle. The CPU samples the line on the
        // second-to-last cycle of an instruction, so a line asserted later than
        // two cycles before the end is taken one instruction later.

        TEST_METHOD (IrqAssertedAtTheEndOfAnInstructionIsTakenOneLater)
        {
            CheckTimedIrq (0, true);
        }


        TEST_METHOD (IrqAssertedOnTheLastCycleIsTakenOneLater)
        {
            CheckTimedIrq (1, true);
        }


        TEST_METHOD (IrqAssertedOnTheSecondToLastCycleIsTaken)
        {
            CheckTimedIrq (2, false);
        }


        ////////////////////////////////////////////////////////////////////////
        //
        //  IrqAfterATakenBranch
        //
        //  An NMOS branch taken within its page samples IRQ on its first cycle
        //  only, so a line asserted on its second cycle is taken one
        //  instruction later. A branch that crosses a page or isn't taken, and
        //  every branch on a 65C02, samples on the second-to-last cycle.
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (IrqAfterATakenBranch)
        {
            static constexpr Byte  kForward  = 0x02;
            static constexpr Byte  kBackward = 0x80;



            Assert::IsTrue  (IsIrqDelayedByBranch<MemoryBusCpu> (2, kForward,  true),  L"Taken within the page");
            Assert::IsFalse (IsIrqDelayedByBranch<MemoryBusCpu> (3, kForward,  true),  L"Asserted before the branch");
            Assert::IsFalse (IsIrqDelayedByBranch<MemoryBusCpu> (2, kBackward, true),  L"Taken across a page");
            Assert::IsFalse (IsIrqDelayedByBranch<MemoryBusCpu> (2, kForward,  false), L"Not taken");
            Assert::IsFalse (IsIrqDelayedByBranch<Cpu65C02>     (2, kForward,  true),  L"65C02");
        }


        // The branch's one sample is a cycle earlier, so an IRQ released on its
        // second-to-last cycle is taken too.
        TEST_METHOD (IrqReleasedDuringATakenBranch)
        {
            Assert::IsTrue  (IsIrqReleasedInBranchTaken<MemoryBusCpu> (2));
            Assert::IsFalse (IsIrqReleasedInBranchTaken<MemoryBusCpu> (3));
            Assert::IsTrue  (IsIrqReleasedInBranchTaken<Cpu65C02>     (1));
            Assert::IsFalse (IsIrqReleasedInBranchTaken<Cpu65C02>     (2));
        }


        TEST_METHOD (UntimedIrqIsTakenAtTheNextPoll)
        {
            std::unique_ptr<TestCpu>  cpu = std::make_unique<TestCpu>();



            PrepareForTimedIrq (*cpu);
            cpu->SetInterruptLine (CpuInterruptKind::kMaskable, true);
            StepCountedLoop (*cpu);

            Assert::AreEqual (kIrqHandler, cpu->RegPC());
        }


        TEST_METHOD (UntimedAssertionAfterATimedOneIsReleasedIsNotDelayed)
        {
            std::unique_ptr<TestCpu>  cpu = std::make_unique<TestCpu>();



            PrepareForTimedIrq (*cpu);
            cpu->AssertInterruptLineAt (CpuInterruptKind::kMaskable, cpu->GetCycleCount());
            cpu->SetInterruptLine      (CpuInterruptKind::kMaskable, false);
            cpu->SetInterruptLine      (CpuInterruptKind::kMaskable, true);
            StepCountedLoop (*cpu);

            Assert::AreEqual (kIrqHandler, cpu->RegPC());
        }


        TEST_METHOD (ReassertingAnIrqDoesNotDelayIt)
        {
            std::unique_ptr<TestCpu>  cpu = std::make_unique<TestCpu>();



            PrepareForTimedIrq (*cpu);
            cpu->AssertInterruptLineAt (CpuInterruptKind::kMaskable, cpu->GetCycleCount() - 2);
            cpu->AssertInterruptLineAt (CpuInterruptKind::kMaskable, cpu->GetCycleCount());
            StepCountedLoop (*cpu);

            Assert::AreEqual (kIrqHandler, cpu->RegPC(), L"The first assertion's cycle applies");
        }


        TEST_METHOD (UntimedReassertionDoesNotChangeTheCycle)
        {
            std::unique_ptr<TestCpu>  cpu = std::make_unique<TestCpu>();



            PrepareForTimedIrq (*cpu);
            cpu->AssertInterruptLineAt (CpuInterruptKind::kMaskable, cpu->GetCycleCount());
            cpu->SetInterruptLine      (CpuInterruptKind::kMaskable, true);
            StepCountedLoop (*cpu);

            Assert::AreEqual (static_cast<Word> (kStartPc + 1), cpu->RegPC());
        }


        ////////////////////////////////////////////////////////////////////////
        //
        //  Timed releases
        //
        //  The line is asserted two instructions back and released in the last
        //  one, whose end is the poll. The CPU samples the line on that
        //  instruction's second-to-last cycle, so the interrupt is taken if the
        //  line goes high after it.
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (IrqReleasedAtTheEndOfAnInstructionIsTaken)
        {
            Assert::IsTrue (IsReleasedIrqTaken (0));
        }


        TEST_METHOD (IrqReleasedOnTheLastCycleIsTaken)
        {
            Assert::IsTrue (IsReleasedIrqTaken (1));
        }


        TEST_METHOD (IrqReleasedByTheSecondToLastCycleIsNotTaken)
        {
            Assert::IsFalse (IsReleasedIrqTaken (2));
            Assert::IsFalse (IsReleasedIrqTaken (3));
        }


        TEST_METHOD (IrqReleasedWithNoCycleIsNotTaken)
        {
            std::unique_ptr<TestCpu>  cpu = std::make_unique<TestCpu>();



            PrepareForReleasedIrq (*cpu);
            cpu->SetInterruptLine (CpuInterruptKind::kMaskable, false);
            Assert::IsFalse (cpu->TryStepInterrupt());

            // It also ends a timed release that the poll would have taken.
            PrepareForReleasedIrq (*cpu);
            cpu->ReleaseInterruptLineAt (CpuInterruptKind::kMaskable, cpu->GetCycleCount());
            cpu->SetInterruptLine       (CpuInterruptKind::kMaskable, true);
            cpu->SetInterruptLine       (CpuInterruptKind::kMaskable, false);
            Assert::IsFalse (cpu->TryStepInterrupt());
        }


        TEST_METHOD (ReleasedIrqIsMaskedByI)
        {
            std::unique_ptr<TestCpu>  cpu = std::make_unique<TestCpu>();



            PrepareForReleasedIrq (*cpu);
            cpu->Status().flags.interruptDisable = 1;
            cpu->ReleaseInterruptLineAt (CpuInterruptKind::kMaskable, cpu->GetCycleCount());
            Assert::IsFalse (cpu->TryStepInterrupt());

            // The next instruction's poll is too late for it.
            StepCountedLoop (*cpu);
            cpu->Status().flags.interruptDisable = 0;
            Assert::IsFalse (cpu->TryStepInterrupt());
        }


        TEST_METHOD (ReleasedIrqIsPolledWithTheFlagFromBeforeSeiAndCli)
        {
            for (Byte opcode : { kOpSei, kOpCli })
            {
                std::unique_ptr<TestCpu>  cpu = std::make_unique<TestCpu>();



                PrepareForTimedIrq (*cpu);
                cpu->Poke (kStartPc, opcode);
                cpu->Status().flags.interruptDisable = (opcode == kOpCli) ? 1 : 0;
                cpu->AssertInterruptLineAt (CpuInterruptKind::kMaskable, cpu->GetCycleCount());
                StepCountedLoop (*cpu);
                cpu->ReleaseInterruptLineAt (CpuInterruptKind::kMaskable, cpu->GetCycleCount());

                Assert::AreEqual (opcode == kOpSei, cpu->TryStepInterrupt());
            }
        }


        TEST_METHOD (IrqReleasedBeforeItIsSampledIsNotTaken)
        {
            std::unique_ptr<TestCpu>  cpu = std::make_unique<TestCpu>();



            PrepareForTimedIrq (*cpu);
            StepCountedLoop (*cpu);
            cpu->AssertInterruptLineAt  (CpuInterruptKind::kMaskable, cpu->GetCycleCount() - 1);
            cpu->ReleaseInterruptLineAt (CpuInterruptKind::kMaskable, cpu->GetCycleCount());
            Assert::IsFalse (cpu->TryStepInterrupt());

            StepCountedLoop (*cpu);
            Assert::IsFalse (cpu->TryStepInterrupt());
        }


        TEST_METHOD (IrqReleasedAndAssertedAgainIsPolledForBothAssertions)
        {
            std::unique_ptr<TestCpu>  cpu = std::make_unique<TestCpu>();



            // The first assertion is sampled, and the second is too late.
            PrepareForReleasedIrq (*cpu);
            cpu->ReleaseInterruptLineAt (CpuInterruptKind::kMaskable, cpu->GetCycleCount() - 1);
            cpu->AssertInterruptLineAt  (CpuInterruptKind::kMaskable, cpu->GetCycleCount());
            Assert::IsTrue (cpu->TryStepInterrupt());

            // The line is high on the cycle of the sample.
            PrepareForReleasedIrq (*cpu);
            cpu->ReleaseInterruptLineAt (CpuInterruptKind::kMaskable, cpu->GetCycleCount() - 2);
            cpu->AssertInterruptLineAt  (CpuInterruptKind::kMaskable, cpu->GetCycleCount() - 1);
            Assert::IsFalse (cpu->TryStepInterrupt());

            StepCountedLoop (*cpu);
            Assert::IsTrue (cpu->TryStepInterrupt(), L"The second assertion is taken one instruction later");
        }


        TEST_METHOD (ReleaseOfALineThatIsNotAssertedIsIgnored)
        {
            std::unique_ptr<TestCpu>  cpu = std::make_unique<TestCpu>();



            PrepareForReleasedIrq (*cpu);
            cpu->ReleaseInterruptLineAt (CpuInterruptKind::kMaskable, cpu->GetCycleCount() - 2);
            cpu->ReleaseInterruptLineAt (CpuInterruptKind::kMaskable, cpu->GetCycleCount());
            Assert::IsFalse (cpu->TryStepInterrupt(), L"The first release applies");
        }


        TEST_METHOD (ZeroedCycleCounterEndsAReleasedIrq)
        {
            std::unique_ptr<TestCpu>  cpu   = std::make_unique<TestCpu>();
            uint64_t                  total = 0;



            PrepareForReleasedIrq (*cpu);
            cpu->ReleaseInterruptLineAt (CpuInterruptKind::kMaskable, cpu->GetCycleCount());

            for (total = 0; total <= 20; total++)
            {
                *cpu->GetCycleCounterPtr() = total;
                Assert::IsFalse (cpu->TryStepInterrupt());
            }

            PrepareForReleasedIrq (*cpu);
            cpu->ReleaseInterruptLineAt (CpuInterruptKind::kMaskable, 0);
            cpu->ResetCycles();
            Assert::IsFalse (cpu->TryStepInterrupt());
        }


        // At every total around the assertion cycle, and at zero, an asserted
        // line is ignored for one instruction at most.
        TEST_METHOD (ZeroedCycleCounterDoesNotBlockAnAssertedIrq)
        {
            static constexpr uint64_t  kAsserted  = 10;
            static constexpr uint64_t  kMaxTotal  = 20;

            std::unique_ptr<TestCpu>  cpu   = std::make_unique<TestCpu>();
            uint64_t                  total = 0;



            for (total = 0; total <= kMaxTotal; total++)
            {
                PrepareForTimedIrq (*cpu);
                cpu->SetInterruptLine      (CpuInterruptKind::kMaskable, false);
                cpu->AssertInterruptLineAt (CpuInterruptKind::kMaskable, kAsserted);
                *cpu->GetCycleCounterPtr() = total;

                if (total == 0)
                {
                    Assert::IsTrue (cpu->TryStepInterrupt());
                }
                else
                {
                    StepCountedLoop (*cpu);
                    StepCountedLoop (*cpu);
                    Assert::AreEqual (static_cast<Byte> (1), static_cast<Byte> (cpu->Status().flags.interruptDisable));
                }
            }
        }


        TEST_METHOD (ResetCyclesMakesAnAssertedIrqDue)
        {
            std::unique_ptr<TestCpu>  cpu = std::make_unique<TestCpu>();



            PrepareForTimedIrq (*cpu);
            cpu->ResetCycles();
            cpu->AssertInterruptLineAt (CpuInterruptKind::kMaskable, 0);
            Assert::IsFalse (cpu->TryStepInterrupt());

            cpu->ResetCycles();
            Assert::IsTrue (cpu->TryStepInterrupt());
        }


        ////////////////////////////////////////////////////////////////////////
        //
        //  Timer1IrqAfterSeiIsMasked / Timer1IrqBeforeSeiIsTaken
        //
        //  A 6502 or 65C02 on a real bus with a Mockingboard in slot 4. The
        //  store that enables the Timer 1 interrupt is followed by either SEI,
        //  with the underflow at the end of it, or a 3-cycle ORA, with the
        //  underflow after its first cycle.
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Timer1IrqAfterSeiIsMasked)
        {
            static constexpr Byte  kCount = 7;   // $0001 after the store to IER



            Assert::AreEqual<Word> (0, RunTimer1Program<MemoryBusCpu> (kCount, { kOpSei, kOpNop }));
            Assert::AreEqual<Word> (0, RunTimer1Program<Cpu65C02>     (kCount, { kOpSei, kOpNop }));
        }


        TEST_METHOD (Timer1IrqBeforeSeiIsTaken)
        {
            static constexpr Byte  kCount    = 6;   // $0000 after the store to IER
            static constexpr Byte  kOpOraZp  = 0x05;



            Assert::AreEqual<Word> (kTimerTestPc + 2, RunTimer1Program<MemoryBusCpu> (kCount, { kOpOraZp, 0x00, kOpSei }));
            Assert::AreEqual<Word> (kTimerTestPc + 2, RunTimer1Program<Cpu65C02>     (kCount, { kOpOraZp, 0x00, kOpSei }));
        }


        ////////////////////////////////////////////////////////////////////////
        //
        //  Timer1FlagClearedBy...
        //
        //  The Timer 1 flag is set early in the access's instruction, which
        //  then clears it, on a real bus with a Mockingboard in slot 4. The
        //  interrupt handler has no flag to find.
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (Timer1FlagClearedByTheLastCycleStillInterrupts)
        {
            static constexpr Byte  kCount = 6;   // $0000 after the store to IER



            // LDA T1C-L reads it on its last cycle.
            CheckClearedTimer1<MemoryBusCpu> (kCount, { 0xAD, 0x04, 0xC4 }, true);
            CheckClearedTimer1<Cpu65C02>     (kCount, { 0xAD, 0x04, 0xC4 }, true);
        }


        TEST_METHOD (Timer1FlagClearedByTheSecondToLastCycleStillInterrupts)
        {
            static constexpr Byte  kCount = 6;   // $0000 after the store to IER



            // STA T1C-L,X reads it on the cycle before it writes the latch.
            CheckClearedTimer1<MemoryBusCpu> (kCount, { 0x9D, 0x04, 0xC4 }, true);
            CheckClearedTimer1<Cpu65C02>     (kCount, { 0x9D, 0x04, 0xC4 }, true);
        }


        TEST_METHOD (Timer1FlagClearedEarlierDoesNotInterrupt)
        {
            static constexpr Byte  kCount = 6;   // $0000 after the store to IER



            // INC T1C-L reads it on the third cycle from the end.
            CheckClearedTimer1<MemoryBusCpu> (kCount, { 0xEE, 0x04, 0xC4 }, false);
            CheckClearedTimer1<Cpu65C02>     (kCount, { 0xEE, 0x04, 0xC4 }, false);
        }


    private:
        static constexpr uint64_t  kTimedStart  = 1000;
        static constexpr Word      kTimerSetup  = 0x0800;
        static constexpr Word      kTimerTestPc = 0x0813;

        // One iteration of the shell's stepping pattern, with the cycles added.
        static void StepCountedLoop (Cpu6502 & cpu)
        {
            StepHostLoop (cpu);
            cpu.AddCycles (cpu.GetLastInstructionCycles());
        }

        // NOPs at the start address with I clear and a nonzero cycle count.
        static void PrepareForTimedIrq (TestCpu & cpu)
        {
            cpu.InitForTest (kStartPc);
            SeedVectors (cpu);
            cpu.WriteBytes (kStartPc, { kOpNop, kOpNop, kOpNop });
            cpu.Status().flags.interruptDisable = 0;
            *cpu.GetCycleCounterPtr()           = kTimedStart;
        }

        // An IRQ that is asserted early enough for the poll at the current total
        // and is not taken yet.
        static void PrepareForReleasedIrq (TestCpu & cpu)
        {
            PrepareForTimedIrq (cpu);
            cpu.AssertInterruptLineAt (CpuInterruptKind::kMaskable, kTimedStart - 3);
        }

        // Whether the poll at the end of an instruction takes an IRQ released
        // `cyclesBeforeEnd` cycles before that end.
        static bool IsReleasedIrqTaken (uint64_t cyclesBeforeEnd)
        {
            std::unique_ptr<TestCpu>  cpu     = std::make_unique<TestCpu>();
            bool                      isTaken = false;



            PrepareForReleasedIrq (*cpu);
            cpu->ReleaseInterruptLineAt (CpuInterruptKind::kMaskable, cpu->GetCycleCount() - cyclesBeforeEnd);
            Assert::IsFalse (cpu->IsIrqLineAsserted());

            isTaken = cpu->TryStepInterrupt();
            Assert::AreEqual (isTaken ? kIrqHandler : kStartPc, cpu->RegPC());

            return isTaken;
        }

        // Runs a BNE that is taken within its page, with the IRQ asserted ahead
        // of it and released `cyclesBeforeEnd` cycles before its end.
        template <typename TCpu>
        static bool IsIrqReleasedInBranchTaken (uint64_t cyclesBeforeEnd)
        {
            static constexpr Word  kBranchPc = 0x0800;
            static constexpr Byte  kOpBne    = 0xD0;
            MemoryBus              bus;
            std::unique_ptr<TCpu>  cpu       = std::make_unique<TCpu> (bus);
            Cpu6502Registers       regs      = {};



            cpu->PokeByte (kBranchPc,     kOpBne);
            cpu->PokeByte (kBranchPc + 1, 0x02);

            regs.pc = kBranchPc;
            regs.sp = 0xFF;
            cpu->SetRegisters (regs);
            cpu->AddCycles (0x10);
            cpu->AssertInterruptLineAt (CpuInterruptKind::kMaskable, cpu->GetCycleCount());

            cpu->StepOne();
            cpu->AddCycles (cpu->GetLastInstructionCycles());
            cpu->ReleaseInterruptLineAt (CpuInterruptKind::kMaskable, cpu->GetCycleCount() - cyclesBeforeEnd);

            return cpu->TryStepInterrupt();
        }

        // Runs an instruction that clears the Timer 1 flag after the underflow.
        template <typename TCpu>
        static void CheckClearedTimer1 (Byte count, std::initializer_list<Byte> testCode, bool isTaken)
        {
            Byte  ifr      = 0;
            Word  returnPc = RunTimer1Program<TCpu> (count, testCode, &ifr);



            Assert::AreEqual<Word> (isTaken ? static_cast<Word> (kTimerTestPc + testCode.size()) : 0, returnPc);
            Assert::AreEqual<Byte> (0, static_cast<Byte> (ifr & Via6522::kIrqTimer1), L"The access must clear the flag");
        }

        // Runs a BNE, asserts IRQ `cyclesBeforeEnd` cycles before its end, and
        // checks whether another instruction runs before the interrupt.
        template <typename TCpu>
        static bool IsIrqDelayedByBranch (uint64_t cyclesBeforeEnd, Byte offset, bool isTaken)
        {
            static constexpr Word  kBranchPc = 0x0800;
            static constexpr Byte  kOpBne    = 0xD0;
            static constexpr Byte  kZFlagBit = 0x02;
            MemoryBus              bus;
            std::unique_ptr<TCpu>  cpu       = std::make_unique<TCpu> (bus);
            Cpu6502Registers       regs      = {};
            int                    address   = 0;
            bool                   isDelayed = false;



            for (address = kBranchPc - 0x100; address < kBranchPc + 0x100; address++)
            {
                cpu->PokeByte (static_cast<Word> (address), kOpNop);
            }

            cpu->PokeByte (kBranchPc,     kOpBne);
            cpu->PokeByte (kBranchPc + 1, offset);

            regs.pc = kBranchPc;
            regs.sp = 0xFF;
            regs.p  = isTaken ? 0 : kZFlagBit;
            cpu->SetRegisters (regs);
            cpu->AddCycles (0x10);

            StepCountedLoop (*cpu);
            cpu->AssertInterruptLineAt (CpuInterruptKind::kMaskable, cpu->GetCycleCount() - cyclesBeforeEnd);

            isDelayed = !cpu->TryStepInterrupt();

            if (isDelayed)
            {
                cpu->StepOne();
                cpu->AddCycles (cpu->GetLastInstructionCycles());
                Assert::IsTrue (cpu->TryStepInterrupt(), L"The delay is one instruction");
            }

            return isDelayed;
        }

        // Runs a NOP, then asserts IRQ `cyclesBeforeEnd` cycles before its end.
        static void CheckTimedIrq (uint64_t cyclesBeforeEnd, bool isDelayed)
        {
            std::unique_ptr<TestCpu>  cpu = std::make_unique<TestCpu>();



            PrepareForTimedIrq (*cpu);
            StepCountedLoop (*cpu);
            cpu->AssertInterruptLineAt (CpuInterruptKind::kMaskable, cpu->GetCycleCount() - cyclesBeforeEnd);

            if (isDelayed)
            {
                StepCountedLoop (*cpu);
                Assert::AreEqual (static_cast<Word> (kStartPc + 2), cpu->RegPC(),
                                  L"The poll must miss the line");
            }

            StepCountedLoop (*cpu);
            Assert::AreEqual (kIrqHandler, cpu->RegPC());
        }

        ////////////////////////////////////////////////////////////////////////
        //
        //  RunTimer1Program
        //
        //  Loads Timer 1 with `count`, enables its interrupt, and runs
        //  `testCode` right after the store to IER. Returns the address the IRQ
        //  returns to, or 0 if no IRQ was taken.
        //
        //  Timer 1 is in one-shot mode, so without `outIfr` its flag must be
        //  set at the end. With it, `testCode` clears the flag and `outIfr` is
        //  the IFR at the end.
        //
        ////////////////////////////////////////////////////////////////////////

        template <typename TCpu>
        static Word RunTimer1Program (Byte count, std::initializer_list<Byte> testCode, Byte * outIfr = nullptr)
        {
            static constexpr int   kMaxSteps      = 16;
            static constexpr Word  kHandler       = 0x0900;
            static constexpr Byte  kVectorPage    = 0xFF;
            static constexpr Word  kIrqVectorLow  = 0xFE;
            static constexpr Word  kIrqVectorHigh = 0xFF;
            const Byte             setup[]        =
            {
                kOpCli,
                0xA9, count, 0x8D, 0x04, 0xC4,   // LDA #count / STA T1C-L
                0xA9, 0x00,  0x8D, 0x05, 0xC4,   // LDA #0     / STA T1C-H
                0xA9, 0xC0,  0x8D, 0x0E, 0xC4,   // LDA #$C0   / STA IER
            };

            std::vector<Byte>      vectors (0x100, 0);
            MemoryBus              bus;
            MockingboardCard       card (4);
            std::unique_ptr<TCpu>  cpu = std::make_unique<TCpu> (bus);
            InterruptController    ic  (cpu.get());
            Cpu6502Registers       regs     = {};
            Word                   address  = kTimerTestPc - static_cast<Word> (sizeof (setup));
            Word                   returnPc = 0;
            HRESULT                hr       = S_OK;
            int                    i        = 0;



            hr = card.AttachInterruptController (&ic);
            Assert::AreEqual (S_OK, hr);

            bus.AddDevice (&card);
            bus.SetReadPage (kVectorPage, vectors.data());
            vectors[kIrqVectorLow]  = static_cast<Byte> (kHandler & 0xFF);
            vectors[kIrqVectorHigh] = static_cast<Byte> (kHandler >> 8);
            card.SetCpuCycleSource (cpu->GetBusCyclePtr(), cpu->GetCycleCounterPtr());

            for (i = 0; i <= 0xFF; i++)
            {
                cpu->PokeByte (static_cast<Word> (kTimerSetup + i), kOpNop);
            }

            regs.pc = address;
            regs.sp = 0xFF;
            regs.p  = kIFlagBit;
            cpu->SetRegisters (regs);

            for (Byte code : setup)
            {
                cpu->PokeByte (address++, code);
            }

            for (Byte code : testCode)
            {
                cpu->PokeByte (address++, code);
            }

            for (i = 0; i < kMaxSteps && returnPc == 0; i++)
            {
                StepCountedLoop (*cpu);
                card.Tick (cpu->GetLastInstructionCycles());

                if (cpu->GetPC() == kHandler)
                {
                    returnPc = cpu->PeekWord (0x01FE);
                }
            }

            if (outIfr != nullptr)
            {
                *outIfr = card.GetVia (0).GetIfr();
            }
            else
            {
                Assert::IsTrue ((card.GetVia (0).GetIfr() & Via6522::kIrqTimer1) != 0,
                                L"Timer 1 must underflow while the program runs");
            }

            return returnPc;
        }

        // One iteration of the shell's stepping pattern.
        static void StepHostLoop (Cpu6502 & cpu)
        {
            if (!cpu.TryStepInterrupt())
            {
                cpu.StepOne();
            }
        }

        // `opcode` at the start address, then NOPs. The I flag is `iFlag`, and
        // the byte PLP pulls has the opposite one.
        template <typename TCpu>
        static void PrepareForIrqDelay (TCpu & cpu, Byte opcode, Byte iFlag)
        {
            cpu.InitForTest (kStartPc);
            SeedVectors (cpu);

            cpu.Poke (kStartPc,     opcode);
            cpu.Poke (kStartPc + 1, kOpNop);
            cpu.Poke (kStartPc + 2, kOpNop);

            cpu.RegSP() = 0xFE;
            cpu.Poke (0x01FF, static_cast<Byte> (iFlag ^ kIFlagBit));

            cpu.Status().flags.interruptDisable = (iFlag != 0) ? 1 : 0;
        }

        template <typename TCpu>
        static void CheckIrqIsDelayedOneInstruction (TCpu & cpu, Byte opcode)
        {
            PrepareForIrqDelay (cpu, opcode, kIFlagBit);
            cpu.SetInterruptLine (CpuInterruptKind::kMaskable, true);

            StepHostLoop (cpu);
            Assert::AreEqual (static_cast<Word> (kStartPc + 1), cpu.RegPC());
            Assert::AreEqual (0, (int) cpu.Status().flags.interruptDisable);

            StepHostLoop (cpu);
            Assert::AreEqual (static_cast<Word> (kStartPc + 2), cpu.RegPC(),
                              L"The next instruction must run before the IRQ");

            StepHostLoop (cpu);
            Assert::AreEqual (kIrqHandler, cpu.RegPC(),
                              L"The IRQ must be taken after one instruction");
        }

        template <typename TCpu>
        static void CheckIrqIsTakenAfterIIsSet (TCpu & cpu, Byte opcode)
        {
            Byte  pushedStatus = 0;



            PrepareForIrqDelay (cpu, opcode, 0);

            // The line is asserted while the instruction runs.
            StepHostLoop (cpu);
            cpu.SetInterruptLine (CpuInterruptKind::kMaskable, true);
            Assert::AreEqual (1, (int) cpu.Status().flags.interruptDisable);

            StepHostLoop (cpu);
            pushedStatus = cpu.Peek (static_cast<Word> (0x0100 + cpu.RegSP() + 1));

            Assert::AreEqual (kIrqHandler, cpu.RegPC(), L"The IRQ must be taken right away");
            Assert::AreEqual (kIFlagBit, static_cast<Byte> (pushedStatus & kIFlagBit),
                              L"The pushed status must have I set");
        }

        template <typename TCpu>
        static void CheckRtiDoesNotDelayIrq (TCpu & cpu)
        {
            static constexpr Word  kReturnPc = 0x8100;



            PrepareForIrqDelay (cpu, kOpRti, kIFlagBit);

            cpu.RegSP() = 0xFC;
            cpu.Poke     (0x01FD, 0);
            cpu.PokeWord (0x01FE, kReturnPc);
            cpu.SetInterruptLine (CpuInterruptKind::kMaskable, true);

            StepHostLoop (cpu);
            Assert::AreEqual (kReturnPc, cpu.RegPC());

            StepHostLoop (cpu);
            Assert::AreEqual (kIrqHandler, cpu.RegPC(), L"RTI must not delay the IRQ");
        }
    };
}
