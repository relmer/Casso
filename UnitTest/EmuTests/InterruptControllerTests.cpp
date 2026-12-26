#include "Pch.h"

#include "Core/InterruptController.h"
#include "ICpu.h"
#include "MockIrqAsserter.h"
#include "../TestHelpers.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RecordingCpu
//
//  Minimal ICpu test double that records the most recent line state per
//  interrupt kind. Other ICpu methods are no-ops — InterruptController
//  only ever calls SetInterruptLine.
//
////////////////////////////////////////////////////////////////////////////////

namespace Apple2eFidelityIc
{
    class RecordingCpu : public ICpu
    {
    public:
        HRESULT     Reset            () override                                 { return S_OK; }
        HRESULT     Step             (uint32_t & outCycles) override             { outCycles = 0; return S_OK; }
        uint64_t    GetCycleCount    () const override                           { return 0; }

        void        SetInterruptLine (CpuInterruptKind kind, bool asserted) override
        {
            if (kind == CpuInterruptKind::kMaskable)
            {
                m_irqAsserted = asserted;
                ++m_irqUpdateCount;
            }
            else
            {
                m_nmiAsserted = asserted;
            }
        }

        bool        IrqAsserted    () const { return m_irqAsserted; }
        bool        NmiAsserted    () const { return m_nmiAsserted; }
        int         IrqUpdateCount() const { return m_irqUpdateCount; }

    private:
        bool    m_irqAsserted    = false;
        bool    m_nmiAsserted    = false;
        int     m_irqUpdateCount = 0;
    };





    ////////////////////////////////////////////////////////////////////////////
    //
    //  InterruptControllerTests
    //
    //  The shared IRQ line: several sources asserting and releasing it
    //  independently.
    //
    //  IRQ is WIRED-OR, and that is the whole subject. The line stays asserted
    //  while ANY source holds it, so a source releasing must not clear the line
    //  for the others -- the classic bug being an interrupt handler that
    //  services one device and inadvertently dismisses another's pending
    //  request.
    //
    //  Source tokens are covered because they are reclaimed on a machine
    //  switch: a stale token asserting after its device is gone would leave the
    //  CPU permanently interrupted.
    //
    //  Assert and release are tested in several orders, since the count is what
    //  makes the wired-OR work and an order-dependent implementation passes the
    //  simple sequence.
    //
    ////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (InterruptControllerTests)
    {
    public:
        TEST_METHOD (SingleAssertReachesCpu)
        {
            RecordingCpu  cpu;
            HRESULT       hr  = S_OK;
            IrqSourceId   id  = {};
            InterruptController     ic (&cpu);
            id = 0;



            hr = ic.RegisterSource (id);
            Assert::AreEqual (S_OK, hr);

            Assert::IsFalse (cpu.IrqAsserted(), L"Pre-assert: line clear");

            ic.Assert (id);
            Assert::IsTrue  (cpu.IrqAsserted(), L"Assert should drive line");

            ic.Clear (id);
            Assert::IsFalse (cpu.IrqAsserted(), L"Clear should drop line");
        }


        TEST_METHOD (MultipleAssertersOredTogether)
        {
            RecordingCpu  cpu;
            HRESULT       hr  = S_OK;
            IrqSourceId   a   = {};
            IrqSourceId   b   = {};
            IrqSourceId   c   = {};
            InterruptController     ic (&cpu);
            a = 0;
            b = 0;
            c = 0;



            hr = ic.RegisterSource (a); Assert::AreEqual (S_OK, hr);
            hr = ic.RegisterSource (b); Assert::AreEqual (S_OK, hr);
            hr = ic.RegisterSource (c); Assert::AreEqual (S_OK, hr);

            ic.Assert (a);
            ic.Assert (b);
            ic.Assert (c);

            Assert::IsTrue (cpu.IrqAsserted());
            Assert::IsTrue (ic.IsAnyAsserted());
        }


        TEST_METHOD (ClearOnlyDeassertsWhenAllSourcesClear)
        {
            RecordingCpu  cpu;
            HRESULT       hr  = S_OK;
            IrqSourceId   a   = {};
            IrqSourceId   b   = {};
            InterruptController     ic (&cpu);
            a = 0;
            b = 0;



            hr = ic.RegisterSource (a); Assert::AreEqual (S_OK, hr);
            hr = ic.RegisterSource (b); Assert::AreEqual (S_OK, hr);

            ic.Assert (a);
            ic.Assert (b);
            Assert::IsTrue (cpu.IrqAsserted());

            ic.Clear (a);
            Assert::IsTrue (cpu.IrqAsserted(),
                            L"Line must remain asserted while another source is asserting");

            ic.Clear (b);
            Assert::IsFalse (cpu.IrqAsserted(),
                             L"Line drops only when all sources are clear");
        }


        TEST_METHOD (UnregisteredSourceRejected)
        {
            RecordingCpu  cpu;
            HRESULT       hr        = S_OK;
            int           i         = 0;
            IrqSourceId   id        = {};
            IrqSourceId   allocated = {};
            InterruptController     ic (&cpu);
            id = 0;
            allocated = 0;



            // Saturate the 32-source pool.
            for (i = 0; i < InterruptController::kMaxSources; ++i)
            {
                hr = ic.RegisterSource (allocated);
                Assert::AreEqual (S_OK, hr);
            }

            // 33rd registration must fail.
            hr = ic.RegisterSource (id);
            AssertFailed (hr,
                            L"Registration past kMaxSources must fail");

            // Asserting an out-of-range / never-registered token is a no-op.
            ic.Assert (200);
            Assert::IsFalse (cpu.IrqAsserted(),
                             L"Unregistered source must not drive the line");
        }


        TEST_METHOD (WorksWithMockIrqAsserter)
        {
            RecordingCpu            cpu;
            HRESULT                 hr = S_OK;
            InterruptController     ic (&cpu);
            MockIrqAsserter         asserter (&ic);



            hr = asserter.Bind();
            Assert::AreEqual (S_OK, hr);
            Assert::IsTrue (asserter.IsBound());

            asserter.Assert();
            Assert::IsTrue (cpu.IrqAsserted(),
                            L"MockIrqAsserter::Assert must drive the line");

            asserter.Clear();
            Assert::IsFalse (cpu.IrqAsserted(),
                             L"MockIrqAsserter::Clear must drop the line");
        }


        TEST_METHOD (TimedAssertDrivesACpuThatDoesNotModelTheCycle)
        {
            RecordingCpu            cpu;
            InterruptController     ic (&cpu);
            IrqSourceId             id = 0;



            Assert::AreEqual (S_OK, ic.RegisterSource (id));

            ic.AssertAt (id, 100);
            Assert::IsTrue (cpu.IrqAsserted());
            Assert::IsTrue (ic.IsAnyAsserted());

            ic.Clear (id);
            Assert::IsFalse (cpu.IrqAsserted());

            ic.AssertAt (200, 100);
            Assert::IsFalse (cpu.IrqAsserted(), L"An unregistered source must not drive the line");
        }


        ////////////////////////////////////////////////////////////////////////
        //
        //  Timed assertions from two sources
        //
        //  The CPU is at a total of kTotal cycles with I clear. It takes an IRQ
        //  asserted by kEarly at the next poll, and one asserted at kTotal at the
        //  poll after that.
        //
        ////////////////////////////////////////////////////////////////////////

        TEST_METHOD (LaterTimedAssertDoesNotReplaceTheEarlierCycle)
        {
            TimedRig  rig;



            rig.ic.AssertAt (rig.a, kEarly);
            rig.ic.AssertAt (rig.b, kTotal);
            Assert::IsTrue (rig.cpu.TryStepInterrupt());
        }


        TEST_METHOD (EarlierTimedAssertReplacesTheLaterCycle)
        {
            TimedRig  rig;



            rig.ic.AssertAt (rig.a, kTotal);
            Assert::IsFalse (rig.cpu.TryStepInterrupt());

            rig.ic.AssertAt (rig.b, kEarly);
            Assert::IsTrue (rig.cpu.TryStepInterrupt());
        }


        TEST_METHOD (TimedAssertDoesNotDelayAnUntimedOne)
        {
            TimedRig  rig;



            rig.ic.Assert   (rig.a);
            rig.ic.AssertAt (rig.b, kTotal);
            Assert::IsTrue (rig.cpu.TryStepInterrupt());
        }


        TEST_METHOD (TimedAssertAfterEverySourceClearsUsesTheNewCycle)
        {
            TimedRig  rig;



            rig.ic.AssertAt (rig.a, kEarly);
            rig.ic.AssertAt (rig.b, kEarly);
            rig.ic.Clear    (rig.a);
            rig.ic.Clear    (rig.b);

            rig.ic.AssertAt (rig.a, kTotal);
            Assert::IsFalse (rig.cpu.TryStepInterrupt());
        }


        TEST_METHOD (ClearingOneSourceDoesNotChangeTheCycle)
        {
            TimedRig  rig;



            rig.ic.AssertAt (rig.a, kTotal);
            rig.ic.AssertAt (rig.b, kTotal);
            rig.ic.Clear    (rig.a);
            Assert::IsFalse (rig.cpu.TryStepInterrupt());
        }


        TEST_METHOD (TimedClearDrivesACpuThatDoesNotModelTheCycle)
        {
            RecordingCpu            cpu;
            InterruptController     ic (&cpu);
            IrqSourceId             a = 0;
            IrqSourceId             b = 0;



            Assert::AreEqual (S_OK, ic.RegisterSource (a));
            Assert::AreEqual (S_OK, ic.RegisterSource (b));

            ic.Assert  (a);
            ic.Assert  (b);
            ic.ClearAt (a, 100);
            Assert::IsTrue (cpu.IrqAsserted(), L"The other source asserts the line");

            ic.ClearAt (200, 100);
            Assert::IsTrue (cpu.IrqAsserted(), L"An unregistered source must not release the line");

            ic.ClearAt (b, 100);
            Assert::IsFalse (cpu.IrqAsserted());
            Assert::IsFalse (ic.IsAnyAsserted());
        }


        TEST_METHOD (TimedClearOfOneSourceDoesNotReleaseTheLine)
        {
            TimedRig  rig;



            rig.ic.AssertAt (rig.a, kEarly);
            rig.ic.AssertAt (rig.b, kEarly);
            rig.ic.ClearAt  (rig.a, kEarly);
            Assert::IsTrue (rig.cpu.IsIrqLineAsserted());
            Assert::IsTrue (rig.cpu.TryStepInterrupt());
        }


        TEST_METHOD (LineIsReleasedOnTheCycleOfTheLastSource)
        {
            TimedRig  sampled;
            TimedRig  missed;



            sampled.ic.AssertAt (sampled.a, kEarly - 4);
            sampled.ic.AssertAt (sampled.b, kEarly - 4);
            sampled.ic.ClearAt  (sampled.a, kEarly - 2);
            sampled.ic.ClearAt  (sampled.b, kTotal);
            Assert::IsFalse (sampled.cpu.IsIrqLineAsserted());
            Assert::IsTrue  (sampled.cpu.TryStepInterrupt());

            missed.ic.AssertAt (missed.a, kEarly - 4);
            missed.ic.AssertAt (missed.b, kEarly - 4);
            missed.ic.ClearAt  (missed.a, kEarly - 2);
            missed.ic.ClearAt  (missed.b, kEarly);
            Assert::IsFalse (missed.cpu.TryStepInterrupt());
        }


        TEST_METHOD (UntimedClearOfTheLastSourceIsNotTaken)
        {
            TimedRig  rig;



            rig.ic.AssertAt (rig.a, kEarly - 4);
            rig.ic.AssertAt (rig.b, kEarly - 4);
            rig.ic.ClearAt  (rig.a, kTotal);
            rig.ic.Clear    (rig.b);
            Assert::IsFalse (rig.cpu.TryStepInterrupt());
        }


        // A device that doesn't assert the line calls Clear on every register
        // access. That is not a release.
        TEST_METHOD (ClearByAnIdleSourceDoesNotEndATimedRelease)
        {
            TimedRig  rig;



            rig.ic.AssertAt (rig.a, kEarly - 4);
            rig.ic.ClearAt  (rig.a, kTotal);
            rig.ic.Clear    (rig.b);
            Assert::IsTrue (rig.cpu.TryStepInterrupt());
        }


    private:
        static constexpr uint64_t  kTotal = 1000;
        static constexpr uint64_t  kEarly = kTotal - 2;

        // Two registered sources on a 6502 at kTotal cycles.
        struct TimedRig
        {
            TimedRig() : ic (&cpu)
            {
                Assert::AreEqual (S_OK, ic.RegisterSource (a));
                Assert::AreEqual (S_OK, ic.RegisterSource (b));

                cpu.InitForTest();
                *cpu.GetCycleCounterPtr() = kTotal;
            }

            TestCpu                 cpu;
            InterruptController     ic;
            IrqSourceId             a = 0;
            IrqSourceId             b = 0;
        };
    };
}
