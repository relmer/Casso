#include "Pch.h"

#include "Ui/Debugger/Panes/ProDosFileMap.h"





static constexpr size_t  s_kHeaderAt      = 4;
static constexpr size_t  s_kEntryBytes    = 39;
static constexpr size_t  s_kEntries       = 13;
static constexpr size_t  s_kEntryBytesAt  = 0x23;
static constexpr size_t  s_kEntriesAt     = 0x24;
static constexpr size_t  s_kBitmapAt      = 0x27;
static constexpr size_t  s_kKeyBlockAt    = 0x11;
static constexpr Byte    s_kNibble        = 0x0F;
static constexpr int     s_kStorageShift  = 4;
static constexpr Byte    s_kVolumeHeader  = 0xF;





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosFileMap::IsVolume
//
//  Whether a block is the first one of a volume's directory.
//
////////////////////////////////////////////////////////////////////////////////

bool ProDosFileMap::IsVolume (std::span<const Byte> bytes)
{
    return GetWord (bytes, 0) == 0 && (bytes[s_kHeaderAt] >> s_kStorageShift) == s_kVolumeHeader && (bytes[s_kHeaderAt] & s_kNibble) != 0 &&
           bytes[s_kEntryBytesAt] == s_kEntryBytes && bytes[s_kEntriesAt] == s_kEntries;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosFileMap::TryGetKind
//
//  What the block a directory's entry points at is, by its storage type.
//
////////////////////////////////////////////////////////////////////////////////

bool ProDosFileMap::TryGetKind (Byte storage, Kind & outKind)
{
    switch (storage)
    {
    case 0x1: outKind = Kind::Data;        return true;
    case 0x2: outKind = Kind::Index;       return true;
    case 0x3: outKind = Kind::MasterIndex; return true;
    case 0x5: outKind = Kind::Extended;    return true;
    case 0xD: outKind = Kind::Directory;   return true;
    default:                               return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosFileMap::Add
//
////////////////////////////////////////////////////////////////////////////////

void ProDosFileMap::Add (uint32_t block, std::span<const Byte> bytes)
{
    constexpr uint32_t                        kDirectoryBlock = 2;
    constexpr size_t                          kResourceAt     = 256;
    std::map<uint32_t, Role>::const_iterator  found;
    Role                                      role;



    if (bytes.size() < kBlockBytes)
    {
        return;
    }

    if (block >= kDirectoryBlock && IsVolume (bytes))
    {
        role.kind      = Kind::Directory;
        role.base      = block - kDirectoryBlock;
        role.path      = "/" + std::string (bytes.begin() + s_kHeaderAt + 1, bytes.begin() + s_kHeaderAt + 1 + (bytes[s_kHeaderAt] & s_kNibble));
        m_roles[block] = role;

        AddBitmap (role, bytes);
    }

    found = m_roles.find (block);

    if (found == m_roles.end())
    {
        return;
    }

    role = found->second;

    switch (role.kind)
    {
    case Kind::Directory:
        AddDirectory (role, bytes);
        break;

    case Kind::Index:
    case Kind::MasterIndex:
        AddPointers (role, bytes);
        break;

    case Kind::Extended:
        AddFork (role, bytes, 0);
        AddFork (role, bytes, kResourceAt);
        break;

    default:
        break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosFileMap::AddBitmap
//
//  A bit for each of the volume's blocks, in as many blocks as that takes.
//
////////////////////////////////////////////////////////////////////////////////

void ProDosFileMap::AddBitmap (const Role & directory, std::span<const Byte> bytes)
{
    constexpr size_t    kTotalAt      = 0x29;
    constexpr uint32_t  kBitsPerBlock = 4096;
    uint32_t            first         = directory.base + GetWord (bytes, s_kBitmapAt);
    uint32_t            count         = std::max<uint32_t> ((GetWord (bytes, kTotalAt) + kBitsPerBlock - 1) / kBitsPerBlock, 1);



    for (uint32_t i = 0; i < count; i++)
    {
        m_roles[first + i] = { Kind::Bitmap, directory.path, directory.base, i };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosFileMap::AddDirectory
//
////////////////////////////////////////////////////////////////////////////////

void ProDosFileMap::AddDirectory (const Role & directory, std::span<const Byte> bytes)
{
    constexpr size_t  kNextAt = 2;
    Word              next    = GetWord (bytes, kNextAt);
    size_t            at      = s_kHeaderAt;
    Kind              kind    = Kind::Data;



    if (next != 0)
    {
        m_roles[directory.base + next] = directory;
    }

    for (size_t i = 0; i < s_kEntries; i++, at += s_kEntryBytes)
    {
        if (TryGetKind ((Byte) (bytes[at] >> s_kStorageShift), kind))
        {
            m_roles[directory.base + GetWord (bytes, at + s_kKeyBlockAt)] =
                { kind, directory.path + "/" + std::string (bytes.begin() + at + 1, bytes.begin() + at + 1 + (bytes[at] & s_kNibble)), directory.base };
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosFileMap::AddPointers
//
//  An index block has the low bytes of its pointers in its first half and
//  the high bytes in its second; a pointer of 0 is a block never written.
//
////////////////////////////////////////////////////////////////////////////////

void ProDosFileMap::AddPointers (const Role & index, std::span<const Byte> bytes)
{
    constexpr size_t  kPointers = 256;
    Kind              kind      = (index.kind == Kind::MasterIndex) ? Kind::Index : Kind::Data;
    uint32_t          pointer   = 0;



    for (size_t i = 0; i < kPointers; i++)
    {
        pointer = bytes[i] | (bytes[i + kPointers] << 8);

        if (pointer != 0)
        {
            m_roles[index.base + pointer] = { kind, index.path, index.base };
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosFileMap::AddFork
//
////////////////////////////////////////////////////////////////////////////////

void ProDosFileMap::AddFork (const Role & file, std::span<const Byte> bytes, size_t at)
{
    Kind  kind = Kind::Data;



    if (TryGetKind ((Byte) (bytes[at] & s_kNibble), kind))
    {
        m_roles[file.base + GetWord (bytes, at + 1)] = { kind, file.path, file.base };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosFileMap::GetBlock
//
////////////////////////////////////////////////////////////////////////////////

std::optional<LogBlock> ProDosFileMap::GetBlock (uint32_t block) const
{
    std::map<uint32_t, Role>::const_iterator  found = m_roles.find (block);
    LogBlock                                  result;



    if (found == m_roles.end())
    {
        return std::nullopt;
    }

    switch (found->second.kind)
    {
    case Kind::Index:       result.structure = BlockStructure::ProDosIndex;       break;
    case Kind::MasterIndex: result.structure = BlockStructure::ProDosMasterIndex; break;
    case Kind::Extended:    result.structure = BlockStructure::ProDosExtendedKey; break;
    case Kind::Directory:   result.structure = BlockStructure::ProDosDirectory;   break;
    case Kind::Bitmap:      result.structure = BlockStructure::ProDosBitmap;      break;
    default:                result.structure = BlockStructure::FileData;          break;
    }

    result.path = found->second.path;
    result.node = found->second.node;

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosFileMap::GetName
//
////////////////////////////////////////////////////////////////////////////////

std::string ProDosFileMap::GetName (uint32_t block) const
{
    std::map<uint32_t, Role>::const_iterator  found = m_roles.find (block);



    if (found == m_roles.end())
    {
        return std::string();
    }

    switch (found->second.kind)
    {
    case Kind::Index:
    case Kind::MasterIndex: return found->second.path + " index";
    case Kind::Directory:   return found->second.path + " directory";
    case Kind::Bitmap:      return found->second.path + " bitmap";
    default:                return found->second.path;
    }
}
