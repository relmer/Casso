#include "Pch.h"

#include "Core/MemoryBus.h"
#include "Core/EmuCpu.h"
#include "Devices/RamDevice.h"
#include "Devices/RomDevice.h"
#include "Machines/Apple2/Common/AppleTextMode.h"
#include "Machines/Apple2/Common/Apple80ColTextMode.h"
#include "Machines/Apple2/Common/AppleLoResMode.h"
#include "Machines/Apple2/Common/AppleHiResMode.h"
#include "Machines/Apple2/Common/AppleDoubleHiResMode.h"
#include "Machines/Apple2/Common/CharacterRom.h"
#include "Machines/Apple2/Common/CharacterRomData.h"
#include "FixtureProvider.h"
#include "Machines/Apple2/Common/NtscColorTable.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
namespace fs = std::filesystem;


static constexpr int kFbW = 560;
static constexpr int kFbH = 384;

static constexpr uint32_t kGreen = 0xFF00FF00u;
static constexpr uint32_t kBlack = 0xFF000000u;
static constexpr uint32_t kWhite = 0xFFFFFFFFu;

// Lo-res color table. Spelled out rather than read from kAppleColors, so a
// slip in the one canonical table is still caught here. Colors 3, 6, 9 and
// 12 are the four HGR reaches by artifact and carry HGR's values -- see the
// "Why ONE table" note in Video/NtscColorTable.h.
static const uint32_t kExpectedLoRes[16] =
{
    0xFF000000,   //  0: Black
    0xFFDD2266,   //  1: Magenta
    0xFF000099,   //  2: Dark Blue
    0xFFFF44FD,   //  3: Purple
    0xFF008431,   //  4: Dark Green
    0xFF555555,   //  5: Gray 1
    0xFF14CFFF,   //  6: Medium Blue
    0xFF66AAFF,   //  7: Light Blue
    0xFF885500,   //  8: Brown
    0xFFFF6A3C,   //  9: Orange
    0xFFAAAAAA,   // 10: Gray 2
    0xFFFF8888,   // 11: Pink
    0xFF14F53C,   // 12: Light Green
    0xFFFFFF00,   // 13: Yellow
    0xFF44FFDD,   // 14: Aquamarine
    0xFFFFFFFF,   // 15: White
};





////////////////////////////////////////////////////////////////////////////////
//
//  TextAddr
//
//  Interleaved text-page address for (row, col) on page 1 -- mirrors
//  AppleTextMode::GetRowBaseAddress (private) for the dirty-row tests below.
//
////////////////////////////////////////////////////////////////////////////////

static Word TextAddr (int row, int col)
{
    return static_cast<Word> (0x0400 + 128 * (row % 8) + 40 * (row / 8) + col);
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoRenderWithMemoryTests
//
//  Adversarial tests that PROVE video rendering actually works end-to-end.
//  These tests verify specific pixel patterns, exact colors, and address
//  calculations -- not just "non-black" or "didn't crash".
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (VideoRenderWithMemoryTests)
{
public:

    TEST_METHOD (TextMode_RenderWithMemory_ProducesNonBlackOutput)
    {
        MemoryBus  bus;
        bool       hasNonBlack = false;
        RamDevice ram (0x0000, 0x0BFF);
        bus.AddDevice (&ram);

        std::vector<Byte> mem (0x10000, 0x00);
        mem[0x0400] = 0xC1;

        AppleTextMode textMode (bus);
        textMode.SetPage2 (false);

        std::vector<uint32_t> fb (kFbW * kFbH, kBlack);
        textMode.Render (mem.data(), fb.data(), kFbW, kFbH);


        for (int i = 0; i < kFbW * kFbH && !hasNonBlack; i++)
        {
            if (fb[i] != kBlack)
            {
                hasNonBlack = true;
            }
        }

        Assert::IsTrue (hasNonBlack,
            L"Rendering with memory pointer should produce non-black output");
    }


    // Dirty-row rendering

    // Oracle: incremental dirty-row rendering into a reused framebuffer must be
    // pixel-identical to a from-scratch full render of the final screen.
    TEST_METHOD (TextMode_DirtyRow_MatchesFullRender_AfterEdits)
    {
        MemoryBus bus;
        RamDevice ram (0x0000, 0x0BFF);
        bus.AddDevice (&ram);

        std::vector<Byte> mem (0x10000, 0xA0);

        // A screenful of distinct normal-range glyphs ($80-$FF, no flash).
        for (int row = 0; row < 24; row++)
        {
            for (int col = 0; col < 40; col++)
            {
                mem[TextAddr (row, col)] =
                    static_cast<Byte> (0xA0 + ((row * 40 + col) % 0x40));
            }
        }

        AppleTextMode         incr (bus);
        std::vector<uint32_t> fbIncr (kFbW * kFbH, kBlack);

        incr.Render (mem.data(), fbIncr.data(), kFbW, kFbH);   // first = full

        // Edits on three separate rows; every other row is unchanged.
        mem[TextAddr (0, 0)]   = 0xC1;
        mem[TextAddr (5, 20)]  = 0xC2;
        mem[TextAddr (23, 39)] = 0xC3;

        incr.Render (mem.data(), fbIncr.data(), kFbW, kFbH);   // dirty rows only

        // Oracle: a fresh instance renders the final memory in one full pass.
        AppleTextMode         oracle (bus);
        std::vector<uint32_t> fbOracle (kFbW * kFbH, kBlack);

        oracle.Render (mem.data(), fbOracle.data(), kFbW, kFbH);

        Assert::IsTrue (fbIncr == fbOracle,
            L"dirty-row render must equal a full render pixel-for-pixel");
    }


    // A flash-phase flip must re-raster a row that holds a flashing glyph
    // ($40-$7F), even though no memory byte changed.
    TEST_METHOD (TextMode_DirtyRow_FlashFlipRerastersFlashingRow)
    {
        MemoryBus  bus;
        uint32_t   flashOnPixel  = 0;
        uint32_t   flashOffPixel = 0;
        RamDevice ram (0x0000, 0x0BFF);
        bus.AddDevice (&ram);

        std::vector<Byte> mem (0x10000, 0xA0);   // normal spaces
        mem[TextAddr (2, 0)] = 0x60;             // flashing glyph on row 2

        AppleTextMode         tm (bus);
        std::vector<uint32_t> fb (kFbW * kFbH, kBlack);

        tm.SetFlashState (true);
        tm.Render (mem.data(), fb.data(), kFbW, kFbH);         // full
        flashOnPixel = fb[(2 * 8 * 2) * kFbW + 0]; // row 2, first pixel

        tm.SetFlashState (false);
        tm.Render (mem.data(), fb.data(), kFbW, kFbH);         // flip: row 2 re-rasters
        flashOffPixel = fb[(2 * 8 * 2) * kFbW + 0];

        Assert::AreNotEqual (flashOnPixel, flashOffPixel,
            L"flash flip must re-raster the flashing glyph's row");
    }


    // An unchanged screen skips every row (cache hit); InvalidateCache forces a
    // full repaint that overwrites the whole framebuffer.
    TEST_METHOD (TextMode_DirtyRow_InvalidateForcesFullRepaint)
    {
        MemoryBus  bus;
        uint32_t   kJunk       = 0;
        bool       anyTouched  = false;
        bool       anyJunkLeft = false;
        RamDevice ram (0x0000, 0x0BFF);
        bus.AddDevice (&ram);

        std::vector<Byte> mem (0x10000, 0xC1);   // all normal 'A'

        AppleTextMode         tm (bus);
        std::vector<uint32_t> fb (kFbW * kFbH, kBlack);

        tm.Render (mem.data(), fb.data(), kFbW, kFbH);   // full

        // Corrupt the framebuffer, then re-render the SAME screen: with the
        // cache valid and the target unchanged, every row is a cache hit, so
        // the corruption survives untouched.
        kJunk = 0xDEADBEEFu;
        for (auto & p : fb) { p = kJunk; }

        tm.Render (mem.data(), fb.data(), kFbW, kFbH);

        for (auto p : fb) { if (p != kJunk) { anyTouched = true; break; } }
        Assert::IsFalse (anyTouched, L"unchanged screen must skip all rows");

        // Invalidate -> next render fully repaints (the text grid covers the
        // whole 560x384 frame), so no junk remains.
        tm.InvalidateCache();
        tm.Render (mem.data(), fb.data(), kFbW, kFbH);

        for (auto p : fb) { if (p == kJunk) { anyJunkLeft = true; break; } }
        Assert::IsFalse (anyJunkLeft, L"InvalidateCache must force a full repaint");
    }


    // Dirty-row rendering (80-col: aux + main interleave)

    TEST_METHOD (Text80_DirtyRow_MatchesFullRender_AfterEdits)
    {
        MemoryBus bus;
        RamDevice ram (0x0000, 0x0BFF);
        bus.AddDevice (&ram);

        std::vector<Byte> aux (0x10000, 0xA0);

        // Even columns come from aux, odd from main -- write both.
        auto put80 = [&] (int row, int col, Byte v)
        {
            Word rowBase = TextAddr (row, 0);
            int  memCol  = col / 2;
            if (col % 2 == 0) { aux[rowBase + memCol] = v; }
            else              { bus.WriteByte (static_cast<Word> (rowBase + memCol), v); }
        };

        for (int row = 0; row < 24; row++)
        {
            for (int col = 0; col < 80; col++)
            {
                put80 (row, col, static_cast<Byte> (0xA0 + ((row * 80 + col) % 0x40)));
            }
        }

        Apple80ColTextMode    incr (bus);
        incr.SetAuxMemory (aux.data());
        std::vector<uint32_t> fbIncr (kFbW * kFbH, kBlack);

        incr.Render (nullptr, fbIncr.data(), kFbW, kFbH);   // first = full

        // Edits on separate rows, touching both an aux (even) and main (odd) cell.
        put80 (0, 0, 0xC1);     // aux
        put80 (5, 21, 0xC2);    // main
        put80 (23, 79, 0xC3);   // main

        incr.Render (nullptr, fbIncr.data(), kFbW, kFbH);   // dirty rows only

        Apple80ColTextMode    oracle (bus);
        oracle.SetAuxMemory (aux.data());
        std::vector<uint32_t> fbOracle (kFbW * kFbH, kBlack);

        oracle.Render (nullptr, fbOracle.data(), kFbW, kFbH);

        Assert::IsTrue (fbIncr == fbOracle,
            L"80-col dirty-row render must equal a full render pixel-for-pixel");
    }


    TEST_METHOD (Text80_DirtyRow_FlashFlipRerastersFlashingRow)
    {
        MemoryBus  bus;
        uint32_t   onPixel  = 0;
        uint32_t   offPixel = 0;
        RamDevice ram (0x0000, 0x0BFF);
        bus.AddDevice (&ram);

        std::vector<Byte> aux (0x10000, 0xA0);
        aux[TextAddr (2, 0)] = 0x60;   // flashing glyph, aux column 0 of row 2

        Apple80ColTextMode    tm (bus);
        tm.SetAuxMemory (aux.data());
        std::vector<uint32_t> fb (kFbW * kFbH, kBlack);

        tm.SetFlashState (true);
        tm.Render (nullptr, fb.data(), kFbW, kFbH);
        onPixel = fb[(2 * 8 * 2) * kFbW + 0];

        tm.SetFlashState (false);
        tm.Render (nullptr, fb.data(), kFbW, kFbH);
        offPixel = fb[(2 * 8 * 2) * kFbW + 0];

        Assert::AreNotEqual (onPixel, offPixel,
            L"flash flip must re-raster the 80-col flashing glyph's row");
    }


    TEST_METHOD (Text80_DirtyRow_InvalidateForcesFullRepaint)
    {
        MemoryBus  bus;
        uint32_t   kJunk       = 0;
        bool       anyTouched  = false;
        bool       anyJunkLeft = false;
        RamDevice ram (0x0000, 0x0BFF);
        bus.AddDevice (&ram);

        std::vector<Byte> aux (0x10000, 0xC1);   // all normal 'A' in aux
        for (Word a = 0x0400; a <= 0x07FF; a++) { bus.WriteByte (a, 0xC1); }

        Apple80ColTextMode    tm (bus);
        tm.SetAuxMemory (aux.data());
        std::vector<uint32_t> fb (kFbW * kFbH, kBlack);

        tm.Render (nullptr, fb.data(), kFbW, kFbH);

        kJunk = 0xDEADBEEFu;
        for (auto & p : fb) { p = kJunk; }

        tm.Render (nullptr, fb.data(), kFbW, kFbH);   // unchanged -> skip all

        for (auto p : fb) { if (p != kJunk) { anyTouched = true; break; } }
        Assert::IsFalse (anyTouched, L"unchanged 80-col screen must skip all rows");

        tm.InvalidateCache();
        tm.Render (nullptr, fb.data(), kFbW, kFbH);

        for (auto p : fb) { if (p == kJunk) { anyJunkLeft = true; break; } }
        Assert::IsFalse (anyJunkLeft, L"InvalidateCache must force a full 80-col repaint");
    }

    TEST_METHOD (TextMode_RenderWithNullMemory_FallsBackToBus)
    {
        MemoryBus  bus;
        bool       hasGreen = false;
        RamDevice ram (0x0000, 0x0BFF);
        bus.AddDevice (&ram);

        bus.WriteByte (0x0400, 0xC1);

        AppleTextMode textMode (bus);
        textMode.SetPage2 (false);

        std::vector<uint32_t> fb (kFbW * kFbH, 0);
        textMode.Render (nullptr, fb.data(), kFbW, kFbH);


        for (int y = 0; y < 16 && !hasGreen; y++)
        {
            for (int x = 0; x < 14 && !hasGreen; x++)
            {
                if (fb[y * kFbW + x] == kGreen)
                {
                    hasGreen = true;
                }
            }
        }

        Assert::IsTrue (hasGreen,
            L"Null videoRam should fall back to bus and still render 'A'");
    }

    TEST_METHOD (TextMode_NormalA_ExactGlyphPixelPattern)
    {
        MemoryBus  bus;
        int        romOffset = 0;



        // Verify every pixel of the 'A' glyph matches CharacterRom exactly.
        // $C1 normal 'A': glyphIndex = $C1 - $80 = $41, romOffset = ($41-$20)*8 = 264
        std::vector<Byte> mem (0x10000, 0xA0);
        mem[0x0400] = 0xC1;

        RamDevice ram (0x0000, 0x0BFF);
        bus.AddDevice (&ram);

        AppleTextMode textMode (bus);
        textMode.SetPage2 (false);

        std::vector<uint32_t> fb (kFbW * kFbH, 0);
        textMode.Render (mem.data(), fb.data(), kFbW, kFbH);

        romOffset = (0x41 - 0x20) * 8;

        for (int py = 0; py < 8; py++)
        {
            Byte glyphRow = kApple2CharRom[romOffset + py];

            for (int px = 0; px < 7; px++)
            {
                bool      expectOn      = (glyphRow & (1 << px)) != 0;
                uint32_t  expectedColor = expectOn ? kGreen : kBlack;

                int       fbX    = px * 2;
                int       fbY    = py * 2;
                uint32_t  actual = fb[fbY * kFbW + fbX];

                Assert::AreEqual (expectedColor, actual,
                    std::format (L"'A' pixel ({},{}) byte=${:02X} expect={}",
                        px, py, glyphRow, expectOn ? L"green" : L"black").c_str());
            }
        }
    }

    TEST_METHOD (TextMode_InverseSpace_EntireCellGreen)
    {
        MemoryBus bus;



        // $20 in inverse range. Space glyph = all zeros. Inverse flips all ON.
        std::vector<Byte> mem (0x10000, 0xA0);
        mem[0x0400] = 0x20;

        RamDevice ram (0x0000, 0x0BFF);
        bus.AddDevice (&ram);

        AppleTextMode textMode (bus);
        textMode.SetPage2 (false);

        std::vector<uint32_t> fb (kFbW * kFbH, 0);
        textMode.Render (mem.data(), fb.data(), kFbW, kFbH);

        for (int y = 0; y < 16; y++)
        {
            for (int x = 0; x < 14; x++)
            {
                Assert::AreEqual (kGreen, fb[y * kFbW + x],
                    std::format (L"Inverse space ({},{}) must be green", x, y).c_str());
            }
        }
    }

    TEST_METHOD (TextMode_NormalSpace_EntireCellBlack)
    {
        MemoryBus bus;



        // $A0 normal space = all zeros, no inversion = all black.
        std::vector<Byte> mem (0x10000, 0xA0);

        RamDevice ram (0x0000, 0x0BFF);
        bus.AddDevice (&ram);

        AppleTextMode textMode (bus);
        textMode.SetPage2 (false);

        std::vector<uint32_t> fb (kFbW * kFbH, kGreen);  // Pre-fill green
        textMode.Render (mem.data(), fb.data(), kFbW, kFbH);

        for (int y = 0; y < 16; y++)
        {
            for (int x = 0; x < 14; x++)
            {
                Assert::AreEqual (kBlack, fb[y * kFbW + x],
                    std::format (L"Normal space ({},{}) must be black", x, y).c_str());
            }
        }
    }

    TEST_METHOD (TextMode2KRom_InverseLetter_IsComplementOfNormal)
    {
        CharacterRomData            romData;
        std::unique_ptr<MemoryBus>  busOwner = std::make_unique<MemoryBus>();   // heap: the page tables overflow the frame (C6262)
        MemoryBus                &  bus      = *busOwner;



        // Regression: with the real ][/][+ 2KB video ROM, the inverse
        // range ($00-$3F) decoded to already-inverted glyphs while the
        // renderer ALSO XOR-inverts them, so an inverse letter rendered
        // identically to its normal twin (an invisible menu highlight).
        // Build a synthetic 2KB ROM whose low 7 bits hold an asymmetric
        // pattern in every range (bit 7 = range marker only) and assert an
        // inverse letter is the pixel-complement of the normal letter.
        std::vector<Byte> rom (2048, 0);

        for (int c = 0; c < 256; c++)
        {
            Byte marker = ((c & 0x40) != 0) ? 0x80 : 0x00;

            for (int y = 0; y < 8; y++)
            {
                rom[c * 8 + y] = static_cast<Byte> (0x01 | marker);
            }
        }

        Assert::AreEqual (S_OK, romData.LoadFromMemory (rom.data(), rom.size()),
            L"Synthetic 2KB ROM must load");
        Assert::IsFalse (romData.HasAltCharSet(),
            L"2K ROM must report no alt char set");

        std::vector<Byte> mem (0x10000, 0xA0);
        RamDevice ram (0x0000, 0x0BFF);
        bus.AddDevice (&ram);

        AppleTextMode textMode (bus, romData);
        textMode.SetPage2 (false);

        mem[0x0400] = 0xC1;    // normal-range glyph
        std::vector<uint32_t> fbNormal (kFbW * kFbH, 0);
        textMode.Render (mem.data(), fbNormal.data(), kFbW, kFbH);

        mem[0x0400] = 0x01;    // inverse-range glyph (same shape)
        std::vector<uint32_t> fbInverse (kFbW * kFbH, 0);
        textMode.Render (mem.data(), fbInverse.data(), kFbW, kFbH);

        for (int px = 0; px < 7; px++)
        {
            uint32_t normalPixel  = fbNormal[px * 2];
            uint32_t inversePixel = fbInverse[px * 2];

            Assert::AreNotEqual (normalPixel, inversePixel,
                std::format (L"Inverse pixel {} must differ from normal (not double-inverted)",
                    px).c_str());
        }
    }


    TEST_METHOD (TextMode_All24RowAddresses_Correct)
    {
        MemoryBus bus;



        // Verify interleaved row addresses for ALL 24 rows
        Word expected[24];

        for (int r = 0; r < 24; r++)
        {
            expected[r] = static_cast<Word> (0x0400 + 128 * (r % 8) + 40 * (r / 8));
        }

        std::vector<Byte> mem (0x10000, 0xA0);

        for (int r = 0; r < 24; r++)
        {
            mem[expected[r]] = 0xC1;
        }

        RamDevice ram (0x0000, 0x0BFF);
        bus.AddDevice (&ram);

        AppleTextMode textMode (bus);
        textMode.SetPage2 (false);

        std::vector<uint32_t> fb (kFbW * kFbH, 0);
        textMode.Render (mem.data(), fb.data(), kFbW, kFbH);

        for (int r = 0; r < 24; r++)
        {
            int   fbY      = r * 16;
            bool  hasGreen = false;

            for (int y = fbY; y < fbY + 16 && !hasGreen; y++)
            {
                for (int x = 0; x < 14 && !hasGreen; x++)
                {
                    if (fb[y * kFbW + x] == kGreen)
                    {
                        hasGreen = true;
                    }
                }
            }

            Assert::IsTrue (hasGreen,
                std::format (L"Row {} (addr=${:04X}) must render 'A'",
                    r, expected[r]).c_str());
        }
    }

    TEST_METHOD (TextMode_Page2_ReadsFrom0800)
    {
        MemoryBus  bus;
        bool       hasGreen = false;



        std::vector<Byte> mem (0x10000, 0xA0);
        mem[0x0800] = 0xC1;

        RamDevice ram (0x0000, 0x0BFF);
        bus.AddDevice (&ram);

        AppleTextMode textMode (bus);
        textMode.SetPage2 (true);

        std::vector<uint32_t> fb (kFbW * kFbH, 0);
        textMode.Render (mem.data(), fb.data(), kFbW, kFbH);


        for (int y = 0; y < 16 && !hasGreen; y++)
        {
            for (int x = 0; x < 14 && !hasGreen; x++)
            {
                if (fb[y * kFbW + x] == kGreen)
                {
                    hasGreen = true;
                }
            }
        }

        Assert::IsTrue (hasGreen, L"Page 2 should read from $0800");
    }

    TEST_METHOD (TextMode_Page2_DoesNotShowPage1Data)
    {
        MemoryBus bus;



        std::vector<Byte> mem (0x10000, 0xA0);
        mem[0x0400] = 0xC1;  // 'A' on page 1 only

        RamDevice ram (0x0000, 0x0BFF);
        bus.AddDevice (&ram);

        AppleTextMode textMode (bus);
        textMode.SetPage2 (true);

        std::vector<uint32_t> fb (kFbW * kFbH, kGreen);
        textMode.Render (mem.data(), fb.data(), kFbW, kFbH);

        for (int y = 0; y < 16; y++)
        {
            for (int x = 0; x < 14; x++)
            {
                Assert::AreEqual (kBlack, fb[y * kFbW + x],
                    L"Page 2 must NOT show page 1 data");
            }
        }
    }

    TEST_METHOD (LoRes_TopBottomNybbles_DifferentColors)
    {
        MemoryBus  bus;
        int        blockH = 0;



        // $72: low nybble = 2 (dark blue top), high nybble = 7 (light blue bottom)
        std::vector<Byte> mem (0x10000, 0x00);
        mem[0x0400] = 0x72;

        RamDevice ram (0x0000, 0x0BFF);
        bus.AddDevice (&ram);

        AppleLoResMode lores (bus);
        lores.SetPage2 (false);

        std::vector<uint32_t> fb (kFbW * kFbH, 0);
        lores.Render (mem.data(), fb.data(), kFbW, kFbH);

        blockH = kFbH / 48;

        Assert::AreEqual (kExpectedLoRes[2], fb[0],
            L"Low nybble 2 should render dark blue in top block");

        Assert::AreEqual (kExpectedLoRes[7], fb[blockH * kFbW],
            L"High nybble 7 should render light blue in bottom block");
    }

    TEST_METHOD (LoRes_All16Colors_MatchExpectedRGBA)
    {
        MemoryBus  bus;
        int        blockW = 0;



        std::vector<Byte> mem (0x10000, 0x00);

        for (int c = 0; c < 16; c++)
        {
            mem[0x0400 + c] = static_cast<Byte> (c);
        }

        RamDevice ram (0x0000, 0x0BFF);
        bus.AddDevice (&ram);

        AppleLoResMode lores (bus);
        lores.SetPage2 (false);

        std::vector<uint32_t> fb (kFbW * kFbH, 0);
        lores.Render (mem.data(), fb.data(), kFbW, kFbH);

        blockW = kFbW / 40;

        for (int c = 0; c < 16; c++)
        {
            int fbX = c * blockW;
            Assert::AreEqual (kExpectedLoRes[c], fb[fbX],
                std::format (L"Lo-res color {} should be ${:08X}", c, kExpectedLoRes[c]).c_str());
        }
    }

    TEST_METHOD (LoRes_Page2_ReadsFrom0800)
    {
        MemoryBus bus;



        std::vector<Byte> mem (0x10000, 0x00);
        mem[0x0800] = 0xFF;

        RamDevice ram (0x0000, 0x0BFF);
        bus.AddDevice (&ram);

        AppleLoResMode lores (bus);
        lores.SetPage2 (true);

        std::vector<uint32_t> fb (kFbW * kFbH, 0);
        lores.Render (mem.data(), fb.data(), kFbW, kFbH);

        Assert::AreEqual (kWhite, fb[0],
            L"Lo-res page 2 should read from $0800");
    }

    TEST_METHOD (HiRes_SingleByte_7PixelsDecoded)
    {
        MemoryBus bus;



        // $55 = 01010101: bit7=0 (palette 0), bits 0,2,4,6 ON
        std::vector<Byte> mem (0x10000, 0x00);
        mem[0x2000] = 0x55;

        RamDevice ram (0x0000, 0x5FFF);
        bus.AddDevice (&ram);

        AppleHiResMode hires (bus);
        hires.SetPage2 (false);

        std::vector<uint32_t> fb (kFbW * kFbH, 0);
        hires.Render (mem.data(), fb.data(), kFbW, kFbH);

        // Bits 0,2,4,6 are ON (isolated pixels — no adjacent pair)
        for (int bit = 0; bit < 7; bit++)
        {
            bool      expectOn = (0x55 & (1 << bit)) != 0;
            uint32_t  pixel    = fb[bit * 2];

            if (expectOn)
            {
                Assert::AreNotEqual (kNtscBlack, pixel,
                    std::format (L"Bit {} of $55 should be non-black", bit).c_str());
            }
            else
            {
                Assert::AreEqual (kNtscBlack, pixel,
                    std::format (L"Bit {} of $55 should be black", bit).c_str());
            }
        }
    }

    TEST_METHOD (HiRes_PaletteBit_ChangesColorGroup)
    {
        MemoryBus bus;



        // Palette 0: even col = violet. Palette 1: even col = blue.
        std::vector<Byte> mem (0x10000, 0x00);
        mem[0x2000] = 0x01;  // Palette 0, bit 0 ON (even col 0)
        mem[0x2001] = 0x81;  // Palette 1, bit 0 ON (even col 7)

        RamDevice ram (0x0000, 0x5FFF);
        bus.AddDevice (&ram);

        AppleHiResMode hires (bus);
        hires.SetPage2 (false);

        std::vector<uint32_t> fb (kFbW * kFbH, 0);
        hires.Render (mem.data(), fb.data(), kFbW, kFbH);

        Assert::AreEqual (kNtscViolet, fb[0],
            L"Palette 0 even col should be violet");

        // The palette bit delays its byte by a half-dot, so pixel 7 starts
        // one framebuffer column to the right of 7 * 2.
        Assert::AreEqual (kNtscBlack, fb[7 * 2],
            L"Palette 1 shifts its pixel right by a half-dot");
        Assert::AreEqual (kNtscOrange, fb[7 * 2 + 1],
            L"Palette 1 odd col should be orange");
    }

    TEST_METHOD (HiRes_AdjacentPixels_RenderWhite)
    {
        MemoryBus bus;



        std::vector<Byte> mem (0x10000, 0x00);
        mem[0x2000] = 0x03;

        RamDevice ram (0x0000, 0x5FFF);
        bus.AddDevice (&ram);

        AppleHiResMode hires (bus);
        hires.SetPage2 (false);

        std::vector<uint32_t> fb (kFbW * kFbH, 0);
        hires.Render (mem.data(), fb.data(), kFbW, kFbH);

        Assert::AreEqual (kNtscWhite, fb[0],
            L"Adjacent ON pixels should render white");
        Assert::AreEqual (kNtscWhite, fb[1 * 2],
            L"Both adjacent ON pixels should be white");
    }

    TEST_METHOD (HiRes_Page2_ReadsFrom4000)
    {
        MemoryBus bus;



        std::vector<Byte> mem (0x10000, 0x00);
        mem[0x4000] = 0x03;

        RamDevice ram (0x0000, 0x5FFF);
        bus.AddDevice (&ram);

        AppleHiResMode hires (bus);
        hires.SetPage2 (true);

        std::vector<uint32_t> fb (kFbW * kFbH, 0);
        hires.Render (mem.data(), fb.data(), kFbW, kFbH);

        Assert::AreEqual (kNtscWhite, fb[0],
            L"Hi-res page 2 should read from $4000");
    }

    TEST_METHOD (TextMode_MixedMode_BottomRowAddressesValid)
    {
        // In mixed mode, bottom 4 text rows (20-23) show text.
        // Verify those row addresses are correct.
        Word expected20 = static_cast<Word> (0x0400 + 128 * (20 % 8) + 40 * (20 / 8));
        Word expected21 = static_cast<Word> (0x0400 + 128 * (21 % 8) + 40 * (21 / 8));
        Word expected22 = static_cast<Word> (0x0400 + 128 * (22 % 8) + 40 * (22 / 8));
        Word expected23 = static_cast<Word> (0x0400 + 128 * (23 % 8) + 40 * (23 / 8));

        Assert::AreEqual (static_cast<Word> (0x0650), expected20, L"Row 20 = $0650");
        Assert::AreEqual (static_cast<Word> (0x06D0), expected21, L"Row 21 = $06D0");
        Assert::AreEqual (static_cast<Word> (0x0750), expected22, L"Row 22 = $0750");
        Assert::AreEqual (static_cast<Word> (0x07D0), expected23, L"Row 23 = $07D0");
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  ColorDecodeAlignmentTests
//
//  Color is a function of the dot history and the local subcarrier phase,
//  with no cell boundaries anywhere in the signal. Four consecutive lit dots
//  span exactly one subcarrier period, fully lit, which has zero chroma --
//  so it is white at every phase, and the result cannot depend on where the
//  run begins.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ColorDecodeAlignmentTests)
{
public:

    // Control: dots 4,5,6,7 (aux bits 4-6 = 0x70, main bit 0 = 0x01).
    TEST_METHOD (Dhr_FourLitDots_CellAligned_AreWhite)
    {
        MemoryBus bus;
        RamDevice ram (0x0000, 0x5FFF);
        bus.AddDevice (&ram);

        std::vector<Byte> aux  (0x10000, 0x00);
        std::vector<Byte> main (0x10000, 0x00);
        aux[0x2000]  = 0x70;
        main[0x2000] = 0x01;

        AppleDoubleHiResMode dhr (bus);
        dhr.SetAuxMemory (aux.data());
        dhr.SetPage2 (false);
        dhr.SetMonochrome (false);

        std::vector<uint32_t> fb (kFbW * kFbH, 0);
        dhr.Render (main.data(), fb.data(), kFbW, kFbH);

        for (int x = 0; x < 12; x++)
        {
            uint32_t expected = (x >= 4 && x <= 7) ? kWhite : kBlack;

            Assert::AreEqual (expected, fb[x],
                std::format (L"aligned run: dot {} got 0x{:08X}", x, fb[x]).c_str());
        }
    }

    // The same four-dot run started two dots later: dots 6,7,8,9 (aux bit 6
    // = 0x40, main bits 0-2 = 0x07). Straddles the 4-7 / 8-11 boundary. The
    // run itself is white; the unlit dots sharing a cell with it have that
    // cell's color, as the fringe at a run's ends does on a monitor.
    TEST_METHOD (Dhr_FourLitDots_CellStraddling_AreWhite)
    {
        MemoryBus bus;
        RamDevice ram (0x0000, 0x5FFF);
        bus.AddDevice (&ram);

        std::vector<Byte> aux  (0x10000, 0x00);
        std::vector<Byte> main (0x10000, 0x00);
        aux[0x2000]  = 0x40;
        main[0x2000] = 0x07;

        AppleDoubleHiResMode dhr (bus);
        dhr.SetAuxMemory (aux.data());
        dhr.SetPage2 (false);
        dhr.SetMonochrome (false);

        std::vector<uint32_t> fb (kFbW * kFbH, 0);
        dhr.Render (main.data(), fb.data(), kFbW, kFbH);

        for (int x = 0; x < 14; x++)
        {
            uint32_t expected = kBlack;

            if      (x >= 6 && x <= 9)   { expected = kWhite;          }
            else if (x == 4 || x == 5)   { expected = kAppleColors[9]; }   // dots 6,7 at phases 2,3
            else if (x == 10 || x == 11) { expected = kAppleColors[6]; }   // dots 8,9 at phases 0,1

            Assert::AreEqual (expected, fb[x],
                std::format (L"straddling run: dot {} got 0x{:08X}", x, fb[x]).c_str());
        }
    }

    // HGR: byte 0 has bit7=1 (its dots shift right one half-dot) and lights
    // pixel 6; byte 1 has bit7=0 and lights pixel 7. Pixel 6 then occupies
    // half-dots 13-14 and pixel 7 occupies 14-15 -- they OVERLAP, covering
    // three half-dots, not four. Three quarters of a period is a bright
    // color, not white.
    TEST_METHOD (Hgr_PaletteTransitionOverlap_IsNotWhite)
    {
        MemoryBus bus;
        RamDevice ram (0x0000, 0x5FFF);
        bus.AddDevice (&ram);

        std::vector<Byte> mem (0x10000, 0x00);
        mem[0x2000] = 0xC0;   // bit7 = palette 1, bit6 -> pixel x=6
        mem[0x2001] = 0x01;   // bit7 = palette 0, bit0 -> pixel x=7

        AppleHiResMode hgr (bus);
        hgr.SetPage2 (false);
        hgr.SetMonochrome (false);

        std::vector<uint32_t> fb (kFbW * kFbH, 0);
        hgr.Render (mem.data(), fb.data(), kFbW, kFbH);

        Assert::AreEqual (kBlack, fb[12], L"half-dot 12 is dark");
        Assert::AreEqual (kBlack, fb[16], L"half-dot 16 is dark");

        for (int x = 13; x <= 15; x++)
        {
            Assert::AreNotEqual (kWhite, fb[x],
                std::format (L"three lit half-dots must not be white, got 0x{:08X}",
                             fb[x]).c_str());
            Assert::AreEqual (fb[13], fb[x], L"one run, one color");
        }
    }

    // Two same-palette pixels are edge to edge across a byte seam and cover
    // a whole period, so they are white.
    TEST_METHOD (Hgr_SamePaletteAcrossSeam_IsWhite)
    {
        MemoryBus bus;
        RamDevice ram (0x0000, 0x5FFF);
        bus.AddDevice (&ram);

        std::vector<Byte> mem (0x10000, 0x00);
        mem[0x2000] = 0xC0;
        mem[0x2001] = 0x81;

        AppleHiResMode hgr (bus);
        hgr.SetPage2 (false);
        hgr.SetMonochrome (false);

        std::vector<uint32_t> fb (kFbW * kFbH, 0);
        hgr.Render (mem.data(), fb.data(), kFbW, kFbH);

        for (int x = 13; x <= 16; x++)
        {
            Assert::AreEqual (kWhite, fb[x], L"four lit half-dots are white");
        }
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  Phase 12 Golden Hash Tests (T111)
//
//  Deterministic test patterns hashed with FNV-1a-64. The golden constants
//  are baked into the test; if rendering changes, these tests fail and the
//  expected hashes must be updated intentionally.
//
////////////////////////////////////////////////////////////////////////////////

namespace Phase12GoldenHelpers
{
    static uint64_t Fnv1a64 (const uint32_t* data, size_t count)
    {
        uint64_t h = 0xcbf29ce484222325ULL;

        for (size_t i = 0; i < count; i++)
        {
            uint32_t v = data[i];

            for (int b = 0; b < 4; b++)
            {
                uint8_t byte = static_cast<uint8_t> ((v >> (b * 8)) & 0xFF);
                h ^= byte;
                h *= 0x100000001b3ULL;
            }
        }

        return h;
    }

    static uint32_t Prng (uint32_t& state)
    {
        state = state * 1664525u + 1013904223u;
        return state;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Phase12GoldenHashTests
//
//  Whole-framebuffer GOLDEN HASHES: render a known screen and compare the
//  hash of every pixel against a committed value.
//
//  A hash rather than a stored image, because a 560x384 framebuffer per case is
//  a lot to carry in a repository -- and any single-pixel difference changes
//  the hash, which is exactly the sensitivity wanted.
//
//  This is what covers rendering as a WHOLE. The per-mode tests assert
//  individual pixels and specific behaviors; a hash catches the changes nobody
//  thought to assert -- an off-by-one in a scanline address, a palette entry
//  edited, a glyph row shifted.
//
//  The cost is that a failure says only "the output changed", so a deliberate
//  rendering change means re-reviewing the image and updating the hash. That
//  friction is the point: it forces a visual change to be noticed rather than
//  landing unremarked.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Phase12GoldenHashTests)
{
public:

    TEST_METHOD (DhrTestPattern_HashMatches_Golden)
    {
        MemoryBus           bus;
        uint64_t            hash      = 0;
        constexpr uint64_t  kExpected = 0x8C4B86073D9DC525ULL;



        // Deterministic DHR pattern from PRNG seed 0xCA550001.
        uint32_t seed = 0xCA550001u;
        std::vector<Byte> aux (0x10000, 0x00);
        std::vector<Byte> main (0x10000, 0x00);

        for (int row = 0; row < 192; row++)
        {
            Word base = static_cast<Word> (
                0x2000 +
                ((row & 7) << 10) +
                (((row >> 3) & 7) << 7) +
                ((row >> 6) * 40));

            for (int col = 0; col < 40; col++)
            {
                aux[base + col]  = static_cast<Byte> (Phase12GoldenHelpers::Prng (seed) & 0x7F);
                main[base + col] = static_cast<Byte> (Phase12GoldenHelpers::Prng (seed) & 0x7F);
            }
        }

        RamDevice ram (0x0000, 0x5FFF);
        bus.AddDevice (&ram);

        AppleDoubleHiResMode dhr (bus);
        dhr.SetAuxMemory (aux.data());
        dhr.SetPage2 (false);

        std::vector<uint32_t> fb (kFbW * kFbH, 0);
        dhr.Render (main.data(), fb.data(), kFbW, kFbH);

        hash = Phase12GoldenHelpers::Fnv1a64 (fb.data(), fb.size());

        // Golden hash captured from initial deterministic render.
        // Updated 2026-05-13 alongside the DHR palette byte-layout fix
        // (4 entries — Magenta, Dark Blue, Light Blue, Brown — were
        // stored with R/B bytes swapped relative to the R8G8B8A8 swap-
        // chain format and rendered as red shades on screen).
        //
        // Updated 2026-05-14 alongside the swap-chain format change
        // from R8G8B8A8_UNORM to B8G8R8A8_UNORM (see
        // Video/PixelFormat.h). The on-screen colors are identical;
        // the framebuffer byte sequence differs for any pixel with
        // R != B, which moves the hash.
        //
        // Updated 2026-09-04 alongside the color-phase fix. A cell's
        // color number is not its four dots read as a binary number:
        // the color clock runs one dot ahead of the byte boundary, so
        // the LAST dot carries the low bit. Apple IIe Technical Note
        // #3 gives magenta as aux $08, main $11, aux $22, main $44 --
        // only that last dot lit -- and the old decode rendered it as
        // brown. Every cell of this pattern with an asymmetric dot
        // group changes color, so the hash moves.
        // AppleDoubleHiResModeTests::DHR_TechnotePatternsDecodeToTheir-
        // Colors holds the decode against the technote's own table, so
        // this golden no longer stands alone.
        //
        // Updated 2026-09-05 alongside the palette consolidation. HGR
        // and lo-res/DHGR carried separate tables that disagreed on the
        // four colors they share -- HGR violet and lo-res "Purple" were
        // 41 degrees of hue apart, though the hardware makes them the
        // same subcarrier phase at the same amplitude. The sixteen now
        // live once in Video/NtscColorTable.h, and colors 3, 6, 9 and 12
        // took HGR's NTSC-derived values, so every cell of this pattern
        // in one of those colors changes.
        //
        // Updated again 2026-09-06 for color 4 (Dark Green), which was
        // RGB(0, 34, 0) -- luminance 0.078 and chroma 0.079, the lowest
        // saturation in the table by a factor of three, so the color drew
        // very nearly black. It is now RGB(0, 132, 49).  This pattern
        // contains color 4 cells, so the hash moves with it.
        //
        // Updated 2026-09-11 when the color decode stopped locking lit runs
        // to fixed 4-dot cells. The subcarrier does not restart every four
        // dots, so a dot inside any fully lit period is now white, whichever
        // phase its run starts on. A random pattern is full of runs that do
        // not start on a multiple of 4, so the hash moves.
        // ColorDecodeAlignmentTests pins the straddling case directly.

        Assert::AreEqual (kExpected, hash,
            std::format (L"DHR golden hash mismatch: got 0x{:016X}", hash).c_str());
    }

    TEST_METHOD (Mixed80Col_TestProgram_HashMatches_Golden)
    {
        MemoryBus           bus;
        uint64_t            hash      = 0;
        constexpr uint64_t  kExpected = 0x67F023CDC3099DA5ULL;



        // Deterministic 80-col text pattern: aux + main interleaved bytes
        // generated from a fixed PRNG seed. Hash the rendered framebuffer.
        uint32_t seed = 0xCA550001u;
        std::vector<Byte> auxBuf (0x10000, 0xA0);

        RamDevice ram (0x0000, 0x0BFF);
        bus.AddDevice (&ram);

        for (int row = 0; row < 24; row++)
        {
            Word rowBase = static_cast<Word> (0x0400 + 128 * (row % 8) + 40 * (row / 8));

            for (int col = 0; col < 40; col++)
            {
                Byte a = static_cast<Byte> (0x80 | (Phase12GoldenHelpers::Prng (seed) & 0x7F));
                Byte m = static_cast<Byte> (0x80 | (Phase12GoldenHelpers::Prng (seed) & 0x7F));
                auxBuf[rowBase + col] = a;
                bus.WriteByte (rowBase + col, m);
            }
        }

        Apple80ColTextMode text80 (bus);
        text80.SetAuxMemory (auxBuf.data());
        text80.SetAltCharSet (false);
        text80.SetFlashState (true);

        std::vector<uint32_t> fb (kFbW * kFbH, 0);
        text80.Render (nullptr, fb.data(), kFbW, kFbH);

        hash = Phase12GoldenHelpers::Fnv1a64 (fb.data(), fb.size());

        // Golden hash captured from initial deterministic render.

        Assert::AreEqual (kExpected, hash,
            std::format (L"80-col golden hash mismatch: got 0x{:016X}", hash).c_str());
    }

    ////////////////////////////////////////////////////////////////////////////
    //
    //  IIeRom_*_InverseSpace_RendersAsSolidBlock
    //
    //  Regression for the missing 80-col cursor: the //e firmware
    //  draws the BASIC cursor as `$20` (inverse-space, expected to
    //  render as a solid block). The //e enhanced video ROM stores
    //  the inverse-range slots ($00-$3F, in BOTH primary and alt
    //  sets) already in their visual / pre-inverted bitmap form
    //  (UTAIIe Tables 8.2/8.3) -- so the renderer's XOR-inversion
    //  path must NOT fire for the //e ROM; doing so re-inverts the
    //  pre-inverted bitmap and produces an empty cell.
    //
    //  These tests load the real Apple2e_Video.rom and assert that an
    //  inverse-space cell renders as solid green pixels in both 40-col and
    //  80-col text modes.
    //
    //  THE ROM IS A COMMITTED FIXTURE, so there is nothing to skip over. It
    //  was reached through an ancestor walk for `ROMs/Apple2e_Video.rom`
    //  until 2026-09-02 -- a directory this repository has never had -- so
    //  both cases skipped on every machine and every CI run while the ROM
    //  they wanted sat in UnitTest/Fixtures. A skip the runner reports as a
    //  pass is the one outcome worse than a failure.
    //
    ////////////////////////////////////////////////////////////////////////////

    static void LoadIIeCharRom (CharacterRomData & outRom)
    {
        FixtureProvider       fixtures;
        std::vector<uint8_t>  romBytes;

        AssertSucceeded (fixtures.OpenFixture ("Apple2e_Video.rom", romBytes),
            L"the committed //e character ROM must be readable");

        AssertSucceeded (outRom.LoadFromMemory (romBytes.data(), romBytes.size()),
            L"and must decode as a character ROM");
    }

    TEST_METHOD (IIeRom_AppleTextMode_InverseSpace_RendersSolidBlock)
    {
        CharacterRomData            rom;
        std::unique_ptr<MemoryBus>  busOwner = std::make_unique<MemoryBus>();   // heap: the page tables overflow the frame (C6262)
        MemoryBus                &  bus      = *busOwner;

        LoadIIeCharRom (rom);

        Assert::IsTrue (rom.HasAltCharSet(),
            L"4K //e ROM must register as having alt-set");

        // Place inverse-space at column 0 of row 0.
        std::vector<Byte> mem (0x10000, 0xA0);
        mem[0x0400] = 0x20;

        RamDevice ram (0x0000, 0x0BFF);
        bus.AddDevice (&ram);

        AppleTextMode textMode (bus, rom);
        textMode.SetPage2     (false);
        textMode.SetAltCharSet (false);

        std::vector<uint32_t> fb (kFbW * kFbH, 0);
        textMode.Render (mem.data(), fb.data(), kFbW, kFbH);

        // 40-col cell origin: 14px wide, 16px tall (each char doubled).
        for (int y = 0; y < 16; y++)
        {
            for (int x = 0; x < 14; x++)
            {
                Assert::AreEqual (kGreen, fb[y * kFbW + x],
                    std::format (L"//e inverse-space at ({},{}) must be green "
                                 L"(would be black if XOR-inversion ran "
                                 L"against pre-inverted ROM byte)", x, y).c_str());
            }
        }
    }

    TEST_METHOD (IIeRom_Apple80ColTextMode_InverseSpace_RendersSolidBlock)
    {
        CharacterRomData              rom;
        std::unique_ptr<MemoryBus>    busOwner = std::make_unique<MemoryBus>();
        MemoryBus                   & bus      = *busOwner;
        constexpr int                 kCellW   = 7;
        constexpr int                 kCellH   = 16;
        constexpr int                 kRow     = 16;
        constexpr int                 kCol     = 7;

        LoadIIeCharRom (rom);

        // Mirror the //e PR#3 cursor placement: prompt ']' ($DD) at
        // aux $0480 (col 0 of row 1), inverse-space cursor ($20) at
        // main $0480 (col 1 of row 1).
        std::vector<Byte> mainMem (0x10000, 0xA0);
        std::vector<Byte> auxMem  (0x10000, 0xA0);
        mainMem[0x0480] = 0x20;
        auxMem [0x0480] = 0xDD;

        RamDevice ram (0x0000, 0x0BFF);
        bus.AddDevice (&ram);

        Apple80ColTextMode text80 (bus, rom);
        text80.SetAuxMemory  (auxMem.data());
        text80.SetAltCharSet (true);

        std::vector<uint32_t> fb (kFbW * kFbH, 0);
        text80.Render (mainMem.data(), fb.data(), kFbW, kFbH);

        // 80-col cell origin: 7px wide. Row 1 in framebuffer:
        // y = 1 * 8 * 2 .. 1 * 8 * 2 + 15 = 16..31.
        // Col 1 in framebuffer: x = 1 * 7 .. 1 * 7 + 6 = 7..13.

        for (int y = 0; y < kCellH; y++)
        {
            for (int x = 0; x < kCellW; x++)
            {
                Assert::AreEqual (kGreen, fb[(kRow + y) * kFbW + (kCol + x)],
                    std::format (L"80-col cursor cell ({},{}) must be green",
                                 kCol + x, kRow + y).c_str());
            }
        }
    }
};
