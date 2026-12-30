#include "Pch.h"
#include "../EhmTestHelper.h"
#include "EmuTests/EventCacheRebuild.h"
#include "EmuTests/InlineWorkQueue.h"
#include "EmuTests/ReverseSessionRig.h"
#include "Core/TextEncoding.h"
#include "Debugger/Events/DebugEventHistory.h"
#include "Debugger/Events/MachineEventFeed.h"
#include "Debugger/Reverse/DiskFileChange.h"
#include "Debugger/Reverse/DiskLoad.h"
#include "Debugger/Reverse/ReverseController.h"
#include "Devices/Disk/ExternalChangePolicy.h"
#include "Devices/Acia6551.h"
#include "Machines/Apple2/Common/IDisk2EventSink.h"
#include "Shell/DebugEventLogs.h"
#include "Shell/ScratchEventReplayer.h"
#include "Ui/Debugger/Panes/DiskLogPane.h"
#include "Ui/Debugger/Panes/DiskLogText.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebugEventLogsTests
{
    static constexpr size_t  kSliceCycles = 17030;



    //  Runs the rig's loop for count slices, the host feeding it input at the
    //  start of each.
    static void  Run (TestMachine & machine, size_t firstSlice, size_t count)
    {
        size_t  slice = 0;
        size_t  spent = 0;



        for (slice = firstSlice; slice < firstSlice + count; slice++)
        {
            ReverseSessionRig::Feed (machine, slice);

            for (spent = 0; spent < kSliceCycles; )
            {
                spent += machine.GetRunner().StepOne();
            }
        }
    }


    //  The rows of a delta that came from the cache: not the journal's.
    static size_t  CountCached (const std::vector<InputLogRow> & rows)
    {
        return std::ranges::count_if (rows, [] (const InputLogRow & row)
        {
            return row.kind == DebugLogRowKind::Event && row.event.category == InputEventCategory::Guest;
        });
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  PanelRecorder
    //
    //  The Disk II events on the Panel slot, which gets the same calls as the
    //  History slot, each stored with the machine's position and cycle.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class PanelRecorder : public IDisk2EventSink
    {
    public:
        struct Seen
        {
            uint64_t  position = 0;
            uint64_t  cycle    = 0;
        };

        explicit PanelRecorder (MachineHost & machine) : m_machine (machine) {}

        std::vector<Seen>  seen;

        void OnMotorCommandOn() override                    { Add(); }
        void OnMotorEngaged() override                      { Add(); }
        void OnMotorCommandOff() override                   { Add(); }
        void OnMotorDisengaged() override                   { Add(); }
        void OnHeadStep        (int, int) override          { Add(); }
        void OnHeadBump        (int) override               { Add(); }
        void OnAddressMark     (int, int, int) override     { Add(); }
        void OnDataMarkRead    (int, int, int, std::span<const Byte>) override { Add(); }
        void OnDataMarkWrite   (int, int, int, std::span<const Byte>) override { Add(); }
        void OnReadStall       (int) override               { Add(); }
        void OnDriveSelect     (int) override               { Add(); }
        void OnDiskInserted    (int) override               { Add(); }
        void OnDiskEjected     (int) override               { Add(); }

    private:
        void  Add()
        {
            seen.push_back ({ m_machine.GetRunner().GetPosition(), m_machine.GetCpu()->GetTotalCycles() });
        }

        MachineHost  & m_machine;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DebugEventLogsTests
    //
    //  The disk log and the input log on the rig's session: the
    //  caches have the entries a rebuild from history returns, take nothing
    //  while the machine replays its own history or while recording is
    //  paused, drop a future a change in the past discarded, and send an
    //  open pane each row once, and older rows rebuilt on request.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DebugEventLogsTests)
    {
    public:

        struct Session
        {
            TestMachine        machine    { "Apple2e" };
            ReverseController  controller { machine };
            InlineWorkQueue    queue;
            DebugEventLogs     logs       { machine };

            Session()
            {
                HRESULT  hr = S_OK;



                ReverseSessionRig::Prepare (machine);

                hr = controller.Start (ReverseSessionRig::MakeSettings (KeyframeSettings::kDefaultFrames));
                AssertSucceeded (hr, L"Start");

                logs.SetWorkQueue (&queue);
            }

            ~Session()
            {
                logs.Stop();
            }

            void  WaitForKeyframes()
            {
                HRESULT  hr = controller.GetKeyframes().WaitForPending();



                AssertSucceeded (hr, L"WaitForPending");
            }
        };


        template <typename T>
        static void  AssertCacheIsRebuilt (Session & session, const DebugEventCache<T> & cache, std::unique_ptr<IDebugEventProbe<T>> probe, size_t & outEvents)
        {
            AssertCacheIsRebuilt<T> (session.machine, session.controller, cache, std::move (probe), outEvents);
        }


        template <typename T>
        static void  AssertCacheIsRebuilt (TestMachine & machine, ReverseController & controller, const DebugEventCache<T> & cache, std::unique_ptr<IDebugEventProbe<T>> probe, size_t & outEvents)
        {
            EventCacheRebuild::AssertMatches<T> (machine, controller, cache, std::move (probe), outEvents);
        }


        TEST_METHOD (TheCachesHoldWhatARebuildGives)
        {
            Session  session;
            size_t   disk    = 0;
            size_t   input   = 0;
            size_t   video   = 0;
            size_t   sound   = 0;



            session.logs.Start (&session.controller);
            Run (session.machine, 0, 300);
            session.WaitForKeyframes();

            AssertCacheIsRebuilt<Disk2Event> (session, session.logs.GetDiskCache(),  std::make_unique<DiskEventProbe>(),       disk);
            AssertCacheIsRebuilt<InputEvent> (session, session.logs.GetInputCache(), std::make_unique<InputEventProbe>(),      input);
            AssertCacheIsRebuilt<IoEvent>    (session, session.logs.GetVideoCache(), std::make_unique<IoEventProbe> (IoLogKind::Video), video);
            AssertCacheIsRebuilt<IoEvent>    (session, session.logs.GetSoundCache(), std::make_unique<IoEventProbe> (IoLogKind::Sound), sound);

            Assert::IsTrue   (disk > 0,  L"the loop ran the disk");
            Assert::IsTrue   (input > 0, L"and polled the keyboard and paddle");
            Assert::IsTrue   (sound > 0, L"and wrote the Mockingboard");
            Assert::AreEqual ((size_t) 0, video, L"and left the video mode alone");
        }


        static void  AssertRebuildsOnAWorkerAndThenHere (Session & session)
        {
            DebugEventHistory                                  history  (session.machine);
            std::vector<DebugEventBounds>                      stretches;
            DebugEventJob                                      job;
            ScratchEventReplayer<Disk2Event>                   replayer (std::make_unique<DiskEventProbe>());
            std::vector<DebugEventStretchResult<Disk2Event>>   first;
            std::vector<DebugEventStretchResult<Disk2Event>>   second;
            std::wstring                                       assertions;
            HRESULT                                            hr       = S_OK;
            HRESULT                                            hrWorker = E_FAIL;



            history.Attach (&session.controller.GetKeyframes());
            history.GetStretches (stretches);
            std::ranges::reverse (stretches);

            hr = history.BuildJob (stretches, job);
            AssertSucceeded (hr, L"BuildJob");

            replayer.SetMachine (session.machine.GetConfig(), session.machine.GetCurrentMachineName());

            {
                std::thread  worker ([&]
                {
                    UnitTestHelpers::WorkerThreadEhmCapture  capture;

                    hrWorker   = replayer.Rebuild (job, first);
                    assertions = capture.TakeFailures();
                });

                worker.join();
            }

            Assert::IsTrue  (assertions.empty(), assertions.c_str());
            AssertSucceeded (hrWorker, L"Rebuild on the worker thread");

            hr = replayer.Rebuild (job, second);
            AssertSucceeded (hr, L"Rebuild on the test thread");

            Assert::IsFalse  (first.empty(), L"the job has stretches");
            Assert::AreEqual (first.size(), second.size(), L"both rebuilds replay every stretch");
        }


        //  A rebuild calls Claim on the scratch machine's disk store token for
        //  its thread and Release at the end, so a second rebuild on another
        //  thread calls no store whose token the first thread has. The trace
        //  history rebuilds on a pool thread while the machine runs and on the
        //  machine's thread once it stops.
        TEST_METHOD (AnEventReplayerReusedOnAnotherThreadTakesItsDisksWithIt)
        {
            Session  session;



            Run (session.machine, 0, 30);
            session.WaitForKeyframes();

            AssertRebuildsOnAWorkerAndThenHere (session);
        }


        //  A //c sends a byte through its first port's loopback plug and reads
        //  it back, again and again: the serial log's cache has the entries a
        //  rebuild from history makes, bytes sent and received and the
        //  settings and lines among them.
        TEST_METHOD (TheSerialCacheHasWhatARebuildGives)
        {
            static constexpr Byte  kProgram[] =
            {
                0xA9, 0x0B,             // LDA #$0B     DTR on, no interrupts
                0x8D, 0x9A, 0xC0,       // STA $C09A
                0xA9, 0x1E,             // LDA #$1E     9600 baud, 8 bits, 1 stop bit
                0x8D, 0x9B, 0xC0,       // STA $C09B
                0xA2, 0x00,             // LDX #$00
                0x8E, 0x98, 0xC0,       // STX $C098    loop: send X
                0xAD, 0x98, 0xC0,       // LDA $C098    and read what came back
                0xE8,                   // INX
                0xA0, 0x00,             // LDY #$00
                0x88,                   // DEY          a character time and more
                0xD0, 0xFD,             // BNE -3
                0x4C, 0x0C, 0x08,       // JMP loop
            };

            TestMachine        machine    ("Apple2c", TestMachine::Slots::AsShipped, [] (MachineConfig & config, MachineBuildServices &) { TestMachine::PlugInSerialLoopbacks (config); });
            ReverseController  controller (machine);
            InlineWorkQueue    queue;
            DebugEventLogs     logs       (machine);
            HRESULT            hr         = S_OK;
            size_t             serial     = 0;
            size_t             i          = 0;
            size_t             spent      = 0;



            for (i = 0; i < std::size (kProgram); i++)
            {
                machine.GetMemoryBus().WriteByte ((Word) (0x0800 + i), kProgram[i]);
            }

            machine.GetCpu()->SetPC (0x0800);

            hr = controller.Start (ReverseSessionRig::MakeSettings (KeyframeSettings::kDefaultFrames));
            AssertSucceeded (hr, L"Start");

            logs.SetWorkQueue (&queue);
            logs.Start (&controller);

            for (spent = 0; spent < 100 * kSliceCycles; )
            {
                spent += machine.GetRunner().StepOne();
            }

            hr = controller.GetKeyframes().WaitForPending();
            AssertSucceeded (hr, L"WaitForPending");

            AssertCacheIsRebuilt<IoEvent> (machine, controller, logs.GetSerialCache(), std::make_unique<IoEventProbe> (IoLogKind::Serial), serial);

            Assert::IsTrue (serial > 100, L"the port sent and received bytes");
            Assert::IsTrue (std::ranges::any_of (Entries (logs.GetSerialCache()), [] (const DebugEventEntry<IoEvent> & e) { return e.event.kind == IoEventKind::SerialReceived; }), L"received bytes are listed");
            Assert::IsTrue (std::ranges::any_of (Entries (logs.GetSerialCache()), [] (const DebugEventEntry<IoEvent> & e) { return e.event.kind == IoEventKind::SerialSettings; }), L"so are the settings");

            logs.Stop();
        }


        static std::vector<DebugEventEntry<IoEvent>>  Entries (const DebugEventCache<IoEvent> & cache)
        {
            std::vector<DebugEventEntry<IoEvent>>  entries;



            cache.CopySpan (0, UINT64_MAX, entries);
            return entries;
        }


        //  A machine made live at a point in history goes on with that point's
        //  active drive: a keyframe's state is loaded with no drive select,
        //  so the feed reads the drive again from the controller.
        TEST_METHOD (GoingLiveInThePastTakesThatPointsDrive)
        {
            Session                                     session;
            ReverseResult                               result;
            std::vector<DebugEventEntry<Disk2Event>>    entries;
            HRESULT                                     hr      = S_OK;
            uint64_t                                    past    = 0;
            uint64_t                                    live    = 0;
            Disk2Controller                           * disk    = session.machine.GetRefs().diskController;



            Assert::IsNotNull (disk, L"a Disk II");

            session.logs.Start (&session.controller);
            Run (session.machine, 0, 30);
            session.WaitForKeyframes();

            Assert::AreEqual (0, disk->GetLines().GetActiveDrive(), L"drive 1 while the loop runs");

            past = session.machine.GetRunner().GetPosition();
            Run (session.machine, 30, 30);

            (void) session.machine.GetMemoryBus().ReadByte (0xC0EB);
            Assert::AreEqual (1, disk->GetLines().GetActiveDrive(), L"drive 2 selected live");

            hr = session.controller.GetSeeker().SeekToPosition (past, result);
            AssertSucceeded (hr, L"SeekToPosition");

            Assert::AreEqual (0, disk->GetLines().GetActiveDrive(), L"drive 1 again in the past");

            hr = session.controller.GetSeeker().OnMachineChanged();
            AssertSucceeded (hr, L"OnMachineChanged");

            live = session.machine.GetRunner().GetPosition();
            (void) session.machine.GetMemoryBus().ReadByte (0xC0E9);

            session.logs.GetDiskCache().CopySpan (live, UINT64_MAX, entries);

            Assert::IsFalse  (entries.empty(), L"the motor command is logged");
            Assert::AreEqual (0, (int) entries.back().event.drive, L"on drive 1");
        }


        //  Disk II cards in slots 5 and 6 are both logged. Each event has its
        //  card's slot and its card's drive, whichever drive the other card
        //  selected last, and a rebuild from history has the same events.
        TEST_METHOD (EachDiskCardsEventsHaveItsSlotAndDrive)
        {
            static constexpr Byte  kProgram[] =
            {
                0xAD, 0xD9, 0xC0,       // LDA $C0D9    slot 5's motor on
                0xAD, 0xE9, 0xC0,       // LDA $C0E9    slot 6's motor on
                0xAD, 0xD8, 0xC0,       // LDA $C0D8    and both off
                0xAD, 0xE8, 0xC0,       // LDA $C0E8
                0xA2, 0x00,             // LDX #$00     and a pause
                0xCA,                   // DEX
                0xD0, 0xFD,             // BNE -3
                0x4C, 0x00, 0x08,       // JMP $0800
            };

            TestMachine                               machine    ("Apple2e", TestMachine::Slots::AsShipped, [] (MachineConfig & config, MachineBuildServices &)
            {
                SlotConfig  second;

                second.slot   = 5;
                second.device = kpszDiskIiDevice;
                std::erase_if (config.slots, [] (const SlotConfig & slot) { return slot.slot == 5; });
                config.slots.push_back (second);
            });
            ReverseController                         controller (machine);
            InlineWorkQueue                           queue;
            DebugEventLogs                            logs       (machine);
            std::vector<DebugEventEntry<Disk2Event>>  entries;
            HRESULT                                   hr         = S_OK;
            size_t                                    count      = 0;
            size_t                                    i          = 0;
            bool                                      hasSlot5   = false;
            bool                                      hasSlot6   = false;



            ReverseSessionRig::Prepare (machine);

            for (i = 0; i < std::size (kProgram); i++)
            {
                machine.GetMemoryBus().WriteByte ((Word) (ReverseSessionRig::kProgramStart + i), kProgram[i]);
            }

            //  Slot 5's drive 2 is selected before recording starts.
            (void) machine.GetMemoryBus().ReadByte (0xC0DB);

            hr = controller.Start (ReverseSessionRig::MakeSettings (KeyframeSettings::kDefaultFrames));
            AssertSucceeded (hr, L"Start");

            logs.SetWorkQueue (&queue);
            logs.Start (&controller);

            Run (machine, 0, 60);

            hr = controller.GetKeyframes().WaitForPending();
            AssertSucceeded (hr, L"WaitForPending");

            logs.GetDiskCache().CopySpan (0, UINT64_MAX, entries);

            for (const DebugEventEntry<Disk2Event> & entry : entries)
            {
                if (entry.kind == DebugEventEntryKind::Event)
                {
                    Assert::AreEqual ((entry.event.slot == 5) ? 1 : 0, (int) entry.event.drive, L"the card's active drive");
                    hasSlot5 = hasSlot5 || entry.event.slot == 5;
                    hasSlot6 = hasSlot6 || entry.event.slot == 6;
                }
            }

            Assert::IsTrue (hasSlot5 && hasSlot6, L"both cards are logged");

            AssertCacheIsRebuilt<Disk2Event> (machine, controller, logs.GetDiskCache(), std::make_unique<DiskEventProbe>(), count);

            logs.Stop();
        }


        //  A listing of the sound log includes entries from before the cache,
        //  rebuilt from history on the spot; a clear hides the entries before it.
        TEST_METHOD (ASoundLogListingIsRebuiltFromHistoryBeforeTheCache)
        {
            Session       session;
            IoLogEntries  listing;
            uint64_t      start   = 0;
            uint64_t      last    = 0;
            size_t        older   = 0;
            HRESULT       hr      = S_OK;



            Run (session.machine, 0, 200);

            start = session.machine.GetRunner().GetPosition();
            session.logs.Start (&session.controller);

            Run (session.machine, 200, 30);
            session.WaitForKeyframes();

            hr = session.logs.GetIoEntries (IoLogKind::Sound, SIZE_MAX, listing);
            AssertSucceeded (hr, L"GetIoEntries");

            for (const DebugEventEntry<IoEvent> & entry : listing.entries)
            {
                Assert::IsTrue (entry.position >= last, L"oldest first");

                last   = entry.position;
                older += (entry.kind == DebugEventEntryKind::Event && entry.position < start) ? 1 : 0;
            }

            Assert::IsTrue (older > 0, L"entries from before the cache began, rebuilt");
            Assert::IsTrue (listing.entries.size() > older, L"and the cache's");

            session.logs.ClearIoLog (IoLogKind::Sound);
            Run (session.machine, 230, 2);

            hr = session.logs.GetIoEntries (IoLogKind::Sound, SIZE_MAX, listing);
            AssertSucceeded (hr, L"GetIoEntries after the clear");

            Assert::IsTrue (listing.isComplete && listing.wasCleared, L"every entry since the clear");
            Assert::IsTrue (!listing.entries.empty() && listing.entries.size() < older, L"only the newest two slices'");
        }


        //  A stretch of history that fails to replay, here because the scratch
        //  machine does not build, is an Unavailable entry in the listing,
        //  and the listing succeeds with the cache's entries.
        TEST_METHOD (AStretchThatFailsToReplayIsListedAsUnavailable)
        {
            Session       session;
            IoLogEntries  listing;
            HRESULT       hr      = S_OK;



            Run (session.machine, 0, 200);

            //  Start copies the running machine's configuration to the
            //  scratch machine; a system ROM that is not there makes it fail
            //  to build.
            session.machine.GetConfig().systemRom.resolvedPath = "C:\\No such folder\\No such ROM.rom";
            session.logs.Start (&session.controller);

            Run (session.machine, 200, 30);
            session.WaitForKeyframes();

            hr = session.logs.GetIoEntries (IoLogKind::Sound, SIZE_MAX, listing);
            AssertSucceeded (hr, L"GetIoEntries");

            Assert::IsTrue (std::ranges::any_of (listing.entries, [] (const DebugEventEntry<IoEvent> & entry) { return entry.kind == DebugEventEntryKind::Unavailable; }),
                            L"the stretch that failed is an Unavailable entry");
            Assert::IsTrue (std::ranges::any_of (listing.entries, [] (const DebugEventEntry<IoEvent> & entry) { return entry.kind == DebugEventEntryKind::Event; }),
                            L"with the cache's entries after it");
        }


        //  A rewind behind a clear lowers the clear to where the machine went
        //  back to, so the entries made from there are listed.
        TEST_METHOD (ARewindBehindAClearListsWhatRunsFromThere)
        {
            Session        session;
            IoLogEntries   listing;
            ReverseResult  result;
            uint64_t       rewound  = 0;
            uint64_t       cleared  = 0;
            HRESULT        hr       = S_OK;
            bool           isListed = false;



            session.logs.Start (&session.controller);
            Run (session.machine, 0, 10);

            rewound = session.machine.GetRunner().GetPosition();
            Run (session.machine, 10, 20);

            cleared = session.machine.GetRunner().GetPosition();
            session.logs.ClearIoLog (IoLogKind::Sound);
            Run (session.machine, 30, 2);
            session.WaitForKeyframes();

            hr = session.controller.GetSeeker().SeekToPosition (rewound, result);
            AssertSucceeded (hr, L"SeekToPosition");

            hr = session.logs.GetIoEntries (IoLogKind::Sound, SIZE_MAX, listing);
            AssertSucceeded (hr, L"GetIoEntries");

            isListed = std::ranges::any_of (listing.entries, [rewound, cleared] (const DebugEventEntry<IoEvent> & entry)
            {
                return entry.kind == DebugEventEntryKind::Event && entry.position >= rewound && entry.position < cleared;
            });

            Assert::IsTrue (isListed, L"entries from the rewound position on, before the old clear");
        }


        TEST_METHOD (NothingIsCachedWhileTheMachineReplaysItsHistory)
        {
            Session        session;
            uint64_t       diskEnd  = 0;
            uint64_t       inputEnd = 0;
            uint64_t       soundEnd = 0;
            int            i        = 0;
            HRESULT        hr       = S_OK;
            ReverseResult  result;



            session.logs.Start (&session.controller);
            Run (session.machine, 0, 120);
            session.WaitForKeyframes();

            diskEnd  = session.logs.GetDiskCache().GetEndSerial();
            inputEnd = session.logs.GetInputCache().GetEndSerial();
            soundEnd = session.logs.GetSoundCache().GetEndSerial();

            Assert::IsTrue (soundEnd > 0, L"the loop toggles the speaker");

            for (i = 0; i < 3; i++)
            {
                hr = session.controller.GetStepper().StepBack (result);
                AssertSucceeded (hr, L"StepBack");
            }

            hr = session.controller.GetSeeker().SeekToPosition (session.machine.GetRunner().GetPosition() - 5000, result);
            AssertSucceeded (hr, L"SeekToPosition");

            Assert::IsTrue   (session.controller.GetSpan().IsInHistory());
            Assert::AreEqual (diskEnd,  session.logs.GetDiskCache().GetEndSerial(),  L"no disk event cached behind live");
            Assert::AreEqual (inputEnd, session.logs.GetInputCache().GetEndSerial(), L"no input event cached behind live");
            Assert::AreEqual (soundEnd, session.logs.GetSoundCache().GetEndSerial(), L"no speaker toggle cached behind live");
        }


        //  A change made in the past cuts history at the machine's position:
        //  the cache drops its entries from there, and the next delta drops
        //  an open pane's rows from there.
        TEST_METHOD (ACutDropsTheDiscardedFutureAndTellsThePane)
        {
            Session                              session;
            const DebugEventCache<InputEvent>  & cache   = session.logs.GetInputCache();
            uint64_t                             cut     = 0;
            HRESULT                              hr      = S_OK;
            ReverseResult                        result;
            InputLogDelta                        delta;



            session.logs.Start (&session.controller);
            session.logs.SetOpen (DebugLogKind::Input, true);
            Run (session.machine, 0, 200);
            session.WaitForKeyframes();

            session.logs.TakeDelta (delta);
            Assert::IsTrue (delta.isReset,        L"the pane's first delta");
            Assert::IsTrue (cache.GetCount() > 4, L"the loop polled the keyboard and paddle");

            cut = cache.GetAt (cache.GetCount() / 2).position;

            hr = session.controller.GetSeeker().SeekToPosition (cut, result);
            AssertSucceeded (hr, L"SeekToPosition");

            hr = session.controller.GetSeeker().OnMachineChanged();
            AssertSucceeded (hr, L"OnMachineChanged");

            Assert::IsTrue (cache.GetAt (cache.GetCount() - 1).position < cut, L"nothing cached from the cut on");

            session.logs.TakeDelta (delta);
            Assert::AreEqual (cut, delta.cutFrom, L"the pane drops its rows from the cut on");
        }


        //  A serial port's bytes, line changes, and connections are in the serial
        //  log, not the input log.
        TEST_METHOD (SerialInputIsNotInTheInputLog)
        {
            static constexpr Byte  kByte      = 'A';
            TestMachine            machine    ("Apple2c");
            ReverseController      controller (machine);
            DebugEventLogs         logs       (machine);
            InputLogDelta          delta;
            HRESULT                hr         = S_OK;



            hr = controller.Start (ReverseSessionRig::MakeSettings (KeyframeSettings::kDefaultFrames));
            AssertSucceeded (hr, L"Start");

            logs.Start   (&controller);
            logs.SetOpen (DebugLogKind::Input, true);

            machine.GetRefs().serialChips[1]->EnqueueReceivedBytes (&kByte, 1);
            machine.GetRefs().serialChips[1]->SetHostLines         (false, true, true);
            machine.GetRefs().serialChips[1]->NoteHostConnection   (true, "bbs.example.org:23");
            machine.GetRunner().RunCycles (kSliceCycles);

            logs.TakeDelta (delta);
            logs.Stop();

            Assert::IsTrue (std::ranges::none_of (delta.newer, [] (const InputLogRow & row)
            {
                return row.kind == DebugLogRowKind::Event && row.event.category == InputEventCategory::Host;
            }));
        }


        //  After a power cycle a host input has the time history has for its
        //  cycle: the journal's cycles and the keyframes' count the same.
        TEST_METHOD (AnInputAfterAPowerCycleHasItsTime)
        {
            static constexpr Byte  kStrobe    = 0x80;
            TestMachine            machine    ("Apple2c");
            ReverseController      controller (machine);
            DebugEventLogs         logs       (machine);
            InputLogDelta          delta;
            const InputLogRow    * row        = nullptr;
            HRESULT                hr         = S_OK;



            machine.GetRunner().RunCycles (kSliceCycles * 4);
            machine.PowerCycle();

            hr = controller.Start (ReverseSessionRig::MakeSettings (KeyframeSettings::kDefaultFrames));
            AssertSucceeded (hr, L"Start");

            logs.Start   (&controller);
            logs.SetOpen (DebugLogKind::Input, true);

            machine.GetHostInput().Record (InputKind::KeyLatch, 'A' | kStrobe, 0, {});
            machine.GetRunner().RunCycles (kSliceCycles);

            logs.TakeDelta (delta);
            logs.Stop();

            for (const InputLogRow & each : delta.newer)
            {
                row = (each.kind == DebugLogRowKind::Event && each.event.type == InputEventType::HostKeyDown) ? &each : row;
            }

            Assert::IsNotNull (row, L"the key is a row");
            Assert::AreNotEqual<uint64_t> (0, row->wallTime, L"with the time");
            Assert::IsTrue (row->cycle < kSliceCycles, L"and the cycle since the power cycle");
            Assert::AreEqual (row->cycle, row->event.cycle);
        }


        //  A machine event's cycle is the CPU's count since the power cycle,
        //  which history's cycles are not, so a row after a power cycle has
        //  its time from its position: the //c's beep at power on is a sound
        //  row with a time.
        TEST_METHOD (ASoundRowAfterAPowerCycleHasItsTime)
        {
            TestMachine          machine    ("Apple2c");
            ReverseController    controller (machine);
            DebugEventLogs       logs       (machine);
            IoLogDelta           delta;
            size_t               events     = 0;
            uint64_t             earlier    = 0;
            uint64_t             previous   = 0;
            HRESULT              hr         = S_OK;



            machine.GetRunner().RunCycles (kSliceCycles * 4);

            earlier = machine.GetCpu()->GetTotalCycles();
            machine.PowerCycle();

            hr = controller.Start (ReverseSessionRig::MakeSettings (KeyframeSettings::kDefaultFrames));
            AssertSucceeded (hr, L"Start");

            logs.Start   (&controller);
            logs.SetOpen (DebugLogKind::Sound, true);

            machine.GetRunner().RunCycles (kSliceCycles * 30);

            (void) logs.TakeDelta (DebugLogKind::Sound, delta);
            logs.Stop();

            for (const IoLogRow & each : delta.newer)
            {
                if (each.kind != DebugLogRowKind::Event)
                {
                    continue;
                }

                events++;

                //  The graph's cycles go on through the power cycle.
                Assert::AreEqual (each.cycle + earlier, each.event.cycle);
                Assert::IsTrue   (each.event.cycle >= previous);
                previous = each.event.cycle;

                Assert::AreNotEqual<uint64_t> (0, each.wallTime, std::format (L"the row at position {} has a time", each.position).c_str());
            }

            Assert::IsTrue (events > 0, L"the beep is in the sound log");
        }


        //  A pane gets everything when it opens, then each new row once.
        TEST_METHOD (AnOpenPaneGetsEachRowOnce)
        {
            Session                              session;
            const DebugEventCache<InputEvent>  & cache   = session.logs.GetInputCache();
            InputLogDelta                        first;
            InputLogDelta                        second;
            InputLogDelta                        third;



            session.logs.Start (&session.controller);
            Run (session.machine, 0, 30);

            session.logs.SetOpen (DebugLogKind::Input, true);
            session.logs.TakeDelta (first);

            Run (session.machine, 30, 30);
            session.logs.TakeDelta (second);
            session.logs.TakeDelta (third);

            Assert::IsTrue   (first.isReset);
            Assert::IsFalse  (second.isReset);
            Assert::IsFalse  (first.newer.empty() || second.newer.empty(), L"rows in both");
            Assert::IsTrue   (first.newer.back().position <= second.newer.front().position, L"the second follows the first");
            Assert::AreEqual (cache.GetCount(), CountCached (first.newer) + CountCached (second.newer), L"every cached entry once");
            Assert::IsTrue   (third.IsEmpty(), L"nothing new");
        }


        //  The sound log's pane (FR-198) gets its rows as the other logs' panes
        //  do. SOUNDLOG CLEAR starts it again from the machine's position: it
        //  drops its rows, gets only what comes after, is at the log's start,
        //  and a request for older rows rebuilds nothing from before the clear.
        TEST_METHOD (AClearedSoundPaneStartsAgainFromTheClear)
        {
            Session     session;
            IoLogDelta  first;
            IoLogDelta  second;
            IoLogDelta  third;
            uint64_t    cleared = 0;



            session.logs.Start (&session.controller);
            Run (session.machine, 0, 30);

            session.logs.SetOpen (DebugLogKind::Sound, true);
            Assert::IsTrue  (session.logs.TakeDelta (DebugLogKind::Sound, first));
            Assert::IsTrue  (first.isReset);
            Assert::IsFalse (first.newer.empty(), L"the sound the machine made");

            cleared = session.machine.GetRunner().GetPosition();
            session.logs.ClearIoLog (IoLogKind::Sound);
            Run (session.machine, 30, 2);

            Assert::IsTrue  (session.logs.TakeDelta (DebugLogKind::Sound, second));
            Assert::IsTrue  (second.isReset, L"the pane drops what it had");
            Assert::IsFalse (second.newer.empty(), L"and gets the sound since");
            Assert::IsTrue  (std::ranges::all_of (second.newer, [cleared] (const IoLogRow & row) { return row.position >= cleared; }), L"nothing from before the clear");
            Assert::IsTrue  (second.isAtStart, L"the log starts at the clear");

            session.logs.RequestEarlier (DebugLogKind::Sound);
            (void) session.logs.TakeDelta (DebugLogKind::Sound, third);

            Assert::IsTrue  (third.older.empty(), L"no rows rebuilt from before the clear");
            Assert::IsFalse (third.isRebuilding);
        }


        //  The disk log's rows are never I/O rows.
        TEST_METHOD (TheDiskLogHasNoIoDelta)
        {
            Session     session;
            IoLogDelta  delta;



            session.logs.Start (&session.controller);
            session.logs.SetOpen (DebugLogKind::Disk, true);

            Assert::IsFalse (session.logs.TakeDelta (DebugLogKind::Disk, delta));
            Assert::IsTrue  (delta.IsEmpty());
        }


        //  A change in a disk's file is a row of the disk log, from the journal,
        //  with history's count for its place on the graph. A replay across it
        //  changes nothing.
        TEST_METHOD (AFileChangedOutsideCassoIsADiskLogRow)
        {
            static constexpr uint64_t  kModified = 0x01DC345678ABCDEF;
            Session                    session;
            DiskLogDelta               delta;
            const DiskLogRow         * row       = nullptr;
            HRESULT                    hr        = S_OK;
            ReverseResult              result;



            session.logs.Start   (&session.controller);
            session.logs.SetOpen (DebugLogKind::Disk, true);

            Run (session.machine, 0, 4);

            session.machine.GetHostInput().RecordDiskFileChange ({ DiskLoad::Drive::Floppy525, 5, 1, ChangeAction::Restart, kModified, "C:\\Disks\\Work.dsk" });

            Run (session.machine, 4, 4);
            (void) session.logs.TakeDelta (delta);

            for (const DiskLogRow & each : delta.newer)
            {
                row = (each.kind == DebugLogRowKind::Event && each.event.type == Disk2EventType::FileChanged) ? &each : row;
            }

            Assert::IsNotNull (row, L"the change is a row");
            Assert::AreEqual  (5, (int) row->event.slot);
            Assert::AreEqual  (1, (int) row->event.drive);
            Assert::AreEqual<uint64_t> (kModified, row->event.payload.file.modified);
            Assert::IsTrue    (row->event.payload.file.action == (uint8_t) ChangeAction::Restart);
            Assert::AreEqual  (std::string ("C:\\Disks\\Work.dsk"), std::string (row->data->begin(), row->data->end()));
            Assert::IsTrue    (row->event.cycle >= row->cycle);

            hr = session.controller.GetSeeker().SeekToPosition (row->position + 10, result);
            AssertSucceeded (hr, L"a replay across the change");
        }


        TEST_METHOD (AFileChangesRowHasItsDrive)
        {
            using Drive = DiskLoad::Drive;

            const std::vector<std::pair<DiskFileChange, std::wstring>>  changes =
            {
                { { Drive::Floppy525, 6, 1, ChangeAction::Ask, 1, "C:\\Disks\\A.dsk" }, L"5.25-inch drive 2" },
                { { Drive::Floppy35,  5, 1, ChangeAction::Ask, 1, "C:\\Disks\\B.po"  }, L"3.5-inch drive 2"  },
                { { Drive::Scsi,      7, 6, ChangeAction::Ask, 1, "C:\\Disks\\C.hdv" }, L"SCSI ID 6"         },
                { { Drive::ProFile,   4, 0, ChangeAction::Ask, 1, "C:\\Disks\\D.hdv" }, L"ProFile"           },
                { { Drive::Sider,     2, 1, ChangeAction::Ask, 1, "C:\\Disks\\E.hdv" }, L"Sider drive 2"     },
            };
            Session                  session;
            DiskLogDelta             delta;
            std::vector<DiskLogRow>  found;
            size_t                   records = 0;



            session.logs.Start   (&session.controller);
            session.logs.SetOpen (DebugLogKind::Disk, true);
            Run (session.machine, 0, 4);

            records = session.machine.GetHostInput().GetJournal().GetEndIndex();

            //  The first is deferred, as one is while history starts again.
            session.machine.GetHostInput().DeferFileChanges();
            session.machine.GetHostInput().RecordDiskFileChange (changes[0].first);
            Assert::AreEqual (records, session.machine.GetHostInput().GetJournal().GetEndIndex());
            session.machine.GetHostInput().RecordDeferredFileChanges();
            Assert::AreEqual (records + 1, session.machine.GetHostInput().GetJournal().GetEndIndex());

            for (size_t i = 1; i < changes.size(); i++)
            {
                session.machine.GetHostInput().RecordDiskFileChange (changes[i].first);
            }

            Run (session.machine, 4, 4);
            (void) session.logs.TakeDelta (delta);

            std::ranges::copy_if (delta.newer, std::back_inserter (found), [] (const DiskLogRow & row) { return row.kind == DebugLogRowKind::Event && row.event.type == Disk2EventType::FileChanged; });

            Assert::AreEqual (changes.size(), found.size());

            for (size_t i = 0; i < found.size(); i++)
            {
                Assert::AreEqual (changes[i].second, DiskLogText::GetDrive (found[i].event));
            }
        }


        //  Each type of drive's row for a disk that went in or came out has the
        //  image file's path, in the log as the machine runs and in rows rebuilt
        //  from history.
        TEST_METHOD (ADiskThatGoesInOrComesOutIsADiskLogRowWithItsPath)
        {
            using Drive = DiskLoad::Drive;

            const std::vector<DiskLoad>  loads =
            {
                { Drive::Floppy525, 6, 1, false, "C:\\Disks\\Old.dsk"  },
                { Drive::Floppy525, 6, 1, true,  "C:\\Disks\\New.dsk"  },
                { Drive::Floppy35,  5, 0, true,  "C:\\Disks\\Big.po"   },
                { Drive::Scsi,      7, 3, true,  "C:\\Disks\\Hard.hdv" },
                { Drive::ProFile,   4, 0, false, "C:\\Disks\\Pro.hdv"  },
                { Drive::Sider,     2, 1, true,  "C:\\Disks\\Side.hdv" },
            };
            const std::vector<std::pair<std::wstring, std::wstring>>  expected =
            {
                { L"5.25-inch drive 2", L"Disk ejected"  },
                { L"5.25-inch drive 2", L"Disk inserted" },
                { L"3.5-inch drive 1",  L"Disk inserted" },
                { L"SCSI ID 3",         L"Disk attached" },
                { L"ProFile",           L"Disk ejected"  },
                { L"Sider drive 2",     L"Disk attached" },
            };
            Session                  session;
            DiskLogDelta             delta;
            std::vector<DiskLogRow>  rows;
            auto                     check = [&] (std::vector<DiskLogRow> found)
            {
                std::erase_if (found, [] (const DiskLogRow & row) { return row.kind != DebugLogRowKind::Event || !DiskLogText::HasFilePath (row.event); });

                Assert::AreEqual (loads.size(), found.size());

                for (size_t i = 0; i < found.size(); i++)
                {
                    Assert::AreEqual (expected[i].first,  DiskLogText::GetDrive (found[i].event));
                    Assert::AreEqual (expected[i].second, std::wstring (DiskLogText::GetEventLabel (found[i].event)));
                    Assert::AreEqual (TextEncoding::Utf8ToWide (loads[i].path), DiskLogText::GetDetail (found[i].event, found[i].data.get()));
                }
            };



            Run (session.machine, 0, 20);

            for (const DiskLoad & load : loads)
            {
                session.machine.GetHostInput().RecordDiskLoad (load);
            }

            Run (session.machine, 20, 20);

            session.logs.Start   (&session.controller);
            session.logs.SetOpen (DebugLogKind::Disk, true);

            Run (session.machine, 40, 20);
            session.WaitForKeyframes();

            session.logs.TakeDelta      (delta);
            session.logs.RequestEarlier (DebugLogKind::Disk);

            for (int tries = 0; tries < 10 && rows.empty(); tries++)
            {
                session.logs.TakeDelta (delta);
                session.queue.WaitAll();
                session.logs.Pump();

                rows = delta.older;
            }

            check (rows);

            for (const DiskLoad & load : loads)
            {
                session.machine.GetHostInput().RecordDiskLoad (load);
            }

            Run (session.machine, 60, 4);
            session.logs.TakeDelta (delta);
            check (delta.newer);
        }


        //  A disk put in the drive and taken out, from the store to the pane. The
        //  pane gets the insert's row before the next keyframe cuts its rows at
        //  that position.
        TEST_METHOD (AMountAndAnEjectAreInTheDiskLogsPane)
        {
            constexpr size_t                 kImageBytes = 143360;
            const std::string                path        = "C:\\Disks\\Mounted.dsk";
            std::unique_ptr<Session>         owner       = std::make_unique<Session>();
            Session                        & session     = *owner;
            DxuiListView                     list;
            DiskLogPane                      pane (&list, [] (const DebugLogRequest &) {});
            DiskLogDelta                     delta;
            HRESULT                          hr          = S_OK;
            std::vector<std::wstring>        events;
            std::vector<DxuiListView::Cell>  cells;



            pane.Configure();

            session.logs.Start   (&session.controller);
            session.logs.SetOpen (DebugLogKind::Disk, true);

            Run (session.machine, 0, 20);
            session.logs.TakeDelta (delta);
            pane.Apply (delta);

            hr = session.machine.GetDiskStore().MountFromBytes (6, 0, path, DiskFormat::Dsk, std::vector<Byte> (kImageBytes, 0));
            AssertSucceeded (hr, L"MountFromBytes");

            session.logs.TakeDelta (delta);
            pane.Apply (delta);
            session.machine.GetDiskStore().NotifyMediaChanged();

            Run (session.machine, 20, 20);
            session.machine.GetDiskStore().Eject (6, 0);
            Run (session.machine, 40, 20);

            session.logs.TakeDelta (delta);
            pane.Apply (delta);
            pane.Refresh();

            for (size_t i = 0; i < pane.GetView().size(); i++)
            {
                pane.ProvideRow ((int) i, cells);

                if (cells[DiskLogPane::kEvent].text == L"Disk inserted" || cells[DiskLogPane::kEvent].text == L"Disk ejected")
                {
                    events.push_back (cells[DiskLogPane::kEvent].text + L" " + cells[DiskLogPane::kDetail].text);
                    Assert::IsTrue (cells[DiskLogPane::kDetail].elide == DxuiElide::PathHead, L"a narrow column has the file's name");
                }
            }

            Assert::AreEqual ((ptrdiff_t) 1, std::ranges::count (events, L"Disk inserted C:\\Disks\\Mounted.dsk"));
            Assert::AreEqual ((ptrdiff_t) 1, std::ranges::count (events, L"Disk ejected C:\\Disks\\Mounted.dsk"));
        }


        //  After a request for the rows before its oldest, the pane gets the
        //  rows of history rebuilt back from there, the events the machine
        //  reported then.
        TEST_METHOD (EarlierRowsAreRebuiltFromHistory)
        {
            Session                            session;
            PanelRecorder                      recorder (session.machine);
            uint64_t                           start    = 0;
            size_t                             tries    = 0;
            std::vector<DiskLogRow>            older;
            std::vector<PanelRecorder::Seen>   reported;
            DiskLogDelta                       delta;
            size_t                             i        = 0;



            session.machine.GetObserverWiring().AttachObservers ({ &recorder, nullptr }, ObserverSlot::Panel);

            Run (session.machine, 0, 200);

            start = session.machine.GetRunner().GetPosition();
            session.logs.Start (&session.controller);
            session.logs.SetOpen (DebugLogKind::Disk, true);

            Run (session.machine, 200, 30);
            session.WaitForKeyframes();

            session.logs.TakeDelta (delta);
            Assert::AreEqual (start, delta.heldFrom, L"the cache starts where the log started");
            Assert::IsFalse  (delta.isAtStart,       L"history starts earlier");

            session.logs.RequestEarlier (DebugLogKind::Disk);

            for (tries = 0; tries < 10 && older.empty(); tries++)
            {
                session.logs.TakeDelta (delta);
                session.queue.WaitAll();
                session.logs.Pump();

                older = delta.older;
            }

            session.logs.TakeDelta (delta);
            older.insert (older.end(), delta.older.begin(), delta.older.end());

            session.machine.GetObserverWiring().AttachObservers ({}, ObserverSlot::Panel);

            Assert::IsFalse (older.empty(), L"rows were rebuilt");

            std::ranges::copy_if (recorder.seen, std::back_inserter (reported), [&delta, start] (const PanelRecorder::Seen & seen)
            {
                return seen.position >= delta.heldFrom && seen.position < start;
            });

            std::erase_if (older, [] (const DiskLogRow & row) { return row.kind != DebugLogRowKind::Event; });

            Assert::AreEqual (reported.size(), older.size(), L"the events the machine reported then");

            for (i = 0; i < older.size(); i++)
            {
                Assert::AreEqual (reported[i].position, older[i].position);
                Assert::AreEqual (reported[i].cycle,    older[i].cycle);
            }
        }


        //  The sound log's pane gets rows rebuilt from history as the disk
        //  log's does, and the rebuild finishes.
        TEST_METHOD (EarlierSoundRowsAreRebuiltFromHistory)
        {
            Session     session;
            IoLogDelta  delta;
            size_t      tries    = 0;
            size_t      older    = 0;



            Run (session.machine, 0, 200);

            session.logs.Start (&session.controller);
            session.logs.SetOpen (DebugLogKind::Sound, true);

            Run (session.machine, 200, 30);
            session.WaitForKeyframes();

            session.logs.TakeDelta (DebugLogKind::Sound, delta);
            Assert::IsFalse (delta.isAtStart, L"history starts earlier");

            session.logs.RequestEarlier (DebugLogKind::Sound);

            for (tries = 0; tries < 10 && (older == 0 || delta.isRebuilding); tries++)
            {
                session.logs.TakeDelta (DebugLogKind::Sound, delta);
                session.queue.WaitAll();
                session.logs.Pump();

                older += delta.older.size();
            }

            Assert::IsTrue  (older > 0, L"rows were rebuilt");
            Assert::IsFalse (delta.isRebuilding, L"and the rebuild finished");
        }
    };
}
