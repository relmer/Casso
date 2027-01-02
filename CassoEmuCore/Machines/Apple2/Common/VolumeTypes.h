#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeTypes
//
//  What a caller passes into and gets back from a volume, normalized across
//  DOS 3.3 and ProDOS.
//
//  Fields a filesystem does not record are marked absent rather than left as
//  zero, using the has-flag idiom the command-line options already use: a load
//  address of $0000 and no load address at all are different answers, and a
//  single value cannot tell them apart. A caller that reads `loadAddress`
//  without checking `hasLoadAddress` gets a plausible lie.
//
////////////////////////////////////////////////////////////////////////////////

//
//  How a payload's bytes relate to what the guest will hold. Selects the
//  conversion in both directions; Verbatim is the absence of one.
//
//  THE THREE CONVERSIONS DIFFER IN WHETHER THEY ROUND-TRIP, and a caller
//  reasoning about "extract, edit, put back" needs to know which it is using:
//
//      Verbatim     No character conversion. Length and header semantics still
//                   apply -- those record where a file ENDS and are its
//                   identity, not a transformation. Never yields sector slack.
//
//      HostText     LOSSY, deliberately: decoding is many-to-one so that a real
//                   vendor file carrying mixed high and low bytes can be read at
//                   all. Host -> Apple -> host is the identity; the other
//                   direction normalizes, turning a plain space high and a
//                   CR/LF pair into one terminator.
//
//      Applesoft    Detokenizing and retokenizing is the LEAST likely of the
//                   three to round-trip exactly, because tokenizers normalize
//                   spacing and canonicalize forms. It is also where loss is
//                   most surprising: someone extracting a text file has opted
//                   into a conversion, while someone whose saved program comes
//                   back subtly reformatted has not. This must be settled
//                   deliberately when the tokenizer is built rather than
//                   inherited from whatever it happens to do.
//
//  Note that a DOS 3.3 binary needs no verbatim mode of its own: stripping the
//  four-byte header is REVERSIBLE, because reading reports the load address and
//  writing rebuilds the header from it. The raw form would be less useful, since
//  the caller would then have to parse the header itself.
//
enum class PayloadEncoding
{
    Verbatim,           // Bytes as they are, in and out. Lossless.
    HostText,           // Host text <-> Apple text. Lossy in the Apple direction.
    ApplesoftListing,   // Host text listing <-> tokenized form. Loss to be settled.
};



//
//  How a text file's bytes are laid out on its file system, which selects the
//  conversion to and from host text. It follows the payload, so a caller that
//  has only a payload converts it correctly.
//
enum class PayloadTextForm
{
    AppleHighAscii,     // DOS 3.3, ProDOS and HFS: high-bit or plain characters, $8D or $0D line ends
    PascalPages,        // Apple Pascal: a header, then pages of indent-coded lines
    CpmRecords,         // CP/M: CR LF line ends, ended by $1A in the last record
};



//
//  One catalog record. `sizeUnits` counts whatever the filesystem allocates in
//  -- sectors for DOS 3.3, blocks for ProDOS -- because the two are not
//  interchangeable and pretending otherwise invites an off-by-eight.
//
struct FileEntry
{
    std::string  name;
    Byte         type           = 0;
    bool         isLocked       = false;
    bool         isDirectory    = false;
    uint32_t     sizeUnits      = 0;
    uint32_t     eofBytes       = 0;
    Word         loadAddress    = 0;
    Word         auxType        = 0;
    bool         hasEofBytes    = false;   // ProDOS records an exact length; DOS 3.3 does not
    bool         hasLoadAddress = false;
    bool         hasAuxType     = false;

    //  When the file was last written, as Unix seconds. ProDOS records one per
    //  entry; DOS 3.3 records nothing, and a zero here would read as 1970.
    int64_t      modifiedUnix   = 0;
    bool         hasModified    = false;

    //  ProDOS's access byte and its date and time words as stored, for an
    //  editor that writes back the values it read. DOS 3.3 doesn't store them.
    Byte         access         = 0;
    bool         hasAccess      = false;
    Word         createdDate    = 0;
    Word         createdTime    = 0;
    Word         modifiedDate   = 0;
    Word         modifiedTime   = 0;
    bool         hasDates       = false;

    //  A ProDOS extended file's resource fork length, beside the data fork's
    //  in eofBytes.
    uint32_t     resourceForkBytes = 0;
    bool         hasResourceFork   = false;

    //  Where the entry sits in its directory's catalog, from 0. DOS 3.3 names
    //  can repeat, and this distinguishes two entries with the same name.
    size_t       catalogIndex   = 0;

    //  Apple Pascal's first block and bytes in the last block.
    int          firstBlock     = 0;
    Word         lastBlockBytes = 0;

    //  CP/M's 128-byte records, directory entries, user number and attributes.
    uint32_t     records        = 0;
    uint32_t     extents        = 0;
    int          user           = 0;
    bool         isReadOnly     = false;
    bool         isSystem       = false;

    //  Bytes in one of sizeUnits where the volume's unit size varies, as a
    //  CP/M block does; 0 means the usual unit of the volume's kind.
    uint32_t     unitBytes      = 0;
};



//
//  Which computers a ProDOS volume starts. An Apple II starts from the
//  Apple II loader in block 0 and the PRODOS file. An Apple /// starts from
//  the SOS loader, in block 0 on a disk SOS formatted or in block 1 on one
//  ProDOS formatted, and the SOS.KERNEL, SOS.DRIVER and SOS.INTERP files. A
//  volume can start both, or neither.
//
struct StartupSystems
{
    bool  appleII  = false;
    bool  appleIII = false;

    bool  operator== (const StartupSystems & other) const = default;
};



//
//  Everything a listing reports, including what could NOT be read. Damage is
//  part of the result rather than an error, because a partial catalog is still
//  worth having -- the developer this feature serves is recovering old disks.
//
struct VolumeListing
{
    std::string               volumeName;   // ProDOS
    Byte                      volumeNumber    = 0;   // DOS 3.3
    bool                      hasVolumeName   = false;
    bool                      hasVolumeNumber = false;
    bool                      isDos32         = false;   // 13 sectors a track
    bool                      isSos           = false;   // ProDOS volume with the SOS loader in block 0
    uint32_t                  totalUnits      = 0;
    uint32_t                  freeUnits       = 0;
    std::vector<FileEntry>    entries;
    std::vector<std::string>  damage;   // empty means a clean read
    bool                      isReadOnly      = false;   // opened read-only to prevent further damage, or write-protected by a flag in the image

    //  Apple Pascal: the file count its directory records, valid entries or not.
    uint32_t                  directoryFiles  = 0;

    //  ProDOS: the computers the volume starts.
    StartupSystems            startup;

    //  Bytes in one of totalUnits and freeUnits where the volume's unit size
    //  varies, as a CP/M block does; 0 means the usual unit of its kind.
    uint32_t                  unitBytes       = 0;
};



//
//  The bytes of one file plus what is needed to place it correctly.
//
//
//  The auxiliary type is kept separate from the load address even though ProDOS
//  stores them in the same field. For a binary they are the same number; for a
//  text file the auxiliary type is a record length and means nothing about
//  where the file loads. Collapsing them would make a caller that asks "where
//  does this load?" get an answer for files that do not load anywhere.
//
struct FilePayload
{
    std::vector<Byte>  bytes;
    Byte               type           = 0;
    Word               loadAddress    = 0;
    Word               auxType        = 0;
    bool               hasLoadAddress = false;
    bool               hasAuxType     = false;
    PayloadEncoding    encoding       = PayloadEncoding::Verbatim;
    PayloadTextForm    textForm       = PayloadTextForm::AppleHighAscii;

    //  The access byte and dates the file had where it was read, so a copy
    //  to another disk is locked, and dated, as the original is. ProDOS's
    //  access byte, whose write-enable bit is a DOS 3.3 lock.
    Byte               access         = 0;
    bool               hasAccess      = false;
    Word               createdDate    = 0;
    Word               createdTime    = 0;
    Word               modifiedDate   = 0;
    Word               modifiedTime   = 0;
    bool               hasDates       = false;

    //  A resource fork and the Finder information beside the data fork in
    //  bytes, from a ProDOS extended file, AppleSingle or AppleDouble. Finder
    //  information is the 16 bytes of FInfo then the 16 of FXInfo, and empty
    //  for none.
    std::vector<Byte>  resourceFork;
    std::vector<Byte>  finderInfo;
    bool               hasResourceFork = false;

    //  ProDOS's access bytes for a file unlocked and locked, and the
    //  write-enable bit, which is clear in a locked file.
    static constexpr Byte  kAccessUnlocked    = 0xC3;
    static constexpr Byte  kAccessLocked      = 0x01;
    static constexpr Byte  kAccessWriteEnable = 0x02;

    //  CP/M's SYS attribute.
    bool               isSystem       = false;

    bool  IsLocked() const { return hasAccess && (access & kAccessWriteEnable) == 0; }
};



//
//  The catalog fields IVolume::SetAttributes changes, each only when its has
//  flag is set. The access byte is ProDOS's; on DOS 3.3 a clear write-enable
//  bit locks the file. The aux type is a DOS 3.3 binary's load address, which
//  lives in the file's first two bytes. Dates are ProDOS's date and time words.
//
struct FileAttributes
{
    Byte  type         = 0;
    Word  auxType      = 0;
    Byte  access       = 0;
    Word  createdDate  = 0;
    Word  createdTime  = 0;
    Word  modifiedDate = 0;
    Word  modifiedTime = 0;
    bool  hasType      = false;
    bool  hasAuxType   = false;
    bool  hasAccess    = false;
    bool  hasCreated   = false;
    bool  hasModified  = false;
};



//
//  What a delete actually did, as opposed to what it was asked to do.
//
//  Removing a file is the one operation here that can quietly damage a
//  DIFFERENT file, and the damage surfaces only when someone reads that other
//  file -- possibly weeks later. So the result is not a bare success: a delete
//  frees only what the deleted file uniquely owned, and everything it declined
//  to free is named here rather than being silently reclaimed or silently lost.
//
//  `leakedUnits` is space that stays allocated with nothing readable owning it.
//  That is recoverable at any time by a later pass; a unit freed while another
//  file still references it is not recoverable at all, which is why the
//  asymmetry runs this way.
//
struct DeleteOutcome
{
    std::vector<uint32_t>     freedUnits;
    std::vector<uint32_t>     leakedUnits;
    std::vector<std::string>  warnings;
    bool                      catalogFullyParsed = true;
    bool                      chainWasDamaged    = false;
};




//
//  One entry a directory removal would remove.
//
struct DirectoryRemovalEntry
{
    std::string  path;                  // from the volume directory
    bool         isDirectory = false;
    bool         isLocked    = false;
    uint32_t     blocks      = 0;
};




//
//  What removing a directory would remove, computed before anything is
//  written.
//
//  REMOVING A DIRECTORY IS THE ONE DELETE WHOSE EXTENT NOBODY CAN SEE. A file
//  is one name and one size; a directory can hold hundreds of entries and
//  several directories below them, and the person typing the command is
//  answering for all of it. So the whole list, the locked entries within it and
//  the total blocks are produced first, for a caller to show and to be
//  answered on.
//
//  Entries are in REMOVAL ORDER -- the contents of a directory before the
//  directory itself -- so a caller applying them in order never removes a
//  directory that still holds something.
//
struct DirectoryRemovalPlan
{
    std::vector<DirectoryRemovalEntry>  entries;
    uint32_t                            blocksFreed        = 0;
    bool                                hasLockedEntries   = false;
    bool                                catalogFullyParsed = true;
};
