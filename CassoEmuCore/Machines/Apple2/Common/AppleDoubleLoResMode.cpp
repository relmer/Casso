#include "Pch.h"

#include "Machines/Apple2/Common/AppleDoubleLoResMode.h"
#include "Machines/Apple2/Common/NtscColorTable.h"
#include "Core/MemoryBus.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AppleDoubleLoResMode
//
////////////////////////////////////////////////////////////////////////////////

AppleDoubleLoResMode::AppleDoubleLoResMode (MemoryBus & bus)
    : m_bus (bus)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetActivePageAddress
//
////////////////////////////////////////////////////////////////////////////////

Word AppleDoubleLoResMode::GetActivePageAddress (bool page2) const
{
    return page2 ? static_cast<Word> (0x0800) : static_cast<Word> (0x0400);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadScreenByte
//
//  One byte of one bank: from the bank's buffer when there is one, then from
//  videoRam, then through the bus.
//
////////////////////////////////////////////////////////////////////////////////

Byte AppleDoubleLoResMode::ReadScreenByte (const Byte * direct, const Byte * videoRam, Word addr) const
{
    Byte  value = 0;



    if      (direct   != nullptr) { value = direct[addr];           }
    else if (videoRam != nullptr) { value = videoRam[addr];         }
    else                          { value = m_bus.ReadByte (addr);  }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetAuxColor
//
//  The color an aux nibble displays as: the nibble rotated left one bit.
//
//  A nibble's bits are shifted out low bit first, over and over, one per dot,
//  and the color is set by where the lit dots fall in the four-dot color
//  cycle. A main column starts seven dots after its aux column, and seven is
//  one short of two color cycles, so the same bits in the aux column are one
//  dot later in the cycle.
//
//  Derived from the color table in Apple IIe Technical Note #3, "Double High-
//  Resolution Graphics", which has the same dots and columns. In it,
//  magenta, color 1, is aux $08 and main $11. Main bit 0 is lit at the start
//  of its column, and aux bit 3 at the same point of the cycle, so aux nibble
//  8 displays as color 1.
//
////////////////////////////////////////////////////////////////////////////////

Byte AppleDoubleLoResMode::GetAuxColor (Byte nibble)
{
    constexpr Byte  kNibbleMask = 0x0F;
    constexpr int   kTopBit     = 3;



    return static_cast<Byte> (((nibble << 1) | (nibble >> kTopBit)) & kNibbleMask);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Render
//
////////////////////////////////////////////////////////////////////////////////

void AppleDoubleLoResMode::Render (
    const Byte * videoRam,
    uint32_t * framebuffer,
    int fbWidth,
    int fbHeight)
{
    RenderScanlines (0, kScanlineCount, videoRam, framebuffer, fbWidth, fbHeight);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RenderScanlines
//
//  Each text-page byte position is two columns of seven dots, aux on the left
//  and main on the right. A byte has two blocks of four lines, the low nibble
//  above the high one, as in lo-res.
//
////////////////////////////////////////////////////////////////////////////////

void AppleDoubleLoResMode::RenderScanlines (
    int          firstLine,
    int          endLine,
    const Byte * videoRam,
    uint32_t   * framebuffer,
    int          fbWidth,
    int          fbHeight)
{
    constexpr int   kBytesPerRow   = 40;
    constexpr int   kLinesPerRow   = 8;
    constexpr int   kLinesPerBlock = 4;
    constexpr int   kDotsPerColumn = 7;
    constexpr int   kNibbleBits    = 4;
    constexpr int   kRowsPerGroup  = 8;
    constexpr int   kRowStride     = 128;
    constexpr Byte  kNibbleMask    = 0x0F;
    Word            pageBase       = GetActivePageAddress (m_page2);



    if (fbWidth < kBytesPerRow * kDotsPerColumn * 2 || fbHeight < endLine * kLineScale)
    {
        return;
    }

    for (int line = firstLine; line < endLine; line++)
    {
        int         row     = line / kLinesPerRow;
        int         shift   = (line % kLinesPerRow < kLinesPerBlock) ? 0 : kNibbleBits;
        Word        rowAddr = static_cast<Word> (pageBase + kRowStride * (row % kRowsPerGroup) + kBytesPerRow * (row / kRowsPerGroup));
        uint32_t  * top     = framebuffer + static_cast<size_t> (line) * kLineScale * fbWidth;
        uint32_t  * pixel   = top;

        for (int col = 0; col < kBytesPerRow; col++)
        {
            Word  addr      = static_cast<Word> (rowAddr + col);
            Byte  auxValue  = static_cast<Byte> ((ReadScreenByte (m_auxMem,  videoRam, addr) >> shift) & kNibbleMask);
            Byte  mainValue = static_cast<Byte> ((ReadScreenByte (m_mainMem, videoRam, addr) >> shift) & kNibbleMask);

            pixel = std::fill_n (pixel, kDotsPerColumn, kAppleColors[GetAuxColor (auxValue)]);
            pixel = std::fill_n (pixel, kDotsPerColumn, kAppleColors[mainValue]);
        }

        std::copy (top, pixel, top + fbWidth);
    }
}