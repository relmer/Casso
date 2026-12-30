#include "Pch.h"

#include "HResultAssert.h"
#include "RamWorksBoard.h"
#include "Core/Prng.h"
#include "Core/RamPages.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RamWorksStateTests
//
//  The RamWorks's section of a saved state.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RamWorksStateTests)
{
public:

    static constexpr int       kSmallKB   = 256;
    static constexpr int       kLargestKB = 3072;
    static constexpr size_t    kChunk     = 0x4000;
    static constexpr size_t    kMostOwn   = 64;           // the bytes of a save that aren't the memory
    static constexpr uint64_t  kSeed      = 0x1234;


    static std::vector<Byte> Save (const RamWorksBoard & board)
    {
        StateWriter  writer;



        AssertSucceeded (board.card.SaveState (writer), L"SaveState");

        return writer.GetBytes();
    }


    static HRESULT Load (RamWorksBoard & board, const std::vector<Byte> & bytes)
    {
        StateReader  reader (bytes);



        return board.card.LoadState (reader);
    }


    TEST_METHOD (EveryBankRoundTrips)
    {
        RamWorksBoard          saved  (kLargestKB);
        RamWorksBoard          loaded (kLargestKB);
        Prng                   prng   (kSeed);
        std::span<const Byte>  before;
        std::span<const Byte>  after;



        saved.mmu.OnPowerCycle (prng);
        saved.Touch ({ 0xC005 });

        for (Byte bank : RamWorksCard::GetBankNumbers (kLargestKB))
        {
            saved.Select (bank);
            saved.bus.WriteByte (0x6000, bank);
        }

        saved.Select (0x35);
        AssertSucceeded (Load (loaded, Save (saved)), L"LoadState");

        before = saved.mmu.GetAuxBankRam();
        after  = loaded.mmu.GetAuxBankRam();

        Assert::AreEqual<size_t> ((kLargestKB / RamWorksCard::kBankKB - 1) * RamWorksBoard::kBankSize, after.size());
        Assert::IsTrue (std::ranges::equal (before, after), L"every bank has its contents");
        Assert::AreEqual<int> (0x35, loaded.mmu.GetAuxBank());

        loaded.Touch ({ 0xC003 });
        Assert::AreEqual<int> (0x35, loaded.bus.ReadByte (0x6000), L"the selected bank is mapped");
    }


    //  The MMU's section has RAMRD and the rest, and it can load after the
    //  board's.
    TEST_METHOD (TheMmuCanLoadAfterTheBoard)
    {
        RamWorksBoard      saved  (kSmallKB);
        RamWorksBoard      loaded (kSmallKB);
        StateWriter        mmu;
        std::vector<Byte>  board;



        saved.Touch  ({ 0xC003, 0xC005, 0xC009 });
        saved.Select (2);
        saved.bus.WriteByte (0x6000, 0x5A);
        saved.bus.WriteByte (0x0080, 0xA5);

        AssertSucceeded (saved.mmu.SaveState (mmu), L"SaveState");
        board = Save (saved);

        {
            StateReader  reader (mmu.GetBytes());



            AssertSucceeded (Load (loaded, board), L"the board's section");
            AssertSucceeded (loaded.mmu.LoadState (reader), L"the MMU's section");
        }

        Assert::AreEqual<int> (0x5A, loaded.bus.ReadByte (0x6000));
        Assert::AreEqual<int> (0xA5, loaded.bus.ReadByte (0x0080));
    }


    TEST_METHOD (ABankThatIsNotInstalledIsSelectedAfterALoad)
    {
        RamWorksBoard  saved  (kSmallKB);
        RamWorksBoard  loaded (kSmallKB);



        saved.Select (RamWorksBoard::kNotInstalled);
        AssertSucceeded (Load (loaded, Save (saved)), L"LoadState");

        loaded.Touch ({ 0xC003 });
        Assert::AreEqual<int> (RamWorksBoard::kNotInstalled, loaded.mmu.GetAuxBank());
        Assert::AreEqual<int> (0xFF, loaded.bus.ReadByte (0x6000));
    }


    TEST_METHOD (AnotherSizeDoesNotLoad)
    {
        RamWorksBoard      saved  (kSmallKB);
        RamWorksBoard      loaded (kSmallKB * 2);
        std::vector<Byte>  before;



        saved.Select (2);
        loaded.Select (1);
        before = loaded.GetAllMemory();

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), Load (loaded, Save (saved)));
        Assert::AreEqual<int> (1, loaded.mmu.GetAuxBank());
        Assert::IsTrue (before == loaded.GetAllMemory());
    }


    TEST_METHOD (AKeyframeCopiesOnlyTheWrittenChunk)
    {
        RamWorksBoard  board   (kSmallKB);
        StateWriter    first;
        StateWriter    second;
        size_t         chunks  = (kSmallKB / RamWorksCard::kBankKB - 1) * RamWorksBoard::kBankSize / kChunk;
        size_t         changed = 0;



        first.SetSharing  (true);
        second.SetSharing (true);

        AssertSucceeded (board.card.SaveState (first), L"SaveState");

        board.Touch  ({ 0xC005 });
        board.Select (2);
        board.bus.WriteByte (0x6000, 0x5A);

        AssertSucceeded (board.card.SaveState (second), L"SaveState");

        Assert::AreEqual (chunks, first.GetSegments().size());
        Assert::AreEqual (chunks, second.GetSegments().size());
        Assert::IsTrue   (second.GetBytes().size() < kMostOwn, L"the memory isn't in the writer's bytes");

        for (size_t i = 0; i < chunks; i++)
        {
            changed += (first.GetSegments()[i].bytes == second.GetSegments()[i].bytes) ? 0 : 1;
        }

        Assert::AreEqual<size_t> (1, changed, L"only the chunk of the written byte is new");
    }


    //  A write through the language card's window is made by the card and not
    //  through the page table.
    TEST_METHOD (AKeyframeHasALanguageCardWrite)
    {
        RamWorksBoard  board (kSmallKB);
        StateWriter    first;
        StateWriter    second;
        size_t         changed = 0;



        first.SetSharing  (true);
        second.SetSharing (true);

        AssertSucceeded (board.card.SaveState (first), L"SaveState");

        board.Touch  ({ 0xC009 });
        board.Select (1);
        board.bus.ReadByte  (0xC08B);
        board.bus.ReadByte  (0xC08B);
        board.bus.WriteByte (0xE000, 0x5A);

        AssertSucceeded (board.card.SaveState (second), L"SaveState");

        for (size_t i = 0; i < first.GetSegments().size(); i++)
        {
            changed += (first.GetSegments()[i].bytes == second.GetSegments()[i].bytes) ? 0 : 1;
        }

        Assert::AreEqual<size_t> (1, changed);
    }
};
