#include "Pch.h"
#include "../EhmTestHelper.h"

#include "Core/Prng.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/RamDevice.h"
#include "Devices/RomDevice.h"
#include "Machines/Apple2/Common/AppleSoftSwitchBank.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/VideoTiming.h"
#include "Shell/MachineBuilder.h"
#include "Shell/MachineHost.h"
#include "TestMachine.h"
#include "TextScreenScraper.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;


//
//  A machine small enough to reason about: RAM over the whole user space,
//  ROM over the top page carrying a reset vector and one instruction at it.
//
static constexpr Word  s_kRamEnd      = 0xBFFF;
static constexpr Word  s_kRomStart    = 0xFF00;
static constexpr Word  s_kRomEnd      = 0xFFFF;
static constexpr Word  s_kResetVector = 0xFFFC;
static constexpr Word  s_kEntryPoint  = 0xFF00;

//  NOP, then INX. Two instructions of different lengths and costs, so a
//  step that ran two of them cannot look like a step that ran one.
static constexpr Byte  s_kNop = 0xEA;
static constexpr Byte  s_kInx = 0xE8;

static constexpr uint64_t  s_kSeed = 0xCA550031ULL;

//  Text page 1 and past it, so the scanner's address lands in the fill in
//  blanking too. A space, $A0, has a nonzero high nibble.
static constexpr Word  s_kTextStart      = 0x0400;
static constexpr Word  s_kTextEnd        = 0x1FFF;
static constexpr Byte  s_kSpace          = 0xA0;

//  Slot 4's I/O, which nothing on this bus decodes.
static constexpr Word  s_kEmptySlotWrite = 0xC0C3;
static constexpr Word  s_kEmptySlotRead  = 0xC0C1;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHostLifecycleTests
//
//  Reset, power cycle and single-step, asserted against the production
//  lifecycle rather than a copy of it in the test tree.
//
//  These three have been described in the audit and in comments for a long
//  time and never asserted anywhere, because the code implementing them sat
//  on a class that needs an HINSTANCE, an HWND, a swap chain and an audio
//  endpoint to exist. It does not need those to run a machine, and this is
//  the evidence.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MachineHostLifecycleTests)
{
public:

    TEST_METHOD (SoftResetPreservesUserRamAndTakesTheResetVector)
    {
        MachineHost  host;

        Build (host);

        host.GetMemoryBus().WriteByte (0x1234, 0xAB);
        host.GetMemoryBus().WriteByte (0x5678, 0xCD);

        host.SoftReset();

        Assert::AreEqual<Byte> (0xAB, host.GetMemoryBus().ReadByte (0x1234),
            L"a soft reset must not disturb user RAM");
        Assert::AreEqual<Byte> (0xCD, host.GetMemoryBus().ReadByte (0x5678));

        Assert::AreEqual<Word> (s_kEntryPoint, host.GetCpu()->GetPC(),
            L"and must leave the CPU at the address the reset vector names");
    }


    //  Reset alone resets a ][ and ][ plus. The later machines need Control.
    TEST_METHOD (ResetKeyAlone_ResetsATwoPlusButNotATwoe)
    {
        static constexpr Word  kElsewhere = 0x0300;



        for (const char * id : { "Apple2", "Apple2Plus" })
        {
            TestMachine  machine (id, TestMachine::Slots::Empty);

            machine.GetCpu()->SetPC (kElsewhere);
            machine.PressResetKey();

            Assert::AreNotEqual<Word> (kElsewhere, machine.GetCpu()->GetPC(), L"the CPU is at the reset vector");
        }

        for (const char * id : { "Apple2e", "Apple2eEnhanced", "Apple2c", "Apple2cPlus" })
        {
            TestMachine  machine (id, TestMachine::Slots::Empty);

            machine.GetCpu()->SetPC (kElsewhere);
            machine.PressResetKey();

            Assert::AreEqual<Word> (kElsewhere, machine.GetCpu()->GetPC(), L"Reset does nothing without Control");
        }
    }


    TEST_METHOD (APowerCycleReseedsRamAndASoftResetDoesNot)
    {
        MachineHost  host;
        Byte         beforeCycle[16] = {};
        bool         anyChanged      = false;
        Word         addr            = 0;
        int          i               = 0;

        Build (host);

        //  A known pattern, so "re-seeded" means something other than
        //  "happened to already hold this".
        for (i = 0; i < 16; i++)
        {
            host.GetMemoryBus().WriteByte (static_cast<Word> (0x2000 + i), 0x5A);
        }

        host.SoftReset();

        for (i = 0; i < 16; i++)
        {
            addr = static_cast<Word> (0x2000 + i);
            Assert::AreEqual<Byte> (0x5A, host.GetMemoryBus().ReadByte (addr),
                L"a soft reset leaves DRAM alone");
            beforeCycle[i] = host.GetMemoryBus().ReadByte (addr);
        }

        host.PowerCycle();

        for (i = 0; i < 16; i++)
        {
            addr = static_cast<Word> (0x2000 + i);
            if (host.GetMemoryBus().ReadByte (addr) != beforeCycle[i])
            {
                anyChanged = true;
            }
        }

        //  Sixteen bytes of a pinned-seed reseed matching 0x5A everywhere is
        //  a 1-in-2^128 event, so this distinguishes the two resets rather
        //  than merely observing one of them.
        Assert::IsTrue (anyChanged,
            L"a power cycle re-seeds DRAM, which is what makes it not a soft reset");
    }


    //  Whatever the fill left, a power cycle must not leave the power-up byte
    //  valid, or the autostart ROM takes a warm reset through a vector that
    //  was never set up.
    TEST_METHOD (APowerCycleInvalidatesThePowerUpByte)
    {
        MachineHost  host;
        Byte         entryHi = 0;
        Byte         powerUp = 0;



        Build (host);

        host.PowerCycle();

        entryHi = host.GetMemoryBus().ReadByte (0x03F3);
        powerUp = host.GetMemoryBus().ReadByte (0x03F4);

        Assert::AreNotEqual<Byte> (static_cast<Byte> (entryHi ^ 0xA5), powerUp,
            L"the power-up byte must fail the autostart ROM's warm-reset check");
        Assert::AreEqual<Byte> (0, host.GetMemoryBus().ReadByte (0x03F2));
        Assert::AreEqual<Byte> (0, entryHi);
        Assert::AreEqual<Byte> (0, powerUp);
    }


    //  The monitor's random seed is read before anything writes it when a
    //  disk autostarts, and a zero seed hangs Pooyan.
    TEST_METHOD (APowerCycleLeavesTheRandomSeedNonzero)
    {
        MachineHost  host;
        Byte         seedLo = 0;
        Byte         seedHi = 0;



        Build (host);

        host.PowerCycle();

        seedLo = host.GetMemoryBus().ReadByte (0x004E);
        seedHi = host.GetMemoryBus().ReadByte (0x004F);

        Assert::AreNotEqual<Byte> (0, seedLo, L"$4E must be nonzero after a power cycle");
        Assert::AreNotEqual<Byte> (0, seedHi, L"$4F must be nonzero after a power cycle");
    }


    //  GH #157, end to end. Under the uniform random fill this seed left the
    //  power-up byte valid, and a //e Enhanced jumped into garbage with the
    //  power-on screen never cleared. A cold boot must reach the banner.
    TEST_METHOD (AColdBootReachesTheBannerUnderAFormerlyHangingSeed)
    {
        constexpr uint64_t  kFormerlyHangingSeed = 0x46305DE659C7976DULL;
        constexpr uint64_t  kBootCycles          = 1'500'000ULL;

        TestMachine               machine ("Apple2eEnhanced");
        std::vector<std::string>  rows;



        machine.SetPrng (std::make_unique<Prng> (kFormerlyHangingSeed));
        machine.PowerCycle();
        machine.GetRunner().RunCycles (kBootCycles);

        rows = TextScreenScraper::Scrape (machine);

        Assert::IsTrue (rows[0].find ("Apple //e") != std::string::npos,
            std::format (L"row 0 must show the banner, got '{}'",
                         TextEncoding::NarrowToWide (rows[0])).c_str());
    }


    //  A store flush updates the bay's identity with the file's new size and
    //  time. A reset that wrote a dirty disk past the store left the file
    //  looking changed by another program, and the next flush saved the
    //  guest's disk as a spare copy beside it.
    TEST_METHOD (ASoftResetFlushesADirtyDiskThroughTheStore)
    {
        static constexpr const char *  kPath = "Z:\\casso-no-such-folder\\reset.dsk";

        TestMachine        machine ("Apple2e");
        DiskImageStore &   store   = machine.GetDiskStore();
        std::vector<Byte>  disk (143360, 0);
        int                writes  = 0;
        ImageIdentity      identity;



        identity.recorded           = true;
        identity.stamp.sizeBytes    = disk.size();
        identity.stamp.modifiedUnix = 1;

        store.SetImageReader    ([&disk] (const std::string &, std::vector<Byte> & bytes) -> HRESULT { bytes = disk; return S_OK; });
        store.SetIdentityReader ([&identity] (const std::string &) -> ImageIdentity { return identity; });
        store.SetFlushSink      ([&writes, &identity] (const std::string & path, const std::vector<Byte> &) -> HRESULT
        {
            Assert::AreEqual (std::string (kPath), path);
            writes++;
            identity.stamp.modifiedUnix++;
            return S_OK;
        });

        AssertSucceeded (store.Mount (6, 0, kPath));

        store.GetImage (6, 0)->GetTrackBitsForWrite (0)[0] = 0x7F;
        store.GetImage (6, 0)->SetLoadedForTest (true, true);

        machine.SoftReset();

        Assert::AreEqual (1, writes, L"the reset's write goes through the store");
        Assert::IsFalse (store.GetImage (6, 0)->IsDirty());
        Assert::IsTrue (store.GetSharedState (6, 0)->GetIdentity().Matches (identity),
                        L"and the bay's identity matches the file it wrote");
    }


    //  Disk2Controller::PowerCycle selects the controller's internal empty
    //  disks. A disk mounted from memory has no file for the shell to remount
    //  afterward, so unless the host points the drives back at the store, the
    //  machine powers on with an empty drive while the store reports a
    //  mounted disk.
    TEST_METHOD (APowerCycleLeavesTheDrivesReadingTheMountedDisks)
    {
        TestMachine        machine ("Apple2e");
        DiskImageStore &   store      = machine.GetDiskStore();
        Disk2Controller *  controller = machine.GetRefs().diskController;
        std::vector<Byte>  disk (143360, 0);



        Assert::IsNotNull (controller);

        AssertSucceeded (store.MountFromBytes (6, 0, "one.dsk", DiskFormat::Dsk, disk));
        AssertSucceeded (store.MountFromBytes (6, 1, "two.dsk", DiskFormat::Dsk, disk));

        machine.PowerCycle();

        Assert::IsTrue (controller->GetDrive (0).GetDisk() == store.GetImage (6, 0), L"drive 1 reads the store's disk");
        Assert::IsTrue (controller->GetDrive (1).GetDisk() == store.GetImage (6, 1), L"drive 2 reads the store's disk");
    }


    TEST_METHOD (SteppingRetiresExactlyOneInstruction)
    {
        MachineHost  host;
        Word         pc     = 0;
        Byte         cycles = 0;

        Build (host);
        host.SoftReset();

        pc = host.GetCpu()->GetPC();
        Assert::AreEqual<Word> (s_kEntryPoint, pc);

        cycles = host.GetRunner().StepOne();

        Assert::AreEqual<Word> (static_cast<Word> (s_kEntryPoint + 1), host.GetCpu()->GetPC(),
            L"NOP is one byte, so the program counter advances by one");
        Assert::AreEqual<Byte> (2, cycles,
            L"and costs two cycles");

        cycles = host.GetRunner().StepOne();

        Assert::AreEqual<Word> (static_cast<Word> (s_kEntryPoint + 2), host.GetCpu()->GetPC(),
            L"INX is also one byte");
        Assert::AreEqual<Byte> (2, cycles);
    }


    TEST_METHOD (SteppingAdvancesTheMachineClock)
    {
        MachineHost  host;
        uint64_t     before = 0;

        Build (host);
        host.SoftReset();

        before = host.GetCpu()->GetTotalCycles();

        host.GetRunner().StepOne();

        //  The clock is what the //e video timing and the //c mouse measure
        //  themselves against. A step that ticked the disk controller but
        //  left this standing is the asymmetry that consolidating the run
        //  loop and the single step removed.
        Assert::AreEqual<uint64_t> (before + 2, host.GetCpu()->GetTotalCycles(),
            L"a stepped instruction costs the machine the time it took");
    }


    TEST_METHOD (RunCyclesSpendsAtLeastItsBudget)
    {
        MachineHost  host;
        uint64_t     spent = 0;

        Build (host);
        host.SoftReset();

        spent = host.GetRunner().RunCycles (100);

        //  The machine cannot stop mid-opcode, so the budget is a floor and
        //  the overshoot is bounded by the longest instruction. Callers
        //  pacing against a frame carry the remainder rather than expecting
        //  an exact count.
        Assert::IsTrue (spent >= 100, L"the budget is spent in full");
        Assert::IsTrue (spent < 100 + 8, L"and overshot by at most one instruction");

        Assert::AreEqual<uint64_t> (spent, host.GetCpu()->GetTotalCycles(),
            L"every cycle it reports is a cycle the clock took");
    }


    TEST_METHOD (AMachineWithNoCpuIsInertRatherThanFatal)
    {
        MachineHost  host;

        //  Nothing built. Every lifecycle entry point is reachable from the
        //  menu before a machine finishes coming up, so each has to answer.
        Assert::AreEqual<Byte> (0, host.GetRunner().StepOne());
        Assert::AreEqual<uint64_t> (0, host.GetRunner().RunCycles (100));

        host.SoftReset();
        host.PowerCycle();
    }


    TEST_METHOD (AnUnmappedReadAfterABusResetReturnsTheVideoByte)
    {
        AppleSoftSwitchBank   switches;
        MachineHost           host;
        MachineBuildServices  services;
        Word                  address = 0;

        //  A machine switch empties the bus. ProDOS on the //c Plus then
        //  writes $00 to an empty slot and polls it for a nonzero byte, which
        //  hung forever when the read returned the byte just written.
        host.ResetMemoryBus();
        Build (host);
        host.GetRefs().softSwitches = &switches;

        //  The build runs this last, once the switches and the timing are in.
        MachineBuilder (host, services).WireFloatingBus();

        for (address = s_kTextStart; address <= s_kTextEnd; address++)
        {
            host.GetMemoryBus().WriteByte (address, s_kSpace);
        }

        host.GetMemoryBus().WriteByte (s_kEmptySlotWrite, 0x00);

        Assert::AreEqual<Byte> (s_kSpace, host.GetMemoryBus().ReadByte (s_kEmptySlotRead),
            L"an unmapped I/O read after a bus reset must return the byte the video scanner reads");
    }


    //  The parts of a built machine have pointers to its timing.
    TEST_METHOD (ABuiltMachinesVideoTimingIsNotReplaced)
    {
        MachineHost    host;
        VideoTiming  * timing = nullptr;

        host.SetVideoTiming (std::make_unique<VideoTiming>());
        Build (host);
        timing = host.GetVideoTiming();

        {
            UnitTestHelpers::ExpectedEhmAssert  expected;

            host.SetVideoTiming (std::make_unique<VideoTiming>());
        }

        Assert::IsTrue (timing == host.GetVideoTiming());
    }


private:

    //  RAM, ROM, a reset vector pointing at two one-byte instructions, and a
    //  CPU seeded from a pinned Prng so two runs agree.
    static void Build (MachineHost & host)
    {
        std::vector<Byte>  rom (s_kRomEnd - s_kRomStart + 1, s_kNop);

        rom[s_kEntryPoint - s_kRomStart]     = s_kNop;
        rom[s_kEntryPoint + 1 - s_kRomStart] = s_kInx;

        rom[s_kResetVector - s_kRomStart]     = static_cast<Byte> (s_kEntryPoint & 0xFF);
        rom[s_kResetVector + 1 - s_kRomStart] = static_cast<Byte> (s_kEntryPoint >> 8);

        host.SetPrng (std::make_unique<Prng> (s_kSeed));

        auto  ram    = std::make_unique<RamDevice> (0x0000, s_kRamEnd);
        auto  romDev = std::make_unique<RomDevice> (s_kRomStart, s_kRomEnd, std::move (rom));

        host.GetMemoryBus().AddDevice (ram.get());
        host.GetMemoryBus().AddDevice (romDev.get());

        host.GetOwnedDevices().push_back (std::move (ram));
        host.GetOwnedDevices().push_back (std::move (romDev));

        host.SetCpu (std::make_unique<EmuCpu> (host.GetMemoryBus()));
        host.GetCpu()->InitForEmulation (*host.GetPrng());
    }
};
