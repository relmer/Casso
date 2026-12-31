#include "Pch.h"

#include "EmuTests/ReverseSessionRig.h"
#include "HResultAssert.h"
#include "Core/MachineConfig.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Core/Z80StateSection.h"
#include "Machines/Apple2/Apple2c/ZRam.h"
#include "Machines/Apple2/Apple2e/PremiumSoftCard.h"
#include "Machines/Apple2/Common/HostClock.h"
#include "Machines/Apple2/Common/Z80Card.h"
#include "Shell/MachineStateStream.h"
#include "Z80/CpuZ80.h"
#include "Z80/TestZ80Bus.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Z80StateTests
//
//  The saved state of the cards with a Z80, and seeks back through a run on
//  them. Each machine runs a loop on both processors that stores a count in
//  main and auxiliary memory. With a Z-RAM Ultra 3, the loop also selects a
//  bank and reads the clock.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Z80StateTests)
{
public:

    TEST_METHOD (EveryZ80FieldRoundTrips)
    {
        TestZ80Bus         bus;
        CpuZ80             saved  (bus);
        CpuZ80             loaded (bus);
        Z80State           state  = MakeState();
        std::vector<Byte>  bytes;
        HRESULT            hr     = S_OK;



        saved.SetState (state);
        bytes = SaveZ80 (saved);

        {
            StateReader  reader (bytes);

            hr = Z80StateSection::Load (reader, loaded);
            AssertSucceeded (hr, L"Load");
            Assert::IsTrue (reader.IsAtEnd());
        }

        Assert::IsTrue (loaded.GetState() == state);
    }


    TEST_METHOD (AValueThatAZ80CantHaveFailsToLoad)
    {
        for (int test = 0; test < 2; test++)
        {
            TestZ80Bus         bus;
            CpuZ80             cpu   (bus);
            Z80State           state = MakeState();
            std::vector<Byte>  bytes;
            HRESULT            hr    = S_OK;



            state.pendingPrefix           = (test == 0) ? 0xCB : 0xDD;
            state.registers.interruptMode = (test == 1) ? 3    : 2;

            cpu.SetState (state);
            bytes = SaveZ80 (cpu);

            StateReader  reader (bytes);

            hr = Z80StateSection::Load (reader, cpu);
            Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr);
        }
    }


    //  A step can end between a DD or FD prefix and its instruction.
    TEST_METHOD (AZ80ContinuesFromAPendingPrefix)
    {
        TestZ80Bus         bus;
        CpuZ80             saved   (bus);
        CpuZ80             loaded  (bus);
        uint32_t           tStates = 0;
        std::vector<Byte>  bytes;
        HRESULT            hr      = S_OK;



        bus.Load (0, { 0xDD, 0xFD, 0x21, 0x34, 0x12 });      // LD IY,1234H after a DD

        hr = saved.Step (tStates);
        AssertSucceeded (hr, L"Step");

        bytes = SaveZ80 (saved);

        {
            StateReader  reader (bytes);

            hr = Z80StateSection::Load (reader, loaded);
            AssertSucceeded (hr, L"Load");
        }

        hr = loaded.Step (tStates);
        AssertSucceeded (hr, L"Step");

        Assert::AreEqual (0x1234, (int) loaded.GetRegisters().iy);
        Assert::AreEqual (5,      (int) loaded.GetRegisters().pc);
    }


    TEST_METHOD (ASoftCardMachineContinuesFromASavedState)
    {
        CheckContinues (Board::SoftCard);
    }


    TEST_METHOD (AZRamMachineContinuesFromASavedState)
    {
        CheckContinues (Board::ZRam);
    }


    TEST_METHOD (APremiumSoftCardMachineContinuesFromASavedState)
    {
        CheckContinues (Board::Premium);
    }


    //  With the Z80 stopped for a command, the 6502 reads its I register, and
    //  the time it ran over isn't added.
    TEST_METHOD (APremiumSoftCardIsSavedWhileItWaits)
    {
        TestMachine        saved  ("Apple2e", Configure (Board::Premium));
        TestMachine        loaded ("Apple2e", Configure (Board::Premium));
        PremiumSoftCard  * card   = saved.GetPremiumSoftCard();



        saved.PowerCycle();
        LoadBytes  (saved, kMain, { 0x4C, 0x00, 0x03 });       // JMP $0300
        LoadZ80Aux (saved,        { 0x3E, 0x85,                // LD A,85H
                                    0xED, 0x47,                // LD I,A
                                    0x18, 0xFE });             // JR $
        saved.GetCpu()->SetPC (kMain);
        card->WriteMemory (0x0400, 0x77);
        saved.GetMemoryBus().WriteByte (PremiumSoftCard::kRegisterAddress, kRunInverted);
        saved.GetRunner().RunCycles (100);
        Assert::IsFalse (card->IsRunning());

        Load (loaded, ReverseSessionRig::Save (saved));

        Assert::IsFalse  (loaded.GetPremiumSoftCard()->IsRunning());
        Assert::AreEqual (0x77, (int) loaded.GetPremiumSoftCard()->ReadMemory (0x0400));

        loaded.GetMemoryBus().WriteByte (0xC003, 0);           // RAMRD
        Assert::AreEqual (0x85, (int) loaded.GetMemoryBus().ReadByte (0x2000));
        Assert::AreEqual (4,    (int) loaded.GetPremiumSoftCard()->GetZ80().GetRegisters().pc);
    }


    //  A bank that the board doesn't have is a selection too.
    TEST_METHOD (TheSelectedBankIsRestored)
    {
        for (Byte bank : { (Byte) 0, (Byte) 1, (Byte) 4, (Byte) 9 })
        {
            TestMachine  saved  ("Apple2c", Configure (Board::ZRam));
            TestMachine  loaded ("Apple2c", Configure (Board::ZRam));



            saved.PowerCycle();
            saved.GetMemoryBus().WriteByte (0xC005, 0);
            saved.GetMemoryBus().WriteByte (0xC003, 0);
            saved.GetMemoryBus().WriteByte (kBankSelect, bank);
            saved.GetMemoryBus().WriteByte (0x2000, (Byte) (0x40 + bank));

            Load (loaded, ReverseSessionRig::Save (saved));

            Assert::AreEqual (bank == 9 ? 0xFF : 0x40 + bank, (int) loaded.GetMemoryBus().ReadByte (0x2000));
        }
    }


    TEST_METHOD (AStateFromAnotherBoardFailsToLoad)
    {
        TestMachine        saved   ("Apple2c", Configure (Board::ZRam));
        TestMachine        smaller ("Apple2c", [] (MachineConfig & config) { config.zramModel = (int) ZRam::Model::kUltra3; config.zramKB = 512; });
        TestMachine        plain   ("Apple2c");
        StateWriter        writer;
        HRESULT            hr      = S_OK;



        hr = saved.GetZRam()->SaveState (writer);
        AssertSucceeded (hr, L"SaveState");

        {
            StateReader  reader (writer.GetBytes());

            hr = smaller.GetZRam()->LoadState (reader);
            Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr);
        }

        for (TestMachine * machine : { &smaller, &plain })
        {
            std::vector<Byte>  state = ReverseSessionRig::Save (saved);
            StateReader        reader (state);

            hr = machine->GetStateStream().LoadState (reader);
            Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr);
        }
    }


    //  A keyframe's save copies only the pages written since the last one, so
    //  a write that isn't marked is missing from it.
    TEST_METHOD (AKeyframeHasEveryWriteOfTheZ80)
    {
        for (Board board : { Board::SoftCard, Board::ZRam, Board::Premium })
        {
            TestMachine  machine (GetMachineId (board), Configure (board));



            Prepare (machine, board);

            for (int i = 0; i < 4; i++)
            {
                StateWriter        sharing;
                StateWriter        whole;
                std::vector<Byte>  flat;
                HRESULT            hr = S_OK;



                machine.GetRunner().RunCycles (kRunCycles);

                sharing.SetSharing (true);
                hr = machine.GetStateStream().SaveState (sharing);
                AssertSucceeded (hr, L"SaveState");

                whole.SetKeyframe (true);
                hr = machine.GetStateStream().SaveState (whole);
                AssertSucceeded (hr, L"SaveState");

                sharing.FlattenInto (flat);
                Assert::IsTrue (flat == whole.GetBytes(), std::format (L"board {}, save {}", (int) board, i).c_str());
            }
        }
    }


    TEST_METHOD (ASeekBackOnASoftCard)
    {
        CheckSeeks (Board::SoftCard);
    }


    TEST_METHOD (ASeekBackOnAZRam)
    {
        CheckSeeks (Board::ZRam);
    }


    TEST_METHOD (ASeekBackOnAPremiumSoftCard)
    {
        CheckSeeks (Board::Premium);
    }


    //  The debugger's view of the auxiliary language card is the RAM that the
    //  Premium SoftCard has there.
    TEST_METHOD (TheDebuggersAuxiliaryLanguageCardIsThePremiumSoftCards)
    {
        TestMachine           machine ("Apple2e", Configure (Board::Premium));
        LanguageCard        * card    = machine.GetRefs().languageCard;
        const LanguageCard  * view    = card;
        const Byte          * memory  = machine.GetMmu()->GetAuxBuffer();



        Assert::IsTrue (card->GetBank1   (true) == memory + 0xC000);
        Assert::IsTrue (card->GetBank2   (true) == memory + 0xD000);
        Assert::IsTrue (card->GetHighRam (true) == memory + 0xE000);
        Assert::IsTrue (view->GetBank1   (true) == memory + 0xC000);
        Assert::IsTrue (view->GetBank2   (true) == memory + 0xD000);
        Assert::IsTrue (view->GetHighRam (true) == memory + 0xE000);

        machine.PowerCycle();
        machine.GetMemoryBus().WriteByte (0xC009, 0);          // ALTZP
        machine.GetMemoryBus().ReadByte  (0xC08B);             // bank 1, twice for writes
        machine.GetMemoryBus().ReadByte  (0xC08B);
        machine.GetMemoryBus().WriteByte (0xD123, 0x5A);
        machine.GetMemoryBus().WriteByte (0xE123, 0xA5);
        Assert::AreEqual (0x5A, (int) card->GetBank1   (true)[0x123]);
        Assert::AreEqual (0xA5, (int) card->GetHighRam (true)[0x123]);
    }


private:

    enum class Board
    {
        SoftCard,
        ZRam,
        Premium,
    };

    struct Sample
    {
        uint64_t  position = 0;
        uint64_t  cycle    = 0;
        uint64_t  checksum = 0;
    };

    static constexpr Word      kMain        = 0x0300;
    static constexpr Word      kZ80         = 0x1000;     // the Z80's address 0 on a SoftCard and a Z-RAM
    static constexpr Word      kBankSelect  = 0xC073;
    static constexpr Byte      kRunInverted = PremiumSoftCard::kRun | PremiumSoftCard::kNotReset | PremiumSoftCard::kInvertAddress;
    static constexpr uint64_t  kRunCycles   = 4999;
    static constexpr uint64_t  kSliceCycles = 3001;
    static constexpr size_t    kSlices      = 60;
    static constexpr size_t    kSampleEvery = 4;
    static constexpr size_t    kShuffle     = 7;


    static std::string GetMachineId (Board board)
    {
        return board == Board::ZRam ? "Apple2c" : "Apple2e";
    }


    static std::function<void (MachineConfig &)> Configure (Board board)
    {
        return [board] (MachineConfig & config)
        {
            SlotConfig  slot;



            config.slots.clear();

            if (board == Board::SoftCard)
            {
                slot.slot   = 4;
                slot.device = kpszSoftCardDevice;

                config.slots.push_back (slot);
            }
            else if (board == Board::ZRam)
            {
                config.zramModel = (int) ZRam::Model::kUltra3;
                config.zramKB    = 256;
            }
            else
            {
                config.auxCard = kpszPremiumSoftCard;
            }
        };
    }


    static HostTime MakeTime (int64_t secondsLater)
    {
        HostTime  start;



        start.year   = 2026;
        start.month  = 12;
        start.day    = 9;
        start.hour   = 13;
        start.minute = 45;

        return HostClock::FromSeconds (HostClock::ToSeconds (start) + secondsLater, 0);
    }


    static Z80State MakeState()
    {
        Z80State  state;



        state.registers.af            = 0x0102;
        state.registers.bc            = 0x0304;
        state.registers.de            = 0x0506;
        state.registers.hl            = 0x0708;
        state.registers.afAlt         = 0x090A;
        state.registers.bcAlt         = 0x0B0C;
        state.registers.deAlt         = 0x0D0E;
        state.registers.hlAlt         = 0x0F10;
        state.registers.ix            = 0x1112;
        state.registers.iy            = 0x1314;
        state.registers.sp            = 0x1516;
        state.registers.pc            = 0x1718;
        state.registers.wz            = 0x191A;
        state.registers.i             = 0x1B;
        state.registers.r             = 0x1C;
        state.registers.q             = 0x1D;
        state.registers.interruptMode = 2;
        state.registers.iff1          = true;
        state.registers.iff2          = true;
        state.registers.isHalted      = true;
        state.registers.isEiPending   = true;
        state.pendingPrefix           = 0xFD;
        state.totalTStates            = 0x2122232425262728;
        state.isIntAsserted           = true;
        state.isNmiAsserted           = true;
        state.isNmiPending            = true;
        state.isIff2InParity          = true;

        return state;
    }


    static std::vector<Byte> SaveZ80 (const CpuZ80 & cpu)
    {
        StateWriter  writer;
        HRESULT      hr     = Z80StateSection::Save (writer, cpu);



        AssertSucceeded (hr, L"Save");

        return writer.GetBytes();
    }


    static void LoadBytes (TestMachine & machine, Word address, const std::vector<Byte> & bytes)
    {
        for (Byte value : bytes)
        {
            machine.GetMemoryBus().WriteByte (address++, value);
        }
    }


    //  At the Premium SoftCard's Z80 address 0.
    static void LoadZ80Aux (TestMachine & machine, const std::vector<Byte> & bytes)
    {
        Word  address = 0;



        for (Byte value : bytes)
        {
            machine.GetPremiumSoftCard()->WriteMemory (address++, value);
        }
    }


    static void Load (TestMachine & machine, const std::vector<Byte> & state)
    {
        StateReader  reader (state);
        HRESULT      hr     = machine.GetStateStream().LoadState (reader);



        AssertSucceeded (hr, L"LoadState");
    }


    static void Prepare (TestMachine & machine, Board board)
    {
        machine.PowerCycle();

        if (board == Board::Premium)
        {
            LoadBytes (machine, kMain, { 0xE6, 0x02,                // 0300  INC $02
                                         0xA5, 0x02,                // 0302  LDA $02
                                         0x8D, 0x00, 0x20,          // 0304  STA $2000
                                         0x8D, 0x05, 0xC0,          // 0307  STA $C005    RAMWRT on
                                         0x8D, 0x00, 0x04,          // 030A  STA $0400
                                         0x8D, 0x04, 0xC0,          // 030D  STA $C004    RAMWRT off
                                         0x4C, 0x00, 0x03 });       // 0310  JMP $0300
            LoadZ80Aux (machine,       { 0x26, 0x40,                // 0000  LD H,40H
                                         0x3C,                      // 0002  INC A
                                         0x32, 0x10, 0x04,          // 0003  LD (0410H),A
                                         0x77,                      // 0006  LD (HL),A
                                         0xDD, 0x34, 0x20,          // 0007  INC (IX+20H)
                                         0x2C,                      // 000A  INC L
                                         0x18, 0xF5 });             // 000B  JR 0002H

            machine.GetMemoryBus().WriteByte (PremiumSoftCard::kRegisterAddress, kRunInverted);
        }
        else
        {
            Byte  page = (board == Board::ZRam) ? 0xC7 : 0xC4;



            LoadBytes (machine, kMain, { 0xE6, 0x02,                // 0300  INC $02
                                         0xA5, 0x02,                // 0302  LDA $02
                                         0x29, 0x07,                // 0304  AND #$07
                                         0x8D, 0x73, 0xC0,          // 0306  STA $C073    a bank, or one that isn't there
                                         0x8D, 0x05, 0xC0,          // 0309  STA $C005    RAMWRT on
                                         0x8D, 0x00, 0x20,          // 030C  STA $2000
                                         0x8D, 0x04, 0xC0,          // 030F  STA $C004    RAMWRT off
                                         0xAD, 0x60, 0xC0,          // 0312  LDA $C060    the clock's seconds
                                         0x8D, 0x01, 0x20,          // 0315  STA $2001
                                         0x8D, 0x00, page,          // 0318  the Z80 runs
                                         0x4C, 0x00, 0x03 });       // 031B  JMP $0300
            LoadBytes (machine, kZ80,  { 0x3C,                      // 0000  INC A
                                         0x32, 0x00, 0x30,          // 0001  LD (3000H),A
                                         0x26, 0x40,                // 0004  LD H,40H
                                         0x77,                      // 0006  LD (HL),A
                                         0x2C,                      // 0007  INC L
                                         0x32, 0x00, (Byte) (page + 0x20),   // 0008  the 6502 runs
                                         0x18, 0xF3 });             // 000B  JR 0000H
        }

        machine.GetCpu()->SetPC (kMain);
    }


    //  A machine that loads a state runs on exactly as the one that saved it.
    static void CheckContinues (Board board)
    {
        TestMachine        saved  (GetMachineId (board), Configure (board));
        TestMachine        loaded (GetMachineId (board), Configure (board));
        std::vector<Byte>  middle;
        std::vector<Byte>  last;



        for (TestMachine * machine : { &saved, &loaded })
        {
            if (machine->GetZRam() != nullptr)
            {
                machine->GetZRam()->SetTimeSource ([] { return MakeTime (0); });
            }
        }

        Prepare (saved, board);
        saved.GetRunner().RunCycles (kRunCycles);
        middle = ReverseSessionRig::Save (saved);

        saved.GetRunner().RunCycles (kRunCycles);
        last = ReverseSessionRig::Save (saved);

        Load (loaded, middle);
        Assert::IsTrue (ReverseSessionRig::Save (loaded) == middle, L"the state that was loaded");

        loaded.GetRunner().RunCycles (kRunCycles);
        Assert::IsTrue (ReverseSessionRig::Save (loaded) == last,   L"the state after the run");
        Assert::IsTrue (middle != last);
    }


    static Sample TakeSample (MachineHost & machine)
    {
        return { machine.GetRunner().GetPosition(), machine.GetCpu()->GetTotalCycles(), ReverseSessionRig::Checksum (machine) };
    }


    //  The clock's time moves a second at every read, and the host's time is
    //  another one during the seeks.
    static void CheckSeeks (Board board)
    {
        TestMachine          machine    (GetMachineId (board), Configure (board));
        ReverseController    controller (machine);
        std::vector<Sample>  samples;
        Sample               actual;
        ReverseResult        result;
        int64_t              reads      = 0;
        HRESULT              hr         = S_OK;



        if (machine.GetZRam() != nullptr)
        {
            machine.GetZRam()->SetTimeSource ([&reads] { return MakeTime (reads++); });
        }

        Prepare (machine, board);

        hr = controller.Start (ReverseSessionRig::MakeSettings (1));
        AssertSucceeded (hr, L"Start");

        for (size_t slice = 0; slice < kSlices; slice++)
        {
            if (slice % kSampleEvery == 0)
            {
                samples.push_back (TakeSample (machine));
            }

            machine.GetRunner().RunCycles (kSliceCycles);
        }

        samples.push_back (TakeSample (machine));

        if (machine.GetZRam() != nullptr)
        {
            Assert::IsTrue (reads > 2, L"the program reads the clock");
            machine.GetZRam()->SetTimeSource ([] { return MakeTime (1'000'007); });
        }

        for (size_t i = 0; i < samples.size(); i++)
        {
            const Sample  & sample = samples[(i * kShuffle) % samples.size()];



            hr = controller.GetSeeker().SeekToCycle (sample.cycle, result);
            AssertSucceeded (hr, L"SeekToCycle");

            actual = TakeSample (machine);

            Assert::AreEqual (sample.position, actual.position, L"the position");
            Assert::AreEqual (sample.cycle,    actual.cycle,    L"the cycle");
            Assert::AreEqual (sample.checksum, actual.checksum, std::format (L"the state at position {}", sample.position).c_str());
        }
    }
};
