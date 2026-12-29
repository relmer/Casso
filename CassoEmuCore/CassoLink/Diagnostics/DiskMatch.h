#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/AffectedFiles.h"
#include "CassoLink/Diagnostics/DiskDiagnosis.h"

struct ReadTestData;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskMatch
//
//  The disk in the catalog whose newest read has the same data as a new read. It
//  is a suggestion, since two copies of one disk have the same data.
//
//  A sector is compared when both reads returned it cleanly and it has data in
//  either one, so a disk with a few files isn't a match for a full disk with
//  the same system files. The boot area isn't compared, since it is the same on
//  every disk of a file system. Fewer than half of the disk's sectors clean in
//  both reads are too few, since the first tracks can be system files alone.
//
//  With the same volume name, a quarter of the sectors can differ, since a disk
//  in use changes. With a name missing, nearly all have to match, since two
//  disks can have system files and little else. Another name is never a match.
//
////////////////////////////////////////////////////////////////////////////////

struct DiskMatch
{
    static constexpr int  kMinCompared = 64;
    static constexpr int  kMinPercent  = 75;
    static constexpr int  kMinNoName   = 97;
    static constexpr int  kMinClean    = (int) SectorOwners::kSectorCount / 2;

    std::string  diskId;
    int          matched      = 0;
    int          compared     = 0;
    int          clean        = 0;
    bool         hasOtherName = false;
    bool         hasSameName  = false;

    bool  IsFound      () const { return !diskId.empty(); }
    bool  HasEnough    () const { return compared >= kMinCompared && clean >= kMinClean; }
    bool  IsSameData   () const { return !hasOtherName && HasEnough() && matched * 100 >= compared * (hasSameName ? kMinPercent : kMinNoName); }
    bool  IsComparable () const { return hasOtherName || HasEnough(); }

    //  `skippedRunId` is the new read's id when it is already saved.
    static DiskMatch  Find (const DiagnosticCatalogData & catalog, const DiskDiagnosis::RunsByDrive & runs, const ReadTestData & data, const std::string & skippedRunId);

    //  True when the disk's newest read has other data than `data`, and false
    //  when they match or there is too little to compare.
    static bool  IsAnotherDisk (const std::string & diskId, const DiskDiagnosis::RunsByDrive & runs, const ReadTestData & data);

    //  False for a read that even a second read of the same disk can't match.
    static bool  HasEnoughData (const ReadTestData & data) { return Compare (data, data).HasEnough(); }

private:
    static DiskMatch  Compare     (const ReadTestData & a, const ReadTestData & b);
    static DiskMatch  FindForDisk (const std::string & diskId, const DiskDiagnosis::RunsByDrive & runs, const ReadTestData & data, const std::string & skippedRunId);
};
