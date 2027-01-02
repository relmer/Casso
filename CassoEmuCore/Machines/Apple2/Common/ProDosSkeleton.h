#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/SectorReadObserver.h"
#include "Devices/Disk/BlockImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosSkeleton
//
//  Pure ProDOS volume structures for a fresh 143,360-byte sector buffer.
//  Write lays down the canonical minimal 280-block
//  volume: directory key block 2 chained through 5, volume bitmap at block 6
//  (blocks 0-6 used), boot blocks zeroed. InstallBoot copies boot blocks 0-1
//  from a caller-supplied ProDOS master image and writes PRODOS +
//  BASIC.SYSTEM as real files so the volume boots.
//
//  The buffer is kept in DOS 3.3 LOGICAL sector layout like every other
//  skeleton; ProDOS blocks map onto it through the standard block ->
//  track/sector pairing. Format ordering is applied later by the builder.
//
////////////////////////////////////////////////////////////////////////////////

class ProDosSkeleton
{
public:
    static constexpr int  kTotalBlocks = 280;

    //  The most blocks a ProDOS volume addresses.
    static constexpr int  kMaxBlocks = 65535;

    //  An extended file's Finder information: FInfo, then FXInfo.
    static constexpr size_t  kFinderInfoBytes = 32;

    //  Empty formatted volume (data-only), at the buffer's size.
    static HRESULT  Write (vector<Byte> & buffer, const std::string & volumeName);

    //  Boot blocks + PRODOS + BASIC.SYSTEM from the master image.
    static HRESULT  InstallBoot (vector<Byte> & buffer, const vector<Byte> & usersDisk);

    //  A loader in an empty block 0 that prints "*** UNABLE TO LOAD PRODOS ***"
    //  and stops, as a ProDOS disk with no PRODOS file does. A block 0 with
    //  any loader already in it is left alone.
    static void     InstallNoSystemLoader (vector<Byte> & buffer);

    //  The volume directory header's name, or false when the buffer has no
    //  ProDOS volume directory.
    static bool     TryGetVolumeName (const vector<Byte> & buffer, std::string & outName);

    //  Byte offset of a position inside a ProDOS block within the DOS 3.3
    //  logical-sector buffer. Public so the file writer / reader, the block
    //  commands and the builder's tests address blocks the same single way.
    static size_t   GetBlockByteOffset    (int block, size_t offsetInBlock);
    static size_t   GetBlockByteOffset    (size_t bufferBytes, int block, size_t offsetInBlock);
    static int      GetBlockCount         (size_t bufferBytes);
    static bool     IsValidVolumeSize     (size_t bufferBytes);
    static bool     IsBlockOrder          (size_t bufferBytes);
    static int      GetReservedBlockCount (size_t bufferBytes);
    static int      GetReservedBlocks     (int volumeBlocks);
    static int      GetVolumeBlockCount   (const BlockImage & volume);
    static size_t   GetBitmapByteOffset   (const BlockImage & buffer, uint32_t block);

    //  A directory's entries a block, from its header: 13 as ProDOS writes,
    //  or fewer, as some SOS disks have. A value outside 1 to 13 is 13.
    static int   GetEntriesPerBlock     (Byte headerValue);
    static bool  IsEntriesPerBlockValid (Byte headerValue);

    //  Where the header's entries-a-block byte is in a directory's key block.
    static constexpr size_t  kEntriesPerBlockAt = 0x04 + 0x20;

    static constexpr int     kBlockByteSize   = 512;

    //  The volume directory's blocks and the volume bitmap's.
    static constexpr int     kDirKeyBlock     = 2;
    static constexpr int     kDirLastBlock    = 5;
    static constexpr int     kBitmapBlock     = 6;

private:
    static constexpr int     kBlocksPerTrack  = 8;

    static constexpr Byte    kStorageVolumeDir = 0xF0;
    static constexpr Byte    kAccessDefault    = 0xC3;
    static constexpr Byte    kEntryLength      = 0x27;
    static constexpr Byte    kEntriesPerBlock  = 0x0D;

    //  Directory-block layout: link pointers, then the first entry.
    static constexpr size_t  kOffPrevBlock   = 0x00;
    static constexpr size_t  kOffNextBlock   = 0x02;
    static constexpr size_t  kOffFirstEntry  = 0x04;

    //  Volume-directory header fields, relative to the header entry.
    static constexpr size_t  kHdrOffTypeName        = 0x00;
    static constexpr size_t  kHdrOffName            = 0x01;
    static constexpr size_t  kHdrOffAccess          = 0x1E;
    static constexpr size_t  kHdrOffEntryLength     = 0x1F;
    static constexpr size_t  kHdrOffEntriesPerBlock = 0x20;
    static constexpr size_t  kHdrOffFileCount       = 0x21;
    static constexpr size_t  kHdrOffBitmapPointer   = 0x23;
    static constexpr size_t  kHdrOffTotalBlocks     = 0x25;

    static constexpr size_t  kVolumeNameBytes = 15;

    //  File-entry fields, relative to the entry.
    static constexpr size_t  kEntOffTypeName      = 0x00;
    static constexpr size_t  kEntOffName          = 0x01;
    static constexpr size_t  kEntOffFileType      = 0x10;
    static constexpr size_t  kEntOffKeyPointer    = 0x11;
    static constexpr size_t  kEntOffBlocksUsed    = 0x13;
    static constexpr size_t  kEntOffEof           = 0x15;
    static constexpr size_t  kEntOffCreated       = 0x18;   // date word, then time word
    static constexpr size_t  kEntOffAccess        = 0x1E;
    static constexpr size_t  kEntOffAuxType       = 0x1F;
    static constexpr size_t  kEntOffModified      = 0x21;   // date word, then time word
    static constexpr size_t  kEntOffHeaderPointer = 0x25;

    //  GS/OS records the case of a name in the two bytes ProDOS 8 labeled
    //  version and min_version, which it never read. Bit 15 set means the
    //  remaining bits describe the name: bit 14 is its first character, bit 13
    //  the second, and a set bit means that character is lowercase. The name
    //  itself stays upper case, so ProDOS 8 reads the volume unchanged.
    //
    //  Apple's GS/OS Technical Note #8. `Desk.Accs` stores $B9C0.
    static constexpr size_t  kEntOffCaseFlags   = 0x1C;
    static constexpr Word    kCaseFlagsPresent  = 0x8000;
    static constexpr int     kCaseFirstCharBit  = 14;

    //  The storage-type nibble of a directory record. Zero means the record is
    //  INACTIVE -- either never used or deleted -- and a deleted one keeps its
    //  name so an undelete tool can find it, which is exactly why the name
    //  cannot be what decides.
    static constexpr Byte    kStorageInactive = 0x00;
    static constexpr Byte    kStorageSeedling = 0x10;
    static constexpr Byte    kStorageSapling  = 0x20;
    static constexpr Byte    kStorageTree     = 0x30;
    static constexpr Byte    kStorageSubdir   = 0xD0;

    //  An extended file: a data fork and a resource fork under one entry,
    //  whose key block has each fork's entry and the Finder information.
    static constexpr Byte    kStorageExtended      = 0x50;
    static constexpr size_t  kExtOffDataFork       = 0x000;
    static constexpr size_t  kExtOffFinderInfo     = 0x008;
    static constexpr size_t  kExtOffResourceFork   = 0x100;
    static constexpr size_t  kFinderInfoEntryBytes = 18;
    static constexpr size_t  kFinderInfoEntries    = 2;

    //  The first record of a subdirectory's key block is its own header, which
    //  has this storage nibble rather than the 0xD0 of the record that
    //  points at it from the parent.
    static constexpr Byte    kStorageSubdirHdr = 0xE0;

    //  Subdirectory header fields that the volume header does not have, all
    //  relative to the header record. ProDOS reads the last three to walk back
    //  up: which block holds the parent's record, which record it is, and how
    //  long one record is.
    static constexpr size_t  kHdrOffSubdirMarker      = 0x10;
    static constexpr size_t  kHdrOffParentPointer     = 0x23;
    static constexpr size_t  kHdrOffParentEntryNumber = 0x25;
    static constexpr size_t  kHdrOffParentEntryLength = 0x26;

    //  ProDOS stores 0x75 at the marker offset of every subdirectory header,
    //  and its own file manager checks for it before trusting the block.
    static constexpr Byte    kSubdirMarker = 0x75;

    //  Block pointers in an index block: 256 low bytes, then the 256 matching
    //  high bytes. Numerically the same as a sector's byte count, which is a
    //  coincidence worth not relying on.
    static constexpr size_t  kPointersPerIndex = 256;

    friend class ProDosReader;
    friend class ProDosFileWriter;
    friend class ProDosVolume;
    friend class ProDosVolumeWriter;
    friend class ProDosVolumeRemover;

    //  ProDOS block half -> DOS 3.3 logical sector within the track. Derived
    //  from the standard 2:1 ProDOS physical interleave composed with the
    //  DOS 3.3 physical-to-logical skew; row = block index within the track,
    //  column = 256-byte half.
    static constexpr int  kBlockHalfSector[kBlocksPerTrack][2] =
    {
        { 0, 14 }, { 13, 12 }, { 11, 10 }, { 9, 8 },
        { 7, 6 },  { 5, 4 },   { 3, 2 },   { 1, 15 },
    };

    static void  WriteWord   (vector<Byte> & buffer, int block, size_t offsetInBlock, Word value);
    static void  WriteBitmap (vector<Byte> & buffer, int blocks);
};





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosReader
//
//  Minimal ProDOS volume reader: walks the volume directory and extracts one
//  named file's contents (seedling / sapling / tree). Exists to pull PRODOS
//  and BASIC.SYSTEM out of the downloaded master image.
//
////////////////////////////////////////////////////////////////////////////////

struct ProDosForks
{
    vector<Byte>  data;
    vector<Byte>  resource;
    vector<Byte>  finderInfo;
    bool          isExtended = false;
};

class ProDosReader
{
public:
    static HRESULT  ExtractFile (const BlockImage   & volume,
                                 const std::string  & fileName,
                                 vector<Byte>       & outBytes,
                                 Byte               & outFileType,
                                 Word               & outAuxType);

    //  The same, for a file in the directory whose key block is given, which
    //  may be a subdirectory's.
    static HRESULT  ExtractFileFromDirectory (const BlockImage     & volume,
                                              int                    dirKeyBlock,
                                              const std::string    & fileName,
                                              vector<Byte>         & outBytes,
                                              Byte                 & outFileType,
                                              Word                 & outAuxType,
                                              ISectorReadObserver  * observer = nullptr);

    //  Both forks and the Finder information of an extended file; the data
    //  fork alone of any other.
    static HRESULT  ExtractForksFromDirectory (const BlockImage     & volume,
                                               int                    dirKeyBlock,
                                               const std::string    & fileName,
                                               ProDosForks          & outForks,
                                               Byte                 & outFileType,
                                               Word                 & outAuxType,
                                               ISectorReadObserver  * observer = nullptr);

    //  One fork's bytes from its storage type, key block and length.
    static HRESULT  ReadFork (const BlockImage     & volume,
                              Byte                   storage,
                              Word                   keyPointer,
                              uint32_t               eof,
                              ISectorReadObserver  * observer,
                              vector<Byte>         & outBytes);

    //  The numbers of one fork's data blocks, in order, with 0 for a sparse
    //  block. An index has all its entries here, so there can be more blocks
    //  than the fork's length has.
    static HRESULT  CollectForkBlocks (const BlockImage     & volume,
                                       Byte                   storage,
                                       Word                   keyPointer,
                                       ISectorReadObserver  * observer,
                                       vector<Word>         & outBlocks);

    //  One fork's entry in an extended key block.
    static void  ReadMiniEntry (const BlockImage   & volume, Word keyBlock, size_t at, Byte & outStorage, Word & outKey, uint32_t & outEof);

    //  A block's two sectors, to the observer if there is one.
    static void  NoteBlockRead (ISectorReadObserver * observer, size_t bufferBytes, int block);

    //  A block number the volume could actually hold. Every pointer walked here
    //  comes off the disk, so none of them may be trusted: block numbers index
    //  directly into the sector buffer, and an out-of-range one reads far past
    //  its end rather than merely returning something wrong.
    static bool  IsBlockInRange (const BlockImage   & volume, Word block);

private:
    //  False when the index block itself is unusable, so the caller reports an
    //  unreadable file instead of gathering garbage.
    static HRESULT  ReadExtendedForks (const BlockImage     & volume,
                                       Word                   keyBlock,
                                       ISectorReadObserver  * observer,
                                       ProDosForks          & outForks);

    static bool  AppendIndexedBlocks (const BlockImage     & volume,
                                      Word                   indexBlock,
                                      vector<Word>         & dataBlocks,
                                      ISectorReadObserver  * observer);
};





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosFileWriter
//
//  Writes a file into a ProDosSkeleton-formatted buffer: directory entry,
//  seedling / sapling data blocks, volume bitmap kept honest.
//
////////////////////////////////////////////////////////////////////////////////

class ProDosFileWriter
{
public:
    static HRESULT  WriteFile (vector<Byte>       & buffer,
                               const std::string  & fileName,
                               Byte                 fileType,
                               Word                 auxType,
                               const vector<Byte> & bytes);

private:
    static HRESULT  AllocateBlock (vector<Byte> & buffer, Word & outBlock);
};
