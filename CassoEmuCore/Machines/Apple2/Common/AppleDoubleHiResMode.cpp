#include "Pch.h"

#include "Machines/Apple2/Common/AppleDoubleHiResMode.h"
#include "Machines/Apple2/Common/AppleHiResMode.h"
#include "Machines/Apple2/Common/NtscColorTable.h"
#include "Core/MemoryBus.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Apple //e Double Hi-Res color
//
//  Sather UTAIIe Tab 8.5 DHR palette. A 4-bit nibble selects one of the
//  machine's sixteen colors, which live in Video/NtscColorTable.h -- DHR
//  names no colors of its own. All dots dark decodes to color 0 (black) and
//  all dots lit to color 15 (white).
//
////////////////////////////////////////////////////////////////////////////////





////////////////////////////////////////////////////////////////////////////////
//
//  AppleDoubleHiResMode
//
////////////////////////////////////////////////////////////////////////////////

AppleDoubleHiResMode::AppleDoubleHiResMode (MemoryBus & bus)
    : m_bus (bus)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetActivePageAddress
//
////////////////////////////////////////////////////////////////////////////////

Word AppleDoubleHiResMode::GetActivePageAddress (bool page2) const
{
    return page2 ? static_cast<Word> (0x4000) : static_cast<Word> (0x2000);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadDhrByte
//
//  Helper: reads one byte of one half of a DHR byte pair.
//
//  `direct` is the bank this half belongs to -- the aux buffer for the aux
//  half, the main buffer for the main half. Both are wired straight to the
//  RAM the //e MMU owns, and the bus is only a fallback for a renderer with
//  no direct pointers.
//
//  Going straight to the banks is a CORRECTNESS requirement, not a shortcut.
//  DHR needs main and aux at the same instant, but the bus page table for
//  $2000-$3FFF follows live MMU banking: with 80STORE and HIRES set, PAGE2
//  alone points that whole range at aux (Apple2eMmu::ResolveHires20_3F), and
//  with 80STORE off it follows RAMRD. Reading the main half through the bus
//  therefore returned the AUX byte for any program that left the switches
//  pointing at aux while the frame was scanned, rendering aux into both
//  halves of every 14-dot group.
//
////////////////////////////////////////////////////////////////////////////////

static Byte ReadDhrByte (
    const Byte * direct,
    const Byte * videoRam,
    MemoryBus  & bus,
    Word         addr)
{
    Byte  value = 0;



    if      (direct != nullptr)   { value = direct[addr];       }
    else if (videoRam != nullptr) { value = videoRam[addr];     }
    else                          { value = bus.ReadByte (addr); }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Render
//
//  Apple //e Double Hi-Res 560x192. Each scanline is 80 bytes total —
//  40 from aux RAM and 40 from main RAM, interleaved aux-first per byte
//  position: aux[$2000], main[$2000], aux[$2001], main[$2001], ...
//  Each byte contributes 7 horizontal dots (bit 7 unused).
//
//  Pass 1 unpacks a scanline into its 560 dots. Pass 2 turns those dots
//  into pixels, and which pass 2 runs depends on the monitor:
//
//    color        the dots in each 4-dot subcarrier period, weighted by
//                 phase, form a nibble indexing the 16-color DHR palette,
//                 one pixel per dot (560 across).
//    monochrome   each dot is its own pixel, lit or dark (560 across).
//
//  The color decode is lossy by nature: which dots in a period were lit is
//  discarded, and only the resulting color is retained. That is correct for
//  a color monitor, where NTSC is equally lossy, but it destroys art
//  authored as 560x192 monochrome. The monochrome path is therefore not a
//  tint of the color path, and decodes from the dots instead.
//
////////////////////////////////////////////////////////////////////////////////

void AppleDoubleHiResMode::Render (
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

void AppleDoubleHiResMode::RenderScanlines (
    int          firstLine,
    int          endLine,
    const Byte * videoRam,
    uint32_t   * framebuffer,
    int          fbWidth,
    int          fbHeight)
{
    static constexpr int      kDhrPixelsPerScanline = 560;
    static constexpr int      kBytesPerScanline     = 40;
    static constexpr int      kBitsPerByte          = 7;
    static constexpr int      kDotsPerPeriod        = 4;
    static constexpr uint32_t kMonoOn               = 0xFFFFFFFF;
    static constexpr uint32_t kMonoOff              = 0xFF000000;



    Word     pageBase                    = GetActivePageAddress (m_page2);
    bool     dots[kDhrPixelsPerScanline] = {};
    int      periodLit[kDhrPixelsPerScanline - kDotsPerPeriod + 1] = {};
    Byte     auxByte                     = 0;
    Byte     mainByte                    = 0;
    int      x                           = 0;
    int      paletteIdx                  = 0;
    uint32_t color                       = 0;
    int      fbX                         = 0;
    int      fbY                         = 0;



    for (int scanline = firstLine; scanline < endLine; scanline++)
    {
        Word lineAddr = AppleHiResMode::GetScanlineAddress (scanline, pageBase);

        // Pass 1: unpack 80 bytes (aux+main) into 560 dots in display order.
        for (int byteIdx = 0; byteIdx < kBytesPerScanline; byteIdx++)
        {
            Word addr = static_cast<Word> (lineAddr + byteIdx);

            auxByte  = ReadDhrByte (m_auxMem,  videoRam, m_bus, addr);
            mainByte = ReadDhrByte (m_mainMem, videoRam, m_bus, addr);

            for (int bit = 0; bit < kBitsPerByte; bit++)
            {
                x        = byteIdx * 14 + bit;
                dots[x]  = (auxByte & (1 << bit)) != 0;
            }

            for (int bit = 0; bit < kBitsPerByte; bit++)
            {
                x        = byteIdx * 14 + kBitsPerByte + bit;
                dots[x]  = (mainByte & (1 << bit)) != 0;
            }
        }

        // Scanlines are doubled vertically, so 192 emulated lines fill the
        // 384-line framebuffer and DHR matches the other modes' geometry.
        fbY = scanline * 2;

        if (m_monochrome)
        {
            // Pass 2, monochrome: one dot, one pixel. Lit dots are white so
            // the shell's phosphor tint reaches full brightness on green and
            // amber monitors as well as white.
            for (fbX = 0; fbX < kDhrPixelsPerScanline; fbX++)
            {
                color = dots[fbX] ? kMonoOn : kMonoOff;

                if (fbX < fbWidth && fbY + 1 < fbHeight)
                {
                    framebuffer[fbY       * fbWidth + fbX] = color;
                    framebuffer[(fbY + 1) * fbWidth + fbX] = color;
                }
            }

            continue;
        }

        // Pass 2, color: four consecutive dots span one period of the color
        // subcarrier, and which of them are lit selects one of 16 colors.
        //
        // A dot's weight in the color number is set by its subcarrier
        // phase, which is its absolute position mod 4 -- NOT by its place in
        // any fixed cell. The color clock runs one dot ahead of the byte
        // boundary, so the dot at phase 3 contributes the low bit and phases
        // 0-2 contribute bits 1-3. Apple IIe Technical Note #3 lists magenta
        // (lo-res color 1) as aux $08, main $11, aux $22, main $44 -- only
        // the phase-3 dots lit -- and orange (9) as $4C $19 $33 $66, phases
        // 2 and 3. Read low-bit-first from phase 0, those two decode as
        // brown and green.
        //
        // The subcarrier does not restart every four dots, so each dot lies
        // in four overlapping periods rather than in one fixed period. A
        // fully lit period has no chroma and is white at every phase, so a
        // dot within one is white at whatever phase its run began. Every
        // other dot takes the color number of its phase-aligned period. A
        // periodic pattern yields the same number from every period, so that
        // choice cannot alter its color.
        //
        // There is deliberately no matching rule that blacks out a dot
        // within a fully dark period. A monitor's chroma filters extend well
        // past four dots, so a dark dot beside a colored one is colored too;
        // blacking such dots out erased dithered art that a composite decode
        // of the same dots renders as solid color.
        for (int start = 0; start <= kDhrPixelsPerScanline - kDotsPerPeriod; start++)
        {
            periodLit[start] = 0;

            for (int i = 0; i < kDotsPerPeriod; i++)
            {
                periodLit[start] += dots[start + i] ? 1 : 0;
            }
        }

        for (fbX = 0; fbX < kDhrPixelsPerScanline; fbX++)
        {
            int  firstStart  = fbX >= kDotsPerPeriod - 1 ? fbX - (kDotsPerPeriod - 1) : 0;
            int  lastStart   = fbX <= kDhrPixelsPerScanline - kDotsPerPeriod ? fbX : kDhrPixelsPerScanline - kDotsPerPeriod;
            bool inLitPeriod = false;
            int  phaseStart  = fbX - fbX % kDotsPerPeriod;

            for (int start = firstStart; start <= lastStart; start++)
            {
                inLitPeriod = inLitPeriod || periodLit[start] == kDotsPerPeriod;
            }

            if (inLitPeriod)
            {
                paletteIdx = 15;
            }
            else
            {
                paletteIdx = (dots[phaseStart + 0] ? 2 : 0)
                           | (dots[phaseStart + 1] ? 4 : 0)
                           | (dots[phaseStart + 2] ? 8 : 0)
                           | (dots[phaseStart + 3] ? 1 : 0);
            }

            color = kAppleColors[paletteIdx];

            if (fbX < fbWidth && fbY + 1 < fbHeight)
            {
                framebuffer[fbY       * fbWidth + fbX] = color;
                framebuffer[(fbY + 1) * fbWidth + fbX] = color;
            }
        }
    }
}