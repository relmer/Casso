#pragma once

#include "Pch.h"

struct VolumeListing;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskId
//
//  The 16 random bytes a format and verify writes to a disk's ID sector, so
//  a later pass of the same run can find that the disk is the one it
//  formatted.
//
////////////////////////////////////////////////////////////////////////////////

using DiskId = std::array<Byte, 16>;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheckSectorTrack
//
//  The sectors of one track in a disk check reply. bytes is 16 sectors of 256
//  bytes in physical order, the order of the address fields. Bit P of readMask
//  is set when physical sector P read, and the bytes of any other sector are
//  not used.
//
////////////////////////////////////////////////////////////////////////////////

struct DiskCheckSectorTrack
{
    int                track    = 0;
    Word               readMask = 0;
    std::vector<Byte>  bytes;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheckReply
//
//  The decoded reply of the disk check command: the write-protect flag, then
//  for each of the 35 tracks the number of address fields that read with the
//  16-sector prologue (D5 AA 96) and with the 13-sector prologue (D5 AA B5),
//  then the sectors of the tracks that were sent (0, 1, 2, 3, and 17) that
//  read.
//
////////////////////////////////////////////////////////////////////////////////

struct DiskCheckReply
{
    static constexpr int  kTrackCount      = 35;
    static constexpr int  kSectorsPerTrack = 16;
    static constexpr int  kSectorBytes     = 256;

    bool                                  isWriteProtected = false;
    std::array<int, kTrackCount>          fields16         = {};
    std::array<int, kTrackCount>          fields13         = {};
    std::vector<DiskCheckSectorTrack>     sectorTracks;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheckClass, DiskCheckFormat, DiskCheckBlocked
//
////////////////////////////////////////////////////////////////////////////////

enum class DiskCheckClass
{
    Blank,
    Blocked,
    Data,
};


enum class DiskCheckFormat
{
    None,
    Dos33,
    Dos32,
    ProDos,
    Pascal,
    Cpm,
    Unknown,
};


enum class DiskCheckBlocked
{
    None,
    CassoLink,
    Dos33SystemMaster,
    ProDosUsersDisk,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheckResult
//
//  What a disk is, for the writing tests. format is DiskCheckFormat::None for a blank disk.
//  volumeName is the ProDOS or Pascal volume name, and volumeNumber is the
//  DOS 3.3 volume number, when the format has one. blockedDisk indicates
//  which disk a Blocked result is. isWriteProtected is independent of the
//  class. diskId is the ID a format and verify wrote, when hasDiskId is set,
//  and isIdSectorRead is set when the sector the ID is in was read.
//  hasFiles is set when the volume's catalog lists a file.
//
////////////////////////////////////////////////////////////////////////////////

struct DiskCheckResult
{
    DiskCheckClass    diskClass        = DiskCheckClass::Blank;
    DiskCheckFormat   format           = DiskCheckFormat::None;
    DiskCheckBlocked  blockedDisk      = DiskCheckBlocked::None;
    std::string       volumeName;
    bool              hasVolumeName    = false;
    int               volumeNumber     = 0;
    bool              hasVolumeNumber  = false;
    bool              isWriteProtected = false;
    DiskId            diskId           = {};
    bool              hasDiskId        = false;
    bool              isIdSectorRead   = false;
    bool              hasFiles         = false;

    bool  IsBlank   () const { return diskClass == DiskCheckClass::Blank;   }
    bool  IsBlocked () const { return diskClass == DiskCheckClass::Blocked; }
    bool  HasData   () const { return diskClass == DiskCheckClass::Data;    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck
//
//  Classifies the disk in a drive from a disk check reply as blank, blocked,
//  or data, and words the messages that follow from it.
//
//  Blocked: the CassoLink disk, the DOS 3.3 System Master, and the ProDOS
//  User's Disk. Data: any address field on any of the 35 tracks of a disk
//  that is not blocked, whether or not the disk has files or a recognized
//  format. Blank: no address field on any track, which is an unformatted
//  disk, a copy-protected disk, or an empty drive.
//
////////////////////////////////////////////////////////////////////////////////

class DiskCheck
{
public:
    static constexpr const char *  kCassoLinkVolume   = "CASSOLINK";
    static constexpr const char *  kCassoLinkFile     = "CASSOLINK";
    static constexpr const char *  kUsersDiskVolume   = "USERS.DISK";

    //  A catalog that has at least this many of the System Master's files is
    //  the System Master or a copy of it.
    static constexpr int           kMasterFileMinimum = 6;

    //  A volume with at least this many of the User's Disk files is the
    //  User's Disk or a copy of it.
    static constexpr int           kUsersFileMinimum  = 2;

    static DiskCheckResult  Classify (const DiskCheckReply & reply);

    //  The message of a blocked disk, or empty for DiskCheckBlocked::None.
    static std::string  GetBlockedMessage    (DiskCheckBlocked blocked);

    //  The confirmation text for a disk with data or a disk with no readable
    //  address field, or empty for a blocked disk.
    static std::string  GetConfirmationText  (const DiskCheckResult & result);

    //  The message for a write-protected disk.
    static std::string  GetWriteProtectedMessage();

    //  The disk as one DOS-ordered 35-track image, with zeros for every sector
    //  the reply does not have.
    static void         BuildImage           (const DiskCheckReply & reply, std::vector<Byte> & outImage);

private:
    static constexpr int  kMasterFileCount = 14;
    static constexpr int  kUsersFileCount  = 5;

    static const char * const  s_kMasterFiles[kMasterFileCount];
    static const char * const  s_kUsersFiles[kUsersFileCount];

    static bool              HasAddressFields   (const DiskCheckReply & reply);
    static void              FindDiskId         (const DiskCheckReply & reply, DiskCheckResult & ioResult);
    static bool              IsThirteenSector   (const DiskCheckReply & reply);
    static DiskCheckFormat   GetFormat          (const std::vector<Byte> & image);
    static bool              TryEnumerate       (const std::vector<Byte> & image, DiskCheckFormat format, VolumeListing & outListing);
    static void              SetVolumeDetails   (const VolumeListing & listing, DiskCheckResult & ioResult);
    static DiskCheckBlocked  FindBlockedDisk    (const DiskCheckResult & result, const VolumeListing & listing);
    static bool              IsSystemMaster     (const VolumeListing & listing);
    static bool              IsUsersDisk        (const VolumeListing & listing);
    static bool              IsCassoLinkDisk    (const VolumeListing & listing);
    static int               CountFiles         (const VolumeListing & listing, const char * const * fileNames, int fileNameCount);
    static bool              HasFile            (const VolumeListing & listing, const char * name);
    static std::string       ToUpper            (const std::string & text);
    static std::string       TrimTrailing       (const std::string & text);
    static std::string       FormatQuoted       (const std::string & name);
    static std::string       GetDescription     (const DiskCheckResult & result);
};
