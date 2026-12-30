#include "Pch.h"

#include "Core/ICoprocessor.h"
#include "Devices/Oki6242.h"
#include "Machines/Apple2/Common/Apple80ColTextMode.h"
#include "Machines/Apple2/Common/AppleDoubleHiResMode.h"
#include "Machines/Apple2/Apple2c/ZRam.h"
#include "Machines/Apple2/Common/Z80Card.h"
#include "TestMachine.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ZRamTests
//
//  The Applied Engineering boards in a //c.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ZRamTests)
{
public:

    TEST_METHOD (ControlPageSwitchesProcessors)
    {
        for (ZRam::Model model : { ZRam::Model::kUltra3, ZRam::Model::kZRam2 })
        {
            TestMachine  machine ("Apple2c", WithZRam (model));



            Load (machine, kMain, { 0x8D, 0x00, 0xC7,       // STA $C700
                                    0xE6, 0x02 });          // INC $02
            Load (machine, kZ80,  { 0x3E, 0x5A,             // LD A,5AH
                                    0x32, 0x00, 0x20,       // LD (2000H),A
                                    0x32, 0x00, 0xE7 });    // LD (E700H),A
            machine.GetCpu()->SetPC (kMain);

            Step (machine, 1);
            Assert::IsTrue   (machine.GetRefs().coprocessor->IsActive());

            Step (machine, 3);
            Assert::IsFalse  (machine.GetRefs().coprocessor->IsActive());
            Assert::AreEqual (0x5A,      (int) machine.GetMemoryBus().ReadByte (0x3000));
            Assert::AreEqual (kMain + 3, (int) machine.GetCpu()->GetPC());
        }
    }





    //  The board only watches writes, so the mouse firmware at $C700 reads the
    //  same as on a //c without it.
    TEST_METHOD (FirmwareReadsAreTheSame)
    {
        TestMachine  machine ("Apple2c", WithZRam (ZRam::Model::kUltra3));
        TestMachine  plain   ("Apple2c");



        for (int address = 0xC100; address < 0xCFFF; address++)
        {
            Assert::AreEqual ((int) plain.GetMemoryBus().ReadByte ((Word) address), (int) machine.GetMemoryBus().ReadByte ((Word) address));
        }

        Assert::IsFalse (machine.GetRefs().coprocessor->IsActive());
    }





    TEST_METHOD (OtherPagesDoNotSwitch)
    {
        TestMachine  machine ("Apple2c", WithZRam (ZRam::Model::kZRam2));



        for (int address = 0xC100; address < 0xD000; address++)
        {
            if ((address >> 8) != 0xC7)
            {
                machine.GetMemoryBus().WriteByte ((Word) address, 0);
                Assert::IsFalse (machine.GetRefs().coprocessor->IsActive());
            }
        }
    }





    TEST_METHOD (ModelsWithNoZ80HaveNoCoprocessor)
    {
        for (int model : { 0, 1, 2, 5, -1 })
        {
            TestMachine  machine ("Apple2c", [model] (MachineConfig & config) { config.zramModel = model; });



            Assert::IsNull (machine.GetRefs().coprocessor);
        }
    }





    //  The times measured on a Z-RAM II in a real //c.
    TEST_METHOD (Z80InstructionsTakeTheMeasuredCycles)
    {
        struct Case
        {
            std::vector<Byte>  code;
            uint64_t           cycles;
        };

        const std::vector<Case>  cases =
        {
            { { 0x00 },              2 },     // NOP, 4 T-states
            { { 0x7E },              3 },     // LD A,(HL), 7
            { { 0x29 },              5 },     // ADD HL,HL, 11
            { { 0xE3 },              9 },     // EX (SP),HL, 19
            { { 0x2A, 0x10, 0x0E },  8 },     // LD HL,(0E10H), 16
            { { 0xFD, 0x34, 0x00 }, 11 },     // INC (IY+0), 23
        };

        for (ZRam::Model model : { ZRam::Model::kUltra3, ZRam::Model::kZRam2 })
        {
            for (const Case & each : cases)
            {
                TestMachine        machine ("Apple2c", WithZRam (model));
                std::vector<Byte>  program;
                uint64_t           before = 0;



                for (int i = 0; i < 4; i++)
                {
                    program.insert (program.end(), each.code.begin(), each.code.end());
                }

                Load (machine, kMain, { 0x8D, 0x00, 0xC7 });
                Load (machine, kZ80,  program);
                machine.GetCpu()->SetPC (kMain);
                Step (machine, 1);

                for (int i = 0; i < 4; i++)
                {
                    before = machine.GetCpu()->GetTotalCycles();
                    Step (machine, 1);
                    Assert::AreEqual (each.cycles, machine.GetCpu()->GetTotalCycles() - before);
                }
            }
        }
    }





    //  Only a //c has the sockets the board plugs into.
    TEST_METHOD (OtherMachinesIgnoreTheBoard)
    {
        for (const char * machineId : { "Apple2e", "Apple2cPlus" })
        {
            TestMachine  machine (machineId, WithZRam (ZRam::Model::kUltra3));



            Assert::IsNull (machine.GetZRam());
            Assert::IsNull (machine.GetRefs().coprocessor);
        }
    }





    TEST_METHOD (SizesAreTheOnesSold)
    {
        Assert::AreEqual (512, ZRam::GetNearestSizeKB (ZRam::Model::kUltra1, 960));
        Assert::AreEqual (960, ZRam::GetNearestSizeKB (ZRam::Model::kUltra2, 1024));
        Assert::AreEqual (768, ZRam::GetNearestSizeKB (ZRam::Model::kUltra3, 800));
        Assert::AreEqual (256, ZRam::GetNearestSizeKB (ZRam::Model::kZRam2,  0));
    }





    TEST_METHOD (TheBoardHasASizeItsModelWasSoldIn)
    {
        TestMachine  machine ("Apple2c", [] (MachineConfig & config) { config.zramModel = (int) ZRam::Model::kUltra1; config.zramKB = 960; });



        Assert::IsNotNull (machine.GetZRam());
        Assert::AreEqual  (512, machine.GetZRam()->GetMemoryKB());
        Assert::IsTrue    (machine.GetZRam()->GetModel() == ZRam::Model::kUltra1);
    }





    //  The program in both boards' manuals that lists the 64 KB banks it finds,
    //  starting with the //c's bank 0.
    TEST_METHOD (TheManualsProgramFindsTheBanks)
    {
        struct Board
        {
            ZRam::Model        model;
            int                memoryKB;
            std::vector<Byte>  banks;
        };

        const Board  kBoards[] =
        {
            { ZRam::Model::kNone,   0,   { 0 } },
            { ZRam::Model::kUltra1, 256, { 0, 1, 2, 3, 4 } },
            { ZRam::Model::kUltra2, 512, { 0, 1, 2, 3, 4, 5, 6, 7, 8 } },
            { ZRam::Model::kUltra3, 960, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 } },
            { ZRam::Model::kZRam2,  256, { 0, 3, 7, 11, 15 } },
            { ZRam::Model::kZRam2,  512, { 0, 1, 3, 5, 7, 9, 11, 13, 15 } },
            { ZRam::Model::kZRam2,  768, { 0, 1, 2, 3, 5, 6, 7, 9, 10, 11, 13, 14, 15 } },
            { ZRam::Model::kZRam2,  960, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 } },
        };

        for (const Board & board : kBoards)
        {
            TestMachine        machine ("Apple2c", WithZRam (board.model, board.memoryKB));
            std::vector<Byte>  found;



            machine.PowerCycle();
            Load (machine, kMain, { 0x8D, 0x09, 0xC0,       //            STA $C009
                                    0xA0, 0x7F,             //            LDY #$7F
                                    0x8C, 0x73, 0xC0,       // FindBanks  STY $C073
                                    0x84, 0x00,             //            STY $00
                                    0x98,                   //            TYA
                                    0x49, 0xFF,             //            EOR #$FF
                                    0x85, 0x01,             //            STA $01
                                    0x88,                   //            DEY
                                    0x10, 0xF3,             //            BPL FindBanks
                                    0xA9, 0x00,             //            LDA #$00
                                    0xA8,                   //            TAY
                                    0xAA,                   //            TAX
                                    0x8C, 0x73, 0xC0,       // FindThem   STY $C073
                                    0x8D, 0x76, 0xC0,       //            STA $C076
                                    0xC4, 0x00,             //            CPY $00
                                    0xD0, 0x10,             //            BNE NotOne
                                    0x98,                   //            TYA
                                    0x49, 0xFF,             //            EOR #$FF
                                    0xC5, 0x01,             //            CMP $01
                                    0xD0, 0x09,             //            BNE NotOne
                                    0xE8,                   //            INX
                                    0x98,                   //            TYA
                                    0x9D, 0x80, 0x03,       //            STA BankTbl,X
                                    0xE0, 0x30,             //            CPX #$30
                                    0xB0, 0x03,             //            BCS Done
                                    0xC8,                   // NotOne     INY
                                    0x10, 0xE3,             //            BPL FindThem
                                    0xA9, 0x00,             // Done       LDA #$00
                                    0x8D, 0x73, 0xC0,       //            STA $C073
                                    0x8D, 0x08, 0xC0,       //            STA $C008
                                    0x8E, 0x80, 0x03 });    //            STX BankTbl
            machine.GetCpu()->SetPC (kMain);

            for (int i = 0; i < kMaxSteps && machine.GetCpu()->GetPC() != kFindBanksEnd; i++)
            {
                machine.GetRunner().StepOne();
            }

            Assert::AreEqual ((int) kFindBanksEnd, (int) machine.GetCpu()->GetPC());

            for (int i = 1; i <= machine.GetMemoryBus().ReadByte (kBankTable); i++)
            {
                found.push_back (machine.GetMemoryBus().ReadByte ((Word) (kBankTable + i)));
            }

            Assert::IsTrue (board.banks == found);
        }
    }





    //  Each auxiliary memory switch, and the language card's window, uses the
    //  selected bank.
    TEST_METHOD (EverySwitchUsesTheSelectedBank)
    {
        TestMachine             machine ("Apple2c", WithZRam (ZRam::Model::kUltra2, 512));
        MemoryBus                & bus        = machine.GetMemoryBus();
        const std::vector<Word>    kAddresses = { 0x0010, 0x01F0, 0x0410, 0x1000, 0x2010, 0xBFFF, 0xD010, 0xE010, 0xFFF0 };



        machine.PowerCycle();
        SelectAuxMemory (bus);

        for (Byte bank : { 0, 3, 5 })
        {
            bus.WriteByte (kBankSelect, bank);

            for (Word address : kAddresses)
            {
                bus.WriteByte (address, (Byte) (0x40 + bank));
            }

            //  $D000 has two banks of RAM.
            SelectLanguageCardRam (bus, 0xC08B);
            bus.WriteByte (0xD010, (Byte) (0x60 + bank));
            SelectLanguageCardRam (bus, 0xC083);
        }

        for (Byte bank : { 5, 0, 3 })
        {
            bus.WriteByte (kBankSelect, bank);

            for (Word address : kAddresses)
            {
                Assert::AreEqual (0x40 + bank, (int) bus.ReadByte (address));
            }

            SelectLanguageCardRam (bus, 0xC08B);
            Assert::AreEqual (0x60 + bank, (int) bus.ReadByte (0xD010));
            SelectLanguageCardRam (bus, 0xC083);
        }

        //  80STORE and PAGE2.
        SelectMainMemory (bus);
        bus.WriteByte (0xC001, 0);
        bus.WriteByte (0xC055, 0);
        bus.WriteByte (0xC057, 0);
        bus.WriteByte (kBankSelect, 5);
        Assert::AreEqual (0x45, (int) bus.ReadByte (0x0410));
        Assert::AreEqual (0x45, (int) bus.ReadByte (0x2010));
        bus.WriteByte (0xC054, 0);
        Assert::AreNotEqual (0x45, (int) bus.ReadByte (0x0410));
    }





    TEST_METHOD (ABankThatIsNotThereDropsWrites)
    {
        TestMachine  machine ("Apple2c", WithZRam (ZRam::Model::kUltra2, 256));
        MemoryBus  & bus = machine.GetMemoryBus();



        machine.PowerCycle();
        bus.WriteByte (0x1000, 0x11);
        SelectAuxMemory (bus);
        bus.WriteByte (kBankSelect, 9);

        for (Word address : { 0x0010, 0x0410, 0x1000, 0x2010, 0xD010, 0xE010 })
        {
            bus.WriteByte (address, 0x22);
            Assert::AreEqual (0xFF, (int) bus.ReadByte (address));
        }

        SelectMainMemory (bus);
        Assert::AreEqual (0x11, (int) bus.ReadByte (0x1000));

        //  Writes to the main language card RAM go through with the bank
        //  selected.
        bus.WriteByte (0xE010, 0x33);
        Assert::AreEqual (0x33, (int) bus.ReadByte (0xE010));
    }





    TEST_METHOD (AResetDoesNotChangeTheBankAndAPowerCycleDoes)
    {
        TestMachine  machine ("Apple2c", WithZRam (ZRam::Model::kUltra3, 256));
        MemoryBus  & bus = machine.GetMemoryBus();



        machine.PowerCycle();
        SelectAuxMemory (bus);
        bus.WriteByte (0x1000, 0x20);
        bus.WriteByte (kBankSelect, 2);

        for (Word address = 0x1000; address < 0x1100; address++)
        {
            bus.WriteByte (address, 0x22);
        }

        machine.SoftReset();
        SelectAuxMemory (bus);
        Assert::AreEqual (0x22, (int) bus.ReadByte (0x1000));

        machine.PowerCycle();
        SelectAuxMemory (bus);
        bus.WriteByte (0x1000, 0x55);
        bus.WriteByte (kBankSelect, 0);
        Assert::AreEqual (0x55, (int) bus.ReadByte (0x1000));

        bus.WriteByte (kBankSelect, 2);
        Assert::IsFalse (IsFilledWith (bus, 0x1000, 0x22));
    }





    TEST_METHOD (TheScreenShowsBankZero)
    {
        TestMachine            machine    ("Apple2c", WithZRam (ZRam::Model::kUltra2, 512));
        MemoryBus            & bus        = machine.GetMemoryBus();
        std::vector<uint32_t>  text       (kWidth * kHeight, 0);
        std::vector<uint32_t>  graphics   (kWidth * kHeight, 0);
        std::vector<uint32_t>  textAfter  (kWidth * kHeight, 0);
        std::vector<uint32_t>  graphAfter (kWidth * kHeight, 0);



        machine.PowerCycle();
        SelectAuxMemory (bus);
        FillScreens     (bus, 0xC1, 0x2A);
        machine.GetRefs().text80->Render      (nullptr, text.data(),     kWidth, kHeight);
        machine.GetRefs().doubleHiRes->Render (nullptr, graphics.data(), kWidth, kHeight);

        bus.WriteByte (kBankSelect, 5);
        FillScreens   (bus, 0xA0, 0x55);
        machine.GetRefs().text80->Render      (nullptr, textAfter.data(),  kWidth, kHeight);
        machine.GetRefs().doubleHiRes->Render (nullptr, graphAfter.data(), kWidth, kHeight);
        Assert::IsTrue (text == textAfter);
        Assert::IsTrue (graphics == graphAfter);

        //  The same fill in bank 0 is on the screen.
        bus.WriteByte (kBankSelect, 0);
        FillScreens   (bus, 0xA0, 0x55);
        machine.GetRefs().text80->Render      (nullptr, textAfter.data(),  kWidth, kHeight);
        machine.GetRefs().doubleHiRes->Render (nullptr, graphAfter.data(), kWidth, kHeight);
        Assert::IsFalse (text == textAfter);
        Assert::IsFalse (graphics == graphAfter);
    }





    TEST_METHOD (TheBankRegisterStartsThePaddles)
    {
        TestMachine  machine ("Apple2c", WithZRam (ZRam::Model::kUltra2, 256));
        MemoryBus  & bus = machine.GetMemoryBus();



        machine.PowerCycle();
        Load (machine, kMain, { 0xAD, 0x64, 0xC0,           // LDA $C064
                                0x4C, 0x00, 0x03 });        // JMP $0300
        machine.GetCpu()->SetPC (kMain);
        machine.GetRunner().RunCycles (kPaddleTimeout);
        Assert::AreEqual (0, bus.ReadByte (0xC064) & 0x80);

        bus.WriteByte (kBankSelect, 1);
        Assert::AreEqual (0x80, bus.ReadByte (0xC064) & 0x80);
    }





    TEST_METHOD (WithNoBoardTheBankRegisterDoesNothing)
    {
        TestMachine  machine ("Apple2c");
        MemoryBus  & bus = machine.GetMemoryBus();



        machine.PowerCycle();
        SelectAuxMemory (bus);
        bus.WriteByte (0x1000, 0x44);
        bus.WriteByte (kBankSelect, 3);
        Assert::AreEqual (0x44, (int) bus.ReadByte (0x1000));
    }





    //  The HOLD_CLOCK and READ_TIME programs in the Ultra's manual.
    TEST_METHOD (TheManualsProgramReadsTheClock)
    {
        for (ZRam::Model model : { ZRam::Model::kUltra2, ZRam::Model::kUltra3 })
        {
            TestMachine  machine ("Apple2c", WithZRam (model));



            machine.GetZRam()->SetTimeSource (&GetFixedTime);

            machine.PowerCycle();
            Load (machine, kMain, { 0xAD, 0x60, 0xC0,       // HOLD_CLOCK LDA $C060
                                    0xA9, 0x05,             // LOOP       LDA #$05
                                    0x8D, 0x6D, 0xC0,       //            STA $C06D
                                    0x8D, 0x6D, 0xC0,       //            STA $C06D
                                    0x8D, 0x6D, 0xC0,       //            STA $C06D
                                    0xA0, 0x1E,             //            LDY #30
                                    0xAD, 0x6D, 0xC0,       //            LDA $C06D
                                    0x29, 0x02,             //            AND #$02
                                    0xF0, 0x10,             //            BEQ READ_TIME
                                    0x88,                   //            DEY
                                    0xD0, 0xE9,             //            BNE LOOP
                                    0xA9, 0x04,             //            LDA #$04
                                    0x8D, 0x6D, 0xC0,       //            STA $C06D
                                    0x8D, 0x6D, 0xC0,       //            STA $C06D
                                    0x8D, 0x6D, 0xC0,       //            STA $C06D
                                    0xD0, 0xD9,             //            BNE HOLD_CLOCK
                                    0xAD, 0x61, 0xC0,       // READ_TIME  LDA $C061
                                    0x0A, 0x0A, 0x0A, 0x0A, //            ASL (four times)
                                    0x85, 0x10,             //            STA SECONDS
                                    0xAD, 0x60, 0xC0,       //            LDA $C060
                                    0x29, 0x0F,             //            AND #$0F
                                    0x05, 0x10,             //            ORA SECONDS
                                    0x85, 0x10,             //            STA SECONDS
                                    0xAD, 0x63, 0xC0,       //            LDA $C063
                                    0x0A, 0x0A, 0x0A, 0x0A, //            ASL (four times)
                                    0x85, 0x11,             //            STA MINUTES
                                    0xAD, 0x62, 0xC0,       //            LDA $C062
                                    0x29, 0x0F,             //            AND #$0F
                                    0x05, 0x11,             //            ORA MINUTES
                                    0x85, 0x11,             //            STA MINUTES
                                    0xA9, 0x04,             //            LDA #$04
                                    0x8D, 0x6D, 0xC0,       //            STA $C06D
                                    0x8D, 0x6D, 0xC0,       //            STA $C06D
                                    0x8D, 0x6D, 0xC0 });    //            STA $C06D
            machine.GetCpu()->SetPC (kMain);

            for (int i = 0; i < kMaxSteps && machine.GetCpu()->GetPC() != kReadTimeEnd; i++)
            {
                machine.GetRunner().StepOne();
            }

            Assert::AreEqual ((int) kReadTimeEnd, (int) machine.GetCpu()->GetPC());
            Assert::AreEqual (0x37, (int) machine.GetMemoryBus().ReadByte (0x10));
            Assert::AreEqual (0x45, (int) machine.GetMemoryBus().ReadByte (0x11));
            Assert::AreEqual (0,    machine.GetMemoryBus().ReadByte (0xC06D) & 0x01, L"the program cleared HOLD");
        }
    }





    //  Bits 4 to 7 are the //c's, with a button in bit 7.
    TEST_METHOD (TheButtonsAreReadWithTheClock)
    {
        TestMachine  machine ("Apple2c", WithZRam (ZRam::Model::kUltra2));
        MemoryBus  & bus = machine.GetMemoryBus();



        machine.GetZRam()->SetTimeSource (&GetFixedTime);
        machine.PowerCycle();

        Assert::AreEqual (0x03, (int) bus.ReadByte (0xC061));
        machine.GetRefs().iieKeyboard->SetOpenApple (true);
        Assert::AreEqual (0x83, (int) bus.ReadByte (0xC061));
        machine.GetRefs().iieKeyboard->SetClosedApple (true);
        Assert::AreEqual (0x85, (int) bus.ReadByte (0xC062));
    }





    //  A reset doesn't change the clock's registers. Power-off clears HOLD.
    TEST_METHOD (APowerCycleClearsTheClocksHold)
    {
        TestMachine  machine ("Apple2c", WithZRam (ZRam::Model::kUltra2));
        MemoryBus  & bus = machine.GetMemoryBus();



        machine.PowerCycle();

        for (int i = 0; i < Oki6242::kWritesToStore; i++)
        {
            bus.WriteByte (0xC06D, 0x05);
        }

        machine.SoftReset();
        Assert::AreEqual (1, bus.ReadByte (0xC06D) & 0x0F);
        machine.PowerCycle();
        Assert::AreEqual (0, bus.ReadByte (0xC06D) & 0x0F);
    }





    //  With a model that has no clock, the //c's bits are read alone.
    TEST_METHOD (ModelsWithNoClock)
    {
        TestMachine  plain ("Apple2c");



        for (ZRam::Model model : { ZRam::Model::kUltra1, ZRam::Model::kZRam2 })
        {
            TestMachine  machine ("Apple2c", WithZRam (model));



            Assert::IsNull (machine.GetZRam()->GetClock());

            machine.PowerCycle();
            plain.PowerCycle();

            for (Word address = 0xC060; address <= 0xC06F; address++)
            {
                Assert::AreEqual ((int) plain.GetMemoryBus().ReadByte (address), (int) machine.GetMemoryBus().ReadByte (address));
            }
        }
    }

private:

    static constexpr Word  kMain = 0x0300;
    static constexpr Word  kZ80  = 0x1000;

    static constexpr Word      kBankSelect    = 0xC073;
    static constexpr Word      kBankTable     = 0x0380;
    static constexpr Word      kFindBanksEnd  = 0x033E;
    static constexpr Word      kReadTimeEnd   = 0x0356;
    static constexpr int       kMaxSteps      = 10000;
    static constexpr uint32_t  kPaddleTimeout = 5000;
    static constexpr int       kWidth         = 560;
    static constexpr int       kHeight        = 384;

    static std::function<void (MachineConfig &)> WithZRam (ZRam::Model model, int memoryKB = 256)
    {
        return [model, memoryKB] (MachineConfig & config) { config.zramModel = (int) model; config.zramKB = memoryKB; };
    }

    //  2026-12-09 13:45:37.
    static HostTime GetFixedTime()
    {
        HostTime  time;



        time.year   = 2026;
        time.month  = 12;
        time.day    = 9;
        time.hour   = 13;
        time.minute = 45;
        time.second = 37;

        return time;
    }

    static void SelectLanguageCardRam (MemoryBus & bus, Word address)
    {
        bus.ReadByte (address);
        bus.ReadByte (address);
    }

    //  RAMRD, RAMWRT, and ALTZP on, and the language card's RAM on.
    static void SelectAuxMemory (MemoryBus & bus)
    {
        bus.WriteByte (0xC003, 0);
        bus.WriteByte (0xC005, 0);
        bus.WriteByte (0xC009, 0);
        SelectLanguageCardRam (bus, 0xC083);
    }

    static void SelectMainMemory (MemoryBus & bus)
    {
        bus.WriteByte (0xC002, 0);
        bus.WriteByte (0xC004, 0);
        bus.WriteByte (0xC008, 0);
    }

    static void FillScreens (MemoryBus & bus, Byte text, Byte graphics)
    {
        for (Word address = 0x0400; address < 0x0800; address++)
        {
            bus.WriteByte (address, text);
        }

        for (Word address = 0x2000; address < 0x4000; address++)
        {
            bus.WriteByte (address, graphics);
        }
    }

    static bool IsFilledWith (MemoryBus & bus, Word page, Byte value)
    {
        bool  isFilled = true;



        for (Word i = 0; i < 0x100; i++)
        {
            isFilled = isFilled && bus.ReadByte ((Word) (page + i)) == value;
        }

        return isFilled;
    }

    static void Load (TestMachine & machine, Word address, const std::vector<Byte> & bytes)
    {
        for (Byte value : bytes)
        {
            machine.GetMemoryBus().WriteByte (address++, value);
        }
    }

    static void Step (TestMachine & machine, int count)
    {
        for (int i = 0; i < count; i++)
        {
            machine.GetRunner().StepOne();
        }
    }
};
