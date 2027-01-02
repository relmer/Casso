#include "Pch.h"

#include "Apple2EmulationDiskFixture.h"
#include "EhmTestHelper.h"
#include "Machines/Apple3/Apple2EmulationImage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2EmulationImageTests
//
//  What is read from an Apple II Emulation disk's image: each language's ROM,
//  the card firmware and its patches from the saved configuration, the
//  character set, and the images that are turned down.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple2EmulationImageTests)
{
public:

    using Fixture = Apple2EmulationDiskFixture;

    static constexpr HRESULT  kInvalidData = HRESULT_FROM_WIN32 (ERROR_INVALID_DATA);


    static void CheckRom (Apple2EmulationLanguage language, size_t firstPage)
    {
        Apple2EmulationImage  image;
        HRESULT               hr       = image.Load (Fixture::MakeDisk(), language);
        size_t                lastPage = firstPage + Apple2EmulationImage::kRomBytes / Fixture::kPageBytes - 1;



        Assert::AreEqual (S_OK, hr);
        Assert::IsTrue   (image.IsLoaded());
        Assert::AreEqual (Apple2EmulationImage::kRomBytes,   image.GetRom().size());
        Assert::AreEqual (Fixture::GetByte (firstPage, 0),   image.GetRom().front());
        Assert::AreEqual (Fixture::GetByte (firstPage + 1, 7), image.GetRom()[Fixture::kPageBytes + 7]);
        Assert::AreEqual (Fixture::GetByte (lastPage, 0xFF), image.GetRom().back());
    }


    TEST_METHOD (Applesoft_IsTheRomAtItsPages)     { CheckRom (Apple2EmulationLanguage::Applesoft,    Fixture::kApplesoftPage); }
    TEST_METHOD (IntegerBasic_IsTheRomAtItsPages)  { CheckRom (Apple2EmulationLanguage::IntegerBasic, Fixture::kIntegerPage);   }


    TEST_METHOD (SerialCard_FirmwareIsPatchedFromTheConfiguration)
    {
        Apple2EmulationImage   image;
        HRESULT                hr       = image.Load (Fixture::MakeDisk(), Apple2EmulationLanguage::Applesoft);
        std::span<const Byte>  firmware = image.GetFirmware();



        Assert::AreEqual (S_OK, hr);
        Assert::AreEqual (Apple2EmulationImage::kFirmwareBytes, firmware.size());
        Assert::AreEqual (Fixture::GetByte (Fixture::kSerialPage, 0),        firmware[0]);
        Assert::AreEqual (Fixture::GetByte (Fixture::kSerialPage + 2, 0x10), firmware[0x210]);
        Assert::AreEqual (Fixture::kBaudLow,  firmware[0x52]);
        Assert::AreEqual (Fixture::kBaudHigh, firmware[0x57]);
        Assert::AreEqual ((Byte) (Fixture::kLineFeedFlag | Fixture::kDelayFlag | Fixture::kWidthFlag), firmware[0x5C]);
        Assert::AreEqual (Fixture::kWidth,    firmware[0x61]);
    }


    TEST_METHOD (CommunicationsCard_FirmwareIsItsPages_WithTheBaudRate)
    {
        Apple2EmulationImage   image;
        HRESULT                hr       = image.Load (Fixture::MakeDisk (true), Apple2EmulationLanguage::Applesoft);
        std::span<const Byte>  firmware = image.GetFirmware();



        Assert::AreEqual (S_OK, hr);
        Assert::AreEqual (Fixture::GetByte (Fixture::kCommPage, 0),       firmware[0]);
        Assert::AreEqual (Fixture::kBaudLow,                              firmware[0x29]);
        Assert::AreEqual (Fixture::kBaudLow,                              firmware[0x229]);
        Assert::AreEqual (Fixture::GetByte (Fixture::kCommPage, 0x52),    firmware[0x52], L"the serial card's patches aren't made");
    }


    TEST_METHOD (Glyphs_AreTheLoadersCharacterSet)
    {
        Apple2EmulationImage  image;
        std::vector<Byte>     blocks = Fixture::MakeBlocks();
        HRESULT               hr     = image.Load (Fixture::MakeDisk (blocks), Apple2EmulationLanguage::IntegerBasic);



        Assert::AreEqual (S_OK, hr);
        Assert::AreEqual (Apple2EmulationImage::kGlyphBytes, image.GetGlyphs().size());
        Assert::IsTrue   (std::ranges::equal (image.GetGlyphs(), std::span<const Byte> (blocks).subspan (Fixture::kGlyphOffset, Apple2EmulationImage::kGlyphBytes)));
    }


    TEST_METHOD (AnotherDisk_IsInvalidData)
    {
        Apple2EmulationImage  image;
        std::vector<Byte>     blocks = Fixture::MakeBlocks();



        blocks[0x056F] = 0xEA;

        Assert::AreEqual (kInvalidData, image.Load (Fixture::MakeDisk (blocks), Apple2EmulationLanguage::Applesoft));
        Assert::IsFalse  (image.IsLoaded());
    }


    TEST_METHOD (AnImageOfAnotherSize_IsInvalidData)
    {
        Apple2EmulationImage  image;
        std::vector<Byte>     disk = Fixture::MakeDisk();



        disk.pop_back();

        Assert::AreEqual (kInvalidData, image.Load (disk, Apple2EmulationLanguage::Applesoft));
        Assert::IsFalse  (image.IsLoaded());
    }


    TEST_METHOD (AFailedLoad_EmptiesALoadedImage)
    {
        Apple2EmulationImage  image;



        Assert::AreEqual (S_OK, image.Load (Fixture::MakeDisk(), Apple2EmulationLanguage::Applesoft));
        Assert::AreEqual (kInvalidData, image.Load ({}, Apple2EmulationLanguage::Applesoft));
        Assert::IsFalse  (image.IsLoaded());
    }


    TEST_METHOD (NoLanguage_IsAnInvalidArgument)
    {
        Apple2EmulationImage                image;
        UnitTestHelpers::ExpectedEhmAssert  expect;



        Assert::AreEqual (E_INVALIDARG, image.Load (Fixture::MakeDisk(), Apple2EmulationLanguage::None));
    }
};
