#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockMap.h"
#include "Machines/Apple2/Common/HfsVolume.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockOwners::push_back
//
////////////////////////////////////////////////////////////////////////////////

void BlockOwners::push_back (int owner)
{
    if (m_count == 0)
    {
        m_one = owner;
    }
    else
    {
        if (m_count == 1)
        {
            m_many.assign (1, m_one);
        }

        m_many.push_back (owner);
    }

    m_count++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockOwners::resize
//
//  New owners are 0, as a vector's are.
//
////////////////////////////////////////////////////////////////////////////////

void BlockOwners::resize (size_t count)
{
    if (count <= 1)
    {
        if (m_count > 1)
        {
            m_one = m_many[0];
        }
        else if (m_count == 0)
        {
            m_one = 0;
        }

        m_many.clear();
    }
    else
    {
        if (m_count <= 1)
        {
            m_many.assign (m_count, m_one);
        }

        m_many.resize (count, 0);
    }

    m_count = count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMap::GetBlocksOf
//
////////////////////////////////////////////////////////////////////////////////

vector<uint32_t> BlockMap::GetBlocksOf (int file) const
{
    vector<uint32_t>      found;
    uint32_t              count  = GetBlockCount();
    const BlockMapEntry * usage  = blocks.data();
    const int           * owner  = nullptr;
    const int           * end    = nullptr;



    //  A volume has millions of blocks, so they are read through pointers.
    for (uint32_t block = 0; block < count; block++)
    {
        owner = usage[block].owners.begin();
        end   = usage[block].owners.end();

        for (; owner != end; owner++)
        {
            if (*owner == file)
            {
                found.push_back (block);
                break;
            }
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
    //  Called for every block of a volume, so a switch rather than a search.
    switch (role)
    {
        case SectorRole::Free:                return 0;
        case SectorRole::FileData:            return 1;
        case SectorRole::UnusedCatalogSector: return 2;
        case SectorRole::IndexBlock:          return 3;
        case SectorRole::Subdirectory:        return 4;
        case SectorRole::CatalogOrDirectory:  return 5;
        case SectorRole::VolumeBitmap:        return 6;
        case SectorRole::BootArea:            return 7;
        case SectorRole::VtocOrKeyBlock:      return 8;
        case SectorRole::BadBlocksFile:       return 9;
        case SectorRole::AllocatedUnowned:    return 10;
        case SectorRole::OwnedMarkedFree:     return 11;
        case SectorRole::CrossLinked:         return 12;
        default:                              return 0;
    }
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
//  BlockMap::GetContentsName
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR BlockMap::GetContentsName (SectorRole role)
{
    switch (role)
    {
        case SectorRole::BootArea: return L"Boot block";
        case SectorRole::Free:     return L"Empty";
        default:                   break;
    }

    return L"Data";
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





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapReporter::Tick
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapReporter::Tick (const BlockMap & map)
{
    std::chrono::steady_clock::time_point  now = std::chrono::steady_clock::now();



    if (!m_progress || now - m_last < kInterval)
    {
        return;
    }

    m_last = now;
    m_progress (map);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapSummary::Summarize
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapSummary::Summarize (const BlockMap & map, BlockMapSummary & outSummary)
{
    uint32_t  count = map.GetBlockCount();



    outSummary            = BlockMapSummary();
    outSummary.fileSystem = map.fileSystem;
    outSummary.volumeName = map.volumeName;
    outSummary.files      = map.files;
    outSummary.fileCount  = (uint32_t) std::ranges::count_if (map.entries, [] (const BlockFileEntry & entry) { return !entry.isDirectory; });

    outSummary.roles.resize  (count);
    outSummary.owners.resize (count);

    for (uint32_t block = 0; block < count; block++)
    {
        const BlockMapEntry &  entry = map.blocks[block];

        outSummary.roles[block]  = entry.role;
        outSummary.owners[block] = !entry.owners.empty() && entry.owners[0] >= 0 ? entry.owners[0] : -1;

        if (entry.owners.size() > 1)
        {
            outSummary.shared[block] = map.DescribeOwners (block);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapSummary::DescribeOwners
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockMapSummary::DescribeOwners (uint32_t block) const
{
    auto  found = shared.find (block);



    if (found != shared.end())
    {
        return found->second;
    }

    if (block >= owners.size() || owners[block] < 0 || owners[block] >= (int32_t) files.size())
    {
        return std::wstring();
    }

    return files[owners[block]];
}
