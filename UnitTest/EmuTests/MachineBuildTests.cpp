#include "Pch.h"

#include "Machines/Apple2/Common/Disk2AudioSource.h"
#include "Audio/DriveAudioMixer.h"
#include "Core/MachineConfig.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/RamDevice.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleHiResMode.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Common/AppleSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleTextMode.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/MockingboardCard.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/SiriusJoyport.h"
#include "Machines/MachineDefinitions.h"
#include "Shell/CpuManager.h"
#include "Shell/ShellInspectorHost.h"

#include "../EhmTestHelper.h"
#include "DeferredDiskIoQueue.h"
#include "TestMachine.h"
#include "Machines/MachineDefinition.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineBuildTests
//
//  A real machine, built by the code that builds the real one.
//
//  The test tree used to carry its own //e, //c, ][ and ][+ builders --
//  hundreds of lines repeating the production wiring in the production
//  order, because the production builder was a method on a class that could
//  not be constructed without a window. Two copies of a wiring order is one
//  copy too many: the power-cycle sequences had already drifted apart, and
//  the one under test was the one nobody ships.
//
//  What makes this reachable is that every service the builder connects a
//  machine TO is optional. A machine with no mixer attached to its speaker
//  and no thread draining its printer is still the same machine, wired the
//  same way, by the same code.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MachineBuildTests)
{
public:

    //  Sends the clock's 64-bit unlock pattern, bit 0 first, as writes of
    //  address bit 0 to $C300.
    static void SendUnlockPattern (NoSlotClock & clock)
    {
        static constexpr Byte  kPattern[] = { 0xC5, 0x3A, 0xA3, 0x5C, 0xC5, 0x3A, 0xA3, 0x5C };

        for (Byte patternByte : kPattern)
        {
            for (int bit = 0; bit < 8; bit++)
            {
                clock.OnInternalRomAccess ((Word) (0xC300 | ((patternByte >> bit) & 1)), 0);
            }
        }
    }


    TEST_METHOD (TheMachinesWithAnMmuHaveANoSlotClock)
    {
        for (const char * id : { "Apple2e", "Apple2eEnhanced", "Apple2c" })
        {
            TestMachine  machine (id);



            Assert::IsNotNull (machine.GetMmu(), TextEncoding::NarrowToWide (id).c_str());
            Assert::IsNotNull (machine.GetMmu()->GetNoSlotClock(), TextEncoding::NarrowToWide (id).c_str());
        }
    }


    TEST_METHOD (TheMachinesWithoutAnMmuHaveNoNoSlotClock)
    {
        for (const char * id : { "Apple2", "Apple2Plus" })
        {
            TestMachine  machine (id);



            Assert::IsNull (machine.GetMmu(), TextEncoding::NarrowToWide (id).c_str());
        }
    }


    TEST_METHOD (TurningTheSettingOffLeavesTheMachineWithoutAClock)
    {
        TestMachine  machine ("Apple2e", [] (MachineConfig & config) { config.noSlotClock = false; });



        Assert::IsNull (machine.GetMmu()->GetNoSlotClock());
    }


    TEST_METHOD (ResetsReachTheClock)
    {
        TestMachine  machine ("Apple2e");
        NoSlotClock * clock = machine.GetMmu()->GetNoSlotClock();



        SendUnlockPattern (*clock);
        Assert::IsTrue (clock->IsUnlocked(), L"the pattern unlocks the clock");

        machine.SoftReset();
        Assert::IsFalse (clock->IsUnlocked(), L"a reset abandons the unlock");

        SendUnlockPattern (*clock);
        machine.PowerCycle();
        Assert::IsFalse (clock->IsUnlocked(), L"a power cycle does too");
    }

    TEST_METHOD (TheProductionBuilderBuildsAnAppleIIe)
    {
        TestMachine  machine ("Apple2e");

        //  The devices a //e has, found through the same cached pointers the
        //  renderer and the input path read.
        Assert::IsNotNull (machine.GetCpu(),                  L"CPU");
        Assert::IsNotNull (machine.GetMmu(),                  L"//e MMU");
        Assert::IsNotNull (machine.GetRefs().keyboard,        L"keyboard");
        Assert::IsNotNull (machine.GetRefs().softSwitches,    L"soft switches");
        Assert::IsNotNull (machine.GetRefs().iieSoftSwitches, L"//e soft switches");
        Assert::IsNotNull (machine.GetRefs().iieKeyboard,     L"//e keyboard");
        Assert::IsNotNull (machine.GetRefs().speaker,         L"speaker");
        Assert::IsNotNull (machine.GetRefs().mainRamDev,      L"main RAM");
        Assert::IsNotNull (machine.GetRefs().languageCard,    L"language card");
        Assert::IsNotNull (machine.GetRefs().diskController,  L"slot 6 Disk ][");

        //  All of the renderers exist on every machine, because the per-frame
        //  mode selection switches between them and cannot afford to build
        //  one mid-render.
        Assert::IsNotNull (machine.GetRefs().text40,      L"40-column text");
        Assert::IsNotNull (machine.GetRefs().text80,      L"80-column text");
        Assert::IsNotNull (machine.GetRefs().loRes,       L"lo-res");
        Assert::IsNotNull (machine.GetRefs().hiRes,       L"hi-res");
        Assert::IsNotNull (machine.GetRefs().doubleLoRes, L"double lo-res");
        Assert::IsNotNull (machine.GetRefs().doubleHiRes, L"double hi-res");
    }


    //  `CassoCli debug --machine apple2e` builds the //e: the name is matched
    //  to the shipped id without regard to case.
    TEST_METHOD (AMachineNameInAnyCaseBuildsTheShippedMachine)
    {
        TestMachine  machine ("apple2e");

        Assert::AreEqual (std::wstring (L"Apple2e"), machine.GetCurrentMachineName());
        Assert::IsNotNull (machine.GetMmu(), L"//e MMU");
    }


    TEST_METHOD (MainRamIsWritableAcrossItsWholeRange)
    {
        TestMachine  machine ("Apple2e");

        //  The page table is what routes these, so a wrong one shows up as a
        //  read that does not answer with what was written.
        for (Word addr : { Word (0x0000), Word (0x0400), Word (0x2000),
                           Word (0x6000), Word (0xBFFF) })
        {
            machine.GetMemoryBus().WriteByte (addr, 0x5A);
            Assert::AreEqual<Byte> (0x5A, machine.GetMemoryBus().ReadByte (addr),
                std::format (L"main RAM must answer at ${:04X}", addr).c_str());
        }
    }


    TEST_METHOD (AnIIeMapsTheMmusMainRamFromTheStart)
    {
        //  A load maps every page to the MMU's main RAM, so a read of a page
        //  mapped to the CPU's own memory at build would return other bytes
        //  after one.
        TestMachine   machine ("Apple2e");
        const Byte  * mainRam = machine.GetRefs().mainRamDev->GetData();

        for (int page : { 0x00, 0x01, 0x02, 0x04, 0x20, 0xBF })
        {
            Word  addr = (Word) (page << 8);

            Assert::IsTrue (machine.GetMemoryBus().GetShadowReadPage (addr) == mainRam + addr,
                std::format (L"page ${:02X} must read the MMU's main RAM", page).c_str());
            Assert::IsTrue (machine.GetMemoryBus().GetShadowWritePage (addr) == mainRam + addr,
                std::format (L"page ${:02X} must write the MMU's main RAM", page).c_str());
        }
    }


    TEST_METHOD (EveryBuildMarksTheDisplayPagesForVideoDirty)
    {
        //  The render loop skips a frame when the bus says nothing on screen
        //  changed. A machine switch builds into a fresh bus, so the build is
        //  what has to mark the pages -- the shell marked them once, at
        //  startup, and a switched-to machine repainted at the flash rate.
        for (const char * id : { "Apple2Plus", "Apple2e" })
        {
            TestMachine   machine (id, TestMachine::Slots::Empty);
            MemoryBus   & bus = machine.GetMemoryBus();
            std::wstring  name (id, id + strlen (id));

            //  The first and last displayed bytes of the text and hi-res
            //  pages; $xx78-$xx7F and $xxF8-$xxFF are screen holes.
            for (Word addr : { Word (0x0400), Word (0x0BF7), Word (0x2000), Word (0x5FF7) })
            {
                bus.ClearVideoDirty();
                bus.WriteByte (addr, static_cast<Byte> (bus.ReadByte (addr) ^ 0xFF));

                Assert::IsTrue (bus.IsVideoDirty(),
                    std::format (L"{}: a write to ${:04X} must mark the screen dirty", name, addr).c_str());
            }

            bus.ClearVideoDirty();
            bus.WriteByte (0x0C00, 0x00);

            Assert::IsFalse (bus.IsVideoDirty(),
                std::format (L"{}: a write past the text pages must not", name).c_str());
        }
    }


    TEST_METHOD (TheIIeScreenShowsMainRamWhateverTheCpuBanking)
    {
        //  The display scans main RAM for 40-column text and hi-res, while
        //  RAMRD moves only the CPU's reads. The build has to hand the
        //  renderers main RAM directly, since the bus follows RAMRD.
        constexpr int  kWidth  = 560;
        constexpr int  kHeight = 384;

        TestMachine            machine   ("Apple2e", TestMachine::Slots::Empty);
        MemoryBus            & bus       = machine.GetMemoryBus();
        Byte                 * mainRam   = nullptr;
        Byte                 * auxRam    = nullptr;
        std::vector<uint32_t>  textMain  (kWidth * kHeight, 0);
        std::vector<uint32_t>  textAux   (kWidth * kHeight, 0);
        std::vector<uint32_t>  hiResMain (kWidth * kHeight, 0);
        std::vector<uint32_t>  hiResAux  (kWidth * kHeight, 0);



        machine.PowerCycle();
        mainRam = machine.GetRefs().mainRamDev->GetData();
        auxRam  = machine.GetMmu()->GetAuxBuffer();

        Assert::IsTrue (machine.GetBuilder().GetMainRamBuffer() == mainRam,
            L"the builder hands out the buffer the MMU treats as main");

        std::fill (mainRam + 0x0400, mainRam + 0x0800, static_cast<Byte> (0xC1));   // 'A'
        std::fill (auxRam  + 0x0400, auxRam  + 0x0800, static_cast<Byte> (0xA0));   // space
        std::fill (mainRam + 0x2000, mainRam + 0x4000, static_cast<Byte> (0x2A));
        std::fill (auxRam  + 0x2000, auxRam  + 0x4000, static_cast<Byte> (0x55));

        machine.GetRefs().text40->InvalidateCache();
        machine.GetRefs().text40->Render (nullptr, textMain.data(), kWidth, kHeight);
        machine.GetRefs().hiRes->Render  (nullptr, hiResMain.data(), kWidth, kHeight);

        bus.WriteByte (0xC003, 0);                  // RAMRD on
        Assert::AreEqual<Byte> (0xA0, bus.ReadByte (0x0400), L"fixture: RAMRD banks the CPU's reads to aux");

        machine.GetRefs().text40->InvalidateCache();
        machine.GetRefs().text40->Render (nullptr, textAux.data(), kWidth, kHeight);
        machine.GetRefs().hiRes->Render  (nullptr, hiResAux.data(), kWidth, kHeight);

        Assert::IsTrue (textMain == textAux, L"40-column text shows main RAM with RAMRD on");
        Assert::IsTrue (hiResMain == hiResAux, L"hi-res shows main RAM with RAMRD on");
    }


    TEST_METHOD (OnlyAMachineWithAnMmuHandsOutMainRam)
    {
        //  Copy text and the //c mouse read main RAM through this; on a ][+
        //  nothing banks main RAM away and the bus serves it.
        TestMachine  iiPlus ("Apple2Plus", TestMachine::Slots::Empty);
        TestMachine  iie    ("Apple2e",    TestMachine::Slots::Empty);

        Assert::IsNull (iiPlus.GetBuilder().GetMainRamBuffer(), L"a ][+ has no MMU, so nothing is handed out");
        Assert::IsTrue (iie.GetBuilder().GetMainRamBuffer() == iie.GetRefs().mainRamDev->GetData(),
            L"a //e hands out the buffer the MMU treats as main");
    }


    TEST_METHOD (OnlyASlotlessMachineGivesUpItsCxxxRange)
    {
        //  The banked-ROM wiring hands $C100-$CFFF entirely to the internal
        //  firmware when the machine has no card slots, and it asks the
        //  machine rather than assuming -- it used to assume, which made
        //  "banked ROM" and "no slots" the same fact for anyone who added a
        //  banked machine later.
        Assert::AreEqual (0, MachineDefinitions::Find ("Apple2c")->slotCount,
            L"the //c has no card slots");

        for (const char * id : { "Apple2", "Apple2Plus", "Apple2e", "Apple2eEnhanced" })
        {
            Assert::AreEqual (7, MachineDefinitions::Find (id)->slotCount,
                L"every other model has seven");
        }
    }


    TEST_METHOD (EveryMachineWithAnnunciatorsBuildsADetachedJoyport)
    {
        //  The Joyport is the adapter on the game socket, so every machine
        //  whose socket has annunciators gets one, and it starts detached:
        //  nothing reads differently until the user attaches it.
        for (const char * id : { "Apple2", "Apple2Plus", "Apple2e", "Apple2eEnhanced" })
        {
            TestMachine   machine (id, TestMachine::Slots::Empty);
            std::wstring  name (id, id + strlen (id));

            Assert::IsNotNull (machine.GetJoyport(),
                std::format (L"{} must build a Joyport", name).c_str());
            Assert::IsFalse (machine.GetJoyport()->IsAttached(),
                std::format (L"{} must build it detached", name).c_str());
        }
    }


    TEST_METHOD (TheIIcBuildsNoJoyport)
    {
        TestMachine  machine ("Apple2c", TestMachine::Slots::Empty);

        Assert::IsNull (machine.GetJoyport(), L"the //c joystick port has no annunciators to drive one");
    }


    //  A second Disk II card in slot 5 is built ahead of slot 6's, and the
    //  disk store, drive widgets and inspector use slot 6's drives.
    TEST_METHOD (ASlot5DiskCardLeavesSlot6sTheMachinesController)
    {
        TestMachine  machine ("Apple2e", [] (MachineConfig & config)
        {
            for (const SlotConfig & entry : config.slots)
            {
                if (entry.slot == 6 && entry.device == kpszDiskIiDevice)
                {
                    SlotConfig  second = entry;

                    second.slot = 5;
                    config.slots.insert (config.slots.begin(), second);
                    break;
                }
            }
        });



        Assert::IsNotNull (machine.GetRefs().diskController);
        Assert::AreEqual (6, machine.GetRefs().diskController->GetSlot());
    }


    //  With Disk II cards in slots 5 and 6, the second card has a sound source
    //  after the main card's two, and the inspector lists its drives as 2 and 3.
    TEST_METHOD (TwoDiskIiCards_HaveSoundsAndInspectorDrives)
    {
        DriveAudioMixer                                 mixer;
        std::vector<std::unique_ptr<Disk2AudioSource>>  sources;
        CpuManager                                      cpuManager;
        TestMachine                                     machine ("Apple2eEnhanced", TestMachine::Slots::DiskOnly, [&] (MachineConfig & config, MachineBuildServices & services)
        {
            SlotConfig  second;

            second.slot   = 5;
            second.device = kpszDiskIiDevice;
            config.slots.push_back (second);

            services.driveAudioMixer  = &mixer;
            services.diskAudioSources = &sources;
        });
        ShellInspectorHost                              host (cpuManager, machine);



        Assert::AreEqual ((size_t) 2, machine.GetRefs().diskControllers.size());
        Assert::AreEqual ((size_t) 3, sources.size());

        Assert::AreEqual (4, host.GetDriveCount());
        Assert::AreEqual (6, host.GetBaySlot (1));
        Assert::AreEqual (5, host.GetBaySlot (2));
        Assert::AreEqual (0, host.GetBaySlot (4));
        Assert::AreEqual (3, host.GetDriveIndex (5, 1));
        Assert::AreEqual (-1, host.GetDriveIndex (4, 0));
        Assert::AreEqual (std::wstring (L"slot 6 drive 2"), host.GetDriveName (1));
        Assert::AreEqual (std::wstring (L"slot 5 drive 1"), host.GetDriveName (2));
    }


    //  A Mockingboard's timers run off the CPU's cycle counters, so a tick
    //  advances them to the total count and not by its argument.
    TEST_METHOD (AMockingboardIsWiredToTheCpuCycleCounters)
    {
        static constexpr uint64_t  kElapsed = 100;

        TestMachine         machine ("Apple2eEnhanced", TestMachine::Slots::Empty, [] (MachineConfig & config, MachineBuildServices &)
        {
            SlotConfig  card;

            card.slot   = 4;
            card.device = "mockingboard";
            config.slots.push_back (card);
        });
        MockingboardCard  * card   = machine.GetRefs().mockingboard;
        uint16_t            before = 0;



        Assert::IsNotNull (card);
        card->GetVia (0).WriteRegister (Via6522::kRegT1CH, 0x10);
        before = card->GetVia (0).GetTimer1();

        *machine.GetCpu()->GetCycleCounterPtr() += kElapsed;
        card->Tick (1);

        Assert::AreEqual<uint16_t> ((uint16_t) (before - kElapsed), card->GetVia (0).GetTimer1());
    }


    //  An edit behind live has no file to go to, so its save fails and the
    //  notice in the inspector has the reason.
    TEST_METHOD (InspectorSaveBehindLive_FailsWithTheReason)
    {
        CpuManager           cpuManager;
        TestMachine          machine ("Apple2eEnhanced", TestMachine::Slots::DiskOnly);
        ShellInspectorHost   host    (cpuManager, machine);
        DiskImageStore     & store = machine.GetDiskStore();
        InspectorSaveResult  result;



        AssertSucceeded (store.MountFromBytes (6, 0, "a.dsk", DiskFormat::Dsk, vector<Byte> (NibbleFormat::kImageByteSize)));

        store.GetFlusher().NoteBehindLive();
        store.GetImage (6, 0)->SetSourceOutdated();
        store.GetImage (6, 0)->MarkDirty();

        result = host.SaveDrive (0);

        store.GetImage (6, 0)->ClearDirty();
        store.GetFlusher().ReturnToLive();

        Assert::IsTrue   (FAILED (result.hr));
        Assert::AreEqual (std::string ("a.dsk"), result.path);
        Assert::AreEqual (std::wstring (L"The Wayback Machine is rewound to the past. Go live, then save again."), result.reason);
    }


    //  An insert that ends while an inspector save is waited for. The saved
    //  disk's file is the one in the result, not the new disk's.
    TEST_METHOD (InspectorSaveDuringAnInsert_HasTheSavedDisksPath)
    {
        CpuManager           cpuManager;
        DeferredDiskIoQueue  io;
        TestMachine          machine ("Apple2eEnhanced", TestMachine::Slots::DiskOnly);
        ShellInspectorHost   host    (cpuManager, machine);
        DiskImageStore     & store = machine.GetDiskStore();
        InspectorSaveResult  result;
        std::string          savedPath;



        store.SetImageReader    ([] (const std::string &, vector<Byte> & bytes) { bytes.assign (NibbleFormat::kImageByteSize, 0x22); return S_OK; });
        store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });
        store.SetFlushSink      ([&savedPath] (const std::string & path, const vector<Byte> &) { savedPath = path; return S_OK; });

        AssertSucceeded (store.MountFromBytes (6, 0, "a.dsk", DiskFormat::Dsk, vector<Byte> (NibbleFormat::kImageByteSize)));

        store.SetIoQueue (&io);
        store.Mount (6, 0, "C:\\work\\b.dsk", [] (HRESULT, const MountDiagnosis &) {});
        store.GetImage (6, 0)->MarkDirty();

        result = host.SaveDrive (0);
        store.SetIoQueue (nullptr);

        AssertSucceeded  (result.hr);
        Assert::AreEqual (std::string ("a.dsk"), savedPath);
        Assert::IsTrue   (store.GetSourcePath (6, 0).ends_with ("b.dsk"), L"the insert ended during the save");
        Assert::AreEqual (std::string ("a.dsk"), result.path);
        Assert::IsFalse  (result.isPreservedCopy);
    }


    TEST_METHOD (OneDiskIiCard_TheInspectorListsTwoDrives)
    {
        CpuManager          cpuManager;
        TestMachine         machine ("Apple2eEnhanced", TestMachine::Slots::DiskOnly);
        ShellInspectorHost  host    (cpuManager, machine);



        Assert::AreEqual (2, host.GetDriveCount());
        Assert::AreEqual (std::wstring (L"drive 2"), host.GetDriveName (1));
    }
};
