#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryVolume
//
//  A file's blocks on a Wizardry IV or V disk. Each game is an Apple Pascal
//  volume, of 2,048 or 1,600 blocks, spread over several disk sides, so the directory's block
//  numbers are the volume's and not a side's. SYSTEM.RELOC has the map: a
//  word, then for each side its number, its count of segments, and each
//  segment's first block on the volume, first block on the side and length,
//  every one a word, up to a side number of 0. The boot blocks, the
//  directory and SYSTEM.RELOC are at the same blocks in both.
//
//  On a disk that has the whole volume, the directory's numbers are used as
//  they are.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryVolume
{
public:
    //  Blocks of a file, from `first` of the file, out of the disk's
    //  sectors. False when the file, or any of the blocks, isn't on the disk.
    static bool  TryReadBlocks (std::span<const Byte> sectors, const char * fileName, int first, int count, std::vector<Byte> & outBytes);

    //  The same, with each block the disk doesn't have from another side of
    //  the volume. Only side A has the map.
    static bool  TryReadBlocks (std::span<const Byte> sectors, std::span<const Byte> otherSide, const char * fileName, int first, int count, std::vector<Byte> & outBytes);

    //  The number of the first side with a block of a file, or 0 for none.
    static int   FindSide      (std::span<const Byte> sectors, const char * fileName, int block);

    //  Every block of a file, with zeros for one that isn't on the disk.
    //  False when the file isn't in the directory.
    static bool  TryReadFile   (std::span<const Byte> sectors, const char * fileName, std::vector<Byte> & outBytes);

    //  The first bytes of a zone of Wizardry V's DRAGON.DATA. The file's first
    //  block has a word for each zone's record size, then a word for each
    //  zone's first block. False when the record size isn't `recordBytes`.
    static bool  TryReadZone   (std::span<const Byte> sectors, int zone, size_t recordBytes, size_t zoneBytes, std::vector<Byte> & outBytes);

    static constexpr size_t  kBlockBytes = 512;

private:
    struct Extent
    {
        int  first = 0;
        int  end   = 0;
    };

    //  A file, and the map from the volume's blocks to the disk's.
    struct Source
    {
        Extent             file;
        bool               isSpread = false;
        int                side     = 0;
        std::vector<Byte>  map;
    };

    static constexpr int     kDirectoryBlock  = 2;
    static constexpr int     kDirectoryBlocks = 4;
    static constexpr size_t  kEntryBytes      = 26;
    static constexpr size_t  kNameAt          = 6;
    static constexpr size_t  kNameMax         = 15;
    static constexpr size_t  kVolumeBlocksAt  = 14;
    static constexpr size_t  kFileCountAt     = 16;
    static constexpr int     kMaxSides        = 9;
    static constexpr size_t  kZoneSizesAt     = 78;
    static constexpr size_t  kZoneBlocksAt    = 96;

    static bool  TryOpen        (std::span<const Byte> sectors, const char * fileName, Source & outSource);
    static bool  TryReadBlock   (std::span<const Byte> sectors, const Source & source, int block, std::vector<Byte> & ioBytes);
    static bool  TryAppendBlock (std::span<const Byte> sectors, int block, std::vector<Byte> & ioBytes);
    static bool  TryFindFile    (std::span<const Byte> directory, const char * fileName, Extent & outExtent);
    static bool  TryMapBlock    (std::span<const Byte> map, int side, int block, int & outBlock);
    static int   ReadCount      (std::span<const Byte> bytes, size_t at);
};
