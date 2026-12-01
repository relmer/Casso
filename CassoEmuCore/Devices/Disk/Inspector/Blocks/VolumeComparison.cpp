#include "Pch.h"

#include "Core/NumberFormat.h"
#include "Devices/Disk/IBlockStore.h"
#include "Devices/Disk/Inspector/Blocks/BlockInspectorWorker.h"
#include "Devices/Disk/Inspector/Blocks/BlockMapBuilder.h"
#include "Devices/Disk/Inspector/Blocks/VolumeComparison.h"





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::VolumeComparison
//
////////////////////////////////////////////////////////////////////////////////

VolumeComparison::VolumeComparison (const ComparedVolume & a, const ComparedVolume & b, BlockJobProgress * progress) :
    m_a        (a),
    m_b        (b),
    m_progress (progress)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::Compare
//
//  A volume whose file system isn't recognized in either image is compared
//  by position and listed by block. Otherwise the blocks that differ by
//  position, when the volumes are the same size, let a file whose blocks
//  are at the same places and match be passed over without a read.
//  Fails with E_ABORT once canceled.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT VolumeComparison::Compare (VolumeDifferences & outDifferences, const vector<bool> * differsByPosition)
{
    HRESULT   hr           = S_OK;
    uint32_t  countA       = m_a.store.GetBlockCount();
    uint32_t  countB       = m_b.store.GetBlockCount();
    bool      isByPosition = m_a.map.fileSystem == BlockFileSystem::None || m_b.map.fileSystem == BlockFileSystem::None;
    bool      isSameSize   = countA == countB;
    bool      isGiven      = differsByPosition != nullptr && isSameSize && differsByPosition->size() == countA;
    uint64_t  runs         = (std::max (countA, countB) + kRunBlocks - 1) / kRunBlocks;



    outDifferences.rows.clear();
    outDifferences.isByPosition = isByPosition;
    m_differs.clear();

    if (m_progress != nullptr)
    {
        m_progress->done  = 0;
        m_progress->total = runs + m_a.map.files.size() + m_b.map.files.size();
    }

    if (isGiven && !isByPosition)
    {
        m_differs = *differsByPosition;
    }
    else if (isSameSize || isByPosition)
    {
        hr = CompareByPosition (isByPosition, outDifferences);
        CHR (hr);
    }

    BAIL_OUT_IF (isByPosition, S_OK);

    hr = CompareBootBlocks (outDifferences);
    CHR (hr);

    hr = CompareHeaders (outDifferences);
    CHR (hr);

    CompareBitmaps (outDifferences);

    hr = CompareDirectories (outDifferences);
    CHR (hr);

    hr = CompareFiles (outDifferences);
    CHR (hr);

    CompareFreeSpace (outDifferences);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::Step
//
//  One more unit of the work done, and E_ABORT once canceled.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT VolumeComparison::Step()
{
    HRESULT  hr         = S_OK;
    bool     isCanceled = m_progress != nullptr && m_progress->IsCanceled();



    CBREx (!isCanceled, E_ABORT);

    if (m_progress != nullptr)
    {
        m_progress->done++;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::CompareByPosition
//
//  Both volumes read kRunBlocks at a time, a block past either's end as
//  zeros. Each block that differs is flagged, and with `isListing`, listed:
//  side-by-side blocks in the same images share a row.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT VolumeComparison::CompareByPosition (bool isListing, VolumeDifferences & ioDifferences)
{
    HRESULT              hr     = S_OK;
    uint32_t             countA = m_a.store.GetBlockCount();
    uint32_t             countB = m_b.store.GetBlockCount();
    uint32_t             count  = std::max (countA, countB);
    uint32_t             first  = 0;
    uint32_t             step   = 0;
    uint32_t             inA    = 0;
    uint32_t             inB    = 0;
    uint32_t             i      = 0;
    vector<Byte>         bytesA (kRunBlocks * kBlockBytes);
    vector<Byte>         bytesB (kRunBlocks * kBlockBytes);
    BlockPairDifference  pair;
    DifferenceRow        row;



    m_differs.assign (count, false);

    for (first = 0; first < count; first += step)
    {
        hr = Step();
        CHR (hr);

        step = std::min (kRunBlocks, count - first);
        inA  = first < countA ? std::min (step, countA - first) : 0;
        inB  = first < countB ? std::min (step, countB - first) : 0;

        std::fill (bytesA.begin(), bytesA.end(), Byte (0));
        std::fill (bytesB.begin(), bytesB.end(), Byte (0));

        if (inA > 0)
        {
            hr = m_a.store.ReadBlocks (first, inA, bytesA);
            CHR (hr);
        }

        if (inB > 0)
        {
            hr = m_b.store.ReadBlocks (first, inB, bytesB);
            CHR (hr);
        }

        for (i = 0; i < step; i++)
        {
            pair = BlockPairDifference();

            if (!BlockComparison::TryCompare (first + i, BlockBytes (bytesA.data() + (size_t) i * kBlockBytes, kBlockBytes),
                                              BlockBytes (bytesB.data() + (size_t) i * kBlockBytes, kBlockBytes), {}, pair.difference))
            {
                continue;
            }

            m_differs[first + i] = true;

            if (!isListing)
            {
                continue;
            }

            pair.number = first + i;
            pair.blockA = i < inA ? first + i : BlockPairDifference::kNoBlock;
            pair.blockB = i < inB ? first + i : BlockPairDifference::kNoBlock;

            pair.difference.onlyIn = i >= inB ? 0 : i >= inA ? 1 : -1;

            if (!ioDifferences.rows.empty())
            {
                DifferenceRow  & last = ioDifferences.rows.back();

                if (!last.blocks.empty() && last.path.empty() && last.blocks.back().number + 1 == pair.number && last.blocks.back().difference.onlyIn == pair.difference.onlyIn)
                {
                    if (pair.blockA != BlockPairDifference::kNoBlock)
                    {
                        last.blocksA.push_back (pair.blockA);
                    }

                    if (pair.blockB != BlockPairDifference::kNoBlock)
                    {
                        last.blocksB.push_back (pair.blockB);
                    }

                    last.blocks.push_back (pair);
                    continue;
                }
            }

            row         = DifferenceRow();
            row.blocks  = { pair };
            row.blocksA = i < inA ? vector<uint32_t> { first + i } : vector<uint32_t>();
            row.blocksB = i < inB ? vector<uint32_t> { first + i } : vector<uint32_t>();

            ioDifferences.rows.push_back (std::move (row));
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::ReadBlock
//
//  A sparse block, or one past the volume's end, is zeros.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT VolumeComparison::ReadBlock (const ComparedVolume & volume, uint32_t block, Block & outBytes)
{
    HRESULT  hr     = S_OK;
    bool     isPast = block >= volume.store.GetBlockCount();



    outBytes.fill (0);

    BAIL_OUT_IF (isPast, S_OK);

    hr = volume.store.ReadBlocks (block, 1, outBytes);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::IsSameByPosition
//
//  True when the two blocks are the same block and it matches by position,
//  or both are sparse.
//
////////////////////////////////////////////////////////////////////////////////

bool VolumeComparison::IsSameByPosition (uint32_t blockA, uint32_t blockB) const
{
    if (blockA == FileFork::kSparse && blockB == FileFork::kSparse)
    {
        return true;
    }

    return blockA == blockB && blockA < m_differs.size() && !m_differs[blockA];
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::CompareBootBlocks
//
////////////////////////////////////////////////////////////////////////////////

HRESULT VolumeComparison::CompareBootBlocks (VolumeDifferences & ioDifferences)
{
    constexpr uint32_t  kBootBlocks = 2;



    HRESULT              hr     = S_OK;
    uint32_t             block  = 0;
    uint32_t             count  = std::min ({ kBootBlocks, m_a.store.GetBlockCount(), m_b.store.GetBlockCount() });
    Block                bytesA = {};
    Block                bytesB = {};
    BlockPairDifference  pair;
    DifferenceRow        row;



    row.kind = VolumeDifferenceKind::Volume;
    row.part = VolumePart::BootBlocks;

    for (block = 0; block < count; block++)
    {
        row.blocksA.push_back (block);
        row.blocksB.push_back (block);

        if (IsSameByPosition (block, block))
        {
            continue;
        }

        hr = ReadBlock (m_a, block, bytesA);
        CHR (hr);

        hr = ReadBlock (m_b, block, bytesB);
        CHR (hr);

        pair        = BlockPairDifference();
        pair.number = block;
        pair.blockA = block;
        pair.blockB = block;

        if (BlockComparison::TryCompare (block, bytesA, bytesB, {}, pair.difference))
        {
            row.blocks.push_back (pair);
        }
    }

    if (!row.blocks.empty())
    {
        ioDifferences.rows.push_back (std::move (row));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::GetHeaderEnd
//
//  The end of the volume header in block 2: ProDOS's header entry after the
//  block's pointers, Pascal's volume entry, and HFS's master directory
//  block, which is the whole block.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t VolumeComparison::GetHeaderEnd (BlockFileSystem fileSystem)
{
    constexpr uint32_t  kProDosHeaderEnd = 0x2B;
    constexpr uint32_t  kPascalHeaderEnd = 26;



    switch (fileSystem)
    {
        case BlockFileSystem::ProDos:
        case BlockFileSystem::Sos:
            return kProDosHeaderEnd;

        case BlockFileSystem::Pascal:
            return kPascalHeaderEnd;

        case BlockFileSystem::Hfs:
            return kBlockBytes;

        default:
            return 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::CompareHeaders
//
//  The header's fields, as the block map annotates them, compared by their
//  label and offset when both volumes have the same file system.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT VolumeComparison::CompareHeaders (VolumeDifferences & ioDifferences)
{
    constexpr uint32_t  kHeaderBlock = 2;



    HRESULT             hr       = S_OK;
    uint32_t            end      = GetHeaderEnd (m_a.map.fileSystem);
    bool                isSameFs = m_a.map.fileSystem == m_b.map.fileSystem;
    bool                isInside = kHeaderBlock < m_a.map.GetBlockCount() && kHeaderBlock < m_b.map.GetBlockCount();
    bool                isSame   = IsSameByPosition (kHeaderBlock, kHeaderBlock);
    Block               bytesA   = {};
    Block               bytesB   = {};
    vector<BlockField>  fieldsA;
    vector<BlockField>  fieldsB;
    DifferenceRow       row;



    BAIL_OUT_IF (!isSameFs || !isInside || end == 0, S_OK);
    BAIL_OUT_IF (isSame,                             S_OK);

    hr = ReadBlock (m_a, kHeaderBlock, bytesA);
    CHR (hr);

    hr = ReadBlock (m_b, kHeaderBlock, bytesB);
    CHR (hr);

    BlockMapBuilder::Annotate (m_a.map, kHeaderBlock, bytesA, fieldsA);
    BlockMapBuilder::Annotate (m_b.map, kHeaderBlock, bytesB, fieldsB);

    row.kind    = VolumeDifferenceKind::Volume;
    row.part    = VolumePart::Header;
    row.blocksA = { kHeaderBlock };
    row.blocksB = { kHeaderBlock };

    for (const BlockField & fieldA : fieldsA)
    {
        auto  found = std::find_if (fieldsB.begin(), fieldsB.end(), [&fieldA] (const BlockField & fieldB) { return fieldB.offset == fieldA.offset && fieldB.label == fieldA.label; });

        if (fieldA.offset + fieldA.length > end || found == fieldsB.end() || found->value == fieldA.value)
        {
            continue;
        }

        row.fields.push_back ({ fieldA.label, fieldA.value, found->value, fieldA.isDate, false });
    }

    if (!row.fields.empty())
    {
        ioDifferences.rows.push_back (std::move (row));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::IsDirectory
//
////////////////////////////////////////////////////////////////////////////////

bool VolumeComparison::IsDirectory (const BlockMap & map, uint32_t block)
{
    SectorRole  role = block < map.GetBlockCount() ? map.blocks[block].role : SectorRole::Free;



    return role == SectorRole::CatalogOrDirectory || role == SectorRole::UnusedCatalogSector || role == SectorRole::Subdirectory;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::CompareDirectories
//
//  The directory blocks at the same place in both volumes whose bytes
//  differ, compared by position. A change to a directory's unused entries
//  or slack doesn't change a file, so without this row it wouldn't be
//  listed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT VolumeComparison::CompareDirectories (VolumeDifferences & ioDifferences)
{
    HRESULT              hr     = S_OK;
    uint32_t             count  = std::min (m_a.map.GetBlockCount(), m_b.map.GetBlockCount());
    uint32_t             block  = 0;
    Block                bytesA = {};
    Block                bytesB = {};
    BlockPairDifference  pair;
    DifferenceRow        row;



    BAIL_OUT_IF (m_differs.empty(), S_OK);

    row.kind = VolumeDifferenceKind::Volume;
    row.part = VolumePart::Directory;

    for (block = 0; block < count; block++)
    {
        if (!IsDirectory (m_a.map, block) || !IsDirectory (m_b.map, block) || IsSameByPosition (block, block))
        {
            continue;
        }

        hr = ReadBlock (m_a, block, bytesA);
        CHR (hr);

        hr = ReadBlock (m_b, block, bytesB);
        CHR (hr);

        pair        = BlockPairDifference();
        pair.number = block;
        pair.blockA = block;
        pair.blockB = block;

        if (BlockComparison::TryCompare (block, bytesA, bytesB, {}, pair.difference))
        {
            row.blocks.push_back (pair);
            row.blocksA.push_back (block);
            row.blocksB.push_back (block);
        }
    }

    if (!row.blocks.empty())
    {
        ioDifferences.rows.push_back (std::move (row));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::IsFree
//
////////////////////////////////////////////////////////////////////////////////

bool VolumeComparison::IsFree (const BlockMap & map, uint32_t block)
{
    return block < map.GetBlockCount() && map.blocks[block].role == SectorRole::Free;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::CompareBitmaps
//
//  The blocks used in one image and free in the other, for two volumes with
//  free maps. Side-by-side blocks used in the same image by the same file
//  or structure make one child run.
//
////////////////////////////////////////////////////////////////////////////////

void VolumeComparison::CompareBitmaps (VolumeDifferences & ioDifferences) const
{
    uint32_t       count  = std::min (m_a.map.GetBlockCount(), m_b.map.GetBlockCount());
    uint32_t       block  = 0;
    int            usedIn = -1;
    std::wstring   owner;
    DifferenceRow  row;
    DifferenceRow  run;



    if (!m_a.map.hasFreeMap || !m_b.map.hasFreeMap)
    {
        return;
    }

    row.kind = VolumeDifferenceKind::Volume;
    row.part = VolumePart::Bitmap;

    for (block = 0; block <= count; block++)
    {
        usedIn = -1;

        if (block < count && IsFree (m_a.map, block) != IsFree (m_b.map, block))
        {
            usedIn = IsFree (m_a.map, block) ? 1 : 0;
            owner  = GetOwner (usedIn == 0 ? m_a.map : m_b.map, block);
        }

        if (!run.blocksA.empty() && (usedIn != run.usedIn || owner != run.owner || run.blocksA.back() + 1 != block))
        {
            row.children.push_back (std::move (run));
            run = DifferenceRow();
        }

        if (usedIn < 0)
        {
            continue;
        }

        if (run.blocksA.empty())
        {
            run.kind   = VolumeDifferenceKind::Volume;
            run.usedIn = usedIn;
            run.owner  = owner;
        }

        run.blocksA.push_back (block);
        run.blocksB.push_back (block);
        row.blocksA.push_back (block);
        row.blocksB.push_back (block);
    }

    if (!row.children.empty())
    {
        ioDifferences.rows.push_back (std::move (row));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::GetOwner
//
//  The path of the first file that uses a block, or its structure's role,
//  or empty for neither.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring VolumeComparison::GetOwner (const BlockMap & map, uint32_t block)
{
    const BlockMapEntry  & entry = map.blocks[block];



    if (!entry.owners.empty() && (size_t) entry.owners.front() < map.files.size())
    {
        return map.files[(size_t) entry.owners.front()];
    }

    if (entry.structure != BlockStructure::None)
    {
        return BlockMap::GetRoleName (entry.role);
    }

    return std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::CompareFreeSpace
//
//  The blocks free in both volumes that differ by position, in runs, one
//  child row each.
//
////////////////////////////////////////////////////////////////////////////////

void VolumeComparison::CompareFreeSpace (VolumeDifferences & ioDifferences) const
{
    uint32_t       count  = std::min ({ m_a.map.GetBlockCount(), m_b.map.GetBlockCount(), (uint32_t) m_differs.size() });
    uint32_t       block  = 0;
    bool           isIn   = false;
    DifferenceRow  row;
    DifferenceRow  run;



    row.kind = VolumeDifferenceKind::FreeSpace;
    run.kind = VolumeDifferenceKind::FreeSpace;

    for (block = 0; block <= count; block++)
    {
        isIn = block < count && m_differs[block] && IsFree (m_a.map, block) && IsFree (m_b.map, block);

        if (isIn)
        {
            run.blocksA.push_back (block);
            run.blocksB.push_back (block);
            row.blocksA.push_back (block);
            row.blocksB.push_back (block);
        }
        else if (!run.blocksA.empty())
        {
            row.children.push_back (std::move (run));

            run      = DifferenceRow();
            run.kind = VolumeDifferenceKind::FreeSpace;
        }
    }

    if (!row.children.empty())
    {
        ioDifferences.rows.push_back (std::move (row));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::GetMatchKey
//
//  A path matches another in any case, as in ProDOS, Pascal and HFS.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring VolumeComparison::GetMatchKey (const std::wstring & path)
{
    std::wstring  key = path;



    std::transform (key.begin(), key.end(), key.begin(), [] (wchar_t ch) { return (wchar_t) towupper (ch); });

    return key;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::GetChildren
//
//  Each directory's files, by the index of the directory.
//
////////////////////////////////////////////////////////////////////////////////

vector<vector<int>> VolumeComparison::GetChildren (const BlockMap & map)
{
    vector<vector<int>>  children (map.entries.size());
    int                  parent   = 0;



    for (size_t i = 0; i < map.entries.size(); i++)
    {
        parent = map.entries[i].parent;

        if (parent >= 0 && (size_t) parent < children.size() && (size_t) parent != i)
        {
            children[(size_t) parent].push_back ((int) i);
        }
    }

    return children;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::CompareFiles
//
//  Files and directories matched by path. A file in one image alone is
//  listed once, under the directory it is in when that directory is in one
//  image alone too.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT VolumeComparison::CompareFiles (VolumeDifferences & ioDifferences)
{
    HRESULT                       hr        = S_OK;
    size_t                        countA    = std::min (m_a.map.files.size(), m_a.map.entries.size());
    size_t                        countB    = std::min (m_b.map.files.size(), m_b.map.entries.size());
    vector<bool>                  isOnlyA   (countA, true);
    vector<bool>                  isOnlyB   (countB, true);
    vector<vector<int>>           childrenA = GetChildren (m_a.map);
    vector<vector<int>>           childrenB = GetChildren (m_b.map);
    std::map<std::wstring, int>   keysB;
    DifferenceRow                 row;
    int                           parent    = 0;
    size_t                        i         = 0;



    for (i = 0; i < countB; i++)
    {
        keysB.emplace (GetMatchKey (m_b.map.files[i]), (int) i);
    }

    for (i = 0; i < countA; i++)
    {
        auto  found = keysB.find (GetMatchKey (m_a.map.files[i]));

        hr = Step();
        CHR (hr);

        if (found == keysB.end())
        {
            continue;
        }

        isOnlyA[i]                      = false;
        isOnlyB[(size_t) found->second] = false;

        hr = CompareFile ((int) i, found->second, row);
        CHR (hr);

        if (row.isEntry || row.isContents)
        {
            ioDifferences.rows.push_back (std::move (row));
        }
    }

    for (i = 0; i < countA; i++)
    {
        parent = m_a.map.entries[i].parent;

        if (isOnlyA[i] && !(parent >= 0 && (size_t) parent < countA && isOnlyA[(size_t) parent]))
        {
            ioDifferences.rows.push_back (MakeOnlyRow (m_a.map, (int) i, VolumeDifferenceKind::OnlyInA, childrenA, 0));
        }
    }

    for (i = 0; i < countB; i++)
    {
        hr = Step();
        CHR (hr);

        parent = m_b.map.entries[i].parent;

        if (isOnlyB[i] && !(parent >= 0 && (size_t) parent < countB && isOnlyB[(size_t) parent]))
        {
            ioDifferences.rows.push_back (MakeOnlyRow (m_b.map, (int) i, VolumeDifferenceKind::OnlyInB, childrenB, 0));
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::MakeOnlyRow
//
//  A file's blocks in file order, or a directory's blocks, and a
//  directory's files as its children.
//
////////////////////////////////////////////////////////////////////////////////

DifferenceRow VolumeComparison::MakeOnlyRow (const BlockMap & map, int file, VolumeDifferenceKind kind, const vector<vector<int>> & children, int depth)
{
    constexpr int  kMaxDepth = 64;



    DifferenceRow     row;
    FileBlockList     list   = FileBlockList::Make (map, file);
    vector<uint32_t>  blocks = list.HasData() ? list.GetBlocks() : map.GetBlocksOf (file);



    row.kind = kind;
    row.path = map.files[(size_t) file];

    if (kind == VolumeDifferenceKind::OnlyInA)
    {
        row.blocksA = std::move (blocks);
    }
    else
    {
        row.blocksB = std::move (blocks);
    }

    if (depth >= kMaxDepth)
    {
        return row;
    }

    for (int child : children[(size_t) file])
    {
        row.children.push_back (MakeOnlyRow (map, child, kind, children, depth + 1));
    }

    return row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::CompareFile
//
//  An HFS file's extents are its location: they differ when its block lists
//  do.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT VolumeComparison::CompareFile (int fileA, int fileB, DifferenceRow & outRow)
{
    HRESULT                 hr      = S_OK;
    const BlockFileEntry  & entryA  = m_a.map.entries[(size_t) fileA];
    const BlockFileEntry  & entryB  = m_b.map.entries[(size_t) fileB];
    FileBlockList           listA   = FileBlockList::Make (m_a.map, fileA);
    FileBlockList           listB   = FileBlockList::Make (m_b.map, fileB);
    bool                    isFiles = !entryA.isDirectory && !entryB.isDirectory;



    outRow         = DifferenceRow();
    outRow.kind    = VolumeDifferenceKind::Changed;
    outRow.path    = m_a.map.files[(size_t) fileA];
    outRow.blocksA = listA.HasData() ? listA.GetBlocks() : m_a.map.GetBlocksOf (fileA);
    outRow.blocksB = listB.HasData() ? listB.GetBlocks() : m_b.map.GetBlocksOf (fileB);

    CompareEntries (entryA, entryB, outRow);

    if (m_a.map.fileSystem == BlockFileSystem::Hfs && isFiles && outRow.blocksA != outRow.blocksB)
    {
        outRow.fields.push_back ({ L"Extents", FormatBlocks (outRow.blocksA), FormatBlocks (outRow.blocksB), false, true });
    }

    outRow.isEntry = !outRow.fields.empty();

    if (isFiles)
    {
        hr = CompareContents (listA, listB, outRow);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::CompareEntries
//
////////////////////////////////////////////////////////////////////////////////

void VolumeComparison::CompareEntries (const BlockFileEntry & a, const BlockFileEntry & b, DifferenceRow & ioRow) const
{
    constexpr int  kByteDigits = 2;
    constexpr int  kWordDigits = 4;
    constexpr int  kLongDigits = 8;



    std::wstring  finderA;
    std::wstring  finderB;



    for (size_t i = 0; i < BlockFileEntry::kFinderInfoBytes; i++)
    {
        finderA += BlockFieldList::FormatHex (a.finderInfo[i], kByteDigits).substr (1);
        finderB += BlockFieldList::FormatHex (b.finderInfo[i], kByteDigits).substr (1);
    }

    const FieldDifference  fields[] =
    {
        { L"Storage type",       BlockFieldList::FormatHex (a.storage, kByteDigits),       BlockFieldList::FormatHex (b.storage, kByteDigits) },
        { L"Type",               BlockFieldList::FormatHex (a.type, kByteDigits),          BlockFieldList::FormatHex (b.type, kByteDigits) },
        { L"Aux type",           BlockFieldList::FormatHex (a.aux, kWordDigits),           BlockFieldList::FormatHex (b.aux, kWordDigits) },
        { L"Access",             BlockFieldList::FormatHex (a.access, kByteDigits),        BlockFieldList::FormatHex (b.access, kByteDigits) },
        { L"EOF",                NumberFormat::FormatInteger (a.eof),                      NumberFormat::FormatInteger (b.eof) },
        { L"Resource fork EOF",  NumberFormat::FormatInteger (a.forkEof[1]),               NumberFormat::FormatInteger (b.forkEof[1]) },
        { L"Finder information", finderA,                                                  finderB },
        { L"Modified date",      BlockFieldList::FormatHex (a.date, kWordDigits),          BlockFieldList::FormatHex (b.date, kWordDigits),     true },
        { L"Modified time",      BlockFieldList::FormatHex (a.time, kWordDigits),          BlockFieldList::FormatHex (b.time, kWordDigits),     true },
        { L"Modified",           BlockFieldList::FormatHex (a.modified, kLongDigits),      BlockFieldList::FormatHex (b.modified, kLongDigits), true },
        { L"Key block",          FormatBlock (a.keyBlock),                                 FormatBlock (b.keyBlock),                            false, true },
        { L"Header pointer",     FormatBlock (a.header),                                   FormatBlock (b.header),                              false, true },
    };



    for (const FieldDifference & field : fields)
    {
        if (field.a != field.b)
        {
            ioRow.fields.push_back (field);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::IsSameLayout
//
//  True when both files have the same blocks at the same places, to the
//  same EOFs, and none of those blocks differs by position.
//
////////////////////////////////////////////////////////////////////////////////

bool VolumeComparison::IsSameLayout (const FileBlockList & a, const FileBlockList & b) const
{
    if (m_differs.empty() || !(a == b))
    {
        return false;
    }

    for (uint32_t block : a.GetBlocks())
    {
        if (!IsSameByPosition (block, block))
        {
            return false;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::CompareContents
//
////////////////////////////////////////////////////////////////////////////////

HRESULT VolumeComparison::CompareContents (const FileBlockList & a, const FileBlockList & b, DifferenceRow & ioRow)
{
    HRESULT  hr   = S_OK;
    size_t   fork = 0;



    BAIL_OUT_IF (IsSameLayout (a, b), S_OK);

    for (fork = 0; fork < FileBlockList::kForkCount; fork++)
    {
        hr = CompareFork (fork, a.GetFork (fork), b.GetFork (fork), ioRow);
        CHR (hr);
    }

    ioRow.isContents = !ioRow.blocks.empty();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::CompareFork
//
//  Byte by byte to each fork's EOF, a sparse block as zeros. Past the
//  shorter fork's EOF, every byte of the longer differs. A block at the same
//  place in both that matches by position, inside both EOFs, isn't read.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT VolumeComparison::CompareFork (size_t fork, const FileFork & a, const FileFork & b, DifferenceRow & ioRow)
{
    HRESULT              hr       = S_OK;
    uint32_t             minEof   = std::min (a.eof, b.eof);
    uint32_t             maxEof   = std::max (a.eof, b.eof);
    uint32_t             count    = (maxEof + kBlockBytes - 1) / kBlockBytes;
    uint32_t             number   = 0;
    uint32_t             start    = 0;
    uint32_t             blockA   = 0;
    uint32_t             blockB   = 0;
    bool                 isInside = false;
    bool                 isDiff   = false;
    Block                bytesA   = {};
    Block                bytesB   = {};
    BlockPairDifference  pair;



    for (number = 0; number < count; number++)
    {
        start    = number * kBlockBytes;
        blockA   = number < a.blocks.size() ? a.blocks[number] : FileFork::kSparse;
        blockB   = number < b.blocks.size() ? b.blocks[number] : FileFork::kSparse;
        isInside = start + kBlockBytes <= minEof;

        if (isInside && IsSameByPosition (blockA, blockB))
        {
            continue;
        }

        hr = ReadBlock (m_a, blockA, bytesA);
        CHR (hr);

        hr = ReadBlock (m_b, blockB, bytesB);
        CHR (hr);

        TrimToEof (start, a.eof, bytesA);
        TrimToEof (start, b.eof, bytesB);

        pair        = BlockPairDifference();
        pair.fork   = fork;
        pair.number = number;
        pair.blockA = blockA;
        pair.blockB = blockB;

        if (isInside)
        {
            isDiff = BlockComparison::TryCompare (number, bytesA, bytesB, {}, pair.difference);
        }
        else
        {
            pair.difference = CompareTail (number, bytesA, bytesB, start, minEof, maxEof);
            isDiff          = pair.difference.byteCount > 0;
        }

        if (isDiff)
        {
            ioRow.blocks.push_back (pair);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::TrimToEof
//
//  A block's bytes past the fork's EOF as zeros.
//
////////////////////////////////////////////////////////////////////////////////

void VolumeComparison::TrimToEof (uint32_t start, uint32_t eof, Block & ioBytes)
{
    uint32_t  used = eof > start ? std::min (eof - start, kBlockBytes) : 0;



    std::fill (ioBytes.begin() + used, ioBytes.end(), Byte (0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::CompareTail
//
//  A block at or past the shorter fork's EOF: a byte before it differs when
//  its values do, and a byte from it to the longer fork's EOF always does.
//
////////////////////////////////////////////////////////////////////////////////

BlockDifference VolumeComparison::CompareTail (uint32_t number, const Block & a, const Block & b, uint32_t start, uint32_t minEof, uint32_t maxEof)
{
    BlockDifference  difference;
    uint32_t         at         = 0;
    bool             isDiff     = false;



    difference.block = number;

    for (at = 0; at < kBlockBytes && start + at < maxEof; at++)
    {
        isDiff = start + at >= minEof || a[at] != b[at];

        if (!isDiff)
        {
            continue;
        }

        if (difference.byteCount == 0)
        {
            difference.firstByte = at;
        }

        difference.byteCount++;
    }

    return difference;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::FormatBlock
//
////////////////////////////////////////////////////////////////////////////////

std::wstring VolumeComparison::FormatBlock (uint32_t block)
{
    return block == BlockMap::kNoBlock ? std::wstring() : NumberFormat::FormatInteger (block);
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::FormatBlocks
//
//  Runs of blocks, as "40-47, 52".
//
////////////////////////////////////////////////////////////////////////////////

std::wstring VolumeComparison::FormatBlocks (const vector<uint32_t> & blocks)
{
    std::wstring  text;
    size_t        i    = 0;
    size_t        end  = 0;



    for (i = 0; i < blocks.size(); i = end)
    {
        end = i + 1;

        while (end < blocks.size() && blocks[end] == blocks[end - 1] + 1)
        {
            end++;
        }

        text += (text.empty() ? L"" : L", ") + NumberFormat::FormatInteger (blocks[i]);

        if (end - i > 1)
        {
            text += L"-" + NumberFormat::FormatInteger (blocks[end - 1]);
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::Filter
//
//  The rows the options select: a date only with Dates, a location field
//  only with Location. A Changed file whose entry differs only in fields
//  left out is listed only when its contents differ.
//
////////////////////////////////////////////////////////////////////////////////

VolumeDifferences VolumeComparison::Filter (const VolumeDifferences & all, const VolumeComparisonOptions & options)
{
    VolumeDifferences  filtered = all;



    std::erase_if (filtered.rows, [&options] (DifferenceRow & row) { return !FilterRow (row, options); });

    return filtered;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparison::FilterRow
//
//  False when the row is left out.
//
////////////////////////////////////////////////////////////////////////////////

bool VolumeComparison::FilterRow (DifferenceRow & ioRow, const VolumeComparisonOptions & options)
{
    std::erase_if (ioRow.fields, [&options] (const FieldDifference & field)
    {
        return (field.isDate && !options.isComparingDates) || (field.isLocation && !options.isComparingLocation);
    });

    if (ioRow.kind == VolumeDifferenceKind::Changed && !ioRow.path.empty())
    {
        ioRow.isEntry = !ioRow.fields.empty();

        return ioRow.isEntry || ioRow.isContents;
    }

    if (ioRow.kind == VolumeDifferenceKind::Volume)
    {
        return !ioRow.fields.empty() || !ioRow.blocks.empty() || !ioRow.children.empty();
    }

    return true;
}
