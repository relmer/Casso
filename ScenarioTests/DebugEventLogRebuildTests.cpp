#include "Pch.h"

#include "EventCacheRebuild.h"
#include "GuestSession.h"
#include "HResultAssert.h"
#include "MachineIdle.h"
#include "TestMachine.h"
#include "Debugger/DeviceEventText.h"
#include "Debugger/Events/DebugEventHistory.h"
#include "Debugger/Events/MachineEventFeed.h"
#include "Debugger/Reverse/ReverseController.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Common/BlankDiskBuilder.h"
#include "Shell/DebugEventLogs.h"
#include "Shell/ScratchEventReplayer.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebugEventLogRebuildTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DebugEventLogRebuildTests
    //
    //  A DOS 3.3 boot on the real master, with the Disk II log cached from
    //  the start: the same log rebuilt from history, every stretch of it, has
    //  the same events, in the same order, at the same positions and cycles,
    //  with the same sector bytes.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DebugEventLogRebuildTests)
    {
    public:

        static bool  IsSameEntry (const DebugEventEntry<Disk2Event> & a, const DebugEventEntry<Disk2Event> & b)
        {
            bool  isSameData = (a.data == nullptr) == (b.data == nullptr);



            if (isSameData && a.data != nullptr)
            {
                isSameData = *a.data == *b.data;
            }

            return a.kind     == b.kind     &&
                   a.position == b.position &&
                   a.cycle    == b.cycle    &&
                   memcmp (&a.event, &b.event, sizeof (Disk2Event)) == 0 &&
                   isSameData;
        }


        TEST_METHOD (ADos33BootsLogRebuiltFromHistoryMatchesTheLiveLog)
        {
            TestMachine                                       machine    ("Apple2eEnhanced");
            ReverseController                                 controller (machine);
            std::unique_ptr<DebugEventLogs>                   logsOwner  = std::make_unique<DebugEventLogs> (machine);
            DebugEventLogs                                  & logs       = *logsOwner;
            const DebugEventCache<Disk2Event>               & cache      = logs.GetDiskCache();
            DebugEventHistory                                 history    (machine);
            ScratchEventReplayer<Disk2Event>                  replayer   (std::make_unique<DiskEventProbe>());
            std::vector<DebugEventBounds>                     stretches;
            std::vector<DebugEventStretchResult<Disk2Event>>  results;
            std::vector<DebugEventEntry<Disk2Event>>          live;
            std::vector<std::string>                          rows;
            DebugEventJob                                     job;
            HRESULT                                           hr         = S_OK;
            uint64_t                                          end        = 0;
            size_t                                            compared   = 0;
            size_t                                            sectors    = 0;
            size_t                                            i          = 0;
            bool                                              isAtPrompt = false;



            //  History and the log start with the disk in the drive, so every
            //  stretch has its keyframe taken with the disk the boot reads.
            machine.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });
            GuestSession::Mount (machine, GuestSession::RequireDos33Master());

            hr = controller.Start (ReverseSettings());
            AssertSucceeded (hr, L"Start");

            logs.Start (&controller);

            MachineIdle::RunUntilIdle (machine, GuestSession::kBootCycles);

            isAtPrompt = GuestSession::TryPageToPrompt (machine, rows);
            Assert::IsTrue (isAtPrompt, L"DOS booted to its prompt");

            hr = controller.GetKeyframes().WaitForPending();
            AssertSucceeded (hr, L"WaitForPending");

            history.Attach (&controller.GetKeyframes());
            history.GetStretches (stretches);

            Assert::IsTrue   (stretches.size() > 10, L"the boot left history to rebuild");
            Assert::IsFalse  (cache.HasDropped(), L"the live log has the whole boot");
            Assert::AreEqual (stretches.front().startPosition, cache.GetCoveredFrom(), L"the live log and history start together");

            end = stretches.back().endPosition;

            std::ranges::reverse (stretches);

            hr = history.BuildJob (stretches, job);
            AssertSucceeded (hr, L"BuildJob");

            replayer.SetMachine (machine.GetConfig(), machine.GetCurrentMachineName());

            hr = replayer.Rebuild (job, results);
            AssertSucceeded (hr, L"Rebuild");
            Assert::AreEqual (stretches.size(), results.size(), L"every stretch rebuilt");

            for (const DebugEventStretchResult<Disk2Event> & result : results)
            {
                Assert::IsFalse (result.isUnavailable, std::format (L"the stretch from {} replays", result.startPosition).c_str());

                live.clear();
                cache.CopySpan (result.startPosition, result.endPosition, live);

                Assert::AreEqual (live.size(), result.entries.size(), std::format (L"the events of the stretch from {}", result.startPosition).c_str());

                for (i = 0; i < live.size(); i++)
                {
                    Assert::IsTrue (IsSameEntry (live[i], result.entries[i]), std::format (L"event {} of the stretch from {}", i, result.startPosition).c_str());

                    sectors += (live[i].event.type == Disk2EventType::DataRead) ? 1 : 0;
                }

                compared += live.size();
            }

            logs.Stop();

            Logger::WriteMessage (std::format ("{} stretches, {} events compared, {} of them sector reads; {} events live\n",
                                               results.size(), compared, sectors, cache.GetCount()).c_str());

            live.clear();
            cache.CopySpan (cache.GetCoveredFrom(), end, live);

            Assert::AreEqual (live.size(), compared, L"every live event up to the last keyframe is in a rebuilt stretch");
            Assert::AreEqual ((size_t) 98, sectors, L"each sector the boot requested, and none passed over");
        }


        //  Types a line with each step on the runner, so the steps are in
        //  history. KeystrokeInjector steps the CPU directly.
        static void  TypeLine (TestMachine & machine, const std::string & line)
        {
            constexpr uint64_t  kSlice = 1'000;
            constexpr uint64_t  kLimit = 2'000'000;
            uint64_t            spent  = 0;



            for (char ch : line + "\r")
            {
                machine.GetRefs().keyboard->PressKey (static_cast<Byte> (ch));

                for (spent = 0; spent < kLimit && !machine.GetRefs().keyboard->IsStrobeClear(); spent += kSlice)
                {
                    machine.GetRunner().RunCycles (kSlice);
                }

                Assert::IsTrue (machine.GetRefs().keyboard->IsStrobeClear(), L"the guest reads each key");
            }

            MachineIdle::RunUntilIdle (machine, GuestSession::kBootCycles);
        }


        static void  MountDisk (TestMachine & machine, const std::vector<Byte> & disk, DiskFormat format)
        {
            constexpr int  kSlot = 6;
            HRESULT        hr    = S_OK;



            machine.PowerCycle();

            hr = machine.GetDiskStore().MountFromBytes (kSlot, 0, (format == DiskFormat::Woz) ? "disk.woz" : "disk.dsk", format, disk);
            AssertSucceeded (hr, L"MountFromBytes");

            machine.GetRefs().diskController->SetExternalDisk (0, machine.GetDiskStore().GetImage (kSlot, 0));
            GuestSession::StartFromPowerOn (machine);
        }


        //  A ProDOS disk that boots to BASIC's prompt.
        static std::vector<Byte>  MakeProDosDisk()
        {
            BlankDiskSpec      spec;
            BootPayload        payload;
            std::vector<Byte>  disk;
            HRESULT            hr      = S_OK;



            payload.proDosUsersDisk = GuestSession::RequireProDosUsersDisk();
            spec.contents           = BlankDiskContents::ProDos;
            spec.bootable           = true;

            hr = BlankDiskBuilder::Build (spec, payload, disk);
            AssertSucceeded (hr, L"a bootable ProDOS disk");

            return disk;
        }


        //  Boots a disk with the DOS log on, types a command, and returns the
        //  log's text, once it matches a rebuild from history.
        static std::string  GetDosLogText (const std::vector<Byte> & disk, DiskFormat format, const char * command)
        {
            TestMachine                            machine    ("Apple2eEnhanced");
            ReverseController                      controller (machine);
            std::unique_ptr<DebugEventLogs>        logs       = std::make_unique<DebugEventLogs> (machine);
            std::vector<DebugEventEntry<IoEvent>>  entries;
            std::vector<std::string>               rows;
            std::string                            text;
            size_t                                 count      = 0;
            HRESULT                                hr         = S_OK;



            machine.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });
            MountDisk (machine, disk, format);

            hr = controller.Start (ReverseSettings());
            AssertSucceeded (hr, L"Start");

            logs->Start (&controller);

            MachineIdle::RunUntilIdle (machine, GuestSession::kBootCycles);
            Assert::IsTrue (GuestSession::TryPageToPrompt (machine, rows), L"the disk boots to a prompt");

            TypeLine (machine, command);

            hr = controller.GetKeyframes().WaitForPending();
            AssertSucceeded (hr, L"WaitForPending");

            EventCacheRebuild::AssertMatches<IoEvent> (machine, controller, logs->GetIoCache (IoLogKind::Dos), std::make_unique<IoEventProbe> (IoLogKind::Dos), count);

            logs->GetIoCache (IoLogKind::Dos).CopySpan (0, UINT64_MAX, entries);

            for (const DebugEventEntry<IoEvent> & entry : entries)
            {
                std::span<const Byte>  bytes;



                if (entry.data != nullptr)
                {
                    bytes = *entry.data;
                }

                text += DeviceEventText::GetSource (entry.event) + ": " + IoEventLog::FormatEvent (entry.event, bytes) + "\n";
            }

            logs->Stop();
            Logger::WriteMessage (text.c_str());

            return text;
        }


        TEST_METHOD (Dos33sCallsAreInTheDosLog)
        {
            std::string  text = GetDosLogText (GuestSession::RequireDos33Master(), DiskFormat::Dsk, "RUN NOSUCHFILE");



            Assert::IsTrue (text.find ("DOS 3.3: OPEN HELLO, drive 1\n")              != std::string::npos, L"DOS runs its greeting program");
            Assert::IsTrue (text.find ("RWTS: Read track 17, sector 0, drive 1\n")     != std::string::npos, L"and reads the disk's table of contents");
            Assert::IsTrue (text.find ("DOS 3.3: OPEN NOSUCHFILE, drive 1\n")         != std::string::npos, L"the command's file");
            Assert::IsTrue (text.find ("DOS 3.3: OPEN failed: $06, file not found\n") != std::string::npos, L"and its error");
        }


        TEST_METHOD (ProDossCallsAreInTheDosLog)
        {
            std::string  text = GetDosLogText (MakeProDosDisk(), DiskFormat::Woz, "CAT /NOSUCHDISK");



            Assert::IsTrue (text.find ("ProDOS: OPEN ")                                    != std::string::npos, L"ProDOS opens its startup program");
            Assert::IsTrue (text.find ("ProDOS: READ file 1, ")                            != std::string::npos, L"and reads it");
            Assert::IsTrue (text.find ("ProDOS: GET_FILE_INFO /NOSUCHDISK\n")             != std::string::npos, L"the command's volume");
            Assert::IsTrue (text.find ("ProDOS: GET_FILE_INFO failed: $45, volume not found\n") != std::string::npos, L"and its error");
        }
    };
}
