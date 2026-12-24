#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiskDiagnosis.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RunDiskModel
//
//  The disk a saved run is on, and what the run means with the runs on other
//  disks: a line for each disk or drive that is likely bad or bad, and the
//  run to do next. The verdicts are for the run's format and verify, so any
//  other test has only the disk's label.
//
////////////////////////////////////////////////////////////////////////////////

class RunDiskModel
{
public:
    static constexpr const wchar_t  * kHeadingText   = L"Scratch disk";
    static constexpr const wchar_t  * kDiagnosisText = L"Disk or drive";
    static constexpr const wchar_t  * kLabelText     = L"Label";
    static constexpr const wchar_t  * kSaveText      = L"Save label";
    static constexpr const wchar_t  * kReferenceText = L"Reference disk";
    static constexpr const wchar_t  * kRerunText     = L"Format and verify";

    void  Set (const DiagnosticCatalogData & catalog, const DiagnosticRun & run, const DiskDiagnosis & diagnosis);

    //  A disk in the catalog, which has a label and can be the reference.
    bool                  HasDisk     () const { return !m_diskId.empty(); }
    const std::string   & GetDiskId   () const { return m_diskId; }
    const std::wstring  & GetLabel    () const { return m_label; }
    bool                  IsReference () const { return m_isReference; }

    //  The verdicts, one to a line, and the run to do next. HasRerun is true
    //  when that run is a format and verify in this drive.
    const std::wstring  & GetVerdictText () const { return m_verdictText; }
    const std::wstring  & GetRequestText () const { return m_requestText; }
    bool                  HasRerun       () const { return m_hasRerun; }

    bool  HasDiagnosis () const { return !m_verdictText.empty() || !m_requestText.empty(); }
    bool  IsEmpty      () const { return !HasDisk() && !HasDiagnosis(); }

    //  The disk, the verdicts, and the request, as lines for the page of a
    //  test that just ended.
    std::wstring  GetSummaryText () const;

    //  Whether a typed label can be saved: it isn't blank and is a new one.
    bool  CanSaveLabel (const std::wstring & text) const;

private:
    void  AddVerdict (const DiagnosticCatalogData & catalog, const std::string & text, const DiagnosisVerdict & verdict);
    void  AddCause   (const DiagnosticCatalogData & catalog, const DiagnosticRun & run, const DiskDiagnosis & diagnosis);

    static bool  IsEvidence     (const DiagnosisVerdict & verdict, const std::string & runId);
    static bool  IsUndetermined (const DiagnosticRun & run);

    std::string   m_diskId;
    std::wstring  m_label;
    std::wstring  m_verdictText;
    std::wstring  m_requestText;
    bool          m_isReference = false;
    bool          m_hasRerun    = false;
};
