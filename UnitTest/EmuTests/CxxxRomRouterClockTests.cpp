#include "Pch.h"

#include "Core/MemoryBus.h"
#include "Devices/RamDevice.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Common/CxxxRomRouter.h"
#include "Machines/Apple2/Common/HostClock.h"
#include "Machines/Apple2/Common/NoSlotClock.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CxxxRomRouterClockTests
//
//  Which accesses the router passes to the no-slot clock: those to $C3xx and
//  $C8xx that resolve to internal ROM, on the //e by the INTCXROM, SLOTC3ROM
//  and INTC8ROM switches, and on the //c always. The host time has hundredths
//  of 1, so data bit 0 of the first register read is set once the clock has
//  seen the unlock pattern.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CxxxRomRouterClockTests)
{
public:

    static constexpr Byte  kInternalByte = 0xEE;
    static constexpr Byte  kSlotRomByte  = 0xAA;
    static constexpr int   kBitCount     = 64;
    static constexpr Byte  kPattern[8]   = { 0xC5, 0x3A, 0xA3, 0x5C, 0xC5, 0x3A, 0xA3, 0x5C };


    struct Fixture
    {
        MemoryBus              bus;
        RamDevice              mainRam;
        Apple2eMmu             mmu;
        Apple2eSoftSwitchBank  sw;
        HostTime               host;
        NoSlotClock            clock;

        Fixture()
            : bus     (),
              mainRam (0x0000, 0xBFFF),
              mmu     (),
              sw      (&bus),
              host    (),
              clock   ([this] { return host; })
        {
            HRESULT    hr      = S_OK;
            Byte     * mainPtr = mainRam.GetData();



            for (int page = 0x00; page < 0xC0; page++)
            {
                bus.SetReadPage  (page, mainPtr + (page * 0x100));
                bus.SetWritePage (page, mainPtr + (page * 0x100));
            }

            host.hundredths = 1;

            sw.SetMmu (&mmu);
            hr = mmu.Initialize (&bus, &mainRam, nullptr, nullptr, nullptr, &sw);
            UNREFERENCED_PARAMETER (hr);

            bus.AddDevice (&sw);
        }

        //  The //e: internal ROM and a slot 3 ROM page, the clock attached.
        void AttachToIIe()
        {
            mmu.GetCxxxRouter()->SetClockHandler (&clock);
            mmu.AttachInternalCxxxRom (vector<Byte> (0x0F00, kInternalByte));
            mmu.AttachSlotRom (3, vector<Byte> (0x100, kSlotRomByte));
        }

        //  The //c: no slots, so everything is internal.
        void AttachToIIc()
        {
            mmu.GetCxxxRouter()->SetNoExternalSlots (true);
            mmu.GetCxxxRouter()->SetClockHandler (&clock);
            mmu.AttachInternalCxxxRom (vector<Byte> (0x0F00, kInternalByte));
        }

        //  The unlock pattern as writes of address bit 0 within `page`.
        void SendUnlockPattern (Word page)
        {
            for (int i = 0; i < kBitCount; i++)
            {
                bus.WriteByte (static_cast<Word> (page | ((kPattern[i / 8] >> (i % 8)) & 1)), 0);
            }
        }

        //  The unlock pattern as reads, with address bit 2 clear.
        void ReadUnlockPattern (Word page)
        {
            for (int i = 0; i < kBitCount; i++)
            {
                (void) bus.ReadByte (static_cast<Word> (page | ((kPattern[i / 8] >> (i % 8)) & 1)));
            }
        }
    };


    TEST_METHOD (IIe_IntCxRomPassesC3PageToTheClock)
    {
        Fixture  f;



        f.AttachToIIe();
        f.mmu.SetIntCxRom (true);

        f.ReadUnlockPattern (0xC300);
        Assert::IsTrue (f.clock.IsUnlocked());
        Assert::AreEqual ((Byte) (kInternalByte | 1), f.bus.ReadByte (0xC304), L"the first register bit is set");
    }


    TEST_METHOD (IIe_WritesPassToTheClockToo)
    {
        Fixture  f;



        f.AttachToIIe();
        f.mmu.SetIntCxRom (true);

        f.SendUnlockPattern (0xC300);
        Assert::IsTrue (f.clock.IsUnlocked());
    }


    TEST_METHOD (IIe_SlotC3RomClearAlsoPassesC3PageToTheClock)
    {
        Fixture  f;



        f.AttachToIIe();
        f.mmu.SetIntCxRom  (false);
        f.mmu.SetSlotC3Rom (false);

        f.ReadUnlockPattern (0xC300);
        Assert::IsTrue (f.clock.IsUnlocked(), L"with SLOTC3ROM clear, $C3xx is internal ROM");
    }


    TEST_METHOD (IIe_SlotThreeRomMappedHidesTheClock)
    {
        Fixture  f;



        f.AttachToIIe();
        f.mmu.SetIntCxRom  (false);
        f.mmu.SetSlotC3Rom (true);

        f.ReadUnlockPattern (0xC300);
        Assert::IsFalse (f.clock.IsUnlocked(), L"the slot 3 ROM answers, not the internal ROM");
        Assert::AreEqual (kSlotRomByte, f.bus.ReadByte (0xC304));
    }


    TEST_METHOD (IIe_C8PageOnlyWhileInternalC8RomIsMapped)
    {
        Fixture  f;



        f.AttachToIIe();
        f.mmu.SetIntCxRom  (false);
        f.mmu.SetSlotC3Rom (true);
        f.mmu.ResetIntC8Rom();

        f.ReadUnlockPattern (0xC800);
        Assert::IsFalse (f.clock.IsUnlocked(), L"INTC8ROM clear: the expansion space isn't internal ROM");

        f.mmu.SetIntC8Rom (true);

        f.ReadUnlockPattern (0xC800);
        Assert::IsTrue (f.clock.IsUnlocked(), L"INTC8ROM set: $C8xx is internal ROM");
    }


    TEST_METHOD (IIe_OtherPagesNeverReachTheClock)
    {
        Fixture  f;



        f.AttachToIIe();
        f.mmu.SetIntCxRom (true);

        f.ReadUnlockPattern (0xC400);
        f.ReadUnlockPattern (0xC900);
        Assert::IsFalse (f.clock.IsUnlocked());
    }


    TEST_METHOD (IIc_C3AndC8ReachTheClockWithTheSwitchesClear)
    {
        Fixture  f;



        f.AttachToIIc();
        f.mmu.SetIntCxRom  (false);
        f.mmu.SetSlotC3Rom (false);
        f.mmu.ResetIntC8Rom();

        f.ReadUnlockPattern (0xC300);
        Assert::IsTrue (f.clock.IsUnlocked());

        f.clock.Reset();
        f.ReadUnlockPattern (0xC800);
        Assert::IsTrue (f.clock.IsUnlocked());
    }


    TEST_METHOD (IIc_OnlyTheClockPagesLoseTheFastPointer)
    {
        Fixture  f;



        f.AttachToIIc();

        Assert::IsNotNull (f.bus.GetReadPage (0xC400), L"$C4 stays fast-mapped");
        Assert::IsNotNull (f.bus.GetReadPage (0xC700));
        Assert::IsNull    (f.bus.GetReadPage (0xC300));
        Assert::IsNull    (f.bus.GetReadPage (0xC800), L"$C8 is read through the router");
    }


    TEST_METHOD (IIc_C8KeepsItsFastPointerWithoutAClock)
    {
        Fixture  f;



        f.mmu.GetCxxxRouter()->SetNoExternalSlots (true);
        f.mmu.AttachInternalCxxxRom (vector<Byte> (0x0F00, kInternalByte));

        Assert::IsNotNull (f.bus.GetReadPage (0xC800));
    }
};
