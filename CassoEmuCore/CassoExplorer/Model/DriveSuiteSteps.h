#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestRuns.h"
#include "CassoLink/Diagnostics/DriveSuite.h"

class DriveSpeedFeed;
class DriveTestPrompt;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSteps
//
//  The work of each step of the full suite, on the link's thread, through
//  DriveTestRuns, which the drive test page's single tests call too. Each
//  step has a feed, indexed as the suite's plan is, that the step adds to
//  and ends. The suite has one disk ID, which the first step writes to the
//  disk so each writing step after it goes straight to the Apple. The
//  disk check and its confirmation are in the first step, and the stepper
//  test's first stage runs as a disk the suite has already confirmed.
//
//  A step's state for a stepper test or a verify is the health of the results
//  area the Apple sends: good is Passed, a warning is Warning, and bad is
//  Failed. The Leave step is Passed only when every sector of every track
//  passed, and otherwise Failed. A step that ends with an Apple status of no
//  disk or no drive ends the suite, and the disk check's refusals do too.
//
////////////////////////////////////////////////////////////////////////////////

class DriveSuiteSteps : public IDriveSuiteSteps
{
public:
    using FeedList = std::vector<std::shared_ptr<DriveSpeedFeed>>;

    DriveSuiteSteps (CassoLinkHost & host, int drive, const DriveSuiteSettings & settings, DriveTestPrompt & prompt, FeedList feeds,
                     DriveTestRuns::ReportFn report, DriveTestRuns::CanceledFn isCanceled, const KnownDisk & lastDisk = {});

    HRESULT  RunStep (size_t index, const DriveSuiteStep & step, DriveSuiteStepResult & outResult) override;

    //  A finished step in the Apple's history: its result, then the step in a
    //  few words.
    static const char *  GetAppleTitle   (DriveSuiteKind kind);
    static std::string   GetAppleLogText (const DriveSuiteStep & step, const DriveSuiteStepResult & result);

    //  The ID of the suite's disk, or empty before the disk check sets it.
    std::string  GetDiskId () const { return m_disk.GetText(); }

private:
    HRESULT  RunCheckAndFormat (DriveSpeedFeed & feed, DriveSuiteStepResult & outResult);
    HRESULT  RunSpeed          (DriveSpeedFeed & feed, DriveSuiteStepResult & outResult);
    HRESULT  RunStepper        (DriveSpeedFeed & feed, DriveSuiteStepResult & outResult);
    HRESULT  RunVerify         (const DriveSuiteStep & step, DriveSpeedFeed & feed, DriveSuiteStepResult & outResult);
    HRESULT  RunLeave          (DriveSpeedFeed & feed, DriveSuiteStepResult & outResult);
    HRESULT  Judge             (HRESULT hr, const DriveTestRuns::Ending & ending, DriveSuiteStepResult & outResult) const;
    void     LogOnApple        (const DriveSuiteStep & step, const DriveSuiteStepResult & result);
    void     SetHealthState    (Byte testId, const std::vector<Byte> & area, DriveSuiteStepResult & ioResult) const;

    CassoLinkHost                  & m_host;
    int                              m_drive;
    DriveSuiteSettings               m_settings;
    DriveTestPrompt                & m_prompt;
    FeedList                         m_feeds;
    DriveTestRuns::ReportFn          m_report;
    DriveTestRuns::CanceledFn        m_isCanceled;
    TestDiskId                       m_disk;
};
