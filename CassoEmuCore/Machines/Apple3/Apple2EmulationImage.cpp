#include "Pch.h"

#include "Apple2EmulationImage.h"





static constexpr size_t  s_kPageBytes         = 0x100;
static constexpr size_t  s_kSectorsPerTrack   = 16;
static constexpr size_t  s_kTrackBytes        = s_kSectorsPerTrack * s_kPageBytes;

//  The DOS 3.3 sector of each half block of a track, in block order.
static constexpr std::array<Byte, s_kSectorsPerTrack>  s_kBlockOrder = { 0, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 15 };

//  Pages of the disk, counted in block order.
static constexpr size_t  s_kLoaderPages       = 23;
static constexpr size_t  s_kApplesoftPage     = 102;
static constexpr size_t  s_kIntegerPage       = 43;
static constexpr size_t  s_kSerialPage        = 91;
static constexpr size_t  s_kCommPage          = 32;

//  Offsets in the loader, which runs at $A000.
static constexpr size_t  s_kGlyphOffset       = 0x0A86;
static constexpr size_t  s_kHandoffOffset     = 0x056F;
static constexpr size_t  s_kCardOffset        = 0x0497;    // 0 for the serial card
static constexpr size_t  s_kBaudOffset        = 0x0498;
static constexpr size_t  s_kLineFeedOffset    = 0x0499;
static constexpr size_t  s_kWidthOffset       = 0x049A;
static constexpr size_t  s_kDelayOffset       = 0x049B;
static constexpr size_t  s_kBaudLowTable      = 0x04A9;
static constexpr size_t  s_kBaudHighTable     = 0x04B1;
static constexpr size_t  s_kLineFeedTable     = 0x04B9;
static constexpr size_t  s_kWidthFlagTable    = 0x04BB;
static constexpr size_t  s_kDelayTable        = 0x04C0;
static constexpr size_t  s_kWidthTable        = 0x04C2;

//  Offsets in the firmware of the bytes the loader patches.
static constexpr size_t  s_kSerialBaudLow     = 0x0052;
static constexpr size_t  s_kSerialBaudHigh    = 0x0057;
static constexpr size_t  s_kSerialFlags       = 0x005C;
static constexpr size_t  s_kSerialWidth       = 0x0061;
static constexpr size_t  s_kCommBaud          = 0x0029;
static constexpr size_t  s_kCommBaudCopy      = 0x0229;

//  The loader's first instructions after the copies: the zero page register
//  to $00 and the environment register to $FC.
static constexpr std::array<Byte, 10>  s_kHandoff = { 0xA9, 0x00, 0x8D, 0xD0, 0xFF, 0xA9, 0xFC, 0x8D, 0xDF, 0xFF };





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2EmulationImage::Load
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple2EmulationImage::Load (std::span<const Byte> disk, Apple2EmulationLanguage language)
{
    HRESULT                hr         = S_OK;
    std::vector<Byte>      blocks;
    std::span<const Byte>  loader;
    size_t                 romPage    = (language == Apple2EmulationLanguage::IntegerBasic) ? s_kIntegerPage : s_kApplesoftPage;
    size_t                 cardPage   = 0;
    bool                   isDiskSize = disk.size() == kDiskBytes;
    bool                   isLoader   = false;



    m_firmware.clear();
    m_rom.clear();
    m_glyphs.clear();

    CBRAEx (language != Apple2EmulationLanguage::None, E_INVALIDARG);
    CBREx  (isDiskSize, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    blocks   = ReadInBlockOrder (disk);
    loader   = std::span<const Byte> (blocks).first (s_kLoaderPages * s_kPageBytes);
    isLoader = std::ranges::equal (loader.subspan (s_kHandoffOffset, s_kHandoff.size()), s_kHandoff);

    CBREx (isLoader, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    cardPage = (loader[s_kCardOffset] == 0) ? s_kSerialPage : s_kCommPage;

    m_rom.assign      (blocks.begin() + romPage  * s_kPageBytes, blocks.begin() + romPage  * s_kPageBytes + kRomBytes);
    m_firmware.assign (blocks.begin() + cardPage * s_kPageBytes, blocks.begin() + cardPage * s_kPageBytes + kFirmwareBytes);
    m_glyphs.assign   (loader.begin() + s_kGlyphOffset,          loader.begin() + s_kGlyphOffset + kGlyphBytes);

    PatchFirmware (loader, m_firmware);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2EmulationImage::ReadInBlockOrder
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> Apple2EmulationImage::ReadInBlockOrder (std::span<const Byte> disk)
{
    std::vector<Byte>  blocks;



    blocks.reserve (disk.size());

    for (size_t track = 0; track < disk.size() / s_kTrackBytes; track++)
    {
        for (Byte sector : s_kBlockOrder)
        {
            std::span<const Byte>  page = disk.subspan (track * s_kTrackBytes + sector * s_kPageBytes, s_kPageBytes);



            blocks.insert (blocks.end(), page.begin(), page.end());
        }
    }

    return blocks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2EmulationImage::PatchFirmware
//
//  The saved configuration's baud rate, line feed, line width and carriage
//  return delay, each an index into a table of the loader's, are written into
//  the card's firmware.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2EmulationImage::PatchFirmware (std::span<const Byte> loader, std::vector<Byte> & firmware)
{
    Byte  baud     = loader[s_kBaudOffset];
    Byte  lineFeed = loader[s_kLineFeedOffset];
    Byte  width    = loader[s_kWidthOffset];
    Byte  delay    = loader[s_kDelayOffset];



    if (loader[s_kCardOffset] != 0)
    {
        firmware[s_kCommBaud]     = loader[s_kBaudLowTable + baud];
        firmware[s_kCommBaudCopy] = loader[s_kBaudLowTable + baud];
        return;
    }

    firmware[s_kSerialBaudLow]  = loader[s_kBaudLowTable  + baud];
    firmware[s_kSerialBaudHigh] = loader[s_kBaudHighTable + baud];
    firmware[s_kSerialFlags]    = (Byte) (loader[s_kLineFeedTable + lineFeed] | loader[s_kDelayTable + delay] | loader[s_kWidthFlagTable + width]);
    firmware[s_kSerialWidth]    = loader[s_kWidthTable + width];
}
