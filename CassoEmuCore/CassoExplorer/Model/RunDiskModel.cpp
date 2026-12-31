#include "Pch.h"

#include "CassoExplorer/Model/RunDiskModel.h"
#include "CassoLink/Diagnostics/DiskDiagnosisText.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RunDiskModel::Set
//
//  The drive's verdict, then the verdict of the run's disk and of any disk
//  the run is evidence for: a second disk that passed makes the first one
//  likely bad, and its run has that verdict and the confirming run.
//
////////////////////////////////////////////////////////////////////////////////

void RunDiskModel::Set (const DiagnosticCatalogData & catalog, const DiagnosticRun & run, const DiskDiagnosis & diagnosis)
{
    const DiagnosisVerdict  drive     = diagnosis.GetDriveVerdict (run.driveId);
    bool                    isCounted = diagnosis.FindResult (run.id) != nullptr;



    *this = RunDiskModel();

    for (const TestDisk & disk : catalog.disks)
    {
        if (disk.id == run.diskId)
        {
            m_diskId      = disk.id;
            m_label       = TextEncoding::Utf8ToWide (disk.label);
            m_isReference = disk.isReference;
        }
    }

    if (isCounted)
    {
        AddVerdict (catalog, DiskDiagnosisText::FormatDrive (drive.verdict), drive);

        for (const std::string & diskId : diagnosis.GetDisksOf (run.driveId))
        {
            const DiagnosisVerdict  verdict = diagnosis.GetDiskVerdict (diskId);

            if (diskId == run.diskId || IsEvidence (verdict, run.id))
            {
                AddVerdict (catalog, DiskDiagnosisText::FormatDisk (catalog, diskId, verdict.verdict), verdict);
            }
        }
    }

    if (m_verdictText.empty())
    {
        AddCause (catalog, run, diagnosis);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunDiskModel::AddVerdict
//
//  The request is the first one of the lines. A verdict with no text adds
//  nothing.
//
////////////////////////////////////////////////////////////////////////////////

void RunDiskModel::AddVerdict (const DiagnosticCatalogData & catalog, const std::string & text, const DiagnosisVerdict & verdict)
{
    if (text.empty())
    {
        return;
    }

    m_verdictText += m_verdictText.empty() ? L"" : L"\n";
    m_verdictText += TextEncoding::Utf8ToWide (text);

    if (m_requestText.empty())
    {
        m_requestText = TextEncoding::Utf8ToWide (DiskDiagnosisText::FormatRequest (catalog, verdict));
        m_hasRerun    = verdict.request.kind == DiskRequestKind::SecondDisk || verdict.request.kind == DiskRequestKind::SameDisk;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunDiskModel::AddCause
//
//  A run with no verdict: a pass that cleared the disk's errors, or a run
//  whose cause isn't determined. The cause of a run that failed is in its
//  findings, so there is a line for it here only when the run passed. A run
//  saved with no disk ID has the request when its cause isn't determined.
//
////////////////////////////////////////////////////////////////////////////////

void RunDiskModel::AddCause (const DiagnosticCatalogData & catalog, const DiagnosticRun & run, const DiskDiagnosis & diagnosis)
{
    const DiskRunResult  * result  = diagnosis.FindResult (run.id);
    DiagnosisVerdict       verdict = diagnosis.GetDiskVerdict (run.diskId);
    std::string            text;



    if (result == nullptr)
    {
        verdict              = DiagnosisVerdict();
        verdict.request.kind = (run.diskId.empty() && IsUndetermined (run)) ? DiskRequestKind::SecondDisk : DiskRequestKind::None;
    }
    else if (diagnosis.IsCleared (run.id))
    {
        text = DiskDiagnosisText::kClearedText;
    }
    else
    {
        verdict = (verdict.verdict == DiskVerdict::Undetermined) ? verdict : diagnosis.GetDriveVerdict (run.driveId);
        verdict = IsEvidence (verdict, run.id) ? verdict : DiagnosisVerdict();
        text    = (verdict.verdict == DiskVerdict::Undetermined && !result->isFailure) ? DiskDiagnosisText::kUndeterminedText : "";
    }

    m_verdictText = TextEncoding::Utf8ToWide (text);
    m_requestText = TextEncoding::Utf8ToWide (DiskDiagnosisText::FormatRequest (catalog, verdict));
    m_hasRerun    = verdict.request.kind == DiskRequestKind::SecondDisk || verdict.request.kind == DiskRequestKind::SameDisk;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunDiskModel::IsEvidence
//
////////////////////////////////////////////////////////////////////////////////

bool RunDiskModel::IsEvidence (const DiagnosisVerdict & verdict, const std::string & runId)
{
    return std::find (verdict.runIds.begin(), verdict.runIds.end(), runId) != verdict.runIds.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunDiskModel::IsUndetermined
//
//  True when a format and verify of the run has no determined cause.
//
////////////////////////////////////////////////////////////////////////////////

bool RunDiskModel::IsUndetermined (const DiagnosticRun & run)
{
    bool  isUndetermined = false;



    for (const DiagnosticReport & report : run.reports)
    {
        VerifyFindings  findings;



        if (report.testId == TrackVerifyTest::kTestId && report.status == DiagnosticStatus::Complete)
        {
            TrackVerifyTest::DecodeFindings (report.results, findings);

            isUndetermined = isUndetermined || findings.cause == FailureCause::Undetermined;
        }
    }

    return isUndetermined;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunDiskModel::GetSummaryText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RunDiskModel::GetSummaryText() const
{
    std::wstring  text = HasDisk() ? L"Tested on " + m_label + L"." : std::wstring();



    for (const std::wstring & line : { m_verdictText, m_requestText })
    {
        text += (text.empty() || line.empty()) ? L"" : L"\n";
        text += line;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunDiskModel::CanSaveLabel
//
////////////////////////////////////////////////////////////////////////////////

bool RunDiskModel::CanSaveLabel (const std::wstring & text) const
{
    return HasDisk() && text != m_label && text.find_first_not_of (L" \t") != std::wstring::npos;
}
