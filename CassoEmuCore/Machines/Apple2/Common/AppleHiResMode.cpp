#include "Pch.h"

#include "Machines/Apple2/Common/AppleHiResMode.h"
#include "Machines/Apple2/Common/NtscColorTable.h"
#include "Core/MemoryBus.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AppleHiResMode
//
////////////////////////////////////////////////////////////////////////////////

AppleHiResMode::AppleHiResMode (MemoryBus & bus)
    : m_bus (bus)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetScanlineAddress
//
//  Hi-res scanline interleaving (same as text but with 8 sub-rows):
//  base + 128*(row%8) + 40*(row/64) + 1024*((row/8)%8)
//  Where row is 0-191 scanlines
//
////////////////////////////////////////////////////////////////////////////////

Word AppleHiResMode::GetScanlineAddress (int scanline, Word pageBase)
{
    int  group       = scanline / 64;   // 0-2 (which group of 64 scanlines)
    int  subRow      = scanline % 8;   // 0-7 (which of 8 interleave rows)
    int  lineInGroup = (scanline % 64) / 8;   // 0-7 (which line within group)



    return static_cast<Word> (
        pageBase + subRow * 1024 + group * 40 + lineInGroup * 128);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetActivePageAddress
//
////////////////////////////////////////////////////////////////////////////////

Word AppleHiResMode::GetActivePageAddress (bool page2) const
{
    return page2 ? static_cast<Word> (0x4000) : static_cast<Word> (0x2000);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadScreenByte
//
//  One byte of the displayed page. The display scans main RAM for this mode
//  whatever the CPU's banking, so main is read straight from its buffer when
//  one is known. The bus follows that banking -- RAMRD, and 80STORE with
//  PAGE2 -- and read through it the screen showed aux while a program had
//  either switched on. videoRam, then the bus, serve a renderer with no main
//  buffer, as on a machine with no aux bank.
//
////////////////////////////////////////////////////////////////////////////////

Byte AppleHiResMode::ReadScreenByte (const Byte * videoRam, Word addr) const
{
    Byte  value = 0;



    if      (m_mainMem != nullptr) { value = m_mainMem[addr];        }
    else if (videoRam  != nullptr) { value = videoRam[addr];         }
    else                           { value = m_bus.ReadByte (addr);  }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Render
//
//  Rasterizes the hi-res screen. Both monitors are driven by the same 560
//  half-dot stream, and the decode applied to it depends on the monitor: a
//  color monitor gets NTSC artifact color, a monochrome one gets the
//  half-dots themselves. The two are separate decodes because artifact
//  color is produced by a color monitor FROM the dots -- tinting it cannot
//  recover the dots, and no color is present on a monochrome monitor.
//
//  THREE PASSES per scanline. A hi-res pixel's color depends on its
//  NEIGHBORS -- the Apple II produced color by exploiting NTSC chroma
//  aliasing, so an isolated dot is colored while adjacent dots read as
//  white. What lies to the right is unavailable within a single pass, so
//  pass 1 decodes the whole line's pixels and palette bits, pass 2 places
//  them in the half-dot stream, and pass 3 decodes that stream.
//
//  The color decode must run on half-dots rather than on pixels: the
//  palette bit's half-dot shift determines whether two lit pixels either
//  side of a byte seam overlap, touch, or are separated by a gap, which in
//  turn determines their color.
//
//  Bit 7 of each byte is a PALETTE selector, not pixel data -- it shifts that
//  byte's seven pixels by half a dot and swaps the color pair. Which is why
//  the palette bit is captured per pixel rather than per byte: a run can cross
//  a byte boundary into a different palette.
//
//  Seven pixels per byte, forty bytes per line: the hardware packs 280 pixels
//  across, and the leftover eighth bit is the palette selector.
//
//  Scanlines are doubled vertically, so 192 emulated lines fill the 384-line
//  framebuffer and hi-res matches the other modes' geometry.
//
//  Screen bytes come from ReadScreenByte, which prefers main RAM to the bus.
//
////////////////////////////////////////////////////////////////////////////////

void AppleHiResMode::Render (
    const Byte * videoRam,
    uint32_t   * framebuffer,
    int          fbWidth,
    int          fbHeight)
{
    RenderScanlines (0, kScanlineCount, videoRam, framebuffer, fbWidth, fbHeight);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RenderScanlines
//
//  Render's decode, over lines [firstLine, endLine).
//
////////////////////////////////////////////////////////////////////////////////

void AppleHiResMode::RenderScanlines (
    int          firstLine,
    int          endLine,
    const Byte * videoRam,
    uint32_t   * framebuffer,
    int          fbWidth,
    int          fbHeight)
{
    // kPhaseBit is the color-number bit for each subcarrier phase, by
    // half-dot position mod 4. Hi-res runs one half-dot behind double
    // hi-res's color clock, so this is the DHR rotation shifted by one: an
    // unshifted even pixel spans phases 0-1 and decodes as violet (3).
    static constexpr int kPixelsPerScanline            = 280;
    static constexpr int kHalfDotsPerScanline          = 560;
    static constexpr int kHalfDotsPerPeriod            = 4;
    static constexpr int kPhaseBit[kHalfDotsPerPeriod] = { 1, 2, 4, 8 };



    Word      pageBase      = GetActivePageAddress (m_page2);
    bool      pixels[280]   = {};
    bool      palettes[280] = {};
    bool      halfDots[560] = {};
    Byte      data          = 0;
    bool      palBit        = false;
    uint32_t  color         = 0;
    int       fbX           = 0;
    int       fbY           = 0;



    for (int scanline = firstLine; scanline < endLine; scanline++)
    {
        Word lineAddr = GetScanlineAddress (scanline, pageBase);

        // Pass 1: decode all 280 pixels and palette bits
        for (int byteIdx = 0; byteIdx < 40; byteIdx++)
        {
            data   = ReadScreenByte (videoRam, static_cast<Word> (lineAddr + byteIdx));
            palBit = (data & 0x80) != 0;

            for (int bit = 0; bit < 7; bit++)
            {
                int x = byteIdx * 7 + bit;

                pixels[x]   = (data & (1 << bit)) != 0;
                palettes[x] = palBit;
            }
        }

        fbY = scanline * 2;

        // Pass 2: the 560 half-dot stream, which both monitors decode.
        //
        // The shift register clocks 7 pixels per byte, and the palette bit
        // DELAYS that byte's output by one half-dot -- the physical cause of
        // the color pair swap. No color is present on a monochrome monitor,
        // so the shift itself is visible there: a byte with bit 7 set paints
        // half a dot right of its neighbor. That is real horizontal detail,
        // and it exists only at 560.
        //
        // Each pixel occupies two adjacent half-dots. Runs are OR-ed in
        // rather than assigned, because a shifted byte butting against an
        // unshifted one makes the two overlap by a half-dot -- the hardware
        // lights that slot, so the later byte must not clear what the
        // earlier one lit.
        for (fbX = 0; fbX < kHalfDotsPerScanline; fbX++)
        {
            halfDots[fbX] = false;
        }

        for (int x = 0; x < kPixelsPerScanline; x++)
        {
            if (!pixels[x])
            {
                continue;
            }

            int slot = x * 2 + (palettes[x] ? 1 : 0);

            if (slot < kHalfDotsPerScanline)
            {
                halfDots[slot] = true;
            }

            if (slot + 1 < kHalfDotsPerScanline)
            {
                halfDots[slot + 1] = true;
            }
        }

        if (m_monochrome)
        {
            // Pass 3, monochrome: one half-dot, one pixel.
            for (fbX = 0; fbX < kHalfDotsPerScanline; fbX++)
            {
                color = halfDots[fbX] ? kNtscWhite : kNtscBlack;

                if (fbX < fbWidth && fbY + 1 < fbHeight)
                {
                    framebuffer[fbY       * fbWidth + fbX] = color;
                    framebuffer[(fbY + 1) * fbWidth + fbX] = color;
                }
            }

            continue;
        }

        // Pass 3, color: artifact color from runs of lit half-dots.
        //
        // Four half-dots span one period of the color subcarrier. A run of
        // four or more lit half-dots spans a whole lit period, which has no
        // chroma and is therefore white. A shorter run is colored by the
        // phases it covers: each half-dot contributes the bit for its
        // position mod 4, and the sum indexes the machine's 16 colors. An
        // isolated pixel spans two phases and lands on the familiar four --
        // violet, green, blue, orange -- and the three-half-dot run where a
        // shifted byte overlaps an unshifted one lands on a brighter color
        // between them.
        //
        // A dark half-dot is black, and a run is white end to end rather
        // than fringed. Both are deliberate idealizations for legibility.
        for (fbX = 0; fbX < kHalfDotsPerScanline; )
        {
            int runEnd    = fbX;
            int phaseBits = 0;

            while (runEnd < kHalfDotsPerScanline && halfDots[runEnd])
            {
                phaseBits |= kPhaseBit[runEnd % kHalfDotsPerPeriod];
                runEnd++;
            }

            if (runEnd == fbX)
            {
                color  = kNtscBlack;
                runEnd = fbX + 1;
            }
            else if (runEnd - fbX >= kHalfDotsPerPeriod)
            {
                color = kNtscWhite;
            }
            else
            {
                color = kAppleColors[phaseBits];
            }

            for (; fbX < runEnd; fbX++)
            {
                if (fbX < fbWidth && fbY + 1 < fbHeight)
                {
                    framebuffer[fbY       * fbWidth + fbX] = color;
                    framebuffer[(fbY + 1) * fbWidth + fbX] = color;
                }
            }
        }
    }
}
