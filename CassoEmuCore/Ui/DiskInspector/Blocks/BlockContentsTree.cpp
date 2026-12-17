#include "Pch.h"

#include "CassoExplorer/Model/AppleFileProperties.h"
#include "Core/NumberFormat.h"
#include "Devices/Disk/Inspector/Blocks/BlockImageFile.h"
#include "Machines/Apple2/Common/ProDosTypeNames.h"
#include "Ui/DiskInspector/Blocks/BlockContentsTree.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::Build
//
//  The card and its partitions, with the volume in each, are built at once.
//  A volume's children are built on first use.
//
////////////////////////////////////////////////////////////////////////////////

void BlockContentsTree::Build (const std::wstring & cardLabel)
{
    int  card  = -1;
    int  count = 0;



    m_items.clear();
    m_roots.clear();
    m_rows.clear();
    m_query.clear();
    m_volumes.clear();
    m_containers.clear();
    m_volumeItems.clear();
    m_entryItems.clear();
    m_childEntries.clear();

    if (m_model == nullptr || !m_model->IsOpen())
    {
        return;
    }

    count = m_model->GetVolumeCount();

    m_volumes    = GetVolumes();
    m_containers = FindContainers (m_volumes);
    m_volumeItems.assign ((size_t) count, -1);
    m_entryItems.assign ((size_t) count, {});
    m_childEntries.assign ((size_t) count, {});

    if (HasCard())
    {
        BlockContentsItem  item;

        item.kind       = BlockContentsItem::Kind::Card;
        item.name       = cardLabel;
        item.count      = m_model->GetBlockCount();
        item.isBuilt    = true;
        item.isExpanded = true;

        card = AddItem (std::move (item), -1);

        AddContainerHeader (card);

        for (int band : GetPartitionBands())
        {
            const BlockBand    & part = m_model->GetBands()[(size_t) band];
            BlockContentsItem    node;
            int                  at   = -1;

            node.kind    = BlockContentsItem::Kind::Partition;
            node.entry   = band;
            node.name    = part.label;
            node.first   = part.first;
            node.count   = part.count;
            node.isBuilt = true;

            at = AddItem (std::move (node), card);

            if (part.volume >= 0 && part.volume < count)
            {
                (void) EnsureVolumeItem (part.volume, at);
            }
        }
    }

    //  A volume no partition has, such as the one volume of an image.
    for (size_t i = 0; i < m_volumes.size(); i++)
    {
        if (m_containers[i] < 0 && m_volumeItems[(size_t) m_volumes[i]] < 0)
        {
            (void) EnsureVolumeItem (m_volumes[i], card);
        }
    }

    if (card < 0 && !m_roots.empty())
    {
        BuildChildren (m_roots[0]);
        m_items[(size_t) m_roots[0]].isExpanded = true;
    }

    RebuildRows();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::GetColumnTitles
//
////////////////////////////////////////////////////////////////////////////////

vector<std::wstring> BlockContentsTree::GetColumnTitles()
{
    return { L"Name", L"Type", L"Aux", L"Blocks", L"EOF", L"Storage", L"Key block", L"Modified" };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::IsNumberColumn
//
////////////////////////////////////////////////////////////////////////////////

bool BlockContentsTree::IsNumberColumn (size_t column)
{
    return column == kBlocks || column == kEof || column == kKeyBlock;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::AddItem
//
////////////////////////////////////////////////////////////////////////////////

int BlockContentsTree::AddItem (BlockContentsItem item, int parent)
{
    int  index = (int) m_items.size();



    item.parent = parent;
    item.depth  = parent < 0 ? 0 : m_items[(size_t) parent].depth + 1;

    m_items.push_back (std::move (item));

    if (parent >= 0)
    {
        m_items[(size_t) parent].children.push_back (index);
    }
    else
    {
        m_roots.push_back (index);
    }

    return index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::EnsureVolumeItem
//
//  A volume inside another is built with the other's children; any other
//  is under `parent`.
//
////////////////////////////////////////////////////////////////////////////////

int BlockContentsTree::EnsureVolumeItem (int volume, int parent)
{
    BlockContentsItem  item;
    auto               found     = std::find (m_volumes.begin(), m_volumes.end(), volume);
    int                container = -1;



    if (volume < 0 || (size_t) volume >= m_volumeItems.size() || found == m_volumes.end())
    {
        return -1;
    }

    if (m_volumeItems[(size_t) volume] >= 0)
    {
        return m_volumeItems[(size_t) volume];
    }

    container = m_containers[(size_t) (found - m_volumes.begin())];

    if (container >= 0 && container != volume)
    {
        BuildChildren (EnsureVolumeItem (container));
        return m_volumeItems[(size_t) volume];
    }

    item = MakeVolumeItem (volume);

    m_volumeItems[(size_t) volume] = AddItem (std::move (item), parent);

    return m_volumeItems[(size_t) volume];
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::MakeVolumeItem
//
////////////////////////////////////////////////////////////////////////////////

BlockContentsItem BlockContentsTree::MakeVolumeItem (int volume) const
{
    BlockContentsItem  item;



    item.kind   = BlockContentsItem::Kind::Volume;
    item.volume = volume;
    item.name   = GetVolumeName (volume);
    item.type   = GetFileSystemName (m_model->GetVolumeMap (volume).fileSystem);
    item.first  = m_model->GetVolumeFirst (volume);
    item.count  = m_model->GetVolumeSize (volume);

    return item;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::BuildChildren
//
////////////////////////////////////////////////////////////////////////////////

void BlockContentsTree::BuildChildren (int item)
{
    if (!IsItem (item) || m_items[(size_t) item].isBuilt)
    {
        return;
    }

    m_items[(size_t) item].isBuilt = true;

    switch (m_items[(size_t) item].kind)
    {
        case BlockContentsItem::Kind::Volume:
            AddVolumeChildren (item);
            break;

        case BlockContentsItem::Kind::Directory:
            AddEntryChildren (item, m_items[(size_t) item].volume, m_items[(size_t) item].entry);
            break;

        case BlockContentsItem::Kind::File:
            AddFileParts (item);
            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::AddVolumeChildren
//
//  The volume's system areas outside its files: for the image's top
//  volume, its container's header; the boot blocks, the volume directory
//  and the bitmap. Then its directories and files, then the volumes inside
//  it, such as DOS Master's volumes in a ProDOS volume, each under the run
//  of blocks it is in.
//
////////////////////////////////////////////////////////////////////////////////

void BlockContentsTree::AddVolumeChildren (int item)
{
    int                                                     volume = m_items[(size_t) item].volume;
    const BlockMap                                        & map    = m_model->GetVolumeMap (volume);
    uint32_t                                                first  = m_model->GetVolumeFirst (volume);
    std::map<std::pair<int, uint32_t>, vector<uint32_t>>    parts;
    uint32_t                                                block  = 0;
    int                                                     added  = -1;



    if (m_items[(size_t) item].parent < 0)
    {
        AddContainerHeader (item);
    }

    for (block = 0; block < map.GetBlockCount(); block++)
    {
        const BlockMapEntry  & entry = map.blocks[block];

        if (entry.owners.empty() && GetStructureName (entry.structure, entry.tree) != nullptr)
        {
            parts[{ (int) entry.structure, entry.structure == BlockStructure::HfsNode ? entry.tree : 0 }].push_back (first + block);
        }
    }

    for (const auto & [key, blocks] : parts)
    {
        BlockStructure  structure = (BlockStructure) key.first;

        added = AddPart (item, BlockContentsItem::Kind::Structure, GetStructureName (structure, key.second), blocks);

        if (structure == BlockStructure::BootLoader || structure == BlockStructure::HfsBootBlock)
        {
            m_items[(size_t) added].type = map.bootLoader;
        }
    }

    AddEntryChildren (item, volume, -1);

    AddInnerVolumes (item);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::AddContainerHeader
//
//  The 2IMG or Disk Copy 4.2 header the image's blocks are inside. It is
//  bytes of the file before the first block, so it has no blocks.
//
////////////////////////////////////////////////////////////////////////////////

void BlockContentsTree::AddContainerHeader (int parent)
{
    BlockContentsItem     item;
    BlockContainerKind    kind = m_model->GetFile().GetKind();



    if (kind == BlockContainerKind::Raw || m_model->GetFile().GetHeader().empty())
    {
        return;
    }

    item.kind    = BlockContentsItem::Kind::Header;
    item.volume  = m_items[(size_t) parent].volume;
    item.name    = kind == BlockContainerKind::TwoImg ? L"2IMG header" : L"Disk Copy 4.2 header";
    item.type    = NumberFormat::FormatInteger ((int64_t) m_model->GetFile().GetHeader().size()) + L" bytes";
    item.isBuilt = true;

    (void) AddItem (std::move (item), parent);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::AddInnerVolumes
//
//  Each volume inside this one is under the row of the blocks it is in:
//  the outer volume's entry for the partition, which the model adds as a
//  file, or else a row for the run of the outer volume's blocks that no
//  file or system area has. Inner volumes in the same run share its row.
//
////////////////////////////////////////////////////////////////////////////////

void BlockContentsTree::AddInnerVolumes (int item)
{
    int                                             volume = m_items[(size_t) item].volume;
    const BlockMap                                & map    = m_model->GetVolumeMap (volume);
    uint32_t                                        first  = m_model->GetVolumeFirst (volume);
    std::map<std::pair<uint32_t, uint32_t>, int>    runs;
    uint32_t                                        start  = 0;
    uint32_t                                        end    = 0;
    int                                             row    = -1;
    vector<uint32_t>                                blocks;



    auto  isLoose = [&map] (uint32_t at)
    {
        return at < map.GetBlockCount() && map.blocks[at].owners.empty() && GetStructureName (map.blocks[at].structure, map.blocks[at].tree) == nullptr;
    };

    for (size_t i = 0; i < m_volumes.size(); i++)
    {
        if (m_containers[i] != volume || m_volumeItems[(size_t) m_volumes[i]] >= 0)
        {
            continue;
        }

        start = m_model->GetVolumeFirst (m_volumes[i]) - first;
        end   = start;
        row   = start < map.GetBlockCount() && !map.blocks[start].owners.empty() ? EnsureEntryItem (volume, map.blocks[start].owners[0]) : -1;

        if (row >= 0)
        {
            BuildChildren (row);
            m_volumeItems[(size_t) m_volumes[i]] = AddItem (MakeVolumeItem (m_volumes[i]), row);
            continue;
        }

        row = item;

        while (start > 0 && isLoose (start - 1) && isLoose (start))
        {
            start--;
        }

        while (isLoose (end))
        {
            end++;
        }

        if (end > start)
        {
            auto  found = runs.find ({ start, end });

            if (found == runs.end())
            {
                blocks.resize (end - start);
                std::iota (blocks.begin(), blocks.end(), first + start);
                found = runs.emplace (std::pair<uint32_t, uint32_t> { start, end }, AddPart (item, BlockContentsItem::Kind::Structure, DescribeBlocks (blocks), blocks)).first;
            }

            row = found->second;
        }

        m_volumeItems[(size_t) m_volumes[i]] = AddItem (MakeVolumeItem (m_volumes[i]), row);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::GetChildEntries
//
//  The entries in each directory, from one pass over the volume's entries
//  on first use.
//
////////////////////////////////////////////////////////////////////////////////

const vector<int> & BlockContentsTree::GetChildEntries (int volume, int directory)
{
    static const vector<int>  s_kNone;



    vector<vector<int>>  & lists = m_childEntries[(size_t) volume];
    const BlockMap       & map   = m_model->GetVolumeMap (volume);



    if (lists.empty())
    {
        lists.assign (map.entries.size() + 1, {});

        for (int i = 0; i < (int) map.entries.size(); i++)
        {
            int  parent = map.entries[(size_t) i].parent;

            if (parent != i && parent >= -1 && parent < (int) map.entries.size())
            {
                lists[(size_t) (parent + 1)].push_back (i);
            }
        }
    }

    return directory + 1 >= 0 && (size_t) (directory + 1) < lists.size() ? lists[(size_t) (directory + 1)] : s_kNone;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::AddEntryChildren
//
//  A directory's directories, then its files.
//
////////////////////////////////////////////////////////////////////////////////

void BlockContentsTree::AddEntryChildren (int item, int volume, int directory)
{
    const BlockMap     & map     = m_model->GetVolumeMap (volume);
    const vector<int>  & entries = GetChildEntries (volume, directory);
    vector<int>        & known   = m_entryItems[(size_t) volume];



    if (known.empty())
    {
        known.assign (map.entries.size(), -1);
    }

    for (bool isDirectory : { true, false })
    {
        for (int entry : entries)
        {
            const BlockFileEntry  & e = map.entries[(size_t) entry];
            BlockContentsItem       child;

            if (e.isDirectory != isDirectory || known[(size_t) entry] >= 0)
            {
                continue;
            }

            child.kind   = isDirectory ? BlockContentsItem::Kind::Directory : BlockContentsItem::Kind::File;
            child.volume = volume;
            child.entry  = entry;
            child.name   = e.name;

            known[(size_t) entry] = AddItem (std::move (child), item);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::AddFileParts
//
//  The block with the file's catalog entry, then its blocks. A file with a
//  resource fork has its extended key block, then a part for each fork
//  with that fork's blocks under it.
//
////////////////////////////////////////////////////////////////////////////////

void BlockContentsTree::AddFileParts (int item)
{
    int                                 volume = m_items[(size_t) item].volume;
    int                                 file   = m_items[(size_t) item].entry;
    const BlockMap                    & map    = m_model->GetVolumeMap (volume);
    const BlockFileEntry              & entry  = map.entries[(size_t) file];
    uint32_t                            first  = m_model->GetVolumeFirst (volume);
    std::array<vector<uint32_t>, 2>     forks;
    vector<uint32_t>                    all;
    int                                 part   = -1;



    if (entry.entryBlock != BlockFileEntry::kNoBlock && entry.entryBlock < map.GetBlockCount())
    {
        (void) AddPart (item, BlockContentsItem::Kind::Part, L"Catalog entry", { first + entry.entryBlock });
    }

    for (uint32_t block : map.GetBlocksOf (file))
    {
        if (map.blocks[block].structure == BlockStructure::ProDosExtendedKey)
        {
            (void) AddPart (item, BlockContentsItem::Kind::Part, L"Extended key block", { first + block });
            continue;
        }

        forks[map.blocks[block].tree != BlockMapEntry::kDataFork ? BlockMapEntry::kResourceFork : BlockMapEntry::kDataFork].push_back (block);
    }

    if (forks[BlockMapEntry::kResourceFork].empty())
    {
        AddForkParts (item, forks[BlockMapEntry::kDataFork]);
        return;
    }

    for (uint32_t fork : { BlockMapEntry::kDataFork, BlockMapEntry::kResourceFork })
    {
        all.clear();

        for (uint32_t block : forks[fork])
        {
            all.push_back (first + block);
        }

        part = AddPart (item, BlockContentsItem::Kind::Fork, fork == BlockMapEntry::kDataFork ? L"Data fork" : L"Resource fork", all);
        AddForkParts (part, forks[fork]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::AddForkParts
//
//  A fork's index blocks, then its runs of data, from its blocks in the
//  volume. The parts stop at kMaxIndexRows and kMaxRunRows.
//
////////////////////////////////////////////////////////////////////////////////

void BlockContentsTree::AddForkParts (int parent, const vector<uint32_t> & blocks)
{
    int                 volume  = m_items[(size_t) parent].volume;
    const BlockMap    & map     = m_model->GetVolumeMap (volume);
    uint32_t            first   = m_model->GetVolumeFirst (volume);
    vector<uint32_t>    data;
    vector<Run>         runs;
    size_t              indexes = 0;
    size_t              i       = 0;



    for (uint32_t block : blocks)
    {
        BlockStructure  structure = map.blocks[block].structure;
        LPCWSTR         label     = structure == BlockStructure::ProDosMasterIndex ? L"Master index block"
                                  : structure == BlockStructure::ProDosIndex       ? L"Index block"
                                  : nullptr;

        if (label == nullptr)
        {
            data.push_back (first + block);
        }
        else if (indexes < kMaxIndexRows)
        {
            (void) AddPart (parent, BlockContentsItem::Kind::Part, label, { first + block });
            indexes++;
        }
    }

    runs = FindRuns (data);

    for (i = 0; i < runs.size() && i < kMaxRunRows; i++)
    {
        vector<uint32_t>  run (runs[i].count);

        std::iota (run.begin(), run.end(), runs[i].first);
        (void) AddPart (parent, BlockContentsItem::Kind::Part, L"Extent " + NumberFormat::FormatInteger ((int64_t) i + 1), run);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::AddPart
//
//  Blocks side by side are stored as a run.
//
////////////////////////////////////////////////////////////////////////////////

int BlockContentsTree::AddPart (int parent, BlockContentsItem::Kind kind, const std::wstring & name, const vector<uint32_t> & blocks)
{
    BlockContentsItem  item;
    vector<Run>        runs = FindRuns (blocks);



    item.kind    = kind;
    item.volume  = m_items[(size_t) parent].volume;
    item.name    = name;
    item.first   = blocks.empty() ? 0 : blocks[0];
    item.isBuilt = true;

    if (runs.size() == 1)
    {
        item.count = runs[0].count;
    }
    else
    {
        item.blocks = blocks;
    }

    return AddItem (std::move (item), parent);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::EnsureEntryItem
//
//  The directories above an entry are built down to it. A broken catalog
//  can loop, so the walk is no longer than the entries.
//
////////////////////////////////////////////////////////////////////////////////

int BlockContentsTree::EnsureEntryItem (int volume, int entry)
{
    const BlockMap  & map    = m_model->GetVolumeMap (volume);
    vector<int>       chain;
    int               at     = entry;
    int               parent = EnsureVolumeItem (volume);



    if (parent < 0 || entry < 0 || (size_t) entry >= map.entries.size())
    {
        return -1;
    }

    while (at >= 0 && (size_t) at < map.entries.size() && chain.size() <= map.entries.size())
    {
        chain.push_back (at);
        at = map.entries[(size_t) at].parent;
    }

    for (auto it = chain.rbegin(); it != chain.rend() && parent >= 0; ++it)
    {
        BuildChildren (parent);

        parent = m_entryItems[(size_t) volume].empty() ? -1 : m_entryItems[(size_t) volume][(size_t) *it];
    }

    return parent;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::IsExpandable
//
////////////////////////////////////////////////////////////////////////////////

bool BlockContentsTree::IsExpandable (int item) const
{
    if (!IsItem (item))
    {
        return false;
    }

    if (m_items[(size_t) item].isBuilt)
    {
        return !m_items[(size_t) item].children.empty();
    }

    return m_items[(size_t) item].kind != BlockContentsItem::Kind::Structure && m_items[(size_t) item].kind != BlockContentsItem::Kind::Part;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::SetExpanded
//
////////////////////////////////////////////////////////////////////////////////

void BlockContentsTree::SetExpanded (int item, bool isExpanded)
{
    if (!IsItem (item))
    {
        return;
    }

    if (isExpanded)
    {
        BuildChildren (item);
    }

    m_items[(size_t) item].isExpanded = isExpanded;

    RebuildRows();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::SetQuery
//
////////////////////////////////////////////////////////////////////////////////

void BlockContentsTree::SetQuery (const std::wstring & query)
{
    m_query = query;
    RebuildRows();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::RebuildRows
//
//  Without a search, each expanded item's children are on screen. With
//  one, each entry whose name has the text is built, and it and the items
//  above it are on screen, whether expanded or not.
//
////////////////////////////////////////////////////////////////////////////////

void BlockContentsTree::RebuildRows()
{
    std::wstring  lower = m_query;
    std::wstring  name;
    vector<bool>  isOnPath;
    int           item  = -1;



    m_rows.clear();

    if (!m_query.empty())
    {
        std::transform (lower.begin(), lower.end(), lower.begin(), ::towlower);

        for (int volume : m_volumes)
        {
            const BlockMap  & map = m_model->GetVolumeMap (volume);

            for (int entry = 0; entry < (int) map.entries.size(); entry++)
            {
                name = map.entries[(size_t) entry].name;
                std::transform (name.begin(), name.end(), name.begin(), ::towlower);

                if (name.find (lower) == std::wstring::npos)
                {
                    continue;
                }

                item = EnsureEntryItem (volume, entry);
                isOnPath.resize (m_items.size(), false);

                while (item >= 0 && !isOnPath[(size_t) item])
                {
                    isOnPath[(size_t) item] = true;
                    item                = m_items[(size_t) item].parent;
                }
            }
        }

        isOnPath.resize (m_items.size(), false);
    }

    for (int root : m_roots)
    {
        AddRows (root, isOnPath);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::AddRows
//
////////////////////////////////////////////////////////////////////////////////

void BlockContentsTree::AddRows (int item, const vector<bool> & isOnPath)
{
    bool  isSearch = !m_query.empty();



    if (isSearch && !isOnPath[(size_t) item])
    {
        return;
    }

    m_rows.push_back (item);

    if (!isSearch && !m_items[(size_t) item].isExpanded)
    {
        return;
    }

    for (int child : m_items[(size_t) item].children)
    {
        AddRows (child, isOnPath);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::FindRow
//
////////////////////////////////////////////////////////////////////////////////

int BlockContentsTree::FindRow (int item) const
{
    auto  found = std::find (m_rows.begin(), m_rows.end(), item);



    return found == m_rows.end() ? -1 : (int) (found - m_rows.begin());
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::FindItemForBlock
//
////////////////////////////////////////////////////////////////////////////////

int BlockContentsTree::FindItemForBlock (uint32_t block)
{
    int               volume = m_model != nullptr && m_model->IsOpen() ? m_model->FindVolume (block) : -1;
    int               item   = EnsureVolumeItem (volume);
    const BlockMap  * map    = item >= 0 ? &m_model->GetVolumeMap (volume) : nullptr;
    int               entry  = -1;
    uint32_t          inner  = 0;



    if (map == nullptr)
    {
        return m_roots.empty() ? -1 : m_roots[0];
    }

    inner = block - m_model->GetVolumeFirst (volume);
    entry = inner < map->GetBlockCount() && !map->blocks[inner].owners.empty() ? map->blocks[inner].owners[0] : -1;

    if (entry >= 0 && (size_t) entry < map->entries.size())
    {
        item = EnsureEntryItem (volume, entry);

        //  An expanded file has the part with the block selected.
        return item >= 0 ? FindPartFor (item, block) : m_volumeItems[(size_t) volume];
    }

    BuildChildren (item);

    for (int child : m_items[(size_t) item].children)
    {
        if (m_items[(size_t) child].kind == BlockContentsItem::Kind::Structure && IsCovering (m_items[(size_t) child], block))
        {
            return child;
        }
    }

    return item;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::FindPartFor
//
//  The deepest open part under an item that covers a block, or the item.
//
////////////////////////////////////////////////////////////////////////////////

int BlockContentsTree::FindPartFor (int item, uint32_t block) const
{
    if (!m_items[(size_t) item].isExpanded)
    {
        return item;
    }

    for (int child : m_items[(size_t) item].children)
    {
        if (IsCovering (m_items[(size_t) child], block))
        {
            return FindPartFor (child, block);
        }
    }

    return item;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::IsCovering
//
////////////////////////////////////////////////////////////////////////////////

bool BlockContentsTree::IsCovering (const BlockContentsItem & item, uint32_t block) const
{
    if (item.count > 0)
    {
        return block >= item.first && block - item.first < item.count;
    }

    return std::find (item.blocks.begin(), item.blocks.end(), block) != item.blocks.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::Reveal
//
////////////////////////////////////////////////////////////////////////////////

void BlockContentsTree::Reveal (int item)
{
    if (!IsItem (item))
    {
        return;
    }

    for (int at = m_items[(size_t) item].parent; at >= 0; at = m_items[(size_t) at].parent)
    {
        BuildChildren (at);
        m_items[(size_t) at].isExpanded = true;
    }

    RebuildRows();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::GetPath
//
////////////////////////////////////////////////////////////////////////////////

vector<int> BlockContentsTree::GetPath (int item) const
{
    vector<int>  path;



    for (int at = item; IsItem (at) && path.size() <= m_items.size(); at = m_items[(size_t) at].parent)
    {
        path.push_back (at);
    }

    std::reverse (path.begin(), path.end());

    return path;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::BuildCells
//
////////////////////////////////////////////////////////////////////////////////

vector<std::wstring> BlockContentsTree::BuildCells (int item) const
{
    vector<std::wstring>        cells (kColumns);
    const BlockContentsItem  &  it    = m_items[(size_t) item];
    vector<uint32_t>            all;



    if (it.kind == BlockContentsItem::Kind::Directory || it.kind == BlockContentsItem::Kind::File)
    {
        return BuildEntryCells (it);
    }

    cells[kName] = it.name;
    cells[kType] = it.type;

    if (it.kind == BlockContentsItem::Kind::Structure || it.kind == BlockContentsItem::Kind::Part)
    {
        all = GetBlocks (item);

        cells[kBlocks]   = NumberFormat::FormatInteger ((int64_t) all.size());
        cells[kKeyBlock] = all.empty() ? std::wstring() : NumberFormat::FormatInteger (all[0]);
    }
    else
    {
        cells[kBlocks] = NumberFormat::FormatInteger (it.count);
    }

    return cells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::CountEntryBlocks
//
//  The number of blocks an entry uses. One pass over a volume's map counts
//  every entry's blocks, so a list of thousands of files on a large volume
//  doesn't read the whole map once per row.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BlockContentsTree::CountEntryBlocks (int volume, int entry) const
{
    const BlockMap    & map    = m_model->GetVolumeMap (volume);
    vector<uint32_t>  * counts = nullptr;



    if (m_entryBlocksGeneration != m_model->GetMapGeneration())
    {
        m_entryBlocksGeneration = m_model->GetMapGeneration();
        m_entryBlocks.clear();
    }

    if ((size_t) volume >= m_entryBlocks.size())
    {
        m_entryBlocks.resize ((size_t) volume + 1);
    }

    counts = &m_entryBlocks[(size_t) volume];

    //  One more count than entries, so a volume without entries is counted
    //  once too.
    if (counts->empty())
    {
        counts->assign (map.entries.size() + 1, 0);

        for (uint32_t block = 0, total = map.GetBlockCount(); block < total; block++)
        {
            const BlockOwners  & owners = map.blocks.data()[block].owners;

            for (const int * owner = owners.begin(); owner != owners.end(); owner++)
            {
                //  An owner listed twice for a block counts once.
                if (*owner >= 0 && (size_t) *owner < map.entries.size() && std::find (owners.begin(), owner, *owner) == owner)
                {
                    (*counts)[(size_t) *owner]++;
                }
            }
        }
    }

    return entry >= 0 && (size_t) entry < map.entries.size() ? (*counts)[(size_t) entry] : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::BuildEntryCells
//
//  A ProDOS entry has its type, aux type, EOF, storage and date; another
//  file system's has its name, blocks and key block.
//
////////////////////////////////////////////////////////////////////////////////

vector<std::wstring> BlockContentsTree::BuildEntryCells (const BlockContentsItem & item) const
{
    const BlockMap        & map      = m_model->GetVolumeMap (item.volume);
    const BlockFileEntry  & e        = map.entries[(size_t) item.entry];
    uint32_t                first    = m_model->GetVolumeFirst (item.volume);
    bool                    isProDos = map.fileSystem == BlockFileSystem::ProDos || map.fileSystem == BlockFileSystem::Sos;
    bool                    hasKey   = e.keyBlock != BlockFileEntry::kNoBlock && e.keyBlock < map.GetBlockCount();
    vector<std::wstring>    cells (kColumns);



    cells[kName]     = e.name;
    cells[kBlocks]   = NumberFormat::FormatInteger ((int64_t) CountEntryBlocks (item.volume, item.entry));
    cells[kKeyBlock] = hasKey ? NumberFormat::FormatInteger (first + e.keyBlock) : std::wstring();

    if (isProDos)
    {
        cells[kType]     = ProDosTypeNames::Format (e.isDirectory ? (Byte) 0x0F : e.type);
        cells[kAux]      = e.isDirectory ? std::wstring() : std::format (L"${:04X}", e.aux);
        cells[kEof]      = e.isDirectory ? std::wstring() : NumberFormat::FormatInteger (e.eof);
        cells[kStorage]  = GetStorageName (e);
        cells[kModified] = AppleFileProperties::FormatDate (e.date, e.time);
    }
    else if (e.isDirectory)
    {
        cells[kType] = L"Directory";
    }

    return cells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::GetFirstBlock
//
//  A file's or a directory's key block, a volume's or a partition's first,
//  or the first block a system area or a part covers.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BlockContentsTree::GetFirstBlock (int item) const
{
    const BlockContentsItem  * it     = IsItem (item) ? &m_items[(size_t) item] : nullptr;
    const BlockMap           * map    = nullptr;
    uint32_t                   first  = 0;
    uint32_t                   key    = BlockFileEntry::kNoBlock;
    vector<uint32_t>           blocks;



    if (it == nullptr)
    {
        return 0;
    }

    if (it->kind != BlockContentsItem::Kind::Directory && it->kind != BlockContentsItem::Kind::File)
    {
        return it->count > 0 || it->blocks.empty() ? it->first : it->blocks[0];
    }

    map   = &m_model->GetVolumeMap (it->volume);
    first = m_model->GetVolumeFirst (it->volume);
    key   = map->entries[(size_t) it->entry].keyBlock;

    if (key != BlockFileEntry::kNoBlock && key < map->GetBlockCount())
    {
        return first + key;
    }

    blocks = map->GetBlocksOf (it->entry);

    return blocks.empty() ? first : first + blocks[0];
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::GetBlocks
//
//  A file's and a directory's blocks are the entry's; the card has no blocks.
//
////////////////////////////////////////////////////////////////////////////////

vector<uint32_t> BlockContentsTree::GetBlocks (int item) const
{
    const BlockContentsItem  * it     = IsItem (item) ? &m_items[(size_t) item] : nullptr;
    vector<uint32_t>           blocks;
    uint32_t                   first  = 0;



    if (it == nullptr || it->kind == BlockContentsItem::Kind::Card)
    {
        return blocks;
    }

    if (it->kind == BlockContentsItem::Kind::Directory || it->kind == BlockContentsItem::Kind::File)
    {
        first  = m_model->GetVolumeFirst (it->volume);
        blocks = m_model->GetVolumeMap (it->volume).GetBlocksOf (it->entry);

        for (uint32_t & block : blocks)
        {
            block += first;
        }

        return blocks;
    }

    if (it->count > 0)
    {
        blocks.resize (it->count);
        std::iota (blocks.begin(), blocks.end(), it->first);
        return blocks;
    }

    return it->blocks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::FormatItem
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockContentsTree::FormatItem (int item) const
{
    const BlockContentsItem  * it = IsItem (item) ? &m_items[(size_t) item] : nullptr;



    if (it == nullptr)
    {
        return std::wstring();
    }

    switch (it->kind)
    {
        case BlockContentsItem::Kind::Directory:
        case BlockContentsItem::Kind::File:
            return m_model->GetVolumeMap (it->volume).files[(size_t) it->entry];

        case BlockContentsItem::Kind::Structure:
        case BlockContentsItem::Kind::Part:
            return it->name + L", " + DescribeBlocks (GetBlocks (item));

        default:
            break;
    }

    return it->name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::GetVolumes
//
//  The volumes in the order of their partitions, after a volume the
//  partitions are inside, or the one volume of an image with none.
//
////////////////////////////////////////////////////////////////////////////////

vector<int> BlockContentsTree::GetVolumes() const
{
    vector<int>  volumes;



    if (m_model == nullptr || !m_model->IsOpen())
    {
        return volumes;
    }

    for (const BlockBand & band : m_model->GetBands())
    {
        if (!band.isMap && band.volume >= 0 && band.volume < m_model->GetVolumeCount())
        {
            volumes.push_back (band.volume);
        }
    }

    //  A file system over the whole image that the partitions are inside, as
    //  DOS Master's ProDOS volume, is volume 0 and no partition's.
    if (m_model->GetVolumeCount() > 0 && !m_model->IsSectorVolume (0) && std::find (volumes.begin(), volumes.end(), 0) == volumes.end()
        && (volumes.empty() || (m_model->GetVolumeFirst (0) == 0 && m_model->GetVolumeSize (0) == m_model->GetBlockCount())))
    {
        volumes.insert (volumes.begin(), 0);
    }

    return volumes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::HasCard
//
////////////////////////////////////////////////////////////////////////////////

bool BlockContentsTree::HasCard() const
{
    size_t  count = 0;



    if (m_model == nullptr || !m_model->IsOpen())
    {
        return false;
    }

    for (const BlockBand & band : m_model->GetBands())
    {
        count += (!band.isMap && !band.isNested && band.volume >= 0) ? 1 : 0;
    }

    return count > 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::FindContainers
//
//  For each volume, the smallest other volume whose blocks include its
//  blocks, or -1.
//
////////////////////////////////////////////////////////////////////////////////

vector<int> BlockContentsTree::FindContainers (const vector<int> & volumes) const
{
    vector<int>  containers (volumes.size(), -1);
    uint32_t     first      = 0;
    uint32_t     end        = 0;
    uint32_t     outerFirst = 0;
    uint32_t     outerEnd   = 0;
    uint32_t     best       = 0;



    for (size_t i = 0; i < volumes.size(); i++)
    {
        first = m_model->GetVolumeFirst (volumes[i]);
        end   = first + m_model->GetVolumeSize (volumes[i]);
        best  = UINT32_MAX;

        for (size_t j = 0; j < volumes.size(); j++)
        {
            outerFirst = m_model->GetVolumeFirst (volumes[j]);
            outerEnd   = outerFirst + m_model->GetVolumeSize (volumes[j]);

            if (j != i && outerFirst <= first && end <= outerEnd && outerEnd - outerFirst > end - first && outerEnd - outerFirst < best)
            {
                containers[i] = volumes[j];
                best          = outerEnd - outerFirst;
            }
        }
    }

    return containers;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::GetPartitionBands
//
//  The partitions the card has, as band indexes: the bands of the
//  partition map or layout, not a volume inside another volume.
//
////////////////////////////////////////////////////////////////////////////////

vector<int> BlockContentsTree::GetPartitionBands() const
{
    vector<int>                 bands;
    const vector<BlockBand>  &  all      = m_model->GetBands();
    bool                        isInside = false;



    if (!HasCard())
    {
        return bands;
    }

    for (size_t i = 0; i < all.size(); i++)
    {
        auto  found = std::find (m_volumes.begin(), m_volumes.end(), all[i].volume);

        isInside = found != m_volumes.end() && m_containers[(size_t) (found - m_volumes.begin())] >= 0;

        if (!all[i].isMap && !all[i].isNested && !isInside)
        {
            bands.push_back ((int) i);
        }
    }

    return bands;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::GetDescendants
//
////////////////////////////////////////////////////////////////////////////////

vector<int> BlockContentsTree::GetDescendants (const BlockMap & map, int directory)
{
    vector<int>  found   = { directory };
    size_t       visited = 0;



    while (visited < found.size() && found.size() <= map.entries.size())
    {
        for (int i = 0; i < (int) map.entries.size(); i++)
        {
            if (map.entries[(size_t) i].parent == found[visited] && i != found[visited])
            {
                found.push_back (i);
            }
        }

        visited++;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::FindRuns
//
////////////////////////////////////////////////////////////////////////////////

vector<BlockContentsTree::Run> BlockContentsTree::FindRuns (const vector<uint32_t> & blocks)
{
    vector<Run>  runs;



    for (uint32_t block : blocks)
    {
        if (!runs.empty() && runs.back().first + runs.back().count == block)
        {
            runs.back().count++;
        }
        else
        {
            runs.push_back ({ block, 1 });
        }
    }

    return runs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::DescribeBlocks
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockContentsTree::DescribeBlocks (const vector<uint32_t> & blocks)
{
    vector<Run>  runs = FindRuns (blocks);



    if (blocks.empty())
    {
        return std::wstring();
    }

    if (blocks.size() == 1)
    {
        return L"Block " + NumberFormat::FormatInteger (blocks[0]);
    }

    if (runs.size() == 1)
    {
        return L"Blocks " + NumberFormat::FormatInteger (runs[0].first) + L" to " + NumberFormat::FormatInteger (runs[0].first + runs[0].count - 1);
    }

    return NumberFormat::FormatInteger ((int64_t) blocks.size()) + L" blocks in " + NumberFormat::FormatInteger ((int64_t) runs.size()) + L" runs";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::GetFileSystemName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockContentsTree::GetFileSystemName (BlockFileSystem fileSystem)
{
    switch (fileSystem)
    {
        case BlockFileSystem::ProDos: return L"ProDOS";
        case BlockFileSystem::Sos:    return L"SOS";
        case BlockFileSystem::Pascal: return L"Apple Pascal";
        case BlockFileSystem::Hfs:    return L"HFS";
        case BlockFileSystem::Dos33:  return L"DOS 3.3";
        case BlockFileSystem::Cpm:    return L"CP/M";
        case BlockFileSystem::None:   break;
    }

    return L"No standard file system";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::GetStorageName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockContentsTree::GetStorageName (const BlockFileEntry & entry)
{
    static constexpr Byte  kSeedling = 0x1;
    static constexpr Byte  kSapling  = 0x2;
    static constexpr Byte  kTree     = 0x3;
    static constexpr Byte  kExtended = 0x5;



    if (entry.isDirectory)
    {
        return L"Directory";
    }

    switch (entry.storage)
    {
        case kSeedling: return L"Seedling";
        case kSapling:  return L"Sapling";
        case kTree:     return L"Tree";
        case kExtended: return L"Extended, with a resource fork";
        default:        break;
    }

    return std::format (L"${:X}", entry.storage);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::GetVolumeName
//
//  The name in the volume's header, or the partition's label where the
//  header's name is empty.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockContentsTree::GetVolumeName (int volume) const
{
    const BlockMap  & map = m_model->GetVolumeMap (volume);



    if (!map.volumeName.empty())
    {
        return map.volumeName;
    }

    for (const BlockBand & band : m_model->GetBands())
    {
        if (band.volume == volume && !band.label.empty())
        {
            return band.label;
        }
    }

    return L"Untitled";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree::GetStructureName
//
//  The name of a system area the volume has outside its files, or null.
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR BlockContentsTree::GetStructureName (BlockStructure structure, uint32_t tree)
{
    constexpr uint32_t  kCatalogTree = 4;
    constexpr uint32_t  kExtentsTree = 3;



    switch (structure)
    {
        case BlockStructure::BootLoader:                  return L"Boot blocks";
        case BlockStructure::ProDosDirectory:             return L"Volume directory";
        case BlockStructure::ProDosBitmap:                return L"Volume bitmap";
        case BlockStructure::PascalDirectory:             return L"Directory";
        case BlockStructure::HfsBootBlock:                return L"Boot blocks";
        case BlockStructure::HfsMasterDirectory:          return L"Master directory block";
        case BlockStructure::HfsAlternateMasterDirectory: return L"Alternate master directory block";
        case BlockStructure::HfsVolumeBitmap:             return L"Volume bitmap";
        case BlockStructure::HfsNode:                     return tree == kCatalogTree ? L"Catalog file" : tree == kExtentsTree ? L"Extents file" : L"B-tree nodes";
        case BlockStructure::Dos33Vtoc:                   return L"VTOC";
        case BlockStructure::Dos33Catalog:                return L"Catalog";
        case BlockStructure::CpmDirectory:                return L"Directory";
        default:                                          break;
    }

    return nullptr;
}
