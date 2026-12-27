#include "Pch.h"

#include "FileTypes/WizardryVolume.h"
#include "FileTypes/WizardryMaze.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryVolume::ReadCount
//
//  A word, unsigned.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryVolume::ReadCount (std::span<const Byte> bytes, size_t at)
{
    return bytes[at] | (bytes[at + 1] << 8);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryVolume::TryAppendBlock
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryVolume::TryAppendBlock (std::span<const Byte> sectors, int block, std::vector<Byte> & ioBytes)
{
    if (block < 0 || (size_t) block >= sectors.size() / kBlockBytes)
    {
        return false;
    }

    for (size_t i = 0; i < kBlockBytes; i++)
    {
        ioBytes.push_back (sectors[ProDosSkeleton::GetBlockByteOffset (sectors.size(), block, i)]);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryVolume::TryFindFile
//
//  The first block of the file and the block after its last, from its
//  directory entry. The volume's entry comes before the files'.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryVolume::TryFindFile (std::span<const Byte> directory, const char * fileName, Extent & outExtent)
{
    int     count  = ReadCount (directory, kFileCountAt);
    size_t  length = strlen (fileName);



    for (size_t at = kEntryBytes; count > 0 && at + kEntryBytes <= directory.size(); at += kEntryBytes, count--)
    {
        const char  * name = (const char *) directory.data() + at + kNameAt + 1;

        if (directory[at + kNameAt] == length && length <= kNameMax && _strnicmp (name, fileName, length) == 0)
        {
            outExtent = Extent { ReadCount (directory, at), ReadCount (directory, at + 2) };
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryVolume::TryMapBlock
//
//  A volume block's place on a side, or false when the side doesn't have it.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryVolume::TryMapBlock (std::span<const Byte> map, int side, int block, int & outBlock)
{
    constexpr size_t  kSideBytes    = 4;
    constexpr size_t  kSegmentBytes = 6;
    size_t            at            = 2;
    int               segments      = 0;
    int               number        = 0;



    while (at + kSideBytes <= map.size() && ReadCount (map, at) != 0)
    {
        number   = ReadCount (map, at);
        segments = ReadCount (map, at + 2);
        at      += kSideBytes;

        for (; segments > 0 && at + kSegmentBytes <= map.size(); segments--, at += kSegmentBytes)
        {
            int  offset = block - ReadCount (map, at);

            if (number == side && offset >= 0 && offset < ReadCount (map, at + 4))
            {
                outBlock = ReadCount (map, at + 2) + offset;
                return true;
            }
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryVolume::TryOpen
//
//  A volume larger than the disk is one spread over sides, and its blocks
//  go through the map of the side the disk is.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryVolume::TryOpen (std::span<const Byte> sectors, const char * fileName, Source & outSource)
{
    std::vector<Byte>  directory;
    Extent             reloc;
    bool               isRead = true;



    outSource      = Source();
    outSource.side = WizardryMaze::GetSide (sectors);

    for (int block = 0; isRead && block < kDirectoryBlocks; block++)
    {
        isRead = TryAppendBlock (sectors, kDirectoryBlock + block, directory);
    }

    isRead = isRead && TryFindFile (directory, fileName, outSource.file);

    if (!isRead)
    {
        return false;
    }

    outSource.isSpread = (size_t) ReadCount (directory, kVolumeBlocksAt) > sectors.size() / kBlockBytes;
    isRead             = !outSource.isSpread || TryFindFile (directory, "SYSTEM.RELOC", reloc);

    for (int block = reloc.first; isRead && block < reloc.end; block++)
    {
        isRead = TryAppendBlock (sectors, block, outSource.map);
    }

    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryVolume::TryReadBlock
//
//  A block of the volume, or false when the disk doesn't have it.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryVolume::TryReadBlock (std::span<const Byte> sectors, const Source & source, int block, std::vector<Byte> & ioBytes)
{
    return (!source.isSpread || TryMapBlock (source.map, source.side, block, block)) && TryAppendBlock (sectors, block, ioBytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryVolume::TryReadBlocks
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryVolume::TryReadBlocks (std::span<const Byte> sectors, const char * fileName, int first, int count, std::vector<Byte> & outBytes)
{
    return TryReadBlocks (sectors, {}, fileName, first, count, outBytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryVolume::TryReadBlocks
//
//  A block that is on both disks is read from the first.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryVolume::TryReadBlocks (std::span<const Byte> sectors, std::span<const Byte> otherSide, const char * fileName, int first, int count, std::vector<Byte> & outBytes)
{
    Source  source;
    Source  other;
    bool    isRead = TryOpen (sectors, fileName, source) && first >= 0 && source.file.first + first + count <= source.file.end;



    outBytes.clear();

    other      = source;
    other.side = WizardryMaze::GetSide (otherSide);

    for (int i = 0; isRead && i < count; i++)
    {
        int  block = source.file.first + first + i;

        isRead = TryReadBlock (sectors, source, block, outBytes) || TryReadBlock (otherSide, other, block, outBytes);
    }

    if (!isRead)
    {
        outBytes.clear();
    }

    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryVolume::FindSide
//
////////////////////////////////////////////////////////////////////////////////

int WizardryVolume::FindSide (std::span<const Byte> sectors, const char * fileName, int block)
{
    Source  source;
    bool    isOpen = TryOpen (sectors, fileName, source) && source.isSpread;
    int     found  = 0;
    int     at     = 0;



    for (int side = 1; isOpen && found == 0 && side <= kMaxSides; side++)
    {
        found = TryMapBlock (source.map, side, source.file.first + block, at) ? side : 0;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryVolume::TryReadFile
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryVolume::TryReadFile (std::span<const Byte> sectors, const char * fileName, std::vector<Byte> & outBytes)
{
    Source  source;
    bool    isOpen = TryOpen (sectors, fileName, source) && source.file.end > source.file.first;



    outBytes.clear();

    if (!isOpen)
    {
        return false;
    }

    for (int block = source.file.first; block < source.file.end; block++)
    {
        if (!TryReadBlock (sectors, source, block, outBytes))
        {
            outBytes.resize (outBytes.size() + kBlockBytes, 0);
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryVolume::TryReadZone
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryVolume::TryReadZone (std::span<const Byte> sectors, int zone, size_t recordBytes, size_t zoneBytes, std::vector<Byte> & outBytes)
{
    static constexpr const char  * kpszFile = "DRAGON.DATA";
    std::vector<Byte>              header;
    size_t                         zoneAt   = 2 * (size_t) zone;
    int                            first    = 0;
    int                            blocks   = (int) ((zoneBytes + kBlockBytes - 1) / kBlockBytes);
    bool                           isFound  = TryReadBlocks (sectors, kpszFile, 0, 1, header) && ReadCount (header, kZoneSizesAt + zoneAt) == (int) recordBytes;



    outBytes.clear();

    if (!isFound)
    {
        return false;
    }

    first = ReadCount (header, kZoneBlocksAt + zoneAt);

    return first > 0 && TryReadBlocks (sectors, kpszFile, first, blocks, outBytes);
}
