#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiagnosticCatalogModel.h"
#include "CassoLink/Diagnostics/DiskDiagnosis.h"

enum class DriveHealth : Byte;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRequirementState
//
//
//  The newest result of one of the two things a verified drive needs. NoResult
//  is a run that ended with nothing to judge, and LaterFault a pass or a failure
//  before another test found a fault in the drive.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveRequirementState : Byte
{
    NotRun,
    NoResult,
    Passed,
    Warning,
    Failed,
    Stopped,
    LaterFault
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRequirement
//
////////////////////////////////////////////////////////////////////////////////

struct DriveRequirement
{
    DriveRequirementState  state = DriveRequirementState::NotRun;
    std::string            timestamp;

    bool  IsPassed() const { return state == DriveRequirementState::Passed; }
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerificationStatus
//
//
//  What a drive's saved runs contain. The suite is passed by a full suite whose
//  results are all good, with no later suite that failed, no later surface test
//  that found a drive fault, and no later failure on the reference disk. The
//  reference is passed by an alignment test, run alone or as the full suite's
//  last step, or by a cross-check, that was good and that no later one of
//  either failed. isCrossCheck is a reference from a
//  cross-check. A drive is verified with both.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveVerificationStatus
{
    DriveRequirement  suite;
    DriveRequirement  reference;
    bool              isCrossCheck = false;

    bool  IsVerified() const { return suite.IsPassed() && reference.IsPassed(); }
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerification
//
//  Whether a drive is verified, worked out from its runs each time and
//  never stored. The latest result of each kind is the one that counts: a
//  suite that passed and a later suite that failed is no suite
//  pass, and the same for an alignment test or a cross-check. A run that
//  ended with no result to judge (canceled, no disk, a disk the alignment
//  test can't use) is not a result, so it changes nothing.
//
////////////////////////////////////////////////////////////////////////////////

class DriveVerification
{
public:
    static constexpr const wchar_t  * kTreeMarkText = L" (verified)";

    //  A suite with no failure except on a disk that is likely bad or bad is
    //  no result, so it is neither a pass nor a failure of the drive.
    static DriveVerificationStatus  Evaluate   (const std::vector<DiagnosticRun> & runs, const DiskDiagnosis & diagnosis = DiskDiagnosis());
    static bool                     IsVerified (const std::vector<DiagnosticRun> & runs, const DiskDiagnosis & diagnosis = DiskDiagnosis());

    //  The mean speed of the newest speed result in the target range, from a
    //  run that found no fault in the drive, or 0 for none.
    static double  GetLastGoodRpm (const std::vector<DiagnosticRun> & runs);

    //  Each requirement with its state and date, such as "Full suite: not run
    //  yet". Empty for a verified drive.
    static std::vector<std::wstring>  GetRequirementLines (const DriveVerificationStatus & status);

    //  What a verified drive is, and the tests that this drive needs. Empty for
    //  a verified drive.
    static std::wstring  GetHelpText (const DriveVerificationStatus & status);

private:
    //  The newest alignment test or cross-check of the run, when it is newer
    //  than the status has.
    static void  AddReference (const DiagnosticRun & run, DriveVerificationStatus & ioStatus);

    static std::wstring           GetStateText (const DriveRequirement & requirement);
    static DriveRequirementState  GetState     (DriveHealth health);

    static DriveHealth  GetSuiteHealth (const DiagnosticRun & run, const DiskDiagnosis & diagnosis);

    //  A surface test that found a drive fault, and a format and verify that
    //  failed on the reference disk, when the disk isn't at fault.
    static bool         IsDriveFault   (const DiagnosticRun & run, const DiskDiagnosis & diagnosis);
    static bool         IsQuickFault   (const DiagnosticRun & run, const DiskDiagnosis & diagnosis);
};
