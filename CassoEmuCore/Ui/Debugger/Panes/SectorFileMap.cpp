#include "Pch.h"

#include "Ui/Debugger/Panes/SectorFileMap.h"
#include "Debugger/DiskLogicalMap.h"





static constexpr int   s_kCatalogTrack = 17;
static constexpr int   s_kTracks       = 50;     // the most a disk image can have
static constexpr Byte  s_kHighBit      = 0x80;





////////////////////////////////////////////////////////////////////////////////
//
//  SectorFileMap::Clear
//
////////////////////////////////////////////////////////////////////////////////

void SectorFileMap::Clear()
{
    m_roles.clear();
    m_blocks.Clear();
    m_halves.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorFileMap::GetDosSector
//
////////////////////////////////////////////////////////////////////////////////

int SectorFileMap::GetDosSector (int physical)
{
    static const std::array<int, DiskLogicalMap::kSectorsPerTrack>  s_kSectors = []
    {
        std::array<int, DiskLogicalMap::kSectorsPerTrack>  sectors = {};



        for (int logical = 0; logical < DiskLogicalMap::kSectorsPerTrack; logical++)
        {
            sectors[(size_t) DiskLogicalMap::GetDosPhysical (logical)] = logical;
        }

        return sectors;
    }();



    return s_kSectors[(size_t) physical];
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorFileMap::GetHalf
//
//  The ProDOS block a sector is half of.
//
////////////////////////////////////////////////////////////////////////////////

SectorFileMap::Half SectorFileMap::GetHalf (int track, int physical)
{
    static const std::array<Half, DiskLogicalMap::kSectorsPerTrack>  s_kHalves = []
    {
        std::array<Half, DiskLogicalMap::kSectorsPerTrack>  halves = {};
        int                                                 on     = 0;
        int                                                 first  = 0;
        int                                                 second = 0;



        for (Word block = 0; block < DiskLogicalMap::kBlocksPerTrack; block++)
        {
            DiskLogicalMap::GetBlockPhysical (block, on, first, second);

            halves[(size_t) first]  = { block, 0 };
            halves[(size_t) second] = { block, 1 };
        }

        return halves;
    }();



    return { s_kHalves[(size_t) physical].block + (uint32_t) (track * DiskLogicalMap::kBlocksPerTrack), s_kHalves[(size_t) physical].half };
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorFileMap::IsPlace
//
////////////////////////////////////////////////////////////////////////////////

bool SectorFileMap::IsPlace (Byte track, Byte sector)
{
    return track > 0 && track < s_kTracks && sector < DiskLogicalMap::kSectorsPerTrack;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorFileMap::IsVtoc
//
//  DOS 3.3's volume table of contents, by the counts it has of the disk's
//  sectors, their bytes, and the entries of a list.
//
////////////////////////////////////////////////////////////////////////////////

bool SectorFileMap::IsVtoc (Place place, std::span<const Byte> bytes)
{
    constexpr size_t  kPairsAt   = 0x27;
    constexpr Byte    kPairs     = 122;
    constexpr size_t  kSectorsAt = 0x35;
    constexpr size_t  kBytesAt   = 0x36;



    return place == Place { s_kCatalogTrack, 0 } && bytes[kPairsAt] == kPairs && bytes[kSectorsAt] == DiskLogicalMap::kSectorsPerTrack &&
           bytes[kBytesAt] == 0 && bytes[kBytesAt + 1] == 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorFileMap::Add
//
////////////////////////////////////////////////////////////////////////////////

void SectorFileMap::Add (int track, int sector, std::span<const Byte> bytes)
{
    if (track < 0 || sector < 0 || sector >= DiskLogicalMap::kSectorsPerTrack || bytes.size() != kSectorBytes)
    {
        return;
    }

    AddDos  ({ track, GetDosSector (sector) }, bytes);
    AddHalf (GetHalf (track, sector), bytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorFileMap::AddDos
//
////////////////////////////////////////////////////////////////////////////////

void SectorFileMap::AddDos (Place place, std::span<const Byte> bytes)
{
    std::map<Place, Role>::const_iterator  found;
    Role                                   role;



    if (IsVtoc (place, bytes))
    {
        m_roles[place] = { Kind::Vtoc, {} };
    }

    found = m_roles.find (place);

    if (found == m_roles.end())
    {
        return;
    }

    role = found->second;

    if ((role.kind == Kind::Vtoc || role.kind == Kind::Catalog) && IsPlace (bytes[1], bytes[2]))
    {
        m_roles[{ bytes[1], bytes[2] }] = { Kind::Catalog, {} };
    }

    if (role.kind == Kind::Catalog)
    {
        AddCatalog (bytes);
    }
    else if (role.kind == Kind::List)
    {
        AddList (role.name, bytes);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorFileMap::AddCatalog
//
////////////////////////////////////////////////////////////////////////////////

void SectorFileMap::AddCatalog (std::span<const Byte> bytes)
{
    constexpr size_t  kFirstEntry = 0x0B;
    constexpr size_t  kEntryBytes = 35;
    constexpr size_t  kEntries    = 7;
    constexpr size_t  kNameAt     = 3;
    constexpr size_t  kNameBytes  = 30;
    std::string       name;



    for (size_t at = kFirstEntry; at < kFirstEntry + kEntries * kEntryBytes; at += kEntryBytes)
    {
        if (!IsPlace (bytes[at], bytes[at + 1]))
        {
            continue;
        }

        name.clear();

        for (size_t i = 0; i < kNameBytes; i++)
        {
            name += (char) (bytes[at + kNameAt + i] & ~s_kHighBit);
        }

        name.erase (name.find_last_not_of (' ') + 1);

        m_roles[{ bytes[at], bytes[at + 1] }] = { Kind::List, name };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorFileMap::AddList
//
////////////////////////////////////////////////////////////////////////////////

void SectorFileMap::AddList (const std::string & name, std::span<const Byte> bytes)
{
    constexpr size_t  kFirstPair = 0x0C;



    if (IsPlace (bytes[1], bytes[2]))
    {
        m_roles[{ bytes[1], bytes[2] }] = { Kind::List, name };
    }

    for (size_t at = kFirstPair; at + 1 < kSectorBytes; at += 2)
    {
        if (IsPlace (bytes[at], bytes[at + 1]))
        {
            m_roles[{ bytes[at], bytes[at + 1] }] = { Kind::Data, name };
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorFileMap::AddHalf
//
//  A block is added once both of its sectors were read or written.
//
////////////////////////////////////////////////////////////////////////////////

void SectorFileMap::AddHalf (const Half & half, std::span<const Byte> bytes)
{
    std::array<std::vector<Byte>, 2>  & halves = m_halves[half.block];
    std::vector<Byte>                   block;



    halves[(size_t) half.half].assign (bytes.begin(), bytes.end());

    if (halves[0].empty() || halves[1].empty())
    {
        return;
    }

    block = halves[0];
    block.insert_range (block.end(), halves[1]);
    m_halves.erase (half.block);

    m_blocks.Add (half.block, block);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorFileMap::GetName
//
////////////////////////////////////////////////////////////////////////////////

std::string SectorFileMap::GetName (int track, int sector) const
{
    std::map<Place, Role>::const_iterator  found;



    if (track < 0 || sector < 0 || sector >= DiskLogicalMap::kSectorsPerTrack)
    {
        return std::string();
    }

    found = m_roles.find ({ track, GetDosSector (sector) });

    if (found == m_roles.end())
    {
        return m_blocks.GetName (GetHalf (track, sector).block);
    }

    switch (found->second.kind)
    {
    case Kind::Vtoc:    return "Volume table of contents";
    case Kind::Catalog: return "Catalog";
    case Kind::List:    return found->second.name + " track and sector list";
    default:            return found->second.name;
    }
}
