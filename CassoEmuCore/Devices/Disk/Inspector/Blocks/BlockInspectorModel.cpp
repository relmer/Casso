#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Devices/Disk/Inspector/Blocks/ApplePartitionMap.h"
#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Devices/Disk/BlockVolumeOpener.h"
#include "Devices/Disk/Containers/TwoImgContainer.h"
#include "Devices/Disk/Inspector/Blocks/BlockMapBuilder.h"
#include "Devices/Disk/Inspector/Blocks/BlockRepair.h"
#include "Devices/Disk/Inspector/Blocks/CpmBlockLayout.h"
#include "Devices/Disk/Inspector/Blocks/Dos33SectorLayout.h"
#include "Devices/Disk/Partitions/PartitionAccess.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::BlockInspectorModel
//
////////////////////////////////////////////////////////////////////////////////

BlockInspectorModel::BlockInspectorModel()  = default;
BlockInspectorModel::~BlockInspectorModel() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::Open
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockInspectorModel::Open (std::unique_ptr<BlockImageFile> file)
{
    HRESULT  hr     = S_OK;
    bool     isFile = file != nullptr;



    CBRAEx (isFile, E_INVALIDARG);

    m_file = std::move (file);

    m_history.Clear();
    m_edits     = BlockEditBuffer();
    m_applied.clear();
    m_appliedAt = 0;
    ClearHighlight();
    ClearCache();

    //  Saved maps are read only at open. An edit can change the map without
    //  changing the key blocks.
    m_isOpening = true;
    hr          = BuildVolumes();
    m_isOpening = false;
    CHR (hr);

    m_headerFields.clear();

    if (!m_file->GetHeader().empty())
    {
        m_file->AnnotateHeader (m_headerFields);
    }

    m_block = 0;
    m_history.Record (m_block);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::ClearCache
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::ClearCache()
{
    m_stored.clear();
    m_storedOther.clear();
    m_tags.clear();
    m_untagged.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::LoadBlock
//
//  A block that can't be read is cached as zeros, as ReadStoredBlock returns
//  it, so it is drawn as zeros rather than read again.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::LoadBlock (uint32_t block)
{
    Block    bytes = {};
    Tags     tags  = {};
    HRESULT  hr    = S_OK;



    if (m_file == nullptr || block >= GetBlockCount())
    {
        return;
    }

    hr = ReadStoredBlock (block, bytes);

    if (FAILED (hr))
    {
        m_stored[block] = bytes;
    }

    if (!m_tags.contains (block) && !m_untagged.contains (block))
    {
        if (m_file->TryReadTags (block, tags))
        {
            m_tags[block] = tags;
        }
        else
        {
            m_untagged.insert (block);
        }
    }

    if (IsComparing())
    {
        hr = ReadOtherBlock (block, bytes);

        if (FAILED (hr))
        {
            m_storedOther[block] = bytes;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::GetFileBlockList
//
//  A file's blocks in the order of its bytes. Making the list reads the
//  volume's whole map, so the last one made is returned again for the same
//  file and map.
//
////////////////////////////////////////////////////////////////////////////////

const FileBlockList & BlockInspectorModel::GetFileBlockList (int volume, int file) const
{
    if (volume != m_fileListVolume || file != m_fileListFile || m_generation != m_fileListGeneration)
    {
        m_fileList           = FileBlockList::Make (GetVolumeMap (volume), file);
        m_fileListVolume     = volume;
        m_fileListFile       = file;
        m_fileListGeneration = m_generation;
    }

    return m_fileList;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::LoadBlocksAround
//
//  A block, the run of blocks read with it, and the runs before and after.
//  A scroll through the hex view then reaches blocks already loaded, and a
//  job is queued once for many rows rather than once for each.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::LoadBlocksAround (uint32_t block)
{
    uint32_t  run   = block - block % kReadAheadBlocks;
    uint32_t  first = run >= kReadAheadBlocks ? run - kReadAheadBlocks : 0;
    uint32_t  end   = (uint32_t) std::min<uint64_t> ((uint64_t) run + 2 * kReadAheadBlocks, GetBlockCount());



    //  The block asked for is loaded first, so it is read even where a
    //  block near it can't be.
    LoadBlock (block);

    for (uint32_t at = first; at < end; at++)
    {
        if (!IsLoaded (at))
        {
            LoadBlock (at);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::IsLoaded
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorModel::IsLoaded (uint32_t block) const
{
    bool  isStored = m_stored.contains (block);
    bool  isTagged = m_tags.contains (block) || m_untagged.contains (block);
    bool  isOther  = !IsComparing() || m_storedOther.contains (block);



    return isStored && isTagged && isOther;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::TryGetTags
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorModel::TryGetTags (uint32_t block, Tags & outTags) const
{
    auto  found = m_tags.find (block);



    if (found == m_tags.end())
    {
        return false;
    }

    outTags = found->second;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::GetBlockCount
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BlockInspectorModel::GetBlockCount() const
{
    return m_file != nullptr ? m_file->GetBlockCount() : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::BuildVolumes
//
//  An Apple Partition Map first, with DOS Master's volumes inside its
//  ProDOS partitions, then the layouts PartitionAccess reads and the volume
//  they are inside, and with neither the image as one volume.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockInspectorModel::BuildVolumes()
{
    HRESULT  hr = S_OK;



    m_volumes.clear();
    m_bands.clear();
    m_mapBlocks = 0;
    m_generation++;

    if (m_mapProgress)
    {
        m_partialRoles.assign  (GetBlockCount(), SectorRole::Free);
        m_partialOwners.assign (GetBlockCount(), -1);
    }

    AddPartitionMap();

    for (size_t i = 0, count = m_volumes.size(); i < count; i++)
    {
        AddNestedPartitions (i);
    }

    if (m_bands.empty())
    {
        AddPartitions();

        if (!m_bands.empty())
        {
            AddContainingVolume();
        }
    }

    if (m_bands.empty())
    {
        AddVolume (0, GetBlockCount(), L"");

        if (m_volumes.empty())
        {
            hr = E_OUTOFMEMORY;
        }
    }

    //  A CP/M partition opened from its drive's image is mapped by the
    //  partition table's disk parameter block.
    if (m_bands.empty() && m_volumes.size() == 1 && m_volumes[0]->map.fileSystem == BlockFileSystem::None && m_file->GetCpm().has_value())
    {
        AddCpmVolume (0, GetBlockCount(), *m_file->GetCpm());

        if (m_volumes.size() == 2)
        {
            m_volumes.erase (m_volumes.begin());
        }
    }

    //  An image that is one DOS 3.3 volume of 256-byte sectors in track
    //  and sector order, such as a partition of a Sider drive, is mapped by
    //  its VTOC when no block file system is found.
    if (m_bands.empty() && m_volumes.size() == 1 && m_volumes[0]->map.fileSystem == BlockFileSystem::None)
    {
        Partition  whole;

        //  A 140K image of blocks may have its sectors in ProDOS order, as a
        //  .po disk does, or in track and sector order, as a Sider volume
        //  does. The order in which the walk finds a sound volume is used.
        whole.blockCount = GetBlockCount();
        whole.dosSectors = true;
        AddSectorVolume (whole);

        if (m_volumes.size() == 2 && BlockRepair::GetVerdict (m_volumes[1]->map) != FileSystemVerdict::Ok)
        {
            std::unique_ptr<Volume>  linear = std::move (m_volumes[1]);

            m_volumes.pop_back();
            whole.dosSectors = false;
            AddSectorVolume (whole);

            if (m_volumes.size() == 1)
            {
                m_volumes.push_back (std::move (linear));
            }
            else if (BlockRepair::GetVerdict (m_volumes[1]->map) != FileSystemVerdict::Ok)
            {
                m_volumes[1] = std::move (linear);
            }
        }

        if (m_volumes.size() == 2)
        {
            m_volumes.erase (m_volumes.begin());
        }
    }

    if (HasNoFileSystem())
    {
        BlockMapBuilder::MarkContents (*m_volumes[0]->store, m_volumes[0]->map);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::AddVolume
//
//  A volume over a run of blocks, added when its file system is found or
//  when it is the whole image. A band's label is set when it is a partition.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::AddVolume (uint32_t first, uint32_t count, const std::wstring & label)
{
    std::unique_ptr<Volume>  volume  = std::make_unique<Volume>();
    bool                     isWhole = label.empty();
    bool                     hasKey  = false;
    bool                     isFound = false;
    std::vector<Byte>        keyBlocks;
    BlockMapSummary          summary;



    volume->first = first;
    volume->count = count;
    volume->store = std::make_unique<OffsetBlockStore> (m_file->GetStore(), first, count);
    volume->image = std::make_unique<BlockImage> (*volume->store);

    //  A volume whose key blocks match a saved map's isn't walked again.
    hasKey = m_mapCache != nullptr && BlockVolumeOpener::TryReadStoreKeyBlocks (*volume->store, keyBlocks);

    if (hasKey && m_isOpening && m_isSummaryOnly)
    {
        volume->summary = std::make_unique<BlockMapSummary>();

        if (m_mapCache->FindSummary (keyBlocks, *volume->summary))
        {
            volume->map.fileSystem = volume->summary->fileSystem;
            volume->map.volumeName = volume->summary->volumeName;
        }
        else
        {
            volume->summary.reset();
        }
    }

    if (volume->summary != nullptr)
    {
        isFound = true;
    }
    else if (hasKey && m_isOpening && m_mapCache->FindMap (keyBlocks, volume->map))
    {
        isFound = true;

        //  A map saved before its summary was has the summary saved now.
        if (m_isSummaryOnly)
        {
            BlockMapSummary::Summarize (volume->map, summary);
            m_mapCache->StoreSummary (keyBlocks, summary);
        }
    }

    if (!isFound)
    {
        BlockMapProgress  progress;

        if (m_mapProgress)
        {
            progress = [this, first, number = (int) m_volumes.size()] (const BlockMap & map) { ReportMapProgress (first, number, map); };
        }

        BlockMapBuilder::Build (*volume->image, volume->map, progress);

        if (hasKey)
        {
            m_mapCache->StoreMap (keyBlocks, volume->map);
        }
    }

    if (volume->map.fileSystem == BlockFileSystem::None && !isWhole)
    {
        return;
    }

    if (!m_bands.empty() && !isWhole)
    {
        m_bands.back().volume = (int) m_volumes.size();
    }

    m_volumes.push_back (std::move (volume));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::ReportMapProgress
//
//  A volume's map so far, copied into every block's role and file at the
//  volume's place in the image, with its file keyed as GetOwnerKey keys it.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::ReportMapProgress (uint32_t first, int volume, const BlockMap & map)
{
    uint32_t  count = std::min<uint32_t> (map.GetBlockCount(), (uint32_t) m_partialRoles.size() - std::min<uint32_t> (first, (uint32_t) m_partialRoles.size()));



    for (uint32_t i = 0; i < count; i++)
    {
        const BlockMapEntry &  entry = map.blocks[i];

        m_partialRoles[first + i]  = entry.role;
        m_partialOwners[first + i] = (!entry.owners.empty() && entry.owners[0] >= 0) ? (((int64_t) volume << 32) | (uint32_t) entry.owners[0]) : -1;
    }

    m_mapProgress (m_partialRoles, m_partialOwners);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::AddSectorVolume
//
//  A DOS volume of 32 sectors a track, as an 800K disk's are, or of 16, as
//  DOS Master's are, by its VTOC.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::AddSectorVolume (const Partition & partition)
{
    static constexpr int  kTrackSizes[] = { 32, 16 };



    HRESULT                  hr      = S_OK;
    vector<Byte>             sectors;
    std::unique_ptr<Volume>  volume  = std::make_unique<Volume>();
    int                      tracks  = 0;
    int                      spt     = 0;
    bool                     isFound = false;



    hr = PartitionLayout::ReadPartition (m_file->GetStore(), partition, sectors);

    if (FAILED (hr))
    {
        return;
    }

    for (int size : kTrackSizes)
    {
        isFound = isFound || Dos33SectorLayout::TryReadGeometry (sectors, size, tracks, spt);
    }

    if (!isFound)
    {
        return;
    }

    volume->first           = partition.firstBlock;
    volume->count           = partition.blockCount;
    volume->isSectors       = true;
    volume->half            = partition.span == PartitionSpan::FirstHalves ? 0 : partition.span == PartitionSpan::SecondHalves ? 1 : -1;
    volume->sectorsPerTrack = spt;
    volume->number          = partition.index;

    Dos33SectorLayout::Walk (sectors, tracks, spt, volume->map);

    if (!m_bands.empty())
    {
        m_bands.back().volume = (int) m_volumes.size();
    }

    m_volumes.push_back (std::move (volume));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::AddCpmVolume
//
//  A CP/M volume over a run of blocks, by its disk parameter block. A volume
//  whose blocks don't fit the parameter block isn't added.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::AddCpmVolume (uint32_t first, uint32_t count, const CpmDiskParameters & dpb)
{
    std::unique_ptr<Volume>  volume = std::make_unique<Volume>();



    if (!CpmBlockLayout::IsWalkable (dpb, (uint64_t) count * CpmBlockLayout::kBlockBytes))
    {
        return;
    }

    volume->first = first;
    volume->count = count;
    volume->store = std::make_unique<OffsetBlockStore> (m_file->GetStore(), first, count);
    volume->image = std::make_unique<BlockImage> (*volume->store);

    CpmBlockLayout::Walk (*volume->image, dpb, volume->map);

    if (!m_bands.empty())
    {
        m_bands.back().volume = (int) m_volumes.size();
    }

    m_volumes.push_back (std::move (volume));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::AddPartitionMap
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::AddPartitionMap()
{
    vector<ApplePartitionMap::Entry>  entries;
    BlockBand                         band;



    if (!ApplePartitionMap::TryRead (m_file->GetStore(), entries))
    {
        return;
    }

    for (const ApplePartitionMap::Entry & entry : entries)
    {
        m_mapBlocks = std::max (m_mapBlocks, entry.mapBlock + 1);
    }

    m_bands.push_back ({ 0, 1, L"Driver descriptor", true, -1 });
    m_bands.push_back ({ 1, m_mapBlocks - 1, L"Partition map", true, -1 });

    for (const ApplePartitionMap::Entry & entry : entries)
    {
        if (entry.type == L"Apple_partition_map" || entry.blockCount == 0)
        {
            continue;
        }

        band       = BlockBand();
        band.first = entry.firstBlock;
        band.count = entry.blockCount;
        band.label = (entry.name.empty() ? entry.type : entry.name) + L" (" + entry.type + L")";

        m_bands.push_back (band);

        if (entry.type != L"Apple_Free")
        {
            AddVolume (entry.firstBlock, entry.blockCount, band.label);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::AddPartitions
//
//  CFFA slices, MicroDrive and FocusDrive partitions, DOS Master's DOS
//  volumes, and the DOS volumes of an 800K UniDOS, AmDOS or OzDOS disk.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::AddPartitions()
{
    HRESULT                 hr      = S_OK;
    PartitionLayoutKind     kind    = PartitionLayoutKind::None;
    vector<PartitionEntry>  entries;
    BlockBand               band;



    hr = PartitionAccess::ListStore (m_file->GetStore(), kind, entries);

    if (FAILED (hr) || kind == PartitionLayoutKind::None)
    {
        return;
    }

    for (const PartitionEntry & entry : entries)
    {
        band       = BlockBand();
        band.first = entry.partition.firstBlock;
        band.count = entry.partition.blockCount;
        band.label = TextEncoding::NarrowToWide (PartitionAccess::GetPartitionLabel (entry.partition));

        m_bands.push_back (band);

        if (entry.partition.cpm.has_value())
        {
            AddCpmVolume (band.first, band.count, *entry.partition.cpm);
        }
        else if (entry.partition.dosSectors)
        {
            AddSectorVolume (entry.partition);
        }
        else if (entry.partition.span == PartitionSpan::WholeBlocks)
        {
            AddVolume (band.first, band.count, band.label);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::AddContainingVolume
//
//  A file system over the whole image that the partitions are inside, as
//  DOS Master's ProDOS volume around its DOS volumes. It is the first
//  volume. In its map, each partition is a file over the blocks it marks
//  used outside its files, so they are the partition's rather than in no
//  file. A partition's blocks that it marks free stay free: on a DOS Master
//  disk, some blocks of the larger DOS image are free in ProDOS's bitmap.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::AddContainingVolume()
{
    std::unique_ptr<Volume>  volume = std::make_unique<Volume>();



    volume->first = 0;
    volume->count = GetBlockCount();
    volume->store = std::make_unique<OffsetBlockStore> (m_file->GetStore(), 0, volume->count);
    volume->image = std::make_unique<BlockImage> (*volume->store);

    BlockMapBuilder::Build (*volume->image, volume->map);

    if (volume->map.fileSystem == BlockFileSystem::None)
    {
        return;
    }

    BlockMap  & map = volume->map;

    for (const BlockBand & band : m_bands)
    {
        if (!band.isMap && band.count > 0)
        {
            ClaimPartition (map, 0, band);
        }
    }

    m_volumes.insert (m_volumes.begin(), std::move (volume));

    //  The partitions are then volumes inside the first, as in a partition
    //  of a partition map.
    for (BlockBand & band : m_bands)
    {
        band.volume   += band.volume >= 0 ? 1 : 0;
        band.isNested  = !band.isMap;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::AddNestedPartitions
//
//  DOS Master's volumes inside a ProDOS partition of a partition map, each
//  after the partitions found so far.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::AddNestedPartitions (size_t container)
{
    HRESULT                 hr        = S_OK;
    PartitionLayoutKind     kind      = PartitionLayoutKind::None;
    vector<PartitionEntry>  entries;
    BlockBand               band;
    Partition               partition;
    uint32_t                first     = m_volumes[container]->first;
    bool                    isProDos  = !m_volumes[container]->isSectors && m_volumes[container]->map.fileSystem == BlockFileSystem::ProDos;



    if (!isProDos)
    {
        return;
    }

    hr = PartitionAccess::ListStore (*m_volumes[container]->store, kind, entries);

    if (FAILED (hr) || kind == PartitionLayoutKind::None)
    {
        return;
    }

    //  Marking the partitions' blocks requires the container's full map.
    ReadFullMap (*m_volumes[container]);

    for (const PartitionEntry & entry : entries)
    {
        partition             = entry.partition;
        partition.firstBlock += first;

        band       = BlockBand();
        band.first    = partition.firstBlock;
        band.count    = partition.blockCount;
        band.label    = TextEncoding::NarrowToWide (std::string (PartitionLayout::GetLayoutName (kind)) + " " + PartitionAccess::GetLabel (entry, false));
        band.isNested = true;

        m_bands.push_back (band);
        ClaimPartition (m_volumes[container]->map, first, band);

        if (partition.cpm.has_value())
        {
            AddCpmVolume (band.first, band.count, *partition.cpm);
        }
        else if (partition.dosSectors)
        {
            AddSectorVolume (partition);
        }
        else if (partition.span == PartitionSpan::WholeBlocks)
        {
            AddVolume (band.first, band.count, band.label);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::ClaimPartition
//
//  A partition as a file of the volume it is inside, over the blocks that
//  volume marks used outside its files: they are the partition's rather
//  than in no file. The volume's map starts at `first` in the image.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::ClaimPartition (BlockMap & map, uint32_t first, const BlockBand & band)
{
    int       owner = 0;
    uint32_t  block = 0;



    map.CompleteEntries();

    owner = (int) map.files.size();
    map.files.push_back (band.label);
    map.entries.push_back ({ .name = band.label });

    for (block = band.first - first; block < band.first - first + band.count && block < map.GetBlockCount(); block++)
    {
        BlockMapEntry  & entry = map.blocks[block];

        if (entry.role == SectorRole::AllocatedUnowned && entry.owners.empty())
        {
            entry.role = SectorRole::FileData;
            entry.owners.push_back (owner);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::ReadFullMap
//
//  A volume read as a summary, read again as its saved map, or walked when
//  the map isn't saved.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::ReadFullMap (Volume & volume)
{
    std::vector<Byte>  keyBlocks;
    bool               hasKey    = false;



    if (volume.summary == nullptr)
    {
        return;
    }

    volume.summary.reset();

    hasKey = BlockVolumeOpener::TryReadStoreKeyBlocks (*volume.store, keyBlocks);

    if (!hasKey || !m_mapCache->FindMap (keyBlocks, volume.map))
    {
        BlockMapBuilder::Build (*volume.image, volume.map);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::FindVolume
//
////////////////////////////////////////////////////////////////////////////////

int BlockInspectorModel::FindVolume (uint32_t block) const
{
    int  i     = 0;
    int  found = -1;



    //  A partition's block is in the partition rather than in the volume it
    //  is inside.
    for (i = 0; i < (int) m_volumes.size(); i++)
    {
        if (!m_volumes[i]->isSectors && block >= m_volumes[i]->first && block - m_volumes[i]->first < m_volumes[i]->count &&
            (found < 0 || m_volumes[i]->count < m_volumes[found]->count))
        {
            found = i;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::FindMap
//
////////////////////////////////////////////////////////////////////////////////

const BlockMap * BlockInspectorModel::FindMap (uint32_t block, uint32_t & outInner) const
{
    int  volume = FindVolume (block);



    if (volume < 0)
    {
        return nullptr;
    }

    outInner = block - m_volumes[volume]->first;

    return &m_volumes[volume]->map;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::CountVolume
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorModel::CountVolume (uint32_t block, VolumeCounts & outCounts) const
{
    int  volume = FindVolume (block);



    outCounts = VolumeCounts();

    //  A DOS 3.3 volume of sectors is counted when no volume of blocks is
    //  there, as for an image that is one such volume.
    for (int i = 0; volume < 0 && i < (int) m_volumes.size(); i++)
    {
        if (m_volumes[i]->isSectors && block >= m_volumes[i]->first && block - m_volumes[i]->first < m_volumes[i]->count)
        {
            volume = i;
        }
    }

    if (volume < 0)
    {
        return false;
    }

    const Volume  & found = *m_volumes[volume];

    outCounts.fileSystem = found.map.fileSystem;
    outCounts.volumeName = found.map.volumeName;
    outCounts.blocks     = GetUnitCount (found);
    outCounts.isSectors  = found.isSectors;

    if (found.summary)
    {
        outCounts.files = (int) found.summary->fileCount;

        for (SectorRole role : found.summary->roles)
        {
            outCounts.used    += role != SectorRole::Free        ? 1 : 0;
            outCounts.crossed += role == SectorRole::CrossLinked ? 1 : 0;
        }

        return true;
    }

    outCounts.files = (int) std::ranges::count_if (found.map.entries, [] (const BlockFileEntry & entry) { return !entry.isDirectory; });

    for (const BlockMapEntry & entry : found.map.blocks)
    {
        outCounts.used    += entry.role != SectorRole::Free        ? 1 : 0;
        outCounts.crossed += entry.role == SectorRole::CrossLinked ? 1 : 0;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::IsMapBlock
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorModel::IsMapBlock (uint32_t block, bool & outIsDescriptor) const
{
    outIsDescriptor = block == 0;

    return block < m_mapBlocks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::SelectBlock
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::SelectBlock (uint32_t block)
{
    uint32_t  count = GetBlockCount();



    if (count == 0)
    {
        return;
    }

    m_block = std::min (block, count - 1);
    m_history.Record (m_block);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::ReplaceBlock
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::ReplaceBlock (uint32_t block)
{
    uint32_t  count = GetBlockCount();



    if (count == 0)
    {
        return;
    }

    m_block = std::min (block, count - 1);
    m_history.Replace (m_block);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::StepBlock
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::StepBlock (int64_t delta)
{
    int64_t  target = (int64_t) m_block + delta;



    SelectBlock ((uint32_t) std::clamp<int64_t> (target, 0, (int64_t) GetBlockCount() - 1));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::GoBack
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorModel::GoBack()
{
    return m_history.GoBack (m_block);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::GoForward
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorModel::GoForward()
{
    return m_history.GoForward (m_block);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::ReadStoredBlock
//
//  From the cache, or read from the file and cached. A block not cached
//  is read with the aligned run of blocks around it in one read, so
//  scrolling through a volume on a slow card doesn't read each block alone.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockInspectorModel::ReadStoredBlock (uint32_t block, Block & outBytes)
{
    HRESULT       hr     = S_OK;
    HRESULT       runHr  = E_FAIL;
    auto          cached = m_stored.find (block);
    uint32_t      first  = block - block % kReadAheadBlocks;
    uint32_t      count  = std::min (kReadAheadBlocks, GetBlockCount() - first);
    vector<Byte>  run;
    Block         each   = {};



    outBytes.fill (0);

    if (cached != m_stored.end())
    {
        outBytes = cached->second;
        BAIL_OUT_IF (true, S_OK);
    }

    run.resize ((size_t) count * each.size());

    //  A run with a block that can't be read is read again one block at a
    //  time, so the others are cached.
    if (count > 1)
    {
        runHr = m_file->GetStore().ReadBlocks (first, count, run);
    }

    if (count > 1 && SUCCEEDED (runHr))
    {
        for (uint32_t at = 0; at < count; at++)
        {
            std::copy_n (run.begin() + (ptrdiff_t) at * (ptrdiff_t) each.size(), each.size(), each.begin());
            m_stored.try_emplace (first + at, each);
        }

        outBytes = m_stored[block];
        BAIL_OUT_IF (true, S_OK);
    }

    hr = m_file->GetStore().ReadBlocks (block, 1, outBytes);
    CHR (hr);

    m_stored[block] = outBytes;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::ReadBlock
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockInspectorModel::ReadBlock (uint32_t block, Block & outBytes)
{
    HRESULT  hr = S_OK;



    hr = ReadStoredBlock (block, outBytes);
    CHR (hr);

    m_edits.Overlay (block, outBytes);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::FindPlaces
//
//  Every volume a block is in. An OzDOS block is in two, a sector in each
//  half.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::FindPlaces (uint32_t block, vector<Place> & outPlaces) const
{
    uint32_t  inner = 0;
    int       i     = 0;
    int       half  = 0;



    outPlaces.clear();

    for (i = 0; i < (int) m_volumes.size(); i++)
    {
        const Volume  & volume = *m_volumes[i];

        if (block < volume.first || block - volume.first >= volume.count)
        {
            continue;
        }

        inner = block - volume.first;

        if (!volume.isSectors)
        {
            outPlaces.push_back ({ i, inner, -1 });
        }
        else if (volume.half >= 0)
        {
            outPlaces.push_back ({ i, inner, volume.half });
        }
        else
        {
            for (half = 0; half < 2; half++)
            {
                outPlaces.push_back ({ i, inner * 2 + (uint32_t) half, half });
            }
        }
    }

    std::erase_if (outPlaces, [this] (const Place & place) { return place.unit >= GetUnitCount (*m_volumes[place.volume]); });

    //  A partition's place comes before the place of the volume it is inside.
    std::stable_sort (outPlaces.begin(), outPlaces.end(), [this] (const Place & a, const Place & b) { return m_volumes[a.volume]->count < m_volumes[b.volume]->count; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::GetUnitBlock
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BlockInspectorModel::GetUnitBlock (const Volume & volume, uint32_t unit) const
{
    if (!volume.isSectors || volume.half >= 0)
    {
        return volume.first + unit;
    }

    return volume.first + unit / 2;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::GetRole
//
//  A partition map's descriptor is boot area and its entries a key block,
//  as the structures every other block of the disk is found from. A block
//  of two sectors takes the more notable role.
//
////////////////////////////////////////////////////////////////////////////////

SectorRole BlockInspectorModel::GetRole (uint32_t block) const
{
    thread_local vector<Place>  places;
    bool                        isDescriptor = false;
    SectorRole                  role         = SectorRole::Free;



    if (IsMapBlock (block, isDescriptor))
    {
        return isDescriptor ? SectorRole::BootArea : SectorRole::VtocOrKeyBlock;
    }

    FindPlaces (block, places);

    //  A partition's block has the partition's role, not the role of the volume
    //  the partition is inside.
    for (const Place & place : places)
    {
        if (m_volumes[place.volume]->count == m_volumes[places.front().volume]->count)
        {
            const Volume  & volume = *m_volumes[place.volume];

            role = BlockMap::PickRole (role, volume.summary ? volume.summary->roles[place.unit] : volume.map.blocks[place.unit].role);
        }
    }

    return role;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::GetMapLabel
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR BlockInspectorModel::GetMapLabel (uint32_t block) const
{
    bool  isDescriptor = false;



    if (!IsMapBlock (block, isDescriptor))
    {
        return HasNoFileSystem() ? BlockMap::GetContentsName (GetRole (block)) : nullptr;
    }

    return isDescriptor ? L"Driver descriptor" : L"Partition map";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::GetOwnerKey
//
////////////////////////////////////////////////////////////////////////////////

int64_t BlockInspectorModel::GetOwnerKey (uint32_t block) const
{
    thread_local vector<Place>  places;



    FindPlaces (block, places);

    for (const Place & place : places)
    {
        const Volume  & volume = *m_volumes[place.volume];
        int             owner  = -1;

        if (volume.summary)
        {
            owner = volume.summary->owners[place.unit];
        }
        else if (!volume.map.blocks[place.unit].owners.empty())
        {
            owner = volume.map.blocks[place.unit].owners[0];
        }

        if (owner >= 0)
        {
            return ((int64_t) place.volume << 32) | (uint32_t) owner;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::ReadBlockRoles
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::ReadBlockRoles()
{
    uint32_t  count = IsOpen() ? GetBlockCount() : 0;



    if (m_rolesGeneration == m_generation && m_blockRoles.size() == count)
    {
        return;
    }

    m_rolesGeneration = m_generation;
    m_blockRoles.resize (count);
    m_blockOwners.resize (count);

    //  A whole image that is one volume takes its roles straight from the map.
    if (m_mapBlocks == 0 && m_volumes.size() == 1 && m_volumes[0]->first == 0 && m_volumes[0]->summary && m_volumes[0]->summary->GetBlockCount() == count)
    {
        const BlockMapSummary &  summary = *m_volumes[0]->summary;

        for (uint32_t block = 0; block < count; block++)
        {
            m_blockRoles[block]  = summary.roles[block];
            m_blockOwners[block] = summary.owners[block];
        }

        return;
    }

    if (m_mapBlocks == 0 && m_volumes.size() == 1 && m_volumes[0]->first == 0 && m_volumes[0]->map.blocks.size() == count)
    {
        const vector<BlockMapEntry> &  entries = m_volumes[0]->map.blocks;

        for (uint32_t block = 0; block < count; block++)
        {
            const BlockMapEntry &  entry = entries[block];

            m_blockRoles[block]  = entry.role;
            m_blockOwners[block] = !entry.owners.empty() && entry.owners[0] >= 0 ? entry.owners[0] : -1;
        }

        return;
    }

    for (uint32_t block = 0; block < count; block++)
    {
        m_blockRoles[block]  = GetRole (block);
        m_blockOwners[block] = GetOwnerKey (block);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::GetOwners
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockInspectorModel::GetOwners (uint32_t block) const
{
    vector<Place>  places;
    std::wstring   text;
    std::wstring   owners;



    FindPlaces (block, places);

    for (const Place & place : places)
    {
        const Volume  & volume = *m_volumes[place.volume];

        owners = volume.summary ? volume.summary->DescribeOwners (place.unit) : volume.map.DescribeOwners (place.unit);

        if (owners.empty() || text.find (owners) != std::wstring::npos)
        {
            continue;
        }

        text += (text.empty() ? L"" : L"\n") + owners;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::GetFields
//
//  A field's link is the image's block. A sector's fields are moved to the
//  half of the block the sector is in.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::GetFields (uint32_t block, const Block & bytes, vector<BlockField> & outFields) const
{
    bool                isDescriptor = false;
    vector<Place>       places;
    vector<BlockField>  fields;



    outFields.clear();

    if (IsMapBlock (block, isDescriptor))
    {
        if (isDescriptor)
        {
            ApplePartitionMap::AnnotateDescriptor (bytes, outFields);
        }
        else
        {
            ApplePartitionMap::AnnotateEntry (bytes, GetBlockCount(), outFields);
        }

        return;
    }

    FindPlaces (block, places);

    for (const Place & place : places)
    {
        if (place.half >= 0)
        {
            AnnotateSector (place, bytes, outFields);
            continue;
        }

        BlockMapBuilder::Annotate (m_volumes[place.volume]->map, place.unit, bytes, fields);

        for (BlockField & field : fields)
        {
            if (field.link != BlockField::kNoLink)
            {
                field.link += m_volumes[place.volume]->first;
            }

            outFields.push_back (std::move (field));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::AnnotateSector
//
//  Each label starts with the volume and the sector's track and sector.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::AnnotateSector (const Place & place, const Block & bytes, vector<BlockField> & ioFields) const
{
    const Volume        & volume = *m_volumes[place.volume];
    uint32_t              shift  = (uint32_t) place.half * Dos33SectorLayout::kSectorBytes;
    vector<BlockField>    fields;
    std::wstring          head   = L"Volume " + std::to_wstring (volume.number) + L", T" + std::to_wstring (place.unit / volume.sectorsPerTrack)
                                 + L" S" + std::to_wstring (place.unit % volume.sectorsPerTrack) + L": ";



    Dos33SectorLayout::Annotate (volume.map, place.unit, volume.sectorsPerTrack,
                                 BlockBytes (bytes).subspan (shift, Dos33SectorLayout::kSectorBytes), fields);

    for (BlockField & field : fields)
    {
        field.offset += shift;
        field.label   = head + field.label;

        if (field.pairOffset >= 0)
        {
            field.pairOffset += (int32_t) shift;
        }

        if (field.link != BlockField::kNoLink)
        {
            field.link = GetUnitBlock (volume, (uint32_t) field.link);
        }

        ioFields.push_back (std::move (field));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::TryFollowLink
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorModel::TryFollowLink (int offset)
{
    Block               bytes  = {};
    vector<BlockField>  fields;
    HRESULT             hr     = ReadBlock (m_block, bytes);



    if (FAILED (hr) || offset < 0)
    {
        return false;
    }

    GetFields (m_block, bytes, fields);

    for (const BlockField & field : fields)
    {
        if (field.link != BlockField::kNoLink && field.Contains ((uint32_t) offset) && field.link < (int64_t) GetBlockCount())
        {
            SelectBlock ((uint32_t) field.link);
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::HighlightFileAt
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorModel::HighlightFileAt (uint32_t block)
{
    vector<Place>  places;



    ClearHighlight();
    FindPlaces (block, places);

    for (const Place & place : places)
    {
        const BlockOwners &  owners = m_volumes[place.volume]->map.blocks[place.unit].owners;

        if (!owners.empty())
        {
            HighlightFiles (place.volume, { owners[0] });
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::HighlightFiles
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::HighlightFiles (int volume, const vector<int> & files)
{
    ClearHighlight();

    if (volume < 0 || volume >= (int) m_volumes.size() || files.empty())
    {
        return;
    }

    m_highlightVolume = volume;
    m_highlightFile   = files[0];
    m_highlightFiles.assign (m_volumes[volume]->map.files.size(), false);

    for (int file : files)
    {
        if (file >= 0 && (size_t) file < m_highlightFiles.size())
        {
            m_highlightFiles[file] = true;
        }
    }

    FindHighlightBlocks();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::FindHighlightBlocks
//
//  The blocks of the highlighted files, found in one pass over their
//  volume's map. A volume of millions of blocks is read once per highlight
//  rather than once for each block the map view asks about.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::FindHighlightBlocks()
{
    const Volume  & volume = *m_volumes[m_highlightVolume];
    uint32_t        units  = std::min (GetUnitCount (volume), volume.map.GetBlockCount());
    uint32_t        unit   = 0;
    uint32_t        block  = 0;



    m_highlightFileBlocks.assign (GetBlockCount(), false);
    m_highlightGeneration = m_generation;

    for (unit = 0; unit < units; unit++)
    {
        for (int owner : volume.map.blocks[unit].owners)
        {
            if (owner < 0 || (size_t) owner >= m_highlightFiles.size() || !m_highlightFiles[owner])
            {
                continue;
            }

            //  A sector volume without a half has two units in each block.
            block = volume.first + (volume.isSectors && volume.half < 0 ? unit / 2 : unit);

            if (block < m_highlightFileBlocks.size() && block - volume.first < volume.count)
            {
                m_highlightFileBlocks[block] = true;
            }

            break;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::HighlightBlocks
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::HighlightBlocks (const vector<uint32_t> & blocks)
{
    ClearHighlight();

    if (blocks.empty())
    {
        return;
    }

    m_highlightBlocks.assign (GetBlockCount(), false);

    for (uint32_t block : blocks)
    {
        if (block < m_highlightBlocks.size())
        {
            m_highlightBlocks[block] = true;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::ClearHighlight
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::ClearHighlight()
{
    m_highlightVolume = -1;
    m_highlightFile   = -1;
    m_highlightFiles.clear();
    m_highlightBlocks.clear();
    m_highlightFileBlocks.clear();
    m_highlightSerial++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::GetHighlightTable
//
//  A byte for each block of the image, nonzero where the block is
//  highlighted, or null where IsHighlighted has to be asked of each block.
//
////////////////////////////////////////////////////////////////////////////////

const uint8_t * BlockInspectorModel::GetHighlightTable() const
{
    if (!m_highlightBlocks.empty())
    {
        return m_highlightBlocks.data();
    }

    if (m_highlightFile >= 0 && m_highlightGeneration == m_generation && m_highlightFileBlocks.size() == GetBlockCount())
    {
        return m_highlightFileBlocks.data();
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::IsHighlighted
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorModel::IsHighlighted (uint32_t block) const
{
    thread_local vector<Place>  places;



    if (!m_highlightBlocks.empty())
    {
        return block < m_highlightBlocks.size() && m_highlightBlocks[block];
    }

    if (m_highlightFile < 0)
    {
        return false;
    }

    if (m_highlightGeneration == m_generation && !m_highlightFileBlocks.empty())
    {
        return block < m_highlightFileBlocks.size() && m_highlightFileBlocks[block];
    }

    FindPlaces (block, places);

    for (const Place & place : places)
    {
        const BlockOwners &  owners = m_volumes[place.volume]->map.blocks[place.unit].owners;

        if (place.volume != m_highlightVolume)
        {
            continue;
        }

        for (int owner : owners)
        {
            if (owner >= 0 && (size_t) owner < m_highlightFiles.size() && m_highlightFiles[owner])
            {
                return true;
            }
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::GetHighlightedPath
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockInspectorModel::GetHighlightedPath() const
{
    if (m_highlightVolume < 0 || m_highlightFile < 0)
    {
        return {};
    }

    return m_volumes[m_highlightVolume]->map.files[m_highlightFile];
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::TypeHexDigit
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorModel::TypeHexDigit (int offset, bool isHighNibble, wchar_t digit)
{
    Block    base = {};
    HRESULT  hr   = ReadStoredBlock (m_block, base);



    return SUCCEEDED (hr) && m_edits.TypeHexDigit (m_block, base, offset, isHighNibble, digit);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::TypeCharacter
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorModel::TypeCharacter (int offset, wchar_t ch)
{
    Block    base = {};
    HRESULT  hr   = ReadStoredBlock (m_block, base);



    return SUCCEEDED (hr) && m_edits.TypeCharacter (m_block, base, offset, ch);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::TypeAt
//
//  Typing into any block, as into the other image's block while comparing.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorModel::TypeAt (uint32_t block, int offset, bool isHexColumn, bool isHighNibble, wchar_t ch)
{
    HRESULT  hr        = S_OK;
    Block    base      = {};
    bool     isInside  = block < GetBlockCount();
    bool     isChanged = false;



    CBR (isInside);

    hr = ReadStoredBlock (block, base);
    CHR (hr);

    isChanged = isHexColumn ? m_edits.TypeHexDigit (block, base, offset, isHighNibble, ch)
                            : m_edits.TypeCharacter (block, base, offset, ch);

Error:
    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::Paste
//
////////////////////////////////////////////////////////////////////////////////

int BlockInspectorModel::Paste (int offset, const std::wstring & text, bool isTextColumn, int & outOverflow)
{
    Block    base = {};
    HRESULT  hr   = ReadStoredBlock (m_block, base);



    outOverflow = 0;
    return SUCCEEDED (hr) ? m_edits.Paste (m_block, base, offset, text, isTextColumn, outOverflow) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::ApplyEdits
//
//  The changed blocks are written, and the blocks before and after go in
//  the history for Undo save, with the unsaved changes. A new save clears
//  the saves that were undone.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockInspectorModel::ApplyEdits (std::wstring & outError, BlockJobProgress * progress, uint64_t sequence)
{
    HRESULT           hr      = S_OK;
    vector<uint32_t>  changed = m_edits.GetChangedBlocks();
    AppliedEdit       applied;
    Block             bytes   = {};



    BAIL_OUT_IF (changed.empty(), S_OK);

    for (uint32_t block : changed)
    {
        hr = ReadStoredBlock (block, bytes);
        CHRF (hr, outError = L"A changed block can't be read.");
        applied.before[block] = bytes;

        hr = ReadBlock (block, bytes);
        CHRF (hr, outError = L"A changed block can't be read.");
        applied.after[block] = bytes;
    }

    hr = WriteBlocks (applied.after, outError, progress);
    CHR (hr);

    applied.edits    = m_edits;
    applied.sequence = sequence != 0 ? sequence : BlockEditBuffer::TakeSequence();
    m_applied.resize (m_appliedAt);
    m_applied.push_back (std::move (applied));
    m_appliedAt = m_applied.size();
    m_edits     = BlockEditBuffer();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::UndoApplied
//
//  The last save's blocks put back as they were before it, when the file
//  has the blocks the save wrote, and its edits unsaved again.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockInspectorModel::UndoApplied (std::wstring & outError, BlockJobProgress * progress)
{
    HRESULT  hr        = S_OK;
    bool     isCurrent = false;



    BAIL_OUT_IF (!CanUndoApplied(), S_OK);

    hr = IsStoredAs (m_applied[m_appliedAt - 1].after, isCurrent);
    CHRF (hr, outError = L"A changed block can't be read.");
    CBRF (isCurrent, outError = L"The blocks changed after the save, so it can't be undone.");

    hr = WriteBlocks (m_applied[m_appliedAt - 1].before, outError, progress);
    CHR (hr);

    m_appliedAt--;
    m_edits = m_applied[m_appliedAt].edits;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::RedoApplied
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockInspectorModel::RedoApplied (std::wstring & outError, BlockJobProgress * progress)
{
    HRESULT  hr        = S_OK;
    bool     isCurrent = false;



    BAIL_OUT_IF (!CanRedoApplied(), S_OK);

    hr = IsStoredAs (m_applied[m_appliedAt].before, isCurrent);
    CHRF (hr, outError = L"A changed block can't be read.");
    CBRF (isCurrent, outError = L"The blocks changed after the save was undone, so it can't be redone.");

    hr = WriteBlocks (m_applied[m_appliedAt].after, outError, progress);
    CHR (hr);

    m_appliedAt++;
    m_edits = BlockEditBuffer();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::IsStoredAs
//
//  Whether the file has each of the blocks as given.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockInspectorModel::IsStoredAs (const std::map<uint32_t, Block> & blocks, bool & outIsSame)
{
    HRESULT  hr    = S_OK;
    Block    bytes = {};



    outIsSame = true;

    for (const auto & [block, expected] : blocks)
    {
        hr = ReadStoredBlock (block, bytes);
        CHR (hr);

        outIsSame = outIsSame && bytes == expected;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::UseOtherBlock
//
//  The other image's bytes for a block, as a pending edit of the block.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorModel::UseOtherBlock (uint32_t block)
{
    Block    base  = {};
    Block    other = {};
    HRESULT  hr    = S_OK;
    bool     isSet = false;



    BAIL_OUT_IF (!IsComparing() || block >= GetBlockCount(), S_OK);

    hr = ReadStoredBlock (block, base);
    CHR (hr);

    hr = ReadOtherBlock (block, other);
    CHR (hr);

    isSet = m_edits.SetBlock (block, base, other);

Error:
    return isSet;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::WriteEditsTo
//
//  The pending edits written into a copy of the image at `path`, which
//  the caller made. The image this model opened is left as it is.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockInspectorModel::WriteEditsTo (IDiskFileIo & fileIo, const std::string & path, std::wstring & outError)
{
    HRESULT                          hr    = S_OK;
    std::unique_ptr<BlockImageFile>  copy;
    Block                            bytes = {};
    std::wstring                     error;



    hr = BlockImageFile::Open (fileIo, path, copy, error);
    CHRF (hr, outError = error.empty() ? L"The copy can't be opened." : error);

    for (uint32_t block : m_edits.GetChangedBlocks())
    {
        hr = ReadBlock (block, bytes);
        CHRF (hr, outError = L"A changed block can't be read.");

        hr = copy->GetStore().WriteBlocks (block, bytes);
        CHRF (hr, outError = L"The copy can't be written.");
    }

    hr = copy->Commit();
    CHRF (hr, outError = L"The copy can't be written.");

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::WriteBlocks
//
//  The blocks written to the file, which must be as it was when opened or
//  last written, and the maps read again. The cache is cleared after the
//  write, as a card's partition or a Disk Copy image can differ from the
//  blocks written once committed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockInspectorModel::WriteBlocks (const std::map<uint32_t, Block> & blocks, std::wstring & outError, BlockJobProgress * progress)
{
    HRESULT  hr        = S_OK;
    bool     isCurrent = m_file->IsFileUnchanged();
    bool     isLocked  = TwoImgContainer::IsLocked (m_file->GetHeader());



    CBRF (isCurrent, outError = L"The file changed after it was opened, so the edits weren't written. Reload it to edit it.");
    CBRFEx (!isLocked, HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT), outError = L"The file is write-protected by the flag in its 2IMG header, so the edits weren't written.");

    for (const auto & [block, bytes] : blocks)
    {
        hr = m_file->GetStore().WriteBlocks (block, bytes);
        CHRF (hr, outError = L"A changed block can't be written.");
    }

    hr = m_file->Commit();
    CHRF (hr, outError = L"The file can't be written.");

    ClearHighlight();
    ClearCache();

    hr = BuildVolumes();
    CHR (hr);

    m_headerFields.clear();

    if (!m_file->GetHeader().empty())
    {
        m_file->AnnotateHeader (m_headerFields);
    }

    if (IsComparing())
    {
        hr = Recompare (progress);

        if (hr == E_ABORT)
        {
            EndComparison();
            hr = S_OK;
        }

        CHR (hr);
    }

Error:
    return hr;
}
