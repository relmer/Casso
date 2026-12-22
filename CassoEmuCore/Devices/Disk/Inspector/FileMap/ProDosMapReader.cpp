#include "Pch.h"

#include "Devices/Disk/Inspector/FileMap/ProDosMapReader.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosTypeNames.h"





static constexpr int   s_kNext           = 0x02;
static constexpr int   s_kFirstEntry     = 0x04;
static constexpr int   s_kEntryLength    = 0x27;
static constexpr int   s_kEntriesPerBlk  = 0x0D;
static constexpr int   s_kHeaderLength   = 0x23;
static constexpr int   s_kHeaderPerBlk   = 0x24;
static constexpr int   s_kFileCount      = 0x25;
static constexpr int   s_kHeaderPointer  = 0x25;
static constexpr int   s_kParentPointer  = 0x27;
static constexpr int   s_kParentEntry    = 0x29;
static constexpr int   s_kParentLength   = 0x2A;
static constexpr int   s_kNameMax        = 15;

static constexpr uint32_t  s_kSeedlingBytes = 512;
static constexpr uint32_t  s_kSaplingBytes  = 256 * 512;

static constexpr int   s_kBitmapPointer  = 0x27;
static constexpr int   s_kTotalBlocks    = 0x29;
static constexpr int   s_kFileType       = 0x10;
static constexpr int   s_kKeyPointer     = 0x11;
static constexpr int   s_kBlocksUsed     = 0x13;
static constexpr int   s_kEof            = 0x15;
static constexpr int   s_kAccess         = 0x1E;
static constexpr int   s_kCreated        = 0x18;
static constexpr int   s_kModified       = 0x21;
static constexpr Byte  s_kWriteEnabled   = 0x02;
static constexpr int   s_kSeedling       = 0x1;
static constexpr int   s_kSapling        = 0x2;
static constexpr int   s_kTree           = 0x3;
static constexpr int   s_kExtended       = 0x5;
static constexpr int   s_kSubdirectory   = 0xD;
static constexpr int   s_kHeader         = 0xE;
static constexpr int   s_kVolumeHeader   = 0xF;
static constexpr int   s_kResourceFork   = 0x100;
static constexpr int   s_kPointers       = 256;
static constexpr int   s_kBlockBytes     = 512;
static constexpr int   s_kBitsPerBlock   = 4096;
static constexpr int   s_kMaxDepth       = 32;





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosMapReader::IsFound
//
//  Storage type $F, previous block 0, entries $27 bytes long, 13 a block
//  (FR-084).
//
////////////////////////////////////////////////////////////////////////////////

bool ProDosMapReader::IsFound (const SectorSource & source, int & outBlocks)
{
    Block  key     = {};
    bool   isFound = source.ReadBlock (kKeyBlock, key);



    if (isFound)
    {
        outBlocks = GetWord (&key[s_kTotalBlocks]);
        isFound   = GetWord (&key[0]) == 0 && (key[s_kFirstEntry] >> 4) == s_kVolumeHeader && key[s_kHeaderLength] == s_kEntryLength &&
                    ProDosSkeleton::IsEntriesPerBlockValid (key[s_kHeaderPerBlk]);
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosMapReader::Read
//
////////////////////////////////////////////////////////////////////////////////

void ProDosMapReader::Read (const SectorSource & source, FileMap & outMap)
{
    FileMapWriter  writer     (source, outMap, MapFileSystem::ProDos);
    Walk           walk       { writer, source, {}, 0 };
    Block          key        = {};
    Block          bitmap     = {};
    int            bitmapAt   = 0;
    int            total      = SectorSource::kBlocks;
    int            b          = 0;
    vector<bool>   markedUsed (static_cast<size_t> (total), false);
    bool           hasBitmap  = false;



    (void) source.ReadBlock (kKeyBlock, key);
    outMap.volumeName = L"/" + ReadName (&key[s_kFirstEntry]);
    bitmapAt          = GetWord (&key[s_kBitmapPointer]);

    writer.SetStructure (0, SectorRole::BootArea);
    writer.SetStructure (1, SectorRole::BootArea);

    //  The bitmap: one bit a block, first byte's high bit block 0, set free.
    hasBitmap = bitmapAt > kKeyBlock && bitmapAt < total && source.ReadBlock (bitmapAt, bitmap);

    for (b = 0; hasBitmap && b < total; b++)
    {
        markedUsed[b] = ((bitmap[b / 8] >> (7 - b % 8)) & 1) == 0;
    }

    for (b = bitmapAt; b < total && b < bitmapAt + (total + s_kBitsPerBlock - 1) / s_kBitsPerBlock; b++)
    {
        writer.SetStructure (b, SectorRole::VolumeBitmap);
    }

    ReadDirectory (walk, kKeyBlock, L"", SectorRole::CatalogOrDirectory, -1);
    writer.SetStructure (kKeyBlock, SectorRole::VtocOrKeyBlock);

    if (hasBitmap)
    {
        CheckBitmapEnd (writer, bitmap, total);
        writer.SetMarkedUsed (std::move (markedUsed));
    }

    writer.Finalize();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosMapReader::ReadDirectory
//
//  A directory's chain of blocks and every entry in them. The volume
//  directory's blocks are the volume's own structure; a subdirectory's
//  belong to its entry. A directory block already read ends the chain, so
//  a loop through subdirectories cannot run on.
//
////////////////////////////////////////////////////////////////////////////////

void ProDosMapReader::ReadDirectory (Walk & walk, int keyBlock, const std::wstring & prefix, SectorRole role, int owner)
{
    std::set<int>  visited;
    ChainReason    reason = ChainReason::None;
    Block          block  = {};
    int            at     = keyBlock;
    int            e      = 0;
    bool           isKey  = true;
    int            count  = s_kEntriesPerBlk;
    int            files  = 0;
    int            active = 0;
    bool           isRead = true;
    int            outer  = walk.directoryKey;
    int            parent = walk.parentBlock;
    int            number = walk.parentEntry;



    walk.depth++;
    walk.directoryKey = keyBlock;

    while (at != 0 && walk.depth <= s_kMaxDepth)
    {
        if (walk.directoryBlocks.contains (at) || !walk.writer.Step (at, visited, reason) || !walk.source.ReadBlock (at, block))
        {
            reason = (reason == ChainReason::None) ? (walk.directoryBlocks.contains (at) ? ChainReason::Loop : walk.writer.GetResult (at) == SectorResult::Missing
                                                                                                                ? ChainReason::MissingSector : ChainReason::BadSector)
                                                   : reason;

            if (owner >= 0)
            {
                walk.writer.BreakChain (owner, reason, at);
            }
            else
            {
                walk.writer.AddFinding (FindingKind::FileChainBroken, at, L"The volume directory chain " + walk.writer.DescribeChain (reason, at));
            }

            isRead = false;
            break;
        }

        walk.directoryBlocks.insert (at);

        if (owner >= 0)
        {
            walk.writer.Own (owner, at, role);
        }
        else
        {
            walk.writer.SetStructure (at, role);
        }

        if (isKey)
        {
            count = ProDosSkeleton::GetEntriesPerBlock (block[s_kHeaderPerBlk]);
            files = GetWord (&block[s_kFileCount]);

            if (owner >= 0)
            {
                CheckParent (walk, keyBlock, block, prefix, parent, number);
            }
        }

        for (e = isKey ? 1 : 0; e < count; e++)
        {
            active += (block[s_kFirstEntry + e * s_kEntryLength] >> 4) != 0 ? 1 : 0;
            ReadEntry (walk, &block[s_kFirstEntry + e * s_kEntryLength], prefix, at, s_kFirstEntry + e * s_kEntryLength);
        }

        isKey = false;
        at    = GetWord (&block[s_kNext]);
    }

    walk.depth--;
    walk.directoryKey = outer;

    if (isRead && !isKey)
    {
        CheckFileCount (walk, keyBlock, prefix, files, active);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosMapReader::CheckFileCount
//
//  A directory's file count against its active entries: damage, since
//  ProDOS stops reading a directory at its count, and Repair sets it right.
//
////////////////////////////////////////////////////////////////////////////////

void ProDosMapReader::CheckFileCount (Walk & walk, int keyBlock, const std::wstring & prefix, int files, int active)
{
    std::wstring  directory = prefix.empty() ? std::wstring (L"The volume directory") : prefix.substr (0, prefix.size() - 1);



    if (files != active)
    {
        walk.writer.AddFinding (FindingKind::ProDosFileCountDiffers, keyBlock, prefix.empty() ? std::format (L"The volume directory's file count is {}, but it has {} file{}", files, active, active == 1 ? L"" : L"s")
                                                                                              : std::format (L"{}: the file count is {}, but the directory has {} file{}", directory, files, active, active == 1 ? L"" : L"s"));
        walk.writer.AddCount ({ keyBlock, s_kFileCount, files, active, prefix.empty() ? std::wstring (L"the volume directory's file count") : L"the file count of " + directory });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosMapReader::CheckParent
//
//  A subdirectory's header points back to its entry: the parent directory
//  block, the entry's number in that block counting the header as 1, and
//  the entry length. A pointer that differs is suspect, and Repair sets it.
//
////////////////////////////////////////////////////////////////////////////////

void ProDosMapReader::CheckParent (Walk & walk, int keyBlock, const Block & header, const std::wstring & prefix, int parentBlock, int parentEntry)
{
    std::wstring  directory = prefix.substr (0, prefix.size() - 1);
    int           pointer   = GetWord (&header[s_kParentPointer]);
    int           number    = header[s_kParentEntry];
    int           length    = header[s_kParentLength];



    if (pointer != parentBlock)
    {
        walk.writer.AddFinding (FindingKind::ProDosParentPointer, keyBlock, std::format (L"{}: the parent pointer is block {} instead of {}", directory, pointer, parentBlock));
        walk.writer.AddCount   ({ keyBlock, s_kParentPointer, pointer, parentBlock, L"the parent pointer of " + directory, 2 });
    }

    if (number != parentEntry)
    {
        walk.writer.AddFinding (FindingKind::ProDosParentPointer, keyBlock, std::format (L"{}: the parent entry number is {} instead of {}", directory, number, parentEntry));
        walk.writer.AddCount   ({ keyBlock, s_kParentEntry, number, parentEntry, L"the parent entry number of " + directory, 1 });
    }

    if (length != s_kEntryLength)
    {
        walk.writer.AddFinding (FindingKind::ProDosParentPointer, keyBlock, std::format (L"{}: the parent entry length is {} instead of {}", directory, length, s_kEntryLength));
        walk.writer.AddCount   ({ keyBlock, s_kParentLength, length, s_kEntryLength, L"the parent entry length of " + directory, 1 });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosMapReader::CheckEntry
//
//  An entry's pointer to its directory's key block, which Repair sets; an
//  end of file past what a seedling or sapling file's blocks address, which
//  is damage; and a name ProDOS can't open.
//
////////////////////////////////////////////////////////////////////////////////

void ProDosMapReader::CheckEntry (Walk & walk, const Byte * entry, const std::wstring & path, int storage, int block, int offset)
{
    int       pointer = GetWord (entry + s_kHeaderPointer);
    uint32_t  eof     = entry[s_kEof] | (entry[s_kEof + 1] << 8) | (entry[s_kEof + 2] << 16);
    uint32_t  limit   = (storage == s_kSeedling) ? s_kSeedlingBytes : (storage == s_kSapling) ? s_kSaplingBytes : 0;



    if (pointer != walk.directoryKey)
    {
        walk.writer.AddFinding (FindingKind::ProDosDirectoryPointer, block, std::format (L"{}'s entry points to directory block {} instead of {}", path, pointer, walk.directoryKey));
        walk.writer.AddCount   ({ block, offset + s_kHeaderPointer, pointer, walk.directoryKey, L"the directory pointer of " + path, 2 });
    }

    if (limit > 0 && eof > limit)
    {
        walk.writer.AddFinding (FindingKind::ProDosEofPastStorage, block, std::format (L"{}: the end of file is {} bytes, but a {} file is at most {}", path, eof,
                                                                                       storage == s_kSeedling ? L"seedling (one data block)" : L"sapling (one index block)", limit));
    }

    if (!IsValidName (entry))
    {
        walk.writer.AddFinding (FindingKind::ProDosNameInvalid, block, path + L": the file name isn't a valid ProDOS name");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosMapReader::CheckBitmapEnd
//
//  The bits for blocks past the end of the volume in the bitmap's block
//  marked used, as ProDOS's FORMAT writes them; one marked free could be
//  allocated.
//
////////////////////////////////////////////////////////////////////////////////

void ProDosMapReader::CheckBitmapEnd (FileMapWriter & writer, const Block & bitmap, int total)
{
    int  free = 0;



    for (int b = total; b < s_kBitsPerBlock; b++)
    {
        free += ((bitmap[b / 8] >> (7 - b % 8)) & 1) != 0 ? 1 : 0;
    }

    if (free > 0)
    {
        writer.AddFinding (FindingKind::ProDosBitmapPastEnd, -1, std::format (L"The volume bitmap marks {} blocks past the end of the volume free", free));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosMapReader::IsValidName
//
//  1 to 15 characters, a letter first, then letters, digits and periods.
//
////////////////////////////////////////////////////////////////////////////////

bool ProDosMapReader::IsValidName (const Byte * entry)
{
    int   length  = GetNameLength (entry);
    bool  isValid = length >= 1 && length <= s_kNameMax && entry[1] >= 'A' && entry[1] <= 'Z';



    for (int i = 2; isValid && i <= length; i++)
    {
        Byte  ch = entry[i];

        isValid = (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '.';
    }

    return isValid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosMapReader::ReadEntry
//
//  Storage type 0 with a name left in the entry is a deleted file; its
//  blocks are followed as the entry's counts suggest it was stored.
//
////////////////////////////////////////////////////////////////////////////////

void ProDosMapReader::ReadEntry (Walk & walk, const Byte * entry, const std::wstring & prefix, int block, int offset)
{
    int         storage = entry[0] >> 4;
    int         length  = GetNameLength (entry);
    int         key     = GetWord (entry + s_kKeyPointer);
    int         used    = GetWord (entry + s_kBlocksUsed);
    uint32_t    eof     = entry[s_kEof] | (entry[s_kEof + 1] << 8) | (entry[s_kEof + 2] << 16);
    int         index   = -1;
    MappedFile  file;



    if (length > 0 && storage != s_kHeader && storage != s_kVolumeHeader)
    {
        file.path          = prefix + ReadName (entry);
        file.type          = GetTypeName (entry[s_kFileType]);
        file.isLocked      = (entry[s_kAccess] & s_kWriteEnabled) == 0;
        file.recordedSize  = eof;
        file.recordedCount = used;
        file.isDeleted     = storage == 0;
        file.created       = entry[s_kCreated] | (entry[s_kCreated + 1] << 8) | (entry[s_kCreated + 2] << 16) | (static_cast<uint32_t> (entry[s_kCreated + 3]) << 24);
        file.modified      = entry[s_kModified] | (entry[s_kModified + 1] << 8) | (entry[s_kModified + 2] << 16) | (static_cast<uint32_t> (entry[s_kModified + 3]) << 24);
        index              = walk.writer.AddFile (std::move (file));

        if (storage == 0)
        {
            storage = (used <= 1) ? s_kSeedling : (used <= s_kPointers + 1) ? s_kSapling : s_kTree;
        }

        if (!walk.writer.GetFile (index).isDeleted)
        {
            CheckEntry (walk, entry, prefix + ReadName (entry), storage, block, offset);
        }

        if (storage == s_kSubdirectory)
        {
            walk.parentBlock = block;
            walk.parentEntry = (offset - s_kFirstEntry) / s_kEntryLength + 1;
            ReadDirectory (walk, key, prefix + ReadName (entry) + L"/", SectorRole::Subdirectory, index);
        }
        else if (storage == s_kExtended)
        {
            Block           extended = {};
            std::set<int>   visited;

            if (ReadChainBlock (walk, index, key, SectorRole::IndexBlock, visited, extended))
            {
                for (int fork : { 0, s_kResourceFork })
                {
                    ReadFork (walk, index, extended[fork] & 0x0F, GetWord (&extended[fork + 1]),
                              extended[fork + 5] | (extended[fork + 6] << 8) | (extended[fork + 7] << 16));
                }
            }
        }
        else
        {
            ReadFork (walk, index, storage, key, eof);
        }

        walk.writer.CheckCount (index, block, offset + s_kBlocksUsed, L"blocks-used count");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosMapReader::ReadFork
//
//  A seedling's one block, a sapling's index and its blocks, or a tree's
//  master index and each index under it, up to the blocks its end of file
//  needs; a pointer of 0 inside that is a hole.
//
////////////////////////////////////////////////////////////////////////////////

void ProDosMapReader::ReadFork (Walk & walk, int file, int storage, int key, uint32_t eof)
{
    int            blocks  = static_cast<int> ((eof + s_kBlockBytes - 1) / s_kBlockBytes);
    std::set<int>  visited;
    Block          master  = {};
    int            i       = 0;
    int            index   = 0;



    if (storage == s_kSeedling && key != 0)
    {
        walk.writer.Own (file, key < SectorSource::kBlocks ? key : -1, SectorRole::FileData);
    }
    else if (storage == s_kSapling)
    {
        ReadIndex (walk, file, key, std::min (std::max (blocks, 1), s_kPointers), visited);
    }
    else if (storage == s_kTree && ReadChainBlock (walk, file, key, SectorRole::IndexBlock, visited, master))
    {
        for (i = 0; i * s_kPointers < std::max (blocks, 1) && i < s_kPointers / 2; i++)
        {
            index = master[i] | (master[s_kPointers + i] << 8);

            if (index == 0)
            {
                for (int k = 0; k < std::min (s_kPointers, blocks - i * s_kPointers); k++)
                {
                    walk.writer.AddHole (file);
                }
            }
            else
            {
                ReadIndex (walk, file, index, std::min (s_kPointers, blocks - i * s_kPointers), visited);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosMapReader::ReadIndex
//
//  An index block's pointers, low bytes then high bytes.
//
////////////////////////////////////////////////////////////////////////////////

void ProDosMapReader::ReadIndex (Walk & walk, int file, int index, int blocks, std::set<int> & visited)
{
    Block  bytes = {};
    int    i     = 0;
    int    data  = 0;



    if (ReadChainBlock (walk, file, index, SectorRole::IndexBlock, visited, bytes))
    {
        for (i = 0; i < blocks; i++)
        {
            data = bytes[i] | (bytes[s_kPointers + i] << 8);

            if (data == 0)
            {
                walk.writer.AddHole (file);
            }
            else if (data >= SectorSource::kBlocks)
            {
                walk.writer.BreakChain (file, ChainReason::OutsideVolume, -1);
                break;
            }
            else
            {
                walk.writer.Own (file, data, SectorRole::FileData);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosMapReader::ReadChainBlock
//
//  A block of a file's own chain (an index, master index or extended key):
//  owned, then read; a block the chain cannot pass breaks it there.
//
////////////////////////////////////////////////////////////////////////////////

bool ProDosMapReader::ReadChainBlock (Walk & walk, int file, int block, SectorRole role, std::set<int> & visited, Block & outBlock)
{
    ChainReason  reason = ChainReason::None;
    bool         isRead = walk.writer.Step (block, visited, reason);



    if (isRead)
    {
        walk.writer.Own (file, block, role);
        isRead = walk.source.ReadBlock (block, outBlock);
        reason = isRead ? ChainReason::None : (walk.writer.GetResult (block) == SectorResult::Missing ? ChainReason::MissingSector : ChainReason::BadSector);
    }

    if (isRead && walk.writer.GetFile (file).isDeleted)
    {
        UnswapIndex (outBlock);
    }

    if (!isRead)
    {
        walk.writer.BreakChain (file, reason, block);
    }

    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosMapReader::UnswapIndex
//
//  ProDOS exchanges the halves of a deleted file's index blocks (ProDOS 8
//  Technical Note #23). Every high byte is at most the volume's last block's,
//  so a larger byte in the second half indicates an exchanged block.
//
////////////////////////////////////////////////////////////////////////////////

void ProDosMapReader::UnswapIndex (Block & index)
{
    constexpr int  kHighMax = (SectorSource::kBlocks - 1) >> 8;



    auto  middle    = index.begin() + s_kPointers;
    auto  isLowByte = [] (Byte value) { return value > kHighMax; };
    bool  isSwapped = std::none_of (index.begin(), middle, isLowByte) && std::any_of (middle, index.end(), isLowByte);



    if (isSwapped)
    {
        std::swap_ranges (index.begin(), middle, middle);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosMapReader::ReadName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ProDosMapReader::ReadName (const Byte * entry)
{
    std::wstring  name;
    int           length = GetNameLength (entry);



    for (int i = 0; i < length; i++)
    {
        Byte  ch = entry[1 + i];

        name.push_back ((ch >= 0x20 && ch < 0x7F) ? static_cast<wchar_t> (ch) : L'?');
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosMapReader::GetNameLength
//
//  A deleted entry's length is 0 but the name's characters are still there, so
//  a deleted name ends at the first character that isn't valid in one. An
//  entry never used has no characters.
//
////////////////////////////////////////////////////////////////////////////////

int ProDosMapReader::GetNameLength (const Byte * entry)
{
    int   length = entry[0] & 0x0F;
    bool  isName = entry[0] == 0 && entry[1] >= 'A' && entry[1] <= 'Z';



    while (isName && length < s_kNameMax)
    {
        Byte  ch = entry[1 + length];

        isName  = (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '.';
        length += isName ? 1 : 0;
    }

    return length;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosMapReader::GetTypeName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ProDosMapReader::GetTypeName (Byte type)
{
    return ProDosTypeNames::Format (type);
}
