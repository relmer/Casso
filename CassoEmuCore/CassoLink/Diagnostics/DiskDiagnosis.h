#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiagnosticCatalogModel.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskVerdict
//
//  What the runs on more than one disk settle about a disk or a drive, from
//  none to the strongest. Undetermined is a failure whose cause the runs
//  don't settle.
//
////////////////////////////////////////////////////////////////////////////////

enum class DiskVerdict : Byte
{
    None,
    Undetermined,
    LikelyBad,
    Bad,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRequest
//
//  The run that settles a verdict: any second disk in the same drive, the
//  same disk again in the same drive, one of the disks in another drive, or
//  every one of the disks in another drive. Repair is for a bad drive, and its
//  disks are the ones that have passed since the last failure.
//
////////////////////////////////////////////////////////////////////////////////

enum class DiskRequestKind : Byte
{
    None,
    SecondDisk,
    SameDisk,
    OneInOtherDrive,
    AllInOtherDrive,
    Repair,
};


struct DiskRequest
{
    DiskRequestKind           kind = DiskRequestKind::None;
    std::vector<std::string>  diskIds;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosisVerdict
//
//  The verdict of a disk or a drive, the ids of the runs behind it, oldest
//  first, and the run it requests.
//
////////////////////////////////////////////////////////////////////////////////

struct DiagnosisVerdict
{
    DiskVerdict               verdict = DiskVerdict::None;
    std::vector<std::string>  runIds;
    DiskRequest               request;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRunResult
//
//  One counted run. `failing` has a bit for each sector of each track that
//  failed.
//
////////////////////////////////////////////////////////////////////////////////

struct DiskRunResult
{
    std::string        runId;
    std::string        driveId;
    std::string        diskId;
    std::string        timestamp;
    std::vector<Word>  failing;
    FailureCause       cause     = FailureCause::None;
    bool               isFailure = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis
//
//  Whether a disk or a drive is bad, from the saved runs of every drive.
//  Only a completed format and verify on a disk with an ID counts, so a
//  speed or alignment result never changes a verdict. A run is one result:
//  it fails when any sector failed on any pass of any pattern.
//
//  A disk that fails, with a later disk that passes in the same drive, is
//  likely bad, and it is bad once it fails again in the same places. Two
//  disks that fail the same way in a drive make the drive likely bad, and it
//  is bad once one of them passes in another drive. Two disks that fail
//  differently settle nothing until both have run in another drive: a disk
//  that fails there too is bad, and one that passes there means the drive is
//  bad. A disk that fails in two drives in the same places is bad, and in
//  different places it is likely bad until another disk passes. The confirming
//  run is always a later one.
//
//  A bad disk stays bad. A bad drive stays bad until two different disks have
//  passed in it with no failure after them, as after a repair.
//
////////////////////////////////////////////////////////////////////////////////

class DiskDiagnosis
{
public:
    using RunsByDrive = std::map<std::string, std::vector<DiagnosticRun>>;

    static DiskDiagnosis  Build (const RunsByDrive & runs);

    //  The same, with the user's reference disk from the catalog.
    static DiskDiagnosis  Build (const RunsByDrive & runs, const DiagnosticCatalogData & catalog);

    //  The same rules for the read tests, which only read the disk. A read from
    //  before the disk was last written doesn't count.
    static DiskDiagnosis  BuildReads (const RunsByDrive & runs);

    //  The counted runs, oldest first.
    const std::vector<DiskRunResult>  & GetResults () const { return m_results; }

    //  True for each side of the disk the user marked as the reference disk.
    bool  IsReferenceDisk (const std::string & diskId) const { return m_referenceIds.contains (diskId); }

    DiagnosisVerdict  GetDiskVerdict  (const std::string & diskId) const;
    DiagnosisVerdict  GetDriveVerdict (const std::string & driveId) const;

    //  The disks with a counted run in the drive, by their first run in it,
    //  and the ids of the disk's failed runs in the drive, oldest first.
    std::vector<std::string>  GetDisksOf   (const std::string & driveId) const;
    std::vector<std::string>  GetFailures  (const std::string & driveId, const std::string & diskId) const;

    //  The number of disks that failed in the drive and later passed in
    //  another one.
    size_t  CountPassedElsewhere (const std::string & driveId) const;

    //  The disk a request of this drive's, or of another drive's for a run
    //  in this one, is about, or empty.
    std::string  GetRequestedDisk (const std::string & driveId) const;

    //  Null for a run that isn't counted.
    const DiskRunResult  * FindResult (const std::string & runId) const;

    //  True for a disk that is likely bad or bad.
    bool  IsDiskBlamed (const std::string & diskId) const;

    //  True for a run that passed on a disk whose last run in the drive
    //  failed, with neither the disk nor the drive bad, as for a disk that sat
    //  off center.
    bool  IsCleared (const std::string & runId) const;

    //  Whether two runs of one disk failed in the same places. The failing
    //  tracks match when at least half of them are in both. On a track in
    //  both, the failing sectors match after a rotation, since each format
    //  starts sector 0 at another angle.
    static bool  IsSamePlaces (const std::vector<Word> & a, const std::vector<Word> & b);

private:
    using Result     = DiskRunResult;
    using VerdictMap = std::map<std::string, DiagnosisVerdict>;

    static constexpr int     kSectors        = TrackVerifyTest::kSectorsPerTrack;
    static constexpr size_t  kPassesToClear  = 2;

    //  The disks that have passed in the drive, among the first `count`
    //  results, since its last failure. A bad disk's failures don't count.
    std::set<std::string>  GetPassedSinceFailure (const std::string & driveId, size_t count) const;

    //  A disk's failures in a drive with no later pass of it there, oldest
    //  first, and the first later pass of each other disk whose last result
    //  there is a pass. Both are indexes of results.
    struct Streak
    {
        std::string          diskId;
        std::vector<size_t>  failures;
        std::vector<size_t>  passes;
    };

    static bool  TryMakeResult     (const DiagnosticRun & run, const std::string & driveId, Result & outResult);
    static bool  TryMakeReadResult (const DiagnosticRun & run, const std::string & driveId, Result & outResult);
    static bool  IsPaired          (const Streak & a, const Streak & b, bool isSameWay);
    static bool  IsSameWay         (const Result & a, const Result & b);
    static bool  IsSameTracks      (const std::vector<Word> & a, const std::vector<Word> & b);
    static bool  IsSameTrack       (Word a, Word b);
    static Word  Rotate            (Word mask, int sectors);

    //  The verdicts from the first `count` results, with the bad disks and
    //  drives found before them.
    void  EvaluateAll      ();
    void  Evaluate         (size_t count);
    void  EvaluateDrive    (const std::string & driveId, size_t count, VerdictMap & ioDisks, VerdictMap & ioDrives) const;
    void  EvaluatePair     (const std::string & driveId, const Streak & a, const Streak & b, size_t count, bool isSameWay, VerdictMap & ioDisks, VerdictMap & ioDrives) const;
    void  EvaluateOneDisk  (const std::string & driveId, const Streak & streak, size_t count, VerdictMap & ioDisks, VerdictMap & ioDrives) const;
    void  ClearRepaired    (size_t count);

    std::vector<Streak>    GetStreaks         (const std::string & driveId, size_t count) const;
    std::vector<size_t>    GetLaterPasses     (const std::string & driveId, const Streak & streak, size_t count) const;
    std::optional<size_t>  FindElsewhere      (const std::string & driveId, const Streak & streak, size_t count) const;
    std::optional<size_t>  FindEarlierFailure (const std::string & driveId, const Streak & streak) const;
    bool                   IsSameElsewhere    (const Streak & streak, size_t elsewhere) const;
    std::optional<size_t>  FindRepeat         (const Streak & streak, size_t firstPass, size_t count, bool & outIsRepeated) const;

    DiagnosisVerdict  MakeVerdict (DiskVerdict verdict, std::vector<size_t> evidence, DiskRequestKind request = DiskRequestKind::None, std::vector<std::string> diskIds = {}) const;

    static void  Merge (VerdictMap & io, const std::string & id, const DiagnosisVerdict & verdict);

    std::vector<Result>    m_results;
    VerdictMap             m_disks;
    VerdictMap             m_drives;
    VerdictMap             m_badDisks;
    VerdictMap             m_badDrives;
    std::set<std::string>  m_referenceIds;
};
