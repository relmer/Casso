#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/AffectedFiles.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "CassoLink/Diagnostics/TrackAngles.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReadClass
//
//  What the reads of a sector add up to. Good is a sector every read
//  returned, Weak one that failed at least one read and passed another, and
//  Unreadable one that failed every read.
//
////////////////////////////////////////////////////////////////////////////////

enum class ReadClass : Byte
{
    NotRead    = 0,
    Good       = 1,
    Weak       = 2,
    Unreadable = 3
};





////////////////////////////////////////////////////////////////////////////////
//
//  ReadCounts
//
////////////////////////////////////////////////////////////////////////////////

struct ReadCounts
{
    int  notRead    = 0;
    int  good       = 0;
    int  weak       = 0;
    int  unreadable = 0;

    int  GetRead  () const { return good + weak + unreadable; }
    bool HasError () const { return weak + unreadable > 0; }
};





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestData
//
//  A read test's result, as it is saved: each sector's class and failed reads,
//  the angles between the tracks and the sectors, the disk's files, and the
//  saved run it was compared with, whose id is empty for none. Sectors are
//  physical, and GetIndex is a sector's place in the lists. A checksum is zero
//  for a sector that isn't good or whose bytes are all the same, since an empty
//  sector can't be used to recognize a disk.
//
//  A copy-protected disk often has address or data fields that don't start
//  with the standard bytes. A damaged track has at least one standard field that
//  reads badly, so a track with no standard data field is a sign of protection.
//
//  The results area of a saved run is the 8-byte header of every diagnostic,
//  then the classes, the failed reads, the angles, and then the files as
//  SectorOwners::Encode writes them, the compared run's id and drive label, and
//  the checksums, the volume name, and a bit for each sector in noData. An older
//  run ends before the parts that were added after it. The first track has no
//  angle, and the sector spacing is in its place.
//
////////////////////////////////////////////////////////////////////////////////

struct ReadTestData
{
    static constexpr Byte    kTestId           = 11;
    static constexpr int     kTrackCount       = NibbleFormat::kTrackCount;
    static constexpr int     kSectorsPerTrack  = NibbleFormat::kSectorsPerTrack;
    static constexpr size_t  kSectorCount      = (size_t) kTrackCount * kSectorsPerTrack;

    using SectorSet = std::bitset<kSectorCount>;

    DiagnosticStatus                     status        = DiagnosticStatus::Running;
    Byte                                 slot          = 0;
    Byte                                 drive         = 0;
    std::array<ReadClass, kSectorCount>  classes       = {};
    std::array<Byte, kSectorCount>       failures      = {};
    TrackAngles::AngleList               angles        = {};
    SectorPitch                          pitch;
    SectorOwners                         owners;
    std::string                          comparedRunId;
    std::string                          comparedLabel;
    std::array<Word, kSectorCount>       checksums     = {};
    SectorSet                            noData;                  // the sectors with no standard data field on the disk

    static size_t  GetIndex (int track, int sector) { return (size_t) track * kSectorsPerTrack + (size_t) sector; }

    ReadClass   GetClass     (int track, int sector) const { return classes[GetIndex (track, sector)]; }
    ReadCounts  GetCounts    () const;
    bool        HasChecksums () const;

    //  The tracks where every sector is unreadable and in noData.
    std::vector<int>  GetProtectedTracks () const;

    //  True for a disk with such tracks and no error on any other.
    bool              IsOnlyProtected    () const;

    //  Sets noData for each sector of a track with no standard data, from the
    //  sectors that had a standard field in any read.
    void              FindTracksWithNoData (const SectorSet & hasMarks);

    //  Never zero for a sector with bytes that differ.
    static Word  ComputeChecksum (std::span<const Byte> sector);

    void            Encode (std::vector<Byte> & outResults) const;
    static HRESULT  Decode (std::span<const Byte> results, ReadTestData & outData);

private:
    static constexpr size_t  kOffsetTestId   = 0;
    static constexpr size_t  kOffsetStatus   = 1;
    static constexpr size_t  kOffsetSlot     = 2;
    static constexpr size_t  kOffsetDrive    = 3;
    static constexpr size_t  kHeaderSize     = 8;
    static constexpr size_t  kOffsetFailures = kHeaderSize + kSectorCount;
    static constexpr size_t  kOffsetAngles   = kOffsetFailures + kSectorCount;
    static constexpr size_t  kChecksumsSize  = kSectorCount * 2;
    static constexpr size_t  kNoDataSize     = kSectorCount / 8;
    static constexpr size_t  kOffsetOwners   = kOffsetAngles + kTrackCount * TrackAngle::kEncodedSize;
};

