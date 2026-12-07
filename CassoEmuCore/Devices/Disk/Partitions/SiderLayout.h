#pragma once

#include "Pch.h"

#include "Devices/Disk/Partitions/PartitionLayout.h"
#include "Machines/Apple2/Common/CpmDiskParameters.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SiderLayout
//
//  A First Class Peripherals Sider drive formatted by SiderWare for the
//  Multi-OS ROM: DOS 3.3, CP/M, ProDOS and Pascal volumes, listed in the
//  partition table of sector 1. docs/file-formats/sider-layout.md is the
//  layout.
//
////////////////////////////////////////////////////////////////////////////////

class SiderLayout
{
public:
    //  The list is empty for a store that isn't this layout.
    static HRESULT  TryDetect (IBlockStore & store, std::vector<Partition> & outPartitions);

    //  True for the byte count of a whole 10 MB or 20 MB Sider drive.
    static bool     IsDriveSize (uint64_t byteCount);

    //  The drive's capacity in megabytes, 10 or 20, or 0 for any other byte count.
    static int      GetDriveMegabytes (uint64_t byteCount);

    //  Whether a store is a whole Sider drive: a drive's size, and sector 1
    //  passing the recognition steps of the format document.
    static HRESULT  IsDrive (IBlockStore & store, bool & outIsDrive);

    //  A drive's cylinders, sectors a track and bytes a sector, and the
    //  heads of a drive of `byteCount` bytes, 0 for any other byte count.
    static constexpr uint32_t  kCylinders      = 612;
    static constexpr uint32_t  kSectorsATrack  = 32;
    static constexpr uint32_t  kBytesASector   = 256;

    static uint32_t  GetDriveHeads (uint64_t byteCount);

private:
    static constexpr uint64_t  kTenMegabyteBytes    = 10'027'008;
    static constexpr uint64_t  kTwentyMegabyteBytes = 20'054'016;

    static constexpr int       kTenMegabytes        = 10;
    static constexpr int       kTwentyMegabytes     = 20;

    static constexpr size_t    kCpmCount        = 4;
    static constexpr size_t    kProDosCount     = 2;
    static constexpr size_t    kPascalCount     = 4;
    static constexpr size_t    kSectorBytes     = 256;
    static constexpr uint32_t  kBlocksPerTrack  = 16;
    static constexpr uint32_t  kSectorsPerBlock = 2;
    static constexpr uint32_t  kDosFirstSector  = 1024;
    static constexpr Word      kAbsentTrack     = 0xFFFF;

    //  Sector 1, parsed. A CP/M volume, ProDOS drive or Pascal unit that the
    //  table has no entry for is absent from `cpm`, has 0 in `prodosBlocks`,
    //  or has kAbsentTrack in `pascalStart`.
    struct SiderTable
    {
        int                                                      smallDosVolumes  = 0;
        int                                                      totalDosVolumes  = 0;
        Word                                                     cylinders        = 0;
        Byte                                                     heads            = 0;
        std::array<std::optional<CpmDiskParameters>, kCpmCount>  cpm;
        std::array<Word, kProDosCount>                           prodosFirstTrack = {};
        std::array<Word, kProDosCount>                           prodosBlocks     = {};
        std::array<Word, kPascalCount>                           pascalStart      = {};
        Byte                                                     alternateTracks  = 0;
    };

    static HRESULT   ReadSector          (IBlockStore & store, uint32_t sector, std::vector<Byte> & outSector);
    static HRESULT   IsSider             (IBlockStore & store, std::vector<Byte> & outTable, bool & outIsSider);
    static void      ParseTable          (const std::vector<Byte> & table, SiderTable & outTable);
    static void      ParseCpm            (const std::vector<Byte> & table, size_t offset, std::optional<CpmDiskParameters> & outCpm);
    static void      AppendDos           (IBlockStore & store, const SiderTable & table, std::vector<Partition> & ioPartitions);
    static void      AppendCpm           (IBlockStore & store, const SiderTable & table, std::vector<Partition> & ioPartitions);
    static HRESULT   AppendProDos        (IBlockStore & store, const SiderTable & table, std::vector<Partition> & ioPartitions);
    static HRESULT   AppendPascal        (IBlockStore & store, const SiderTable & table, std::vector<Partition> & ioPartitions);
    static uint32_t  GetPascalLimit      (const SiderTable & table, size_t unit);
    static HRESULT   ReadPascalDirectory (IBlockStore  & store,
                                          uint32_t       firstBlock,
                                          uint32_t       limit,
                                          bool         & outIsValid,
                                          uint32_t     & outBlocks,
                                          std::string  & outName);
    static void      Append              (IBlockStore             & store,
                                          uint32_t                  firstBlock,
                                          uint32_t                  blockCount,
                                          VolumeKind                volumeKind,
                                          const std::string       & name,
                                          const char              * type,
                                          std::vector<Partition>  & ioPartitions);
};
