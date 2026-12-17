#include "Pch.h"
#include "Core/MemoryBus.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/IDisk2EventSink.h"


// Disk2Controller carries two DiskImage instances; per-test heap
// allocation would otherwise blow the C6262 stack-frame budget.
#pragma warning (disable: 6262)


using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RecordingEventSink
//
//  Captures an ordered log of every controller event for assertion.
//  Each entry records the event type plus the single most-relevant
//  integer argument. The address-mark / data-mark events are
//  reachable through this sink too (the controller's embedded
//  watcher shares the sink pointer), so this fixture also exercises
//  the FR-008 wiring path end-to-end.
//
////////////////////////////////////////////////////////////////////////////////





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2ControllerEventTests
//
//  Verifies the spec-006 fire sites at every controller event
//  surface (FR-006, FR-007, FR-020, SC-007). The fixture mirrors
//  Disk2ControllerAudioTests's recording-mock pattern.
//
////////////////////////////////////////////////////////////////////////////////

namespace Disk2ControllerEventTests
{
    TEST_CLASS (Disk2ControllerEventTests)
    {
    public:

        class RecordingEventSink : public IDisk2EventSink
        {
        public:
            enum class Event
            {
                MotorCommandOn,
                MotorEngaged,
                MotorCommandOff,
                MotorDisengaged,
                HeadStep,
                HeadBump,
                AddressMark,
                DataMarkRead,
                DataMarkWrite,
                DriveSelect,
                DiskInserted,
                DiskEjected,
            };

            struct LogEntry
            {
                Event  event;
                int    arg;
            };

            std::vector<LogEntry>  log;

            void OnMotorCommandOn() override                    { log.push_back ({ Event::MotorCommandOn,  0 }); }
            void OnMotorEngaged() override                      { log.push_back ({ Event::MotorEngaged,    0 }); }
            void OnMotorCommandOff() override                   { log.push_back ({ Event::MotorCommandOff, 0 }); }
            void OnMotorDisengaged() override                   { log.push_back ({ Event::MotorDisengaged, 0 }); }
            void OnHeadStep (int, int newQt) override           { log.push_back ({ Event::HeadStep,        newQt }); }
            void OnHeadBump (int atQt) override                 { log.push_back ({ Event::HeadBump,        atQt }); }
            void OnAddressMark (int, int sector, int) override  { log.push_back ({ Event::AddressMark,  sector }); }
            void OnDataMarkRead (int, int sector, int, int) override   { log.push_back ({ Event::DataMarkRead,    sector }); }
            void OnDataMarkWrite (int, int sector, int, int) override  { log.push_back ({ Event::DataMarkWrite,   sector }); }
            void OnDriveSelect (int drive) override             { log.push_back ({ Event::DriveSelect,     drive }); }
            void OnDiskInserted (int drive) override            { log.push_back ({ Event::DiskInserted,    drive }); }
            void OnDiskEjected (int drive) override             { log.push_back ({ Event::DiskEjected,     drive }); }

            int CountOf (Event ev) const
            {
                int     n = 0;
                for (const auto & logEntry : log)
                {
                    if (logEntry.event == ev)
                    {
                        n++;
                    }
                }

                return n;
            }
        };

        TEST_METHOD (MotorOnFirstStrobe_firesBothCommandOnAndEngaged)
        {
            RecordingEventSink   sink;



            Disk2Controller      ctrl (6);

            ctrl.SetEventSink (&sink);
            ctrl.Write (0xC0E9, 0x00);

            Assert::AreEqual (1, sink.CountOf (RecordingEventSink::Event::MotorCommandOn));
            Assert::AreEqual (1, sink.CountOf (RecordingEventSink::Event::MotorEngaged));
        }


        TEST_METHOD (MotorReStrobe_firesCommandOnButNotEngagedAgain)
        {
            RecordingEventSink   sink;



            Disk2Controller      ctrl (6);

            ctrl.SetEventSink (&sink);
            ctrl.Write (0xC0E9, 0x00);
            ctrl.Write (0xC0E9, 0x00);
            ctrl.Write (0xC0E9, 0x00);

            Assert::AreEqual (3, sink.CountOf (RecordingEventSink::Event::MotorCommandOn));
            Assert::AreEqual (1, sink.CountOf (RecordingEventSink::Event::MotorEngaged));
        }


        TEST_METHOD (MotorOffStrobe_firesCommandOff_butDisengagedOnlyAfterSpindown)
        {
            RecordingEventSink   sink;



            Disk2Controller      ctrl (6);

            ctrl.SetEventSink (&sink);
            ctrl.Write (0xC0E9, 0x00);    // motor on
            ctrl.Write (0xC0E8, 0x00);    // motor off (arms spindown)

            // Mid-spindown: command-off has fired, disengaged has not.
            ctrl.Tick (500000);
            Assert::AreEqual (1, sink.CountOf (RecordingEventSink::Event::MotorCommandOff));
            Assert::AreEqual (0, sink.CountOf (RecordingEventSink::Event::MotorDisengaged));

            // Past the 1,000,000-cycle timer.
            ctrl.Tick (600000);
            Assert::AreEqual (1, sink.CountOf (RecordingEventSink::Event::MotorCommandOff));
            Assert::AreEqual (1, sink.CountOf (RecordingEventSink::Event::MotorDisengaged));
        }


        TEST_METHOD (MotorOffFlushCallback_firesOnceOnSpindownCompletion)
        {
            int               flushes = 0;



            Disk2Controller   ctrl (6);

            ctrl.SetMotorOffFlushCallback ([&] () { flushes++; });

            ctrl.Write (0xC0E9, 0x00);    // motor on
            ctrl.Write (0xC0E8, 0x00);    // motor off (arms spindown)

            // Mid-spindown: the disk op isn't done yet, so no flush.
            ctrl.Tick (500000);
            Assert::AreEqual (0, flushes, L"flush must wait for the spindown to complete");

            // Past the 1,000,000-cycle spindown timer -> motor disengages.
            ctrl.Tick (600000);
            Assert::AreEqual (1, flushes, L"motor-off flush fires on spindown completion");

            // Motor already off: further ticks must not re-fire.
            ctrl.Tick (2000000);
            Assert::AreEqual (1, flushes, L"no re-fire while the motor stays off");
        }


        TEST_METHOD (MotorOffFlushCallback_notFiredWhileMotorRuns)
        {
            int               flushes = 0;



            Disk2Controller   ctrl (6);

            ctrl.SetMotorOffFlushCallback ([&] () { flushes++; });

            ctrl.Write (0xC0E9, 0x00);    // motor on, never commanded off
            ctrl.Tick  (5000000);

            Assert::AreEqual (0, flushes, L"a running motor must not trigger a flush");
        }


        TEST_METHOD (MotorOffFlushCallback_firesAgainOnEachOperationCycle)
        {
            int               flushes = 0;



            Disk2Controller   ctrl (6);

            ctrl.SetMotorOffFlushCallback ([&] () { flushes++; });

            // First operation: on -> off -> spin down.
            ctrl.Write (0xC0E9, 0x00);
            ctrl.Write (0xC0E8, 0x00);
            ctrl.Tick  (1100000);
            Assert::AreEqual (1, flushes);

            // Second operation must flush again on its own spindown.
            ctrl.Write (0xC0E9, 0x00);
            ctrl.Write (0xC0E8, 0x00);
            ctrl.Tick  (1100000);
            Assert::AreEqual (2, flushes, L"each disk operation's spindown flushes");
        }


        TEST_METHOD (MotorOffRestrobe_alwaysFiresCommandOff_evenWhenMotorAlreadyOff)
        {
            RecordingEventSink   sink;



            Disk2Controller      ctrl (6);

            ctrl.SetEventSink (&sink);
            ctrl.Write (0xC0E8, 0x00);
            ctrl.Write (0xC0E8, 0x00);

            // FR-006: every $C0E8 strobe is a logical "motor command
            // off" event, even when no motor is currently engaged.
            Assert::AreEqual (2, sink.CountOf (RecordingEventSink::Event::MotorCommandOff));
            Assert::AreEqual (0, sink.CountOf (RecordingEventSink::Event::MotorDisengaged));
        }


        TEST_METHOD (PhaseChange_noMovement_firesNoHeadEvents)
        {
            RecordingEventSink   sink;



            Disk2Controller      ctrl (6);

            ctrl.SetEventSink (&sink);

            // Energize phase 0 with no other phases set: qtDelta == 0.
            ctrl.Write (0xC0E1, 0x00);

            Assert::AreEqual (0, sink.CountOf (RecordingEventSink::Event::HeadStep));
            Assert::AreEqual (0, sink.CountOf (RecordingEventSink::Event::HeadBump));
        }


        TEST_METHOD (PhaseChange_pastTrack0_firesHeadBumpNotHeadStep)
        {
            RecordingEventSink   sink;



            Disk2Controller      ctrl (6);

            ctrl.SetEventSink (&sink);

            // Head at qt 0, energize phase 3 -> decrement direction,
            // pre-clamp delta is negative, clamped to 0 == bump.
            ctrl.Write (0xC0E7, 0x00);

            Assert::AreEqual (0, sink.CountOf (RecordingEventSink::Event::HeadStep));
            Assert::AreEqual (1, sink.CountOf (RecordingEventSink::Event::HeadBump));
        }


        TEST_METHOD (PhaseChange_twoAdjacentPhasesOn_holdsTheHeadOnTheQuarterTrackBetween)
        {
            Disk2Controller  ctrl (6);



            // Phase 1 on alone: qt 2. Phase 2 on as well: qt 3, between.
            ctrl.Write (0xC0E3, 0x00);
            ctrl.Write (0xC0E5, 0x00);
            Assert::AreEqual (3, ctrl.GetQuarterTrack());

            // Phase 2 off: back to phase 1's detent.
            ctrl.Write (0xC0E4, 0x00);
            Assert::AreEqual (2, ctrl.GetQuarterTrack());

            // A DOS step: phase 2 on, then phase 1 off, ends at qt 4.
            ctrl.Write (0xC0E5, 0x00);
            Assert::AreEqual (3, ctrl.GetQuarterTrack());
            ctrl.Write (0xC0E2, 0x00);
            Assert::AreEqual (4, ctrl.GetQuarterTrack());
        }


        TEST_METHOD (PhaseChange_bothPhasesOffTogether_leavesTheHeadBetween)
        {
            Disk2Controller  ctrl (6);
            uint64_t         cycles = 1000;



            ctrl.SetCpuCycleSource (&cycles);

            // Phases 1 and 2 on: qt 3. Both off, 4 cycles apart: still qt 3.
            ctrl.Write (0xC0E3, 0x00);
            ctrl.Write (0xC0E5, 0x00);
            Assert::AreEqual (3, ctrl.GetQuarterTrack());

            cycles += 20000;
            ctrl.Write (0xC0E4, 0x00);
            cycles += 4;
            ctrl.Write (0xC0E2, 0x00);
            Assert::AreEqual (3, ctrl.GetQuarterTrack());
        }


        TEST_METHOD (PhaseChange_phasesOffFarApart_movesTheHeadToTheLastPhase)
        {
            Disk2Controller  ctrl (6);
            uint64_t         cycles = 1000;



            ctrl.SetCpuCycleSource (&cycles);

            ctrl.Write (0xC0E3, 0x00);
            ctrl.Write (0xC0E5, 0x00);

            cycles += 20000;
            ctrl.Write (0xC0E4, 0x00);
            cycles += Disk2Controller::kArmReleaseCycles + 1;
            ctrl.Write (0xC0E2, 0x00);
            Assert::AreEqual (2, ctrl.GetQuarterTrack());
        }


        TEST_METHOD (PhaseChange_threePhasesOn_centersTheHeadOnTheMiddlePhase)
        {
            Disk2Controller  ctrl (6);



            // Phases 0 and 1 on: qt 1. Phase 2 on as well: qt 2, phase 1's.
            ctrl.Write (0xC0E1, 0x00);
            ctrl.Write (0xC0E3, 0x00);
            Assert::AreEqual (1, ctrl.GetQuarterTrack());
            ctrl.Write (0xC0E5, 0x00);
            Assert::AreEqual (2, ctrl.GetQuarterTrack());

            // Phase 0 off: between phases 1 and 2. Phase 1 off: phase 2's.
            ctrl.Write (0xC0E0, 0x00);
            Assert::AreEqual (3, ctrl.GetQuarterTrack());
            ctrl.Write (0xC0E2, 0x00);
            Assert::AreEqual (4, ctrl.GetQuarterTrack());
        }


        TEST_METHOD (PhaseChange_overlappedFastSeek_endsOnTheTargetTrack)
        {
            Disk2Controller  ctrl (6);
            int              step = 0;
            int              on   = 0;
            int              off  = 0;



            // Each half-track step turns the next phase on while two are on,
            // then turns the oldest off, so three phases are on at once.
            ctrl.Write (0xC0E1, 0x00);

            for (step = 1; step <= 20; step++)
            {
                on  = step % 4;
                off = (step + 2) % 4;

                ctrl.Write (static_cast<Word> (0xC0E1 + on * 2), 0x00);
                ctrl.Write (static_cast<Word> (0xC0E0 + off * 2), 0x00);
                Assert::AreEqual (step * 2 - 1, ctrl.GetQuarterTrack());
            }

            // Phase 3, the older of the two still on, goes off: track 10.
            ctrl.Write (static_cast<Word> (0xC0E0 + (19 % 4) * 2), 0x00);
            Assert::AreEqual (40, ctrl.GetQuarterTrack());
        }


        TEST_METHOD (PhaseChange_outwardStep_passesTheQuarterTrackBetween)
        {
            Disk2Controller  ctrl (6);



            // Step in to qt 4, phase 2's.
            ctrl.Write (0xC0E3, 0x00);
            ctrl.Write (0xC0E5, 0x00);
            ctrl.Write (0xC0E2, 0x00);
            Assert::AreEqual (4, ctrl.GetQuarterTrack());

            // Phase 1 on: qt 3. Phase 2 off: qt 2.
            ctrl.Write (0xC0E3, 0x00);
            Assert::AreEqual (3, ctrl.GetQuarterTrack());
            ctrl.Write (0xC0E4, 0x00);
            Assert::AreEqual (2, ctrl.GetQuarterTrack());
        }


        TEST_METHOD (PhaseChange_repeatedOn_leavesTheHeadBetweenPhases)
        {
            Disk2Controller  ctrl (6);



            ctrl.Write (0xC0E3, 0x00);
            ctrl.Write (0xC0E5, 0x00);
            Assert::AreEqual (3, ctrl.GetQuarterTrack());

            ctrl.Write (0xC0E5, 0x00);
            ctrl.Write (0xC0E3, 0x00);
            Assert::AreEqual (3, ctrl.GetQuarterTrack());
        }


        TEST_METHOD (PhaseChange_oppositePhaseAlone_doesNotMoveTheHead)
        {
            Disk2Controller  ctrl (6);



            // Phase 2 on at qt 0 is four quarter tracks away either way.
            ctrl.Write (0xC0E5, 0x00);
            Assert::AreEqual (0, ctrl.GetQuarterTrack());
        }


        TEST_METHOD (PhaseChange_betweenPhasesAtTrack0_bumpsAndStays)
        {
            RecordingEventSink   sink;



            Disk2Controller      ctrl (6);

            ctrl.SetEventSink (&sink);

            // Phases 0 and 3 on at qt 0 pull outward, past the stop.
            ctrl.Write (0xC0E1, 0x00);
            ctrl.Write (0xC0E7, 0x00);
            Assert::AreEqual (0, ctrl.GetQuarterTrack());

            ctrl.Write (0xC0E0, 0x00);
            Assert::AreEqual (0, ctrl.GetQuarterTrack());

            Assert::AreEqual (0, sink.CountOf (RecordingEventSink::Event::HeadStep));
            Assert::AreEqual (2, sink.CountOf (RecordingEventSink::Event::HeadBump));
        }


        TEST_METHOD (PhaseChange_pastTheLastQuarterTrack_bumpsAndStays)
        {
            RecordingEventSink   sink;
            int                  step = 0;



            Disk2Controller      ctrl (6);

            ctrl.SetEventSink (&sink);
            ctrl.Write        (0xC0E1, 0x00);

            for (step = 1; step <= 71; step++)
            {
                ctrl.Write (static_cast<Word> (0xC0E1 + (step % 4) * 2), 0x00);
                ctrl.Write (static_cast<Word> (0xC0E0 + ((step + 3) % 4) * 2), 0x00);
            }

            Assert::AreEqual (Disk2Controller::kMaxQuarterTrack, ctrl.GetQuarterTrack());
            Assert::IsTrue   (sink.CountOf (RecordingEventSink::Event::HeadBump) > 0);
        }


        TEST_METHOD (PhaseChange_oneQuarterStep_firesHeadStepWithPrevAndNewQt)
        {
            RecordingEventSink   sink;
            size_t               i = 0;



            Disk2Controller      ctrl (6);

            ctrl.SetEventSink (&sink);

            // qt 0, rot 0. Adjacent phase 1 -> direction=+1,
            // single magnet => qtDelta=+2.
            ctrl.Write (0xC0E3, 0x00);

            Assert::AreEqual (1, sink.CountOf (RecordingEventSink::Event::HeadStep));
            Assert::AreEqual (0, sink.CountOf (RecordingEventSink::Event::HeadBump));
            Assert::AreEqual (2, ctrl.GetQuarterTrack());

            for (const auto & logEntry : sink.log)
            {
                if (logEntry.event == RecordingEventSink::Event::HeadStep)
                {
                    // RecordingEventSink stashes newQt; verify it
                    // matches the post-step position.
                    Assert::AreEqual (2, logEntry.arg);
                }
            }
        }


        TEST_METHOD (DriveSelect_firesOnceWithNewDriveIndex)
        {
            RecordingEventSink   sink;



            Disk2Controller      ctrl (6);

            ctrl.SetEventSink (&sink);
            ctrl.Write (0xC0EB, 0x00);    // drive 2 (index 1)
            ctrl.Write (0xC0EA, 0x00);    // drive 1 (index 0)

            Assert::AreEqual (2, sink.CountOf (RecordingEventSink::Event::DriveSelect));
            Assert::AreEqual (1, sink.log[0].arg);
            Assert::AreEqual (0, sink.log[1].arg);
        }


        TEST_METHOD (EjectDisk_firesOnceWithDriveIndex)
        {
            RecordingEventSink   sink;



            Disk2Controller      ctrl (6);

            ctrl.SetEventSink (&sink);
            ctrl.EjectDisk (0);

            Assert::AreEqual (1, sink.CountOf (RecordingEventSink::Event::DiskEjected));
            Assert::AreEqual (0, sink.log[0].arg);
        }


        ////////////////////////////////////////////////////////////////
        //
        //  Spec-006 bug 14b. EmulatorShell drives mount/eject through
        //  DiskImageStore + SetExternalDisk, bypassing MountDisk and
        //  EjectDisk. NotifyDiskInserted / NotifyDiskEjected let the
        //  shell still fire the user-facing controller events.
        //
        ////////////////////////////////////////////////////////////////

        TEST_METHOD (NotifyDiskInserted_firesOnceWithDriveIndex)
        {
            RecordingEventSink   sink;



            Disk2Controller      ctrl (6);

            ctrl.SetEventSink (&sink);
            ctrl.NotifyDiskInserted (1);

            Assert::AreEqual (1, sink.CountOf (RecordingEventSink::Event::DiskInserted));
            Assert::AreEqual (1, sink.log[0].arg);
        }


        TEST_METHOD (NotifyDiskEjected_firesOnceWithDriveIndex)
        {
            RecordingEventSink   sink;



            Disk2Controller      ctrl (6);

            ctrl.SetEventSink (&sink);
            ctrl.NotifyDiskEjected (0);

            Assert::AreEqual (1, sink.CountOf (RecordingEventSink::Event::DiskEjected));
            Assert::AreEqual (0, sink.log[0].arg);
        }


        TEST_METHOD (NotifyDisk_invalidDrive_isNoop)
        {
            RecordingEventSink   sink;



            Disk2Controller      ctrl (6);

            ctrl.SetEventSink (&sink);
            ctrl.NotifyDiskInserted (-1);
            ctrl.NotifyDiskInserted (99);
            ctrl.NotifyDiskEjected  (-1);
            ctrl.NotifyDiskEjected  (99);

            Assert::AreEqual ((size_t) 0, sink.log.size());
        }


        TEST_METHOD (NotifyDisk_noSinkAttached_doesNotCrash)
        {
            Disk2Controller  ctrl (6);

            // No SetEventSink call -- m_eventSink == nullptr.
            ctrl.NotifyDiskInserted (0);
            ctrl.NotifyDiskEjected  (0);
        }


        TEST_METHOD (DetachedSink_firesNothing)
        {
            RecordingEventSink   sink;



            Disk2Controller      ctrl (6);

            // Attach then immediately revoke -- subsequent activity
            // MUST NOT touch the sink (the controller's per-fire-site
            // nullptr guard is the load-bearing FR-007 / SC-007
            // invariant).
            ctrl.SetEventSink (&sink);
            ctrl.SetEventSink (nullptr);

            ctrl.Write (0xC0E9, 0x00);
            ctrl.Write (0xC0E7, 0x00);
            ctrl.Write (0xC0E8, 0x00);
            ctrl.Tick  (1100000);
            ctrl.EjectDisk (0);

            Assert::AreEqual ((size_t) 0, sink.log.size());
        }


        TEST_METHOD (NoSink_quarterTrackPositionMatchesAttachedSinkBaseline)
        {
            RecordingEventSink   sink;
            size_t               i        = 0;



            // T034 regression assertion: with a sink attached the
            // controller's observable head state must move
            // identically to the no-sink baseline. We run the same
            // phase sequence on two controllers (one with a
            // recording sink, one without) and assert their
            // m_quarterTrack values agree at every step. The
            // recording sink records but never consumes, so any
            // mutation of the controller's observable state from
            // event firing would diverge them immediately.
            Disk2Controller      baseline (6);
            Disk2Controller      observed (6);
            const Word           phases[] = { 0xC0E3, 0xC0E5, 0xC0E7, 0xC0E1, 0xC0E3, 0xC0E5 };

            observed.SetEventSink (&sink);

            for (i = 0; i < sizeof (phases) / sizeof (phases[0]); i++)
            {
                baseline.Write (phases[i], 0x00);
                observed.Write (phases[i], 0x00);
                Assert::AreEqual (baseline.GetQuarterTrack(), observed.GetQuarterTrack());
            }

            // And after a motor cycle.
            baseline.Write (0xC0E9, 0x00);
            observed.Write (0xC0E9, 0x00);
            baseline.Write (0xC0E8, 0x00);
            observed.Write (0xC0E8, 0x00);
            baseline.Tick  (1100000);
            observed.Tick  (1100000);

            Assert::AreEqual (baseline.IsMotorOn(),       observed.IsMotorOn());
            Assert::AreEqual (baseline.GetQuarterTrack(), observed.GetQuarterTrack());
            Assert::AreEqual (baseline.GetActiveDrive(),  observed.GetActiveDrive());
        }


        TEST_METHOD (NibbleReadByte_returnedValueUnchangedByWatcherObservation)
        {
            RecordingEventSink   sink;
            int                  i = 0;



            // T034 byte-identity (reduced scope, see commit note):
            // the simplest verifiable invariant is that the read
            // path's return value with vs without a sink is
            // identical -- the watcher must inspect but not mutate
            // the latch byte.
            Disk2Controller      baseline (6);
            Disk2Controller      observed (6);

            observed.SetEventSink (&sink);

            // Bring the engine into latch-read mode (Q6=0, Q7=0)
            // and pump it; the unloaded engine returns deterministic
            // zero / random-stream nibbles depending on Phase 9
            // engine state, but both controllers see the SAME stream
            // because they share no other state.
            for (i = 0; i < 256; i++)
            {
                Byte  a = baseline.Read (0xC08C);
                Byte  b = observed.Read (0xC08C);
                Assert::AreEqual (a, b);
            }
        }


        //  A probe for a drive watches the data latch with the motor on: a
        //  drive reads noise with no disk in it, and a port with no drive
        //  reads the same byte throughout.
        TEST_METHOD (ADetachedDrive_ReadsTheSameByteThroughout)
        {
            Disk2Controller   attached (6);
            Disk2Controller   detached (6);
            std::set<Byte>    attachedBytes;
            std::set<Byte>    detachedBytes;
            int               i = 0;



            detached.SetDriveAttached (1, false);

            for (Disk2Controller * controller : { &attached, &detached })
            {
                (void) controller->Read (0xC089);
                (void) controller->Read (0xC08B);
                (void) controller->Read (0xC08E);
            }

            for (i = 0; i < 100000; i++)
            {
                attached.Tick (4);
                detached.Tick (4);
                attachedBytes.insert (attached.Read (0xC08C));
                detachedBytes.insert (detached.Read (0xC08C));
            }

            Assert::IsTrue (attachedBytes.size() > 1, L"an empty drive reads noise");
            Assert::AreEqual<size_t> (1, detachedBytes.size());
            Assert::AreEqual<int> (0x80, *detachedBytes.begin());
        }
    };
}

