#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiskDiagnosis.h"

struct ReadTestData;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskMatch
//
//  The disk in the catalog whose newest read has the same data as a new read,
//  from the checksums of the sectors that read cleanly in both. It is a
//  suggestion, since two copies of one disk have the same data.
//
//  A read is compared only when enough of its sectors have checksums, since two
//  disks that are nearly empty have the same few system sectors. Two disks with
//  the same system files and little else can match in nine sectors of ten, so
//  nearly all of them have to.
//
////////////////////////////////////////////////////////////////////////////////

struct DiskMatch
{
    static constexpr int  kMinCompared = 64;
    static constexpr int  kMinPercent  = 97;

    std::string  diskId;
    int          matched  = 0;
    int          compared = 0;

    bool  IsFound () const { return !diskId.empty(); }

    //  `skippedRunId` is the new read's id when it is already saved.
    static DiskMatch  Find (const DiagnosticCatalogData & catalog, const DiskDiagnosis::RunsByDrive & runs, const ReadTestData & data, const std::string & skippedRunId);

private:
    static DiskMatch  Compare (const ReadTestData & a, const ReadTestData & b);
};
