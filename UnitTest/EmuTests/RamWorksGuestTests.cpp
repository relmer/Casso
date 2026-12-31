#include "Pch.h"

#include "GuestProgramRig.h"
#include "GuestRun.h"
#include "ProDosMliGuest.h"
#include "ReverseSessionRig.h"
#include "TestMachine.h"
#include "Core/MachineConfig.h"
#include "Devices/RamDevice.h"
#include "Machines/Apple2/Apple2e/RamWorksCard.h"
#include "Machines/Apple2/Common/MemoryExpansionCard.h"
#include "Video/VideoOutput.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RamWorksGuestTests
//
//  Programs on a //e with a RamWorks: one that looks for its banks, one that
//  runs in them, and ones that don't use it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RamWorksGuestTests)
{
public:

    static constexpr int       kMemoryKB       = 1024;
    static constexpr Word      kProgram        = 0x0800;
    static constexpr Word      kFound          = 0x0300;      // one byte for each bank number tested, 1 for a bank found
    static constexpr Word      kDone           = 0x0380;
    static constexpr int       kBanksTested    = 0x80;
    static constexpr uint64_t  kProgramCap     = 1'000'000ULL;

    static constexpr const char *  kMachines[] = { "Apple2e", "Apple2eEnhanced" };


    static std::function<void (MachineConfig &)>  AddCard (int memoryKB)
    {
        return [memoryKB] (MachineConfig & config)
        {
            config.auxCard     = kpszRamWorksDevice;
            config.auxMemoryKB = memoryKB;
        };
    }


    static void Run (TestMachine & machine, const std::vector<Byte> & code)
    {
        machine.PowerCycle();
        ProDosMliGuest::Poke (machine, kProgram, code);
        ProDosMliGuest::Poke (machine, kDone,    { 0 });
        machine.GetCpu()->SetPC (kProgram);

        GuestRun::RunUntil (machine, [&machine] () { return machine.GetMemoryBus().ReadByte (kDone) != 0; }, kProgramCap, L"the program ends");
    }


    //  The manual's method, page 47: store each bank's number in the bank
    //  through the alternate zero page, from the highest number down, then
    //  compare. The write to $C076 between a bank's selection and its check
    //  must not change the bank.
    static const std::vector<Byte> & GetBankFinder()
    {
        static const std::vector<Byte>  s_code =
        {
            0x78,                   // 0800  SEI
            0x8D, 0x09, 0xC0,       // 0801  STA $C009    ALTZP on
            0xA2, 0x7F,             // 0804  LDX #$7F
            0x8E, 0x73, 0xC0,       // 0806  STX $C073
            0x8E, 0x76, 0xC0,       // 0809  STX $C076
            0x86, 0x00,             // 080C  STX $00
            0xCA,                   // 080E  DEX
            0x10, 0xF5,             // 080F  BPL $0806
            0xA2, 0x00,             // 0811  LDX #$00
            0x8E, 0x73, 0xC0,       // 0813  STX $C073
            0xA9, 0x5A,             // 0816  LDA #$5A
            0x8D, 0x76, 0xC0,       // 0818  STA $C076
            0xA0, 0x00,             // 081B  LDY #$00
            0xE4, 0x00,             // 081D  CPX $00
            0xD0, 0x01,             // 081F  BNE $0822
            0xC8,                   // 0821  INY
            0x98,                   // 0822  TYA
            0x9D, 0x00, 0x03,       // 0823  STA $0300,X
            0xE8,                   // 0826  INX
            0x10, 0xEA,             // 0827  BPL $0813
            0xA9, 0x00,             // 0829  LDA #$00
            0x8D, 0x73, 0xC0,       // 082B  STA $C073
            0x8D, 0x08, 0xC0,       // 082E  STA $C008    ALTZP off
            0xA9, 0x01,             // 0831  LDA #$01
            0x8D, 0x80, 0x03,       // 0833  STA $0380
            0x4C, 0x36, 0x08,       // 0836  JMP $0836
        };



        return s_code;
    }


    static void AssertFinds (const char * machineId, int memoryKB)
    {
        TestMachine        machine (machineId, AddCard (memoryKB));
        std::vector<Byte>  banks   = RamWorksCard::GetBankNumbers (memoryKB);
        std::vector<Byte>  found;



        Run (machine, GetBankFinder());

        for (int bank = 0; bank < kBanksTested; bank++)
        {
            if (machine.GetMemoryBus().ReadByte (static_cast<Word> (kFound + bank)) != 0)
            {
                found.push_back (static_cast<Byte> (bank));
            }
        }

        Assert::IsTrue (found == banks, std::format (L"{} KB: the program finds {} banks", memoryKB, found.size()).c_str());
    }


    TEST_METHOD (AProgramFindsTheBanksOfEachSize)
    {
        for (const char * machineId : kMachines)
        {
            for (int memoryKB : RamWorksCard::GetMemorySizes())
            {
                AssertFinds (machineId, memoryKB);
            }
        }
    }


    //  Without the card, every number selects the //e's 64 KB, which has the
    //  last number stored, 0.
    TEST_METHOD (WithoutTheCardAProgramFindsBank0)
    {
        TestMachine  machine ("Apple2e");



        Run (machine, GetBankFinder());

        for (int bank = 0; bank < kBanksTested; bank++)
        {
            Assert::AreEqual<int> (bank == 0 ? 1 : 0, machine.GetMemoryBus().ReadByte (static_cast<Word> (kFound + bank)));
        }
    }


    //  A program with the same code in two banks switches from one to the
    //  other. The instruction after the switch is from the new bank.
    TEST_METHOD (AProgramInOneBankSwitchesToAnother)
    {
        constexpr Word           kInBank = 0x6000;
        const std::vector<Byte>  bank1   =
        {
            0xA9, 0x02,             // 6000  LDA #$02
            0x8D, 0x73, 0xC0,       // 6002  STA $C073
            0xA9, 0x11,             // 6005  LDA #$11     bank 1's
            0x8D, 0x80, 0x03,       // 6007  STA $0380
            0x4C, 0x0A, 0x60,       // 600A  JMP $600A
        };
        std::vector<Byte>        bank2   = bank1;
        TestMachine              machine ("Apple2e", AddCard (kMemoryKB));
        MemoryBus              & bus     = machine.GetMemoryBus();



        bank2[6] = 0x22;

        machine.PowerCycle();
        ProDosMliGuest::Poke (machine, kDone, { 0 });

        bus.WriteByte (0xC005, 0);
        bus.WriteByte (RamWorksCard::kBankRegister, 2);
        ProDosMliGuest::Poke (machine, kInBank, bank2);
        bus.WriteByte (RamWorksCard::kBankRegister, 1);
        ProDosMliGuest::Poke (machine, kInBank, bank1);
        bus.WriteByte (0xC004, 0);

        bus.WriteByte (0xC003, 0);
        machine.GetCpu()->SetPC (kInBank);
        GuestRun::RunUntilPc (machine, 0x600A, kProgramCap, L"the program ends");
        bus.WriteByte (0xC002, 0);

        Assert::AreEqual<int> (0x22, bus.ReadByte (kDone), L"bank 2's instruction ran after the switch");
    }


    //  A text mode redraws only the rows that changed since it last drew into
    //  the same buffer, so a test draws into one buffer.
    static const std::vector<uint32_t> &  Render (TestMachine & machine, std::vector<uint32_t> & pixels)
    {
        constexpr int  kWidth  = 560;
        constexpr int  kHeight = 384;



        pixels.resize (static_cast<size_t> (kWidth) * kHeight);

        machine.GetBuilder().SelectVideoMode();
        Assert::IsNotNull (machine.GetRefs().activeVideoMode);

        machine.GetRefs().activeVideoMode->Render (machine.GetRefs().mainRamDev->GetData(), pixels.data(), kWidth, kHeight);

        return pixels;
    }


    //  The picture with bank 5 selected, before and after writes to bank 5,
    //  is the picture with bank 0 selected.
    static void AssertPictureIsFromBank0 (const std::vector<Word> & display, Word first, Word last)
    {
        TestMachine            machine ("Apple2eEnhanced", AddCard (kMemoryKB));
        MemoryBus            & bus     = machine.GetMemoryBus();
        std::vector<uint32_t>  pixels;
        std::vector<uint32_t>  before;



        machine.PowerCycle();

        for (Word address : display)
        {
            bus.WriteByte (address, 0);
        }

        for (Word offset = first; offset <= last; offset++)
        {
            bus.WriteByte (0xC004, 0);
            bus.WriteByte (offset, static_cast<Byte> (offset * 7));
            bus.WriteByte (0xC005, 0);
            bus.WriteByte (offset, static_cast<Byte> (offset * 13));
        }

        before = Render (machine, pixels);

        bus.WriteByte (RamWorksCard::kBankRegister, 5);
        Assert::IsTrue (before == Render (machine, pixels), L"a bank's selection doesn't change the picture");

        for (Word offset = first; offset <= last; offset++)
        {
            bus.WriteByte (offset, 0x55);
        }

        Assert::IsTrue (before == Render (machine, pixels), L"writes to bank 5 don't change the picture");

        bus.WriteByte (RamWorksCard::kBankRegister, 0);

        for (Word offset = first; offset <= last; offset++)
        {
            bus.WriteByte (offset, 0x55);
        }

        Assert::IsFalse (before == Render (machine, pixels), L"writes to bank 0 change the picture");
    }


    TEST_METHOD (EightyColumnTextIsFromBank0)
    {
        AssertPictureIsFromBank0 ({ 0xC00D, 0xC051, 0xC054 }, 0x0400, 0x07FF);
    }


    TEST_METHOD (DoubleHiResIsFromBank0)
    {
        AssertPictureIsFromBank0 ({ 0xC00D, 0xC050, 0xC052, 0xC054, 0xC057, 0xC05E }, 0x2000, 0x3FFF);
    }


    //  The boot's registers, main memory, bank 0 and screen, with the disk's
    //  program ended.
    static void AssertBootIsTheSame (const char * machineId)
    {
        std::vector<Byte>             image     = GuestProgramRig::MakeProDosDisk();
        std::unique_ptr<TestMachine>  with      = std::make_unique<TestMachine> (machineId, AddCard (kMemoryKB));
        std::unique_ptr<TestMachine>  plain     = std::make_unique<TestMachine> (machineId);
        std::vector<std::string>      withRows;
        std::vector<std::string>      plainRows;
        constexpr size_t              kMainSize = 0xC000;
        constexpr size_t              kAuxSize  = 0x10000;



        GuestProgramRig::WriteProDosBasic (image, "STARTUP", std::format ("10 PRINT CHR$(4)\"CATALOG\"\n"
                                                                          "20 {}\n", GuestProgramRig::kSign));

        for (TestMachine * machine : { with.get(), plain.get() })
        {
            GuestSession::Mount             (*machine, image);
            GuestProgramRig::RunUntilSigned (*machine, L"STARTUP ends");
        }

        GuestSession::CollectRows (*with,  withRows);
        GuestSession::CollectRows (*plain, plainRows);

        Assert::AreEqual (plain->GetCpu()->GetTotalCycles(), with->GetCpu()->GetTotalCycles(), L"the cycles that ran");
        Assert::AreEqual<int> (plain->GetCpu()->GetPC(), with->GetCpu()->GetPC());
        Assert::IsTrue (plainRows == withRows, L"the screen");
        Assert::IsTrue (std::equal (plain->GetRefs().mainRamDev->GetData(), plain->GetRefs().mainRamDev->GetData() + kMainSize, with->GetRefs().mainRamDev->GetData()), L"main memory");
        Assert::IsTrue (std::equal (plain->GetMmu()->GetAuxBuffer(), plain->GetMmu()->GetAuxBuffer() + kAuxSize, with->GetMmu()->GetAuxBuffer()), L"bank 0");
        Assert::AreEqual<size_t> ((kMemoryKB / RamWorksCard::kBankKB - 1) * kAuxSize, with->GetMmu()->GetAuxBankRam().size(), L"the card is installed");
    }


    TEST_METHOD (Apple2e_ABootIsTheSameWithTheCard)
    {
        AssertBootIsTheSame ("Apple2e");
    }


    TEST_METHOD (Apple2eEnhanced_ABootIsTheSameWithTheCard)
    {
        AssertBootIsTheSame ("Apple2eEnhanced");
    }


    //  ProDOS's 64 KB RAM disk, in slot 3 drive 2, is in bank 0.
    TEST_METHOD (TheProDosRamDiskWorks)
    {
        using Guest = ProDosMliGuest;

        constexpr Byte    kUnit       = 0xB0;
        constexpr Byte    kReadBlock  = 0x80;
        constexpr Byte    kWriteBlock = 0x81;
        constexpr Byte    kBlock      = 0x20;
        constexpr size_t  kBlockSize  = 512;
        FakeDiskFileIo    io;
        std::vector<Byte>             contents   (kBlockSize);
        std::vector<Byte>             parameters = { 3, kUnit, Guest::LowByte (Guest::kBuffer), Guest::HighByte (Guest::kBuffer), kBlock, 0 };
        std::unique_ptr<TestMachine>  machine    = Guest::MakeHardDiskMachine (io, "Apple2eEnhanced", Guest::MakeVolume(), AddCard (kMemoryKB));



        for (size_t i = 0; i < kBlockSize; i++)
        {
            contents[i] = static_cast<Byte> (i * 3 + 1);
        }

        Guest::Boot (*machine);
        Assert::AreEqual (Byte (0), Guest::Call (*machine, Guest::kOnLine, { 2, kUnit, Guest::LowByte (Guest::kBuffer), Guest::HighByte (Guest::kBuffer) }), L"ON_LINE");
        Assert::IsTrue (GuestSession::GuestBytesAt (*machine, Guest::kBuffer + 1, 3) == std::vector<Byte> { 'R', 'A', 'M' }, L"the volume is /RAM");

        Guest::Poke (*machine, Guest::kBuffer, contents);
        Assert::AreEqual (Byte (0), Guest::Call (*machine, kWriteBlock, parameters), L"WRITE_BLOCK");

        Guest::Poke (*machine, Guest::kBuffer, std::vector<Byte> (kBlockSize, 0));
        Assert::AreEqual (Byte (0), Guest::Call (*machine, kReadBlock, parameters), L"READ_BLOCK");
        Assert::IsTrue (GuestSession::GuestBytesAt (*machine, Guest::kBuffer, kBlockSize) == contents);
        Assert::AreEqual<int> (0, machine->GetMmu()->GetAuxBank());
    }


    static void AssertSelfTestPasses (const char * machineId, const std::string & passed)
    {
        constexpr uint64_t  kStartCap = 5'000'000ULL;
        constexpr uint64_t  kTestCap  = 60'000'000ULL;
        TestMachine         machine (machineId, TestMachine::Video::Timed, AddCard (kMemoryKB));



        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);
        GuestRun::RunUntilText (machine, "Apple", kStartCap, L"the ROM's banner");

        machine.GetRefs().iieKeyboard->HoldAppleKeysThroughReset (false, true);
        machine.SoftReset();

        GuestRun::RunUntilText (machine, passed, kTestCap, L"the self-test passes");
    }


    TEST_METHOD (Apple2e_TheSelfTestPasses)
    {
        AssertSelfTestPasses ("Apple2e", "KERNEL OK");
    }


    TEST_METHOD (Apple2eEnhanced_TheSelfTestPasses)
    {
        AssertSelfTestPasses ("Apple2eEnhanced", "System OK");
    }


    //  The two memory cards are separate: writing the slot card's
    //  registers doesn't change the banks.
    TEST_METHOD (ASlotMemoryCardWorksBesideIt)
    {
        constexpr int  kSlot = 4;
        TestMachine    machine ("Apple2e", [] (MachineConfig & config)
        {
            SlotConfig  slot;



            slot.slot     = kSlot;
            slot.device   = kpszMemoryExpansionDevice;
            slot.memoryKB = MemoryExpansionCard::kMinMemoryKB;

            std::erase_if (config.slots, [] (const SlotConfig & s) { return s.slot == kSlot; });
            config.slots.push_back (slot);
            AddCard (kMemoryKB) (config);
        });
        MemoryBus    & bus = machine.GetMemoryBus();



        Run (machine, GetBankFinder());
        Assert::AreEqual<int> (1, bus.ReadByte (kFound + 0x0F));
        Assert::AreEqual<int> (0, bus.ReadByte (kFound + 0x10));

        bus.ReadByte  (0xC400);
        bus.WriteByte (0xC0C0, 0);
        bus.WriteByte (0xC0C1, 0);
        bus.WriteByte (0xC0C2, 0);
        bus.WriteByte (0xC0C3, 0x5A);
        bus.WriteByte (0xC0C0, 0);
        Assert::AreEqual<int> (0x5A, bus.ReadByte (0xC0C3));
    }


    TEST_METHOD (OnlyThe2eHasTheCard)
    {
        for (const char * machineId : { "Apple2Plus", "Apple2c", "Apple2cPlus" })
        {
            TestMachine  machine (machineId, AddCard (kMemoryKB));



            Assert::IsTrue (machine.GetMmu() == nullptr || machine.GetMmu()->GetAuxBankRam().empty());
        }
    }


    TEST_METHOD (TheSettingsPickTheCardAndItsSize)
    {
        auto  getBytes = [] (const char * card, int memoryKB)
        {
            TestMachine  machine ("Apple2e", [card, memoryKB] (MachineConfig & config)
            {
                config.auxCard     = card;
                config.auxMemoryKB = memoryKB;
            });



            return machine.GetMmu()->GetAuxBankRam().size() / 1024;
        };



        Assert::AreEqual<size_t> (0,         getBytes ("",                 kMemoryKB), L"no card");
        Assert::AreEqual<size_t> (0,         getBytes ("another-card",     kMemoryKB), L"a card Casso doesn't have");
        Assert::AreEqual<size_t> (1024 - 64, getBytes (kpszRamWorksDevice, 0),         L"no size");
        Assert::AreEqual<size_t> (1536 - 64, getBytes (kpszRamWorksDevice, 2048),      L"a size that isn't listed");
    }
};
