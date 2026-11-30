#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"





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

    m_other = std::move (other);
    m_storedOther.clear();

    hr = ComputeDifferences (progress);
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
//  BlockInspectorModel::ComputeDifferences
//
//  Both images are read kRunBlocks at a time. A block past either image's
//  end is compared as zeros. A block in both images is compared with its
//  fields, for the dates. Fails with E_ABORT once canceled.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockInspectorModel::ComputeDifferences (BlockJobProgress * progress)
{
    HRESULT             hr         = S_OK;
    uint32_t            count      = std::max (GetBlockCount(), m_other->GetBlockCount());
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
        inMine  = first < GetBlockCount()           ? std::min (step, GetBlockCount() - first)           : 0;
        inOther = first < m_other->GetBlockCount()  ? std::min (step, m_other->GetBlockCount() - first)  : 0;

        std::fill (mine.begin(),   mine.end(),   Byte (0));
        std::fill (theirs.begin(), theirs.end(), Byte (0));

        if (inMine > 0)
        {
            hr = m_file->GetStore().ReadBlocks (first, inMine, mine);
            CHR (hr);
        }

        if (inOther > 0)
        {
            hr = m_other->GetStore().ReadBlocks (first, inOther, theirs);
            CHR (hr);
        }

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
    uint32_t  count = m_other != nullptr ? std::max (GetBlockCount(), m_other->GetBlockCount()) : 0;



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
    m_other.reset();
    m_differs.clear();
    m_differences.clear();
    m_storedOther.clear();

    m_differCount = 0;
    m_diffGeneration++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModel::ReadOtherBlock
//
//  A block past the other image's end is zeros. From the cache, or read
//  from the other image and cached.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockInspectorModel::ReadOtherBlock (uint32_t block, Block & outBytes)
{
    HRESULT  hr      = S_OK;
    bool     isOther = m_other != nullptr;
    bool     isPast  = isOther && block >= m_other->GetBlockCount();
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
        hr = m_other->GetStore().ReadBlocks (block, 1, outBytes);
        CHR (hr);
    }

    m_storedOther[block] = outBytes;

Error:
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
