#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockMap.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FileFork
//
//  One fork of a file: its EOF, its data blocks by their number in the
//  fork, with kSparse for a block the file doesn't have, and its index
//  blocks.
//
////////////////////////////////////////////////////////////////////////////////

struct FileFork
{
    static constexpr uint32_t  kSparse = UINT32_MAX;

    uint32_t          eof = 0;
    vector<uint32_t>  blocks;
    vector<uint32_t>  indexBlocks;

    bool  operator== (const FileFork & other) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  FileBlockList
//
//  A file's blocks in file order, by fork, from a volume's block map: the
//  key and index blocks apart from the data blocks, and a sparse block for
//  each block number without a block. Built from the map alone, so no block
//  is read.
//
////////////////////////////////////////////////////////////////////////////////

class FileBlockList
{
public:
    static constexpr size_t  kForkCount = BlockFileEntry::kForkCount;

    static FileBlockList  Make (const BlockMap & map, int file);

    //  The key block of an extended file, or kNoBlock.
    uint32_t                              GetKeyBlock () const              { return m_keyBlock; }
    const FileFork                      & GetFork     (size_t fork) const   { return m_forks[fork]; }
    bool                                  HasData     () const;

    //  The key and index blocks first, then the data blocks of each fork in
    //  file order, with the sparse blocks left out.
    vector<uint32_t>                      GetBlocks   () const;

    bool  operator== (const FileBlockList & other) const = default;

private:
    static bool  IsIndex (BlockStructure structure);

    uint32_t                              m_keyBlock = BlockMap::kNoBlock;
    std::array<FileFork, kForkCount>      m_forks;
};
