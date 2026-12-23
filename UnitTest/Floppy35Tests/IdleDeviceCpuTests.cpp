#include "Pch.h"

#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/Floppy35/Apple35ControllerCard.h"
#include "Devices/Floppy35/LironCard.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/TestMachine.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  IdleDeviceCpuTests
//
//  The UniDisk 3.5's and the 3.5 controller card's 65C02s run their real
//  firmware in an enhanced //e with no images, and their idle loops are
//  skipped in whole passes (DeviceCpu::SetIdleLoop). After the firmware
//  settles, the guest polls the keyboard as the BASIC prompt does and doesn't
//  access the cards.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (IdleDeviceCpuTests)
{
public:

    static constexpr uint64_t  kSettle        = 1'000'000ULL;
    static constexpr uint64_t  kCycles        = 400'000ULL;
    static constexpr uint64_t  kFrameCycles   = 17'030ULL;
    static constexpr uint64_t  kMaxDevicePart = 100;
    static constexpr Word      kLoop          = 0x0300;
    static constexpr Word      kUniDiskRam    = 0x800;


    static std::vector<TestMachine::BlockCard> MakeCards()
    {
        std::vector<TestMachine::BlockCard>  cards;



        cards.push_back ({ 5, kpszLironCardDevice,   std::vector<PortConfig> (1) });
        cards.push_back ({ 4, kpszApple35CardDevice, std::vector<PortConfig> (1) });

        cards[0].ports[0].device = kpszUniDisk35Device;
        cards[1].ports[0].device = kpszApple35DriveDevice;

        return cards;
    }


    //  The machine runs a frame's cycles at a time, as the shell runs it, so
    //  the cards catch up once a frame.
    static void RunFrames (TestMachine & machine, uint64_t cycles)
    {
        uint64_t  ran = 0;



        while (ran < cycles)
        {
            ran += machine.GetRunner().RunCycles (std::min (kFrameCycles, cycles - ran));
        }
    }


    //  The machine runs from power-on until the cards' firmware is idle,
    //  then from a loop at $0300: LDA $C000, BPL $0300.
    static void StartIdleLoop (TestMachine & machine)
    {
        static constexpr Byte  kProgram[] = { 0xAD, 0x00, 0xC0, 0x10, 0xFB };



        machine.PowerCycle();
        RunFrames (machine, kSettle);

        for (size_t i = 0; i < std::size (kProgram); i++)
        {
            machine.GetMemoryBus().WriteByte ((Word) (kLoop + i), kProgram[i]);
        }

        machine.GetCpu()->SetPC (kLoop);
    }


    //  The two CPUs, run to the same cycle with every pass run, have the same
    //  registers and the same RAM.
    static void AssertSameState (DeviceCpu & skipped, DeviceCpu & ran, const std::function<Byte (Word)> & skippedRam, const std::function<Byte (Word)> & ranRam, Word ramSize, const wchar_t * name)
    {
        constexpr uint64_t  kPastBoth = 1000;

        uint64_t          target = std::max (skipped.GetCycles(), ran.GetCycles()) + kPastBoth;
        Cpu6502Registers  a      = {};
        Cpu6502Registers  b      = {};



        skipped.SetIdleLoop (0, 0, {});
        ran.SetIdleLoop (0, 0, {});
        skipped.RunUntil (target);
        ran.RunUntil (target);

        a = skipped.GetRegisters();
        b = ran.GetRegisters();

        Assert::AreEqual (ran.GetCycles(), skipped.GetCycles(), name);
        Assert::IsTrue (a.pc == b.pc && a.a == b.a && a.x == b.x && a.y == b.y && a.sp == b.sp && a.p == b.p, name);

        for (Word address = 0; address < ramSize; address++)
        {
            Assert::AreEqual (ranRam (address), skippedRam (address), std::format (L"{}: RAM ${:04X}", name, address).c_str());
        }
    }


    //  A machine whose card CPUs skip their idle loops and one whose CPUs run
    //  every pass, run the same Apple cycles, have the same CPU registers and
    //  RAM at the same cycle.
    TEST_METHOD (SkippedPasses_EndWhereRunPassesEnd)
    {
        FakeDiskFileIo           skipIo;
        FakeDiskFileIo           runIo;
        TestMachine              skipping   ("Apple2eEnhanced", TestMachine::Slots::Empty, MakeCards(), skipIo);
        TestMachine              running    ("Apple2eEnhanced", TestMachine::Slots::Empty, MakeCards(), runIo);
        LironCard              & skipLiron  = *skipping.GetRefs().lironCards[0];
        LironCard              & runLiron   = *running.GetRefs().lironCards[0];
        Apple35ControllerCard  & skipCard   = *skipping.GetRefs().apple35Cards[0];
        Apple35ControllerCard  & runCard    = *running.GetRefs().apple35Cards[0];
        uint64_t                 driveStart = 0;
        uint64_t                 cardStart  = 0;



        runLiron.GetDrive (0).GetCpu().SetIdleLoop (0, 0, {});
        runCard.GetCardCpu().SetIdleLoop (0, 0, {});

        StartIdleLoop (skipping);
        StartIdleLoop (running);

        driveStart = runLiron.GetDrive (0).GetCpu().GetInstructions();
        cardStart  = runCard.GetCardCpu().GetInstructions();

        RunFrames (skipping, kCycles);
        RunFrames (running, kCycles);

        Assert::IsTrue (runLiron.GetDrive (0).GetCpu().GetInstructions() - driveStart > kCycles / kMaxDevicePart, L"the UniDisk 3.5's CPU runs its idle loop");
        Assert::IsTrue (runCard.GetCardCpu().GetInstructions() - cardStart > kCycles / kMaxDevicePart, L"the 3.5 controller card's CPU runs its idle loop");

        AssertSameState (skipLiron.GetDrive (0).GetCpu(), runLiron.GetDrive (0).GetCpu(),
                         [&] (Word address) { return skipLiron.GetDrive (0).Read (address); },
                         [&] (Word address) { return runLiron.GetDrive (0).Read (address); },
                         kUniDiskRam, L"UniDisk 3.5");
        AssertSameState (skipCard.GetCardCpu(), runCard.GetCardCpu(),
                         [&] (Word address) { return skipCard.GetCardMemory().GetRam()[address]; },
                         [&] (Word address) { return runCard.GetCardMemory().GetRam()[address]; },
                         (Word) Apple35CardMemory::kRamSize, L"3.5 controller card");
    }


    //  With the guest away from the cards, the UniDisk 3.5's and the 3.5
    //  controller card's CPUs run under one instruction for each hundred of
    //  the Apple's cycles.
    TEST_METHOD (IdleCpus_SkipTheirFirmwaresIdleLoops)
    {
        FakeDiskFileIo    io;
        TestMachine       machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, MakeCards(), io);
        DeviceCpu       & driveCpu   = machine.GetRefs().lironCards[0]->GetDrive (0).GetCpu();
        DeviceCpu       & cardCpu    = machine.GetRefs().apple35Cards[0]->GetCardCpu();
        uint64_t          driveStart = 0;
        uint64_t          cardStart  = 0;
        uint64_t          drive      = 0;
        uint64_t          card       = 0;



        StartIdleLoop (machine);

        driveStart = driveCpu.GetInstructions();
        cardStart  = cardCpu.GetInstructions();

        RunFrames (machine, kCycles);

        drive = driveCpu.GetInstructions() - driveStart;
        card  = cardCpu.GetInstructions() - cardStart;

        Logger::WriteMessage (std::format ("{} Apple cycles: UniDisk 3.5 CPU {} instructions, 3.5 controller card CPU {}\n", kCycles, drive, card).c_str());
        Assert::IsTrue (drive < kCycles / kMaxDevicePart, L"the UniDisk 3.5's CPU skips its idle loop");
        Assert::IsTrue (card < kCycles / kMaxDevicePart, L"the 3.5 controller card's CPU skips its idle loop");
    }
};
