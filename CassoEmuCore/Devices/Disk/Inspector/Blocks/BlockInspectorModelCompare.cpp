#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Devices/Disk/Inspector/Blocks/EditedBlockStore.h"
#include "Devices/Disk/MemoryBlockStore.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::CompareWith
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockInspectorModel::CompareWith (std::unique_ptr<BlockImageFile> other, BlockJobProgress * progress)
{
    HRESULT  hr      = S_OK;
    bool     isOther = other != nullptr;



    CBRAEx (isOther, E_INVALIDARG);

    m_otherModel = std::make_unique<BlockInspectorModel>();
    m_storedOther.clear();

    hr = m_otherModel->Open (std::move (other));
    CHR (hr);

    hr = ComputeDifferences (progress);
    CHR (hr);

    hr = CompareVolumes (progress);
    CHR (hr);

Error:
    if (FAILED (hr))
    {
        EndComparison();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::Recompare
//
//  The other image is read again, as after either image is saved.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockInspectorModel::Recompare (BlockJobProgress * progress)
{
    HRESULT  hr = S_OK;



    BAIL_OUT_IF (!IsComparing(), S_OK);

    m_storedOther.clear();

    hr = ComputeDifferences (progress);
    CHR (hr);

    hr = CompareVolumes (progress);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::ComputeDifferences
//
//  Both images are read kRunBlocks at a time, with their pending edits. A
//  block past either image's end is compared as zeros. A block in both images is compared with its
//  fields, for the dates. Fails with E_ABORT once canceled.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockInspectorModel::ComputeDifferences (BlockJobProgress * progress)
{
    HRESULT             hr         = S_OK;
    uint32_t            count      = std::max (GetBlockCount(), m_otherModel->GetBlockCount());
    uint32_t            first      = 0;
    uint32_t            step       = 0;
    uint32_t            inMine     = 0;
    uint32_t            inOther    = 0;
    uint32_t            i          = 0;
    bool                isCanceled = false;
    Block               bytes      = {};
    BlockDifference     difference;
    vector<BlockField>  fields;
    vector<Byte>        mine       (kRunBlocks * kBlockBytes);
    vector<Byte>        theirs     (kRunBlocks * kBlockBytes);



    m_differences.clear();

    if (progress != nullptr)
    {
        progress->total = count;
    }

    for (first = 0; first < count; first += step)
    {
        isCanceled = progress != nullptr && progress->IsCanceled();
        CBREx (!isCanceled, E_ABORT);

        if (progress != nullptr)
        {
            progress->done = first;
        }

        step    = std::min (kRunBlocks, count - first);
        inMine  = first < GetBlockCount()                ? std::min (step, GetBlockCount() - first)                : 0;
        inOther = first < m_otherModel->GetBlockCount()  ? std::min (step, m_otherModel->GetBlockCount() - first)  : 0;

        std::fill (mine.begin(),   mine.end(),   Byte (0));
        std::fill (theirs.begin(), theirs.end(), Byte (0));

        if (inMine > 0)
        {
            hr = m_file->GetStore().ReadBlocks (first, inMine, mine);
            CHR (hr);
        }

        if (inOther > 0)
        {
            hr = m_otherModel->GetFile().GetStore().ReadBlocks (first, inOther, theirs);
            CHR (hr);
        }

        EditedBlockStore::Overlay (m_edits, first, inMine, mine);
        EditedBlockStore::Overlay (m_otherModel->m_edits, first, inOther, theirs);

        for (i = 0; i < step; i++)
        {
            if (std::equal (mine.begin() + (ptrdiff_t) i * kBlockBytes, mine.begin() + (ptrdiff_t) (i + 1) * kBlockBytes, theirs.begin() + (ptrdiff_t) i * kBlockBytes))
            {
                continue;
            }

            fields.clear();

            if (i < inMine && i < inOther)
            {
                std::copy_n (mine.begin() + (ptrdiff_t) i * kBlockBytes, kBlockBytes, bytes.begin());
                GetFields (first + i, bytes, fields);
            }

            (void) BlockComparison::TryCompare (first + i, BlockBytes (mine.data() + (size_t) i * kBlockBytes, kBlockBytes),
                                                BlockBytes (theirs.data() + (size_t) i * kBlockBytes, kBlockBytes), fields, difference);

            difference.onlyIn     = i >= inOther ? 0 : i >= inMine ? 1 : -1;
            difference.isDateOnly = difference.isDateOnly && difference.onlyIn < 0;
            m_differences.push_back (difference);
        }
    }

Error:
    ApplyIgnoring();

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::ApplyIgnoring
//
//  The blocks that are different, from the differences and the options.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::ApplyIgnoring()
{
    uint32_t  count = m_otherModel != nullptr ? std::max (GetBlockCount(), m_otherModel->GetBlockCount()) : 0;



    m_differs.assign (count, false);
    m_differCount = 0;
    m_diffGeneration++;

    for (const BlockDifference & difference : m_differences)
    {
        if (difference.block < count && !(m_isIgnoringDates && difference.isDateOnly))
        {
            m_differs[difference.block] = true;
            m_differCount++;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::SetIgnoringDates
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::SetIgnoringDates (bool isIgnoring)
{
    if (isIgnoring == m_isIgnoringDates)
    {
        return;
    }

    m_isIgnoringDates = isIgnoring;
    ApplyIgnoring();
    ApplyOptions();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::SetComparingLocation
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::SetComparingLocation (bool isComparing)
{
    if (isComparing == m_isComparingLocation)
    {
        return;
    }

    m_isComparingLocation = isComparing;
    ApplyOptions();
    m_diffGeneration++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::ApplyOptions
//
//  The comparison by file with the Dates and Location options applied.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::ApplyOptions()
{
    VolumeComparisonOptions  options;



    options.isComparingDates    = !m_isIgnoringDates;
    options.isComparingLocation = m_isComparingLocation;

    m_volumeDiffs.clear();

    for (const VolumeDifferences & all : m_volumeDiffsAll)
    {
        m_volumeDiffs.push_back (VolumeComparison::Filter (all, options));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::CompareVolumes
//
//  Each pair of volumes, paired by their position on the card. A volume in
//  one image alone is compared with an empty one.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockInspectorModel::CompareVolumes (BlockJobProgress * progress)
{
    HRESULT            hr     = S_OK;
    int                count  = std::max (GetVolumeCount(), m_otherModel->GetVolumeCount());
    int                volume = 0;
    VolumeDifferences  differences;



    m_volumeDiffsAll.clear();

    for (volume = 0; volume < count; volume++)
    {
        hr = CompareVolumePair (volume, progress, differences);
        CHR (hr);

        m_volumeDiffsAll.push_back (std::move (differences));
    }

Error:
    ApplyOptions();

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::MakeComparedVolume
//
//  A volume of blocks as its map and store, with the model's pending edits.
//  A DOS volume of sectors, whose map's units are sectors, is compared by
//  position over its blocks, with a map of no file system in `ioSpareMap`;
//  a volume the image doesn't have is empty.
//
////////////////////////////////////////////////////////////////////////////////

ComparedVolume BlockInspectorModel::MakeComparedVolume (
    BlockInspectorModel            & model,
    int                              volume,
    BlockMap                       & ioSpareMap,
    std::unique_ptr<IBlockStore>   & ioSpareStore)
{
    const Volume  * place = volume < model.GetVolumeCount() ? model.m_volumes[volume].get() : nullptr;



    ioSpareMap = BlockMap();

    if (place != nullptr)
    {
        ioSpareStore = std::make_unique<EditedBlockStore> (model.m_file->GetStore(), model.m_edits, place->first, place->count);
    }

    if (place != nullptr && !place->isSectors)
    {
        return { place->map, *ioSpareStore };
    }

    if (place != nullptr)
    {
        ioSpareMap.blocks.assign (place->count, BlockMapEntry());
    }
    else
    {
        ioSpareStore = std::make_unique<MemoryBlockStore> (vector<Byte>());
    }

    return { ioSpareMap, *ioSpareStore };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::CompareVolumePair
//
//  Two volumes of blocks at the same place in both images are passed the
//  blocks that differ by position, found as the images were compared.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockInspectorModel::CompareVolumePair (int volume, BlockJobProgress * progress, VolumeDifferences & outDifferences)
{
    HRESULT                       hr        = S_OK;
    BlockMap                      spareMapA;
    BlockMap                      spareMapB;
    std::unique_ptr<IBlockStore>  spareA;
    std::unique_ptr<IBlockStore>  spareB;
    ComparedVolume                a         = MakeComparedVolume (*this, volume, spareMapA, spareA);
    ComparedVolume                b         = MakeComparedVolume (*m_otherModel, volume, spareMapB, spareB);
    VolumeComparison              comparison (a, b, progress);
    bool                          isPaired  = volume < GetVolumeCount() && volume < m_otherModel->GetVolumeCount();
    uint32_t                      first     = isPaired ? GetVolumeFirst (volume) : 0;
    uint32_t                      count     = isPaired ? GetVolumeSize (volume) : 0;
    vector<bool>                  differs;



    isPaired = isPaired && first == m_otherModel->GetVolumeFirst (volume) && count == m_otherModel->GetVolumeSize (volume);

    if (isPaired)
    {
        differs.assign (count, false);

        for (const BlockDifference & difference : m_differences)
        {
            if (difference.block >= first && difference.block - first < count)
            {
                differs[difference.block - first] = true;
            }
        }
    }

    hr = comparison.Compare (outDifferences, isPaired ? &differs : nullptr);
    CHR (hr);

    outDifferences.volume = volume;
    outDifferences.firstA = volume < GetVolumeCount() ? GetVolumeFirst (volume) : 0;
    outDifferences.firstB = volume < m_otherModel->GetVolumeCount() ? m_otherModel->GetVolumeFirst (volume) : 0;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::CountDifferentOfEach
//
//  A block of a sector volume has two of its sectors, and is counted once.
//
////////////////////////////////////////////////////////////////////////////////

vector<uint32_t> BlockInspectorModel::CountDifferentOfEach (int volume) const
{
    vector<uint32_t>   counts;
    vector<uint32_t>   blocks;
    const Volume     * place = nullptr;



    if (!IsComparing() || volume < 0 || volume >= GetVolumeCount())
    {
        return counts;
    }

    place = m_volumes[volume].get();

    for (const vector<uint32_t> & units : place->map.GetBlocksOfEach())
    {
        blocks.clear();

        for (uint32_t unit : units)
        {
            blocks.push_back (GetUnitBlock (*place, unit));
        }

        std::sort (blocks.begin(), blocks.end());
        blocks.erase (std::unique (blocks.begin(), blocks.end()), blocks.end());

        counts.push_back ((uint32_t) std::count_if (blocks.begin(), blocks.end(), [this] (uint32_t block) { return IsDifferent (block); }));
    }

    return counts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::EndComparison
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorModel::EndComparison()
{
    m_otherModel.reset();
    m_differs.clear();
    m_differences.clear();
    m_volumeDiffsAll.clear();
    m_volumeDiffs.clear();
    m_storedOther.clear();

    m_differCount = 0;
    m_diffGeneration++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::ReadOtherBlock
//
//  A block past the other image's end is zeros. From the cache, or read
//  from the other image and cached, with the other image's pending edits.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockInspectorModel::ReadOtherBlock (uint32_t block, Block & outBytes)
{
    HRESULT  hr      = S_OK;
    bool     isOther = m_otherModel != nullptr;
    bool     isPast  = isOther && block >= m_otherModel->GetBlockCount();
    auto     cached  = m_storedOther.find (block);



    outBytes.fill (0);

    CBRAEx (isOther, E_UNEXPECTED);

    if (cached != m_storedOther.end())
    {
        outBytes = cached->second;
        BAIL_OUT_IF (true, S_OK);
    }

    if (!isPast)
    {
        hr = m_otherModel->GetFile().GetStore().ReadBlocks (block, 1, outBytes);
        CHR (hr);
    }

    m_storedOther[block] = outBytes;

Error:
    if (SUCCEEDED (hr) && isOther)
    {
        m_otherModel->m_edits.Overlay (block, outBytes);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::FindDifference
//
//  The next or previous block that differs from the current one, wrapping
//  past either end.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorModel::FindDifference (bool isForward, uint32_t & outBlock) const
{
    uint32_t  count = (uint32_t) m_differs.size();
    uint32_t  step  = 0;
    uint32_t  at    = 0;



    for (step = 1; step <= count; step++)
    {
        at = isForward ? (m_block + step) % count : (m_block + count - step % count) % count;

        if (m_differs[at])
        {
            outBlock = at;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::HasUnsavedEdits
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorModel::HasUnsavedEdits() const
{
    return CountUnsavedBlocks() > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::CountUnsavedBlocks
//
////////////////////////////////////////////////////////////////////////////////

size_t BlockInspectorModel::CountUnsavedBlocks() const
{
    size_t  count = m_edits.GetChangedBlocks().size();



    if (m_otherModel != nullptr)
    {
        count += m_otherModel->m_edits.GetChangedBlocks().size();
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::CopyBlockToOther
//
//  This image's bytes for a block, with its pending edits, as a pending
//  edit of the other image's block of the same number.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorModel::CopyBlockToOther (uint32_t block)
{
    Block    mine  = {};
    Block    base  = {};
    HRESULT  hr    = S_OK;
    bool     isSet = false;



    BAIL_OUT_IF (!IsComparing() || block >= GetBlockCount() || block >= m_otherModel->GetBlockCount(), S_OK);

    hr = ReadBlock (block, mine);
    CHR (hr);

    hr = m_otherModel->ReadStoredBlock (block, base);
    CHR (hr);

    isSet = m_otherModel->m_edits.SetBlock (block, base, mine);

Error:
    return isSet;
}
