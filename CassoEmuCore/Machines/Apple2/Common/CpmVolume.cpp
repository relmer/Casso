#include "Pch.h"

#include "Machines/Apple2/Common/CpmVolume.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/SectorInterleave.h"





static constexpr size_t  s_kOffName         = 1;
static constexpr size_t  s_kOffType         = 9;
static constexpr size_t  s_kOffSystem       = 10;
static constexpr size_t  s_kOffExtent       = 12;
static constexpr size_t  s_kOffS2           = 14;
static constexpr size_t  s_kOffRecords      = 15;
static constexpr size_t  s_kOffBlocks       = 16;
static constexpr size_t  s_kNameBytes       = 11;
static constexpr size_t  s_kBaseBytes       = 8;
static constexpr size_t  s_kTypeBytes       = 3;
static constexpr int     s_kUserMax         = 31;
static constexpr int     s_kUserSystem      = 31;
static constexpr int     s_kExtentMax       = 31;
static constexpr int     s_kRecordsMax      = 128;
static constexpr int     s_kBlocksPerEntry  = 16;
static constexpr Byte    s_kHighBit         = 0x80;
static constexpr int     s_kMinConsistent   = 3;
static constexpr int     s_kDirectorySectors = CpmVolume::kDirectoryBlocks * CpmVolume::kSectorsPerBlock;
static constexpr int     s_kUserVisibleMax  = 15;





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::CpmVolume
//
////////////////////////////////////////////////////////////////////////////////

CpmVolume::CpmVolume (const vector<Byte> & sectors)
    : CpmVolume (sectors, CpmDiskParameters::kFloppy140K)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::CpmVolume
//
////////////////////////////////////////////////////////////////////////////////

CpmVolume::CpmVolume (const vector<Byte> & sectors, const CpmDiskParameters & parameters)
    : m_sectors    (sectors),
      m_parameters (parameters)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::GetVolumeBlocks
//
////////////////////////////////////////////////////////////////////////////////

uint32_t CpmVolume::GetVolumeBlocks() const
{
    return m_parameters.GetBlockCount();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::GetUnitCount
//
//  On a 140K disk, the whole disk in blocks, so that a block number that wraps
//  to the boot tracks is a separate unit.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t CpmVolume::GetUnitCount() const
{
    return m_parameters.hasSkew ? (uint32_t) NibbleFormat::kImageByteSize / m_parameters.GetBlockBytes() : GetVolumeBlocks();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::GetBlocksPerEntry
//
////////////////////////////////////////////////////////////////////////////////

int CpmVolume::GetBlocksPerEntry() const
{
    constexpr int  kWideBlocksPerEntry = s_kBlocksPerEntry / 2;



    return m_parameters.HasWideBlockNumbers() ? kWideBlocksPerEntry : s_kBlocksPerEntry;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::GetRecordsPerEntry
//
//  EXM + 1 extents of s_kRecordsMax records each.
//
////////////////////////////////////////////////////////////////////////////////

size_t CpmVolume::GetRecordsPerEntry() const
{
    return ((size_t) m_parameters.exm + 1) * s_kRecordsMax;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::GetDirectoryBytes
//
////////////////////////////////////////////////////////////////////////////////

size_t CpmVolume::GetDirectoryBytes() const
{
    return (size_t) m_parameters.GetEntryCount() * kEntryBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::GetEntryBlock
//
//  A 16-bit block number is little-endian.
//
////////////////////////////////////////////////////////////////////////////////

Word CpmVolume::GetEntryBlock (std::span<const Byte> entry, size_t i) const
{
    constexpr int  kByteBits = 8;
    size_t         at        = s_kOffBlocks + i * (m_parameters.HasWideBlockNumbers() ? sizeof (Word) : 1);



    return m_parameters.HasWideBlockNumbers() ? (Word) (entry[at] | (entry[at + 1] << kByteBits)) : (Word) entry[at];
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::SetEntryBlock
//
////////////////////////////////////////////////////////////////////////////////

void CpmVolume::SetEntryBlock (std::span<Byte> entry, size_t i, Word block) const
{
    constexpr int   kByteBits = 8;
    constexpr Word  kLowByte  = 0xFF;
    size_t          at        = s_kOffBlocks + i * (m_parameters.HasWideBlockNumbers() ? sizeof (Word) : 1);



    entry[at] = (Byte) (block & kLowByte);

    if (m_parameters.HasWideBlockNumbers())
    {
        entry[at + 1] = (Byte) (block >> kByteBits);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::GetBlockSectorOffset
//
//  A 140K disk's sectors are skewed. Any other volume's blocks are in order
//  from the start of the buffer.
//
////////////////////////////////////////////////////////////////////////////////

size_t CpmVolume::GetBlockSectorOffset (int block, int sector) const
{
    if (m_parameters.hasSkew)
    {
        return GetSectorOffset (block, sector);
    }

    return (size_t) block * m_parameters.GetBlockBytes() + (size_t) sector * NibbleFormat::kSectorByteSize;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::IsWhole
//
//  A 140K disk is exactly that size. Any other volume's buffer has at least
//  its DSM + 1 blocks.
//
////////////////////////////////////////////////////////////////////////////////

bool CpmVolume::IsWhole() const
{
    size_t  bytes = (size_t) GetVolumeBlocks() * m_parameters.GetBlockBytes();



    return m_parameters.hasSkew ? m_sectors.size() == (size_t) NibbleFormat::kImageByteSize : m_sectors.size() >= bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::GetSectorOffset
//
//  A CP/M sector is physical sector 3n mod 16, and the buffer's order is DOS
//  logical order.
//
////////////////////////////////////////////////////////////////////////////////

size_t CpmVolume::GetSectorOffset (int block, int sector)
{
    constexpr int  kSkew     = 3;
    int            track     = (kDirectoryTrack + block / kSectorsPerBlock) % NibbleFormat::kTrackCount;
    int            cpmSector = kSectorsPerBlock * (block % kSectorsPerBlock) + sector;
    int            physical  = (kSkew * cpmSector) % NibbleFormat::kSectorsPerTrack;



    return ((size_t) track * NibbleFormat::kSectorsPerTrack + (size_t) SectorInterleave::GetDosFileIndexForPhysicalSector (physical)) * NibbleFormat::kSectorByteSize;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::GetDirectorySectors
//
////////////////////////////////////////////////////////////////////////////////

vector<size_t> CpmVolume::GetDirectorySectors()
{
    vector<size_t>  sectors;



    for (int block = 0; block < kDirectoryBlocks; block++)
    {
        for (int sector = 0; sector < kSectorsPerBlock; sector++)
        {
            sectors.push_back (GetSectorOffset (block, sector) / NibbleFormat::kSectorByteSize);
        }
    }

    return sectors;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::IsPlausibleEntry
//
//  A user of 0 to 31, an extent and record count CP/M 2.2 allows, a printable
//  name and block numbers on the disk. The blocks of a data disk with no room
//  set aside for the system, and of the system entry in user 31, continue past
//  track 34 to tracks 0 to 2. Block 1 is the directory, and a block number of 0
//  in an entry is unused.
//
////////////////////////////////////////////////////////////////////////////////

bool CpmVolume::IsPlausibleEntry (std::span<const Byte> entry) const
{
    int       user    = entry[0];
    bool      isValid = user <= s_kUserMax && entry[s_kOffExtent] <= s_kExtentMax && entry[s_kOffS2] == 0 && entry[s_kOffRecords] <= s_kRecordsMax;
    uint32_t  limit   = GetUnitCount();
    int       first   = m_parameters.GetDirectoryBlocks();



    for (size_t i = 0; isValid && i < s_kNameBytes; i++)
    {
        Byte  value = (Byte) (entry[s_kOffName + i] & ~s_kHighBit);

        isValid = value >= ' ' && value < 0x7F;
    }

    isValid = isValid && entry[s_kOffName] != ' ';

    for (size_t i = 0; isValid && i < (size_t) GetBlocksPerEntry(); i++)
    {
        Word  block = GetEntryBlock (entry, i);

        isValid = block == 0 || (block >= first && block < limit);
    }

    return isValid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::IsFound
//
////////////////////////////////////////////////////////////////////////////////

bool CpmVolume::IsFound (const vector<Byte> & sectors)
{
    return CpmVolume (sectors).IsFound();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::IsFound
//
////////////////////////////////////////////////////////////////////////////////

bool CpmVolume::IsFound() const
{
    vector<Byte>  directory;
    int           valid     = 0;
    int           invalid   = 0;
    bool          allFree   = true;
    int           limit     = 0;



    if (!IsWhole())
    {
        return false;
    }

    CopyDirectory (directory);

    limit = GetSlotLimit (directory);

    for (int slot = 0; slot < m_parameters.GetEntryCount(); slot++)
    {
        std::span<const Byte>  entry = std::span<const Byte> (directory).subspan ((size_t) slot * kEntryBytes, kEntryBytes);

        allFree = allFree && IsFreeSlot (entry);

        if (entry[0] != kFree)
        {
            valid   += IsPlausibleEntry (entry) ? 1 : 0;
            invalid += (!IsPlausibleEntry (entry) && slot < limit) ? 1 : 0;
        }
    }

    return allFree || (valid >= 1 && invalid == 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::IsFoundLenient
//
//  A directory with damaged entries or leftover bytes: at least
//  s_kMinConsistent valid entries consistent with each other, and more of
//  them than valid entries that conflict with them. A slot that isn't a
//  valid entry is skipped, however many there are.
//
////////////////////////////////////////////////////////////////////////////////

bool CpmVolume::IsFoundLenient (const vector<Byte> & sectors)
{
    return CpmVolume (sectors).IsFoundLenient();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::IsFoundLenient
//
////////////////////////////////////////////////////////////////////////////////

bool CpmVolume::IsFoundLenient() const
{
    vector<Byte>   directory;
    std::set<int>  skipped;
    int            inUse        = 0;
    int            consistent   = 0;
    int            inconsistent = 0;
    int            limit        = 0;



    if (!IsWhole())
    {
        return false;
    }

    CopyDirectory (directory);

    skipped = CollectSkippedSlots (directory, inUse);
    limit   = GetSlotLimit (directory);

    for (int slot = 0; slot < limit; slot++)
    {
        std::span<const Byte>  bytes = std::span<const Byte> (directory).subspan ((size_t) slot * kEntryBytes, kEntryBytes);

        if (bytes[0] == kFree)
        {
            continue;
        }

        if (!skipped.contains (slot))
        {
            consistent++;
        }
        else if (IsVisibleEntry (bytes))
        {
            inconsistent++;
        }
    }

    return consistent >= s_kMinConsistent && consistent > inconsistent;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::IsVisibleEntry
//
//  A valid entry in a user area CP/M lists, or the system entry in user 31.
//
////////////////////////////////////////////////////////////////////////////////

bool CpmVolume::IsVisibleEntry (std::span<const Byte> entry) const
{
    int  user = entry[0];



    return IsPlausibleEntry (entry) && (user <= s_kUserVisibleMax || user == s_kUserSystem);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::IsReadOnly
//
//  A disk that only the lenient read finds, or one read as CP/M by choice
//  whose directory has invalid entries. A disk read by choice with no
//  invalid entries can be changed.
//
////////////////////////////////////////////////////////////////////////////////

bool CpmVolume::IsReadOnly() const
{
    return !IsFound() && (IsFoundLenient() || HasInvalidEntry());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::IsReadOnly
//
//  The same test on a disk's sectors, for the disk inspector.
//
////////////////////////////////////////////////////////////////////////////////

bool CpmVolume::IsReadOnly (const vector<Byte> & sectors)
{
    return CpmVolume (sectors).IsReadOnly();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::IsLenientRead
//
////////////////////////////////////////////////////////////////////////////////

bool CpmVolume::IsLenientRead() const
{
    return !IsFound() && IsFoundLenient();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::HasInvalidEntry
//
//  An entry in use that isn't valid, counted as CollectFiles counts it.
//
////////////////////////////////////////////////////////////////////////////////

bool CpmVolume::HasInvalidEntry() const
{
    vector<Byte>     directory;
    vector<RawFile>  files;
    int              invalid   = 0;



    if (!IsWhole())
    {
        return false;
    }

    CopyDirectory (directory);
    CollectFiles  (directory, files, invalid);

    return invalid != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::CopyDirectory
//
////////////////////////////////////////////////////////////////////////////////

void CpmVolume::CopyDirectory (vector<Byte> & outDirectory) const
{
    constexpr size_t  kSectorBytes = (size_t) NibbleFormat::kSectorByteSize;
    size_t            sectors      = 0;



    outDirectory.assign (GetDirectoryBytes(), 0);

    sectors = outDirectory.size() / kSectorBytes;

    for (size_t sector = 0; sector < sectors; sector++)
    {
        size_t  at = GetBlockSectorOffset ((int) (sector * kSectorBytes / m_parameters.GetBlockBytes()), (int) (sector % (m_parameters.GetBlockBytes() / kSectorBytes)));

        std::copy_n (m_sectors.begin() + (ptrdiff_t) at, kSectorBytes, outDirectory.begin() + (ptrdiff_t) (sector * kSectorBytes));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::CollectSkippedSlots
//
//  A slot that isn't a valid entry, a valid entry with a block another entry
//  uses, and a valid entry with the extent number of another entry of the
//  same file. Slots past the disk's limit aren't read, as in CollectFiles.
//
////////////////////////////////////////////////////////////////////////////////

std::set<int> CpmVolume::CollectSkippedSlots (const vector<Byte> & directory, int & outInUse) const
{
    int                         limit = GetSlotLimit (directory);
    std::set<int>               skipped;
    std::map<Word, int>         listed;
    std::map<std::string, int>  extents;



    outInUse = 0;

    for (int slot = 0; slot < limit; slot++)
    {
        std::span<const Byte>  bytes = std::span<const Byte> (directory).subspan ((size_t) slot * kEntryBytes, kEntryBytes);
        int                    user  = bytes[0];

        if (bytes[0] == kFree)
        {
            continue;
        }

        outInUse++;

        if (!IsVisibleEntry (bytes))
        {
            skipped.insert (slot);
            continue;
        }

        for (size_t i = 0; i < (size_t) GetBlocksPerEntry(); i++)
        {
            listed[GetEntryBlock (bytes, i)] += (GetEntryBlock (bytes, i) != 0) ? 1 : 0;
        }

        extents[GetExtentKey (bytes)]++;
    }

    for (int slot = 0; slot < limit; slot++)
    {
        std::span<const Byte>  bytes = std::span<const Byte> (directory).subspan ((size_t) slot * kEntryBytes, kEntryBytes);

        if (bytes[0] == kFree || skipped.contains (slot))
        {
            continue;
        }

        if (extents[GetExtentKey (bytes)] > 1)
        {
            skipped.insert (slot);
        }

        for (size_t i = 0; i < (size_t) GetBlocksPerEntry(); i++)
        {
            if (listed[GetEntryBlock (bytes, i)] > 1)
            {
                skipped.insert (slot);
            }
        }
    }

    return skipped;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::GetExtentKey
//
//  An entry's user, name and extent number, with the attribute bits cleared.
//
////////////////////////////////////////////////////////////////////////////////

std::string CpmVolume::GetExtentKey (std::span<const Byte> entry)
{
    std::string  key;



    key.push_back ((char) entry[0]);

    for (size_t i = 0; i < s_kNameBytes; i++)
    {
        key.push_back ((char) (entry[s_kOffName + i] & ~s_kHighBit));
    }

    key.push_back ((char) entry[s_kOffExtent]);

    return key;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::IsFreeSlot
//
//  All $E5, as FORMAT writes it, or an entry ERA erased, which has $E5 for its
//  user and the rest of the entry as it was.
//
////////////////////////////////////////////////////////////////////////////////

bool CpmVolume::IsFreeSlot (std::span<const Byte> entry) const
{
    std::array<Byte, kEntryBytes>  erased = {};



    if (entry[0] != kFree)
    {
        return false;
    }

    if (std::all_of (entry.begin(), entry.end(), [] (Byte value) { return value == kFree; }))
    {
        return true;
    }

    std::copy (entry.begin() + 1, entry.end(), erased.begin() + 1);

    return IsPlausibleEntry (erased);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::WriteBlank
//
////////////////////////////////////////////////////////////////////////////////

void CpmVolume::WriteBlank (vector<Byte> & outSectors)
{
    outSectors.assign ((size_t) NibbleFormat::kImageByteSize, kFree);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::HasSystemTracks
//
//  A data disk with files on tracks 0 to 2 has no system there.
//
////////////////////////////////////////////////////////////////////////////////

bool CpmVolume::HasSystemTracks (const vector<Byte> & sectors)
{
    size_t  bytes = (size_t) kDirectoryTrack * NibbleFormat::kSectorsPerTrack * NibbleFormat::kSectorByteSize;



    return sectors.size() >= bytes
        && std::any_of (sectors.begin(), sectors.begin() + (ptrdiff_t) bytes, [&sectors] (Byte value) { return value != sectors[0]; })
        && !HasFilesOnBootTracks (sectors);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::HasFilesOnBootTracks
//
//  Whether a file has a block on tracks 0 to 2, where a disk that boots has
//  the system. The system's entry in user 31 isn't a file.
//
////////////////////////////////////////////////////////////////////////////////

bool CpmVolume::HasFilesOnBootTracks (const vector<Byte> & sectors)
{
    CpmVolume     volume (sectors);
    vector<Byte>  directory;
    bool          found = false;



    if (sectors.size() != (size_t) NibbleFormat::kImageByteSize)
    {
        return false;
    }

    volume.ReadDirectory (directory);

    for (size_t at = 0; at + kEntryBytes <= directory.size() && !found; at += kEntryBytes)
    {
        std::span<const Byte>  entry  = std::span<const Byte> (directory).subspan (at, kEntryBytes);
        bool                   isFile = entry[0] <= s_kUserVisibleMax && volume.IsPlausibleEntry (entry);

        for (size_t i = 0; isFile && i < (size_t) s_kBlocksPerEntry; i++)
        {
            found = found || volume.GetEntryBlock (entry, i) >= kVolumeBlocks;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::InstallSystem
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CpmVolume::InstallSystem (const vector<Byte> & source, vector<Byte> & ioSectors)
{
    HRESULT       hr     = S_OK;
    size_t        bytes  = (size_t) kDirectoryTrack * NibbleFormat::kSectorsPerTrack * NibbleFormat::kSectorByteSize;
    bool          sized  = source.size() == (size_t) NibbleFormat::kImageByteSize && ioSectors.size() == source.size();
    int           target = 0;
    CpmVolume     from   (source);
    CpmVolume     to     (ioSectors);
    vector<Byte>  fromDirectory;
    vector<Byte>  directory;



    CBRAEx (sized, E_INVALIDARG);

    std::copy_n (source.begin(), bytes, ioSectors.begin());

    from.ReadDirectory (fromDirectory);
    to.ReadDirectory   (directory);

    for (int slot = 0; slot < kEntries; slot++)
    {
        std::span<const Byte>  entry    = std::span<const Byte> (fromDirectory).subspan ((size_t) slot * kEntryBytes, kEntryBytes);
        bool                   isSystem = entry[0] == s_kUserSystem && from.IsPlausibleEntry (entry) && entry[s_kOffBlocks] >= kVolumeBlocks;

        if (isSystem)
        {
            std::copy (entry.begin(), entry.end(), directory.begin() + (ptrdiff_t) ((size_t) target * kEntryBytes));
            target++;
        }
    }

    to.WriteDirectory (ioSectors, directory);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::TryParseName
//
////////////////////////////////////////////////////////////////////////////////

bool CpmVolume::TryParseName (const std::string & name, ParsedName & outParsed)
{
    size_t       colon   = name.find (':');
    std::string  rest    = (colon == std::string::npos) ? name : name.substr (colon + 1);
    size_t       dot     = rest.find ('.');
    std::string  base    = (dot == std::string::npos) ? rest : rest.substr (0, dot);
    std::string  type    = (dot == std::string::npos) ? std::string() : rest.substr (dot + 1);
    bool         isValid = !base.empty() && base.size() <= s_kBaseBytes && type.size() <= s_kTypeBytes;



    outParsed      = ParsedName();
    outParsed.name.fill (' ');

    if (colon != std::string::npos)
    {
        std::string  user = name.substr (0, colon);

        isValid = isValid && !user.empty() && user.size() <= 2 && std::all_of (user.begin(), user.end(), [] (char ch) { return ch >= '0' && ch <= '9'; });

        if (isValid)
        {
            outParsed.user = atoi (user.c_str());
            isValid        = outParsed.user <= s_kUserVisibleMax;
        }
    }

    for (const std::string * part : { &base, &type })
    {
        for (size_t i = 0; isValid && i < part->size(); i++)
        {
            char  ch = (*part)[i];

            isValid = ch > ' ' && ch < 0x7F && strchr ("<>.,;:=?*[]", ch) == nullptr;

            if (isValid)
            {
                outParsed.name[((part == &base) ? 0 : s_kBaseBytes) + i] = (char) toupper ((unsigned char) ch);
            }
        }
    }

    return isValid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::MakeName
//
//  The name as a listing has it.
//
////////////////////////////////////////////////////////////////////////////////

std::string CpmVolume::MakeName (const ParsedName & parsed)
{
    std::string  base (parsed.name.data(), s_kBaseBytes);
    std::string  type (parsed.name.data() + s_kBaseBytes, s_kTypeBytes);
    std::string  name = (parsed.user != 0) ? std::format ("{}:", parsed.user) : std::string();



    base.erase (base.find_last_not_of (' ') + 1);
    type.erase (type.find_last_not_of (' ') + 1);

    return name + (type.empty() ? base : base + "." + type);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::IsValidName
//
////////////////////////////////////////////////////////////////////////////////

bool CpmVolume::IsValidName (const std::string & name)
{
    ParsedName  parsed;



    return TryParseName (name, parsed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::ReadBlock
//
////////////////////////////////////////////////////////////////////////////////

void CpmVolume::ReadBlock (int block, std::span<Byte> outBytes) const
{
    constexpr size_t  kSectorBytes = (size_t) NibbleFormat::kSectorByteSize;
    int               sectors      = (int) (m_parameters.GetBlockBytes() / kSectorBytes);



    for (int sector = 0; sector < sectors; sector++)
    {
        size_t  at = GetBlockSectorOffset (block, sector);

        if (m_readObserver != nullptr)
        {
            m_readObserver->OnSectorRead (at / kSectorBytes);
        }

        std::copy_n (m_sectors.begin() + (ptrdiff_t) at, kSectorBytes, outBytes.begin() + (ptrdiff_t) ((size_t) sector * kSectorBytes));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::ReadDirectory
//
////////////////////////////////////////////////////////////////////////////////

void CpmVolume::ReadDirectory (vector<Byte> & outDirectory) const
{
    size_t        blockBytes = m_parameters.GetBlockBytes();
    vector<Byte>  block (blockBytes);



    outDirectory.assign (GetDirectoryBytes(), 0);

    for (size_t at = 0; at < outDirectory.size(); at += blockBytes)
    {
        ReadBlock ((int) (at / blockBytes), block);
        std::copy_n (block.begin(), (std::min) (blockBytes, outDirectory.size() - at), outDirectory.begin() + (ptrdiff_t) at);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::CollectFiles
//
//  An entry that isn't plausible is counted, and otherwise left alone: its slot
//  isn't free, and its block numbers aren't a file's.
//
////////////////////////////////////////////////////////////////////////////////

void CpmVolume::CollectFiles (
    const vector<Byte>     & directory,
    vector<RawFile>        & outFiles,
    int                    & outInvalid,
    const std::set<int>    * skipped) const
{
    int  limit = GetSlotLimit (directory);



    outFiles.clear();
    outInvalid = 0;

    for (int slot = 0; slot < m_parameters.GetEntryCount(); slot++)
    {
        std::span<const Byte>  bytes = std::span<const Byte> (directory).subspan ((size_t) slot * kEntryBytes, kEntryBytes);
        RawEntry               entry;
        std::string            base;
        std::string            type;
        size_t                 file  = 0;
        std::string            name;

        if (bytes[0] == kFree)
        {
            continue;
        }

        if (!IsPlausibleEntry (bytes) || (skipped != nullptr && skipped->contains (slot)))
        {
            outInvalid += (slot < limit) ? 1 : 0;
            continue;
        }

        for (size_t i = 0; i < s_kBaseBytes; i++)
        {
            base.push_back ((char) (bytes[s_kOffName + i] & ~s_kHighBit));
        }

        for (size_t i = 0; i < s_kTypeBytes; i++)
        {
            type.push_back ((char) (bytes[s_kOffType + i] & ~s_kHighBit));
        }

        base.erase (base.find_last_not_of (' ') + 1);

        type.erase (type.find_last_not_of (' ') + 1);

        name = (bytes[0] != 0) ? std::format ("{}:", (int) bytes[0]) : std::string();
        name += type.empty() ? base : base + "." + type;

        entry.slot       = slot;
        entry.user       = bytes[0];
        entry.extent     = bytes[s_kOffExtent];
        entry.records    = bytes[s_kOffRecords];
        entry.isReadOnly = (bytes[s_kOffType] & s_kHighBit) != 0;
        entry.isSystem   = (bytes[s_kOffSystem] & s_kHighBit) != 0;
        entry.name       = name;

        for (size_t i = 0; i < (size_t) GetBlocksPerEntry(); i++)
        {
            entry.blocks[i] = GetEntryBlock (bytes, i);
        }

        if (!TryFindFile (outFiles, name, file))
        {
            outFiles.emplace_back();
            file                = outFiles.size() - 1;
            outFiles[file].name = name;
        }

        outFiles[file].isReadOnly = outFiles[file].isReadOnly || entry.isReadOnly;
        outFiles[file].isSystem   = outFiles[file].isSystem || entry.isSystem;
        outFiles[file].isFixed    = outFiles[file].isFixed || entry.user == s_kUserSystem;
        outFiles[file].extents.push_back (entry);
    }

    for (RawFile & file : outFiles)
    {
        std::stable_sort (file.extents.begin(), file.extents.end(), [] (const RawEntry & a, const RawEntry & b) { return a.extent < b.extent; });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::CollectVolumeFiles
//
////////////////////////////////////////////////////////////////////////////////

void CpmVolume::CollectVolumeFiles (const vector<Byte> & directory, vector<RawFile> & outFiles, int & outInvalid) const
{
    std::set<int>  skipped;
    int            inUse   = 0;



    if (IsLenientRead())
    {
        skipped = CollectSkippedSlots (directory, inUse);
    }

    CollectFiles (directory, outFiles, outInvalid, &skipped);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::GetSlotLimit
//
////////////////////////////////////////////////////////////////////////////////

int CpmVolume::GetSlotLimit (const vector<Byte> & directory) const
{
    if (!m_parameters.hasSkew)
    {
        return m_parameters.GetEntryCount();
    }

    for (int slot = kCompatibleEntries; slot < kEntries; slot++)
    {
        std::span<const Byte>  bytes = std::span<const Byte> (directory).subspan ((size_t) slot * kEntryBytes, kEntryBytes);

        if (bytes[0] != kFree && IsPlausibleEntry (bytes))
        {
            return kEntries;
        }
    }

    return kCompatibleEntries;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::CollectStrayBlocks
//
////////////////////////////////////////////////////////////////////////////////

std::set<Word> CpmVolume::CollectStrayBlocks (const vector<Byte> & directory) const
{
    int             limit = GetSlotLimit (directory);
    int             first = m_parameters.GetDirectoryBlocks();
    std::set<Word>  blocks;



    for (int slot = 0; slot < limit; slot++)
    {
        std::span<const Byte>  bytes = std::span<const Byte> (directory).subspan ((size_t) slot * kEntryBytes, kEntryBytes);

        if (bytes[0] > s_kUserMax || IsPlausibleEntry (bytes))
        {
            continue;
        }

        for (size_t i = 0; i < (size_t) GetBlocksPerEntry(); i++)
        {
            Word  block = GetEntryBlock (bytes, i);

            if (block >= first && block < GetVolumeBlocks())
            {
                blocks.insert (block);
            }
        }
    }

    return blocks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::TryFindFile
//
////////////////////////////////////////////////////////////////////////////////

bool CpmVolume::TryFindFile (const vector<RawFile> & files, const std::string & name, size_t & outIndex)
{
    for (size_t i = 0; i < files.size(); i++)
    {
        if (_stricmp (files[i].name.c_str(), name.c_str()) == 0)
        {
            outIndex = i;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::CountRecords
//
//  Each extent is 16 KB of 128 records, and an entry's extent number is the
//  last extent it covers, so the length comes from the last entry, whatever
//  the extents before it list.
//
////////////////////////////////////////////////////////////////////////////////

int CpmVolume::CountRecords (const RawFile & file)
{
    const RawEntry &  last = file.extents.back();



    return last.extent * s_kRecordsMax + last.records;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::FillEntry
//
////////////////////////////////////////////////////////////////////////////////

void CpmVolume::FillEntry (const RawFile & file, size_t index, FileEntry & outEntry) const
{
    std::set<Word>  blocks;



    for (const RawEntry & extent : file.extents)
    {
        for (Word block : extent.blocks)
        {
            if (block != 0)
            {
                blocks.insert (block);
            }
        }
    }

    outEntry              = FileEntry();
    outEntry.name         = file.name;
    outEntry.isLocked     = file.isReadOnly || file.isFixed;
    outEntry.sizeUnits    = (uint32_t) blocks.size();
    outEntry.eofBytes     = (uint32_t) CountRecords (file) * (uint32_t) kRecordBytes;
    outEntry.hasEofBytes  = true;
    outEntry.catalogIndex = index;
    outEntry.records      = (uint32_t) CountRecords (file);
    outEntry.extents      = (uint32_t) file.extents.size();
    outEntry.user         = file.extents.front().user;
    outEntry.isReadOnly   = file.isReadOnly;
    outEntry.isSystem     = file.isSystem;
    outEntry.unitBytes    = m_parameters.GetBlockBytes();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::Enumerate
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CpmVolume::Enumerate (VolumeListing & outListing) const
{
    HRESULT                hr      = S_OK;
    bool                   whole   = IsWhole();
    int                    invalid = 0;
    uint32_t               used    = 0;
    uint32_t               wrapped = 0;
    uint32_t               blocks  = GetVolumeBlocks();
    int                    extents = m_parameters.exm + 1;
    vector<Byte>           directory;
    vector<RawFile>        files;
    VolumeIntegrityReport  report;



    outListing = VolumeListing();

    CBREx (whole, E_INVALIDARG);

    outListing.isReadOnly = IsReadOnly();

    ReadDirectory      (directory);
    CollectVolumeFiles (directory, files, invalid);

    for (size_t i = 0; i < files.size(); i++)
    {
        FileEntry  entry;

        FillEntry (files[i], i, entry);
        outListing.entries.push_back (entry);
    }

    if (invalid != 0)
    {
        outListing.damage.push_back ((invalid == 1) ? std::string ("There is 1 directory entry that isn't a valid CP/M entry")
                                                    : std::format ("There are {} directory entries that aren't valid CP/M entries", invalid));
        outListing.damage.back() += IsReadOnly() ? ", so Casso Explorer will open this disk in read-only mode to prevent further damage. You can still make low-level changes in the disk inspector" : "";
    }

    //  A file's extents are numbered from 0, EXM + 1 to an entry; a gap is
    //  part of the file lost.
    for (const RawFile & file : files)
    {
        for (size_t i = 0; i < file.extents.size(); i++)
        {
            if (file.extents[i].extent / extents != (int) i)
            {
                outListing.damage.push_back (std::format ("{} is incomplete: part of its data is missing from the directory", file.name));
                break;
            }
        }
    }

    hr = BuildIntegrityReport (report);
    CHR (hr);

    for (uint32_t unit = 0; unit < blocks; unit++)
    {
        used += report.IsClaimed (unit) ? 1u : 0u;
    }

    for (uint32_t unit = blocks; unit < GetUnitCount(); unit++)
    {
        wrapped += report.IsClaimed (unit) ? 1u : 0u;
    }

    outListing.totalUnits = blocks + wrapped;
    outListing.freeUnits  = blocks - used;
    outListing.unitBytes  = m_parameters.GetBlockBytes();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::Read
//
//  Block number 0 in an entry is a hole, which reads as zeros.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CpmVolume::Read (const FilePath & path, FilePayload & outPayload) const
{
    HRESULT          hr         = S_OK;
    bool             whole      = IsWhole();
    bool             found      = false;
    size_t           index      = 0;
    size_t           size       = 0;
    int              invalid    = 0;
    size_t           blockBytes = m_parameters.GetBlockBytes();
    size_t           entryBytes = GetRecordsPerEntry() * kRecordBytes;
    vector<Byte>     directory;
    vector<RawFile>  files;
    vector<Byte>     block (blockBytes);



    outPayload = FilePayload();

    CBREx (whole, E_INVALIDARG);

    ReadDirectory      (directory);
    CollectVolumeFiles (directory, files, invalid);

    found = TryFindFile (files, path.ToString(), index);
    CBREx (found, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

    size = (size_t) CountRecords (files[index]) * kRecordBytes;

    outPayload.bytes.assign (size, 0);
    outPayload.textForm = PayloadTextForm::CpmRecords;
    outPayload.access   = (files[index].isReadOnly || files[index].isFixed) ? FilePayload::kAccessLocked : FilePayload::kAccessUnlocked;
    outPayload.hasAccess = true;
    outPayload.isSystem  = files[index].isSystem;

    //  An entry starts at the first of the EXM + 1 extents it covers.
    for (const RawEntry & extent : files[index].extents)
    {
        size_t  first = (size_t) (extent.extent / (m_parameters.exm + 1)) * entryBytes;

        for (int i = 0; i < GetBlocksPerEntry(); i++)
        {
            size_t  at = first + (size_t) i * blockBytes;

            if (extent.blocks[(size_t) i] == 0 || at >= size)
            {
                continue;
            }

            ReadBlock (extent.blocks[(size_t) i], block);
            std::copy_n (block.begin(), (std::min) (blockBytes, size - at), outPayload.bytes.begin() + (ptrdiff_t) at);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::BuildIntegrityReport
//
//  With no free map, an allocated block is one the directory lists, including
//  in an invalid entry real CP/M would read as a file.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CpmVolume::BuildIntegrityReport (VolumeIntegrityReport & outReport) const
{
    HRESULT          hr      = S_OK;
    bool             whole   = IsWhole();
    int              invalid = 0;
    uint32_t         units   = GetUnitCount();
    vector<Byte>     directory;
    vector<RawFile>  files;



    CBREx (whole, E_INVALIDARG);

    ReadDirectory      (directory);
    CollectVolumeFiles (directory, files, invalid);

    outReport.Reset (units);
    outReport.SetCatalogFullyParsed (invalid == 0);

    for (uint32_t unit = 0; unit < (uint32_t) m_parameters.GetDirectoryBlocks(); unit++)
    {
        outReport.AddClaim (unit, VolumeIntegrityReport::kVolumeOwner);
    }

    for (Word block : CollectStrayBlocks (directory))
    {
        outReport.AddClaim (block, VolumeIntegrityReport::kVolumeOwner);
    }

    for (size_t i = 0; i < files.size(); i++)
    {
        for (const RawEntry & extent : files[i].extents)
        {
            for (Word block : extent.blocks)
            {
                if (block != 0)
                {
                    outReport.AddClaim (block, (uint16_t) i);
                }
            }
        }
    }

    for (uint32_t unit = 0; unit < units; unit++)
    {
        outReport.SetAllocatedInFreeMap (unit, outReport.IsClaimed (unit));
    }

    outReport.Finish();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::HandBackResult
//
//  A computed buffer is returned only after it passes the same integrity pass
//  as the volume it came from.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CpmVolume::HandBackResult (const VolumeIntegrityReport & before, const vector<Byte> & result, vector<Byte> & outBuffer) const
{
    HRESULT                hr     = S_OK;
    CpmVolume              volume (result, m_parameters);
    bool                   safe   = false;
    VolumeIntegrityReport  after;



    hr = volume.BuildIntegrityReport (after);
    CHRA (hr);

    safe = after.IsSafeToCommitAfter (before);
    CBRAEx (safe, E_UNEXPECTED);

    outBuffer = result;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::WriteBlockBytes
//
////////////////////////////////////////////////////////////////////////////////

void CpmVolume::WriteBlockBytes (vector<Byte> & buffer, int block, std::span<const Byte> bytes) const
{
    constexpr size_t  kSectorBytes = (size_t) NibbleFormat::kSectorByteSize;
    int               sectors      = (int) (bytes.size() / kSectorBytes);



    for (int sector = 0; sector < sectors; sector++)
    {
        std::copy_n (bytes.begin() + (ptrdiff_t) ((size_t) sector * kSectorBytes), kSectorBytes, buffer.begin() + (ptrdiff_t) GetBlockSectorOffset (block, sector));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::WriteDirectory
//
////////////////////////////////////////////////////////////////////////////////

void CpmVolume::WriteDirectory (vector<Byte> & buffer, const vector<Byte> & directory) const
{
    size_t  blockBytes = m_parameters.GetBlockBytes();



    for (size_t at = 0; at < directory.size(); at += blockBytes)
    {
        WriteBlockBytes (buffer, (int) (at / blockBytes), std::span<const Byte> (directory).subspan (at, (std::min) (blockBytes, directory.size() - at)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::PutEntry
//
//  Entry number `entry` of a file of `records` records, with no block
//  numbers. Each entry covers EXM + 1 extents of s_kRecordsMax records, and
//  its extent number is the last extent with records in it. Its record count
//  is the records in that extent.
//
////////////////////////////////////////////////////////////////////////////////

void CpmVolume::PutEntry (const ParsedName & parsed, const FilePayload & payload, size_t entry, size_t records, std::span<Byte> outEntry) const
{
    size_t  extents = (size_t) m_parameters.exm + 1;
    size_t  start   = entry * GetRecordsPerEntry();
    size_t  left    = (std::min) (records - (std::min) (records, start), GetRecordsPerEntry());
    size_t  last    = (left == 0) ? 0 : (left - 1) / s_kRecordsMax;



    std::fill (outEntry.begin(), outEntry.end(), (Byte) 0);

    outEntry[0] = (Byte) parsed.user;

    std::copy_n ((const Byte *) parsed.name.data(), s_kNameBytes, outEntry.begin() + (ptrdiff_t) s_kOffName);

    outEntry[s_kOffType]    = (Byte) (outEntry[s_kOffType] | (payload.IsLocked() ? s_kHighBit : 0));
    outEntry[s_kOffSystem]  = (Byte) (outEntry[s_kOffSystem] | (payload.isSystem ? s_kHighBit : 0));
    outEntry[s_kOffExtent]  = (Byte) (entry * extents + last);
    outEntry[s_kOffRecords] = (Byte) (left - last * s_kRecordsMax);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::Write
//
//  The first free blocks and directory slots, whichever they are, since a CP/M
//  file needn't be contiguous. A file of the same name is removed from a copy
//  first. A file's last record and block are padded with $1A, CP/M's end of
//  text, which a program that isn't reading text doesn't look at.
//
//  A slot with invalid bytes isn't free, and blocks past kVolumeBlocks, tracks 0
//  to 2, are never allocated. Slots stop at the disk's limit: CP/AM's parameter
//  block has 48 directory entries, so an entry past that would be invisible to
//  it, and a disk with a valid entry past that is one that reads them.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CpmVolume::Write (const FilePath & path, const FilePayload & payload, vector<Byte> & outBuffer) const
{
    HRESULT                hr         = S_OK;
    std::string            name       = path.ToString();
    bool                   whole      = IsWhole();
    bool                   isWritable = !IsReadOnly();
    bool                   nameOk     = false;
    bool                   locked     = false;
    bool                   hasRoom    = false;
    size_t                 index      = 0;
    size_t                 size       = payload.bytes.size();
    size_t                 blockBytes = m_parameters.GetBlockBytes();
    size_t                 perEntry   = (size_t) GetBlocksPerEntry();
    size_t                 blocks     = (size + blockBytes - 1) / blockBytes;
    size_t                 records    = (size + kRecordBytes - 1) / kRecordBytes;
    size_t                 entries    = (std::max) ((size_t) 1, (blocks + perEntry - 1) / perEntry);
    size_t                 nextBlock  = 0;
    int                    invalid    = 0;
    ParsedName             parsed;
    vector<Byte>           directory;
    vector<Byte>           result;
    vector<RawFile>        files;
    vector<int>            freeSlots;
    vector<int>            freeBlocks;
    VolumeIntegrityReport  report;
    vector<bool>           used (GetVolumeBlocks(), false);
    vector<Byte>           block (blockBytes);
    int                    slotLimit  = 0;



    CBREx (whole,      E_INVALIDARG);
    CBREx (isWritable, HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT));

    nameOk = TryParseName (name, parsed);
    CBREx (nameOk, HRESULT_FROM_WIN32 (ERROR_INVALID_NAME));

    ReadDirectory (directory);
    CollectFiles  (directory, files, invalid);

    hr = BuildIntegrityReport (report);
    CHR (hr);

    slotLimit = GetSlotLimit (directory);

    for (Word stray : CollectStrayBlocks (directory))
    {
        used[stray] = true;
    }

    if (TryFindFile (files, MakeName (parsed), index))
    {
        locked = files[index].isReadOnly || files[index].isFixed;
        CBREx (!locked, HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED));

        for (const RawEntry & extent : files[index].extents)
        {
            directory[(size_t) extent.slot * kEntryBytes] = kFree;
        }

        files.erase (files.begin() + (ptrdiff_t) index);
    }

    for (const RawFile & file : files)
    {
        for (const RawEntry & extent : file.extents)
        {
            for (Word listed : extent.blocks)
            {
                if (listed < GetVolumeBlocks())
                {
                    used[listed] = true;
                }
            }
        }
    }

    for (int candidate = m_parameters.GetDirectoryBlocks(); candidate < (int) GetVolumeBlocks(); candidate++)
    {
        if (!used[(size_t) candidate])
        {
            freeBlocks.push_back (candidate);
        }
    }

    for (int slot = 0; slot < slotLimit; slot++)
    {
        if (directory[(size_t) slot * kEntryBytes] == kFree)
        {
            freeSlots.push_back (slot);
        }
    }

    hasRoom = freeBlocks.size() >= blocks && freeSlots.size() >= entries;
    CBREx (hasRoom, HRESULT_FROM_WIN32 (ERROR_DISK_FULL));

    result = m_sectors;

    for (size_t i = 0; i < blocks; i++)
    {
        size_t  from  = i * blockBytes;
        size_t  count = (std::min) (blockBytes, size - from);

        std::fill (block.begin(), block.end(), kTextEnd);
        std::copy_n (payload.bytes.begin() + (ptrdiff_t) from, count, block.begin());

        WriteBlockBytes (result, freeBlocks[i], block);
    }

    for (size_t e = 0; e < entries; e++)
    {
        std::span<Byte>  entry = std::span<Byte> (directory).subspan ((size_t) freeSlots[e] * kEntryBytes, kEntryBytes);

        PutEntry (parsed, payload, e, records, entry);

        for (size_t i = 0; i < perEntry && nextBlock < blocks; i++)
        {
            SetEntryBlock (entry, i, (Word) freeBlocks[nextBlock++]);
        }
    }

    WriteDirectory (result, directory);

    hr = HandBackResult (report, result, outBuffer);
    CHRA (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::Delete
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CpmVolume::Delete (const FilePath & path, vector<Byte> & outBuffer) const
{
    DeleteOutcome  ignored;



    return Delete (path, outBuffer, ignored);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::Delete
//
//  $E5 in each of the file's directory entries, as CP/M's ERA command does. The
//  blocks are free because no entry lists them. A block another file also lists
//  isn't free, so it isn't counted as freed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CpmVolume::Delete (const FilePath & path, vector<Byte> & outBuffer, DeleteOutcome & outOutcome) const
{
    HRESULT                hr         = S_OK;
    bool                   whole      = IsWhole();
    bool                   isWritable = !IsReadOnly();
    bool                   found      = false;
    bool                   locked     = false;
    size_t                 index      = 0;
    int                    invalid    = 0;
    vector<Byte>           directory;
    vector<Byte>           result;
    vector<RawFile>        files;
    VolumeIntegrityReport  report;



    outOutcome = DeleteOutcome();

    CBREx (whole,      E_INVALIDARG);
    CBREx (isWritable, HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT));

    ReadDirectory (directory);
    CollectFiles  (directory, files, invalid);

    found = TryFindFile (files, path.ToString(), index);
    CBREx (found, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

    locked = files[index].isReadOnly || files[index].isFixed;
    CBREx (!locked, HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED));

    hr = BuildIntegrityReport (report);
    CHR (hr);

    outOutcome.catalogFullyParsed = invalid == 0;

    for (uint32_t unit : report.GetClaimsOf ((uint16_t) index))
    {
        if (report.IsUniquelyOwnedBy (unit, (uint16_t) index))
        {
            outOutcome.freedUnits.push_back (unit);
        }
    }

    for (const RawEntry & extent : files[index].extents)
    {
        directory[(size_t) extent.slot * kEntryBytes] = kFree;
    }

    result = m_sectors;

    WriteDirectory (result, directory);

    hr = HandBackResult (report, result, outBuffer);
    CHRA (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::SetStartupProgram
//
//  CP/M runs what its CCP is given, and has no setting on the disk for this.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CpmVolume::SetStartupProgram (const FilePath & path, vector<Byte> & outBuffer) const
{
    UNREFERENCED_PARAMETER (path);
    UNREFERENCED_PARAMETER (outBuffer);

    return HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::Rename
//
//  The name and user in each of the file's entries. A read-only file can't be
//  renamed, and the attribute bits of the name's characters are preserved.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CpmVolume::Rename (const FilePath & from, const std::string & to, vector<Byte> & outBuffer) const
{
    HRESULT                hr         = S_OK;
    bool                   whole      = IsWhole();
    bool                   isWritable = !IsReadOnly();
    bool                   nameOk     = false;
    bool                   found      = false;
    bool                   locked     = false;
    bool                   taken      = false;
    size_t                 index      = 0;
    size_t                 holder     = 0;
    int                    invalid    = 0;
    ParsedName             parsed;
    vector<Byte>           directory;
    vector<Byte>           result;
    vector<RawFile>        files;
    VolumeIntegrityReport  report;



    CBREx (whole,      E_INVALIDARG);
    CBREx (isWritable, HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT));

    nameOk = TryParseName (to, parsed);
    CBREx (nameOk, HRESULT_FROM_WIN32 (ERROR_INVALID_NAME));

    ReadDirectory (directory);
    CollectFiles  (directory, files, invalid);

    found = TryFindFile (files, from.ToString(), index);
    CBREx (found, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

    locked = files[index].isReadOnly || files[index].isFixed;
    CBREx (!locked, HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED));

    taken = TryFindFile (files, MakeName (parsed), holder) && holder != index;
    CBREx (!taken, HRESULT_FROM_WIN32 (ERROR_FILE_EXISTS));

    hr = BuildIntegrityReport (report);
    CHR (hr);

    for (const RawEntry & extent : files[index].extents)
    {
        size_t  at = (size_t) extent.slot * kEntryBytes;

        directory[at] = (Byte) parsed.user;

        for (size_t i = 0; i < s_kNameBytes; i++)
        {
            directory[at + s_kOffName + i] = (Byte) ((directory[at + s_kOffName + i] & s_kHighBit) | (Byte) parsed.name[i]);
        }
    }

    result = m_sectors;

    WriteDirectory (result, directory);

    hr = HandBackResult (report, result, outBuffer);
    CHRA (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::SetAttributes
//
//  CP/M stores the read-only bit, and no type or dates.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CpmVolume::SetAttributes (const FilePath & path, const FileAttributes & attributes, vector<Byte> & outBuffer) const
{
    HRESULT                hr         = S_OK;
    bool                   whole      = IsWhole();
    bool                   isWritable = !IsReadOnly();
    bool                   stored     = !attributes.hasType && !attributes.hasAuxType && !attributes.hasCreated && !attributes.hasModified;
    bool                   found      = false;
    bool                   locks      = attributes.hasAccess && (attributes.access & FilePayload::kAccessWriteEnable) == 0;
    size_t                 index      = 0;
    int                    invalid    = 0;
    vector<Byte>           directory;
    vector<Byte>           result;
    vector<RawFile>        files;
    VolumeIntegrityReport  report;



    CBREx (whole,      E_INVALIDARG);
    CBREx (isWritable, HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT));
    CBREx (stored,     HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));

    ReadDirectory (directory);
    CollectFiles  (directory, files, invalid);

    found = TryFindFile (files, path.ToString(), index);
    CBREx (found, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

    hr = BuildIntegrityReport (report);
    CHR (hr);

    if (attributes.hasAccess)
    {
        for (const RawEntry & extent : files[index].extents)
        {
            size_t  at = (size_t) extent.slot * kEntryBytes + s_kOffType;

            directory[at] = (Byte) (locks ? (directory[at] | s_kHighBit) : (directory[at] & ~s_kHighBit));
        }
    }

    result = m_sectors;

    WriteDirectory (result, directory);

    hr = HandBackResult (report, result, outBuffer);
    CHRA (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::DecodeText
//
////////////////////////////////////////////////////////////////////////////////

void CpmVolume::DecodeText (std::span<const Byte> bytes, std::string & outText)
{
    constexpr Byte  kCharacterBits = 0x7F;
    auto            end            = std::find (bytes.begin(), bytes.end(), kTextEnd);



    outText.clear();

    //  A word processor's high bits on a CP/M text file aren't characters.
    for (auto at = bytes.begin(); at != end; ++at)
    {
        outText.push_back ((char) (*at & kCharacterBits));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume::EncodeText
//
////////////////////////////////////////////////////////////////////////////////

void CpmVolume::EncodeText (const std::string & text, vector<Byte> & outBytes)
{
    char  previous = 0;



    outBytes.clear();

    for (char ch : text)
    {
        if (ch == '\n' && previous != '\r')
        {
            outBytes.push_back ('\r');
        }

        if (ch != '\r' && previous == '\r' && ch != '\n')
        {
            outBytes.push_back ('\n');
        }

        outBytes.push_back ((Byte) ch);

        previous = ch;
    }

    if (previous == '\r')
    {
        outBytes.push_back ('\n');
    }

    outBytes.push_back (kTextEnd);
}
