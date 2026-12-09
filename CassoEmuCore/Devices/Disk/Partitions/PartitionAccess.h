#pragma once

#include "Pch.h"

#include "Devices/Disk/Partitions/PartitionLayout.h"

class IDiskFileIo;





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionEntry
//
//  One partition of an image file, and what a list of partitions displays for
//  it.
//
////////////////////////////////////////////////////////////////////////////////

struct PartitionEntry
{
    Partition    partition;

    //  The partition's step of a container path: `#3.po` for a volume of
    //  blocks, `#3.do` for a DOS volume in track and sector order.
    std::string  step;

    uint64_t     byteCount       = 0;

    //  Empty for a volume with no name, and for a partition with no file
    //  system Casso reads.
    std::string  volumeName;
    bool         hasVolumeNumber = false;
    Byte         volumeNumber    = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess
//
//  The partitions of an image file, one partition's bytes as an image file,
//  and the image file with one partition's bytes replaced.
//
//  A partition's bytes are the file a `.po` or `.do` image of that volume
//  has: blocks in order for a volume of blocks, and sectors in track and
//  sector order for a DOS volume.
//
//  The file's bytes are its blocks when the file is a block image larger
//  than a 5.25" disk. Any other file is loaded as a disk image, and saved in
//  the form it was loaded from.
//
////////////////////////////////////////////////////////////////////////////////

class PartitionAccess
{
public:
    //  A gzip file is expanded first. A file with no partitions has an empty
    //  list and PartitionLayoutKind::None.
    static HRESULT  List (const std::vector<Byte>      & fileBytes,
                          const std::string            & name,
                          PartitionLayoutKind          & outKind,
                          std::vector<PartitionEntry>  & outEntries);

    //  The partitions of a store of blocks, such as a card in a reader. With
    //  LabelReads::Minimal, a partition whose table has its name gets only the
    //  blocks its label uses, for a store as slow as a serial link.
    enum class LabelReads
    {
        Full,
        Minimal,
    };

    static HRESULT  ListStore (IBlockStore & store, PartitionLayoutKind & outKind, std::vector<PartitionEntry> & outEntries, LabelReads reads = LabelReads::Full);

    //  The partitions of a storage card. A card of one CFFA slice or less that
    //  is one ProDOS or HFS volume is a CFFA card of one partition, as the
    //  CFFA firmware maps it.
    static HRESULT  ListCard  (IBlockStore & store, PartitionLayoutKind & outKind, std::vector<PartitionEntry> & outEntries);

    static constexpr uint32_t  kCffaSliceBlocks = 65536;

    //  One partition's bytes, read from and written to a store of blocks.
    //  WriteBytes takes the partition's whole length, and does not commit.
    static HRESULT  ReadBytes  (IBlockStore & store, const Partition & partition, std::vector<Byte> & outBytes);
    static HRESULT  WriteBytes (IBlockStore & store, const Partition & partition, const std::vector<Byte> & bytes);

    //  ReadBytes and WriteBytes for a card, where a partition is 32 MB or
    //  more and mostly free: of a ProDOS volume, only the blocks its bitmap
    //  marks used are read, the rest returned as zeros, and only the blocks
    //  the new bitmap marks used are written. Any other partition is read
    //  and written whole.
    static HRESULT  ReadUsedBytes  (IBlockStore & store, const Partition & partition, std::vector<Byte> & outBytes);
    static HRESULT  WriteUsedBytes (IBlockStore & store, const Partition & partition, const std::vector<Byte> & bytes);

    //  The runs of blocks a ProDOS volume's bitmap marks used, as first block
    //  and count. `outFound` is false for blocks that are not a ProDOS
    //  volume with a bitmap inside it.
    using BlockReader = std::function<HRESULT (uint32_t block, std::span<Byte> outBlock)>;
    using BlockRun    = std::pair<uint32_t, uint32_t>;

    static HRESULT  FindUsedRuns (const BlockReader & read, uint32_t blockCount, std::vector<BlockRun> & outRuns, bool & outFound);

    static std::string  GetStepName      (const Partition & partition);
    static bool         TryParseStepName (const std::string & step, int & outIndex);
    static uint64_t     GetByteCount     (const Partition & partition);

    //  A partition's label in the trees: the name and type its map has, as
    //  "ProDOS_Part (Apple_PRODOS)", the type alone for an empty name, or
    //  "Partition 3" for a layout without labels.
    static std::string  GetPartitionLabel (const Partition & partition);

    //  A partition's volume's label: the Sider table's name for the partition,
    //  the volume's name, "DOS 3.3 volume 254" for a DOS volume, or "Untitled".
    static std::string  GetVolumeLabel (const PartitionEntry & entry);

    //  "Partition 2: GAMES", and with the size, "Partition 2: GAMES (32 MB)".
    //  The text after the colon is the volume's name, the map's name for the
    //  partition, or a DOS volume's number.
    static std::string  GetLabel         (const PartitionEntry & entry, bool withSize);
    static std::string  FormatSize       (uint64_t byteCount);

    static HRESULT  Extract (const std::vector<Byte>  & fileBytes,
                             const std::string        & name,
                             int                        index,
                             std::vector<Byte>        & outPartitionBytes,
                             std::string              & outError);

    //  The CP/M disk parameter block the map has for a partition, empty for a
    //  partition with none.
    static HRESULT  GetCpmParameters (const std::vector<Byte>           & fileBytes,
                                      const std::string                 & name,
                                      int                                 index,
                                      std::optional<CpmDiskParameters>  & outCpm);

    //  The CP/M disk parameter block of a path whose last step is a
    //  partition, empty for any other path and for a partition that isn't
    //  CP/M. Checked for every partition opened. When the image before the
    //  partition is a block image, only the blocks of its map are read.
    static void  DetectCpmPartition (IDiskFileIo & fileIo, const std::string & path, std::optional<CpmDiskParameters> & outCpm);

    //  `partitionBytes` is written over the start of the partition, and may
    //  be shorter than it.
    static HRESULT  Replace (const std::vector<Byte>  & fileBytes,
                             const std::string        & name,
                             int                        index,
                             std::span<const Byte>      partitionBytes,
                             std::vector<Byte>        & outFileBytes,
                             std::string              & outError);

    //  The bytes of a disk image file as the bytes Replace writes over the
    //  partition.
    static HRESULT  ConvertImage (const Partition          & partition,
                                  const std::vector<Byte>  & imageBytes,
                                  const std::string        & imageName,
                                  std::vector<Byte>        & outPartitionBytes,
                                  std::string              & outError);

private:
    static constexpr size_t  kFloppyBytes = 143360;

    static bool     IsBlockFile      (const std::string & name, uint64_t byteCount);
    static HRESULT  GetCpmParameters (IBlockStore & store, const std::string & name, int index, std::optional<CpmDiskParameters> & outCpm);
    static HRESULT  OpenBlocks       (const std::vector<Byte> & fileBytes, const std::string & name, std::vector<Byte> & outBlocks, bool & outIsRaw);

    static HRESULT  FindPartition (IBlockStore        & store,
                                   const std::string  & name,
                                   int                  index,
                                   Partition          & outPartition,
                                   std::string        & outError);

    static std::string  DescribeSizeMismatch (const std::string & leaf, uint64_t imageBytes, const Partition & partition);

    static void         ReadVolumeLabel (IBlockStore & store, PartitionEntry & ioEntry);
    static void         ReadHfsName     (IBlockStore & store, PartitionEntry & ioEntry);
    static void         ReadProDosName  (IBlockStore & store, PartitionEntry & ioEntry);
    static void         ReadPascalName  (IBlockStore & store, PartitionEntry & ioEntry);
    static bool         IsSparse        (const Partition & partition);
    static std::string  GetLeafName     (const std::string & path);

    //  Offsets in a ProDOS key block: the volume directory header, its
    //  storage type and name length in one byte with the name after it, the
    //  bitmap's first block and the volume's blocks. A partition smaller
    //  than s_kMinSparseBlocks is read whole.
    static constexpr size_t    s_kProDosHeader       = 0x04;
    static constexpr Byte      s_kProDosVolumeHeader = 0xF0;
    static constexpr size_t    s_kProDosBitmap       = 0x27;
    static constexpr size_t    s_kProDosTotalBlocks  = 0x29;
    static constexpr uint32_t  s_kBlocksPerBitmap    = 4096;
    static constexpr uint32_t  s_kMinSparseBlocks    = 4096;
};
