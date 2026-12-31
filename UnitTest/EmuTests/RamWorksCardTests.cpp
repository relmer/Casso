#include "Pch.h"

#include "RamWorksBoard.h"
#include "Core/Prng.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RamWorksCardTests
//
//  The RamWorks III's banks through each switch that routes the processor to
//  auxiliary memory, its bank register, its sizes, and what a reset and a power
//  cycle do. The values checked are from the RamWorks III and RamWorks basic
//  User's Manual, v1.41, chapter 6, and US patent 4,601,018.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RamWorksCardTests)
{
public:

    static constexpr int       kMemoryKB = 1024;
    static constexpr uint64_t  kSeed     = 0x1234;
    static constexpr Byte      kNoRam    = 0xFF;

    static constexpr Byte      kBanks[]  = { 0x00, 0x01, 0x05, 0x0F };


    //  An address, the switches that route it to auxiliary memory, and the
    //  language card reads that turn its RAM on.
    struct Path
    {
        const wchar_t      * label;
        Word                 address;
        std::vector<Word>    on;
        std::vector<Word>    off;
        std::vector<Word>    languageCard;
    };


    static const std::vector<Path> & GetPaths()
    {
        static const std::vector<Path>  s_paths =
        {
            { L"RAMRD and RAMWRT, $0200",   0x0200, { 0xC003, 0xC005 },                 { 0xC002, 0xC004 },                 {} },
            { L"RAMRD and RAMWRT, $BFFF",   0xBFFF, { 0xC003, 0xC005 },                 { 0xC002, 0xC004 },                 {} },
            { L"RAMRD and RAMWRT, $0400",   0x0400, { 0xC003, 0xC005 },                 { 0xC002, 0xC004 },                 {} },
            { L"RAMRD and RAMWRT, $2000",   0x2000, { 0xC003, 0xC005 },                 { 0xC002, 0xC004 },                 {} },
            { L"ALTZP, the zero page",      0x0000, { 0xC009 },                         { 0xC008 },                         {} },
            { L"ALTZP, the stack",          0x01FF, { 0xC009 },                         { 0xC008 },                         {} },
            { L"80STORE and PAGE2, $07FF",  0x07FF, { 0xC001, 0xC055 },                 { 0xC000, 0xC054 },                 {} },
            { L"80STORE and HIRES, $3FFF",  0x3FFF, { 0xC001, 0xC057, 0xC055 },         { 0xC000, 0xC056, 0xC054 },         {} },
            { L"$D000 bank 1",              0xD000, { 0xC009 },                         { 0xC008 },                         { 0xC08B, 0xC08B } },
            { L"$D000 bank 2",              0xDFFF, { 0xC009 },                         { 0xC008 },                         { 0xC083, 0xC083 } },
            { L"$E000-$FFFF",               0xFFFF, { 0xC009 },                         { 0xC008 },                         { 0xC083, 0xC083 } },
        };



        return s_paths;
    }


    static void ReadAll (RamWorksBoard & board, const std::vector<Word> & addresses)
    {
        for (Word address : addresses)
        {
            board.bus.ReadByte (address);
        }
    }


    TEST_METHOD (EachSwitchUsesTheSelectedBank)
    {
        constexpr Byte  kMainValue = 0xEE;



        for (const Path & path : GetPaths())
        {
            RamWorksBoard  board (kMemoryKB);



            ReadAll (board, path.languageCard);
            board.bus.WriteByte (path.address, kMainValue);
            board.Touch (path.on);

            for (Byte bank : kBanks)
            {
                board.Select (bank);
                board.bus.WriteByte (path.address, static_cast<Byte> (0xA0 | bank));
            }

            for (Byte bank : kBanks)
            {
                board.Select (bank);
                Assert::AreEqual<int> (0xA0 | bank, board.bus.ReadByte (path.address), std::format (L"{}: bank {} has the byte written there", path.label, bank).c_str());
            }

            board.Touch (path.off);
            Assert::AreEqual<int> (kMainValue, board.bus.ReadByte (path.address), std::format (L"{}: main memory isn't written", path.label).c_str());
        }
    }


    //  The two $D000 banks and the rest of a bank are different memory.
    TEST_METHOD (TheLanguageCardBanksAreSeparate)
    {
        RamWorksBoard  board (kMemoryKB);



        board.Select (5);
        board.Touch  ({ 0xC003, 0xC005, 0xC009 });

        ReadAll (board, { 0xC08B, 0xC08B });
        board.bus.WriteByte (0xD123, 0x11);
        ReadAll (board, { 0xC083, 0xC083 });
        board.bus.WriteByte (0xD123, 0x22);
        board.bus.WriteByte (0xE123, 0x33);
        board.bus.WriteByte (0x0123, 0x44);
        board.bus.WriteByte (0xBFFF, 0x55);

        Assert::AreEqual<int> (0x22, board.bus.ReadByte (0xD123), L"$D000 bank 2");
        Assert::AreEqual<int> (0x33, board.bus.ReadByte (0xE123), L"$E000-$FFFF");
        Assert::AreEqual<int> (0x44, board.bus.ReadByte (0x0123), L"the stack");
        Assert::AreEqual<int> (0x55, board.bus.ReadByte (0xBFFF), L"$0200-$BFFF");

        ReadAll (board, { 0xC08B, 0xC08B });
        Assert::AreEqual<int> (0x11, board.bus.ReadByte (0xD123), L"$D000 bank 1");
    }


    //  RAMRD routes reads and RAMWRT routes writes.
    TEST_METHOD (ReadsAndWritesAreRoutedSeparately)
    {
        constexpr Word  kAddress = 0x6000;
        RamWorksBoard   board (kMemoryKB);



        board.bus.WriteByte (kAddress, 0x11);
        board.Select (5);

        board.Touch ({ 0xC005 });
        board.bus.WriteByte (kAddress, 0x55);
        Assert::AreEqual<int> (0x11, board.bus.ReadByte (kAddress), L"with RAMWRT only, a read is from main memory");

        board.Touch ({ 0xC004, 0xC003 });
        board.bus.WriteByte (kAddress, 0x22);
        Assert::AreEqual<int> (0x55, board.bus.ReadByte (kAddress), L"with RAMRD only, a read is from the bank");

        board.Touch ({ 0xC002 });
        Assert::AreEqual<int> (0x22, board.bus.ReadByte (kAddress), L"with RAMRD only, a write is to main memory");
    }


    TEST_METHOD (ABankThatIsNotInstalledReadsFFAndDropsWrites)
    {
        for (const Path & path : GetPaths())
        {
            RamWorksBoard      board (kMemoryKB);
            std::vector<Byte>  before;



            ReadAll (board, path.languageCard);
            board.Touch  (path.on);
            board.Select (RamWorksBoard::kNotInstalled);
            before = board.GetAllMemory();

            Assert::IsFalse (board.mmu.IsAuxBankInstalled());
            Assert::AreEqual<int> (kNoRam, board.bus.ReadByte (path.address), path.label);

            board.bus.WriteByte (path.address, 0x5A);
            Assert::AreEqual<int> (kNoRam, board.bus.ReadByte (path.address), path.label);
            Assert::IsTrue (before == board.GetAllMemory(), std::format (L"{}: no memory is written", path.label).c_str());
        }
    }


    TEST_METHOD (WritesToFourAddressesSelectABank)
    {
        RamWorksBoard  board (kMemoryKB);
        RamWorksBoard  plain (0);



        for (Word address = 0xC070; address <= 0xC07F; address++)
        {
            bool  isRegister = address == 0xC071 || address == 0xC073 || address == 0xC075 || address == 0xC077;



            board.Select (3);

            Assert::AreEqual<int> (plain.bus.ReadByte (address), board.bus.ReadByte (address), std::format (L"a read of ${:04X} returns what it returns without the card", address).c_str());
            Assert::AreEqual<int> (3, board.mmu.GetAuxBank(), std::format (L"a read of ${:04X}", address).c_str());

            board.bus.WriteByte (address, 5);
            Assert::AreEqual<int> (isRegister ? 5 : 3, board.mmu.GetAuxBank(), std::format (L"a write to ${:04X}", address).c_str());
        }
    }


    TEST_METHOD (WritingTheRegisterStartsThePaddleTimers)
    {
        constexpr uint64_t  kStrobeCycle = 1000;
        constexpr uint64_t  kSoon        = 1010;
        RamWorksBoard       board (kMemoryKB);
        uint64_t            cycle = kStrobeCycle;



        board.switches.SetCpuCycleSource (&cycle);
        Assert::IsFalse (board.switches.GetPaddleTimers().IsRunning (0, kSoon));

        board.Select (1);
        Assert::IsTrue (board.switches.GetPaddleTimers().IsRunning (0, kSoon));
    }


    //  Table 6-1 of the manual.
    TEST_METHOD (EachSizeHasTheManualsBanks)
    {
        struct Range { Byte first; Byte last; };
        struct Size  { int memoryKB; std::vector<Range> ranges; };

        const std::vector<Size>  sizes =
        {
            {  256, { { 0x00, 0x03 } } },
            {  512, { { 0x00, 0x07 } } },
            { 1024, { { 0x00, 0x0F } } },
            { 1536, { { 0x00, 0x17 } } },
            { 3072, { { 0x00, 0x17 }, { 0x30, 0x37 }, { 0x50, 0x57 }, { 0x70, 0x77 } } },
        };



        Assert::AreEqual (sizes.size(), RamWorksCard::GetMemorySizes().size());

        for (const Size & size : sizes)
        {
            RamWorksBoard  board (size.memoryKB);
            size_t         count = 0;



            for (int bank = 0; bank <= 0xFF; bank++)
            {
                bool  isListed = std::ranges::any_of (size.ranges, [bank] (const Range & range) { return bank >= range.first && bank <= range.last; });



                board.Select (static_cast<Byte> (bank));
                Assert::AreEqual (isListed, board.mmu.IsAuxBankInstalled(), std::format (L"{} KB, bank ${:02X}", size.memoryKB, bank).c_str());
                count += isListed ? 1 : 0;
            }

            Assert::AreEqual (static_cast<size_t> (size.memoryKB / RamWorksCard::kBankKB), count);
            Assert::AreEqual (size.memoryKB, board.card.GetMemoryKB());
        }
    }


    TEST_METHOD (AnUnlistedSizeIsTheNextSmallerOne)
    {
        Assert::AreEqual (1024, RamWorksCard::GetNearestSizeKB (    0), L"no size is the default size");
        Assert::AreEqual ( 256, RamWorksCard::GetNearestSizeKB (    1));
        Assert::AreEqual ( 256, RamWorksCard::GetNearestSizeKB (  300));
        Assert::AreEqual (1024, RamWorksCard::GetNearestSizeKB ( 1024));
        Assert::AreEqual (1536, RamWorksCard::GetNearestSizeKB ( 2048));
        Assert::AreEqual (3072, RamWorksCard::GetNearestSizeKB (16384));
    }


    TEST_METHOD (SizesAreShownInKBAndMB)
    {
        Assert::AreEqual (std::wstring (L"512 KB"), RamWorksCard::GetSizeText ( 512));
        Assert::AreEqual (std::wstring (L"1 MB"),   RamWorksCard::GetSizeText (1024));
        Assert::AreEqual (std::wstring (L"1.5 MB"), RamWorksCard::GetSizeText (1536));
        Assert::AreEqual (std::wstring (L"3 MB"),   RamWorksCard::GetSizeText (3072));
    }


    TEST_METHOD (AResetKeepsTheBankAndItsMemory)
    {
        RamWorksBoard  board (kMemoryKB);



        board.Select (5);
        board.Touch  ({ 0xC005 });
        board.bus.WriteByte (0x6000, 0x5A);

        board.mmu.OnSoftReset();
        board.language.SoftReset();

        Assert::AreEqual<int> (5, board.mmu.GetAuxBank());
        board.Touch ({ 0xC003 });
        Assert::AreEqual<int> (0x5A, board.bus.ReadByte (0x6000));
    }


    TEST_METHOD (APowerCycleSelectsBank0AndFillsTheBanks)
    {
        constexpr Word  kCellThatVaries = 0x0228;       // a byte of the power-on pattern that is random
        constexpr int   kSampleBlocks   = 4;
        constexpr Word  kBlockStride    = 0x0200;
        RamWorksBoard   board  (kMemoryKB);
        RamWorksBoard   plain  (0);
        Prng            prng   (kSeed);
        Prng            other  (kSeed);
        bool            differ = false;



        board.Select (5);
        board.Touch  ({ 0xC005 });
        board.bus.WriteByte (0x6000, 0x5A);

        board.mmu.OnPowerCycle (prng);
        plain.mmu.OnPowerCycle (other);

        Assert::AreEqual<int> (0, board.mmu.GetAuxBank());
        Assert::AreEqual (other.GetState(), prng.GetState(), L"the parts after the MMU start with the same memory as without the card");
        Assert::IsTrue (std::equal (board.mmu.GetAuxBuffer(), board.mmu.GetAuxBuffer() + RamWorksBoard::kBankSize, plain.mmu.GetAuxBuffer()), L"bank 0 is the same as without the card");

        board.Touch ({ 0xC003 });

        for (int block = 0; block < kSampleBlocks; block++)
        {
            Word  address = static_cast<Word> (kCellThatVaries + block * kBlockStride);
            Byte  first   = 0;



            board.Select (1);
            first = board.bus.ReadByte (address);
            board.Select (2);
            differ = differ || first != board.bus.ReadByte (address);
        }

        Assert::IsTrue (differ, L"two banks don't start the same");

        board.Select (5);
        Assert::AreNotEqual<int> (0x5A, board.bus.ReadByte (0x6000), L"the byte written before the power cycle is gone");
    }


    TEST_METHOD (WithoutTheCardTheRegisterDoesNothing)
    {
        RamWorksBoard  plain (0);



        plain.Touch ({ 0xC003, 0xC005 });
        plain.bus.WriteByte (0x6000, 0x5A);
        plain.Select (5);

        Assert::AreEqual<int> (0, plain.mmu.GetAuxBank());
        Assert::AreEqual<int> (0x5A, plain.bus.ReadByte (0x6000));
    }
};
