#include "Pch.h"

#include "Apple3Guest.h"

#include "EmuTests/TestMachine.h"
#include "Core/MachineConfig.h"
#include "Core/TextEncoding.h"
#include "Debugger/DebugSession.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/IDebugNotificationSink.h"
#include "Debugger/MachineDebugTarget.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DiskBreakpointTests
//
//  Disk breakpoints on an Apple /// running Business BASIC, with a disk in
//  each external drive. Each breakpoint counts its hits without a stop, and
//  only the drive a command accesses has hits. SOS's stock drivers are for
//  three drives, so drive 4 is in the unit tests.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3DiskBreakpointTests)
{
public:

    using Guest = Apple3Guest;

    static constexpr int  kMemoryK        = 128;
    static constexpr int  kExternalDrives = 3;


    static void Configure (MachineConfig & config)
    {
        config.memoryK        = kMemoryK;
        config.externalDrives = kExternalDrives;
    }


    struct Rig
    {
        TestMachine                machine  { "Apple3", TestMachine::Video::Timed, Configure };
        MachineDebugTarget         target   { machine };
        NullDebugNotificationSink  sink;
        DebugSession               session  { target, sink, RunState::FreeRunning };
        BreakpointHandlers         handlers;

        Rig()
        {
            session.AddHandler (&handlers);
            machine.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });

            Guest::LoadBoot   (machine, Guest::MakeBoot (Configure, Guest::MakeBasicWithNoStartup(), "\n)"));
            Guest::MountBytes (machine, Guest::kDrive2, "two.dsk",   DiskFormat::Dsk, Guest::MakeBlankVolume ("TWO"));
            Guest::MountBytes (machine, Guest::kDrive3, "three.dsk", DiskFormat::Dsk, Guest::MakeBlankVolume ("THREE"));
        }

        //  Sets a breakpoint that counts its hits and doesn't stop.
        void Count (const std::string & line)
        {
            size_t  index = session.GetBreakpoints().GetAll().size();
            Reply   reply = session.ExecuteLine (line);



            Assert::IsTrue (reply.status == CommandStatus::Ok, TextEncoding::Utf8ToWide (line + ": " + reply.error.detail).c_str());
            session.GetBreakpoints().TrySetFlags (session.GetBreakpoints().GetAll().at (index).id, false, false);
            session.OnStopConditionsChanged();
        }

        uint32_t GetHits (size_t index)
        {
            return (uint32_t) session.GetBreakpoints().GetAll().at (index).hits;
        }
    };


    TEST_METHOD (EachDrivesReadsAndWritesAreItsBreakpoints)
    {
        static constexpr const char *  kKinds[]  = { "BLOCK 2", "ADDRESS", "MOTOR ON", "SELECT", "HEAD", "WRITE", "WRITE * *" };
        static constexpr size_t        kKindCount = std::size (kKinds);
        static constexpr size_t        kReadKinds = 4;
        static constexpr size_t        kDrive2    = kKindCount;
        static constexpr size_t        kDrive3    = 2 * kKindCount;
        static constexpr size_t        kDrive4    = 3 * kKindCount;

        auto  rig = std::make_unique<Rig>();



        for (int drive = 1; drive <= 1 + kExternalDrives; drive++)
        {
            for (const char * kind : kKinds)
            {
                rig->Count (std::format ("BPDISK D{} {}", drive, kind));
            }
        }

        Guest::RunCommand (rig->machine, "10 PRINT 1");
        Guest::RunCommand (rig->machine, "CATALOG .D2");

        for (size_t kind = 0; kind < kKindCount; kind++)
        {
            std::wstring  title = TextEncoding::Utf8ToWide (kKinds[kind]);



            Assert::AreEqual (kind < kReadKinds, rig->GetHits (kDrive2 + kind) > 0, (title + L" on drive 2").c_str());
            Assert::AreEqual (0u, rig->GetHits (kDrive3 + kind), (title + L" on drive 3").c_str());
        }

        //  The first file is on track 0 with the catalog, and the second
        //  isn't.
        Guest::RunCommand (rig->machine, "SAVE .D3/ONE");
        Guest::RunCommand (rig->machine, "SAVE .D3/TWO");

        for (size_t kind = 0; kind < kKindCount; kind++)
        {
            std::wstring  title = TextEncoding::Utf8ToWide (kKinds[kind]);



            Assert::IsTrue   (rig->GetHits (kDrive3 + kind) > 0, (title + L" on drive 3").c_str());
            Assert::AreEqual (0u, rig->GetHits (kDrive4 + kind), (title + L" on drive 4").c_str());
        }

        Assert::AreEqual (0u, rig->GetHits (kDrive2 + kKindCount - 1), L"nothing is written to drive 2");
    }


    //  The disk manager's signals for a disk that comes or goes while the
    //  machine runs, for drives an Apple II's card doesn't have.
    TEST_METHOD (InsertAndEjectAreTheirDrives)
    {
        static constexpr uint32_t  kRunCycles = 1000;

        auto           rig     = std::make_unique<Rig>();
        Disk2Signals & signals = rig->machine.GetRefs().diskController->GetSignals();



        rig->Count ("BPDISK D3 EJECT");
        rig->Count ("BPDISK D4 INSERT");
        rig->Count ("BPDISK D1 EJECT");
        rig->Count ("BPDISK D2 INSERT");

        rig->machine.GetRunner().RunCycles (kRunCycles);
        signals.OnDiskEjected  (Guest::kDrive3);
        signals.OnDiskInserted (Guest::kDrive4);
        rig->machine.GetRunner().RunCycles (kRunCycles);

        Assert::AreEqual (1u, rig->GetHits (0), L"drive 3's eject");
        Assert::AreEqual (1u, rig->GetHits (1), L"drive 4's insert");
        Assert::AreEqual (0u, rig->GetHits (2), L"drive 1");
        Assert::AreEqual (0u, rig->GetHits (3), L"drive 2");
    }
};
