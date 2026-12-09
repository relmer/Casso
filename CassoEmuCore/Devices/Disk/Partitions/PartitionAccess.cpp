#include "Pch.h"

#include "Devices/Disk/Partitions/PartitionAccess.h"
#include "Devices/Disk/Archives/ContainerPath.h"
#include "Devices/Disk/Archives/GzipFile.h"
#include "Devices/Disk/FileBlockStore.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Devices/Disk/Containers/ImageContainer.h"
#include "Devices/Disk/MemoryBlockStore.h"
#include "Machines/Apple2/Common/IVolume.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/VolumeImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::List
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PartitionAccess::List (const std::vector<Byte>      & fileBytes,
                               const std::string            & name,
                               PartitionLayoutKind          & outKind,
                               std::vector<PartitionEntry>  & outEntries)
{
    static constexpr size_t  kGzipExtension = 3;



    HRESULT                    hr        = S_OK;
    bool                       isGzip    = GzipFile::IsGzip (fileBytes);
    bool                       isRaw     = false;
    const std::vector<Byte>  * source    = &fileBytes;
    std::string                innerName = name;
    std::vector<Byte>          expanded;
    std::vector<Byte>          blocks;
    std::string                gzipName;
    std::string                error;



    outKind = PartitionLayoutKind::None;
    outEntries.clear();

    if (isGzip)
    {
        hr = GzipFile::Expand (fileBytes, expanded, gzipName, error);
        CHR (hr);

        source = &expanded;

        if (innerName.size() > kGzipExtension)
        {
            innerName.resize (innerName.size() - kGzipExtension);
        }
    }

    hr = OpenBlocks (*source, innerName, blocks, isRaw);
    CHR (hr);

    {
        MemoryBlockStore  store (std::move (blocks));

        hr = ListStore (store, outKind, outEntries);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::ListStore
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PartitionAccess::ListStore (IBlockStore & store, PartitionLayoutKind & outKind, std::vector<PartitionEntry> & outEntries, LabelReads reads)
{
    HRESULT                 hr = S_OK;
    std::vector<Partition>  partitions;



    outKind = PartitionLayoutKind::None;
    outEntries.clear();

    hr = PartitionLayout::Detect (store, outKind, partitions);
    CHR (hr);

    for (const Partition & partition : partitions)
    {
        PartitionEntry  entry;

        entry.partition = partition;
        entry.step      = GetStepName (partition);
        entry.byteCount = GetByteCount (partition);

        //  A Sider's table has each volume's name, so only a ProDOS or Pascal
        //  volume name, which the label adds, is read.
        if (reads == LabelReads::Minimal && !partition.name.empty() && !partition.damaged)
        {
            if (partition.volumeKind == VolumeKind::ProDos && partition.span == PartitionSpan::WholeBlocks && !partition.dosSectors)
            {
                ReadProDosName (store, entry);
            }
            else if (partition.volumeKind == VolumeKind::Pascal && !partition.dosSectors)
            {
                ReadPascalName (store, entry);
            }
        }
        else
        {
            ReadVolumeLabel (store, entry);
        }

        outEntries.push_back (std::move (entry));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::ListCard
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PartitionAccess::ListCard (IBlockStore & store, PartitionLayoutKind & outKind, std::vector<PartitionEntry> & outEntries)
{
    HRESULT                 hr         = S_OK;
    uint32_t                blocks     = store.GetBlockCount();
    bool                    oneVolume  = false;
    std::vector<Partition>  partitions;
    PartitionEntry          entry;



    hr = ListStore (store, outKind, outEntries);
    CHR (hr);

    BAIL_OUT_IF (outKind != PartitionLayoutKind::None || blocks == 0 || blocks > kCffaSliceBlocks, S_OK);

    hr = PartitionLayout::AppendBlockPartition (store, PartitionLayoutKind::Cffa, 0, blocks, "", partitions);
    CHR (hr);

    oneVolume = partitions.back().volumeKind == VolumeKind::ProDos || partitions.back().isHfs;
    BAIL_OUT_IF (!oneVolume, S_OK);

    partitions.back().index = 1;

    entry.partition = partitions.back();
    entry.step      = GetStepName (entry.partition);
    entry.byteCount = GetByteCount (entry.partition);

    ReadVolumeLabel (store, entry);

    outKind = PartitionLayoutKind::Cffa;
    outEntries.push_back (std::move (entry));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::GetStepName
//
////////////////////////////////////////////////////////////////////////////////

std::string PartitionAccess::GetStepName (const Partition & partition)
{
    bool  isSectors = partition.dosSectors || partition.span != PartitionSpan::WholeBlocks;



    return std::format ("#{}.{}", partition.index, isSectors ? "do" : "po");
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::TryParseStepName
//
//  `#`, the partition's number in decimal, and `.po` or `.do` in any case.
//
////////////////////////////////////////////////////////////////////////////////

bool PartitionAccess::TryParseStepName (const std::string & step, int & outIndex)
{
    static constexpr size_t  kExtension = 3;
    static constexpr size_t  kMaxDigits = 4;



    size_t  digits = (step.size() > kExtension + 1) ? step.size() - kExtension - 1 : 0;
    size_t  i      = 0;
    int     index  = 0;
    bool    isPo   = false;
    bool    isDo   = false;



    outIndex = 0;

    if (digits == 0 || digits > kMaxDigits || step[0] != '#')
    {
        return false;
    }

    for (i = 1; i <= digits; i++)
    {
        if (step[i] < '0' || step[i] > '9')
        {
            return false;
        }

        index = index * 10 + (step[i] - '0');
    }

    isPo = _stricmp (step.c_str() + digits + 1, ".po") == 0;
    isDo = _stricmp (step.c_str() + digits + 1, ".do") == 0;

    if (index == 0 || (!isPo && !isDo))
    {
        return false;
    }

    outIndex = index;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::GetByteCount
//
////////////////////////////////////////////////////////////////////////////////

uint64_t PartitionAccess::GetByteCount (const Partition & partition)
{
    uint64_t  unitBytes = (partition.span == PartitionSpan::WholeBlocks) ? IBlockStore::kBlockBytes : IBlockStore::kBlockBytes / 2;



    return (uint64_t) partition.blockCount * unitBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::Extract
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PartitionAccess::Extract (const std::vector<Byte>  & fileBytes,
                                  const std::string        & name,
                                  int                        index,
                                  std::vector<Byte>        & outPartitionBytes,
                                  std::string              & outError)
{
    HRESULT            hr    = S_OK;
    bool               isRaw = false;
    std::vector<Byte>  blocks;
    Partition          partition;



    outPartitionBytes.clear();

    hr = OpenBlocks (fileBytes, name, blocks, isRaw);
    CHRF (hr, outError = std::format ("{} doesn't open as a disk image.", GetLeafName (name)));

    {
        MemoryBlockStore  store (std::move (blocks));

        hr = FindPartition (store, name, index, partition, outError);
        CHR (hr);

        hr = ReadBytes (store, partition, outPartitionBytes);
        CHRF (hr, outError = std::format ("Partition {} of {} couldn't be read.", index, GetLeafName (name)));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::DetectCpmPartition
//
//  For a path that isn't a partition, or whose image can't be read,
//  `outCpm` is empty.
//
////////////////////////////////////////////////////////////////////////////////

void PartitionAccess::DetectCpmPartition (IDiskFileIo & fileIo, const std::string & path, std::optional<CpmDiskParameters> & outCpm)
{
    HRESULT            hr          = S_OK;
    bool               isPartition = false;
    int                index       = 0;
    ContainerPath      parsed;
    ContainerPath      parent;
    std::string        parentPath;
    std::vector<Byte>  parentBytes;
    FileStamp          stamp;
    HRESULT            statHr      = S_OK;



    outCpm.reset();

    BAIL_OUT_IF (!ContainerPath::IsNested (path), S_OK);

    parsed      = ContainerPath::Parse (path);
    isPartition = parsed.steps.size() > 1 && parsed.steps.back().kind == ContainerStep::Kind::Partition &&
                  TryParseStepName (parsed.steps.back().name, index);
    BAIL_OUT_IF (!isPartition, S_OK);

    parent.steps.assign (parsed.steps.begin(), parsed.steps.end() - 1);
    parentPath = parent.ToString();

    statHr = fileIo.Stat (parentPath, stamp);

    if (SUCCEEDED (statHr) && IsBlockFile (parent.steps.back().name, stamp.sizeBytes))
    {
        FileBlockStore  store (fileIo, parentPath, 0, (uint32_t) (stamp.sizeBytes / IBlockStore::kBlockBytes));

        hr = GetCpmParameters (store, parent.steps.back().name, index, outCpm);
        CHR (hr);
    }
    else
    {
        hr = fileIo.ReadAllBytes (parentPath, parentBytes);
        CHR (hr);

        hr = GetCpmParameters (parentBytes, parent.steps.back().name, index, outCpm);
        CHR (hr);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::GetCpmParameters
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PartitionAccess::GetCpmParameters (
    const std::vector<Byte>           & fileBytes,
    const std::string                 & name,
    int                                 index,
    std::optional<CpmDiskParameters>  & outCpm)
{
    HRESULT            hr    = S_OK;
    bool               isRaw = false;
    std::vector<Byte>  blocks;
    Partition          partition;
    std::string        error;



    outCpm.reset();

    hr = OpenBlocks (fileBytes, name, blocks, isRaw);
    CHR (hr);

    {
        MemoryBlockStore  store (std::move (blocks));

        hr = FindPartition (store, name, index, partition, error);
        CHR (hr);
    }

    outCpm = partition.cpm;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::GetCpmParameters
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PartitionAccess::GetCpmParameters (
    IBlockStore                       & store,
    const std::string                 & name,
    int                                 index,
    std::optional<CpmDiskParameters>  & outCpm)
{
    HRESULT      hr = S_OK;
    Partition    partition;
    std::string  error;



    outCpm.reset();

    hr = FindPartition (store, name, index, partition, error);
    CHR (hr);

    outCpm = partition.cpm;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::IsBlockFile
//
////////////////////////////////////////////////////////////////////////////////

bool PartitionAccess::IsBlockFile (const std::string & name, uint64_t byteCount)
{
    return ImageContainer::GetKind (name, (size_t) byteCount) == ImageContainerKind::Blocks && byteCount > kFloppyBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::Replace
//
//  A file loaded as a disk image is saved through VolumeImage, in the form
//  it was loaded from. The bytes after the last whole block of a block image
//  are written back as they were.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PartitionAccess::Replace (const std::vector<Byte>  & fileBytes,
                                  const std::string        & name,
                                  int                        index,
                                  std::span<const Byte>      partitionBytes,
                                  std::vector<Byte>        & outFileBytes,
                                  std::string              & outError)
{
    HRESULT            hr    = S_OK;
    bool               isRaw = false;
    bool               fits  = false;
    std::vector<Byte>  blocks;
    std::vector<Byte>  current;
    std::vector<Byte>  sectors;
    Partition          partition;
    std::string        leaf  = GetLeafName (name);
    std::string        reason;



    outFileBytes.clear();

    hr = OpenBlocks (fileBytes, name, blocks, isRaw);
    CHRF (hr, outError = std::format ("{} doesn't open as a disk image.", leaf));

    {
        MemoryBlockStore  store (std::move (blocks));

        hr = FindPartition (store, name, index, partition, outError);
        CHR (hr);

        fits = partitionBytes.size() <= GetByteCount (partition);
        CBRFEx (fits, HRESULT_FROM_WIN32 (ERROR_BAD_LENGTH), outError = std::format ("The image is larger than partition {} of {}.", index, leaf));

        hr = ReadBytes (store, partition, current);
        CHRF (hr, outError = std::format ("Partition {} of {} couldn't be read.", index, leaf));

        std::copy (partitionBytes.begin(), partitionBytes.end(), current.begin());

        hr = WriteBytes (store, partition, current);
        CHRF (hr, outError = std::format ("Partition {} of {} couldn't be written.", index, leaf));

        if (isRaw)
        {
            outFileBytes = store.GetBytes();
            outFileBytes.insert (outFileBytes.end(), fileBytes.begin() + (ptrdiff_t) outFileBytes.size(), fileBytes.end());
        }
        else
        {
            if (store.GetBytes().size() == kFloppyBytes)
            {
                VolumeImage::ProDosFileToDosLogical (store.GetBytes(), sectors);
            }
            else
            {
                sectors = store.GetBytes();
            }

            hr = VolumeImage::Save (fileBytes, name, sectors, outFileBytes, reason);
            CHRF (hr, outError = reason);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::ConvertImage
//
//  A 5.25" image is loaded in DOS logical order, which is the order of a DOS
//  partition's bytes. For a partition of blocks it is put in block order.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PartitionAccess::ConvertImage (const Partition          & partition,
                                       const std::vector<Byte>  & imageBytes,
                                       const std::string        & imageName,
                                       std::vector<Byte>        & outPartitionBytes,
                                       std::string              & outError)
{
    HRESULT             hr        = S_OK;
    bool                isSectors = partition.dosSectors || partition.span != PartitionSpan::WholeBlocks;
    bool                fits      = false;
    bool                sameSize  = false;
    std::vector<Byte>   sectors;
    SectorDecodeReport  report;
    std::string         leaf      = GetLeafName (imageName);



    outPartitionBytes.clear();

    hr = VolumeImage::Load (imageBytes, imageName, sectors, report);
    CHRF (hr, outError = std::format ("{} doesn't open as a disk image.", leaf));

    //  A Sider partition is replaced only by an image of its size.
    sameSize = partition.layout != PartitionLayoutKind::Sider || sectors.size() == GetByteCount (partition);
    CBRFEx (sameSize, HRESULT_FROM_WIN32 (ERROR_BAD_LENGTH), outError = DescribeSizeMismatch (leaf, sectors.size(), partition));

    fits = sectors.size() <= GetByteCount (partition);
    CBRFEx (fits, HRESULT_FROM_WIN32 (ERROR_BAD_LENGTH), outError = std::format ("{} is larger than partition {}.", leaf, partition.index));

    if (!isSectors && sectors.size() == kFloppyBytes)
    {
        VolumeImage::DosLogicalToProDosFile (sectors, outPartitionBytes);
    }
    else
    {
        outPartitionBytes = std::move (sectors);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::DescribeSizeMismatch
//
//  The image's size and the partition's, with the byte counts after them
//  when both round to the same text.
//
////////////////////////////////////////////////////////////////////////////////

std::string PartitionAccess::DescribeSizeMismatch (const std::string & leaf, uint64_t imageBytes, const Partition & partition)
{
    uint64_t     partitionBytes = GetByteCount (partition);
    std::string  imageSize      = FormatSize (imageBytes);
    std::string  partitionSize  = FormatSize (partitionBytes);



    if (imageSize == partitionSize)
    {
        imageSize     += std::format (" ({} bytes)", imageBytes);
        partitionSize += std::format (" ({} bytes)", partitionBytes);
    }

    return std::format ("{} is {} and partition {} is {}. The disk image size must match the partition size.",
                        leaf,
                        imageSize,
                        partition.index,
                        partitionSize);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::OpenBlocks
//
//  A card image can be larger than any volume, so a block image larger than
//  a 5.25" disk isn't loaded as a volume: its bytes are the blocks.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PartitionAccess::OpenBlocks (const std::vector<Byte> & fileBytes, const std::string & name, std::vector<Byte> & outBlocks, bool & outIsRaw)
{
    HRESULT             hr          = S_OK;
    ImageContainerKind  container   = ImageContainer::GetKind (name, fileBytes.size());
    size_t              wholeBlocks = fileBytes.size() / IBlockStore::kBlockBytes;
    std::vector<Byte>   sectors;
    SectorDecodeReport  report;



    outBlocks.clear();
    outIsRaw = IsBlockFile (name, fileBytes.size());

    if (outIsRaw)
    {
        outBlocks.assign (fileBytes.begin(), fileBytes.begin() + (ptrdiff_t) (wholeBlocks * IBlockStore::kBlockBytes));
    }
    else
    {
        hr = VolumeImage::Load (fileBytes, name, sectors, report);
        CHR (hr);

        if (sectors.size() == kFloppyBytes)
        {
            VolumeImage::DosLogicalToProDosFile (sectors, outBlocks);
        }
        else
        {
            outBlocks = std::move (sectors);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::FindPartition
//
//  A partition the map has ending past the end of the store is not opened.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PartitionAccess::FindPartition (IBlockStore        & store,
                                        const std::string  & name,
                                        int                  index,
                                        Partition          & outPartition,
                                        std::string        & outError)
{
    HRESULT                 hr     = S_OK;
    bool                    found  = false;
    PartitionLayoutKind     kind   = PartitionLayoutKind::None;
    std::vector<Partition>  partitions;
    std::string             leaf   = GetLeafName (name);



    outPartition = {};

    hr = PartitionLayout::Detect (store, kind, partitions);
    CHRF (hr, outError = std::format ("The partitions of {} couldn't be read.", leaf));

    for (const Partition & partition : partitions)
    {
        if (!found && partition.index == index)
        {
            found        = true;
            outPartition = partition;
        }
    }

    CBRFEx (found, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), outError = std::format ("{} has no partition {}.", leaf, index));
    CBRFEx (!outPartition.damaged, HRESULT_FROM_WIN32 (ERROR_FILE_CORRUPT), outError = std::format ("Partition {} ends past the end of {}.", index, leaf));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::ReadBytes
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PartitionAccess::ReadBytes (IBlockStore & store, const Partition & partition, std::vector<Byte> & outBytes)
{
    HRESULT  hr = S_OK;



    if (partition.span == PartitionSpan::WholeBlocks)
    {
        hr = PartitionLayout::ReadBlocks (store, partition.firstBlock, partition.blockCount, outBytes);
        CHR (hr);
    }
    else
    {
        hr = PartitionLayout::ReadPartition (store, partition, outBytes);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::IsSparse
//
////////////////////////////////////////////////////////////////////////////////

bool PartitionAccess::IsSparse (const Partition & partition)
{
    return partition.volumeKind == VolumeKind::ProDos && partition.span == PartitionSpan::WholeBlocks &&
           !partition.dosSectors && !partition.damaged && partition.blockCount >= s_kMinSparseBlocks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::FindUsedRuns
//
//  The volume directory header's bitmap pointer and total blocks, then each
//  bitmap block, where a set bit is a free block.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PartitionAccess::FindUsedRuns (const BlockReader & read, uint32_t blockCount, std::vector<BlockRun> & outRuns, bool & outFound)
{
    HRESULT            hr          = S_OK;
    std::vector<Byte>  block (IBlockStore::kBlockBytes);
    uint32_t           bitmap      = 0;
    uint32_t           total       = 0;
    uint32_t           bitmapCount = 0;
    uint32_t           runStart    = 0;
    bool               inRun       = false;



    outRuns.clear();
    outFound = false;

    BAIL_OUT_IF (blockCount <= (uint32_t) ProDosSkeleton::kDirKeyBlock, S_OK);

    hr = read ((uint32_t) ProDosSkeleton::kDirKeyBlock, block);
    CHR (hr);

    BAIL_OUT_IF ((block[s_kProDosHeader] & 0xF0) != s_kProDosVolumeHeader, S_OK);

    bitmap      = (uint32_t) block[s_kProDosBitmap]      | ((uint32_t) block[s_kProDosBitmap + 1] << 8);
    total       = (uint32_t) block[s_kProDosTotalBlocks] | ((uint32_t) block[s_kProDosTotalBlocks + 1] << 8);
    bitmapCount = (total + s_kBlocksPerBitmap - 1) / s_kBlocksPerBitmap;

    BAIL_OUT_IF (total == 0 || total > blockCount || bitmap < 3 || bitmap + bitmapCount > total, S_OK);

    for (uint32_t index = 0; index < bitmapCount; index++)
    {
        hr = read (bitmap + index, block);
        CHR (hr);

        for (uint32_t bit = 0; bit < s_kBlocksPerBitmap && index * s_kBlocksPerBitmap + bit < total; bit++)
        {
            uint32_t  number = index * s_kBlocksPerBitmap + bit;
            bool      isUsed = (block[bit / 8] & (0x80 >> (bit % 8))) == 0;

            if (isUsed && !inRun)
            {
                runStart = number;
                inRun    = true;
            }
            else if (!isUsed && inRun)
            {
                outRuns.emplace_back (runStart, number - runStart);
                inRun = false;
            }
        }
    }

    if (inRun)
    {
        outRuns.emplace_back (runStart, total - runStart);
    }

    outFound = true;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::ReadUsedBytes
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PartitionAccess::ReadUsedBytes (IBlockStore & store, const Partition & partition, std::vector<Byte> & outBytes)
{
    HRESULT                hr    = S_OK;
    bool                   found = false;
    std::vector<BlockRun>  runs;



    if (!IsSparse (partition))
    {
        return ReadBytes (store, partition, outBytes);
    }

    hr = FindUsedRuns ([&store, &partition] (uint32_t block, std::span<Byte> outBlock) { return store.ReadBlocks (partition.firstBlock + block, 1, outBlock); },
                       partition.blockCount, runs, found);
    CHR (hr);

    if (!found)
    {
        return ReadBytes (store, partition, outBytes);
    }

    outBytes.assign ((size_t) partition.blockCount * IBlockStore::kBlockBytes, 0);

    for (const BlockRun & run : runs)
    {
        hr = store.ReadBlocks (partition.firstBlock + run.first, run.second,
                               std::span<Byte> (outBytes).subspan ((size_t) run.first * IBlockStore::kBlockBytes, (size_t) run.second * IBlockStore::kBlockBytes));
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::WriteUsedBytes
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PartitionAccess::WriteUsedBytes (IBlockStore & store, const Partition & partition, const std::vector<Byte> & bytes)
{
    HRESULT                hr    = S_OK;
    bool                   found = false;
    bool                   whole = bytes.size() == (size_t) partition.blockCount * IBlockStore::kBlockBytes;
    std::vector<BlockRun>  runs;



    if (!IsSparse (partition) || !whole)
    {
        return WriteBytes (store, partition, bytes);
    }

    hr = FindUsedRuns ([&bytes] (uint32_t block, std::span<Byte> outBlock)
                       {
                           std::copy_n (bytes.begin() + (ptrdiff_t) block * IBlockStore::kBlockBytes, IBlockStore::kBlockBytes, outBlock.begin());
                           return S_OK;
                       },
                       partition.blockCount, runs, found);
    CHR (hr);

    if (!found)
    {
        return WriteBytes (store, partition, bytes);
    }

    for (const BlockRun & run : runs)
    {
        hr = store.WriteBlocks (partition.firstBlock + run.first,
                                std::span<const Byte> (bytes).subspan ((size_t) run.first * IBlockStore::kBlockBytes, (size_t) run.second * IBlockStore::kBlockBytes));
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::WriteBytes
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PartitionAccess::WriteBytes (IBlockStore & store, const Partition & partition, const std::vector<Byte> & bytes)
{
    HRESULT  hr = S_OK;



    if (partition.span == PartitionSpan::WholeBlocks)
    {
        hr = store.WriteBlocks (partition.firstBlock, bytes);
        CHR (hr);
    }
    else
    {
        hr = PartitionLayout::WritePartition (store, partition, bytes);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::ReadVolumeLabel
//
//  The volume name or number of a partition with a file system Casso reads.
//  A volume that fails to list has neither.
//
////////////////////////////////////////////////////////////////////////////////

void PartitionAccess::ReadVolumeLabel (IBlockStore & store, PartitionEntry & ioEntry)
{
    HRESULT                   hr       = S_OK;
    bool                      readable = !ioEntry.partition.damaged && (ioEntry.partition.volumeKind != VolumeKind::Unknown || ioEntry.partition.isHfs);
    std::vector<Byte>         sectors;
    std::unique_ptr<IVolume>  volume;
    VolumeListing             listing;



    BAIL_OUT_IF (!readable, S_OK);

    //  A ProDOS volume's name is in its key block, which is read alone, as a
    //  whole partition on a card is 32 MB or more.
    if (ioEntry.partition.volumeKind == VolumeKind::ProDos &&
        ioEntry.partition.span == PartitionSpan::WholeBlocks && !ioEntry.partition.dosSectors)
    {
        ReadProDosName (store, ioEntry);
        BAIL_OUT_IF (true, S_OK);
    }

    //  An HFS volume's name is in its master directory block.
    if (ioEntry.partition.isHfs)
    {
        ReadHfsName (store, ioEntry);
        BAIL_OUT_IF (true, S_OK);
    }

    hr = PartitionLayout::ReadPartition (store, ioEntry.partition, sectors);
    CHR (hr);

    volume = VolumeImage::CreatePartitionVolume (ioEntry.partition.volumeKind, sectors, ioEntry.partition.cpm);
    BAIL_OUT_IF (volume == nullptr, S_OK);

    hr = volume->Enumerate (listing);
    CHR (hr);

    if (listing.hasVolumeName)
    {
        ioEntry.volumeName = listing.volumeName;
    }

    ioEntry.hasVolumeNumber = listing.hasVolumeNumber;
    ioEntry.volumeNumber    = listing.volumeNumber;

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::ReadHfsName
//
//  The volume name in the master directory block, block 2: a length byte,
//  then up to 27 characters.
//
////////////////////////////////////////////////////////////////////////////////

void PartitionAccess::ReadHfsName (IBlockStore & store, PartitionEntry & ioEntry)
{
    static constexpr uint32_t  kMasterBlock   = 2;
    static constexpr size_t    kNameAt        = 0x24;
    static constexpr size_t    kMostNameBytes = 27;



    HRESULT            hr     = S_OK;
    std::vector<Byte>  block (IBlockStore::kBlockBytes);
    size_t             length = 0;



    BAIL_OUT_IF (ioEntry.partition.blockCount <= kMasterBlock, S_OK);

    hr = store.ReadBlocks (ioEntry.partition.firstBlock + kMasterBlock, 1, block);
    CHR (hr);

    length = std::min<size_t> (block[kNameAt], kMostNameBytes);
    ioEntry.volumeName.assign ((const char *) &block[kNameAt + 1], length);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::ReadPascalName
//
//  A Pascal volume's name is in its directory's first entry, at block 2: the
//  first blocks of the partition are read, not the whole volume.
//
////////////////////////////////////////////////////////////////////////////////

void PartitionAccess::ReadPascalName (IBlockStore & store, PartitionEntry & ioEntry)
{
    static constexpr size_t  kDirectoryOffset = 2 * IBlockStore::kBlockBytes;
    static constexpr size_t  kNameLength      = 6;
    static constexpr size_t  kName            = 7;
    static constexpr size_t  kNameMax         = 7;



    HRESULT            hr        = S_OK;
    Partition          start     = ioEntry.partition;
    bool               halves    = start.span != PartitionSpan::WholeBlocks;
    size_t             unitBytes = halves ? IBlockStore::kBlockBytes / 2 : IBlockStore::kBlockBytes;
    std::vector<Byte>  sectors;
    size_t             length    = 0;



    start.blockCount = std::min (start.blockCount, (uint32_t) ((kDirectoryOffset + kName + kNameMax + unitBytes - 1) / unitBytes));

    hr = PartitionLayout::ReadPartition (store, start, sectors);
    CHR (hr);
    BAIL_OUT_IF (sectors.size() < kDirectoryOffset + kName + kNameMax, S_OK);

    length = sectors[kDirectoryOffset + kNameLength];
    BAIL_OUT_IF (length == 0 || length > kNameMax, S_OK);

    ioEntry.volumeName.assign ((const char *) &sectors[kDirectoryOffset + kName], length);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::ReadProDosName
//
//  The volume directory header, the first entry of the key block.
//
////////////////////////////////////////////////////////////////////////////////

void PartitionAccess::ReadProDosName (IBlockStore & store, PartitionEntry & ioEntry)
{
    HRESULT            hr         = S_OK;
    std::vector<Byte>  block (IBlockStore::kBlockBytes);
    Byte               headerType = 0;
    size_t             nameLength = 0;



    BAIL_OUT_IF (ioEntry.partition.blockCount <= (uint32_t) ProDosSkeleton::kDirKeyBlock, S_OK);

    hr = store.ReadBlocks (ioEntry.partition.firstBlock + (uint32_t) ProDosSkeleton::kDirKeyBlock, 1, block);
    CHR (hr);

    headerType = block[s_kProDosHeader];
    nameLength = (size_t) (headerType & 0x0F);

    BAIL_OUT_IF ((headerType & 0xF0) != s_kProDosVolumeHeader, S_OK);

    ioEntry.volumeName.assign ((const char *) &block[s_kProDosHeader + 1], nameLength);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::GetLabel
//
////////////////////////////////////////////////////////////////////////////////

std::string PartitionAccess::GetLabel (const PartitionEntry & entry, bool withSize)
{
    std::string  label  = std::format ("Partition {}", entry.partition.index);
    std::string  volume = entry.volumeName.empty() ? entry.partition.name : entry.volumeName;



    if (volume.empty() && entry.hasVolumeNumber)
    {
        volume = std::format ("volume {}", entry.volumeNumber);
    }

    if (!volume.empty())
    {
        label += ": " + volume;
    }

    if (withSize)
    {
        label += " (" + FormatSize (entry.byteCount) + ")";
    }

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::GetPartitionLabel
//
////////////////////////////////////////////////////////////////////////////////

std::string PartitionAccess::GetPartitionLabel (const Partition & partition)
{
    if (!partition.name.empty() && !partition.type.empty())
    {
        return partition.name + " (" + partition.type + ")";
    }

    if (!partition.type.empty())
    {
        return partition.type;
    }

    return std::format ("Partition {}", partition.index);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::GetVolumeLabel
//
////////////////////////////////////////////////////////////////////////////////

std::string PartitionAccess::GetVolumeLabel (const PartitionEntry & entry)
{
    //  A Sider's table has a name for every volume, such as "Volume 3" or "A:".
    if (entry.partition.layout == PartitionLayoutKind::Sider && !entry.partition.name.empty())
    {
        return entry.partition.name;
    }

    if (!entry.volumeName.empty())
    {
        return entry.volumeName;
    }

    if (entry.hasVolumeNumber)
    {
        return std::format ("DOS 3.3 volume {}", entry.volumeNumber);
    }

    return "Untitled";
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::FormatSize
//
//  Kilobytes below a megabyte, and megabytes to one decimal place above it,
//  with a zero decimal left off.
//
////////////////////////////////////////////////////////////////////////////////

std::string PartitionAccess::FormatSize (uint64_t byteCount)
{
    static constexpr uint64_t  kKilobyte = 1024;
    static constexpr uint64_t  kMegabyte = 1024 * 1024;



    uint64_t  tenths = (byteCount * 10 + kMegabyte / 2) / kMegabyte;



    if (byteCount < kMegabyte)
    {
        return std::format ("{} KB", (byteCount + kKilobyte - 1) / kKilobyte);
    }

    if (tenths % 10 == 0)
    {
        return std::format ("{} MB", tenths / 10);
    }

    return std::format ("{}.{} MB", tenths / 10, tenths % 10);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PartitionAccess::GetLeafName
//
//  The part of a path after its last separator, '/' or '\\'.
//
////////////////////////////////////////////////////////////////////////////////

std::string PartitionAccess::GetLeafName (const std::string & path)
{
    size_t  slash = path.find_last_of ("/\\");



    return (slash == std::string::npos) ? path : path.substr (slash + 1);
}
