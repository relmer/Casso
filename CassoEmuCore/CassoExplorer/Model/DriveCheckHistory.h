#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveCheckGraph.h"
#include "CassoExplorer/Model/DriveCheckReason.h"
#include "CassoLink/Diagnostics/DiagnosticCatalogModel.h"
#include "CassoLink/Diagnostics/DiskDiagnosis.h"

enum class DriveHealth : Byte;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheck
//
//
//  The checks a drive's health is made of, in the order the page lists them.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveCheck : Byte
{
    Speed,
    Stepper,
    ReadWrite,
    Alignment
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckRun
//
//
//  A saved run of a check. isCounted is a run with a result that is about the
//  drive, and isCurrent the newest of those, which the check's health is from.
//  isDiskFault is a result that isn't counted because the disk was at fault.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveCheckRun
{
    std::string       runId;
    std::string       timestamp;
    std::string       diskId;
    std::wstring      kindText;
    DriveHealth       health      = DriveHealth {};
    DriveCheckReason  reason;
    DriveCheckGraph   graph;
    bool              isCounted   = false;
    bool              isCurrent   = false;
    bool              isDiskFault = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckHistory
//
//
//  The runs of one check on a drive, newest first. A suite is in it with the
//  suite's result of the check.
//
////////////////////////////////////////////////////////////////////////////////

class DriveCheckHistory
{
public:
    static constexpr size_t  kRecentRuns = 5;

    void  Set (DriveCheck check, const std::vector<DiagnosticRun> & runs, const DiskDiagnosis & diagnosis);

    DriveCheck                          GetCheck   () const { return m_check; }
    const std::vector<DriveCheckRun>  & GetRuns    () const { return m_runs; }
    const DriveCheckRun               * GetCurrent () const;
    DriveHealth                         GetHealth  () const;

    //  How many of the recent runs had a warning or failed, when some did and
    //  some didn't. Otherwise empty.
    std::wstring  GetRecentText () const;

    static Byte  GetTestId (DriveCheck check);

private:
    static bool  TryMakeRun (Byte testId, const DiagnosticRun & run, const DiskDiagnosis & diagnosis, DriveCheckRun & outRun);

    DriveCheck                  m_check = DriveCheck::Speed;
    std::vector<DriveCheckRun>  m_runs;
};
