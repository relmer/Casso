#include "Pch.h"

#include "Apple3TestFixture.h"
#include "Core/TextEncoding.h"
#include "Debugger/DeviceEventText.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Debugger/Events/ICommEventSink.h"
#include "Debugger/IDiagnosticsProvider.h"
#include "EmuTests/TestMachine.h"
#include "Machines/Apple3/Apple3AnalogInputs.h"
#include "Machines/Apple3/Apple3CharacterSet.h"
#include "Machines/Apple3/Apple3DiskController.h"
#include "Machines/Apple3/Apple3Keyboard.h"
#include "Machines/Apple3/Apple3ProFileCard.h"
#include "Machines/Apple3/Apple3Slots.h"
#include "Machines/Apple3/Apple3Sound.h"
#include "Machines/Apple3/Apple3System.h"
#include "Machines/Apple3/Apple3SystemVias.h"
#include "Machines/Apple3/Apple3TimeBase.h"
#include "Machines/Apple3/Apple3Video.h"
#include "Devices/BlockDevice/HardDiskStatus.h"
#include "Devices/BlockDevice/IBlockDeviceEventSink.h"
#include "Devices/Mm58167.h"
#include "Shell/MachineClockPanel.h"
#include "Shell/MachineStorage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DiagnosticsTests
//
//  What each Apple /// device publishes for its debugger panel: the panel's
//  id and title, and the rows and bit decodes for a known state. A panel
//  reads state without changing it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3DiagnosticsTests)
{
public:

    static inline const DiagnosticsRow  kMissing;


    static DiagnosticsSnapshot Snapshot (const IDiagnosticsProvider & provider)
    {
        DiagnosticsSnapshot  snapshot;



        provider.GetDiagnostics (snapshot);
        return snapshot;
    }


    //  The first row with this label in any group. A row the provider does
    //  not publish fails the test here instead of reading an empty one.
    static const DiagnosticsRow & FindRow (const DiagnosticsSnapshot & snapshot, const std::string & label)
    {
        for (const DiagnosticsGroup & group : snapshot.groups)
        {
            for (const DiagnosticsRow & row : group.rows)
            {
                if (row.label == label)
                {
                    return row;
                }
            }
        }

        Assert::Fail ((L"no row " + TextEncoding::NarrowToWide (label)).c_str());
        return kMissing;
    }


    static bool IsBitSet (const DiagnosticsRow & row, const std::string & name)
    {
        for (const DiagnosticsBit & bit : row.bits)
        {
            if (bit.name == name)
            {
                return bit.set;
            }
        }

        Assert::Fail ((L"no bit " + TextEncoding::NarrowToWide (name)).c_str());
        return false;
    }


    static void ExpectValue (const DiagnosticsSnapshot & snapshot, const std::string & label, const std::string & value)
    {
        Assert::AreEqual (value, FindRow (snapshot, label).value, TextEncoding::NarrowToWide (label).c_str());
    }


    static void ExpectIdentity (const IDiagnosticsProvider & provider, const std::string & id, const std::string & title)
    {
        Assert::AreEqual (id,    provider.GetDiagnosticsId());
        Assert::AreEqual (title, provider.GetDiagnosticsTitle());
    }


    //  The two system VIAs wired to a memory map, as the system has them.
    struct ViaFixture : Apple3TestFixture
    {
        Apple3SystemVias  systemVias;

        ViaFixture()
            : systemVias (mmu)
        {
            mmu.AttachVias (&systemVias);
        }
    };


    TEST_METHOD (Memory_RegistersAndMappingForAnIoMap)
    {
        Apple3TestFixture    f;
        DiagnosticsSnapshot  snapshot;



        f.mmu.SetEnvironment (0x74);
        f.mmu.SetBank        (1);
        f.mmu.SetZeroPage    (0x18);

        ExpectIdentity (f.mmu, "apple3.memory", "Memory and banking");

        snapshot = Snapshot (f.mmu);

        ExpectValue (snapshot, "Environment", "$74");
        Assert::IsTrue  (IsBitSet (FindRow (snapshot, "Environment"), "I/O on"));
        Assert::IsTrue  (IsBitSet (FindRow (snapshot, "Environment"), "Primary stack"));
        Assert::IsFalse (IsBitSet (FindRow (snapshot, "Environment"), "ROM select 1"));
        ExpectValue (snapshot, "Bank",       "$01");
        ExpectValue (snapshot, "Zero page",  "$18");
        ExpectValue (snapshot, "Stack page", "$01");
        ExpectValue (snapshot, "Apple II emulation", "off");

        ExpectValue (snapshot, "$0000-$1FFF", "system");
        ExpectValue (snapshot, "$2000-$9FFF", "bank 1");
        ExpectValue (snapshot, "$A000-$BFFF", "system");
        ExpectValue (snapshot, "$C000-$C4FF", "I/O");
        ExpectValue (snapshot, "$C500-$C7FF", "system");
        ExpectValue (snapshot, "$C800-$CFFF", "I/O");
        ExpectValue (snapshot, "$D000-$FEFF", "system");
        ExpectValue (snapshot, "$FF00-$FFFF", "system and VIAs");
    }


    TEST_METHOD (Memory_RomAndWriteProtectAndAbsentBankAndAlternateStack)
    {
        Apple3TestFixture    f;
        DiagnosticsSnapshot  snapshot;



        f.mmu.SetEnvironment (0x39);
        f.mmu.SetBank        (7);
        f.mmu.SetZeroPage    (0x18);

        snapshot = Snapshot (f.mmu);

        ExpectValue (snapshot, "Stack page", "$19");
        ExpectValue (snapshot, "$2000-$9FFF", "none");
        ExpectValue (snapshot, "$C000-$EFFF", "system (write-protected)");
        ExpectValue (snapshot, "$F000-$FEFF", "ROM (write-protected)");
        ExpectValue (snapshot, "$FF00-$FFFF", "ROM and VIAs (write-protected)");
    }


    TEST_METHOD (Memory_LockoutRowFollowsTheMap)
    {
        Apple3TestFixture  f;



        f.mmu.SetLockout (true);

        ExpectValue (Snapshot (f.mmu), "Apple II emulation", "on");
    }


    //  In Apple II emulation the pages are an Apple II's, with the ROM the
    //  emulation disk loaded as ROM once it is write protected.
    TEST_METHOD (Memory_LockoutMapsAnApple2)
    {
        static constexpr size_t  kRomPage = 0xD0;
        Apple3TestFixture        f;
        DiagnosticsSnapshot      snapshot;
        DiagnosticsMemoryMap     map;



        f.mmu.SetEnvironment (0xFC);
        f.mmu.SetBank        (1);
        f.mmu.SetZeroPage    (0x00);
        f.mmu.SetLockout     (true);

        snapshot = Snapshot (f.mmu);
        map      = std::get<DiagnosticsMemoryMap> (snapshot.visual);

        ExpectValue (snapshot, "$0000-$BFFF", "Main RAM");
        ExpectValue (snapshot, "$C000-$C0FF", "I/O");
        ExpectValue (snapshot, "$C100-$CFFF", "Slot ROM");
        ExpectValue (snapshot, "$D000-$FFFF", "ROM");
        Assert::IsFalse  (map.isBanked);
        Assert::AreEqual ((int) MemorySource::Rom,  (int) map.pages[kRomPage].read);
        Assert::AreEqual ((int) MemorySource::None, (int) map.pages[kRomPage].write);

        f.mmu.SetEnvironment (0xF4);
        ExpectValue (Snapshot (f.mmu), "$D000-$FFFF", "Main RAM");

        f.mmu.SetLockout (false);
        Assert::IsTrue (std::get<DiagnosticsMemoryMap> (Snapshot (f.mmu).visual).isBanked);
    }


    TEST_METHOD (Vias_DPanelLabelsTheEnvironmentAndZeroPageBits)
    {
        ViaFixture           f;
        DiagnosticsSnapshot  snapshot;



        f.bus.WriteByte (0xFFD3, 0xFF);
        f.bus.WriteByte (0xFFDF, 0x74);
        f.bus.WriteByte (0xFFD2, 0xFF);
        f.bus.WriteByte (0xFFD0, 0x18);

        ExpectIdentity (f.systemVias.GetPanelD(), "apple3.via.d", "VIA D");

        snapshot = Snapshot (f.systemVias.GetPanelD());

        ExpectValue (snapshot, "Port A", "$74");
        Assert::IsTrue  (IsBitSet (FindRow (snapshot, "Port A"), "I/O on"));
        Assert::IsFalse (IsBitSet (FindRow (snapshot, "Port A"), "Write protect"));
        ExpectValue (snapshot, "Port B", "$18");
        Assert::IsTrue  (IsBitSet (FindRow (snapshot, "Port B"), "Zero page 4"));
        Assert::IsFalse (IsBitSet (FindRow (snapshot, "Port B"), "Zero page 5"));
        ExpectValue (snapshot, "DDR A", "$FF");
        ExpectValue (snapshot, "DDR B", "$FF");
        Assert::AreEqual (std::string ("VIA D"), snapshot.groups[0].title);
    }


    TEST_METHOD (Vias_EPanelLabelsBankSlotAndDacBits)
    {
        ViaFixture           f;
        DiagnosticsSnapshot  snapshot;



        f.bus.WriteByte (0xFFE3, 0x0F);
        f.bus.WriteByte (0xFFEF, 0x02);
        f.bus.WriteByte (0xFFE2, 0x3F);
        f.bus.WriteByte (0xFFE0, 0x2A);
        f.systemVias.SetSlotInterrupt (4, true);

        ExpectIdentity (f.systemVias.GetPanelE(), "apple3.via.e", "VIA E");

        snapshot = Snapshot (f.systemVias.GetPanelE());

        Assert::IsTrue  (IsBitSet (FindRow (snapshot, "Port A"), "Bank 1"));
        Assert::IsFalse (IsBitSet (FindRow (snapshot, "Port A"), "Bank 0"));
        Assert::IsFalse (IsBitSet (FindRow (snapshot, "Port A"), "Slot 4 IRQ line"), L"asserted is low");
        Assert::IsTrue  (IsBitSet (FindRow (snapshot, "Port A"), "Slot 3 IRQ line"));
        Assert::IsTrue  (IsBitSet (FindRow (snapshot, "Port B"), "DAC 5"));
        Assert::IsFalse (IsBitSet (FindRow (snapshot, "Port B"), "DAC 4"));
        Assert::IsTrue  (IsBitSet (FindRow (snapshot, "Port B"), "DAC 3"));
        ExpectValue (snapshot, "DDR A", "$0F");
        ExpectValue (snapshot, "DDR B", "$3F");
    }


    TEST_METHOD (Vias_PanelsShowTimerMeters)
    {
        ViaFixture                 f;
        DiagnosticsSnapshot        snapshot = Snapshot (f.systemVias.GetPanelE());
        const DiagnosticsMeters  * meters   = std::get_if<DiagnosticsMeters> (&snapshot.visual);



        Assert::IsNotNull (meters);
        Assert::AreEqual (std::string ("VIA E T1"), meters->levels[0].name);
        Assert::AreEqual (std::string ("VIA E T2"), meters->levels[1].name);
    }


    TEST_METHOD (Video_SwitchesModeAndBeam)
    {
        Apple3CharacterSet   characterSet;
        Apple3Video          video (characterSet);
        DiagnosticsSnapshot  snapshot;



        video.HandleSwitch (0xC051);
        video.HandleSwitch (0xC053);
        video.HandleSwitch (0xC055);
        video.HandleSwitch (0xC057);
        video.SetScreenOn  (true);
        video.OnBeamLine   (100);

        ExpectIdentity (video, "apple3.video", "Video");

        snapshot = Snapshot (video);

        ExpectValue (snapshot, "Mode",               "140 x 192, 16 colors");
        ExpectValue (snapshot, "Color",              "on");
        ExpectValue (snapshot, "80 columns",         "on");
        ExpectValue (snapshot, "Graphics",           "on");
        ExpectValue (snapshot, "Display buffer",     "Page 2");
        ExpectValue (snapshot, "Smooth scroll",      "off");
        ExpectValue (snapshot, "Video enable",       "on");
        ExpectValue (snapshot, "Vertical blank",     "off");
        ExpectValue (snapshot, "Beam line",          "100");
        ExpectValue (snapshot, "Apple II emulation", "off");
    }


    //  Under the lockout the panel has an Apple II's modes and switches.
    TEST_METHOD (Video_InAppleIiEmulationTheModeIsAnAppleIis)
    {
        ViaFixture          f;
        Apple3CharacterSet  characterSet;
        Apple3Video         video (characterSet);



        video.AttachVias (&f.systemVias);
        f.systemVias.Write (0xFFE3, 0x4F);
        f.systemVias.Write (0xFFEF, 0x00);
        Assert::IsTrue (video.IsEmulationMode());

        video.HandleSwitch (0xC051);
        ExpectValue (Snapshot (video), "Mode", "text");
        ExpectValue (Snapshot (video), "TEXT", "on");

        video.HandleSwitch (0xC050);
        video.HandleSwitch (0xC053);
        video.HandleSwitch (0xC057);
        ExpectValue (Snapshot (video), "Mode",  "hi-res, mixed");
        ExpectValue (Snapshot (video), "TEXT",  "off");
        ExpectValue (Snapshot (video), "MIXED", "on");
        ExpectValue (Snapshot (video), "HIRES", "on");
    }


    TEST_METHOD (CharacterSet_DownloadStateAndGlyphCount)
    {
        Apple3CharacterSet   characterSet;
        DiagnosticsSnapshot  snapshot;



        characterSet.SetDownloadEnabled (true);

        ExpectIdentity (characterSet, "apple3.charset", "Character set");

        snapshot = Snapshot (characterSet);

        ExpectValue (snapshot, "Download",    "on");
        ExpectValue (snapshot, "Glyph count", "128");
    }


    TEST_METHOD (Keyboard_FlagsAndAPendingKey_WithoutConsumingIt)
    {
        Apple3Keyboard       keyboard;
        DiagnosticsSnapshot  snapshot;
        DiagnosticsSnapshot  again;



        ExpectIdentity (keyboard, "apple3.keyboard", "Keyboard");

        keyboard.SetShift (true);
        keyboard.PressStroke ({ 0x31, false, false, true });

        snapshot = Snapshot (keyboard);

        ExpectValue (snapshot, "Strobe",    "on");
        ExpectValue (snapshot, "Interrupt", "on");
        Assert::IsTrue  (IsBitSet (FindRow (snapshot, "Data ($C000)"), "Data ready"));
        Assert::IsTrue  (IsBitSet (FindRow (snapshot, "Flags ($C008)"), "Shift down"));
        Assert::IsTrue  (IsBitSet (FindRow (snapshot, "Flags ($C008)"), "Control up"));
        Assert::IsFalse (IsBitSet (FindRow (snapshot, "Flags ($C008)"), "Special key"));

        again = Snapshot (keyboard);

        ExpectValue (again, "Strobe", "on");
        Assert::AreEqual (FindRow (snapshot, "Data ($C000)").value, FindRow (again, "Data ($C000)").value);
    }


    TEST_METHOD (Disk_SelectLinesDrivesAndTheConnectedDrive)
    {
        Apple3DiskController  controller;
        DiagnosticsSnapshot   snapshot;



        controller.SetExternalDriveCount (2);
        controller.Write (0xC0D4, 0);

        ExpectIdentity (controller, "apple3.disk", "Floppy drives");

        snapshot = Snapshot (controller);

        ExpectValue (snapshot, "Selected drive",  "Drive 1");
        ExpectValue (snapshot, "Internal select", "on");
        ExpectValue (snapshot, "External select 1", "off");
        ExpectValue (snapshot, "Mode",            "read");

        Assert::AreEqual (std::string ("Drive 1"), snapshot.groups[1].title);
        Assert::AreEqual (std::string ("Drive 4"), snapshot.groups[4].title);
        Assert::AreEqual (std::string ("on"),  snapshot.groups[3].rows[0].value, L"drive 3 is plugged in");
        Assert::AreEqual (std::string ("off"), snapshot.groups[4].rows[0].value, L"drive 4 is not");
    }


    TEST_METHOD (Disk_AnEmptyDriveHasNoDisk)
    {
        Apple3DiskController  controller;
        DiagnosticsSnapshot   snapshot = Snapshot (controller);



        Assert::AreEqual (std::string ("Drive 1"),       snapshot.groups[1].title);
        Assert::AreEqual (std::string ("Disk in drive"), snapshot.groups[1].rows[3].label);
        Assert::AreEqual (std::string ("off"),           snapshot.groups[1].rows[3].value);
        Assert::AreEqual (std::string ("off"),           snapshot.groups[1].rows[4].value, L"nor a write-protected one");
    }


    TEST_METHOD (Sound_SpeakerBeeperAndDac)
    {
        Apple3Sound                  sound;
        uint64_t                     ticks    = 0;
        DiagnosticsSnapshot          snapshot;
        const DiagnosticsDacTrace  * trace    = nullptr;



        sound.SetTickSource (&ticks, 1000000.0);
        sound.TriggerBeep();
        sound.SetDacPort    (0x2A);

        ExpectIdentity (sound, "apple3.sound", "Sound");

        snapshot = Snapshot (sound);

        ExpectValue (snapshot, "Speaker level", "-0.25");
        ExpectValue (snapshot, "Beeper",        "on");
        ExpectValue (snapshot, "DAC value",     "$2A");

        trace = std::get_if<DiagnosticsDacTrace> (&snapshot.visual);

        Assert::IsNotNull (trace);
        Assert::AreEqual ((Byte) 0x2A, trace->value);
        Assert::IsFalse (trace->recent.empty());
        Assert::AreEqual ((Byte) 0x2A, trace->recent.back());
    }


    TEST_METHOD (Clock_CountersTimeAndInterrupts)
    {
        constexpr int64_t    kLocalMs = 86400000 + (3 * 3600 + 4 * 60 + 5) * 1000 + 678;
        Mm58167              clock;
        DiagnosticsSnapshot  snapshot;



        clock.SetTimeSource ([] () { return kLocalMs; });
        clock.PowerOn();

        ExpectIdentity (clock, "apple3.clock", "Clock");

        snapshot = Snapshot (clock);

        ExpectValue (snapshot, "Time",             "03:04:05.678");
        ExpectValue (snapshot, "Seconds",          "$05");
        ExpectValue (snapshot, "Minutes",          "$04");
        ExpectValue (snapshot, "Hours",            "$03");
        ExpectValue (snapshot, "Day",              "$02");
        ExpectValue (snapshot, "Month",            "$01");
        ExpectValue (snapshot, "Interrupt status", "$00");
        ExpectValue (snapshot, "Interrupt output", "off");

        clock.Write (Mm58167::kInterruptControl, Mm58167::kIrqSecond);

        snapshot = Snapshot (clock);

        Assert::IsTrue (IsBitSet (FindRow (snapshot, "Interrupt control"), "Second"));
        Assert::IsFalse (IsBitSet (FindRow (snapshot, "Interrupt control"), "Minute"));
    }


    TEST_METHOD (Joystick_SelectedInputAxesAndSwitches)
    {
        Apple3TimeBase       timeBase;
        Apple3AnalogInputs   analog (timeBase);
        DiagnosticsSnapshot  snapshot;



        analog.HandleSwitch (0xC059);
        analog.SetAxis      (1, 0x40);
        analog.SetButton    (0, true);

        ExpectIdentity (analog, "apple3.joystick", "Joystick ports");

        snapshot = Snapshot (analog);

        ExpectValue (snapshot, "Selected input",           "Port B X");
        ExpectValue (snapshot, "Ramp running",             "off");
        ExpectValue (snapshot, "Ramp time",                "872 us");
        ExpectValue (snapshot, "Port B X",                 "$40");
        ExpectValue (snapshot, "Port A X",                 "$80");
        ExpectValue (snapshot, "Port B switch 1 ($C060)",  "on");
        ExpectValue (snapshot, "Port A switch 0 ($C061)",  "off");
    }


    TEST_METHOD (Slots_CardsSelectionAndRequests)
    {
        Apple3TestFixture  base;
        Apple3SystemVias   systemVias (base.mmu);
        Apple3Slots        slots (base.bus, systemVias);
        RecordingDevice      card;
        DiagnosticsSnapshot  snapshot;



        slots.SetCard      (2, &card);
        slots.SetInterrupt (3, true);
        slots.Read         (0xC200);

        ExpectIdentity (slots, "apple3.slots", "Slots");

        snapshot = Snapshot (slots);

        ExpectValue (snapshot, "Slot 1",             "Empty");
        ExpectValue (snapshot, "Slot 2",             "Card");
        ExpectValue (snapshot, "Selected for $C800", "Slot 2");
        ExpectValue (snapshot, "Slot 2 IRQ",         "off");
        ExpectValue (snapshot, "Slot 3 IRQ",         "on");
    }


    TEST_METHOD (System_ListsThePanelsInOrder)
    {
        auto                                       bus       = std::make_unique<MemoryBus>();   // heap: the page tables overflow the frame (C6262)
        auto                                       system    = std::make_unique<Apple3System> (*bus);
        std::vector<const IDiagnosticsProvider *>  providers;
        std::vector<std::string>                   ids;



        system->GetDiagnosticsProviders (providers);

        for (const IDiagnosticsProvider * provider : providers)
        {
            ids.push_back (provider->GetDiagnosticsId());
        }

        Assert::AreEqual<size_t> (12, ids.size());

        const std::vector<std::string>  panelIds =
        {
            "apple3.memory", "apple3.via.d", "apple3.via.e", "apple3.video", "apple3.charset", "apple3.keyboard",
            "apple3.disk",   "apple3.sound", "apple3.clock", "apple3.serial", "apple3.joystick", "apple3.slots",
        };

        Assert::IsTrue (panelIds == ids);
    }


    TEST_METHOD (Machine_ListsTheApple3PanelsOnce_AndNoApple2Duplicates)
    {
        TestMachine                 machine ("Apple3");
        std::vector<std::string>    ids;
        int                         keyboards = 0;
        int                         disks     = 0;



        for (const IDiagnosticsProvider * provider : machine.GetClockPanel().GetProviders())
        {
            ids.push_back (provider->GetDiagnosticsId());
        }

        for (const std::string & id : ids)
        {
            keyboards += (id == "apple3.keyboard") ? 1 : 0;
            disks     += (id == "apple3.disk")     ? 1 : 0;

            Assert::IsTrue (id != "keyboard" && id != "disk", L"no Apple II keyboard or Disk II panel");
        }

        Assert::AreEqual (1, keyboards);
        Assert::AreEqual (1, disks);
        Assert::IsTrue (std::find (ids.begin(), ids.end(), "apple3.serial") != ids.end());
        Assert::IsTrue (std::find (ids.begin(), ids.end(), "clock")         != ids.end());
    }


    static const IDiagnosticsProvider & FindProvider (const MachineHost & machine, const std::string & id)
    {
        std::vector<const IDiagnosticsProvider *>  providers = machine.GetClockPanel().GetProviders();
        auto                                       found     = std::ranges::find_if (providers, [&id] (const IDiagnosticsProvider * each) { return each->GetDiagnosticsId() == id; });



        Assert::IsTrue (found != providers.end(), TextEncoding::NarrowToWide (id).c_str());

        return **found;
    }


    //  The card's lines and drive are in the Hard disks panel, and the state of
    //  the drive's protocol is in the Drive controllers panel.
    TEST_METHOD (Machine_HasTheProFileCardInTheStoragePanels)
    {
        TestMachine          machine ("Apple3");
        Apple3ProFileCard  & card    = *machine.GetRefs().apple3ProFileCards.at (0);
        std::string          title   = std::format ("ProFile, slot {}", card.GetSlot());
        DiagnosticsSnapshot  disks;
        DiagnosticsSnapshot  controllers;



        (void) card.Read ((Word) (0xC000 + card.GetSlot() * 0x100 + Apple3ProFileCard::kCmdHigh));

        disks       = Snapshot (FindProvider (machine, "hard-disks"));
        controllers = Snapshot (FindProvider (machine, "drive-controllers"));

        Assert::AreEqual (title, disks.groups.at (0).title);
        ExpectValue (disks, "Drive", "Empty");
        ExpectValue (disks, "Lines", "$01");
        ExpectValue (disks, "Busy",  "on");

        Assert::AreEqual (title, controllers.groups.at (0).title);
        ExpectValue (controllers, "Handshake", "on");
        ExpectValue (controllers, "State",     "$01");
    }


    //  The drive's reads and writes go to the Drive log and light the lamp on
    //  the desk, and its disk is one a replay copies.
    TEST_METHOD (Machine_ReportsTheProFilesActivity)
    {
        class Sink : public IBlockDeviceEventSink
        {
        public:
            void OnBlockDeviceEvent (const BlockDeviceEvent & event) override { events.push_back (event); }

            std::vector<BlockDeviceEvent>  events;
        };

        TestMachine                  machine ("Apple3");
        Apple3ProFileCard          & card    = *machine.GetRefs().apple3ProFileCards.at (0);
        Sink                         sink;
        HardDiskSample               sample;
        std::vector<IReplayMedia *>  media;



        for (IBlockDeviceEventSource * source : machine.GetRefs().blockDeviceSources)
        {
            source->SetBlockDeviceEventSink (&sink);
        }

        for (int i = 0; i < 10; i++)
        {
            (void) machine.GetCpu()->StepOne();
        }

        card.GetDrive().RecordFastAccess (BlockDeviceOp::Read, 7, 0, {}, *machine.GetCpu()->GetBusCyclePtr());
        machine.GetStorage().SampleHardDisks (sample);
        machine.GetStorage().GetReplayMedia  (media);

        Assert::AreEqual ((size_t) 1, sink.events.size());
        Assert::AreEqual (7u,         sink.events[0].firstBlock);

        Assert::AreEqual ((size_t) 1,                      sample.drives.size());
        Assert::AreEqual (card.GetSlot(),                  sample.drives[0].slot);
        Assert::AreEqual (card.GetDrive().GetCapacity(),   sample.drives[0].capacityBlocks);
        Assert::IsTrue   (sample.activity[0].isBusy, L"the lamp");

        Assert::AreEqual ((size_t) 1, media.size());
        Assert::IsTrue   (media[0] == &card.GetDrive().GetMedia());
    }


    //  An interrupt from either system VIA or the serial chip is listed with
    //  its device in the Interrupts log.
    TEST_METHOD (Machine_InterruptsHaveTheirSource)
    {
        class Sink : public ICommEventSink
        {
        public:
            void OnCommEvent (const IoEvent & event, std::span<const Byte>) override
            {
                if (event.kind == IoEventKind::InterruptOn)
                {
                    sources.push_back (DeviceEventText::GetSource (event));
                }
            }

            std::vector<std::string>  sources;
        };

        constexpr Byte       kEnableTimer1 = 0xC0;
        constexpr uint32_t   kPastTimer    = 10;
        TestMachine          machine ("Apple3");
        Apple3System       & system  = *machine.GetApple3();
        Sink                 sink;



        machine.GetObserverWiring().AttachCommEventSink (&sink);

        for (Via6522 * via : { &system.GetVias().GetD(), &system.GetVias().GetE() })
        {
            via->WriteRegister (Via6522::kRegIer,  kEnableTimer1);
            via->WriteRegister (Via6522::kRegT1CL, 1);
            via->WriteRegister (Via6522::kRegT1CH, 0);
            via->Tick          (kPastTimer);
        }

        machine.GetInterruptController().Assert (system.GetAcia().GetIrqSource());

        Assert::IsTrue (sink.sources == std::vector<std::string> { "VIA D", "VIA E", "Serial port" });

        machine.GetObserverWiring().AttachCommEventSink (nullptr);
    }
};
