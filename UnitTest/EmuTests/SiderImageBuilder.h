#pragma once

#include "Pch.h"
#include "Devices/Disk/MemoryBlockStore.h"
#include "Machines/Apple2/Common/Dos33Geometry.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SiderCpmParameters
//
//  A CP/M 2.2 disk parameter block as a Sider's partition table has it. An
//  entry that is not present is written as 15 bytes of $FF.
//
////////////////////////////////////////////////////////////////////////////////

struct SiderCpmParameters
{
    bool  isPresent = false;
    Word  spt       = 0;
    Byte  bsh       = 0;
    Byte  blm       = 0;
    Byte  exm       = 0;
    Word  dsm       = 0;
    Word  drm       = 0;
    Byte  al0       = 0;
    Byte  al1       = 0;
    Word  cks       = 0;
    Word  off       = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  SiderDriveDescription
//
//  What a Sider Multi-OS drive contains: the DOS 3.3 volume counts, the CP/M
//  parameter blocks, where each ProDOS drive and Pascal unit starts and how
//  large it is, and the drive parameters. A ProDOS drive of 0 blocks and a
//  Pascal unit starting at $FFFF are absent.
//
////////////////////////////////////////////////////////////////////////////////

struct SiderDriveDescription
{
    static constexpr size_t  kCpmCount    = 4;
    static constexpr size_t  kProDosCount = 2;
    static constexpr size_t  kPascalCount = 4;
    static constexpr Word    kAbsentTrack = 0xFFFF;

    int                                          smallDosVolumes     = 0;
    int                                          largeDosVolumes     = 0;
    std::array<SiderCpmParameters, kCpmCount>    cpm                 = {};
    std::array<Word, kProDosCount>               prodosFirstTrack    = {};
    std::array<Word, kProDosCount>               prodosBlocks        = {};
    std::array<Word, kPascalCount>               pascalFirstTrack    = { kAbsentTrack, kAbsentTrack, kAbsentTrack, kAbsentTrack };
    std::array<uint32_t, kPascalCount>           pascalBlocks        = {};
    Word                                         cylinders           = 612;
    Byte                                         heads               = 4;
    Byte                                         alternateTracks     = 24;
    Byte                                         eccBurstLength      = 11;
    Byte                                         controlByte         = 7;
};





////////////////////////////////////////////////////////////////////////////////
//
//  SiderImageBuilder
//
//  A Sider drive built in memory from a SiderDriveDescription, laid out as
//  docs/file-formats/sider-layout.md specifies. Every sector the layout does
//  not write has the formatter's fill byte.
//
////////////////////////////////////////////////////////////////////////////////

class SiderImageBuilder
{
public:

    static constexpr size_t  kSectorBytes       = 256;
    static constexpr size_t  kSectorsPerTrack   = 32;
    static constexpr size_t  kBlockBytes        = IBlockStore::kBlockBytes;
    static constexpr Byte    kFillByte          = 0x6C;
    static constexpr Byte    kUnusedByte        = 0xFF;
    static constexpr Byte    kCpmEmptyByte      = 0xE5;

    //  Sector 0.
    static constexpr size_t  kBootTextOffset    = 0xD0;
    static constexpr char    kBootText[]        = "FIRST CLASS PERIPHERIALS";

    //  Sector 1, the partition table.
    static constexpr size_t  kTableSector            = 1;
    static constexpr size_t  kOffSmallVolumes        = 0x00;
    static constexpr size_t  kOffCheckByte           = 0x01;
    static constexpr size_t  kOffInterleave          = 0x02;
    static constexpr size_t  kOffTotalVolumes        = 0x04;
    static constexpr size_t  kOffUnknownFlag         = 0x05;
    static constexpr size_t  kOffUnknownMark         = 0x18;
    static constexpr size_t  kOffDriveParameters     = 0x19;
    static constexpr size_t  kOffZeroWordB           = 0x47;
    static constexpr size_t  kOffPascalFirstUnitA    = 0x50;
    static constexpr size_t  kOffReleaseDate         = 0x64;
    static constexpr size_t  kOffZeroWordD           = 0xA0;
    static constexpr size_t  kOffProDos1             = 0xA3;
    static constexpr size_t  kOffProDos2             = 0xA8;
    static constexpr size_t  kOffPascalFirstUnitB    = 0xAD;
    static constexpr size_t  kOffAlternateTracks     = 0xFF;
    static constexpr Byte    kCheckMask              = 0xA5;
    static constexpr Byte    kInterleave             = 0x10;
    static constexpr Byte    kUnknownFlag            = 0x01;
    static constexpr Byte    kUnknownMark            = 0xB7;
    static constexpr Byte    kFirstPascalUnitA       = 9;
    static constexpr Byte    kFirstPascalUnitB       = 11;
    static constexpr size_t  kCpmBlockBytes          = 15;

    static constexpr std::array<size_t, SiderDriveDescription::kCpmCount>     kCpmOffsets    = { 0x29, 0x38, 0x82, 0x91 };
    static constexpr std::array<size_t, SiderDriveDescription::kPascalCount>  kPascalOffsets = { 0x51, 0x53, 0xAE, 0xB0 };
    static constexpr std::array<size_t, SiderDriveDescription::kProDosCount>  kProDosOffsets = { kOffProDos1, kOffProDos2 };

    //  The utilities' release date, 01/20/86 twice, some characters with bit 7 set.
    static constexpr std::array<Byte, 16>  kReleaseDate =
    {
        0xB0, 0x31, 0xAF, 0x32, 0x30, 0xAF, 0x38, 0x36,
        0xB0, 0x31, 0xAF, 0x32, 0x30, 0xAF, 0x38, 0x36
    };

    //  DOS 3.3 volumes.
    static constexpr size_t  kDosFirstSector     = 1024;
    static constexpr int     kSmallDosTracks     = 35;
    static constexpr int     kSmallDosSectors    = 16;
    static constexpr int     kLargeDosTracks     = 50;
    static constexpr int     kLargeDosSectors    = 32;
    static constexpr Byte    kFirstVolumeNumber  = 254;

    //  ProDOS and Pascal volumes.
    static constexpr size_t  kPascalDirectoryBlock   = 2;
    static constexpr size_t  kPascalDirectoryBlocks  = 4;
    static constexpr size_t  kPascalScratchBlocks    = 8;
    static constexpr size_t  kPascalOffVolumeBlocks  = 14;

    //  CP/M directories.
    static constexpr size_t  kCpmDirectoryEntryBytes = 32;


    //  The 20 MB drive as the installer's default sizes lay it out.
    static SiderDriveDescription DefaultDrive()
    {
        SiderDriveDescription  drive;



        drive.smallDosVolumes = 17;
        drive.largeDosVolumes = 6;

        drive.cpm[0] = MakeCpm (0x025F, 0x276);
        drive.cpm[1] = MakeCpm (0x025F, 0x30E);
        drive.cpm[2] = MakeCpm (0x025F, 0x3A6);
        drive.cpm[3] = MakeCpm (0x0267, 0x43E);

        drive.prodosFirstTrack = { 0x04D9, 0x060A };
        drive.prodosBlocks     = { 4880, 4880 };

        drive.pascalFirstTrack = { 0x073C, 0x07CA, 0x0858, 0x08E6 };
        drive.pascalBlocks     = { 2272, 2272, 2272, 2304 };

        return drive;
    }


    //  No large DOS volumes, a 4K-block CP/M volume D, ProDOS drives of 96
    //  blocks and a Pascal unit 12 of 11,872 blocks.
    static SiderDriveDescription VariantDrive()
    {
        SiderDriveDescription  drive;



        drive.smallDosVolumes = 17;
        drive.largeDosVolumes = 0;

        drive.cpm[0] = MakeCpm (0x025F, 0x14A);
        drive.cpm[1] = MakeCpm (0x025F, 0x1E2);
        drive.cpm[2] = MakeCpm (0x025F, 0x27A);

        drive.cpm[3].isPresent = true;
        drive.cpm[3].spt       = 64;
        drive.cpm[3].bsh       = 5;
        drive.cpm[3].blm       = 31;
        drive.cpm[3].exm       = 1;
        drive.cpm[3].dsm       = 0x038B;
        drive.cpm[3].drm       = 0x01FF;
        drive.cpm[3].al0       = 0xF0;
        drive.cpm[3].al1       = 0;
        drive.cpm[3].cks       = 0;
        drive.cpm[3].off       = 0x312;

        drive.prodosFirstTrack = { 0x04D9, 0x04DF };
        drive.prodosBlocks     = { 96, 96 };

        drive.pascalFirstTrack = { 0x04E6, 0x0574, 0x0602, 0x0690 };
        drive.pascalBlocks     = { 2272, 2272, 2272, 11872 };

        return drive;
    }


    //  A 2K-block volume of 8K tracks with a 512-entry directory.
    static SiderCpmParameters MakeCpm (Word dsm, Word off)
    {
        SiderCpmParameters  cpm;



        cpm.isPresent = true;
        cpm.spt       = 64;
        cpm.bsh       = 4;
        cpm.blm       = 15;
        cpm.exm       = 0;
        cpm.dsm       = dsm;
        cpm.drm       = 0x01FF;
        cpm.al0       = 0xFF;
        cpm.al1       = 0;
        cpm.cks       = 0;
        cpm.off       = off;

        return cpm;
    }


    static size_t GetSectorCount (const SiderDriveDescription & drive)
    {
        return (size_t) drive.cylinders * drive.heads * kSectorsPerTrack;
    }


    //  The drive's bytes.
    static HRESULT Build (const SiderDriveDescription & drive, vector<Byte> & outBytes)
    {
        HRESULT  hr      = S_OK;
        size_t   sectors = GetSectorCount (drive);



        outBytes.assign (sectors * kSectorBytes, kFillByte);

        std::copy (kBootText, kBootText + strlen (kBootText), outBytes.begin() + (ptrdiff_t) kBootTextOffset);

        WriteTable (drive, outBytes);

        hr = WriteDosVolumes (drive, outBytes);
        CHRA (hr);
        hr = WriteCpmVolumes (drive, outBytes);
        CHRA (hr);
        hr = WriteProDosVolumes (drive, outBytes);
        CHRA (hr);
        hr = WritePascalUnits (drive, outBytes);
        CHRA (hr);

    Error:
        return hr;
    }


    //  The drive in a block store.
    static HRESULT BuildStore (const SiderDriveDescription & drive, std::unique_ptr<MemoryBlockStore> & outStore)
    {
        HRESULT       hr    = S_OK;
        vector<Byte>  bytes;



        hr = Build (drive, bytes);
        CHRA (hr);

        outStore = std::make_unique<MemoryBlockStore> (std::move (bytes));

    Error:
        return hr;
    }


    //  The first byte of a sector in the drive's bytes.
    static size_t GetSectorOffset (size_t sector)
    {
        return sector * kSectorBytes;
    }


    //  The sector where a DOS 3.3 volume, counted from 1, starts.
    static size_t GetDosVolumeSector (const SiderDriveDescription & drive, int volume)
    {
        size_t  smallSectors = (size_t) (kSmallDosTracks * kSmallDosSectors);
        size_t  largeSectors = (size_t) (kLargeDosTracks * kLargeDosSectors);
        size_t  smallCount   = (size_t) drive.smallDosVolumes;
        size_t  index        = (size_t) (volume - 1);

        if (index < smallCount)
        {
            return kDosFirstSector + smallSectors * index;
        }

        return kDosFirstSector + smallSectors * smallCount + largeSectors * (index - smallCount);
    }


    //  The sector where a ProDOS drive or Pascal unit starts, from its first track.
    static size_t GetTrackSector (Word track)
    {
        return (size_t) track * kSectorsPerTrack;
    }


    static void PutWord (vector<Byte> & bytes, size_t at, Word value)
    {
        bytes[at]     = (Byte) (value & 0xFF);
        bytes[at + 1] = (Byte) (value >> 8);
    }


    static void PutBigEndianWord (vector<Byte> & bytes, size_t at, Word value)
    {
        bytes[at]     = (Byte) (value >> 8);
        bytes[at + 1] = (Byte) (value & 0xFF);
    }


    //  Sector 1: $FF everywhere, then each field at its offset.
    static void WriteTable (const SiderDriveDescription & drive, vector<Byte> & ioBytes)
    {
        size_t  table = GetSectorOffset (kTableSector);
        size_t  at    = 0;



        std::fill_n (ioBytes.begin() + (ptrdiff_t) table, kSectorBytes, kUnusedByte);

        ioBytes[table + kOffSmallVolumes]    = (Byte) drive.smallDosVolumes;
        ioBytes[table + kOffCheckByte]       = (Byte) (drive.smallDosVolumes ^ kCheckMask);
        ioBytes[table + kOffInterleave]      = kInterleave;
        ioBytes[table + kOffTotalVolumes]    = (Byte) (drive.smallDosVolumes + drive.largeDosVolumes);
        ioBytes[table + kOffUnknownFlag]     = kUnknownFlag;
        ioBytes[table + kOffUnknownMark]     = kUnknownMark;

        at = table + kOffDriveParameters;

        PutBigEndianWord (ioBytes, at,     drive.cylinders);
        ioBytes[at + 2] = drive.heads;
        PutBigEndianWord (ioBytes, at + 3, drive.cylinders);
        PutBigEndianWord (ioBytes, at + 5, drive.cylinders);
        ioBytes[at + 7] = drive.eccBurstLength;
        ioBytes[at + 8] = drive.controlByte;

        for (size_t i = 0; i < drive.cpm.size(); i++)
        {
            WriteCpmBlock (drive.cpm[i], table + kCpmOffsets[i], ioBytes);
        }

        PutWord (ioBytes, table + kOffZeroWordB, 0);
        PutWord (ioBytes, table + kOffZeroWordD, 0);

        ioBytes[table + kOffPascalFirstUnitA] = kFirstPascalUnitA;
        ioBytes[table + kOffPascalFirstUnitB] = kFirstPascalUnitB;

        for (size_t i = 0; i < drive.pascalFirstTrack.size(); i++)
        {
            PutWord (ioBytes, table + kPascalOffsets[i], drive.pascalFirstTrack[i]);
        }

        std::copy (kReleaseDate.begin(), kReleaseDate.end(), ioBytes.begin() + (ptrdiff_t) (table + kOffReleaseDate));

        for (size_t i = 0; i < drive.prodosFirstTrack.size(); i++)
        {
            at = table + kProDosOffsets[i];

            PutWord (ioBytes, at,     drive.prodosFirstTrack[i]);
            PutWord (ioBytes, at + 2, drive.prodosBlocks[i]);
            ioBytes[at + 4] = 0;
        }

        ioBytes[table + kOffAlternateTracks] = drive.alternateTracks;
    }


    static void WriteCpmBlock (const SiderCpmParameters & cpm, size_t at, vector<Byte> & ioBytes)
    {
        if (!cpm.isPresent)
        {
            return;
        }

        PutWord (ioBytes, at, cpm.spt);

        ioBytes[at + 2] = cpm.bsh;
        ioBytes[at + 3] = cpm.blm;
        ioBytes[at + 4] = cpm.exm;

        PutWord (ioBytes, at + 5, cpm.dsm);
        PutWord (ioBytes, at + 7, cpm.drm);

        ioBytes[at + 9]  = cpm.al0;
        ioBytes[at + 10] = cpm.al1;

        PutWord (ioBytes, at + 11, cpm.cks);
        PutWord (ioBytes, at + 13, cpm.off);
    }


    //  Each volume's VTOC and empty catalog, laid down by the DOS 3.3 skeleton.
    static HRESULT WriteDosVolumes (const SiderDriveDescription & drive, vector<Byte> & ioBytes)
    {
        HRESULT  hr    = S_OK;
        int      total = drive.smallDosVolumes + drive.largeDosVolumes;



        for (int volume = 1; volume <= total; volume++)
        {
            bool           isSmall    = volume <= drive.smallDosVolumes;
            Dos33Geometry  geometry   = isSmall ? Dos33Geometry::Make (kSmallDosTracks, kSmallDosSectors)
                                                : Dos33Geometry::Make (kLargeDosTracks, kLargeDosSectors);
            Byte           number     = (volume == 1) ? kFirstVolumeNumber : (Byte) volume;
            size_t         start      = GetSectorOffset (GetDosVolumeSector (drive, volume));
            bool           fits       = start + geometry.GetImageByteSize() <= ioBytes.size();
            vector<Byte>   image (geometry.GetImageByteSize(), 0);

            CBRAEx (fits, E_INVALIDARG);

            hr = Dos33Skeleton::Write (image, number, geometry);
            CHRA (hr);

            std::copy (image.begin(), image.end(), ioBytes.begin() + (ptrdiff_t) start);
        }

    Error:
        return hr;
    }


    //  The directory of each volume, $E5 from the volume's first track.
    static HRESULT WriteCpmVolumes (const SiderDriveDescription & drive, vector<Byte> & ioBytes)
    {
        HRESULT  hr = S_OK;



        for (const SiderCpmParameters & cpm : drive.cpm)
        {
            size_t  start   = GetSectorOffset (GetTrackSector (cpm.off));
            size_t  length  = ((size_t) cpm.drm + 1) * kCpmDirectoryEntryBytes;
            bool    fits    = start + length <= ioBytes.size();

            if (!cpm.isPresent)
            {
                continue;
            }

            CBRAEx (fits, E_INVALIDARG);

            std::fill_n (ioBytes.begin() + (ptrdiff_t) start, length, kCpmEmptyByte);
        }

    Error:
        return hr;
    }


    //  The volume directory of each ProDOS drive, HARD1 and HARD2.
    static HRESULT WriteProDosVolumes (const SiderDriveDescription & drive, vector<Byte> & ioBytes)
    {
        HRESULT  hr = S_OK;



        for (size_t i = 0; i < drive.prodosBlocks.size(); i++)
        {
            size_t        blocks   = drive.prodosBlocks[i];
            size_t        start    = GetSectorOffset (GetTrackSector (drive.prodosFirstTrack[i]));
            bool          isUsed   = blocks != 0;
            bool          fits     = start + blocks * kBlockBytes <= ioBytes.size();
            vector<Byte>  volume (blocks * kBlockBytes, 0);

            if (!isUsed)
            {
                continue;
            }

            CBRAEx (fits, E_INVALIDARG);

            hr = ProDosSkeleton::Write (volume, "HARD" + std::to_string (i + 1));
            CHRA (hr);

            std::copy (volume.begin(), volume.end(), ioBytes.begin() + (ptrdiff_t) start);
        }

    Error:
        return hr;
    }


    //  The directory of each Pascal unit, in block 2, with its size in blocks.
    static HRESULT WritePascalUnits (const SiderDriveDescription & drive, vector<Byte> & ioBytes)
    {
        HRESULT  hr = S_OK;



        for (size_t i = 0; i < drive.pascalFirstTrack.size(); i++)
        {
            bool          isUsed    = drive.pascalFirstTrack[i] != SiderDriveDescription::kAbsentTrack;
            size_t        start     = GetSectorOffset (GetTrackSector (drive.pascalFirstTrack[i])) + kPascalDirectoryBlock * kBlockBytes;
            size_t        length    = kPascalDirectoryBlocks * kBlockBytes;
            bool          fits      = start + length <= ioBytes.size();
            vector<Byte>  scratch (kPascalScratchBlocks * kBlockBytes, 0);

            if (!isUsed)
            {
                continue;
            }

            CBRAEx (fits, E_INVALIDARG);

            PascalVolume::WriteBlank ("HARD" + std::to_string (i + 1), 0, scratch);

            PutWord (scratch, kPascalDirectoryBlock * kBlockBytes + kPascalOffVolumeBlocks, (Word) drive.pascalBlocks[i]);

            std::copy_n (scratch.begin() + (ptrdiff_t) (kPascalDirectoryBlock * kBlockBytes), length, ioBytes.begin() + (ptrdiff_t) start);
        }

    Error:
        return hr;
    }

};
