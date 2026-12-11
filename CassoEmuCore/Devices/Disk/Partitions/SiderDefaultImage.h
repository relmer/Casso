#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SiderDefaultImage
//
//  A Sider drive after SiderWare's Installation Utility 3.00 formats it with
//  its default partitions, built without running the installer. The boot area is
//  put together from the SiderWare installer disk, the DOS 3.3 support disk
//  and the machine's monitor ROM, which the installer copies into its
//  language card image; the support disk becomes DOS volume 254. The rest
//  is the empty volumes SiderWare formats, on a drive filled with $6C.
//
//  Built from the downloaded disks, the 20 MB and 10 MB images equal the
//  drives the installer formats in MAME, byte for byte.
//
////////////////////////////////////////////////////////////////////////////////

class SiderDefaultImage
{
public:
    enum class Source : Byte
    {
        Installer,
        Support,
        Monitor,
    };

    //  `length` bytes at `offset` in a source, written at `dest` in the
    //  boot area.
    struct Copy
    {
        uint32_t  dest   = 0;
        Source    source = Source::Installer;
        uint32_t  offset = 0;
        uint32_t  length = 0;
    };

    //  `length` bytes from s_kLiteralBytes at `first`, written at `dest`.
    struct Literal
    {
        uint32_t  dest   = 0;
        uint32_t  first  = 0;
        uint32_t  length = 0;
    };

    static constexpr size_t  kDiskBytes    = 143'360;
    static constexpr size_t  kMonitorBytes = 2'048;

    //  `megabytes` is 10 or 20. `installer` and `support` are the
    //  SiderWare installer and DOS 3.3 support disks as .dsk images, and
    //  `monitor` is $F800 to $FFFF of the machine's ROM.
    static HRESULT  Build (int                       megabytes,
                           const std::vector<Byte> & installer,
                           const std::vector<Byte> & support,
                           const std::vector<Byte> & monitor,
                           std::vector<Byte>       & outImage);

    //  The last 2K of a system ROM file's first bank: the monitor.
    static HRESULT  GetMonitor (const std::vector<Byte> & romFile, size_t bankBytes, std::vector<Byte> & outMonitor);

private:
    static constexpr size_t    kSectorBytes      = 256;
    static constexpr uint32_t  kSectorsATrack    = 32;
    static constexpr uint32_t  kSupportSector    = 1024;
    static constexpr uint32_t  kFirstDosSector   = 1584;
    static constexpr Byte      kFill             = 0x6C;
    static constexpr Byte      kCpmEmpty         = 0xE5;

    static void  WriteBootArea   (const std::vector<Byte> & table, uint32_t dosWord, const std::vector<Byte> * sources[3], std::vector<Byte> & image);
    static void  WriteSupport    (const std::vector<Byte> & support, std::vector<Byte> & image);
    static void  WriteDosVolumes (const std::vector<Byte> & table, std::vector<Byte> & image);
    static void  WriteCpm        (const std::vector<Byte> & table, std::vector<Byte> & image);
    static void  WriteProDos     (const std::vector<Byte> & table, std::vector<Byte> & image);
    static void  WritePascal     (const std::vector<Byte> & table, uint32_t lastUnitBlocks, std::vector<Byte> & image);
};
