#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/FileBlockList.h"
#include "Ui/DiskInspector/Blocks/BlockCounterpart.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCounterpart::Find
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BlockCounterpart::Find (const BlockMap & from, const BlockMap & to, uint32_t block)
{
    int            file  = block < from.GetBlockCount() && !from.blocks[block].owners.empty() ? from.blocks[block].owners[0] : -1;
    int            other = -1;
    FileBlockList  a;
    FileBlockList  b;



    if (file < 0)
    {
        return block;
    }

    other = FindFile (from, file, to);

    if (other < 0)
    {
        return kNoBlock;
    }

    a = FileBlockList::Make (from, file);
    b = FileBlockList::Make (to, other);

    if (a.GetKeyBlock() == block)
    {
        return b.GetKeyBlock();
    }

    for (size_t fork = 0; fork < FileBlockList::kForkCount; fork++)
    {
        const vector<uint32_t>  & indexA = a.GetFork (fork).indexBlocks;
        const vector<uint32_t>  & dataA  = a.GetFork (fork).blocks;
        const vector<uint32_t>  & indexB = b.GetFork (fork).indexBlocks;
        const vector<uint32_t>  & dataB  = b.GetFork (fork).blocks;
        auto                      atIdx  = std::find (indexA.begin(), indexA.end(), block);
        auto                      atData = std::find (dataA.begin(), dataA.end(), block);

        if (atIdx != indexA.end())
        {
            size_t  n = (size_t) (atIdx - indexA.begin());

            return n < indexB.size() ? indexB[n] : kNoBlock;
        }

        if (atData != dataA.end())
        {
            size_t  n = (size_t) (atData - dataA.begin());

            return n < dataB.size() && dataB[n] != FileFork::kSparse ? dataB[n] : kNoBlock;
        }
    }

    return kNoBlock;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCounterpart::FindFile
//
////////////////////////////////////////////////////////////////////////////////

int BlockCounterpart::FindFile (const BlockMap & from, int file, const BlockMap & to)
{
    auto  isSame = [] (const std::wstring & x, const std::wstring & y)
    {
        return x.size() == y.size() && std::equal (x.begin(), x.end(), y.begin(), [] (wchar_t c, wchar_t d) { return towupper (c) == towupper (d); });
    };



    if (file < 0 || (size_t) file >= from.files.size())
    {
        return -1;
    }

    for (size_t i = 0; i < to.files.size(); i++)
    {
        if (isSame (from.files[(size_t) file], to.files[i]))
        {
            return (int) i;
        }
    }

    return -1;
}
