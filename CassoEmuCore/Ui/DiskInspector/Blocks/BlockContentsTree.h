#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsItem
//
//  A row of the Contents tree: the card, a partition, a volume, the
//  container's header, a system area of a volume, a directory, a file, a
//  fork of a file, or a part of a file or a fork. `entry` is
//  a directory's or a file's entry in its volume's map, or a partition's
//  band. A system area or a part covers `count` blocks from `first`, or each
//  of `blocks` for blocks that aren't side by side, as the image numbers
//  them.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockContentsItem
{
    enum class Kind { Card, Partition, Volume, Header, Structure, Directory, File, Fork, Part };

    Kind              kind       = Kind::Volume;
    int               volume     = -1;
    int               entry      = -1;
    std::wstring      name;
    std::wstring      type;
    uint32_t          first      = 0;
    uint32_t          count      = 0;
    vector<uint32_t>  blocks;
    int               parent     = -1;
    int               depth      = 0;
    vector<int>       children;
    bool              isBuilt    = false;     // the children are built
    bool              isExpanded = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTree
//
//  The Contents tab's tree, from the model's maps. A card has its
//  partitions, and an image of one volume starts at the volume. A volume
//  has its system areas, then its directories and files, then the volumes
//  inside it, each under the run of blocks it is in. A file has its catalog
//  entry, its index blocks and its runs of data, under a part for each fork
//  of a file with two. An item's children are built on first use, so a volume of
//  millions of blocks or of tens of thousands of files opens at once. With
//  a search, the rows are each item whose name has the text, without case,
//  with the items above it. Block numbers are the image's, and every number
//  is written by NumberFormat. Pure apart from reading the model.
//
////////////////////////////////////////////////////////////////////////////////

class BlockContentsTree
{
public:
    enum Column { kName, kType, kAux, kBlocks, kEof, kStorage, kKeyBlock, kModified, kColumns };

    struct Run
    {
        uint32_t  first = 0;
        uint32_t  count = 0;
    };

    explicit BlockContentsTree (const BlockInspectorModel * model = nullptr) : m_model (model) {}

    void  SetModel (const BlockInspectorModel * model) { m_model = model; }

    //  Every item built again from the model's maps, with only the top
    //  expanded, and no search.
    void  Build (const std::wstring & cardLabel);

    //  The columns' titles, and whether a column has numbers.
    static vector<std::wstring>  GetColumnTitles ();
    static bool                  IsNumberColumn  (size_t column);

    size_t                     GetItemCount () const         { return m_items.size(); }
    const BlockContentsItem &  GetItem      (int item) const { return m_items[(size_t) item]; }
    bool                       IsItem       (int item) const { return item >= 0 && (size_t) item < m_items.size(); }

    //  The items on screen, in order, and an item's place among them, or -1.
    const vector<int> &  GetRows () const { return m_rows; }
    int                  FindRow (int item) const;

    bool  IsExpandable (int item) const;
    void  SetExpanded  (int item, bool isExpanded);

    //  The search's text; with none, the rows follow each item's expansion.
    void                  SetQuery (const std::wstring & query);
    const std::wstring  & GetQuery () const { return m_query; }

    //  The item a block is part of: its file or directory, a part of its
    //  file when the file is expanded, a system area, or its volume. -1 for
    //  a block outside every volume of an image with no card.
    int  FindItemForBlock (uint32_t block);

    //  The items above an item are expanded, so it is on screen.
    void  Reveal (int item);

    //  The items from the top down to an item.
    vector<int>  GetPath (int item) const;

    //  An item's cells, by Column; the name has no indent.
    vector<std::wstring>  BuildCells (int item) const;

    //  The block a selection of an item makes current, and the blocks it
    //  covers.
    uint32_t          GetFirstBlock (int item) const;
    vector<uint32_t>  GetBlocks     (int item) const;

    //  An item for the status line: a file's or a directory's path, or a
    //  system area's or a part's name with where its blocks are.
    std::wstring  FormatItem (int item) const;

    bool  HasCard () const;

    //  Pure helpers.
    static vector<int>   GetDescendants    (const BlockMap & map, int directory);
    static vector<Run>   FindRuns          (const vector<uint32_t> & blocks);
    static std::wstring  DescribeBlocks    (const vector<uint32_t> & blocks);
    static std::wstring  GetFileSystemName (BlockFileSystem fileSystem);
    static std::wstring  GetStorageName    (const BlockFileEntry & entry);
    std::wstring         GetVolumeName     (int volume) const;

private:
    static constexpr size_t  kMaxRunRows   = 256;
    static constexpr size_t  kMaxIndexRows = 64;

    int                   AddItem             (BlockContentsItem item, int parent);
    void                  BuildChildren       (int item);
    void                  AddVolumeChildren   (int item);
    void                  AddEntryChildren    (int item, int volume, int directory);
    void                  AddFileParts        (int item);
    void                  AddForkParts        (int parent, const vector<uint32_t> & blocks);
    void                  AddContainerHeader  (int parent);
    void                  AddInnerVolumes     (int item);
    int                   FindPartFor         (int item, uint32_t block) const;
    int                   AddPart             (int parent, BlockContentsItem::Kind kind, const std::wstring & name, const vector<uint32_t> & blocks);
    int                   EnsureVolumeItem    (int volume, int parent = -1);
    BlockContentsItem     MakeVolumeItem      (int volume) const;
    int                   EnsureEntryItem     (int volume, int entry);
    const vector<int> &   GetChildEntries     (int volume, int directory);
    void                  RebuildRows         ();
    void                  AddRows             (int item, const vector<bool> & isOnPath);
    bool                  IsCovering          (const BlockContentsItem & item, uint32_t block) const;
    vector<std::wstring>  BuildEntryCells     (const BlockContentsItem & item) const;
    uint32_t              CountEntryBlocks    (int volume, int entry) const;
    vector<int>           GetVolumes          () const;
    vector<int>           FindContainers      (const vector<int> & volumes) const;
    vector<int>           GetPartitionBands   () const;
    static LPCWSTR        GetStructureName    (BlockStructure structure, uint32_t tree);

    const BlockInspectorModel         * m_model                 = nullptr;
    vector<BlockContentsItem>           m_items;
    vector<int>                         m_roots;
    vector<int>                         m_rows;
    vector<int>                         m_volumes;
    vector<int>                         m_containers;                           // for each of m_volumes, the volume it is inside, or -1
    vector<int>                         m_volumeItems;                          // for each volume of the model, its item, or -1
    vector<vector<int>>                 m_entryItems;                           // for each volume, each entry's item, or -1
    vector<vector<vector<int>>>         m_childEntries;                         // for each volume, each directory's entries, the volume directory's first
    std::wstring                        m_query;
    mutable vector<vector<uint32_t>>    m_entryBlocks;                          // for each volume, each entry's block count, counted on first use
    mutable uint32_t                    m_entryBlocksGeneration = UINT32_MAX;   // the map generation m_entryBlocks was counted from
};
