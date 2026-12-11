#include "Pch.h"

#include "Devices/Disk/Partitions/SiderLayout.h"





static constexpr size_t  s_kCpmOffsets[]    = { 0x29, 0x38, 0x82, 0x91 };
static constexpr size_t  s_kProDosOffsets[] = { 0xA3, 0xA8 };
static constexpr size_t  s_kPascalOffsets[] = { 0x51, 0x53, 0xAE, 0xB0 };





////////////////////////////////////////////////////////////////////////////////
//
//  SiderLayout::TryDetect
//
//  The partitions in drive order: the DOS 3.3 volumes, CP/M A to D, the two
//  ProDOS drives and the Pascal units.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderLayout::TryDetect (IBlockStore & store, std::vector<Partition> & outPartitions)
{
    HRESULT            hr      = S_OK;
    std::vector<Byte>  sector;
    SiderTable         table;
    bool               isSider = false;



    outPartitions.clear();

    hr = IsSider (store, sector, isSider);
    CHR (hr);

    BAIL_OUT_IF (!isSider, S_OK);

    ParseTable (sector, table);

    AppendDos (store, table, outPartitions);
    AppendCpm (store, table, outPartitions);

    hr = AppendProDos (store, table, outPartitions);
    CHR (hr);

    hr = AppendPascal (store, table, outPartitions);
    CHR (hr);

Error:
    if (FAILED (hr))
    {
        outPartitions.clear();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderLayout::IsDriveSize
//
//  Both drives have 612 cylinders: the 10 MB drive of 2 heads and the 20 MB
//  drive of 4, each track 32 sectors of 256 bytes.
//
////////////////////////////////////////////////////////////////////////////////

bool SiderLayout::IsDriveSize (uint64_t byteCount)
{
    return byteCount == kTenMegabyteBytes || byteCount == kTwentyMegabyteBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderLayout::GetDriveMegabytes
//
////////////////////////////////////////////////////////////////////////////////

int SiderLayout::GetDriveMegabytes (uint64_t byteCount)
{
    if (byteCount == kTenMegabyteBytes)
    {
        return kTenMegabytes;
    }

    if (byteCount == kTwentyMegabyteBytes)
    {
        return kTwentyMegabytes;
    }

    return 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderLayout::GetDriveHeads
//
////////////////////////////////////////////////////////////////////////////////

uint32_t SiderLayout::GetDriveHeads (uint64_t byteCount)
{
    constexpr uint32_t  kTenMegabyteHeads    = 2;
    constexpr uint32_t  kTwentyMegabyteHeads = 4;



    if (byteCount == kTenMegabyteBytes)
    {
        return kTenMegabyteHeads;
    }

    if (byteCount == kTwentyMegabyteBytes)
    {
        return kTwentyMegabyteHeads;
    }

    return 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderLayout::IsDrive
//
//  The size first, so a store of any other size is never read.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderLayout::IsDrive (IBlockStore & store, bool & outIsDrive)
{
    HRESULT            hr      = S_OK;
    uint64_t           bytes   = (uint64_t) store.GetBlockCount() * IBlockStore::kBlockBytes;
    bool               isSized = IsDriveSize (bytes);
    std::vector<Byte>  table;



    outIsDrive = false;

    BAIL_OUT_IF (!isSized, S_OK);

    hr = IsSider (store, table, outIsDrive);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderLayout::ReadSector
//
//  Sector s is the first or second half of block s / 2.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderLayout::ReadSector (IBlockStore & store, uint32_t sector, std::vector<Byte> & outSector)
{
    HRESULT            hr     = S_OK;
    std::vector<Byte>  block;
    size_t             offset = (size_t) (sector % kSectorsPerBlock) * kSectorBytes;



    outSector.clear();

    hr = PartitionLayout::ReadBlocks (store, sector / kSectorsPerBlock, 1, block);
    CHR (hr);

    outSector.assign (block.begin() + (ptrdiff_t) offset, block.begin() + (ptrdiff_t) (offset + kSectorBytes));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderLayout::IsSider
//
//  The recognition steps of the format document: at least the boot track and
//  system area, the boot text in sector 0, a plausible table in sector 1 with
//  its check byte, and a DOS 3.3 VTOC in small volume 1. `outTable` is sector
//  1.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderLayout::IsSider (IBlockStore & store, std::vector<Byte> & outTable, bool & outIsSider)
{
    static constexpr uint32_t  kMinBlocks       = kDosFirstSector / kSectorsPerBlock;
    static constexpr uint32_t  kBootSector      = 0;
    static constexpr uint32_t  kTableSector     = 1;
    static constexpr size_t    kBootTextOffset  = 0xD0;
    static constexpr char      kBootText[]      = "FIRST CLASS PERIPHERIALS";
    static constexpr size_t    kOffSmallVolumes = 0x00;
    static constexpr size_t    kOffCheckByte    = 0x01;
    static constexpr Byte      kCheckMask       = 0xA5;
    static constexpr size_t    kOffTotalVolumes = 0x04;
    static constexpr size_t    kOffHeads        = 0x1B;
    static constexpr Byte      kMinHeads        = 1;
    static constexpr Byte      kMaxHeads        = 8;
    static constexpr size_t    kVtocOffCatalog  = 0x01;
    static constexpr size_t    kVtocOffVersion  = 0x03;
    static constexpr size_t    kVtocOffTracks   = 0x34;
    static constexpr size_t    kVtocOffSectors  = 0x35;
    static constexpr Byte      kCatalogTrack    = 0x11;
    static constexpr Byte      kDosVersion      = 3;
    static constexpr Byte      kSmallTracks     = 35;
    static constexpr Byte      kSmallSectors    = 16;
    static constexpr uint32_t  kVtocTrack       = 17;
    static constexpr uint32_t  kVtocSector      = kDosFirstSector + kVtocTrack * kSmallSectors;



    HRESULT            hr       = S_OK;
    std::vector<Byte>  boot;
    std::vector<Byte>  vtoc;
    size_t             textSize = sizeof (kBootText) - 1;
    bool               isLarge  = false;
    bool               hasText  = false;
    bool               isCheck  = false;
    bool               isCount  = false;
    bool               isHeads  = false;
    Byte               heads    = 0;



    outTable.clear();
    outIsSider = false;

    isLarge = store.GetBlockCount() >= kMinBlocks;
    BAIL_OUT_IF (!isLarge, S_OK);

    hr = ReadSector (store, kBootSector, boot);
    CHR (hr);

    hasText = std::equal (kBootText, kBootText + textSize, boot.begin() + (ptrdiff_t) kBootTextOffset);
    BAIL_OUT_IF (!hasText, S_OK);

    hr = ReadSector (store, kTableSector, outTable);
    CHR (hr);

    heads   = outTable[kOffHeads];
    isCheck = outTable[kOffCheckByte] == (Byte) (outTable[kOffSmallVolumes] ^ kCheckMask);
    isCount = outTable[kOffTotalVolumes] >= outTable[kOffSmallVolumes];
    isHeads = heads >= kMinHeads && heads <= kMaxHeads;

    BAIL_OUT_IF (!isCheck, S_OK);
    BAIL_OUT_IF (!isCount, S_OK);
    BAIL_OUT_IF (!isHeads, S_OK);

    hr = ReadSector (store, kVtocSector, vtoc);
    CHR (hr);

    outIsSider = vtoc[kVtocOffCatalog] == kCatalogTrack
              && vtoc[kVtocOffVersion] == kDosVersion
              && vtoc[kVtocOffTracks]  == kSmallTracks
              && vtoc[kVtocOffSectors] == kSmallSectors;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderLayout::ParseTable
//
////////////////////////////////////////////////////////////////////////////////

void SiderLayout::ParseTable (const std::vector<Byte> & table, SiderTable & outTable)
{
    static constexpr size_t  kOffSmallVolumes    = 0x00;
    static constexpr size_t  kOffTotalVolumes    = 0x04;
    static constexpr size_t  kOffCylinders       = 0x19;
    static constexpr size_t  kOffHeads           = 0x1B;
    static constexpr size_t  kOffAlternateTracks = 0xFF;
    static constexpr size_t  kProDosOffBlocks    = 2;



    outTable = {};

    outTable.smallDosVolumes = table[kOffSmallVolumes];
    outTable.totalDosVolumes = table[kOffTotalVolumes];
    outTable.cylinders       = (Word) ((table[kOffCylinders] << 8) | table[kOffCylinders + 1]);
    outTable.heads           = table[kOffHeads];
    outTable.alternateTracks = table[kOffAlternateTracks];

    for (size_t i = 0; i < kCpmCount; i++)
    {
        ParseCpm (table, s_kCpmOffsets[i], outTable.cpm[i]);
    }

    for (size_t i = 0; i < kProDosCount; i++)
    {
        outTable.prodosFirstTrack[i] = PartitionLayout::ReadWord (table, s_kProDosOffsets[i]);
        outTable.prodosBlocks[i]     = PartitionLayout::ReadWord (table, s_kProDosOffsets[i] + kProDosOffBlocks);
    }

    for (size_t i = 0; i < kPascalCount; i++)
    {
        outTable.pascalStart[i] = PartitionLayout::ReadWord (table, s_kPascalOffsets[i]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderLayout::ParseCpm
//
//  A CP/M 2.2 disk parameter block. A block of all $FF is absent.
//
////////////////////////////////////////////////////////////////////////////////

void SiderLayout::ParseCpm (const std::vector<Byte> & table, size_t offset, std::optional<CpmDiskParameters> & outCpm)
{
    static constexpr size_t  kBlockBytes = 15;
    static constexpr Byte    kAbsent     = 0xFF;
    static constexpr size_t  kOffSpt     = 0;
    static constexpr size_t  kOffBsh     = 2;
    static constexpr size_t  kOffBlm     = 3;
    static constexpr size_t  kOffExm     = 4;
    static constexpr size_t  kOffDsm     = 5;
    static constexpr size_t  kOffDrm     = 7;
    static constexpr size_t  kOffAl0     = 9;
    static constexpr size_t  kOffAl1     = 10;
    static constexpr size_t  kOffCks     = 11;
    static constexpr size_t  kOffOff     = 13;



    auto               first    = table.begin() + (ptrdiff_t) offset;
    bool               isAbsent = std::all_of (first, first + (ptrdiff_t) kBlockBytes, [] (Byte b) { return b == kAbsent; });
    CpmDiskParameters  cpm;



    outCpm.reset();

    if (isAbsent)
    {
        return;
    }

    cpm.spt = PartitionLayout::ReadWord (table, offset + kOffSpt);
    cpm.bsh = table[offset + kOffBsh];
    cpm.blm = table[offset + kOffBlm];
    cpm.exm = table[offset + kOffExm];
    cpm.dsm = PartitionLayout::ReadWord (table, offset + kOffDsm);
    cpm.drm = PartitionLayout::ReadWord (table, offset + kOffDrm);
    cpm.al0 = table[offset + kOffAl0];
    cpm.al1 = table[offset + kOffAl1];
    cpm.cks = PartitionLayout::ReadWord (table, offset + kOffCks);
    cpm.off = PartitionLayout::ReadWord (table, offset + kOffOff);

    outCpm = cpm;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderLayout::AppendDos
//
//  The small volumes from sector 1024, then the large ones after them, in
//  track and sector order with no interleave.
//
////////////////////////////////////////////////////////////////////////////////

void SiderLayout::AppendDos (IBlockStore & store, const SiderTable & table, std::vector<Partition> & ioPartitions)
{
    static constexpr uint32_t  kSmallBlocks = 280;
    static constexpr uint32_t  kLargeBlocks = 800;



    uint32_t  block  = kDosFirstSector / kSectorsPerBlock;
    uint32_t  blocks = 0;



    for (int volume = 1; volume <= table.totalDosVolumes; volume++)
    {
        blocks = (volume <= table.smallDosVolumes) ? kSmallBlocks : kLargeBlocks;

        Append (store, block, blocks, VolumeKind::Dos33, "Volume " + std::to_string (volume), "DOS 3.3", ioPartitions);

        ioPartitions.back().dosSectors = true;

        block += blocks;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderLayout::AppendCpm
//
//  Each volume starts at track OFF and has DSM + 1 blocks of 128 << BSH
//  bytes.
//
////////////////////////////////////////////////////////////////////////////////

void SiderLayout::AppendCpm (IBlockStore & store, const SiderTable & table, std::vector<Partition> & ioPartitions)
{
    static constexpr uint64_t  kRecordBytes = 128;



    uint64_t     bytes  = 0;
    uint32_t     blocks = 0;
    std::string  name;



    for (size_t i = 0; i < kCpmCount; i++)
    {
        const std::optional<CpmDiskParameters> &  cpm = table.cpm[i];

        if (!cpm.has_value())
        {
            continue;
        }

        bytes  = ((uint64_t) cpm->dsm + 1) * (kRecordBytes << cpm->bsh);
        blocks = (uint32_t) (bytes / IBlockStore::kBlockBytes);
        name   = std::string (1, (char) ('A' + i)) + ":";

        Append (store, (uint32_t) cpm->off * kBlocksPerTrack, blocks, VolumeKind::Cpm, name, "CP/M", ioPartitions);

        ioPartitions.back().cpm = *cpm;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderLayout::AppendProDos
//
//  Each drive with a size in the table. The name is the volume's name when
//  block 2 is a volume directory header.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderLayout::AppendProDos (IBlockStore & store, const SiderTable & table, std::vector<Partition> & ioPartitions)
{
    static constexpr size_t  kHeader     = 2 * IBlockStore::kBlockBytes + 0x04;
    static constexpr Byte    kLengthMask = 0x0F;



    HRESULT            hr           = S_OK;
    std::vector<Byte>  blocks;
    VolumeKind         kind         = VolumeKind::Unknown;
    bool               isHfs        = false;
    uint32_t           volumeBlocks = 0;
    size_t             length       = 0;
    Partition        * partition    = nullptr;



    for (size_t i = 0; i < kProDosCount; i++)
    {
        if (table.prodosBlocks[i] == 0)
        {
            continue;
        }

        Append (store, (uint32_t) table.prodosFirstTrack[i] * kBlocksPerTrack, table.prodosBlocks[i], VolumeKind::ProDos,
                "ProDOS " + std::to_string (i + 1), "ProDOS", ioPartitions);

        partition = &ioPartitions.back();

        hr = PartitionLayout::ProbeBlockVolume (store, partition->firstBlock, partition->blockCount, kind, isHfs, volumeBlocks);
        CHR (hr);

        if (kind != VolumeKind::ProDos)
        {
            continue;
        }

        hr = PartitionLayout::ReadBlocks (store, partition->firstBlock, kHeader / IBlockStore::kBlockBytes + 1, blocks);
        CHR (hr);

        length          = blocks[kHeader] & kLengthMask;
        partition->name = std::string (blocks.begin() + (ptrdiff_t) (kHeader + 1), blocks.begin() + (ptrdiff_t) (kHeader + 1 + length));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderLayout::AppendPascal
//
//  Each unit with a first track in the table, of the size in its directory.
//  A unit whose directory is unreadable or implausible is damaged and extends
//  to the next unit, or for the last unit to the alternate tracks.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderLayout::AppendPascal (IBlockStore & store, const SiderTable & table, std::vector<Partition> & ioPartitions)
{
    static constexpr int  kFirstUnit = 9;



    HRESULT      hr         = S_OK;
    uint32_t     firstBlock = 0;
    uint32_t     limit      = 0;
    uint32_t     blocks     = 0;
    bool         isValid    = false;
    std::string  name;



    for (size_t i = 0; i < kPascalCount; i++)
    {
        if (table.pascalStart[i] == kAbsentTrack)
        {
            continue;
        }

        firstBlock = (uint32_t) table.pascalStart[i] * kBlocksPerTrack;
        limit      = GetPascalLimit (table, i);

        hr = ReadPascalDirectory (store, firstBlock, limit, isValid, blocks, name);
        CHR (hr);

        if (!isValid)
        {
            blocks = (limit > firstBlock) ? limit - firstBlock : 0;
            name   = "Pascal unit " + std::to_string (kFirstUnit + (int) i);
        }

        Append (store, firstBlock, blocks, VolumeKind::Pascal, name, "Pascal", ioPartitions);

        ioPartitions.back().damaged = ioPartitions.back().damaged || !isValid;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderLayout::GetPascalLimit
//
//  The block where the next present unit starts, or for the last unit the
//  first alternate track.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t SiderLayout::GetPascalLimit (const SiderTable & table, size_t unit)
{
    uint32_t  tracks = (uint32_t) table.cylinders * table.heads;



    for (size_t next = unit + 1; next < kPascalCount; next++)
    {
        if (table.pascalStart[next] != kAbsentTrack)
        {
            return (uint32_t) table.pascalStart[next] * kBlocksPerTrack;
        }
    }

    tracks = (tracks > table.alternateTracks) ? tracks - table.alternateTracks : 0;

    return tracks * kBlocksPerTrack;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderLayout::ReadPascalDirectory
//
//  The volume entry in block 2 of the unit: first block 0, next block 6, a
//  volume name of 1 to 7 printable characters, a file count of kMaxFiles or
//  less, and a size of at least 6 blocks that ends by `limit`.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderLayout::ReadPascalDirectory (IBlockStore  & store,
                                          uint32_t       firstBlock,
                                          uint32_t       limit,
                                          bool         & outIsValid,
                                          uint32_t     & outBlocks,
                                          std::string  & outName)
{
    static constexpr uint32_t  kDirectoryBlock = 2;
    static constexpr size_t    kOffFirst       = 0;
    static constexpr size_t    kOffNext        = 2;
    static constexpr size_t    kOffKind        = 4;
    static constexpr size_t    kOffNameLength  = 6;
    static constexpr size_t    kOffName        = 7;
    static constexpr size_t    kOffBlocks      = 14;
    static constexpr size_t    kOffFileCount   = 16;
    static constexpr Word      kFirstDataBlock = 6;
    static constexpr size_t    kMaxNameLength  = 7;
    static constexpr Word      kMaxFiles       = 77;
    static constexpr Byte      kFirstPrintable = 0x21;
    static constexpr Byte      kLastPrintable  = 0x7E;



    HRESULT            hr        = S_OK;
    std::vector<Byte>  block;
    uint64_t           directory = (uint64_t) firstBlock + kDirectoryBlock;
    size_t             length    = 0;
    bool               isValid   = false;
    bool               isInside  = false;



    outIsValid = false;
    outBlocks  = 0;
    outName.clear();

    isInside = directory < store.GetBlockCount();
    BAIL_OUT_IF (!isInside, S_OK);

    hr = PartitionLayout::ReadBlocks (store, (uint32_t) directory, 1, block);
    CHR (hr);

    length    = block[kOffNameLength];
    outBlocks = PartitionLayout::ReadWord (block, kOffBlocks);
    isValid   = PartitionLayout::ReadWord (block, kOffFirst) == 0
             && PartitionLayout::ReadWord (block, kOffNext)  == kFirstDataBlock
             && PartitionLayout::ReadWord (block, kOffKind)  == 0
             && length >= 1 && length <= kMaxNameLength
             && PartitionLayout::ReadWord (block, kOffFileCount) <= kMaxFiles
             && outBlocks >= kFirstDataBlock
             && (uint64_t) firstBlock + outBlocks <= limit;

    for (size_t i = 0; isValid && i < length; i++)
    {
        isValid = block[kOffName + i] >= kFirstPrintable && block[kOffName + i] <= kLastPrintable;
    }

    BAIL_OUT_IF (!isValid, S_OK);

    outName.assign (block.begin() + (ptrdiff_t) kOffName, block.begin() + (ptrdiff_t) (kOffName + length));
    outIsValid = true;

Error:
    if (!outIsValid)
    {
        outBlocks = 0;
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderLayout::Append
//
//  A partition clipped to the store, damaged when it extends past the end.
//
////////////////////////////////////////////////////////////////////////////////

void SiderLayout::Append (IBlockStore             & store,
                          uint32_t                  firstBlock,
                          uint32_t                  blockCount,
                          VolumeKind                volumeKind,
                          const std::string       & name,
                          const char              * type,
                          std::vector<Partition>  & ioPartitions)
{
    Partition  partition;
    uint32_t   total     = store.GetBlockCount();
    uint32_t   available = (firstBlock < total) ? total - firstBlock : 0;



    partition.index      = (int) ioPartitions.size() + 1;
    partition.firstBlock = firstBlock;
    partition.blockCount = std::min (blockCount, available);
    partition.layout     = PartitionLayoutKind::Sider;
    partition.volumeKind = volumeKind;
    partition.damaged    = blockCount > available;
    partition.name       = name;
    partition.type       = type;

    ioPartitions.push_back (std::move (partition));
}
