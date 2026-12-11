#include "Pch.h"

#include "Devices/Disk/Partitions/SiderDefaultImage.h"





//  Derived from the drives the installer formats: the 20 MB drive's boot
//  area as copies from the sources and the bytes that aren't in any source, and
//  each size's default partition table for sector 1.

static constexpr SiderDefaultImage::Copy  s_kCopies[] =
{
    { 0x0000, SiderDefaultImage::Source::Support,   0x10B1C,   208 },
    { 0x00D0, SiderDefaultImage::Source::Support,   0x0F981,    25 },
    { 0x00E9, SiderDefaultImage::Source::Support,   0x10A05,    19 },
    { 0x0100, SiderDefaultImage::Source::Installer, 0x00B00,  3666 },
    { 0x0F75, SiderDefaultImage::Source::Support,   0x11F77,    30 },
    { 0x0F93, SiderDefaultImage::Source::Installer, 0x01993,  2309 },
    { 0x189E, SiderDefaultImage::Source::Installer, 0x0229E,    36 },
    { 0x18C2, SiderDefaultImage::Source::Installer, 0x000B3,    32 },
    { 0x18E2, SiderDefaultImage::Source::Support,   0x11027,   218 },
    { 0x19BC, SiderDefaultImage::Source::Support,   0x11F01,   255 },
    { 0x1ABB, SiderDefaultImage::Source::Installer, 0x005EA,    23 },
    { 0x1B00, SiderDefaultImage::Source::Installer, 0x00000,   481 },
    { 0x1CF6, SiderDefaultImage::Source::Installer, 0x001F6,   778 },
    { 0x200D, SiderDefaultImage::Source::Support,   0x08C3A,    19 },
    { 0x202A, SiderDefaultImage::Source::Support,   0x08C7F,    66 },
    { 0x207C, SiderDefaultImage::Source::Support,   0x08C7F,   128 },
    { 0x2107, SiderDefaultImage::Source::Installer, 0x005DE,    34 },
    { 0x2129, SiderDefaultImage::Source::Installer, 0x000B3,    45 },
    { 0x2156, SiderDefaultImage::Source::Installer, 0x00656,   170 },
    { 0x2204, SiderDefaultImage::Source::Installer, 0x00704,   764 },
    { 0x2500, SiderDefaultImage::Source::Installer, 0x1AE04,   252 },
    { 0x25FC, SiderDefaultImage::Source::Installer, 0x1AD00,   256 },
    { 0x26FC, SiderDefaultImage::Source::Installer, 0x1AC00,   256 },
    { 0x27FC, SiderDefaultImage::Source::Installer, 0x1AB00,   256 },
    { 0x28FC, SiderDefaultImage::Source::Installer, 0x1AA00,   256 },
    { 0x29FC, SiderDefaultImage::Source::Installer, 0x1A900,   256 },
    { 0x2AFC, SiderDefaultImage::Source::Installer, 0x1A800,   256 },
    { 0x2BFC, SiderDefaultImage::Source::Installer, 0x1A700,   256 },
    { 0x2CFC, SiderDefaultImage::Source::Installer, 0x1A600,   256 },
    { 0x2DFC, SiderDefaultImage::Source::Installer, 0x17500,   256 },
    { 0x2EFC, SiderDefaultImage::Source::Installer, 0x17400,   256 },
    { 0x2FFC, SiderDefaultImage::Source::Installer, 0x17300,   256 },
    { 0x30FC, SiderDefaultImage::Source::Installer, 0x17200,   256 },
    { 0x31FC, SiderDefaultImage::Source::Installer, 0x17100,   256 },
    { 0x32FC, SiderDefaultImage::Source::Installer, 0x17000,   256 },
    { 0x33FC, SiderDefaultImage::Source::Installer, 0x18F00,   256 },
    { 0x34FC, SiderDefaultImage::Source::Installer, 0x1BE00,   256 },
    { 0x35FC, SiderDefaultImage::Source::Installer, 0x1BD00,   256 },
    { 0x36FC, SiderDefaultImage::Source::Installer, 0x1BC00,   256 },
    { 0x37FC, SiderDefaultImage::Source::Installer, 0x1BB00,   256 },
    { 0x38FC, SiderDefaultImage::Source::Installer, 0x1BA00,   256 },
    { 0x39FC, SiderDefaultImage::Source::Installer, 0x1B900,   256 },
    { 0x3AFC, SiderDefaultImage::Source::Installer, 0x1B800,   256 },
    { 0x3BFC, SiderDefaultImage::Source::Installer, 0x1B700,   256 },
    { 0x3CFC, SiderDefaultImage::Source::Installer, 0x1B600,   256 },
    { 0x3DFC, SiderDefaultImage::Source::Installer, 0x1B500,   256 },
    { 0x3EFC, SiderDefaultImage::Source::Installer, 0x1B400,   256 },
    { 0x3FFC, SiderDefaultImage::Source::Installer, 0x1B300,   256 },
    { 0x40FC, SiderDefaultImage::Source::Installer, 0x1B200,   256 },
    { 0x41FC, SiderDefaultImage::Source::Installer, 0x1B100,   256 },
    { 0x42FC, SiderDefaultImage::Source::Installer, 0x1B000,   256 },
    { 0x43FC, SiderDefaultImage::Source::Installer, 0x1CF00,   256 },
    { 0x44FC, SiderDefaultImage::Source::Installer, 0x1CE00,   256 },
    { 0x45FC, SiderDefaultImage::Source::Installer, 0x1CD00,   256 },
    { 0x46FC, SiderDefaultImage::Source::Installer, 0x1CC00,   256 },
    { 0x47FC, SiderDefaultImage::Source::Installer, 0x1CB00,   256 },
    { 0x48FC, SiderDefaultImage::Source::Installer, 0x1CA00,   256 },
    { 0x49FC, SiderDefaultImage::Source::Installer, 0x1C900,   256 },
    { 0x4AFC, SiderDefaultImage::Source::Installer, 0x1C800,   256 },
    { 0x4BFC, SiderDefaultImage::Source::Installer, 0x1C700,   256 },
    { 0x4D00, SiderDefaultImage::Source::Monitor,   0x00000,  2048 },
};





static constexpr SiderDefaultImage::Literal  s_kLiterals[] =
{
    { 0x00FC,    0,    4 },
    { 0x0F52,    4,   35 },
    { 0x1898,   39,    6 },
    { 0x1AD2,   45,   46 },
    { 0x1CE1,   91,   21 },
    { 0x2000,  112,   13 },
    { 0x2020,  125,   10 },
    { 0x206C,  135,   16 },
    { 0x20FC,  151,   11 },
    { 0x2200,  162,    4 },
    { 0x4CFC,  166,    4 },
};





static constexpr Byte  s_kLiteralBytes[] =
{
    0xBD, 0x94, 0x9D, 0x59, 0x02, 0xF0, 0xFD, 0x1B, 0xFD, 0x03, 0x03, 0xF9, 0x00, 0x00, 0xCB, 0x05,
    0x00, 0x00, 0x80, 0x41, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00, 0x01, 0x00, 0x07, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x00, 0x00, 0xF1, 0x46, 0x01, 0x0C, 0x10, 0x0C,
    0x00, 0x08, 0x07, 0x01, 0x46, 0x7A, 0x00, 0x00, 0x00, 0x7A, 0x00, 0x41, 0x00, 0x00, 0x01, 0x41,
    0x00, 0x84, 0x00, 0x01, 0x00, 0x84, 0x41, 0x00, 0x00, 0x43, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x84, 0x60, 0x01, 0xFF, 0x11, 0x00, 0x00, 0x00, 0xFD, 0xFE, 0x00, 0x0A, 0x1B, 0xE8, 0xB7,
    0x00, 0xB6, 0x01, 0x60, 0x01, 0xFF, 0x08, 0x07, 0xFB, 0xB7, 0x00, 0x96, 0x00, 0x01, 0x01, 0x00,
    0x0A, 0x00, 0x48, 0x90, 0x01, 0x07, 0x76, 0x87, 0x11, 0xB4, 0x10, 0xFF, 0x17, 0xB7, 0x02, 0x64,
    0x04, 0x02, 0x64, 0x02, 0x64, 0x0B, 0x07, 0xB0, 0x31, 0xAF, 0x32, 0x30, 0xAF, 0x38, 0x36, 0xB0,
    0x31, 0xAF, 0x32, 0x30, 0xAF, 0x38, 0x36, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0x20, 0x11, 0xC7, 0x00, 0xF6, 0xF6, 0xFF, 0xFF,
};





static constexpr Byte  s_kTable20Mb[] =
{
    0x11, 0xB4, 0x10, 0xFF, 0x17, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xB7, 0x02, 0x64, 0x04, 0x02, 0x64, 0x02, 0x64,
    0x0B, 0x07, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x40, 0x00, 0x04, 0x0F, 0x00, 0x5F, 0x02,
    0xFF, 0x01, 0xFF, 0x00, 0x00, 0x00, 0x76, 0x02, 0x40, 0x00, 0x04, 0x0F, 0x00, 0x5F, 0x02, 0xFF,
    0x01, 0xFF, 0x00, 0x00, 0x00, 0x0E, 0x03, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0x09, 0x3C, 0x07, 0xCA, 0x07, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xB0, 0x31, 0xAF, 0x32, 0x30, 0xAF, 0x38, 0x36, 0xB0, 0x31, 0xAF, 0x32,
    0x30, 0xAF, 0x38, 0x36, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0x40, 0x00, 0x04, 0x0F, 0x00, 0x5F, 0x02, 0xFF, 0x01, 0xFF, 0x00, 0x00, 0x00, 0xA6,
    0x03, 0x40, 0x00, 0x04, 0x0F, 0x00, 0x67, 0x02, 0xFF, 0x01, 0xFF, 0x00, 0x00, 0x00, 0x3E, 0x04,
    0x00, 0x00, 0xFF, 0xD9, 0x04, 0x10, 0x13, 0x00, 0x0A, 0x06, 0x10, 0x13, 0x00, 0x0B, 0x58, 0x08,
    0xE6, 0x08, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x18,
};





static constexpr Byte  s_kTable10Mb[] =
{
    0x08, 0xAD, 0x10, 0xFF, 0x0B, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xB7, 0x02, 0x64, 0x02, 0x02, 0x64, 0x02, 0x64,
    0x0B, 0x07, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x40, 0x00, 0x04, 0x0F, 0x00, 0x2F, 0x01,
    0xFF, 0x01, 0xFF, 0x00, 0x00, 0x00, 0x43, 0x01, 0x40, 0x00, 0x04, 0x0F, 0x00, 0x2F, 0x01, 0xFF,
    0x01, 0xFF, 0x00, 0x00, 0x00, 0x8F, 0x01, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0x09, 0xA5, 0x03, 0xEA, 0x03, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xB0, 0x31, 0xAF, 0x32, 0x30, 0xAF, 0x38, 0x36, 0xB0, 0x31, 0xAF, 0x32,
    0x30, 0xAF, 0x38, 0x36, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0x40, 0x00, 0x04, 0x0F, 0x00, 0x2F, 0x01, 0xFF, 0x01, 0xFF, 0x00, 0x00, 0x00, 0xDB,
    0x01, 0x40, 0x00, 0x04, 0x0F, 0x00, 0x2F, 0x01, 0xFF, 0x01, 0xFF, 0x00, 0x00, 0x00, 0x27, 0x02,
    0x00, 0x00, 0xFF, 0x74, 0x02, 0x80, 0x09, 0x00, 0x0C, 0x03, 0x80, 0x09, 0x00, 0x0B, 0x2F, 0x04,
    0x74, 0x04, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x0C,
};





//  DOS's copy of the table in sector 32: the table bytes it contains, and
//  the word at offset 2, which differs with the size.
static constexpr size_t  s_kDosTableCopy      = 0x2008;
static constexpr size_t  s_kDosWord           = 0x2002;
static constexpr size_t  s_kDosAlternates     = 0x2107;
static constexpr size_t  s_kTableBytesCopied[] = { 0x00, 0x01, 0x04, 0x1B };

//  Volume 254's patches to the support disk: two NOPs at each offset.
struct SupportNop
{
    uint32_t  sector = 0;
    uint32_t  offset = 0;
};

static constexpr SupportNop  s_kSupportNops[] =
{
    { 171, 0x64 }, { 171, 0xDE }, { 172, 0x20 }, { 172, 0x8F },
    { 373, 0x64 }, { 373, 0xDE }, { 374, 0x20 }, { 374, 0x8F },
};

static constexpr Byte  s_kNop = 0xEA;





////////////////////////////////////////////////////////////////////////////////
//
//  GetWord
//
////////////////////////////////////////////////////////////////////////////////

static uint32_t GetWord (const std::vector<Byte> & bytes, size_t offset)
{
    return (uint32_t) (bytes[offset] | (bytes[offset + 1] << 8));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PutWord
//
////////////////////////////////////////////////////////////////////////////////

static void PutWord (Byte * bytes, size_t offset, uint32_t value)
{
    bytes[offset]     = (Byte) (value & 0xFF);
    bytes[offset + 1] = (Byte) ((value >> 8) & 0xFF);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderDefaultImage::GetMonitor
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderDefaultImage::GetMonitor (const std::vector<Byte> & romFile, size_t bankBytes, std::vector<Byte> & outMonitor)
{
    HRESULT  hr       = S_OK;
    size_t   romBytes = romFile.size();
    size_t   bytes    = (bankBytes != 0) ? bankBytes : romBytes;



    CBREx (bytes >= kMonitorBytes && bytes <= romBytes, E_INVALIDARG);

    outMonitor.assign (romFile.begin() + (ptrdiff_t) (bytes - kMonitorBytes), romFile.begin() + (ptrdiff_t) bytes);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderDefaultImage::Build
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderDefaultImage::Build (int                       megabytes,
                                  const std::vector<Byte> & installer,
                                  const std::vector<Byte> & support,
                                  const std::vector<Byte> & monitor,
                                  std::vector<Byte>       & outImage)
{
    HRESULT                    hr         = S_OK;
    bool                       isTwenty   = megabytes == 20;
    uint32_t                   heads      = isTwenty ? 4 : 2;
    const std::vector<Byte>  * sources[3] = { &installer, &support, &monitor };
    bool                       isSized    = installer.size() == kDiskBytes && support.size() == kDiskBytes && monitor.size() == kMonitorBytes;
    std::vector<Byte>          table;



    CBREx (megabytes == 10 || megabytes == 20, E_INVALIDARG);
    CBREx (isSized, E_INVALIDARG);

    if (isTwenty)
    {
        table.assign (std::begin (s_kTable20Mb), std::end (s_kTable20Mb));
    }
    else
    {
        table.assign (std::begin (s_kTable10Mb), std::end (s_kTable10Mb));
    }

    outImage.assign ((size_t) 612 * heads * kSectorsATrack * kSectorBytes, kFill);

    WriteBootArea   (table, isTwenty ? 0x9048 : 0x2022, sources, outImage);
    WriteSupport    (support, outImage);
    WriteDosVolumes (table, outImage);
    WriteCpm        (table, outImage);
    WriteProDos     (table, outImage);
    WritePascal     (table, isTwenty ? 2304 : 1136, outImage);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderDefaultImage::WriteBootArea
//
//  Sectors 0 to 84. The copies cover sector 1 too, which the table then
//  replaces.
//
////////////////////////////////////////////////////////////////////////////////

void SiderDefaultImage::WriteBootArea (const std::vector<Byte> & table, uint32_t dosWord, const std::vector<Byte> * sources[3], std::vector<Byte> & image)
{
    for (const Copy & copy : s_kCopies)
    {
        const std::vector<Byte>  & source = *sources[(size_t) copy.source];

        std::copy_n (source.begin() + copy.offset, copy.length, image.begin() + copy.dest);
    }

    for (const Literal & literal : s_kLiterals)
    {
        std::copy_n (s_kLiteralBytes + literal.first, literal.length, image.begin() + literal.dest);
    }

    std::copy (table.begin(), table.end(), image.begin() + kSectorBytes);

    PutWord (image.data(), s_kDosWord, dosWord);

    for (size_t offset : s_kTableBytesCopied)
    {
        image[s_kDosTableCopy + offset] = table[offset];
    }

    image[s_kDosAlternates] = table[0xFF];
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderDefaultImage::WriteSupport
//
////////////////////////////////////////////////////////////////////////////////

void SiderDefaultImage::WriteSupport (const std::vector<Byte> & support, std::vector<Byte> & image)
{
    size_t  volume = (size_t) kSupportSector * kSectorBytes;



    std::copy (support.begin(), support.end(), image.begin() + (ptrdiff_t) volume);

    for (const SupportNop & nop : s_kSupportNops)
    {
        image[volume + nop.sector * kSectorBytes + nop.offset]     = s_kNop;
        image[volume + nop.sector * kSectorBytes + nop.offset + 1] = s_kNop;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderDefaultImage::WriteDosVolumes
//
//  Volumes 2 and up: 35 tracks of 16 sectors for a small volume, 50 of 32
//  for a large one. Each has a zeroed sector at track 1, sector 0, and an
//  empty VTOC and catalog on track 17.
//
////////////////////////////////////////////////////////////////////////////////

void SiderDefaultImage::WriteDosVolumes (const std::vector<Byte> & table, std::vector<Byte> & image)
{
    uint32_t  smallCount = table[0x00];
    uint32_t  total      = table[0x04];
    uint32_t  first      = kFirstDosSector;



    for (uint32_t volume = 2; volume <= total; volume++)
    {
        bool       isLarge = volume > smallCount;
        uint32_t   sectors = isLarge ? 32 : 16;
        uint32_t   tracks  = isLarge ? 50 : 35;
        uint32_t   catalog = first + 17 * sectors;
        Byte     * vtoc    = image.data() + (size_t) catalog * kSectorBytes;

        std::fill_n (image.begin() + (ptrdiff_t) (first + sectors) * kSectorBytes, kSectorBytes, (Byte) 0);
        std::fill_n (vtoc, (size_t) sectors * kSectorBytes, (Byte) 0);

        vtoc[0x00] = 0x04;
        vtoc[0x01] = 0x11;
        vtoc[0x02] = (Byte) (sectors - 1);
        vtoc[0x03] = 0x03;
        vtoc[0x06] = (Byte) volume;
        vtoc[0x27] = 0x7A;
        vtoc[0x30] = 0x12;
        vtoc[0x31] = 0x01;
        vtoc[0x34] = (Byte) tracks;
        vtoc[0x35] = (Byte) sectors;
        vtoc[0x37] = 0x01;

        for (uint32_t track = 1; track < tracks; track++)
        {
            if (track != 17)
            {
                std::fill_n (vtoc + 0x38 + 4 * track, sectors / 8, (Byte) 0xFF);
            }
        }

        for (uint32_t sector = 2; sector < sectors; sector++)
        {
            Byte  * link = vtoc + (size_t) sector * kSectorBytes;

            link[1] = 0x11;
            link[2] = (Byte) (sector - 1);
        }

        first += sectors * tracks;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderDefaultImage::WriteCpm
//
//  The directory of each volume, (DRM + 1) entries of 32 bytes at its first
//  track, is empty.
//
////////////////////////////////////////////////////////////////////////////////

void SiderDefaultImage::WriteCpm (const std::vector<Byte> & table, std::vector<Byte> & image)
{
    for (size_t block : { 0x29, 0x38, 0x82, 0x91 })
    {
        size_t  entries = (size_t) GetWord (table, block + 7) + 1;
        size_t  first   = (size_t) GetWord (table, block + 13) * kSectorsATrack * kSectorBytes;

        std::fill_n (image.begin() + (ptrdiff_t) first, entries * 32, kCpmEmpty);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderDefaultImage::WriteProDos
//
//  Each drive has an empty volume directory, HARD1 or HARD2, in blocks 2 to
//  5, and its bitmap from block 6. Blocks 0 and 1 are not written.
//
////////////////////////////////////////////////////////////////////////////////

void SiderDefaultImage::WriteProDos (const std::vector<Byte> & table, std::vector<Byte> & image)
{
    constexpr size_t  kBlockBytes = 512;



    for (size_t drive = 0; drive < 2; drive++)
    {
        size_t     entry   = (drive == 0) ? 0xA3 : 0xA8;
        Byte     * volume  = image.data() + (size_t) GetWord (table, entry) * kSectorsATrack * kSectorBytes;
        uint32_t   blocks  = GetWord (table, entry + 2);
        uint32_t   bitmaps = (blocks + 4095) / 4096;
        Byte     * header  = volume + 2 * kBlockBytes;
        Byte     * bitmap  = volume + 6 * kBlockBytes;

        for (uint32_t block = 2; block <= 5; block++)
        {
            Byte  * directory = volume + block * kBlockBytes;

            std::fill_n (directory, kBlockBytes, (Byte) 0);
            PutWord (directory, 0, (block > 2) ? block - 1 : 0);
            PutWord (directory, 2, (block < 5) ? block + 1 : 0);
        }

        header[0x04] = 0xF5;
        std::memcpy (header + 0x05, (drive == 0) ? "HARD1" : "HARD2", 5);
        header[0x22] = 0xC3;
        header[0x23] = 0x27;
        header[0x24] = 0x0D;
        PutWord (header, 0x27, 6);
        PutWord (header, 0x29, blocks);

        std::fill_n (bitmap, (size_t) bitmaps * kBlockBytes, (Byte) 0);

        for (uint32_t block = 6 + bitmaps; block < blocks; block++)
        {
            bitmap[block >> 3] |= (Byte) (0x80 >> (block & 7));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderDefaultImage::WritePascal
//
//  The directory entry of each unit, in the first sector of block 2. A unit
//  runs to the next one, and the size of the last unit depends on the drive.
//
////////////////////////////////////////////////////////////////////////////////

void SiderDefaultImage::WritePascal (const std::vector<Byte> & table, uint32_t lastUnitBlocks, std::vector<Byte> & image)
{
    uint32_t  tracks[4] = { GetWord (table, 0x51), GetWord (table, 0x53), GetWord (table, 0xAE), GetWord (table, 0xB0) };



    for (uint32_t unit = 0; unit < 4; unit++)
    {
        Byte      * entry  = image.data() + ((size_t) tracks[unit] * kSectorsATrack + 4) * kSectorBytes;
        uint32_t    blocks = (unit < 3) ? (tracks[unit + 1] - tracks[unit]) * 16 : lastUnitBlocks;
        char        name[] = "HARD1";

        name[4] = (char) ('1' + unit);

        std::fill_n (entry, kSectorBytes, (Byte) 0);
        PutWord (entry, 0x02, 6);
        entry[0x06] = 5;
        std::memcpy (entry + 0x07, name, 5);
        PutWord (entry, 0x0E, blocks);
        PutWord (entry, 0x14, 0xAD41);
    }
}
