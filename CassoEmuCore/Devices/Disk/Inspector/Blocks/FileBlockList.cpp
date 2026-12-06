#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/FileBlockList.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FileBlockList::Make
//
//  The walk of each file system marks a data block with its fork, nonzero
//  for the resource fork, and its number in the fork. A block in two files
//  has the number of the file that marked it first, so it is in that file's
//  list alone and is sparse in the other's. A fork has a block for each 512
//  bytes to its EOF, and any block past the EOF that the file has.
//
////////////////////////////////////////////////////////////////////////////////

FileBlockList FileBlockList::Make (const BlockMap & map, int file)
{
    constexpr uint32_t  kBlockBytes = 512;



    FileBlockList  list;
    uint32_t       count = 0;
    size_t         fork  = 0;



    if (file < 0 || (size_t) file >= map.entries.size())
    {
        return list;
    }

    for (fork = 0; fork < kForkCount; fork++)
    {
        list.m_forks[fork].eof = map.entries[(size_t) file].forkEof[fork];
        count                  = (list.m_forks[fork].eof + kBlockBytes - 1) / kBlockBytes;

        list.m_forks[fork].blocks.assign (count, FileFork::kSparse);
    }

    for (uint32_t block : map.GetBlocksOf (file))
    {
        const BlockMapEntry  & entry  = map.blocks[block];
        FileFork             & target = list.m_forks[entry.tree != 0 ? BlockMapEntry::kResourceFork : BlockMapEntry::kDataFork];

        if (entry.structure == BlockStructure::ProDosExtendedKey)
        {
            list.m_keyBlock = block;
        }
        else if (entry.structure == BlockStructure::ProDosMasterIndex)
        {
            target.indexBlocks.insert (target.indexBlocks.begin(), block);
        }
        else if (IsIndex (entry.structure))
        {
            target.indexBlocks.push_back (block);
        }
        else if (entry.structure == BlockStructure::FileData && entry.owners.front() == file)
        {
            if (entry.node >= target.blocks.size())
            {
                target.blocks.resize ((size_t) entry.node + 1, FileFork::kSparse);
            }

            target.blocks[entry.node] = block;
        }
    }

    return list;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FileBlockList::IsIndex
//
////////////////////////////////////////////////////////////////////////////////

bool FileBlockList::IsIndex (BlockStructure structure)
{
    return structure == BlockStructure::ProDosIndex || structure == BlockStructure::ProDosMasterIndex;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FileBlockList::HasData
//
//  True for a file with a fork or a block, as against a directory or an
//  HFS B-tree file, whose blocks are the volume's structures.
//
////////////////////////////////////////////////////////////////////////////////

bool FileBlockList::HasData() const
{
    bool  hasData = m_keyBlock != BlockMap::kNoBlock;



    for (const FileFork & fork : m_forks)
    {
        hasData = hasData || fork.eof > 0 || !fork.blocks.empty() || !fork.indexBlocks.empty();
    }

    return hasData;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FileBlockList::GetBlocks
//
////////////////////////////////////////////////////////////////////////////////

vector<uint32_t> FileBlockList::GetBlocks() const
{
    vector<uint32_t>  blocks;



    if (m_keyBlock != BlockMap::kNoBlock)
    {
        blocks.push_back (m_keyBlock);
    }

    for (const FileFork & fork : m_forks)
    {
        blocks.insert (blocks.end(), fork.indexBlocks.begin(), fork.indexBlocks.end());
    }

    for (const FileFork & fork : m_forks)
    {
        for (uint32_t block : fork.blocks)
        {
            if (block != FileFork::kSparse)
            {
                blocks.push_back (block);
            }
        }
    }

    return blocks;
}
