#include "Pch.h"

#include "CassoLink/Diagnostics/DiskCheck.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/SectorInterleave.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Machines/Apple2/Common/VolumeTypes.h"





const char * const DiskCheck::s_kMasterFiles[DiskCheck::kMasterFileCount] =
{
    "APPLESOFT", "INTBASIC", "FPBASIC", "LOADER.OBJ0", "MASTER CREATE", "COPYA", "FID",
    "MUFFIN", "CONVERT13", "BOOT13", "START13", "RENUMBER", "FILEM", "CHAIN",
};


const char * const DiskCheck::s_kUsersFiles[DiskCheck::kUsersFileCount] =
{
    "FILER", "CONVERT", "MOIRE", "HYPNOSIS", "ANIMALS",
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck::Classify
//
//  A disk with no address field on any track is blank. A disk that reads
//  with the 13-sector prologue more than the 16-sector one is DOS 3.2. The
//  rest are recognized from the sectors of tracks 0, 1, 2, 3, and 17, and a
//  disk with address fields and no recognized file system is data of an
//  unknown format.
//
////////////////////////////////////////////////////////////////////////////////

DiskCheckResult DiskCheck::Classify (const DiskCheckReply & reply)
{
    DiskCheckResult    result;
    std::vector<Byte>  image;
    VolumeListing      listing;
    bool               hasData    = HasAddressFields (reply);
    bool               isThirteen = hasData && IsThirteenSector (reply);
    bool               isListed   = false;



    result.isWriteProtected = reply.isWriteProtected;

    FindDiskId (reply, result);

    if (hasData)
    {
        result.diskClass = DiskCheckClass::Data;
        result.format    = DiskCheckFormat::Dos32;
    }

    if (hasData && !isThirteen)
    {
        BuildImage (reply, image);

        result.format = GetFormat (image);
        isListed      = TryEnumerate (image, result.format, listing);

        if (isListed)
        {
            SetVolumeDetails (listing, result);

            result.blockedDisk = FindBlockedDisk (result, listing);
        }

        if (result.blockedDisk != DiskCheckBlocked::None)
        {
            result.diskClass = DiskCheckClass::Blocked;
        }
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck::FindDiskId
//
//  The ID sector is a physical sector of track 0, which the reply has when
//  it read.
//
////////////////////////////////////////////////////////////////////////////////

void DiskCheck::FindDiskId (const DiskCheckReply & reply, DiskCheckResult & ioResult)
{
    std::span<const Byte>  sector;
    bool                   hasSector = false;



    for (const DiskCheckSectorTrack & track : reply.sectorTracks)
    {
        hasSector = track.track == TrackVerifyTest::kDiskIdTrack
                 && (track.readMask & (1u << TrackVerifyTest::kDiskIdSector)) != 0
                 && track.bytes.size() == (size_t) DiskCheckReply::kSectorsPerTrack * DiskCheckReply::kSectorBytes;

        if (hasSector)
        {
            sector                  = std::span<const Byte> (track.bytes).subspan ((size_t) TrackVerifyTest::kDiskIdSector * DiskCheckReply::kSectorBytes, DiskCheckReply::kSectorBytes);
            ioResult.isIdSectorRead = true;
            ioResult.hasDiskId      = TrackVerifyTest::TryReadDiskId (sector, ioResult.diskId);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck::BuildImage
//
//  Physical sector P of a track is the DOS-ordered image's sector
//  SectorInterleave::GetDosFileIndexForPhysicalSector (P), so the file
//  system readers see the same buffer a .dsk file has.
//
////////////////////////////////////////////////////////////////////////////////

void DiskCheck::BuildImage (const DiskCheckReply & reply, std::vector<Byte> & outImage)
{
    size_t  trackBytes = (size_t) DiskCheckReply::kSectorsPerTrack * DiskCheckReply::kSectorBytes;
    size_t  from       = 0;
    size_t  to         = 0;
    int     fileIndex  = 0;



    outImage.assign ((size_t) DiskCheckReply::kTrackCount * trackBytes, 0);

    for (const DiskCheckSectorTrack & sectorTrack : reply.sectorTracks)
    {
        bool  isTrackValid = sectorTrack.track >= 0 && sectorTrack.track < DiskCheckReply::kTrackCount;
        bool  isLongEnough = sectorTrack.bytes.size() >= trackBytes;

        if (!isTrackValid || !isLongEnough)
        {
            continue;
        }

        for (int physical = 0; physical < DiskCheckReply::kSectorsPerTrack; physical++)
        {
            bool  isRead = (sectorTrack.readMask & (Word) (1u << physical)) != 0;

            if (!isRead)
            {
                continue;
            }

            fileIndex = SectorInterleave::GetDosFileIndexForPhysicalSector (physical);
            from      = (size_t) physical * DiskCheckReply::kSectorBytes;
            to        = (size_t) sectorTrack.track * trackBytes + (size_t) fileIndex * DiskCheckReply::kSectorBytes;

            std::copy_n (sectorTrack.bytes.begin() + (ptrdiff_t) from, DiskCheckReply::kSectorBytes, outImage.begin() + (ptrdiff_t) to);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck::HasAddressFields
//
////////////////////////////////////////////////////////////////////////////////

bool DiskCheck::HasAddressFields (const DiskCheckReply & reply)
{
    bool  hasFields = false;



    for (int track = 0; track < DiskCheckReply::kTrackCount; track++)
    {
        hasFields = hasFields || reply.fields16[(size_t) track] > 0 || reply.fields13[(size_t) track] > 0;
    }

    return hasFields;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck::IsThirteenSector
//
//  More address fields read with the 13-sector prologue than with the
//  16-sector one, over all tracks.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskCheck::IsThirteenSector (const DiskCheckReply & reply)
{
    int  total16 = 0;
    int  total13 = 0;



    for (int track = 0; track < DiskCheckReply::kTrackCount; track++)
    {
        total16 += reply.fields16[(size_t) track];
        total13 += reply.fields13[(size_t) track];
    }

    return total13 > total16;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck::GetFormat
//
////////////////////////////////////////////////////////////////////////////////

DiskCheckFormat DiskCheck::GetFormat (const std::vector<Byte> & image)
{
    DiskCheckFormat  format = DiskCheckFormat::Unknown;
    VolumeKind       kind   = VolumeImage::DetectFilesystem (image);



    switch (kind)
    {
        case VolumeKind::Dos33:
            format = DiskCheckFormat::Dos33;
            break;

        case VolumeKind::ProDos:
            format = DiskCheckFormat::ProDos;
            break;

        case VolumeKind::Pascal:
            format = DiskCheckFormat::Pascal;
            break;

        case VolumeKind::Cpm:
            format = DiskCheckFormat::Cpm;
            break;

        default:
            break;
    }

    return format;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck::TryEnumerate
//
//  The catalog of a DOS 3.3, ProDOS, or Pascal volume. Any other format has
//  no listing here.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskCheck::TryEnumerate (const std::vector<Byte> & image, DiskCheckFormat format, VolumeListing & outListing)
{
    HRESULT  hr = S_OK;



    outListing = VolumeListing();

    switch (format)
    {
        case DiskCheckFormat::Dos33:
        {
            Dos33Volume  volume (image);

            hr = volume.Enumerate (outListing);
            break;
        }

        case DiskCheckFormat::ProDos:
        {
            ProDosVolume  volume (image);

            hr = volume.Enumerate (outListing);
            break;
        }

        case DiskCheckFormat::Pascal:
        {
            PascalVolume  volume (image);

            hr = volume.Enumerate (outListing);
            break;
        }

        default:
            hr = E_NOTIMPL;
            break;
    }

    CHR (hr);

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck::SetVolumeDetails
//
////////////////////////////////////////////////////////////////////////////////

void DiskCheck::SetVolumeDetails (const VolumeListing & listing, DiskCheckResult & ioResult)
{
    bool  isNamed = ioResult.format == DiskCheckFormat::ProDos || ioResult.format == DiskCheckFormat::Pascal;



    if (isNamed && listing.hasVolumeName)
    {
        ioResult.volumeName    = listing.volumeName;
        ioResult.hasVolumeName = true;
    }

    ioResult.hasFiles = !listing.entries.empty();

    if (ioResult.format == DiskCheckFormat::Dos33 && listing.hasVolumeNumber)
    {
        ioResult.volumeNumber    = listing.volumeNumber;
        ioResult.hasVolumeNumber = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck::FindBlockedDisk
//
//  The CassoLink disk is the ProDOS volume CASSOLINK with its installer
//  file CASSOLINK. The DOS 3.3 System Master is recognized by its catalog,
//  because every DOS 3.3 disk has the same boot code. The ProDOS User's
//  Disk is the volume USERS.DISK with its files.
//
////////////////////////////////////////////////////////////////////////////////

DiskCheckBlocked DiskCheck::FindBlockedDisk (const DiskCheckResult & result, const VolumeListing & listing)
{
    DiskCheckBlocked  blocked = DiskCheckBlocked::None;



    if (result.format == DiskCheckFormat::Dos33 && IsSystemMaster (listing))
    {
        blocked = DiskCheckBlocked::Dos33SystemMaster;
    }
    else if (result.format == DiskCheckFormat::ProDos && IsCassoLinkDisk (listing))
    {
        blocked = DiskCheckBlocked::CassoLink;
    }
    else if (result.format == DiskCheckFormat::ProDos && IsUsersDisk (listing))
    {
        blocked = DiskCheckBlocked::ProDosUsersDisk;
    }

    return blocked;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck::IsSystemMaster
//
////////////////////////////////////////////////////////////////////////////////

bool DiskCheck::IsSystemMaster (const VolumeListing & listing)
{
    return CountFiles (listing, s_kMasterFiles, kMasterFileCount) >= kMasterFileMinimum;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck::IsUsersDisk
//
////////////////////////////////////////////////////////////////////////////////

bool DiskCheck::IsUsersDisk (const VolumeListing & listing)
{
    bool  isNamed = ToUpper (listing.volumeName) == kUsersDiskVolume;



    return isNamed && CountFiles (listing, s_kUsersFiles, kUsersFileCount) >= kUsersFileMinimum;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck::IsCassoLinkDisk
//
////////////////////////////////////////////////////////////////////////////////

bool DiskCheck::IsCassoLinkDisk (const VolumeListing & listing)
{
    bool  isNamed = ToUpper (listing.volumeName) == kCassoLinkVolume;



    return isNamed && HasFile (listing, kCassoLinkFile);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck::CountFiles
//
//  How many of the listed files are in the catalog.
//
////////////////////////////////////////////////////////////////////////////////

int DiskCheck::CountFiles (const VolumeListing & listing, const char * const * fileNames, int fileNameCount)
{
    int  count = 0;



    for (int i = 0; i < fileNameCount; i++)
    {
        if (HasFile (listing, fileNames[i]))
        {
            count++;
        }
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck::HasFile
//
//  The comparison ignores case and trailing spaces.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskCheck::HasFile (const VolumeListing & listing, const char * name)
{
    bool         hasFile = false;
    std::string  target  = ToUpper (name);



    for (const FileEntry & entry : listing.entries)
    {
        hasFile = hasFile || ToUpper (TrimTrailing (entry.name)) == target;
    }

    return hasFile;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck::ToUpper
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskCheck::ToUpper (const std::string & text)
{
    std::string  upper = text;



    for (char & ch : upper)
    {
        ch = (char) std::toupper ((unsigned char) ch);
    }

    return upper;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck::TrimTrailing
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskCheck::TrimTrailing (const std::string & text)
{
    size_t  end = text.find_last_not_of (' ');



    return end == std::string::npos ? std::string() : text.substr (0, end + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck::FormatQuoted
//
//  A name for a message, in quotation marks when it has a space.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskCheck::FormatQuoted (const std::string & name)
{
    bool  hasSpace = name.find (' ') != std::string::npos;



    return hasSpace ? "\"" + name + "\"" : name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck::GetBlockedMessage
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskCheck::GetBlockedMessage (DiskCheckBlocked blocked)
{
    std::string  disk;
    std::string  message;



    switch (blocked)
    {
        case DiskCheckBlocked::CassoLink:
            disk = "the CassoLink disk";
            break;

        case DiskCheckBlocked::Dos33SystemMaster:
            disk = "the DOS 3.3 System Master";
            break;

        case DiskCheckBlocked::ProDosUsersDisk:
            disk = "the ProDOS User's Disk (/USERS.DISK)";
            break;

        case DiskCheckBlocked::None:
            break;
    }

    if (!disk.empty())
    {
        message = "This is " + disk + ", so Casso Drive Test won't erase it. Use a scratch disk.";
    }

    return message;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck::GetConfirmationText
//
//  For a disk with data, the text includes the format and the volume name.
//  A disk with no readable address field may be copy-protected, so its text
//  indicates both possibilities. A blocked disk has no confirmation.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskCheck::GetConfirmationText (const DiskCheckResult & result)
{
    std::string  text;
    std::string  description = GetDescription (result);



    if (result.HasData())
    {
        text = (description.empty() ? "This disk has data on it, but Casso Drive Test doesn't recognize the format." : "This is " + description + ".")
             + " Erase it and run the test?";
    }
    else if (result.IsBlank())
    {
        text = "Casso Drive Test can't read this disk. It may be unformatted or copy-protected. Erase it and run the test?";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck::GetWriteProtectedMessage
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskCheck::GetWriteProtectedMessage()
{
    return "This disk is write-protected. Remove the write-protect tab or use a different disk.";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheck::GetDescription
//
//  The disk's format and its volume, or empty for a format that isn't
//  recognized.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskCheck::GetDescription (const DiskCheckResult & result)
{
    std::string  description;



    switch (result.format)
    {
        case DiskCheckFormat::Dos33:
            description = "a DOS 3.3 disk";

            if (result.hasVolumeNumber)
            {
                description += ", volume " + std::to_string (result.volumeNumber);
            }

            break;

        case DiskCheckFormat::Dos32:
            description = "a 13-sector DOS 3.2 disk";
            break;

        case DiskCheckFormat::ProDos:
            description = "a ProDOS disk";

            if (result.hasVolumeName)
            {
                description += ", " + FormatQuoted ("/" + result.volumeName);
            }

            break;

        case DiskCheckFormat::Pascal:
            description = "an Apple Pascal disk";

            if (result.hasVolumeName)
            {
                description += ", " + FormatQuoted (result.volumeName + ":");
            }

            break;

        case DiskCheckFormat::Cpm:
            description = "a CP/M disk";
            break;

        case DiskCheckFormat::Unknown:
        case DiskCheckFormat::None:
            break;
    }

    return description;
}
