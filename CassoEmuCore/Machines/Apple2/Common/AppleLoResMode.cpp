#include "Pch.h"

#include "Machines/Apple2/Common/AppleLoResMode.h"
#include "Machines/Apple2/Common/NtscColorTable.h"
#include "Core/MemoryBus.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Apple II Lo-Res color
//
//  A nibble per block, straight into the machine's sixteen colors. Those
//  live in Video/NtscColorTable.h; lo-res names no colors of its own.
//
////////////////////////////////////////////////////////////////////////////////





////////////////////////////////////////////////////////////////////////////////
//
//  AppleLoResMode
//
////////////////////////////////////////////////////////////////////////////////

AppleLoResMode::AppleLoResMode (MemoryBus & bus)
    : m_bus (bus)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRowBaseAddress
//
////////////////////////////////////////////////////////////////////////////////

Word AppleLoResMode::GetRowBaseAddress (int row, Word pageBase)
{
    return static_cast<Word> (pageBase + 128 * (row % 8) + 40 * (row / 8));
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetActivePageAddress
//
////////////////////////////////////////////////////////////////////////////////

Word AppleLoResMode::GetActivePageAddress (bool page2) const
{
    return page2 ? static_cast<Word> (0x0800) : static_cast<Word> (0x0400);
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

Byte AppleLoResMode::ReadScreenByte (const Byte * videoRam, Word addr) const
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
//  Rasterizes the 40x48 lo-res screen from the SAME memory the text screen
//  uses.
//
//  That sharing is the hardware's design, not a shortcut: lo-res and text
//  occupy identical addresses and differ only in interpretation. So the row
//  addressing is the text layout -- 24 rows of 40 bytes -- and each byte
//  supplies TWO stacked blocks, low nybble on top and high nybble below,
//  giving 48 rows out of 24.
//
//  Block dimensions are derived from the framebuffer size rather than
//  hard-coded, so the same code fills whatever raster it is handed.
//
//  The derived block size truncates, so a framebuffer whose dimensions are
//  not exact multiples of 40 and 48 has an undrawn remainder.
//
//  Screen bytes come from ReadScreenByte, which prefers main RAM to the bus.
//
////////////////////////////////////////////////////////////////////////////////

void AppleLoResMode::Render (
    const Byte * videoRam,
    uint32_t * framebuffer,
    int fbWidth,
    int fbHeight)
{
    int  blockH = fbHeight / kBlockRows;   // 8 pixels per block



    for (int blockRow = 0; blockRow < kBlockRows; blockRow++)
    {
        RenderBlockRow (blockRow, blockRow * blockH, (blockRow + 1) * blockH, videoRam, framebuffer, fbWidth, fbHeight);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RenderScanlines
//
//  Lines [firstLine, endLine), four to a block, so the first and last blocks
//  can be partial.
//
////////////////////////////////////////////////////////////////////////////////

void AppleLoResMode::RenderScanlines (
    int          firstLine,
    int          endLine,
    const Byte * videoRam,
    uint32_t   * framebuffer,
    int          fbWidth,
    int          fbHeight)
{
    constexpr int  kLinesPerBlock = kScanlineCount / kBlockRows;



    for (int blockRow = firstLine / kLinesPerBlock; blockRow * kLinesPerBlock < endLine; blockRow++)
    {
        int  first = std::max (firstLine, blockRow * kLinesPerBlock);
        int  end   = std::min (endLine, (blockRow + 1) * kLinesPerBlock);

        RenderBlockRow (blockRow, first * kLineScale, end * kLineScale, videoRam, framebuffer, fbWidth, fbHeight);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RenderBlockRow
//
//  One row of 40 blocks, into framebuffer rows [firstFbY, endFbY). An even
//  row's colors are the low nibbles of the text row's bytes, and an odd
//  row's are the high nibbles.
//
////////////////////////////////////////////////////////////////////////////////

void AppleLoResMode::RenderBlockRow (
    int          blockRow,
    int          firstFbY,
    int          endFbY,
    const Byte * videoRam,
    uint32_t   * framebuffer,
    int          fbWidth,
    int          fbHeight)
{
    constexpr int   kBlockColumns = 40;
    constexpr int   kNibbleBits   = 4;
    constexpr Byte  kNibbleMask   = 0x0F;
    Word            rowAddr       = GetRowBaseAddress (blockRow / 2, GetActivePageAddress (m_page2));
    int             shift         = (blockRow % 2 == 0) ? 0 : kNibbleBits;
    int             blockW        = fbWidth / kBlockColumns;   // 14 pixels per block



    endFbY = std::min (endFbY, fbHeight);

    for (int col = 0; col < kBlockColumns; col++)
    {
        Byte      data  = ReadScreenByte (videoRam, static_cast<Word> (rowAddr + col));
        uint32_t  color = kAppleColors[(data >> shift) & kNibbleMask];

        for (int fbY = firstFbY; fbY < endFbY; fbY++)
        {
            std::fill_n (framebuffer + fbY * fbWidth + col * blockW, blockW, color);
        }
    }
}
