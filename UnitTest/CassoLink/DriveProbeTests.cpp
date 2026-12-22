#include "Pch.h"

#include "../EhmTestHelper.h"

#include "CaptureModuleCpu.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveProbeTests
//
//  The program's probe of the 5.25-inch drives on an emulated 6502, with a
//  disk controller in slot 6 whose data latch changes on each read for a
//  drive that is there and reads $80 for one that isn't.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveProbeTests)
{
public:

    static constexpr Byte  kDiskIndex = 0x60;
    static constexpr Word  kDrive1    = 0xC0EA;
    static constexpr Word  kDrive2    = 0xC0EB;
    static constexpr Word  kDataLatch = 0xC0EC;
    static constexpr Byte  kIIcPlusOn = 0x40;      // fastm on a //c Plus

    class ProbeCpu : public CaptureModuleCpu
    {
    public:

        bool  drives[2] = { false, false };
        int   selected  = 0;
        Byte  latch     = 0;

        Byte  ReadByteSlow (Word address) override
        {
            if (address == kDrive1 || address == kDrive2)
            {
                selected = address == kDrive1 ? 0 : 1;
            }

            if (address == kDataLatch)
            {
                latch = (Byte) (latch + 0x11);
                return drives[selected] ? latch : 0x80;
            }

            return CaptureModuleCpu::ReadByteSlow (address);
        }
    };

    //  The drive map from the probe on a machine with ROM `id` at $FBB3,
    //  $FBC0 and $FBBF, and the drives that are there. The probe tests for a //c
    //  Plus by the machine's kind, which gsinit stores when the program starts.
    static Byte  Probe (std::array<Byte, 3> id, bool drive1, bool drive2)
    {
        ProbeCpu  cpu;



        cpu.Load();
        cpu.drives[0] = drive1;
        cpu.drives[1] = drive2;
        cpu.Poke (cpu.GetProgramSymbol ("diskx"), kDiskIndex);
        cpu.Poke (0xFBB3, id[0]);
        cpu.Poke (0xFBC0, id[1]);
        cpu.Poke (0xFBBF, id[2]);
        cpu.Poke (cpu.GetProgramSymbol ("fastm"), id == kIIcPlus ? kIIcPlusOn : (Byte) 0);

        cpu.Call (cpu.GetProgramSymbol ("probe"));

        return cpu.Peek (cpu.GetProgramSymbol ("readymap"));
    }

    static constexpr std::array<Byte, 3>  kIIe     = { 0x06, 0xEA, 0x00 };
    static constexpr std::array<Byte, 3>  kIIc     = { 0x06, 0x00, 0x04 };
    static constexpr std::array<Byte, 3>  kIIcPlus = { 0x06, 0x00, 0x05 };



    //  Drive 1 is the //c's own drive or the first on a card, and isn't
    //  probed; drive 2 is in the map when it answers.
    TEST_METHOD (Probe_OnAIIeOrIIc_HasDrive1_AndDrive2WhenItIsThere)
    {
        Assert::AreEqual<int> (0x01, Probe (kIIe, false, false));
        Assert::AreEqual<int> (0x03, Probe (kIIe, false, true));
        Assert::AreEqual<int> (0x01, Probe (kIIc, false, false));
        Assert::AreEqual<int> (0x03, Probe (kIIc, false, true));
    }



    //  A //c Plus's own drive is a 3.5-inch drive, so drive 1 is in the map
    //  only when a 5.25-inch drive on its port answers.
    TEST_METHOD (Probe_OnAIIcPlus_HasDrive1OnlyWhenItIsThere)
    {
        Assert::AreEqual<int> (0x00, Probe (kIIcPlus, false, false));
        Assert::AreEqual<int> (0x01, Probe (kIIcPlus, true,  false));
        Assert::AreEqual<int> (0x03, Probe (kIIcPlus, true,  true));
    }
};
