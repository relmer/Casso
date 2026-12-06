#include "Pch.h"
#include "../EhmTestHelper.h"
#include "FileTypes/FileFormatTable.h"
#include "FileTypes/HostImage.h"
#include "Machines/Apple2/Common/VolumeImage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





//  A 1 by 1 GIF89a whose one pixel is its transparent color.
static constexpr Byte  s_kTransparentGif[] =
{
    'G', 'I', 'F', '8', '9', 'a', 0x01, 0x00, 0x01, 0x00, 0x80, 0x00, 0x00,
    0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF,
    0x21, 0xF9, 0x04, 0x01, 0x00, 0x00, 0x00, 0x00,
    0x2C, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00,
    0x02, 0x02, 0x44, 0x01, 0x00, 0x3B,
};





////////////////////////////////////////////////////////////////////////////////
//
//  HostImageTests
//
//  GIF, PNG, JPEG and BMP files built in each test, identified by
//  FileFormatTable whatever their type and name, and decoded to pictures.
//
////////////////////////////////////////////////////////////////////////////////

class HostImageFiles
{
public:
    static FileEntry          MakeEntry (const char * name, Byte type);
    static std::vector<Byte>  MakeBmp          ();
    static std::vector<Byte>  MakeAnimatedGif  (Byte firstDisposal);
    static FileFormat         Identify         (const char * name, Byte type, std::span<const Byte> bytes);
    static DecodedFile        Decode           (std::span<const Byte> bytes);
};





////////////////////////////////////////////////////////////////////////////////
//
//  HostImageFiles::MakeEntry
//
////////////////////////////////////////////////////////////////////////////////

FileEntry HostImageFiles::MakeEntry (const char * name, Byte type)
{
    FileEntry  entry;



    entry.name       = name;
    entry.type       = type;
    entry.hasAuxType = true;

    return entry;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostImageFiles::MakeBmp
//
//  A 2 by 1 BMP of 24-bit pixels, red then blue: a 14-byte file header, a
//  40-byte information header, and one row padded to 4 bytes.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> HostImageFiles::MakeBmp()
{
    return
    {
        'B', 'M', 62, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0,
        40, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0, 0, 1, 0, 24, 0,
        0, 0, 0, 0, 8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0,
        0x00, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0, 0,
    };
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostImageFiles::MakeAnimatedGif
//
//  A 2 by 1 GIF89a of two frames, its colors red and blue. The first frame
//  is both pixels, red then blue, for 100 ms, disposed of as specified. The
//  second is the right pixel alone, red, for 200 ms. Each frame's LZW data
//  is a clear code, its pixels and an end code, three bits each.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> HostImageFiles::MakeAnimatedGif (Byte firstDisposal)
{
    return
    {
        'G', 'I', 'F', '8', '9', 'a', 2, 0, 1, 0, 0x80, 0, 0,
        0xFF, 0x00, 0x00, 0x00, 0x00, 0xFF,
        0x21, 0xF9, 4, (Byte) (firstDisposal << 2), 10, 0, 0, 0,
        0x2C, 0, 0, 0, 0, 2, 0, 1, 0, 0,
        2, 2, 0x44, 0x0A, 0,
        0x21, 0xF9, 4, 0, 20, 0, 0, 0,
        0x2C, 1, 0, 0, 0, 1, 0, 1, 0, 0,
        2, 2, 0x44, 0x01, 0,
        0x3B,
    };
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostImageFiles::Decode
//
////////////////////////////////////////////////////////////////////////////////

DecodedFile HostImageFiles::Decode (std::span<const Byte> bytes)
{
    DecodedFile   decoded;
    std::wstring  error;



    AssertSucceeded (FileFormatTable::Decode (FileFormat::HostImage, bytes, FileFacts::From (MakeEntry ("ANIM.GIF", 0x06), VolumeKind::ProDos), DecodeOptions(), decoded, error));
    Assert::IsTrue (decoded.kind == DecodedFile::Kind::Picture);

    return decoded;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostImageFiles::Identify
//
////////////////////////////////////////////////////////////////////////////////

FileFormat HostImageFiles::Identify (const char * name, Byte type, std::span<const Byte> bytes)
{
    return FileFormatTable::Identify (MakeEntry (name, type), VolumeKind::ProDos, bytes);
}





TEST_CLASS (HostImageTests)
{
public:

    TEST_METHOD (EachHeader_IsAHostImage_WhateverItsTypeAndName)
    {
        std::vector<Byte>  png  = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A, 0, 0, 0, 0x0D };
        std::vector<Byte>  jpeg = { 0xFF, 0xD8, 0xFF, 0xE0, 0, 0x10, 'J', 'F', 'I', 'F' };
        std::vector<Byte>  gif  (std::begin (s_kTransparentGif), std::end (s_kTransparentGif));
        std::vector<Byte>  bmp  = HostImageFiles::MakeBmp();



        Assert::IsTrue (HostImageFiles::Identify ("PIC",     0x06, png)  == FileFormat::HostImage);
        Assert::IsTrue (HostImageFiles::Identify ("PHOTO",   0x06, jpeg) == FileFormat::HostImage);
        Assert::IsTrue (HostImageFiles::Identify ("ART.GIF", 0xC0, gif)  == FileFormat::HostImage);
        Assert::IsTrue (HostImageFiles::Identify ("LOGO",    0x00, bmp)  == FileFormat::HostImage);
    }


    TEST_METHOD (TextStartingWithBM_IsNotAHostImage)
    {
        std::string        text = "BMW owners club meeting minutes";
        std::vector<Byte>  bytes (text.begin(), text.end());



        Assert::IsTrue (HostImageFiles::Identify ("NOTES", 0x04, bytes) != FileFormat::HostImage);
    }


    TEST_METHOD (ABmp_IsDecodedToItsPixels)
    {
        std::vector<Byte>  bmp = HostImageFiles::MakeBmp();
        DecodedFile        decoded;
        std::wstring       error;



        AssertSucceeded (FileFormatTable::Decode (FileFormat::HostImage, bmp, FileFacts::From (HostImageFiles::MakeEntry ("LOGO", 0x06), VolumeKind::ProDos), DecodeOptions(), decoded, error));

        Assert::IsTrue (decoded.kind == DecodedFile::Kind::Picture);
        Assert::AreEqual (2, decoded.width);
        Assert::AreEqual (1, decoded.height);
        Assert::AreEqual (0xFFFF0000u, decoded.bgra[0], L"red");
        Assert::AreEqual (0xFF0000FFu, decoded.bgra[1], L"blue");
        Assert::IsTrue (decoded.frames.empty(), L"a picture with one frame has no frames list");
    }


    TEST_METHOD (AnAnimatedGif_HasEachFrameDrawnOverTheLast)
    {
        std::vector<Byte>  gif     = HostImageFiles::MakeAnimatedGif (1);
        DecodedFile        decoded = HostImageFiles::Decode (gif);



        Assert::AreEqual (2, decoded.width);
        Assert::AreEqual (1, decoded.height);
        Assert::AreEqual ((size_t) 2, decoded.frames.size());
        Assert::AreEqual (100, decoded.frames[0].delayMs);
        Assert::AreEqual (200, decoded.frames[1].delayMs);
        Assert::AreEqual (0xFFFF0000u, decoded.frames[0].bgra[0]);
        Assert::AreEqual (0xFF0000FFu, decoded.frames[0].bgra[1]);
        Assert::AreEqual (0xFFFF0000u, decoded.frames[1].bgra[0], L"the first frame's pixel, left in place");
        Assert::AreEqual (0xFFFF0000u, decoded.frames[1].bgra[1], L"the second frame's pixel, at its place");
        Assert::IsTrue (decoded.bgra == decoded.frames[0].bgra, L"the first frame is the picture a copy out writes");
        Assert::IsTrue (decoded.notes.empty());
    }


    TEST_METHOD (AFrameDisposedToBackground_IsClearedBeforeTheNext)
    {
        std::vector<Byte>  gif     = HostImageFiles::MakeAnimatedGif (2);
        DecodedFile        decoded = HostImageFiles::Decode (gif);



        Assert::AreEqual ((size_t) 2, decoded.frames.size());
        Assert::AreEqual (0xFFFFFFFFu, decoded.frames[1].bgra[0], L"cleared to transparent, drawn over white");
        Assert::AreEqual (0xFFFF0000u, decoded.frames[1].bgra[1]);
    }


    TEST_METHOD (AFrameDisposedToPrevious_IsReplacedByThePictureBeforeIt)
    {
        std::vector<Byte>  gif     = HostImageFiles::MakeAnimatedGif (3);
        DecodedFile        decoded = HostImageFiles::Decode (gif);



        Assert::AreEqual ((size_t) 2, decoded.frames.size());
        Assert::AreEqual (0xFFFFFFFFu, decoded.frames[1].bgra[0], L"the empty picture from before the first frame");
        Assert::AreEqual (0xFFFF0000u, decoded.frames[1].bgra[1]);
    }


    TEST_METHOD (ATransparentPixel_IsDrawnOverWhite)
    {
        DecodedFile   decoded;
        std::wstring  error;



        AssertSucceeded (FileFormatTable::Decode (FileFormat::HostImage, s_kTransparentGif, FileFacts::From (HostImageFiles::MakeEntry ("DOT.GIF", 0x06), VolumeKind::ProDos), DecodeOptions(), decoded, error));

        Assert::AreEqual (1, decoded.width);
        Assert::AreEqual (1, decoded.height);
        Assert::AreEqual (0xFFFFFFFFu, decoded.bgra[0]);
    }


    TEST_METHOD (ATruncatedPicture_FailsWithAnError)
    {
        std::vector<Byte>  gif (std::begin (s_kTransparentGif), std::begin (s_kTransparentGif) + 13);
        DecodedFile        decoded;
        std::wstring       error;
        HRESULT            hr = S_OK;



        hr = FileFormatTable::Decode (FileFormat::HostImage, gif, FileFacts::From (HostImageFiles::MakeEntry ("CUT.GIF", 0x06), VolumeKind::ProDos), DecodeOptions(), decoded, error);

        Assert::IsTrue (FAILED (hr));
        Assert::IsFalse (error.empty());
    }
};
