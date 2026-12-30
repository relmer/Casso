#pragma once

#include "Pch.h"

struct AlignFinding;

class DiagnosticReport;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckReason
//
//
//  Why a check's result has its health. summary is a sentence for a tile,
//  details has every finding, one to a line, and nextStep is what to do about a
//  result that isn't good, and is empty for a good one. A speed's details are
//  the recommended range and how far the speed is from its midpoint.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveCheckReason
{
    std::wstring  summary;
    std::wstring  details;
    std::wstring  nextStep;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckReasons
//
//
//  The reason for a saved result of a speed, stepper, format and verify, or
//  alignment test. A report with no result has an empty reason.
//
////////////////////////////////////////////////////////////////////////////////

class DriveCheckReasons
{
public:
    static constexpr const wchar_t  * kOtherDisk  = L"Run this test on another disk, to see whether the disk is the cause.";
    static constexpr const wchar_t  * kOtherDrive = L"Run this test on the same disk in another drive, to see whether the disk is the cause.";
    static constexpr const wchar_t  * kRails      = L"Clean the rails that the head moves on, then run this test again.";

    static DriveCheckReason  Get (const DiagnosticReport & report);

private:
    static constexpr double  kPercent = 100.0;

    static HRESULT  GetSpeed     (const DiagnosticReport & report, DriveCheckReason & outReason);
    static HRESULT  GetStepper   (const DiagnosticReport & report, DriveCheckReason & outReason);
    static HRESULT  GetVerify    (const DiagnosticReport & report, DriveCheckReason & outReason);
    static HRESULT  GetAlignment (const DiagnosticReport & report, DriveCheckReason & outReason);

    static std::wstring  GetSpeedDetails (double rpm);
    static std::wstring  GetFindingText  (const AlignFinding & finding);
    static std::wstring  JoinLines       (const std::vector<std::wstring> & lines);
};
