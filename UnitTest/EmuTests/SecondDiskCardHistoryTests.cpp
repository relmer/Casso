#include "Pch.h"

#include "EmuTests/ReverseSessionRig.h"
#include "HResultAssert.h"
#include "resource.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Debugger/Reverse/IReverseStopTest.h"
#include "Machines/Apple2/Common/IDisk2EventSink.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Machines/Apple2/Common/BlankDiskBuilder.h"
#include "Shell/CpuCommandDispatcher.h"
#include "Shell/CpuManager.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SecondDiskCardHistoryTests
//
//  Disk changes on a second Disk II card, in slot 5, under reverse
//  execution: each is posted as the menus post it, journaled, and applied to
//  the machine. A rewind to before it and a replay across it end with the
//  live run's machine.
//
////////////////////////////////////////////////////////////////////////////////

namespace SecondDiskCardHistoryTests
{
    static constexpr int          kSecondSlot   = 5;
    static constexpr size_t       kNibPattern   = 29;
    static constexpr Byte         kHighBit      = 0x80;
    static constexpr uint64_t     kWarmupCycles = 60000;
    static constexpr uint64_t     kAfterCycles  = 60000;
    static constexpr const char * kpszImage     = "C:\\Disks\\second.nib";
    static constexpr const char * kpszWozImage  = "C:\\Disks\\second.woz";



    //  Counts of the disk changes a card's listener was called for.
    class MediaRecorder : public IDisk2EventSink
    {
    public:
        int  inserted = 0;
        int  ejected  = 0;

        void OnMotorCommandOn() override                                       {}
        void OnMotorEngaged() override                                         {}
        void OnMotorCommandOff() override                                      {}
        void OnMotorDisengaged() override                                      {}
        void OnHeadStep        (int, int) override                             {}
        void OnHeadBump        (int) override                                  {}
        void OnAddressMark     (int, int, int) override                        {}
        void OnDataMarkRead    (int, int, int, std::span<const Byte>) override {}
        void OnDataMarkWrite   (int, int, int, std::span<const Byte>) override {}
        void OnDriveSelect     (int) override                                  {}
        void OnDiskInserted    (int) override                                  { inserted++; }
        void OnDiskEjected     (int) override                                  { ejected++; }
    };





    //  A stop test that never stops, with a listener for each card's disk
    //  changes.
    class MediaStopTest : public IReverseStopTest
    {
    public:
        MediaRecorder  main;
        MediaRecorder  second;

        bool              ShouldStopBefore (MachineHost &, Word) override { return false; }
        bool              TakePendingStop  () override                    { return false; }
        IDisk2EventSink * GetDiskSink      (int bay) override             { return (bay == kSecondSlot) ? &second : &main; }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Session
    //
    //  The rig's loop on a //e with Disk II cards in slots 5 and 6, recording,
    //  with the disks' files in memory.
    //
    ////////////////////////////////////////////////////////////////////////////////

    struct Session
    {
        TestMachine        machine    { "Apple2e", TestMachine::Slots::AsShipped, AddSecondCard };
        ReverseController  controller { machine };
        std::vector<Byte>  wozFile;

        Session()
        {
            DiskImageStore  & store = machine.GetDiskStore();
            HRESULT           hr    = S_OK;



            ReverseSessionRig::Prepare (machine);

            hr = BlankDiskBuilder::Build (BlankDiskSpec(), BootPayload(), wozFile);
            AssertSucceeded (hr, L"Build");

            store.SetImageReader ([this] (const std::string & path, std::vector<Byte> & bytes)
            {
                bytes = (path == kpszWozImage) ? wozFile : MakeImage();
                return S_OK;
            });

            store.SetFlushSink ([this] (const std::string & path, const std::vector<Byte> & bytes)
            {
                wozFile = (path == kpszWozImage) ? bytes : wozFile;
                return S_OK;
            });

            store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });

            hr = controller.Start (ReverseSessionRig::MakeSettings (KeyframeSettings::kDefaultFrames));
            AssertSucceeded (hr, L"Start");
        }

        static void  AddSecondCard (MachineConfig & config, MachineBuildServices &)
        {
            SlotConfig  second;



            second.slot   = kSecondSlot;
            second.device = kpszDiskIiDevice;
            std::erase_if (config.slots, [] (const SlotConfig & slot) { return slot.slot == kSecondSlot; });
            config.slots.push_back (second);
        }

        static std::vector<Byte>  MakeImage()
        {
            std::vector<Byte>  bytes (NibbleImageCodec::kNibImageSize, 0);
            size_t             i     = 0;



            for (i = 0; i < bytes.size(); i++)
            {
                bytes[i] = static_cast<Byte> ((i * kNibPattern) | kHighBit);
            }

            return bytes;
        }

        Disk2Controller &  GetCard()
        {
            return *machine.GetStorage().FindDiskController (kSecondSlot);
        }

        bool  IsProtected()
        {
            const DiskImage  * image = machine.GetDiskStore().GetImage (kSecondSlot, 0);



            return image != nullptr && image->IsWriteProtected();
        }

        //  Journals a command and applies it, as the CPU thread does.
        void  Post (const EmulatorCommand & cmd)
        {
            InputRecord  input;
            DiskImage  * image = nullptr;
            HRESULT      hr    = S_OK;



            Assert::IsTrue (CpuCommandDispatcher::TryGetJournalInput (cmd, input, &machine.GetStorage()), L"the command is journaled");
            machine.GetHostInput().Record (input.kind, input.value, input.detail, input.payload);

            switch (cmd.id)
            {
                case IDM_FLOPPY35_INSERT:
                    hr = machine.GetDiskStore().Mount (kSecondSlot, input.value, input.payload);
                    break;

                case IDM_FLOPPY35_EJECT:
                    machine.GetDiskStore().Eject (kSecondSlot, input.value);
                    break;

                default:
                    image = machine.GetDiskStore().GetImage (kSecondSlot, input.value);
                    hr    = machine.GetDiskStore().GetFlusher().SetImageWriteProtect (kSecondSlot, input.value, !image->IsWriteProtected());
                    break;
            }

            AssertSucceeded (hr, L"the command");
            machine.GetStorage().ConnectDiskToController (kSecondSlot, input.value);
        }

        //  Runs, posts the command and runs on; then rewinds to before the
        //  command and replays to the end. The machine at each end is the live
        //  run's. Returns the position before the command.
        uint64_t  RunAcross (const EmulatorCommand & cmd)
        {
            HRESULT        hr           = S_OK;
            uint64_t       before       = 0;
            uint64_t       checksum     = 0;
            uint64_t       liveEnd      = 0;
            uint64_t       liveChecksum = 0;
            bool           wasProtected = false;
            bool           isProtected  = false;
            ReverseResult  result;



            machine.GetRunner().RunCycles (kWarmupCycles);
            before       = machine.GetRunner().GetPosition();
            checksum     = ReverseSessionRig::Checksum (machine);
            wasProtected = IsProtected();
            machine.GetRunner().StepOne();

            Post (cmd);

            machine.GetRunner().RunCycles (kAfterCycles);
            liveEnd      = machine.GetRunner().GetPosition();
            liveChecksum = ReverseSessionRig::Checksum (machine);
            isProtected  = IsProtected();

            hr = controller.GetSeeker().SeekToPosition (before, result);
            AssertSucceeded (hr, L"SeekToPosition before the command");
            Assert::AreEqual<uint64_t> (checksum, ReverseSessionRig::Checksum (machine), L"the machine before the command");
            Assert::AreEqual (wasProtected, IsProtected(), L"the disk's protection before the command");

            hr = controller.GetSeeker().SeekToPosition (liveEnd, result);
            AssertSucceeded (hr, L"SeekToPosition past the command");
            Assert::IsTrue (result.outcome == ReverseOutcome::Moved, L"the replay matched every keyframe");
            Assert::AreEqual<uint64_t> (liveChecksum, ReverseSessionRig::Checksum (machine), L"the machine after the command");
            Assert::AreEqual (isProtected, IsProtected(), L"the disk's protection after the command");

            return before;
        }

        //  Replays all of history, calling a listener for each card.
        void  ReplayAll (MediaStopTest & test)
        {
            ReverseResult  result;
            HRESULT        hr     = S_OK;



            hr = controller.GetSeeker().ReverseContinue (test, result);
            AssertSucceeded (hr, L"ReverseContinue");
            Assert::IsTrue (result.outcome == ReverseOutcome::AtHistoryStart, L"every stretch was replayed");
        }
    };





    TEST_CLASS (SecondDiskCardHistoryTests)
    {
    public:

        TEST_METHOD (AReplayAcrossAnInsertGivesTheLiveMachine)
        {
            Session        session;
            MediaStopTest  test;



            session.RunAcross ({ IDM_FLOPPY35_INSERT, std::string ("5 0 ") + kpszImage });
            Assert::IsTrue (session.machine.GetDiskStore().IsMounted (kSecondSlot, 0), L"the disk is in slot 5");
            Assert::IsTrue (session.GetCard().GetDrive (0).GetDisk() == session.machine.GetDiskStore().GetImage (kSecondSlot, 0), L"and its drive reads it");

            session.ReplayAll (test);
            Assert::AreEqual (1, test.second.inserted, L"the replay reports the insert to the second card's listener");
            Assert::AreEqual (0, test.main.inserted,   L"and not to the main card's");
        }


        TEST_METHOD (AReplayAcrossAnEjectGivesTheLiveMachine)
        {
            Session        session;
            MediaStopTest  test;



            session.Post ({ IDM_FLOPPY35_INSERT, std::string ("5 0 ") + kpszImage });
            session.RunAcross ({ IDM_FLOPPY35_EJECT, "5 0" });
            Assert::IsFalse (session.machine.GetDiskStore().IsMounted (kSecondSlot, 0));

            session.ReplayAll (test);
            Assert::AreEqual (1, test.second.ejected, L"the replay reports the eject to the second card's listener");
            Assert::AreEqual (0, test.main.ejected,   L"and not to the main card's");
        }


        //  A WOZ image is protected by the flag in its header, which is in
        //  the machine's history.
        TEST_METHOD (AReplayAcrossAWriteProtectChangeGivesTheLiveMachine)
        {
            Session  session;



            session.Post ({ IDM_FLOPPY35_INSERT, std::string ("5 0 ") + kpszWozImage });
            session.RunAcross ({ IDM_DISK_WP1, "5" });
            Assert::IsTrue (session.machine.GetDiskStore().GetImage (kSecondSlot, 0)->IsWriteProtected(), L"protected after the replay");
        }


        //  Running forward from the past over an insert calls the second
        //  card's listener, not the main card's.
        TEST_METHOD (RunningAcrossAnInsertReportsItToItsCard)
        {
            Session        session;
            MediaRecorder  main;
            MediaRecorder  second;
            ReverseResult  result;
            HRESULT        hr     = S_OK;
            uint64_t       before = session.RunAcross ({ IDM_FLOPPY35_INSERT, std::string ("5 0 ") + kpszImage });



            hr = session.controller.GetSeeker().SeekToPosition (before, result);
            AssertSucceeded (hr, L"SeekToPosition");

            session.machine.GetRefs().diskController->SetEventSink (ObserverSlot::Breakpoints, &main);
            session.GetCard().SetEventSink (ObserverSlot::Breakpoints, &second);

            session.machine.GetRunner().StepOne();
            session.machine.GetRunner().StepOne();

            session.machine.GetRefs().diskController->SetEventSink (ObserverSlot::Breakpoints, nullptr);
            session.GetCard().SetEventSink (ObserverSlot::Breakpoints, nullptr);

            Assert::AreEqual (1, second.inserted);
            Assert::AreEqual (0, main.inserted);
        }
    };
}
