#include "Pch.h"
#include "../EhmTestHelper.h"
#include "CassoExplorer/Model/PreviewDecoder.h"
#include "Core/MemoryBus.h"
#include "FileTypes/HiResFormats.h"
#include "FileTypes/PackBytes.h"
#include "FileTypes/SuperHiRes.h"
#include "Machines/Apple2/Common/VolumeImage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PackBytesTests, DreamGrafixLzwTests, Lz4fhTests, ShapeTableTests and
//  FontrixFontTests
//
//  Streams built in each test, unpacked or checked, and an LZ4FH file
//  previewed as a hi-res picture.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PackBytesTests)
{
public:

    TEST_METHOD (Unpack_ExpandsEachFlagForm)
    {
        std::vector<Byte>  in       = { 0x01, 'A', 'B', 0x42, 'C', 0x80, 1, 2, 3, 4, 0xC1, 'D' };
        std::vector<Byte>  out;
        std::vector<Byte>  correct  = { 'A', 'B', 'C', 'C', 'C', 1, 2, 3, 4 };



        correct.insert (correct.end(), 8, 'D');

        Assert::AreEqual (in.size(), PackBytes::Unpack (in, 1000, out));
        Assert::IsTrue   (out == correct);
    }


    TEST_METHOD (Unpack_StopsAtTheLimit)
    {
        std::vector<Byte>  in = { 0x7F, 'E', 0x7F, 'F' };
        std::vector<Byte>  out;



        PackBytes::Unpack (in, 100, out);

        Assert::AreEqual ((size_t) 100, out.size());
        Assert::AreEqual ((Byte) 'F', out.back());
    }
};



TEST_CLASS (DreamGrafixLzwTests)
{
public:

    //  Codes appended at 9 bits each, least significant bit first.
    static std::vector<Byte> PackCodes (std::initializer_list<int> codes)
    {
        std::vector<Byte>  bytes;
        size_t             bit = 0;



        for (int code : codes)
        {
            for (int b = 0; b < 9; b++, bit++)
            {
                if (bit / 8 >= bytes.size())
                {
                    bytes.push_back (0);
                }

                bytes[bit / 8] |= (Byte) (((code >> b) & 1) << (bit % 8));
            }
        }

        return bytes;
    }


    TEST_METHOD (UnpackLzw_BuildsStringsFromTheTable)
    {
        std::vector<Byte>  out;



        AssertSucceeded (SuperHiRes3200::UnpackLzw (PackCodes ({ 'A', 'B', 258, 260, 257 }), 100, out));

        Assert::AreEqual (std::string ("ABABABA"), std::string (out.begin(), out.end()));
    }


    TEST_METHOD (UnpackLzw_FailsACodePastTheTable)
    {
        std::vector<Byte>  out;
        HRESULT            hr = SuperHiRes3200::UnpackLzw (PackCodes ({ 'A', 300, 257 }), 100, out);



        Assert::IsTrue (FAILED (hr));
    }
};



TEST_CLASS (SuperHiResRenderTests)
{
public:

    TEST_METHOD (Render_PixelAspectFollowsTheMode)
    {
        SuperHiRes::Screen  screen;
        DecodedFile         file;



        screen.lines = 2;
        screen.pixels.assign (2 * screen.bytesPerLine, 0);
        screen.scbs.assign (2, 0);
        screen.palettes.resize (16);

        SuperHiRes::Render (screen, file);
        Assert::AreEqual (320,                          file.width);
        Assert::AreEqual (SuperHiRes::kPixelAspect320,  file.pixelAspect);

        screen.scbs[1] = 0x80;
        SuperHiRes::Render (screen, file);
        Assert::AreEqual (640,                          file.width);
        Assert::AreEqual (SuperHiRes::kPixelAspect640,  file.pixelAspect, L"a line in 640 mode");
    }


    //  A Paintworks file: a palette, background color 15, blank patterns,
    //  and `lines` lines of one color in runs of 256 bytes.
    static std::vector<Byte> MakePaintworks (size_t lines)
    {
        std::vector<Byte>  bytes;



        for (int color = 0; color < 16; color++)
        {
            bytes.push_back ((Byte) (color * 0x11));
            bytes.push_back ((Byte) color);
        }

        bytes.push_back (15);
        bytes.push_back (0);
        bytes.resize (0x222, 0xFF);

        for (size_t run = 0; run < lines * 160 / 256; run++)
        {
            bytes.push_back (0xFF);
            bytes.push_back (0x11);
        }

        return bytes;
    }


    static FileFacts MakePnt (Word auxType)
    {
        FileFacts  facts;



        facts.volume     = VolumeKind::ProDos;
        facts.type       = 0xC0;
        facts.auxType    = auxType;
        facts.hasAuxType = true;

        return facts;
    }


    TEST_METHOD (MatchesPaintworks_OfAnUnclaimedAuxType_ByItsLayout)
    {
        std::vector<Byte>  picture = MakePaintworks (200);
        std::vector<Byte>  bad     = picture;
        DecodedFile        file;
        std::wstring       error;



        Assert::IsTrue  (SuperHiRes::MatchesPaintworks (MakePnt (0x8000), picture), L"Draw Plus's aux type");
        Assert::IsFalse (SuperHiRes::MatchesPaintworks (MakePnt (0x0001), picture), L"a packed screen's aux type");
        Assert::IsFalse (SuperHiRes::MatchesPacked     (MakePnt (0x8000), picture));

        AssertSucceeded  (SuperHiRes::DecodePaintworks (picture, MakePnt (0x8000), DecodeOptions(), file, error));
        Assert::AreEqual (200, file.height);

        bad[1] = 0x10;
        Assert::IsFalse (SuperHiRes::MatchesPaintworks (MakePnt (0x8000), bad), L"a color word with a top bit set");

        bad    = picture;
        bad[32] = 16;
        Assert::IsFalse (SuperHiRes::MatchesPaintworks (MakePnt (0x8000), bad), L"a background color past the palette");

        Assert::IsFalse (SuperHiRes::MatchesPaintworks (MakePnt (0x8000), MakePaintworks (100)), L"too few lines");
        Assert::IsFalse (SuperHiRes::MatchesPaintworks (MakePnt (0x8000), MakePaintworks (420)), L"bytes left past 400 lines");

        bad = MakePaintworks (220);
        bad.pop_back();
        Assert::IsTrue (SuperHiRes::MatchesPaintworks (MakePnt (0x8000), bad), L"a last run cut short");
    }


    TEST_METHOD (MatchesPacked_OfAnUnclaimedAuxType_ByItsLayout)
    {
        std::vector<Byte>  screen;
        std::vector<Byte>  preferred = { 9, 0, 0, 0, 4, 'M', 'A', 'I', 'N', 8, 0, 0, 0, 3, 'X', 'Y', 'Z' };



        for (size_t run = 0; run < SuperHiRes::kScreenBytes / 256; run++)
        {
            screen.push_back (0xFF);
            screen.push_back (0x00);
        }

        Assert::IsTrue  (SuperHiRes::MatchesPacked     (MakePnt (0x8000), screen), L"a packed screen");
        Assert::IsFalse (SuperHiRes::MatchesPaintworks (MakePnt (0x8000), screen));
        Assert::IsTrue  (SuperHiRes::MatchesPacked     (MakePnt (0x8000), preferred), L"Apple Preferred blocks");

        screen.push_back (0x00);
        Assert::IsFalse (SuperHiRes::MatchesPacked (MakePnt (0x8000), screen), L"a byte left over");

        preferred[0] = 10;
        Assert::IsFalse (SuperHiRes::MatchesPacked (MakePnt (0x8000), preferred), L"blocks that don't fill the file");
        Assert::IsFalse (SuperHiRes::MatchesPacked (MakePnt (0x8000), std::vector<Byte> (64, 0x41)), L"neither layout");
    }
};



TEST_CLASS (Lz4fhTests)
{
public:

    TEST_METHOD (Unpack_CopiesLiteralsAndMatches)
    {
        std::vector<Byte>  in = { 0x66, 0x20, 'A', 'B', 0x00, 0x00, 0x0F, 254 };
        std::vector<Byte>  page;



        AssertSucceeded (Lz4fh::Unpack (in, page));

        Assert::AreEqual ((size_t) 8192, page.size());
        Assert::AreEqual (std::string ("ABABAB"), std::string (page.begin(), page.begin() + 6));
        Assert::AreEqual ((Byte) 0, page[6]);
    }


    TEST_METHOD (Render_PreviewsAsAHiResPicture)
    {
        FileEntry       entry;
        FilePayload     payload;
        PreviewContent  content;
        MemoryBus       bus;



        entry.name       = "PICTURE";
        entry.type       = 0x08;
        entry.auxType    = 0x8066;
        entry.hasAuxType = true;
        payload.bytes    = { 0x66, 0x1F, 0x7F, 254 };

        AssertSucceeded (PreviewDecoder::Render (entry, VolumeKind::ProDos, payload, PreviewDecoder::HexForm::Auto, bus, content));

        Assert::IsTrue   (content.kind == PreviewContent::Kind::Picture);
        Assert::IsTrue   (content.pictureMode == PicturePreview::Mode::HiRes);
        Assert::AreEqual ((size_t) 8192, content.bytes.size());
        Assert::AreEqual ((Byte) 0x7F, content.bytes[0]);
    }
};



TEST_CLASS (ShapeTableTests)
{
public:

    TEST_METHOD (Check_AcceptsATableAndFailsAnUnendedShape)
    {
        std::vector<Byte>  table = { 2, 0, 6, 0, 8, 0, 0x2D, 0x00, 0x12, 0x00 };
        std::vector<Byte>  cut   = { 1, 0, 4, 0, 0x2D, 0x2D };
        DecodedFile        file;
        std::wstring       error;



        Assert::IsTrue  (ShapeTable::Check (table));
        Assert::IsFalse (ShapeTable::Check (cut));

        AssertSucceeded (ShapeTable::Decode (table, FileFacts(), DecodeOptions(), file, error));
        Assert::IsTrue  (file.kind == DecodedFile::Kind::Picture);
        Assert::IsFalse (file.bgra.empty());
    }
};


TEST_CLASS (FontrixFontTests)
{
public:

    TEST_METHOD (Decode_ProportionalGlyphsFromTheTable)
    {
        std::vector<Byte>  bytes (0x20, 0);
        FileFacts          facts;
        DecodedFile        file;
        std::wstring       error;



        bytes[0x10] = 2;
        bytes[0x11] = 'A';
        bytes[0x12] = 1;
        bytes[0x14] = 2;
        bytes[0x18] = 0x90;
        bytes[0x19] = 0xF7;
        bytes[0x1A] = 0xB2;

        bytes.resize (0x20 + 2 * ('A' - 32), 0);
        bytes.insert (bytes.end(), { 0x80, 0x00, 0x82, 0x00, 0x84, 0x00 });
        bytes.resize (0x80, 0);
        bytes.insert (bytes.end(), { 0x01, 0x03, 0x05, 0x00 });

        facts.volume = VolumeKind::Dos33;
        facts.type   = 0x04;
        facts.name   = "SET.TEST";

        Assert::IsTrue (FontrixFont::Matches (facts, bytes));
        AssertSucceeded (FontrixFont::Decode (bytes, facts, DecodeOptions(), file, error));
        Assert::IsTrue (file.kind == DecodedFile::Kind::Picture);

        bytes[0x18] = 0;
        Assert::IsFalse (FontrixFont::Matches (facts, bytes), L"Without the signature");
    }
};
