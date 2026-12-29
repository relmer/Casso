#include "Pch.h"

#include "Apple3Tests/Apple3TestFixture.h"
#include "Core/TextEncoding.h"
#include "DebuggerTests/HandlerTestRig.h"
#include "Debugger/DebugSession.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Debugger/Events/Apple3IoLabels.h"
#include "Debugger/IDiagnosticsProvider.h"
#include "Debugger/MachineDebugTarget.h"
#include "EmuTests/TestMachine.h"
#include "Machines/Apple3/Apple3CharacterSet.h"
#include "Machines/Apple3/Apple3DiskController.h"
#include "Machines/Apple3/Apple3Sound.h"
#include "Machines/Apple3/Apple3System.h"
#include "Shell/MachineClockPanel.h"
#include "Ui/Debugger/ColorLegend.h"
#include "Ui/Debugger/DebuggerViewSnapshot.h"
#include "Ui/Debugger/DebuggerViewState.h"
#include "Ui/Debugger/DevicePanelViews.h"
#include "Ui/Debugger/Panes/MemoryMapBar.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3PanelTests
//
//  The Apple /// panels as a machine lists them, and the data the graphic
//  panels draw: the banked memory map, the character set, the DAC trace and
//  the four drive heads, and the labels of the Apple /// I/O addresses.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3PanelTests)
{
public:

    static DiagnosticsSnapshot Snapshot (const IDiagnosticsProvider & provider)
    {
        DiagnosticsSnapshot  snapshot;



        provider.GetDiagnostics (snapshot);
        return snapshot;
    }


    //  Every panel of the machine, open, by id and with its rows as text.
    static std::map<std::string, std::string> BuildOpenPanels (DebugSession & session)
    {
        auto                                snapshot = std::make_unique<DebuggerViewSnapshot>();   // heap: a snapshot overflows the frame (C6262)
        DevicePanelViews                    views;
        std::map<std::string, std::string>  panels;



        for (const IDiagnosticsProvider * provider : session.GetTarget().GetDiagnosticsProviders())
        {
            views.OpenPanel (provider->GetDiagnosticsId());
        }

        views.BuildPanels (session, *snapshot);

        for (const DiagnosticsSnapshot & panel : snapshot->diagnostics)
        {
            std::string  & text = panels[panel.id];

            for (const DiagnosticsGroup & group : panel.groups)
            {
                for (const DiagnosticsRow & row : group.rows)
                {
                    text += row.label + "=" + row.value + "\n";
                }
            }
        }

        return panels;
    }


    //  A running machine's panels are built once in every frame, so a panel
    //  updates within one frame when its next build has the device's new state.
    TEST_METHOD (EachPanel_HasTheDevicesNewStateInTheNextBuild)
    {
        static constexpr int64_t  kFixedTime     = 1000000000000;
        static constexpr DWORD    kFrameMs       = 1000 / 60;
        static constexpr Byte     kDdrValue      = 0x3C;
        static constexpr Byte     kDacLevel      = 0x15;
        static constexpr Byte     kMinute        = 0x42;
        static constexpr Word     kAciaCommand   = 0xC0F2;
        static constexpr Byte     kCommandValue  = 0x0B;
        static constexpr Word     kInternalOn    = 0xC0D4;

        TestMachine                         machine ("Apple3");
        MachineDebugTarget                  target  (machine);
        RecordingNotificationSink           sink;
        auto                                session  = std::make_unique<DebugSession> (target, sink, RunState::Paused);   // heap: the session overflows the frame (C6262)
        Apple3System                      & system   = *machine.GetApple3();
        MemoryBus                         & bus      = machine.GetMemoryBus();
        std::map<std::string, std::string>  before;
        std::map<std::string, std::string>  after;

        const std::map<std::string, std::function<void()>>  changes =
        {
            { "apple3.memory",   [&] { system.GetMmu().SetBank ((Byte) (system.GetMmu().GetBank() ^ 1)); } },
            { "apple3.via.d",    [&] { system.GetVias().GetD().WriteRegister (Via6522::kRegDdrb, kDdrValue); } },
            { "apple3.via.e",    [&] { system.GetVias().GetE().WriteRegister (Via6522::kRegDdrb, kDdrValue); } },
            { "apple3.video",    [&] { system.GetVideo().SetInterlace (!system.GetVideo().IsInterlaced()); } },
            { "apple3.charset",  [&] { system.GetCharacterSet().SetDownloadEnabled (!system.GetCharacterSet().IsDownloadEnabled()); } },
            { "apple3.keyboard", [&] { system.GetKeyboard().PressStroke ({ 'A', false, false, true }); } },
            { "apple3.disk",     [&] { bus.ReadByte ((Word) (kInternalOn + (system.GetDiskController().IsInternalSelected() ? 1 : 0))); } },
            { "apple3.sound",    [&] { system.GetSound().SetDacPort (kDacLevel); } },
            { "apple3.clock",    [&] { system.GetClock().Write (Mm58167::kFirstLatch + Mm58167::kMinutes, kMinute); } },
            { "apple3.serial",   [&] { bus.WriteByte (kAciaCommand, kCommandValue); } },
            { "apple3.joystick", [&] { system.GetAnalogInputs().SetButton (0, true); } },
            { "apple3.slots",    [&] { system.GetSlots().SetInterrupt (1, true); } },
        };



        system.GetClock().SetTimeSource ([] { return kFixedTime; });
        machine.PowerCycle();

        Assert::IsTrue (DebuggerViewState::kBuildIntervalMs <= kFrameMs, L"a build is due within a frame");

        for (const auto & [id, change] : changes)
        {
            before = BuildOpenPanels (*session);
            Assert::IsTrue (before == BuildOpenPanels (*session), L"no change, no difference");

            change();
            after = BuildOpenPanels (*session);

            Assert::IsTrue (after.contains (id),       TextEncoding::NarrowToWide (id).c_str());
            Assert::IsTrue (before[id] != after[id],   TextEncoding::NarrowToWide (id).c_str());
        }
    }


    //  The host time to build every panel for one frame, logged.
    TEST_METHOD (BuildingEveryPanel_CostIsLogged)
    {
        static constexpr int       kBuilds      = 60;
        static constexpr uint64_t  kFrameTicks  = 33333;
        static constexpr double    kFrameMs     = 1000.0 / 60.0;

        TestMachine                machine ("Apple3");
        MachineDebugTarget         target  (machine);
        RecordingNotificationSink  sink;
        auto                       session = std::make_unique<DebugSession> (target, sink, RunState::Paused);   // heap: the session overflows the frame (C6262)
        double                     total   = 0.0;
        double                     worst   = 0.0;



        machine.PowerCycle();

        for (int i = 0; i < kBuilds; i++)
        {
            std::chrono::steady_clock::time_point  start;
            double                                 elapsed = 0.0;



            machine.GetRunner().RunCycles (kFrameTicks);

            start = std::chrono::steady_clock::now();
            (void) BuildOpenPanels (*session);
            elapsed = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count();

            total += elapsed;
            worst  = std::max (worst, elapsed);
        }

        Logger::WriteMessage (std::format ("every panel of an Apple ///: mean {:.3f} ms, worst {:.3f} ms, {:.2f}% of a frame\n",
                                           total / kBuilds, worst, 100.0 * total / kBuilds / kFrameMs).c_str());

        Assert::IsTrue (total / kBuilds < kFrameMs, L"the panels are built within a frame");
    }


    TEST_METHOD (EachPanelId_HasAProviderWithGroups)
    {
        auto                                       bus       = std::make_unique<MemoryBus>();   // heap: the page tables overflow the frame (C6262)
        auto                                       system    = std::make_unique<Apple3System> (*bus);
        std::vector<const IDiagnosticsProvider *>  providers;
        const std::vector<std::string>             panelIds  =
        {
            "apple3.memory", "apple3.via.d", "apple3.via.e", "apple3.video", "apple3.charset", "apple3.keyboard",
            "apple3.disk",   "apple3.sound", "apple3.clock", "apple3.serial", "apple3.joystick", "apple3.slots",
        };



        system->GetDiagnosticsProviders (providers);

        for (const std::string & id : panelIds)
        {
            const IDiagnosticsProvider * found = nullptr;

            for (const IDiagnosticsProvider * provider : providers)
            {
                found = (provider->GetDiagnosticsId() == id) ? provider : found;
            }

            Assert::IsNotNull (found, TextEncoding::NarrowToWide (id).c_str());
            Assert::IsFalse (found->GetDiagnosticsTitle().empty(), TextEncoding::NarrowToWide (id).c_str());
            Assert::IsFalse (Snapshot (*found).groups.empty(), TextEncoding::NarrowToWide (id).c_str());
        }
    }


    TEST_METHOD (AnApple2Machine_ListsNoApple3Panel)
    {
        TestMachine  machine ("Apple2e");



        for (const IDiagnosticsProvider * provider : machine.GetClockPanel().GetProviders())
        {
            Assert::IsTrue (provider->GetDiagnosticsId().rfind ("apple3.", 0) != 0, L"no Apple /// panel on an Apple II");
        }
    }


    TEST_METHOD (MemoryMap_ListsBanksIoAndProtectedRam)
    {
        Apple3TestFixture             f;
        DiagnosticsSnapshot           snapshot;
        const DiagnosticsMemoryMap  * map      = nullptr;



        f.mmu.SetEnvironment (0x7C);
        f.mmu.SetBank        (0);

        snapshot = Snapshot (f.mmu);
        map      = std::get_if<DiagnosticsMemoryMap> (&snapshot.visual);

        Assert::IsNotNull (map);
        Assert::IsTrue (map->isBanked);
        Assert::IsTrue (map->pages[0xC0].read == MemorySource::Io,  L"$C000 is I/O");
        Assert::IsTrue (map->pages[0xFF].read == MemorySource::SystemBank, L"$FF00 is the system bank with the ROM not selected");
        Assert::AreEqual ((int) MemorySource::Bank, (int) map->pages[0x40].read, L"$4000 is a numbered bank");
        Assert::AreEqual ((Byte) 0, map->pages[0x40].readBank);
        Assert::IsTrue (map->pages[0x01].read == MemorySource::SystemBank, L"$0100 is the system bank");
        Assert::IsTrue (map->pages[0xD0].write == MemorySource::ProtectedRam, L"$D000 writes are ignored");
    }


    TEST_METHOD (CharacterSet_PublishesAllGlyphs)
    {
        Apple3CharacterSet               characters;
        DiagnosticsSnapshot              snapshot   = Snapshot (characters);
        const DiagnosticsCharacterSet  * set        = std::get_if<DiagnosticsCharacterSet> (&snapshot.visual);



        Assert::IsNotNull (set);
        Assert::AreEqual<size_t> (DiagnosticsCharacterSet::kGlyphCount * DiagnosticsCharacterSet::kRowCount, set->rows.size());
    }


    TEST_METHOD (DacTrace_RecordsLevelChangesOnly)
    {
        Apple3Sound                 sound;
        uint64_t                    ticks  = 0;
        DiagnosticsSnapshot         snapshot;
        const DiagnosticsDacTrace * trace  = nullptr;



        sound.SetTickSource (&ticks, 1000000.0);
        sound.SetDacPort    (0x10);
        sound.SetDacPort    (0x10);
        sound.SetDacPort    (0x20);

        snapshot = Snapshot (sound);
        trace    = std::get_if<DiagnosticsDacTrace> (&snapshot.visual);

        Assert::IsNotNull (trace);
        Assert::AreEqual ((Byte) 0x20, trace->value);
        Assert::AreEqual<size_t> (2, trace->recent.size());
        Assert::AreEqual ((Byte) 0x10, trace->recent.front());
    }


    TEST_METHOD (DiskPanel_PublishesFourDriveHeads)
    {
        auto                         bus      = std::make_unique<MemoryBus>();   // heap: the page tables overflow the frame (C6262)
        auto                         system   = std::make_unique<Apple3System> (*bus);
        DiagnosticsSnapshot          snapshot = Snapshot (system->GetDiskController());
        const DiagnosticsDiskHead  * head     = std::get_if<DiagnosticsDiskHead> (&snapshot.visual);



        Assert::IsNotNull (head);
        Assert::AreEqual (4, head->driveCount);
        Assert::AreEqual<size_t> (4, head->quarterTracks.size());
    }


    TEST_METHOD (IoLabels_NameTheApple3Functions)
    {
        Assert::AreEqual (std::string ("Keyboard KA port"),       Apple3IoLabels::GetLabel (0xC000));
        Assert::AreEqual (std::string ("Keyboard KB port"),       Apple3IoLabels::GetLabel (0xC008));
        Assert::AreEqual (std::string ("Clear keyboard strobe"),  Apple3IoLabels::GetLabel (0xC010));
        Assert::AreEqual (std::string ("Speaker toggle"),         Apple3IoLabels::GetLabel (0xC030));
        Assert::AreEqual (std::string ("Joystick port A switch 0"), Apple3IoLabels::GetLabel (0xC061));
        Assert::AreEqual (std::string ("A/D timeout"),            Apple3IoLabels::GetLabel (0xC066));
        Assert::AreEqual (std::string ("Internal drive motor select"), Apple3IoLabels::GetLabel (0xC0D4));
        Assert::AreEqual (std::string ("Disk motors on"),         Apple3IoLabels::GetLabel (0xC0E9));
        Assert::AreEqual (std::string ("6551 status"),            Apple3IoLabels::GetLabel (0xC0F1));
        Assert::AreEqual (std::string ("D VIA port B: zero page register"), Apple3IoLabels::GetLabel (0xFFD0));
        Assert::AreEqual (std::string ("E VIA port A: bank register"),      Apple3IoLabels::GetLabel (0xFFE1));
        Assert::IsTrue   (Apple3IoLabels::GetLabel (0x1234).empty());
    }


    TEST_METHOD (Legend_ListsTheBankedMapEntries)
    {
        Assert::IsFalse (ColorLegend::GetEntriesFor (ColorLegend::Pane::BankedMemoryMap).empty());
    }
};
