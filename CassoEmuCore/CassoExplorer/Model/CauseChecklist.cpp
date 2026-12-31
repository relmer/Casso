#include "Pch.h"

#include "CassoExplorer/Model/CauseChecklist.h"
#include "CassoLink/Diagnostics/DiskDiagnosisText.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::Set
//
////////////////////////////////////////////////////////////////////////////////

void CauseChecklist::Set (const CauseTopic & topic, const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs, const std::vector<CauseDrive> & drives)
{
    *this = CauseChecklist();

    m_topic     = topic;
    m_catalog   = &catalog;
    m_drives    = &drives;
    m_diagnosis = Build (runs, topic.isReadOnly);

    if (topic.subject == CauseSubject::Drive)
    {
        SetDrive();
    }
    else
    {
        SetDisk();
    }

    m_catalog = nullptr;
    m_drives  = nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::Build
//
////////////////////////////////////////////////////////////////////////////////

DiskDiagnosis CauseChecklist::Build (const DriveRunsByDrive & runs, bool isReadOnly)
{
    return isReadOnly ? DiskDiagnosis::BuildReads (runs) : DiskDiagnosis::Build (runs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::ListStreaks
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CauseChecklist::Streak> CauseChecklist::ListStreaks (const Results & results)
{
    std::vector<Streak>  streaks;



    for (size_t index = 0; index < results.size(); index++)
    {
        const DiskRunResult  & result = results[index];
        auto                   found  = std::find_if (streaks.begin(), streaks.end(), [&result] (const Streak & each)
        {
            return each.diskId == result.diskId && each.driveId == result.driveId;
        });



        if (result.isFailure && found == streaks.end())
        {
            streaks.push_back ({ result.diskId, result.driveId, index, index });
        }
        else if (result.isFailure)
        {
            found->last = index;
        }
        else if (found != streaks.end())
        {
            streaks.erase (found);
        }
    }

    return streaks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::FindTopic
//
////////////////////////////////////////////////////////////////////////////////

std::optional<CauseTopic> CauseChecklist::FindTopic (const DriveRunsByDrive & runs, const std::string & runId, bool isDisk)
{
    std::optional<CauseTopic>  topic;



    for (bool isReadOnly : { false, true })
    {
        DiskDiagnosis          diagnosis = Build (runs, isReadOnly);
        const DiskRunResult  * result    = diagnosis.FindResult (runId);



        if (result != nullptr && result->isFailure)
        {
            topic = CauseTopic { isDisk ? CauseSubject::Disk : CauseSubject::Drive, isDisk ? std::string() : result->driveId, result->diskId, isReadOnly };
        }
    }

    return topic;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::FindDriveTopic
//
//  By the write tests only, as the drive's verdict on its page is.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<CauseTopic> CauseChecklist::FindDriveTopic (const DriveRunsByDrive & runs, const std::string & driveId)
{
    std::optional<CauseTopic>  topic;



    if (Build (runs, false).GetDriveVerdict (driveId).verdict != DiskVerdict::None)
    {
        topic = CauseTopic { CauseSubject::Drive, driveId, std::string(), false };
    }

    return topic;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::HasResults
//
////////////////////////////////////////////////////////////////////////////////

bool CauseChecklist::HasResults (const DriveRunsByDrive & runs, const CauseTopic & topic)
{
    DiskDiagnosis    diagnosis = Build (runs, topic.isReadOnly);
    const Results  & results   = diagnosis.GetResults();



    return std::any_of (results.begin(), results.end(), [&topic] (const DiskRunResult & each) { return each.diskId == topic.diskId; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::GetOpenText
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * CauseChecklist::GetOpenText (const DriveRunsByDrive & runs, const CauseTopic & topic)
{
    bool  isBad = topic.subject == CauseSubject::Drive && Build (runs, topic.isReadOnly).GetDriveVerdict (topic.driveId).verdict == DiskVerdict::Bad;



    return isBad ? kRepairText : kOpenText;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::SetDrive
//
//  The disks that fail in the drive, leaving out the bad ones. A drive with
//  none is fine, and so is one where another disk passed after the only one
//  that fails.
//
////////////////////////////////////////////////////////////////////////////////

void CauseChecklist::SetDrive()
{
    const DiagnosisVerdict  verdict = m_diagnosis.GetDriveVerdict (m_topic.driveId);
    std::vector<Streak>     failing = ListStreaks (m_diagnosis.GetResults());
    std::string             suspect = m_topic.diskId;
    size_t                  first   = m_diagnosis.GetResults().size();
    std::set<std::string>   disks;



    std::erase_if (failing, [this] (const Streak & each) { return each.driveId != m_topic.driveId; });

    for (const Streak & each : failing)
    {
        bool  isBad = m_diagnosis.GetDiskVerdict (each.diskId).verdict == DiskVerdict::Bad;

        first   = (std::min) (first, each.first);
        suspect = (suspect.empty() || isBad) ? each.diskId : suspect;

        disks.insert (each.diskId);
    }

    std::erase_if (failing, [this] (const Streak & each) { return m_diagnosis.GetDiskVerdict (each.diskId).verdict == DiskVerdict::Bad; });

    AddResults (first, [this, &disks] (const DiskRunResult & result) { return result.driveId == m_topic.driveId || disks.contains (result.diskId); });

    if (verdict.verdict == DiskVerdict::Bad)
    {
        SetRepair (verdict);
    }
    else if (verdict.verdict != DiskVerdict::None)
    {
        SetDriveSteps (failing, verdict);
    }
    else if (disks.empty())
    {
        SetVerdict (L"This drive is fine", DriveHealth::Good, L"The last test of each disk passed in this drive.");
    }
    else
    {
        bool  isBad = m_diagnosis.GetDiskVerdict (suspect).verdict == DiskVerdict::Bad;

        SetVerdict (isBad ? L"This drive is fine" : L"This drive is probably fine", DriveHealth::Good,
                    isBad ? std::format (L"{} is bad.", GetDisk (suspect)) : std::format (L"{} failed, but another disk passed.", GetDisk (suspect)));
        SetOther   (CauseSubject::Disk, std::string(), suspect);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::SetDriveSteps
//
//  The run that DiskDiagnosis requests is next. While that is another disk in
//  this drive, a disk that failed in another drive is the step after it. With no
//  other drive, two disks that failed are the most there can be, so the next
//  step is to clean the head.
//
////////////////////////////////////////////////////////////////////////////////

void CauseChecklist::SetDriveSteps (const std::vector<Streak> & failing, const DiagnosisVerdict & verdict)
{
    bool  isOtherDrive = FindOtherDrive (m_topic.driveId, std::string()) != nullptr;
    bool  isElsewhere  = verdict.request.kind == DiskRequestKind::OneInOtherDrive || verdict.request.kind == DiskRequestKind::AllInOtherDrive;
    bool  isLikely     = verdict.verdict == DiskVerdict::LikelyBad || (isElsewhere && !isOtherDrive && failing.size() > 1);



    SetVerdict (isLikely ? L"This drive is probably bad" : L"Is this drive bad?", DriveHealth::Warning,
                isLikely ? std::format (L"{} disks failed in this drive.", failing.size()) : std::wstring());

    if (isElsewhere)
    {
        for (const std::string & diskId : verdict.request.diskIds)
        {
            AddElsewhere (diskId, m_topic.driveId);

            if (verdict.request.kind == DiskRequestKind::OneInOtherDrive || !isOtherDrive)
            {
                break;
            }
        }

        if (!isOtherDrive)
        {
            AddAnyDisk (m_topic.driveId, false, true);
        }
    }
    else if (verdict.request.kind == DiskRequestKind::SameDisk)
    {
        AddKnownDisk (verdict.request.diskIds.front(), m_topic.driveId, true);
    }
    else
    {
        AddAnyDisk (m_topic.driveId, true, false);

        if (!failing.empty() && !IsPassElsewhere (failing.back()) && isOtherDrive)
        {
            AddElsewhere (failing.back().diskId, m_topic.driveId);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::SetRepair
//
//  The request has the disks that passed since the last failure.
//
////////////////////////////////////////////////////////////////////////////////

void CauseChecklist::SetRepair (const DiagnosisVerdict & verdict)
{
    size_t        count  = m_diagnosis.CountPassedElsewhere (m_topic.driveId);
    std::wstring  detail = TextEncoding::Utf8ToWide (DiskDiagnosisText::FormatPassedElsewhere (count));



    if (verdict.request.diskIds.empty())
    {
        SetVerdict (L"This drive is bad", DriveHealth::Bad, detail + (detail.empty() ? L"" : L" ") + L"Clean the drive's head, then test it with two disks. If both pass, the drive is good again.");
        AddAnyDisk (m_topic.driveId, false, true);
    }
    else
    {
        SetVerdict (L"This drive is bad", DriveHealth::Bad,
                    std::format (L"{} passed since the last failure. If another disk passes too, the drive is good again.", GetDisk (verdict.request.diskIds.front())));
    }

    AddAnyDisk (m_topic.driveId, true, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::SetDisk
//
//  The drives the disk fails in now. A disk that passed in another drive since
//  is fine, unless other disks pass in the drive that it failed in.
//
////////////////////////////////////////////////////////////////////////////////

void CauseChecklist::SetDisk()
{
    const DiagnosisVerdict     verdict = m_diagnosis.GetDiskVerdict (m_topic.diskId);
    std::vector<Streak>        failing = ListStreaks (m_diagnosis.GetResults());
    size_t                     first   = m_diagnosis.GetResults().size();
    std::set<std::string>      drives;
    std::vector<std::wstring>  labels;
    std::string                passedIn;
    bool                       isAsked = std::find (verdict.request.diskIds.begin(), verdict.request.diskIds.end(), m_topic.diskId) != verdict.request.diskIds.end();
    bool                       isFine  = false;



    std::erase_if (failing, [this] (const Streak & each) { return each.diskId != m_topic.diskId; });

    std::sort (failing.begin(), failing.end(), [] (const Streak & a, const Streak & b) { return a.last < b.last; });

    for (const Streak & each : failing)
    {
        first = (std::min) (first, each.first);

        drives.insert    (each.driveId);
        labels.push_back (GetDrive (each.driveId));
    }

    AddResults (first, [this, &drives] (const DiskRunResult & result) { return result.diskId == m_topic.diskId || (!result.isFailure && drives.contains (result.driveId)); });

    isFine = !failing.empty() && IsPassElsewhere (failing.back(), &passedIn) &&
             (verdict.verdict == DiskVerdict::None || (verdict.request.kind == DiskRequestKind::AllInOtherDrive && !isAsked));

    if (verdict.verdict == DiskVerdict::Bad)
    {
        m_isSettled = true;

        SetVerdict (L"This disk is bad", DriveHealth::Bad, (labels.size() > 1 ? std::format (L"It failed in {}. ", Join (labels)) : std::wstring())
                                                           + (m_topic.isReadOnly ? L"Save a copy of its data, then replace this disk." : L"Replace this disk."));
    }
    else if (failing.empty())
    {
        m_isSettled = true;

        SetVerdict (L"This disk is fine", DriveHealth::Good, L"It passed the last test in each drive.");
    }
    else if (isFine)
    {
        m_isSettled = m_diagnosis.GetDriveVerdict (failing.back().driveId).verdict == DiskVerdict::Bad;

        SetVerdict (L"This disk is fine", DriveHealth::Good, m_isSettled ? std::format (L"It failed in {}, but that drive is bad. It passed in {}.", labels.back(), GetDrive (passedIn))
                                                                         : std::format (L"It failed in {} but passed in {}, so check {} next.", labels.back(), GetDrive (passedIn), labels.back()));
        SetOther   (CauseSubject::Drive, failing.back().driveId, m_topic.diskId);
    }
    else
    {
        SetDiskSteps (failing.back(), verdict);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::SetDiskSteps
//
////////////////////////////////////////////////////////////////////////////////

void CauseChecklist::SetDiskSteps (const Streak & newest, const DiagnosisVerdict & verdict)
{
    bool  isLikely     = verdict.verdict == DiskVerdict::LikelyBad;
    bool  isOtherDrive = FindOtherDrive (newest.driveId, m_topic.diskId) != nullptr;
    bool  isPassed     = IsPassElsewhere (newest);
    bool  isSecondDisk = verdict.request.kind == DiskRequestKind::SecondDisk;



    SetVerdict (isLikely ? L"This disk is probably bad" : L"Is this disk bad?", DriveHealth::Warning);

    if (isPassed || (isLikely && isSecondDisk))
    {
        //  The disk ran in two drives, and the results differ.
        if (isSecondDisk)
        {
            AddAnyDisk (newest.driveId, true, false);
        }
        else
        {
            AddKnownDisk (m_topic.diskId, newest.driveId, true);
        }
    }
    else if (isOtherDrive)
    {
        AddElsewhere (m_topic.diskId, newest.driveId);
    }
    else if (isLikely)
    {
        AddKnownDisk (m_topic.diskId, newest.driveId, true);
    }
    else
    {
        AddAnyDisk   (newest.driveId, true, false);
        AddKnownDisk (m_topic.diskId, newest.driveId, true);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::SetVerdict
//
////////////////////////////////////////////////////////////////////////////////

void CauseChecklist::SetVerdict (const std::wstring & heading, DriveHealth health, const std::wstring & detail)
{
    m_heading = heading;
    m_health  = health;
    m_detail  = detail;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::SetOther
//
////////////////////////////////////////////////////////////////////////////////

void CauseChecklist::SetOther (CauseSubject subject, const std::string & driveId, const std::string & diskId)
{
    m_other     = CauseTopic { subject, driveId, diskId, m_topic.isReadOnly };
    m_otherText = L"Check " + ((subject == CauseSubject::Drive) ? GetDrive (driveId) : GetDisk (diskId));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::AddResults
//
//  The last run of each disk in each drive since `first`, oldest first.
//
////////////////////////////////////////////////////////////////////////////////

void CauseChecklist::AddResults (size_t first, const std::function<bool (const DiskRunResult &)> & isCounted)
{
    const Results  & results = m_diagnosis.GetResults();



    for (size_t index = first; index < results.size(); index++)
    {
        const DiskRunResult  & result  = results[index];
        bool                   isNewer = std::any_of (results.begin() + (ptrdiff_t) index + 1, results.end(), [&result] (const DiskRunResult & each)
        {
            return each.diskId == result.diskId && each.driveId == result.driveId;
        });
        CauseStep              step;



        if (isNewer || !isCounted (result))
        {
            continue;
        }

        step.state   = result.isFailure ? CauseStepState::Failed : CauseStepState::Passed;
        step.driveId = result.driveId;
        step.diskId  = result.diskId;
        step.text    = std::format (L"{} {} in {}", GetDisk (result.diskId), result.isFailure ? L"failed" : L"passed", GetDrive (result.driveId));

        m_steps.push_back (step);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::AddKnownDisk
//
////////////////////////////////////////////////////////////////////////////////

void CauseChecklist::AddKnownDisk (const std::string & diskId, const std::string & driveId, bool isAgain)
{
    CauseStep  step;



    step.driveId    = driveId;
    step.diskId     = diskId;
    step.text       = GetTestText   (GetDisk (diskId), driveId) + (isAgain ? L" again" : L"");
    step.promptText = GetPromptText (GetDisk (diskId), driveId);

    AddStep (step);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::AddAnyDisk
//
//  isOther is for a disk other than the ones already tested, and isCleaned for a
//  test after the head is cleaned.
//
////////////////////////////////////////////////////////////////////////////////

void CauseChecklist::AddAnyDisk (const std::string & driveId, bool isOther, bool isCleaned)
{
    std::wstring  what = std::wstring (isOther ? L"a different " : L"a ") + (m_topic.isReadOnly ? L"disk" : L"scratch disk");
    CauseStep     step;



    step.driveId    = driveId;
    step.text       = GetTestText   (what, driveId);
    step.promptText = GetPromptText (what, driveId);

    if (isCleaned)
    {
        step.text[0]    = (wchar_t) towlower (step.text[0]);
        step.text       = L"Clean the drive's head, then " + step.text;
        step.promptText = L"Clean the drive's head first.\n\n" + step.promptText;
    }

    AddStep (step);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::AddElsewhere
//
//  A test of the disk in a drive other than `driveId`.
//
////////////////////////////////////////////////////////////////////////////////

void CauseChecklist::AddElsewhere (const std::string & diskId, const std::string & driveId)
{
    const CauseDrive  * other = FindOtherDrive (driveId, diskId);
    CauseStep           step;



    if (other != nullptr)
    {
        AddKnownDisk (diskId, other->id, false);
        return;
    }

    step.diskId = diskId;
    step.text   = std::format (L"Connect another drive, then {} {} in it", m_topic.isReadOnly ? L"read" : L"test", GetDisk (diskId));

    AddStep (step);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::AddStep
//
//  The first step to do that has a drive is next.
//
////////////////////////////////////////////////////////////////////////////////

void CauseChecklist::AddStep (CauseStep step)
{
    const CauseDrive  * drive  = FindDrive (step.driveId);
    bool                isNext = std::none_of (m_steps.begin(), m_steps.end(), [] (const CauseStep & each) { return each.state == CauseStepState::Next; });



    step.state       = (isNext && !step.driveId.empty()) ? CauseStepState::Next : CauseStepState::Later;
    step.canStart    = drive != nullptr && drive->canStart;
    m_isDriveMissing = m_isDriveMissing || (drive == nullptr && !step.driveId.empty());
    m_isBusy         = m_isBusy         || (drive != nullptr && !drive->canStart);

    m_steps.push_back (std::move (step));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::FindDrive
//
////////////////////////////////////////////////////////////////////////////////

const CauseDrive * CauseChecklist::FindDrive (const std::string & driveId) const
{
    auto  found = std::find_if (m_drives->begin(), m_drives->end(), [&driveId] (const CauseDrive & each) { return each.id == driveId; });



    return (found != m_drives->end()) ? &*found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::FindOtherDrive
//
//  A drive that isn't bad, and where the disk doesn't fail already. One on the
//  same computer comes first.
//
////////////////////////////////////////////////////////////////////////////////

const CauseDrive * CauseChecklist::FindOtherDrive (const std::string & driveId, const std::string & diskId) const
{
    const CauseDrive     * self    = FindDrive (driveId);
    const CauseDrive     * found   = nullptr;
    std::vector<Streak>    streaks = ListStreaks (m_diagnosis.GetResults());



    for (const CauseDrive & each : *m_drives)
    {
        bool  isBad    = m_diagnosis.GetDriveVerdict (each.id).verdict == DiskVerdict::Bad;
        bool  isFailed = std::any_of (streaks.begin(), streaks.end(), [&] (const Streak & streak) { return streak.driveId == each.id && streak.diskId == diskId; });
        bool  isNearer = found == nullptr || (self != nullptr && found->link != self->link && each.link == self->link);



        if (each.id != driveId && !isBad && !isFailed && isNearer)
        {
            found = &each;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::IsPassElsewhere
//
//  Whether the disk's last test in some other drive, since the streak began,
//  passed.
//
////////////////////////////////////////////////////////////////////////////////

bool CauseChecklist::IsPassElsewhere (const Streak & streak, std::string * outDriveId) const
{
    const Results  & results  = m_diagnosis.GetResults();
    bool             isPassed = false;



    for (size_t index = streak.first + 1; index < results.size(); index++)
    {
        const DiskRunResult  & result = results[index];

        if (result.diskId == streak.diskId && result.driveId != streak.driveId && !result.isFailure)
        {
            isPassed = true;

            if (outDriveId != nullptr)
            {
                *outDriveId = result.driveId;
            }
        }
    }

    return isPassed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::GetDisk
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CauseChecklist::GetDisk (const std::string & diskId) const
{
    return TextEncoding::Utf8ToWide (DiskDiagnosisText::GetDiskLabel (*m_catalog, diskId));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::GetDrive
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CauseChecklist::GetDrive (const std::string & driveId) const
{
    return TextEncoding::Utf8ToWide (DiskDiagnosisText::GetUniqueDriveLabel (*m_catalog, driveId));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::GetTestText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CauseChecklist::GetTestText (const std::wstring & what, const std::string & driveId) const
{
    return std::format (L"{} {} in {}", m_topic.isReadOnly ? L"Read" : L"Test", what, GetDrive (driveId));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::GetPromptText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CauseChecklist::GetPromptText (const std::wstring & what, const std::string & driveId) const
{
    return std::format (L"Put {} in {}, then choose Start.\n\n{}", what, GetDrive (driveId),
                        m_topic.isReadOnly ? L"The read test doesn't write to the disk." : L"The read/write test erases the disk and takes about 20 minutes.");
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist::Join
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CauseChecklist::Join (const std::vector<std::wstring> & items)
{
    std::wstring  text;



    for (size_t index = 0; index < items.size(); index++)
    {
        bool  isLast = index + 1 == items.size();

        text += (index == 0) ? L"" : !isLast ? L", " : (items.size() == 2) ? L" and " : L", and ";
        text += items[index];
    }

    return text;
}
