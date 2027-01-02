#include "Pch.h"

#include "HResultAssert.h"
#include "Core/MemoryBus.h"
#include "Core/Prng.h"
#include "Core/RamPages.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Machines/Apple2/Common/MemoryExpansionCard.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryExpansionStateTests
//
//  The memory expansion card's saved state. A keyframe's save shares the
//  memory in chunks, and only a chunk written since the last keyframe is
//  copied; flattened, it is the same bytes as a state file's save.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MemoryExpansionStateTests)
{
public:

    using Form = MemoryExpansionCard::Form;

    static constexpr int       kSlot       = 4;
    static constexpr int       kSmallKB    = 256;
    static constexpr int       kLargestKB  = 8192;
    static constexpr size_t    kBytesPerKB = 1024;
    static constexpr size_t    kMostOwn    = 64;         // the bytes of a save that aren't the memory
    static constexpr uint64_t  kSeed       = 0x1234;
    static constexpr Word      kLow        = 0xC0C0;
    static constexpr Word      kMiddle     = 0xC0C1;
    static constexpr Word      kHigh       = 0xC0C2;
    static constexpr Word      kData       = 0xC0C3;
    static constexpr Word      kSlotPage   = 0xC400;


    TEST_METHOD (AKeyframeCopiesOnlyTheWrittenChunk)
    {
        MemoryBus            bus;
        MemoryExpansionCard  card    (kSlot, Form::BuiltIn, bus);
        StateWriter          first;
        StateWriter          second;
        size_t               chunks  = kSmallKB * kBytesPerKB / (MemoryExpansionCard::kRamChunkPages * RamPages::kPageBytes);
        size_t               changed = 0;
        size_t               i       = 0;



        SetSize  (card, kSmallKB);
        SaveInto (card, first, true);

        WriteAt  (card, 0x012345, 0xA5);
        SaveInto (card, second, true);

        Assert::AreEqual (chunks, first.GetSegments().size(),  L"the memory is shared, a chunk at a time");
        Assert::AreEqual (chunks, second.GetSegments().size());
        Assert::IsTrue   (second.GetBytes().size() < kMostOwn, L"the memory isn't in the writer's bytes");

        for (i = 0; i < chunks; i++)
        {
            changed += (first.GetSegments()[i].bytes == second.GetSegments()[i].bytes) ? 0 : 1;
        }

        Assert::AreEqual<size_t> (1, changed, L"only the chunk of the written byte is new");
    }


    TEST_METHOD (AKeyframeMatchesAStateFileAfterEveryChange)
    {
        MemoryBus            bus;
        MemoryExpansionCard  card    (kSlot, Form::BuiltIn, bus);
        Prng                 prng    (kSeed);
        std::vector<Byte>    earlier;
        HRESULT              hr      = S_OK;



        SetSize (card, kSmallKB);
        CheckShared (card, L"new");

        WriteAt (card, 0x000000, 0x11);
        WriteAt (card, kSmallKB * kBytesPerKB - 1, 0x22);
        CheckShared (card, L"the first and last bytes written");

        earlier = Save (card);

        card.PowerCycle (prng);
        CheckShared (card, L"a power cycle");

        {
            StateReader  reader (earlier);

            hr = card.LoadState (reader);
            AssertSucceeded (hr, L"LoadState");
        }

        CheckShared (card, L"a load");
        Assert::IsTrue (Save (card) == earlier, L"the load took");

        SetSize (card, kSmallKB * 2);
        CheckShared (card, L"another size");
    }


    TEST_METHOD (EveryFieldRoundTrips)
    {
        MemoryBus            bus;
        MemoryExpansionCard  saved  (kSlot, Form::SlotCard, bus);
        MemoryExpansionCard  loaded (kSlot, Form::SlotCard, bus);
        Prng                 prng   (kSeed);
        std::vector<Byte>    bytes;
        HRESULT              hr     = S_OK;



        SetSize (saved,  kSmallKB);
        SetSize (loaded, kSmallKB);

        saved.PowerCycle (prng);
        saved.OnSlotPageAccess (kSlotPage, false, 0);
        WriteAt    (saved, 0x012345, 0xA5);
        SetAddress (saved, 0x012345);

        bytes = Save (saved);

        {
            StateReader  reader (bytes);

            hr = loaded.LoadState (reader);
            AssertSucceeded (hr, L"LoadState");
            Assert::IsTrue (reader.IsAtEnd());
        }

        Assert::IsTrue (Save (loaded) == bytes, L"the same state");
        Assert::IsTrue (loaded.IsExpansionRomSelected(), L"the expansion ROM's selection");

        Assert::AreEqual<Byte> (0x45, loaded.Read (kLow), L"the registers are on, and the address");
        Assert::AreEqual<Byte> (0x23, loaded.Read (kMiddle));
        Assert::AreEqual<Byte> (0xF1, loaded.Read (kHigh));
        Assert::AreEqual<Byte> (0xA5, loaded.Read (kData), L"the memory");

        //  The two flags apart: the expansion ROM deselected, then a reset.
        saved.DeselectExpansionRom();
        CheckReload (saved, loaded, L"registers on, expansion ROM off");
        Assert::IsFalse (loaded.IsExpansionRomSelected());
        Assert::AreEqual<Byte> (0x45, loaded.Read (kLow));

        saved.Reset();
        CheckReload (saved, loaded, L"after a reset");
        Assert::AreEqual (bus.GetFloatingBusValue(), loaded.Read (kLow), L"the registers are off");
    }


    TEST_METHOD (AStateOfAnotherSizeChangesNothing)
    {
        MemoryBus            bus;
        MemoryExpansionCard  saved  (kSlot, Form::SlotCard, bus);
        MemoryExpansionCard  target (kSlot, Form::SlotCard, bus);
        std::vector<Byte>    bytes;
        std::vector<Byte>    before;
        HRESULT              hr     = S_OK;



        SetSize (saved,  kSmallKB * 2);
        SetSize (target, kSmallKB);

        saved.OnSlotPageAccess (kSlotPage, false, 0);
        WriteAt (saved, 0x012345, 0xA5);

        bytes  = Save (saved);
        before = Save (target);

        StateReader  reader (bytes);

        hr = target.LoadState (reader);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr);
        Assert::IsTrue   (Save (target) == before, L"the flags, the address and the memory");
    }


    //  Not a pass or fail: what a save of the largest card costs the CPU
    //  thread, written to the test log. The plain save copies all the memory,
    //  and the sharing one, a keyframe's, the chunks a run of writes touched.
    //  Compare Release builds.
    TEST_METHOD (LogsTheCostOfAKeyframeOfTheLargestCard)
    {
        static constexpr int     kRepeats    = 50;
        static constexpr size_t  kWritten    = 4096;

        MemoryBus            bus;
        MemoryExpansionCard  card    (kSlot, Form::SlotCard, bus);
        StateWriter          plain;
        StateWriter          sharing;
        std::vector<Byte>    flat;
        double               plainMs = 0;
        double               shareMs = 0;
        double               flatMs  = 0;
        int                  repeat  = 0;
        size_t               i       = 0;



        SetSize (card, kLargestKB);
        card.OnSlotPageAccess (kSlotPage, false, 0);

        SaveInto (card, plain,   false);
        SaveInto (card, sharing, true);
        sharing.FlattenInto (flat);

        for (repeat = 0; repeat < kRepeats; repeat++)
        {
            SetAddress (card, static_cast<uint32_t> (repeat * kWritten));

            for (i = 0; i < kWritten; i++)
            {
                card.Write (kData, static_cast<Byte> (repeat + 1));
            }

            plain.Reuse   (plain.TakeBytes());
            sharing.Reuse (sharing.TakeBytes(), sharing.TakeSegments());

            plainMs += Time ([&] { SaveInto (card, plain,   false); });
            shareMs += Time ([&] { SaveInto (card, sharing, true); });
            flatMs  += Time ([&] { sharing.FlattenInto (flat); });
        }

        Assert::IsTrue (flat == plain.GetBytes(), L"the same bytes either way");

        Logger::WriteMessage (std::format (L"{} KB card, {} bytes written per keyframe: plain save {:.3f} ms, sharing save {:.3f} ms, flatten {:.3f} ms; {} shared chunks, {} other bytes\n",
                                           kLargestKB, kWritten, plainMs / kRepeats, shareMs / kRepeats, flatMs / kRepeats,
                                           sharing.GetSegments().size(), sharing.GetBytes().size()).c_str());
    }


private:

    static void CheckReload (const MemoryExpansionCard & saved, MemoryExpansionCard & loaded, const wchar_t * when)
    {
        std::vector<Byte>  bytes  = Save (saved);
        StateReader        reader (bytes);
        HRESULT            hr     = S_OK;



        hr = loaded.LoadState (reader);
        AssertSucceeded (hr, when);
        Assert::IsTrue (Save (loaded) == bytes, when);
    }


    static double Time (const std::function<void()> & work)
    {
        std::chrono::steady_clock::time_point  start = std::chrono::steady_clock::now();



        work();

        return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count();
    }


    static void SetSize (MemoryExpansionCard & card, int memoryKB)
    {
        std::string  errors;
        HRESULT      hr     = S_OK;



        hr = card.SetMemory (memoryKB, errors);
        AssertSucceeded (hr, L"SetMemory");
    }


    static void SetAddress (MemoryExpansionCard & card, uint32_t address)
    {
        card.Write (kLow,    static_cast<Byte> (address));
        card.Write (kMiddle, static_cast<Byte> (address >> 8));
        card.Write (kHigh,   static_cast<Byte> (address >> 16));
    }


    static void WriteAt (MemoryExpansionCard & card, uint32_t address, Byte value)
    {
        SetAddress (card, address);
        card.Write (kData, value);
    }


    static void SaveInto (const MemoryExpansionCard & card, StateWriter & writer, bool isSharing)
    {
        HRESULT  hr = S_OK;



        writer.SetSharing (isSharing);

        hr = card.SaveState (writer);
        AssertSucceeded (hr, L"SaveState");
    }


    static std::vector<Byte> Save (const MemoryExpansionCard & card)
    {
        StateWriter  writer;



        SaveInto (card, writer, false);

        return writer.GetBytes();
    }


    static void CheckShared (const MemoryExpansionCard & card, const wchar_t * when)
    {
        StateWriter        writer;
        std::vector<Byte>  flat;



        SaveInto (card, writer, true);
        writer.FlattenInto (flat);

        Assert::IsFalse (writer.GetSegments().empty(), when);
        Assert::IsTrue  (flat == Save (card), when);
    }
};
