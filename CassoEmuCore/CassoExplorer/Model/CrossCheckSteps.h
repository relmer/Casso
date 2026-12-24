#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestRuns.h"
#include "CassoLink/Diagnostics/CrossCheck.h"

class DriveTestPrompt;





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckSteps
//
//  The work of each step of the cross-check, on the link's thread, through
//  DriveTestRuns. A format is the track identity pattern over every track
//  with one pass, through the disk check and its confirmation, so the
//  cross-check adds no write path. A speed step is the timed speed
//  test, and a read step is the alignment test with its results area
//  decoded. A move step is the prompt to move the disk, and Cancel in it
//  ends the cross-check.
//
//  A step that ends with an Apple status of no disk or no drive ends the
//  cross-check, and the disk check's refusals do too. A move prompt with no
//  answer in time is Cancel.
//
////////////////////////////////////////////////////////////////////////////////

class CrossCheckSteps : public ICrossCheckSteps
{
public:
    CrossCheckSteps (CassoLinkHost & host, int driveA, int driveB, const std::wstring & labelA, const std::wstring & labelB,
                     DriveTestPrompt & prompt, DriveTestRuns::ReportFn report, DriveTestRuns::CanceledFn isCanceled, const KnownDisk & lastDisk = {});

    HRESULT  RunStep (size_t index, const CrossCheckStep & step, CrossCheckStepResult & outResult) override;

    //  The ID of the disk both drives format, or empty before the first
    //  format's disk check sets it.
    std::string  GetDiskId () const { return m_disk.GetText(); }

private:
    HRESULT  RunFormat (int drive, CrossCheckStepResult & outResult);
    HRESULT  RunSpeed  (int drive, CrossCheckStepResult & outResult);
    HRESULT  RunMove   (const CrossCheckStep & step, CrossCheckStepResult & outResult);
    HRESULT  RunRead   (int drive, CrossCheckStepResult & outResult);

    int  GetDrive (CrossCheckSide side) const { return (side == CrossCheckSide::A) ? m_driveA : m_driveB; }

    HRESULT  Judge (HRESULT hr, const CassoLinkStatus & status, DiskCheckOutcome outcome, CrossCheckStepResult & outResult) const;

    CassoLinkHost             & m_host;
    int                         m_driveA;
    int                         m_driveB;
    std::wstring                m_labelA;
    std::wstring                m_labelB;
    DriveTestPrompt           & m_prompt;
    DriveTestRuns::ReportFn     m_report;
    DriveTestRuns::CanceledFn   m_isCanceled;
    TestDiskId                  m_disk;
};
