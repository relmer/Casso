#include "Pch.h"

#include "CassoLink/Diagnostics/DiskDiagnosis.h"
#include "CassoLink/Diagnostics/ReadTestData.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::Build
//
//  The results are evaluated one at a time in the order they ran, since a
//  confirmed verdict stays after the runs that led to it.
//
////////////////////////////////////////////////////////////////////////////////

DiskDiagnosis DiskDiagnosis::Build (const RunsByDrive & runs)
{
    DiskDiagnosis  diagnosis;
    Result         result;



    for (const auto & [driveId, driveRuns] : runs)
    {
        for (const DiagnosticRun & run : driveRuns)
        {
            if (TryMakeResult (run, driveId, result))
            {
                diagnosis.m_results.push_back (result);
            }
        }
    }

    diagnosis.EvaluateAll();

    return diagnosis;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::BuildReads
//
//  A read test from before the latest write test on its disk read other data.
//
////////////////////////////////////////////////////////////////////////////////

DiskDiagnosis DiskDiagnosis::BuildReads (const RunsByDrive & runs)
{
    DiskDiagnosis                       diagnosis;
    std::map<std::string, std::string>  written;
    Result                              result;



    for (const auto & [driveId, driveRuns] : runs)
    {
        for (const DiagnosticRun & run : driveRuns)
        {
            if (TryMakeResult (run, driveId, result))
            {
                written[run.diskId] = (std::max) (written[run.diskId], run.timestamp);
            }
        }
    }

    for (const auto & [driveId, driveRuns] : runs)
    {
        for (const DiagnosticRun & run : driveRuns)
        {
            if (TryMakeReadResult (run, driveId, result) && run.timestamp > written[run.diskId])
            {
                diagnosis.m_results.push_back (result);
            }
        }
    }

    diagnosis.EvaluateAll();

    return diagnosis;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::EvaluateAll
//
////////////////////////////////////////////////////////////////////////////////

void DiskDiagnosis::EvaluateAll()
{
    std::stable_sort (m_results.begin(), m_results.end(), [] (const Result & a, const Result & b)
    {
        return a.timestamp < b.timestamp;
    });

    for (size_t count = 1; count <= m_results.size(); count++)
    {
        Evaluate (count);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::Build
//
////////////////////////////////////////////////////////////////////////////////

DiskDiagnosis DiskDiagnosis::Build (const RunsByDrive & runs, const DiagnosticCatalogData & catalog)
{
    DiskDiagnosis  diagnosis = Build (runs);



    for (const TestDisk & disk : catalog.disks)
    {
        if (disk.isReference)
        {
            diagnosis.m_referenceIds.insert (disk.id);
        }
    }

    return diagnosis;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::TryMakeResult
//
//  False for a run that has no disk or no completed format and verify that
//  tested a sector. The cause is the drive or a bad spot when that is the
//  only cause the patterns have.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskDiagnosis::TryMakeResult (const DiagnosticRun & run, const std::string & driveId, Result & outResult)
{
    bool  isSpot   = false;
    bool  isDrive  = false;
    bool  isTested = false;



    outResult           = Result {};
    outResult.runId     = run.id;
    outResult.driveId   = driveId;
    outResult.diskId    = run.diskId;
    outResult.timestamp = run.timestamp;
    outResult.failing.assign ((size_t) TrackVerifyTest::kTrackCount, 0);

    for (const DiagnosticReport & report : run.reports)
    {
        std::vector<VerifySector>  sectors;
        std::vector<VerifySector>  secondHalf;
        VerifyFindings             findings;
        bool                       hasSecondHalf = false;
        bool                       isCounted     = report.testId == TrackVerifyTest::kTestId && report.status == DiagnosticStatus::Complete;
        HRESULT                    hr            = isCounted ? TrackVerifyTest::DecodeSectors (report.results, sectors) : S_FALSE;



        if (!isCounted || FAILED (hr))
        {
            continue;
        }

        hr = TrackVerifyTest::DecodeSecondHalf (report.results, secondHalf, hasSecondHalf);
        IGNORE_RETURN_VALUE (hr, S_OK);

        sectors.insert (sectors.end(), secondHalf.begin(), secondHalf.end());

        for (const VerifySector & sector : sectors)
        {
            isTested = isTested || sector.result != VerifyResult::NotTested;

            if (sector.failures > 0 || TrackVerifyTest::IsFailure (sector.result))
            {
                outResult.failing[(size_t) sector.track] |= (Word) (1u << sector.sector);
                outResult.isFailure                       = true;
            }
        }

        TrackVerifyTest::DecodeFindings (report.results, findings);

        isSpot  = isSpot  || findings.cause == FailureCause::BadSpot;
        isDrive = isDrive || findings.cause == FailureCause::Drive;
    }

    if (outResult.isFailure)
    {
        outResult.cause = (isSpot && !isDrive) ? FailureCause::BadSpot
                        : (isDrive && !isSpot) ? FailureCause::Drive
                                               : FailureCause::Undetermined;
    }

    return isTested && !run.diskId.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::TryMakeReadResult
//
//  False for a run that has no disk or no completed read test, and for a disk
//  whose only errors are on tracks that may be copy-protected.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskDiagnosis::TryMakeReadResult (const DiagnosticRun & run, const std::string & driveId, Result & outResult)
{
    bool  isTested = false;



    outResult           = Result {};
    outResult.runId     = run.id;
    outResult.driveId   = driveId;
    outResult.diskId    = run.diskId;
    outResult.timestamp = run.timestamp;
    outResult.failing.assign ((size_t) TrackVerifyTest::kTrackCount, 0);

    for (const DiagnosticReport & report : run.reports)
    {
        ReadTestData  data;
        bool          isRead = report.testId == ReadTestData::kTestId && report.status == DiagnosticStatus::Complete;
        HRESULT       hr     = isRead ? ReadTestData::Decode (report.results, data) : S_FALSE;



        if (!isRead || FAILED (hr) || data.IsOnlyProtected() || data.GetCounts().GetRead() == 0)
        {
            continue;
        }

        isTested = true;

        for (int track = 0; track < ReadTestData::kTrackCount; track++)
        {
            for (int sector = 0; sector < ReadTestData::kSectorsPerTrack; sector++)
            {
                ReadClass  readClass = data.GetClass (track, sector);

                if (readClass == ReadClass::Weak || readClass == ReadClass::Unreadable)
                {
                    outResult.failing[(size_t) track] |= (Word) (1u << sector);
                    outResult.isFailure                = true;
                }
            }
        }
    }

    outResult.cause = outResult.isFailure ? FailureCause::Undetermined : FailureCause::None;

    return isTested && !run.diskId.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::Evaluate
//
//  The runs of a bad disk and the failures in a bad drive don't count in the
//  other comparisons, so the verdicts are found again when there is a new one.
//
////////////////////////////////////////////////////////////////////////////////

void DiskDiagnosis::Evaluate (size_t count)
{
    std::set<std::string>  driveIds;
    bool                   isChanged = true;



    ClearRepaired (count);

    for (size_t index = 0; index < count; index++)
    {
        driveIds.insert (m_results[index].driveId);
    }

    while (isChanged)
    {
        isChanged = false;
        m_disks   = m_badDisks;
        m_drives  = m_badDrives;

        for (const std::string & driveId : driveIds)
        {
            EvaluateDrive (driveId, count, m_disks, m_drives);
        }

        for (const auto & [diskId, verdict] : m_disks)
        {
            if (verdict.verdict == DiskVerdict::Bad && !m_badDisks.contains (diskId))
            {
                m_badDisks[diskId] = verdict;
                isChanged          = true;
            }
        }

        for (const auto & [driveId, verdict] : m_drives)
        {
            if (verdict.verdict == DiskVerdict::Bad && !m_badDrives.contains (driveId))
            {
                m_badDrives[driveId] = verdict;
                isChanged            = true;
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::ClearRepaired
//
//  A bad drive is no longer bad after kPassesToClear different disks have
//  passed in it since its last failure. A bad disk's failures don't count.
//
////////////////////////////////////////////////////////////////////////////////

void DiskDiagnosis::ClearRepaired (size_t count)
{
    std::erase_if (m_badDrives, [this, count] (const auto & entry)
    {
        return GetPassedSinceFailure (entry.first, count).size() >= kPassesToClear;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::GetPassedSinceFailure
//
////////////////////////////////////////////////////////////////////////////////

std::set<std::string> DiskDiagnosis::GetPassedSinceFailure (const std::string & driveId, size_t count) const
{
    std::set<std::string>  passed;



    for (size_t index = 0; index < count; index++)
    {
        const Result  & result = m_results[index];

        if (result.driveId != driveId)
        {
            continue;
        }

        if (!result.isFailure)
        {
            passed.insert (result.diskId);
        }
        else if (!m_badDisks.contains (result.diskId))
        {
            passed.clear();
        }
    }

    return passed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::EvaluateDrive
//
//  Each disk that fails in the drive is compared with each other one that
//  fails there. A disk with none to compare is evaluated with the disks that
//  passed after it. The failures in a bad drive don't count against any disk.
//
////////////////////////////////////////////////////////////////////////////////

void DiskDiagnosis::EvaluateDrive (const std::string & driveId, size_t count, VerdictMap & ioDisks, VerdictMap & ioDrives) const
{
    std::vector<Streak>  streaks = GetStreaks (driveId, count);



    if (m_badDrives.contains (driveId))
    {
        return;
    }

    for (const Streak & streak : streaks)
    {
        bool  hasPair = false;



        for (const Streak & other : streaks)
        {
            bool  isSameWay = IsSameWay (m_results[streak.failures.back()], m_results[other.failures.back()]);
            bool  isClean   = streak.passes.empty() && other.passes.empty();



            if (streak.diskId != other.diskId && IsPaired (streak, other, isSameWay))
            {
                hasPair = true;
                EvaluatePair (driveId, streak, other, count, isSameWay && isClean, ioDisks, ioDrives);
            }
        }

        if (!hasPair)
        {
            EvaluateOneDisk (driveId, streak, count, ioDisks, ioDrives);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::IsPaired
//
//  Two failing disks are compared while no other disk has passed in the
//  drive since. Two that failed the same way are also compared after one disk
//  passed, since that is evidence both ways, and the cause is undetermined.
//  After kPassesToClear disks passed, the drive isn't the suspect.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskDiagnosis::IsPaired (const Streak & a, const Streak & b, bool isSameWay)
{
    size_t  passes = (std::max) (a.passes.size(), b.passes.size());



    return passes == 0 || (isSameWay && passes < kPassesToClear);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::EvaluatePair
//
//  Two disks that fail in the drive. The same way with no disk that passed
//  since, the drive is likely bad, and bad once one of them passes in
//  another drive. Otherwise both have to run in another drive.
//
////////////////////////////////////////////////////////////////////////////////

void DiskDiagnosis::EvaluatePair (
    const std::string  & driveId,
    const Streak       & a,
    const Streak       & b,
    size_t               count,
    bool                 isSameWay,
    VerdictMap         & ioDisks,
    VerdictMap         & ioDrives) const
{
    std::optional<size_t>     elsewhereA = FindElsewhere (driveId, a, count);
    std::optional<size_t>     elsewhereB = FindElsewhere (driveId, b, count);
    std::vector<size_t>       evidence   = { a.failures.back(), b.failures.back() };
    std::vector<std::string>  diskIds    = { a.diskId, b.diskId };
    std::vector<std::string>  untested;
    bool                      isPassA    = elsewhereA.has_value() && !m_results[*elsewhereA].isFailure;
    bool                      isPassB    = elsewhereB.has_value() && !m_results[*elsewhereB].isFailure;
    bool                      isBoth     = elsewhereA.has_value() && elsewhereB.has_value();



    std::sort (diskIds.begin(), diskIds.end());

    for (const std::string & diskId : diskIds)
    {
        bool  isTested = (diskId == a.diskId) ? elsewhereA.has_value() : elsewhereB.has_value();

        if (!isTested)
        {
            untested.push_back (diskId);
        }
    }

    if ((isSameWay || isBoth) && (isPassA || isPassB))
    {
        evidence.push_back (isPassA ? *elsewhereA : *elsewhereB);

        Merge (ioDrives, driveId, MakeVerdict (DiskVerdict::Bad, evidence));
    }

    if (isBoth && (!isSameWay || isPassA || isPassB))
    {
        if (!isPassA)
        {
            Merge (ioDisks, a.diskId, MakeVerdict (DiskVerdict::Bad, { a.failures.back(), *elsewhereA }));
        }

        if (!isPassB)
        {
            Merge (ioDisks, b.diskId, MakeVerdict (DiskVerdict::Bad, { b.failures.back(), *elsewhereB }));
        }
    }
    else if (isSameWay && isBoth)
    {
        Merge (ioDrives, driveId, MakeVerdict (DiskVerdict::Undetermined, evidence, DiskRequestKind::SecondDisk));
    }
    else if (isSameWay)
    {
        Merge (ioDrives, driveId, MakeVerdict (DiskVerdict::LikelyBad, evidence, DiskRequestKind::OneInOtherDrive, untested));
    }
    else
    {
        Merge (ioDrives, driveId, MakeVerdict (DiskVerdict::Undetermined, evidence, DiskRequestKind::AllInOtherDrive, untested));
        Merge (ioDisks, a.diskId, MakeVerdict (DiskVerdict::Undetermined, evidence, DiskRequestKind::AllInOtherDrive, untested));
        Merge (ioDisks, b.diskId, MakeVerdict (DiskVerdict::Undetermined, evidence, DiskRequestKind::AllInOtherDrive, untested));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::EvaluateOneDisk
//
//  A disk that fails with no other failing disk to compare. With no disk
//  that passed after it, the request is a second disk. A disk that then fails
//  in another drive is bad when it fails in the same places, and likely bad
//  otherwise, and one that passes there isn't the suspect. With a disk that
//  passed after it, the disk is likely bad, and bad once it fails again in the
//  same places or in another drive. A failure in other places, or a pass in
//  another drive, is evidence against that, and the cause is undetermined.
//
////////////////////////////////////////////////////////////////////////////////

void DiskDiagnosis::EvaluateOneDisk (
    const std::string  & driveId,
    const Streak       & streak,
    size_t               count,
    VerdictMap         & ioDisks,
    VerdictMap         & ioDrives) const
{
    size_t                    first      = streak.failures.front();
    size_t                    newest     = streak.failures.back();
    size_t                    pass       = 0;
    std::optional<size_t>     elsewhere  = FindElsewhere (driveId, streak, count);
    std::optional<size_t>     repeat;
    std::vector<std::string>  diskIds    = { streak.diskId };
    bool                      isRepeated = false;
    bool                      isPassed   = elsewhere.has_value() && !m_results[*elsewhere].isFailure;
    DiagnosisVerdict          verdict;



    if (streak.passes.empty() && isPassed)
    {
        Merge (ioDrives, driveId, MakeVerdict (DiskVerdict::Undetermined, { newest, *elsewhere }, DiskRequestKind::SecondDisk));
        return;
    }

    if (streak.passes.empty() && elsewhere.has_value())
    {
        verdict = IsSameElsewhere (streak, *elsewhere) ? MakeVerdict (DiskVerdict::Bad,       { newest, *elsewhere })
                                                       : MakeVerdict (DiskVerdict::LikelyBad, { newest, *elsewhere }, DiskRequestKind::SecondDisk);

        Merge (ioDisks, streak.diskId, verdict);
        return;
    }

    if (streak.passes.empty())
    {
        verdict = MakeVerdict (DiskVerdict::Undetermined, { newest }, DiskRequestKind::SecondDisk);

        Merge (ioDisks,  streak.diskId, verdict);
        Merge (ioDrives, driveId,       verdict);
        return;
    }

    pass   = streak.passes.front();
    repeat = FindRepeat (streak, pass, count, isRepeated);

    if (!elsewhere.has_value())
    {
        elsewhere = FindEarlierFailure (driveId, streak);
    }

    if (repeat.has_value())
    {
        Merge (ioDisks, streak.diskId, MakeVerdict (DiskVerdict::Bad, { first, pass, *repeat }));
    }
    else if (elsewhere.has_value() && !isPassed)
    {
        Merge (ioDisks, streak.diskId, MakeVerdict (DiskVerdict::Bad, { first, pass, newest, *elsewhere }));
    }
    else if (isRepeated || isPassed)
    {
        verdict = isPassed ? MakeVerdict (DiskVerdict::Undetermined, { first, pass, newest, *elsewhere }, isRepeated ? DiskRequestKind::SecondDisk : DiskRequestKind::SameDisk,
                                          isRepeated ? std::vector<std::string>() : diskIds)
                           : MakeVerdict (DiskVerdict::Undetermined, { first, pass, newest }, DiskRequestKind::OneInOtherDrive, diskIds);

        Merge (ioDisks,  streak.diskId, verdict);
        Merge (ioDrives, driveId,       verdict);
    }
    else
    {
        Merge (ioDisks, streak.diskId, MakeVerdict (DiskVerdict::LikelyBad, { newest, pass }, DiskRequestKind::SameDisk, diskIds));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::GetStreaks
//
//  The disks whose last result in the drive is a failure, by their first
//  one, leaving out the bad disks.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DiskDiagnosis::Streak> DiskDiagnosis::GetStreaks (const std::string & driveId, size_t count) const
{
    std::vector<Streak>  streaks;



    for (size_t index = 0; index < count; index++)
    {
        const Result  & result = m_results[index];
        auto            found  = std::find_if (streaks.begin(), streaks.end(), [&result] (const Streak & streak) { return streak.diskId == result.diskId; });



        if (result.driveId != driveId || m_badDisks.contains (result.diskId))
        {
            continue;
        }

        if (!result.isFailure && found != streaks.end())
        {
            streaks.erase (found);
        }
        else if (result.isFailure && found == streaks.end())
        {
            streaks.push_back ({ result.diskId, { index }, {} });
        }
        else if (result.isFailure)
        {
            found->failures.push_back (index);
        }
    }

    for (Streak & streak : streaks)
    {
        streak.passes = GetLaterPasses (driveId, streak, count);
    }

    return streaks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::GetLaterPasses
//
//  The first pass, after the streak began, of each other disk whose last
//  result in the drive is a pass.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<size_t> DiskDiagnosis::GetLaterPasses (const std::string & driveId, const Streak & streak, size_t count) const
{
    std::map<std::string, size_t>  first;
    std::vector<size_t>            passes;



    for (size_t index = streak.failures.front() + 1; index < count; index++)
    {
        const Result  & result = m_results[index];

        if (result.driveId != driveId || result.diskId == streak.diskId)
        {
            continue;
        }

        if (result.isFailure)
        {
            first.erase (result.diskId);
        }
        else
        {
            first.try_emplace (result.diskId, index);
        }
    }

    for (const auto & [diskId, index] : first)
    {
        passes.push_back (index);
    }

    std::sort (passes.begin(), passes.end());

    return passes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::FindElsewhere
//
//  The disk's last result in another drive after its streak began. A result
//  in a bad drive doesn't count.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> DiskDiagnosis::FindElsewhere (const std::string & driveId, const Streak & streak, size_t count) const
{
    std::optional<size_t>  found;



    for (size_t index = streak.failures.front() + 1; index < count; index++)
    {
        const Result  & result    = m_results[index];
        bool            isCounted = !result.isFailure || !m_badDrives.contains (result.driveId);



        if (result.diskId == streak.diskId && result.driveId != driveId && isCounted)
        {
            found = index;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::FindEarlierFailure
//
//  The disk's last result in another drive that isn't bad, from before the
//  streak began, when it is a failure.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> DiskDiagnosis::FindEarlierFailure (const std::string & driveId, const Streak & streak) const
{
    std::optional<size_t>  found;



    for (size_t index = 0; index < streak.failures.front(); index++)
    {
        const Result  & result = m_results[index];

        if (result.diskId == streak.diskId && result.driveId != driveId && !m_badDrives.contains (result.driveId))
        {
            found = result.isFailure ? std::optional<size_t> (index) : std::nullopt;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::IsSameElsewhere
//
//  Whether the failure in another drive is in the same places as one of the
//  streak's.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskDiagnosis::IsSameElsewhere (const Streak & streak, size_t elsewhere) const
{
    return std::any_of (streak.failures.begin(), streak.failures.end(), [this, elsewhere] (size_t failure)
    {
        return IsSamePlaces (m_results[failure].failing, m_results[elsewhere].failing);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::FindRepeat
//
//  The first failure of the disk after `firstPass`, in any drive that isn't
//  bad, that is in the same places as a failure of the streak before it.
//  outIsRepeated is set when the disk failed again in the drive at all.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> DiskDiagnosis::FindRepeat (const Streak & streak, size_t firstPass, size_t count, bool & outIsRepeated) const
{
    std::optional<size_t>  repeat;



    outIsRepeated = streak.failures.back() > firstPass;

    for (size_t index = firstPass + 1; index < count && !repeat.has_value(); index++)
    {
        const Result  & result = m_results[index];

        if (result.diskId != streak.diskId || !result.isFailure || m_badDrives.contains (result.driveId))
        {
            continue;
        }

        for (size_t earlier : streak.failures)
        {
            if (earlier < index && IsSamePlaces (m_results[earlier].failing, result.failing))
            {
                repeat = index;
            }
        }
    }

    return repeat;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::MakeVerdict
//
////////////////////////////////////////////////////////////////////////////////

DiagnosisVerdict DiskDiagnosis::MakeVerdict (DiskVerdict verdict, std::vector<size_t> evidence, DiskRequestKind request, std::vector<std::string> diskIds) const
{
    DiagnosisVerdict  made;



    std::sort (evidence.begin(), evidence.end());
    evidence.erase (std::unique (evidence.begin(), evidence.end()), evidence.end());

    made.verdict         = verdict;
    made.request.kind    = request;
    made.request.diskIds = std::move (diskIds);

    for (size_t index : evidence)
    {
        made.runIds.push_back (m_results[index].runId);
    }

    return made;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::Merge
//
//  The stronger verdict, or the first of two that are the same.
//
////////////////////////////////////////////////////////////////////////////////

void DiskDiagnosis::Merge (VerdictMap & io, const std::string & id, const DiagnosisVerdict & verdict)
{
    auto  found = io.find (id);



    if (found == io.end() || (Byte) verdict.verdict > (Byte) found->second.verdict)
    {
        io[id] = verdict;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::IsSameWay
//
//  Two disks failed the same way when both patterns are the drive's, or when
//  the failures are on the same tracks. A bad spot on one and the drive's
//  pattern on the other are different.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskDiagnosis::IsSameWay (const Result & a, const Result & b)
{
    bool  isDriveA = a.cause == FailureCause::Drive;
    bool  isDriveB = b.cause == FailureCause::Drive;
    bool  isMixed  = (isDriveA && b.cause == FailureCause::BadSpot) || (isDriveB && a.cause == FailureCause::BadSpot);



    return (isDriveA && isDriveB) || (!isMixed && IsSameTracks (a.failing, b.failing));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::IsSameTracks
//
//  True when at least half of the tracks that failed in either failed in
//  both.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskDiagnosis::IsSameTracks (const std::vector<Word> & a, const std::vector<Word> & b)
{
    int  both   = 0;
    int  either = 0;



    for (size_t track = 0; track < a.size() && track < b.size(); track++)
    {
        both   += (a[track] != 0 && b[track] != 0) ? 1 : 0;
        either += (a[track] != 0 || b[track] != 0) ? 1 : 0;
    }

    return both > 0 && 2 * both >= either;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::IsSamePlaces
//
////////////////////////////////////////////////////////////////////////////////

bool DiskDiagnosis::IsSamePlaces (const std::vector<Word> & a, const std::vector<Word> & b)
{
    bool  isSame = IsSameTracks (a, b);



    for (size_t track = 0; track < a.size() && track < b.size() && isSame; track++)
    {
        isSame = a[track] == 0 || b[track] == 0 || IsSameTrack (a[track], b[track]);
    }

    return isSame;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::IsSameTrack
//
//  True when, at some rotation, every failing sector of each is at or beside
//  a failing sector of the other.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskDiagnosis::IsSameTrack (Word a, Word b)
{
    bool  isSame = false;



    for (int turn = 0; turn < kSectors && !isSame; turn++)
    {
        Word  turned = Rotate (b, turn);
        Word  nearA  = (Word) (a      | Rotate (a,      1) | Rotate (a,      kSectors - 1));
        Word  nearB  = (Word) (turned | Rotate (turned, 1) | Rotate (turned, kSectors - 1));



        isSame = (a & ~nearB) == 0 && (turned & ~nearA) == 0;
    }

    return isSame;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::Rotate
//
////////////////////////////////////////////////////////////////////////////////

Word DiskDiagnosis::Rotate (Word mask, int sectors)
{
    return std::rotl (mask, sectors);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::GetDiskVerdict
//
////////////////////////////////////////////////////////////////////////////////

DiagnosisVerdict DiskDiagnosis::GetDiskVerdict (const std::string & diskId) const
{
    auto  found = m_disks.find (diskId);



    return (found != m_disks.end()) ? found->second : DiagnosisVerdict();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::GetDriveVerdict
//
//  A bad drive's request is its repair.
//
////////////////////////////////////////////////////////////////////////////////

DiagnosisVerdict DiskDiagnosis::GetDriveVerdict (const std::string & driveId) const
{
    auto                   found   = m_drives.find (driveId);
    DiagnosisVerdict       verdict = (found != m_drives.end()) ? found->second : DiagnosisVerdict();
    std::set<std::string>  passed;



    if (verdict.verdict == DiskVerdict::Bad)
    {
        passed          = GetPassedSinceFailure (driveId, m_results.size());
        verdict.request = { DiskRequestKind::Repair, { passed.begin(), passed.end() } };
    }

    return verdict;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::CountPassedElsewhere
//
//  A disk that is bad, or whose last result in another drive is a failure,
//  isn't counted.
//
////////////////////////////////////////////////////////////////////////////////

size_t DiskDiagnosis::CountPassedElsewhere (const std::string & driveId) const
{
    size_t  count = 0;



    for (const std::string & diskId : GetDisksOf (driveId))
    {
        bool  hasFailed = false;
        bool  hasPassed = false;



        for (const Result & result : m_results)
        {
            if (result.diskId != diskId)
            {
                continue;
            }

            if (result.driveId == driveId)
            {
                hasFailed = hasFailed || result.isFailure;
            }
            else if (hasFailed)
            {
                hasPassed = !result.isFailure;
            }
        }

        if (hasPassed && !m_badDisks.contains (diskId))
        {
            count++;
        }
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::GetDisksOf
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> DiskDiagnosis::GetDisksOf (const std::string & driveId) const
{
    std::vector<std::string>  diskIds;



    for (const Result & result : m_results)
    {
        if (result.driveId == driveId && std::find (diskIds.begin(), diskIds.end(), result.diskId) == diskIds.end())
        {
            diskIds.push_back (result.diskId);
        }
    }

    return diskIds;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::GetFailures
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> DiskDiagnosis::GetFailures (const std::string & driveId, const std::string & diskId) const
{
    std::vector<std::string>  runIds;



    for (const Result & result : m_results)
    {
        if (result.driveId == driveId && result.diskId == diskId && result.isFailure)
        {
            runIds.push_back (result.runId);
        }
    }

    return runIds;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::FindResult
//
////////////////////////////////////////////////////////////////////////////////

const DiskRunResult * DiskDiagnosis::FindResult (const std::string & runId) const
{
    auto  found = std::find_if (m_results.begin(), m_results.end(), [&runId] (const Result & result) { return result.runId == runId; });



    return (found != m_results.end()) ? &*found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::GetRequestedDisk
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskDiagnosis::GetRequestedDisk (const std::string & driveId) const
{
    std::string  diskId;



    for (const std::string & each : GetDisksOf (driveId))
    {
        const DiskRequest  request = GetDiskVerdict (each).request;

        if (request.kind == DiskRequestKind::SameDisk)
        {
            diskId = each;
        }
    }

    for (const auto & [otherId, verdict] : m_drives)
    {
        bool  isElsewhere = verdict.request.kind == DiskRequestKind::OneInOtherDrive || verdict.request.kind == DiskRequestKind::AllInOtherDrive;

        if (diskId.empty() && otherId != driveId && isElsewhere && !verdict.request.diskIds.empty())
        {
            diskId = verdict.request.diskIds.front();
        }
    }

    return diskId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::IsDiskBlamed
//
////////////////////////////////////////////////////////////////////////////////

bool DiskDiagnosis::IsDiskBlamed (const std::string & diskId) const
{
    return (Byte) GetDiskVerdict (diskId).verdict >= (Byte) DiskVerdict::LikelyBad;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosis::IsCleared
//
////////////////////////////////////////////////////////////////////////////////

bool DiskDiagnosis::IsCleared (const std::string & runId) const
{
    const Result  * run      = FindResult (runId);
    const Result  * previous = nullptr;



    if (run == nullptr || run->isFailure || IsDiskBlamed (run->diskId) || (Byte) GetDriveVerdict (run->driveId).verdict >= (Byte) DiskVerdict::LikelyBad)
    {
        return false;
    }

    for (const Result & result : m_results)
    {
        if (&result == run)
        {
            break;
        }

        previous = (result.driveId == run->driveId && result.diskId == run->diskId) ? &result : previous;
    }

    return previous != nullptr && previous->isFailure;
}
