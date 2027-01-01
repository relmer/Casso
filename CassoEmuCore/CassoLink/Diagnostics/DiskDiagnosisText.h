#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiskDiagnosis.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosisText
//
//  The verdicts and requests of a DiskDiagnosis as text, with the labels of
//  the catalog's disks and drives. Every text is UTF-8.
//
////////////////////////////////////////////////////////////////////////////////

class DiskDiagnosisText
{
public:
    static constexpr const char  * kUndeterminedText = "Cause not determined.";
    static constexpr const char  * kClearedText      = "Likely cause: the disk sat off center. The errors cleared after it was put back.";
    static constexpr const char  * kSecondDiskText   = "Clean the head, then run the read/write test on a second scratch disk.";
    static constexpr const char  * kRepairText       = "Clean the drive's head, then run the full suite on two different disks. If both pass, the drive is good again.";

    //  "Scratch disk 1 is probably bad." and "This drive is probably bad.", or
    //  empty for a verdict of neither likely bad nor bad.
    static std::string  FormatDisk  (const DiagnosticCatalogData & catalog, const std::string & diskId, DiskVerdict verdict);
    static std::string  FormatDrive (DiskVerdict verdict);

    //  "2 disks failed in this drive and passed in another drive.", or empty
    //  for none.
    static std::string  FormatPassedElsewhere (size_t count);

    //  The run to do next, or empty.
    //  The label of the reference disk, or empty for none.
    static std::string  GetReferenceLabel (const DiagnosticCatalogData & catalog);

    static std::string  FormatRequest (const DiagnosticCatalogData & catalog, const DiagnosisVerdict & verdict);

    //  "Likely bad", and for a verdict of None "No failures", "Not the cause"
    //  when isExplained is set, since the other of the disk and the drive is
    //  bad, or "No verdict".
    static std::string  GetVerdictText (DiskVerdict verdict, bool hasFailures, bool isExplained);

    //  "track 17 (sectors 4 and 5), track 18 (sector 0)", with the tracks
    //  past kMaxTracks counted.
    static std::string  FormatPlaces (const std::vector<Word> & failing);

    //  "Scratch disk 1 in Drive 2 failed at track 17 (sector 4)" or
    //  "... passed".
    static std::string  FormatResult (const DiagnosticCatalogData & catalog, const DiskRunResult & result);

    //  A disk or a drive that isn't in the catalog is "Deleted disk" or
    //  "Deleted drive".
    static std::string  GetDiskLabel  (const DiagnosticCatalogData & catalog, const std::string & diskId);
    static std::string  GetDriveLabel (const DiagnosticCatalogData & catalog, const std::string & driveId);

    //  The drive's label, with its computer when another drive has the same
    //  label.
    static std::string  GetUniqueDriveLabel (const DiagnosticCatalogData & catalog, const std::string & driveId);

    //  The label, with the side for a disk that has two sides and for side B.
    static std::string  GetDiskLabel  (const TestDisk & disk);

private:
    static constexpr size_t  kMaxTracks = 6;

    static std::string  Join (const std::vector<std::string> & items, const char * conjunction);
};
