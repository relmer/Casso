#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockMap.h"
#include "Machines/Apple2/Common/HfsVolume.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMap::GetBlocksOf
//
////////////////////////////////////////////////////////////////////////////////

vector<uint32_t> BlockMap::GetBlocksOf (int file) const
{
    vector<uint32_t>  found;
    uint32_t          block = 0;



    for (block = 0; block < GetBlockCount(); block++)
    {
        const vector<int> &  owners = blocks[block].owners;

        if (std::find (owners.begin(), owners.end(), file) != owners.end())
        {
            found.push_back (block);
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMap::GetBlocksOfEach
//
////////////////////////////////////////////////////////////////////////////////

vector<vector<uint32_t>> BlockMap::GetBlocksOfEach() const
{
    vector<vector<uint32_t>>  found (files.size());
    uint32_t                  block = 0;



    for (block = 0; block < GetBlockCount(); block++)
    {
        for (int owner : blocks[block].owners)
        {
            if (owner >= 0 && (size_t) owner < found.size())
            {
                found[owner].push_back (block);
            }
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMap::CompleteEntries
//
//  A file the walk read no entry for gets an entry whose name is the
//  path's last part.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMap::CompleteEntries()
{
    size_t  i = entries.size();



    entries.resize (files.size());

    for (; i < files.size(); i++)
    {
        entries[i].name = files[i].substr (files[i].find_last_of (L'/') + 1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMap::DescribeOwners
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockMap::DescribeOwners (uint32_t block) const
{
    std::wstring  text;



    if (block >= GetBlockCount())
    {
        return text;
    }

    for (int owner : blocks[block].owners)
    {
        if (owner < 0 || owner >= (int) files.size())
        {
            continue;
        }

        if (!text.empty())
        {
            text += L"\n";
        }

        text += files[owner];
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMap::GetNodeBlock
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BlockMap::GetNodeBlock (uint32_t tree, uint32_t node) const
{
    const vector<uint32_t> *  nodes = nullptr;



    if (tree == HfsVolume::kCatalogFileId)
    {
        nodes = &catalogNodes;
    }
    else if (tree == HfsVolume::kExtentsFileId)
    {
        nodes = &extentsNodes;
    }

    if (nodes == nullptr || node >= nodes->size())
    {
        return kNoBlock;
    }

    return (*nodes)[node];
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMap::GetPriority
//
////////////////////////////////////////////////////////////////////////////////

int BlockMap::GetPriority (SectorRole role)
{
    static constexpr SectorRole  kOrder[] =
    {
        SectorRole::Free,
        SectorRole::FileData,
        SectorRole::UnusedCatalogSector,
        SectorRole::IndexBlock,
        SectorRole::Subdirectory,
        SectorRole::CatalogOrDirectory,
        SectorRole::VolumeBitmap,
        SectorRole::BootArea,
        SectorRole::VtocOrKeyBlock,
        SectorRole::BadBlocksFile,
        SectorRole::AllocatedUnowned,
        SectorRole::OwnedMarkedFree,
        SectorRole::CrossLinked,
    };



    const SectorRole  * found = std::find (std::begin (kOrder), std::end (kOrder), role);



    return found == std::end (kOrder) ? 0 : (int) (found - std::begin (kOrder));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMap::PickRole
//
////////////////////////////////////////////////////////////////////////////////

SectorRole BlockMap::PickRole (SectorRole a, SectorRole b)
{
    return GetPriority (b) > GetPriority (a) ? b : a;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMap::GetRoleName
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR BlockMap::GetRoleName (SectorRole role)
{
    switch (role)
    {
        case SectorRole::BootArea:            return L"Boot blocks";
        case SectorRole::VtocOrKeyBlock:      return L"Volume header";
        case SectorRole::CatalogOrDirectory:  return L"Directory";
        case SectorRole::UnusedCatalogSector: return L"Unused directory";
        case SectorRole::VolumeBitmap:        return L"Volume bitmap";
        case SectorRole::Subdirectory:        return L"Subdirectory";
        case SectorRole::IndexBlock:          return L"Index block";
        case SectorRole::FileData:            return L"File data";
        case SectorRole::BadBlocksFile:       return L"Bad blocks";
        case SectorRole::AllocatedUnowned:    return L"Marked used, not in any file";
        case SectorRole::OwnedMarkedFree:     return L"In a file, marked free";
        case SectorRole::CrossLinked:         return L"In two or more files";
        case SectorRole::Free:                return L"Free";
        case SectorRole::Count:               break;
    }

    return L"Free";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMap::FormatRoleFinding
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockMap::FormatRoleFinding (SectorRole role, size_t count, bool isSectors)
{
    bool          isOne = count == 1;
    std::wstring  units = std::format (L"{} {} {}{}", isOne ? L"There is" : L"There are", count, isSectors ? L"sector" : L"block", isOne ? L"" : L"s");
    std::wstring  text;



    switch (role)
    {
        case SectorRole::OwnedMarkedFree:  text = units + (isOne ? L" in use that is marked free"           : L" in use that are marked free");           break;
        case SectorRole::AllocatedUnowned: text = units + (isOne ? L" that is marked used but isn't in any file" : L" that are marked used but aren't in any file"); break;
        case SectorRole::CrossLinked:      text = units + L" in two or more files";                                                                          break;
        default:                                                                                                                                             break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMap::FormatBlockFinding
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockMap::FormatBlockFinding (SectorRole role)
{
    std::wstring  text;



    switch (role)
    {
        case SectorRole::OwnedMarkedFree:  text = L"This block is in use but is marked free";    break;
        case SectorRole::AllocatedUnowned: text = L"This block is marked used but isn't in any file"; break;
        case SectorRole::CrossLinked:      text = L"This block is in two or more files";         break;
        default:                                                                                  break;
    }

    return text;
}
