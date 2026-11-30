#include "Pch.h"

#include "../EhmTestHelper.h"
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
};
