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
//  WizardryVolume::TryReadBlocks
//
//  A volume larger than the disk is one spread over sides, and its blocks
//  go through the map of the side the disk is.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryVolume::TryReadBlocks (std::span<const Byte> sectors, const char * fileName, int first, int count, std::vector<Byte> & outBytes)
{
    std::vector<Byte>  directory;
    std::vector<Byte>  map;
    Extent             file;
    Extent             reloc;
    bool               isSpread = false;
    bool               isRead   = true;
    int                side     = WizardryMaze::GetSide (sectors);



    outBytes.clear();

    for (int block = 0; isRead && block < kDirectoryBlocks; block++)
    {
        isRead = TryAppendBlock (sectors, kDirectoryBlock + block, directory);
    }

    isRead = isRead && TryFindFile (directory, fileName, file) && first >= 0 && file.first + first + count <= file.end;

    if (!isRead)
    {
        return false;
    }

    isSpread = (size_t) ReadCount (directory, kVolumeBlocksAt) > sectors.size() / kBlockBytes;
    isRead   = !isSpread || TryFindFile (directory, "SYSTEM.RELOC", reloc);

    for (int block = reloc.first; isRead && block < reloc.end; block++)
    {
        isRead = TryAppendBlock (sectors, block, map);
    }

    for (int i = 0; isRead && i < count; i++)
    {
        int  block = file.first + first + i;

        isRead = (!isSpread || TryMapBlock (map, side, block, block)) && TryAppendBlock (sectors, block, outBytes);
    }

    if (!isRead)
    {
        outBytes.clear();
    }

    return isRead;
}





