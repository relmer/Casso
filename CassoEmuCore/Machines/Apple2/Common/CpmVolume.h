#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/IVolume.h"
#include "Machines/Apple2/Common/SectorReadObserver.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CpmVolume
//
//  A CP/M 2.2 filesystem on an Apple II 140K disk, over a flat sector buffer in
//  DOS logical order.
//
//  Allocation blocks are 1 KB, four 256-byte CP/M sectors, numbered from track
//  3. CP/M sector n is physical sector 3n mod 16. Blocks 0 and 1 are the
//  directory. A block number past the data area wraps to tracks 0 to 2, which
//  is where a boot disk's system entry in user 31 points. Each directory entry
//  has a user number, an 8.3 name, an extent number, a count of 128-byte records
//  and up to 16 block numbers. There is no free map: a block no entry lists is
//  free. A free entry has a first byte of $E5.
//
//  A file's name in this class is NAME.TYP, or U:NAME.TYP for a user other than
//  0. A file's length is a count of 128-byte records, so its size is a multiple
//  of 128 bytes, and a text file ends at its first $1A.
//
//  Addressing for the integrity pass is one unit per block.
//
////////////////////////////////////////////////////////////////////////////////

class CpmVolume : public IVolume
{
public:
    static constexpr uint32_t  kVolumeBlocks      = 128;
    static constexpr uint32_t  kUnitCount         = 140;
    static constexpr int       kDirectoryTrack    = 3;
    static constexpr int       kDirectoryBlocks   = 2;
    static constexpr int       kSectorsPerBlock   = 4;
    static constexpr int       kEntries           = 64;
    static constexpr int       kCompatibleEntries = 48;
    static constexpr size_t    kEntryBytes        = 32;
    static constexpr size_t    kBlockBytes        = 1024;
    static constexpr size_t    kRecordBytes       = 128;
    static constexpr Byte      kFree              = 0xE5;
    static constexpr Byte      kTextEnd           = 0x1A;

    //  The buffer is accessed by reference and isn't modified.
    explicit CpmVolume (const vector<Byte> & sectors);

    void     SetReadObserver (ISectorReadObserver * observer) { m_readObserver = observer; }

    HRESULT  Enumerate (VolumeListing & outListing) const override;
    HRESULT  Read      (const FilePath & path, FilePayload & outPayload) const override;

    HRESULT  Write     (const FilePath     & path,
                        const FilePayload  & payload,
                        vector<Byte>       & outBuffer) const override;

    HRESULT  Delete    (const FilePath & path, vector<Byte> & outBuffer) const override;

    HRESULT  Delete    (const FilePath  & path,
                        vector<Byte>    & outBuffer,
                        DeleteOutcome   & outOutcome) const override;

    HRESULT  BuildIntegrityReport (VolumeIntegrityReport & outReport) const override;
    HRESULT  SetStartupProgram    (const FilePath & path, vector<Byte> & outBuffer) const override;

    HRESULT  Rename    (const FilePath     & from,
                        const std::string  & to,
                        vector<Byte>       & outBuffer) const override;

    HRESULT  SetAttributes (const FilePath        & path,
                            const FileAttributes  & attributes,
                            vector<Byte>          & outBuffer) const override;

    //  Whether the directory looks like CP/M's, from its entries alone, since
    //  CP/M has no signature. A file entry and nothing invalid is enough. A
    //  directory where every slot is free, each one all $E5 or the remains of an
    //  erased entry, is an empty CP/M disk, which is what CP/M's FORMAT and
    //  `disk create` make.
    static bool  IsFound (const vector<Byte> & sectors);

    //  Whether a directory with damaged entries among good ones is CP/M's: at
    //  least three entries pass a stricter check, and they are more than half
    //  of the slots in use. The others are skipped, and the disk is read-only.
    static bool  IsFoundLenient (const vector<Byte> & sectors);

    //  Whether the disk is read that way, or its directory has invalid entries,
    //  so that every change fails with ERROR_WRITE_PROTECT.
    bool         IsReadOnly () const;
    static bool  IsReadOnly (const vector<Byte> & sectors);

    //  A blank disk as CP/M's FORMAT leaves it: $E5 in every byte.
    static void  WriteBlank (vector<Byte> & outSectors);

    //  Whether tracks 0 to 2 have anything on them, which a boot disk's system
    //  does and a blank disk's fill doesn't.
    static bool  HasSystemTracks (const vector<Byte> & sectors);

    //  Tracks 0 to 2 of `source`, onto a new volume, with any user 31 entry whose
    //  blocks wrap onto them, so that CP/AM can't allocate them.
    static HRESULT  InstallSystem (const vector<Byte> & source, vector<Byte> & ioSectors);

    //  The buffer offset of a block's nth 256-byte sector.
    static size_t  GetSectorOffset (int block, int sector);

    //  The sector numbers in the buffer, track * 16 + sector, of the directory.
    static vector<size_t>  GetDirectorySectors ();

    //  An optional user of 0 to 15 and a colon, then 1 to 8 characters and an
    //  optional period and up to 3 more, with no space or any of < > , ; : = ? * [ ].
    static bool  IsValidName (const std::string & name);

    //  A text file's bytes up to its first $1A, in seven bits.
    static void  DecodeText (std::span<const Byte> bytes, std::string & outText);

    //  Host text with each line ending in CR LF, and a $1A at the end.
    static void  EncodeText (const std::string & text, vector<Byte> & outBytes);

private:
    //  One directory entry, as stored.
    struct RawEntry
    {
        int                   slot       = 0;
        int                   user       = 0;
        int                   extent     = 0;
        int                   records    = 0;
        bool                  isReadOnly = false;
        bool                  isSystem   = false;
        std::string           name;
        std::array<Byte, 16>  blocks     = {};
    };

    //  A file's entries in extent order.
    struct RawFile
    {
        std::string       name;
        bool              isFixed    = false;
        bool              isReadOnly = false;
        bool              isSystem   = false;
        vector<RawEntry>  extents;
    };

    //  The name's parts, space padded, and its user.
    struct ParsedName
    {
        int                   user = 0;
        std::array<char, 11>  name = {};
    };

    static bool         TryParseName     (const std::string & name, ParsedName & outParsed);
    static std::string  MakeName         (const ParsedName & parsed);
    static bool         IsPlausibleEntry (std::span<const Byte> entry);
    static bool         IsVisibleEntry   (std::span<const Byte> entry);
    static bool         IsFreeSlot       (std::span<const Byte> entry);
    static std::string  GetExtentKey     (std::span<const Byte> entry);
    static bool         HasInvalidEntry  (const vector<Byte> & sectors);

    void  ReadDirectory (vector<Byte> & outDirectory) const;
    void  ReadBlock     (int block, std::span<Byte> outBytes) const;

    //  The directory sectors of a buffer, end to end.
    static void  CopyDirectory (const vector<Byte> & sectors, vector<Byte> & outDirectory);

    //  The files in order of each one's first entry, and how many entries
    //  aren't free or valid. Invalid bytes past kCompatibleEntries aren't
    //  counted unless the disk is one with more entries than that. The slots
    //  in `skipped` count as invalid.
    static void  CollectFiles (const vector<Byte>     & directory,
                               vector<RawFile>        & outFiles,
                               int                    & outInvalid,
                               const std::set<int>    * skipped = nullptr);

    //  The same, with the slots a read-only disk skips left out.
    void  CollectVolumeFiles (const vector<Byte> & directory, vector<RawFile> & outFiles, int & outInvalid) const;

    //  Whether only the lenient read finds the disk.
    bool  IsLenientRead() const;

    //  The slots in use that a lenient read skips, and how many slots are in
    //  use: an entry that isn't plausible, has a user other than 0 to 15 or the
    //  system's 31, lists a block another entry lists, or has the extent
    //  number of another entry of the same file.
    static std::set<int>  CollectSkippedSlots (const vector<Byte> & directory, int & outInUse);

    //  How many slots this disk's system reads: kEntries when a valid entry is
    //  past kCompatibleEntries, which only a system that reads them could have
    //  written, and kCompatibleEntries otherwise.
    static int   GetSlotLimit (const vector<Byte> & directory);

    //  The blocks below kVolumeBlocks that invalid entries list, when their first
    //  byte is a user number, so real CP/M reads them as files.
    static std::set<Byte>  CollectStrayBlocks (const vector<Byte> & directory);

    static bool  TryFindFile  (const vector<RawFile> & files, const std::string & name, size_t & outIndex);
    static void  FillEntry    (const RawFile & file, size_t index, FileEntry & outEntry);
    static int   CountRecords (const RawFile & file);

    static void     WriteBlockBytes (vector<Byte> & buffer, int block, std::span<const Byte> bytes);
    static void     WriteDirectory  (vector<Byte> & buffer, const vector<Byte> & directory);
    static HRESULT  HandBackResult  (const VolumeIntegrityReport & before, const vector<Byte> & result, vector<Byte> & outBuffer);

    const vector<Byte> &   m_sectors;
    ISectorReadObserver  * m_readObserver = nullptr;
};
