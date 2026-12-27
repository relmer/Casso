#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiagnosticCatalogModel.h"
#include "CassoLink/Diagnostics/DiskDiagnosis.h"

enum class DriveHealth : Byte;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerificationStatus
//
//  What a drive's saved runs contain. hasSuitePass is a full suite whose
//  results are all good, with no later suite that failed, no later surface test
//  that found a drive fault, and no later failure on the reference disk. hasReferencePass is
//  an alignment test or a cross-check that was good and that no later one
//  of either failed. A drive is verified with both.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveVerificationStatus
{
    bool  hasSuitePass     = false;
    bool  hasReferencePass = false;

    bool  IsVerified() const { return hasSuitePass && hasReferencePass; }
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
    static constexpr const wchar_t  * kTreeMarkText     = L" (verified)";
    static constexpr const wchar_t  * kNeedsSuiteText   = L"Needs a full suite pass";
    static constexpr const wchar_t  * kNeedsReferenceText = L"Needs an alignment test or a cross-check";

    //  A suite with no failure except on a disk that is likely bad or bad is
    //  no result, so it is neither a pass nor a failure of the drive.
    static DriveVerificationStatus  Evaluate   (const std::vector<DiagnosticRun> & runs, const DiskDiagnosis & diagnosis = DiskDiagnosis());
    static bool                     IsVerified (const std::vector<DiagnosticRun> & runs, const DiskDiagnosis & diagnosis = DiskDiagnosis());

    //  The mean speed of the newest speed result in the target range, from a
    //  run that found no fault in the drive, or 0 for none.
    static double  GetLastGoodRpm (const std::vector<DiagnosticRun> & runs);

    //  One line for each missing result; empty when none is missing.
    static std::wstring  GetMissingText (const DriveVerificationStatus & status);

private:
    static DriveHealth  GetSuiteHealth (const DiagnosticRun & run, const DiskDiagnosis & diagnosis);

    //  A surface test that found a drive fault, and a format and verify that
    //  failed on the reference disk, when the disk isn't at fault.
    static bool         IsDriveFault   (const DiagnosticRun & run, const DiskDiagnosis & diagnosis);
    static bool         IsQuickFault   (const DiagnosticRun & run, const DiskDiagnosis & diagnosis);
};
