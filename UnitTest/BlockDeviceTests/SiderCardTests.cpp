#include "Pch.h"

#include "Core/MemoryBus.h"
#include "Devices/BlockDevice/SiderCard.h"
#include "Machines/Apple2/Common/ExpansionRomBus.h"
#include "../EmuTests/FakeDiskFileIo.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SiderCardTests
//
//  The Sider host adapter over a fake controller: the ROM's mapping, the
//  data latch, the control bits, and the status in each phase, including the
//  values the support disk's host adapter tests require.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SiderCardTests)
{
public:

    static constexpr int   kSlot    = 7;
    static constexpr Word  kStatus  = 0xC0F0;
    static constexpr Word  kControl = 0xC0F1;
    static constexpr Byte  kMask    = 0xF9;


    class FakeController : public ISasiController
    {
    public:
        void       Select          (Byte dataLines) override { selects.push_back (dataLines); if ((dataLines & 1) != 0 && phase == SasiPhase::Idle) { phase = SasiPhase::Command; } }
        void       ResetController() override { resets++; phase = SasiPhase::Idle; }
        SasiPhase  GetPhase        () const override { return phase; }
        bool       IsRequesting    () const override { return requesting && phase != SasiPhase::Idle; }
        void       WriteByte       (Byte value) override { written.push_back (value); }
        Byte       ReadByte        () override { reads++; return dataIn; }

        SasiPhase          phase      = SasiPhase::Idle;
        bool               requesting = true;
        Byte               dataIn     = 0x5C;
        int                resets     = 0;
        int                reads      = 0;
        std::vector<Byte>  selects;
        std::vector<Byte>  written;
    };


    //  A ROM whose every byte is its offset's high byte plus its low byte.
    static std::vector<Byte> MakeRom()
    {
        std::vector<Byte>  rom (SiderCard::kRomSize);



        for (size_t i = 0; i < rom.size(); i++)
        {
            rom[i] = (Byte) ((i >> 8) + i);
        }

        return rom;
    }


    struct Rig
    {
        MemoryBus       bus;
        SiderCard       card { kSlot, bus };
        FakeController  controller;

        Rig()
        {
            Assert::AreEqual (S_OK, card.SetFirmware (MakeRom()));
            card.SetController (controller);
        }
    };


    TEST_METHOD (Rom_SlotPageAndExpansion)
    {
        Rig  rig;



        Assert::AreEqual ((Byte) (7 + 0x10), rig.card.OnSlotPageAccess (0xC710, false, 0), L"$Cn10 is ROM $710");
        Assert::IsTrue   (rig.card.IsExpansionRomSelected(), L"a slot page access selects the expansion ROM");
        Assert::AreEqual ((Byte) (3 + 0x45), rig.card.ReadExpansionRom (0xCB45), L"$CB45 is ROM $345");

        rig.card.DeselectExpansionRom();
        Assert::IsFalse (rig.card.IsExpansionRomSelected(), L"$CFFF deselects it");
    }


    //  The support disk's ROM test reads $CFFF and $Cn00, then XORs $CFFE
    //  down to $C800. The result must equal the XOR of ROM $000-$7FE.
    TEST_METHOD (Rom_ExpansionSpaceIsTheWholeRom)
    {
        Rig                 rig;
        ExpansionRomBus     expansion { rig.bus };
        std::vector<Byte>   rom       = MakeRom();
        Byte                expected  = 0;
        Byte                actual    = 0;



        expansion.AddCard (&rig.card);
        expansion.Read (ExpansionRomBus::kEnd);
        rig.card.OnSlotPageAccess (0xC700, false, 0);

        for (Word address = ExpansionRomBus::kEnd - 1; address >= ExpansionRomBus::kStart; address--)
        {
            expected = (Byte) (expected ^ rom[address - ExpansionRomBus::kStart]);
            actual   = (Byte) (actual ^ expansion.Read (address));
        }

        Assert::AreEqual (expected, actual, L"$C800-$CFFE reads ROM $000-$7FE");
        Assert::IsTrue   (rig.card.IsExpansionRomSelected(), L"$CF00-$CFFE leaves the ROM selected");

        expansion.Read (ExpansionRomBus::kEnd);
        Assert::IsFalse  (rig.card.IsExpansionRomSelected(), L"$CFFF deselects it");
    }


    TEST_METHOD (TwoDrives_IdBitSelectsEachController)
    {
        MemoryBus  bus;
        SiderCard  card { kSlot, bus };



        Assert::AreEqual (S_OK, card.SetFirmware (MakeRom()));
        card.AddSecondDrive();
        Assert::IsTrue (card.HasDrive (1), L"the second port has a drive");

        card.Write (kStatus, XebecS1410::kSecondIdBit);
        card.Write (kControl, SiderCard::kControlSelect);
        Assert::IsTrue (card.GetDrive (1).GetPhase() == SasiPhase::Command, L"ID bit $02 selects the second drive's controller");
        Assert::IsTrue (card.GetDrive (0).GetPhase() == SasiPhase::Idle,    L"the first drive's controller ignores ID bit $02");

        card.Write (kControl, SiderCard::kControlReset);
        Assert::IsTrue (card.GetDrive (1).GetPhase() == SasiPhase::Idle, L"reset resets the second controller");

        card.Write (kControl, 0);
        card.Write (kStatus, XebecS1410::kIdBit);
        card.Write (kControl, SiderCard::kControlSelect);
        Assert::IsTrue (card.GetDrive (0).GetPhase() == SasiPhase::Command, L"ID bit $01 selects the first drive's controller");
        Assert::IsTrue (card.GetDrive (1).GetPhase() == SasiPhase::Idle,    L"the second drive's controller ignores ID bit $01");
    }


    TEST_METHOD (TwoDrives_SecondDriveEventsReachTheSink)
    {
        class Sink : public IBlockDeviceEventSink
        {
        public:
            void OnBlockDeviceEvent (const BlockDeviceEvent & event) override { events.push_back (event); }

            std::vector<BlockDeviceEvent>  events;
        };

        constexpr size_t   kImageBytes = 4096;
        MemoryBus          bus;
        SiderCard          card        { kSlot, bus };
        Sink               sink;
        FakeDiskFileIo     io;
        std::wstring       error;



        io.files["s.img"]  = std::vector<Byte> (kImageBytes);
        io.stamps["s.img"] = FileStamp { kImageBytes, 1 };

        card.SetBlockDeviceEventSink (&sink);
        card.AddSecondDrive();
        Assert::AreEqual (S_OK, card.GetDrive (1).GetMedia().Attach (io, "s.img", (uint32_t) (kImageBytes / BlockDeviceMedia::kBlockBytes), {}, error));
        card.GetDrive (1).Select (XebecS1410::kSecondIdBit);

        for (Byte value : { XebecS1410::kCmdRead, (Byte) 0, (Byte) 0, (Byte) 0, (Byte) 1, (Byte) 0 })
        {
            card.GetDrive (1).WriteByte (value);
        }

        Assert::IsFalse  (sink.events.empty(), L"the second drive's read is reported");
        Assert::AreEqual ((Byte) 1, sink.events.back().unit, L"with unit 1");
    }


    TEST_METHOD (OneDrive_SecondIdBitSelectsNothing)
    {
        MemoryBus  bus;
        SiderCard  card { kSlot, bus };



        Assert::AreEqual (S_OK, card.SetFirmware (MakeRom()));
        Assert::IsFalse (card.HasDrive (1), L"the card starts with no second drive");

        card.Write (kStatus, XebecS1410::kSecondIdBit);
        card.Write (kControl, SiderCard::kControlSelect);
        Assert::AreEqual ((Byte) 0, (Byte) (card.Read (kStatus) & (SiderCard::kStatusReq | SiderCard::kStatusBusy)), L"no controller raises REQ or BSY");
    }


    TEST_METHOD (NoRom_IsAbsent)
    {
        MemoryBus       bus;
        SiderCard       card (kSlot, bus);
        FakeController  controller;



        card.SetController (controller);
        card.Write (kControl, SiderCard::kControlSelect);

        Assert::AreEqual (bus.GetFloatingBusValue(), card.OnSlotPageAccess (0xC700, false, 0));
        Assert::IsFalse  (card.IsExpansionRomSelected());
        Assert::AreEqual (bus.GetFloatingBusValue(), card.Read (kStatus));
        Assert::IsTrue   (controller.selects.empty(), L"no selection");
    }


    //  THE HOST ADAPTER TESTS: control $60 reads $28, then $00 reads $20.
    TEST_METHOD (HostTest_BusyBitFollowsControl)
    {
        Rig  rig;



        rig.card.Write (kControl, 0x60);
        Assert::AreEqual ((Byte) 0x28, (Byte) (rig.card.Read (kStatus) & kMask));

        rig.card.Write (kControl, 0x00);
        Assert::AreEqual ((Byte) 0x20, (Byte) (rig.card.Read (kStatus) & kMask));
    }


    //  THE DATA REGISTER: with the controller not driving the bus, $C0n1
    //  returns the byte written to $C0n0.
    TEST_METHOD (HostTest_DataLatchReadsBack)
    {
        Rig  rig;



        for (int bit = 7; bit >= 0; bit--)
        {
            Byte  value = (Byte) (1 << bit);



            rig.card.Write (kStatus, value);
            Assert::AreEqual (value, rig.card.Read (kControl));
        }

        Assert::AreEqual (0, rig.controller.reads, L"the controller's byte isn't read");
    }


    //  CONTROLLER SELECT: the ID bit, then SEL held, reads $E8.
    TEST_METHOD (HostTest_SelectWithSelHeld)
    {
        Rig  rig;



        rig.card.Write (kStatus,  0x01);
        rig.card.Write (kControl, SiderCard::kControlSelect);

        Assert::AreEqual ((size_t) 1, rig.controller.selects.size());
        Assert::AreEqual ((Byte) 0x01, rig.controller.selects[0], L"the data latch is on the data lines");
        Assert::AreEqual ((Byte) 0xE8, (Byte) (rig.card.Read (kStatus) & kMask));
    }


    //  THE ROM'S SELECTION: SEL on and off.
    TEST_METHOD (SelPulse_Selects)
    {
        Rig  rig;



        rig.card.Write (kStatus,  0x01);
        rig.card.Write (kControl, SiderCard::kControlSelect);
        rig.card.Write (kControl, 0x00);

        Assert::IsTrue   (rig.controller.phase == SasiPhase::Command);
        Assert::AreEqual ((Byte) 0xE8, rig.card.Read (kStatus));
    }


    //  RESET WORKS: reset held reads $20.
    TEST_METHOD (HostTest_ResetHeld)
    {
        Rig  rig;



        rig.card.Write (kStatus,  0x01);
        rig.card.Write (kControl, SiderCard::kControlSelect);
        rig.card.Write (kControl, SiderCard::kControlReset);

        Assert::AreEqual (1, rig.controller.resets);
        Assert::AreEqual ((Byte) 0x20, (Byte) (rig.card.Read (kStatus) & kMask));

        rig.card.Write (kControl, 0x00);
        Assert::AreEqual ((Byte) 0x20, rig.card.Read (kStatus));
    }


    //  THE STATUS IN EACH PHASE, with REQ in bit 7 and bit 6 set in the
    //  command, status and message phases.
    TEST_METHOD (Status_EachPhase)
    {
        struct Row { SasiPhase phase; Byte status; };
        static constexpr Row  kRows[] =
        {
            { SasiPhase::Idle,    0x20 },
            { SasiPhase::Command, 0xE8 },
            { SasiPhase::DataOut, 0xA8 },
            { SasiPhase::DataIn,  0x88 },
            { SasiPhase::Status,  0xC8 },
            { SasiPhase::Message, 0xD8 },
        };
        Rig  rig;



        for (const Row & row : kRows)
        {
            rig.controller.phase      = row.phase;
            rig.controller.requesting = true;
            Assert::AreEqual (row.status, rig.card.Read (kStatus));

            rig.controller.requesting = false;
            Assert::AreEqual ((Byte) (row.status & ~SiderCard::kStatusReq), rig.card.Read (kStatus), L"without REQ");
        }
    }


    //  $C0n1 reads the controller's byte in the data in, status and message
    //  phases, and the latch otherwise; $C0n0 writes go to the controller.
    TEST_METHOD (Data_ReadsTheControllerWhenItDrivesTheBus)
    {
        Rig  rig;



        rig.card.Write (kStatus, 0x11);
        Assert::AreEqual ((Byte) 0x11, rig.controller.written.back());

        for (SasiPhase phase : { SasiPhase::DataIn, SasiPhase::Status, SasiPhase::Message })
        {
            rig.controller.phase = phase;
            Assert::AreEqual ((Byte) 0x5C, rig.card.Read (kControl));
        }

        for (SasiPhase phase : { SasiPhase::Command, SasiPhase::DataOut })
        {
            rig.controller.phase = phase;
            Assert::AreEqual ((Byte) 0x11, rig.card.Read (kControl));
        }

        Assert::AreEqual (3, rig.controller.reads);
    }
};
