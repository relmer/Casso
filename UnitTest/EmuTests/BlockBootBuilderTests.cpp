#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../TestCpu65C02.h"
#include "Machines/Apple2/Common/BlockBootBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockBootBuilderTests
//
//  The image a block boot disk is: the loader in block 0 with the payload's
//  block count, load page and entry written into it, the payload from block
//  1, and zeros after. A payload the loader can't load fails the build, with
//  the reason, and the image is left as it was.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockBootBuilderTests)
{
public:

    static constexpr size_t  kBlocks = BlockBootBuilder::k800KBlocks;

    static DirectBootSpec  MakeSpec (Word load, Word entry)
    {
        DirectBootSpec  spec;



        spec.loadAddress  = load;
        spec.entryAddress = entry;

        return spec;
    }



    TEST_METHOD (TheImage_HasTheLoader_AndThePayloadFromBlock1)
    {
        std::vector<Byte>  payload (1300, 0xA5);
        std::vector<Byte>  image;
        std::string        refusal;



        AssertSucceeded (BlockBootBuilder::Build (payload, MakeSpec (0x2000, 0x2010), kBlocks, image, refusal));

        Assert::AreEqual (kBlocks * BlockBootBuilder::kBlockSize, image.size());
        Assert::AreEqual<Byte> (0x01, image[0]);
        Assert::AreEqual<Byte> (3,    image[BlockBootBuilder::kBlockCountOffset], L"1,300 bytes are three blocks");
        Assert::AreEqual<Byte> (0x20, image[BlockBootBuilder::kLoadPageOffset]);
        Assert::AreEqual<Byte> (1,    image[BlockBootBuilder::kFirstBlockOffset]);
        Assert::AreEqual<Byte> (0x10, image[BlockBootBuilder::kEntryLowOffset]);
        Assert::AreEqual<Byte> (0x20, image[BlockBootBuilder::kEntryHighOffset]);
        Assert::IsTrue (std::equal (payload.begin(), payload.end(), image.begin() + BlockBootBuilder::kBlockSize));
        Assert::AreEqual<Byte> (0, image[BlockBootBuilder::kBlockSize + payload.size()], L"zeros after the payload");
    }



    TEST_METHOD (APayloadTheLoaderCantLoad_IsRefused)
    {
        std::vector<Byte>  payload (512, 0);
        std::vector<Byte>  image   = { 7 };
        std::string        refusal;
        HRESULT            hr      = S_OK;



        hr = BlockBootBuilder::Build (payload, MakeSpec (0x0800, 0x0800), kBlocks, image, refusal);
        Assert::IsTrue (FAILED (hr), L"over the loader");

        hr = BlockBootBuilder::Build (payload, MakeSpec (0x2080, 0x2080), kBlocks, image, refusal);
        Assert::IsTrue (FAILED (hr), L"not on a page");

        hr = BlockBootBuilder::Build (payload, MakeSpec (0xBF00, 0xBF00), kBlocks, image, refusal);
        Assert::IsTrue (FAILED (hr), L"past $BFFF");

        hr = BlockBootBuilder::Build (payload, MakeSpec (0x2000, 0x2200), kBlocks, image, refusal);
        Assert::IsTrue (FAILED (hr), L"entry past the payload");

        hr = BlockBootBuilder::Build (payload, MakeSpec (0x2000, 0x2000), 1, image, refusal);
        Assert::IsTrue (FAILED (hr), L"no room on the disk");

        Assert::IsFalse (refusal.empty());
        Assert::AreEqual ((size_t) 1, image.size(), L"the image is as it was");
    }



    //  The loader in block 0, run on the 65C02 as the firmware starts it: at
    //  $0801 with the slot times 16 in X. The driver at $C5xx, its entry's low
    //  byte at $C5FF, is an RTS. When the PC is at the driver, the test
    //  copies the block in $46-$47 to the buffer in $44-$45.
    struct LoaderRun
    {
        static constexpr Word  kDriver  = 0xC580;
        static constexpr Word  kMonitor = 0xFF69;
        static constexpr Byte  kUnit    = 0x50;

        TestCpu65C02           cpu;
        std::vector<uint32_t>  reads;
        std::vector<Byte>      units;

        //  Copies block `block` of `image` to `to`.
        void  Copy (const std::vector<Byte> & image, uint32_t block, Word to)
        {
            for (size_t at = 0; at < BlockBootBuilder::kBlockSize; at++)
            {
                cpu.Poke ((Word) (to + at), image[block * BlockBootBuilder::kBlockSize + at]);
            }
        }

        //  Whether memory from `at` has `bytes`.
        bool  IsAt (const std::vector<Byte> & bytes, Word at)
        {
            for (size_t each = 0; each < bytes.size(); each++)
            {
                if (cpu.Peek ((Word) (at + each)) != bytes[each])
                {
                    return false;
                }
            }

            return true;
        }

        //  Runs until the loader jumps to `entry` or the monitor, or after
        //  `steps`; returns the PC it stopped at. The read of `failBlock`
        //  fails.
        Word  Run (const std::vector<Byte> & image, Word entry, uint32_t failBlock = UINT32_MAX, int steps = 200'000)
        {
            cpu.InitForTest (0x0801);
            Copy (image, 0, 0x0800);

            cpu.Poke  (0xC5FF, (Byte) (kDriver & 0xFF));
            cpu.Poke  (kDriver, 0x60);
            cpu.RegX() = kUnit;

            for (int each = 0; each < steps && cpu.RegPC() != entry && cpu.RegPC() != kMonitor; each++)
            {
                if (cpu.RegPC() == kDriver)
                {
                    uint32_t  block = (uint32_t) (cpu.Peek (0x46) | (cpu.Peek (0x47) << 8));
                    Word      to    = (Word) (cpu.Peek (0x44) | (cpu.Peek (0x45) << 8));

                    reads.push_back (block);
                    units.push_back (cpu.Peek (0x43));

                    Assert::AreEqual<Byte> (1, cpu.Peek (0x42), L"a read command");

                    if (block == failBlock)
                    {
                        cpu.Status().flags.carry = 1;
                    }
                    else
                    {
                        Copy (image, block, to);
                        cpu.Status().flags.carry = 0;
                    }
                }

                cpu.Step();
            }

            return cpu.RegPC();
        }
    };



    TEST_METHOD (TheLoader_ReadsThePayloadsBlocks_AndJumpsToItsEntry)
    {
        std::vector<Byte>  payload (1300);
        std::vector<Byte>  image;
        std::string        refusal;
        LoaderRun          run;



        for (size_t at = 0; at < payload.size(); at++)
        {
            payload[at] = (Byte) (at * 7 + 3);
        }

        AssertSucceeded (BlockBootBuilder::Build (payload, MakeSpec (0x2000, 0x2010), kBlocks, image, refusal));

        Assert::AreEqual<Word> (0x2010, run.Run (image, 0x2010), L"the loader jumps to the entry");
        Assert::IsTrue (run.reads == std::vector<uint32_t> { 1, 2, 3 }, L"blocks 1 to 3, in order");
        Assert::IsTrue (std::all_of (run.units.begin(), run.units.end(), [] (Byte unit) { return unit == LoaderRun::kUnit; }), L"each read is of the boot unit");
        Assert::IsTrue (run.IsAt (payload, 0x2000), L"the payload is at its load address");
    }



    TEST_METHOD (TheLoader_EndsInTheMonitor_WhenAReadFails)
    {
        std::vector<Byte>  payload (1300, 0xEA);
        std::vector<Byte>  image;
        std::string        refusal;
        LoaderRun          run;



        AssertSucceeded (BlockBootBuilder::Build (payload, MakeSpec (0x2000, 0x2000), kBlocks, image, refusal));

        Assert::AreEqual<Word> (LoaderRun::kMonitor, run.Run (image, 0x2000, 2), L"a failed read ends in the monitor");
        Assert::IsTrue (run.reads == std::vector<uint32_t> { 1, 2 }, L"no read after the failed one");
    }
};
