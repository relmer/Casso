#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveHeaderModel.h"
#include "CassoExplorer/Model/DriveSuiteRun.h"
#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/ReadTestData.h"
#include "CassoLink/Diagnostics/RecoveryScanVerdict.h"
#include "CassoLink/Diagnostics/StepperTest.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RunSectionKind
//
////////////////////////////////////////////////////////////////////////////////

enum class RunSectionKind : Byte
{
    Speed,
    Verify,
    Capture,
    Stepper,
    Alignment,
    CrossCheck,
    ReadTest,
    RecoveryScan,
    Surface,
    Other
};





////////////////////////////////////////////////////////////////////////////////
//
//  RunSection
//
//  One test's part of a saved run's page, as the live test page has it. The
//  speed section has the readings and the text of their average, lowest, and
//  highest. The verify section has the sectors, the second half's when the
//  run has one, the options, the sectors passed with the findings, and the
//  failing sectors. The capture section has its summary. The
//  stepper section has the reads, the tracks and positions tested, and the
//  findings. The alignment section has the reads, and a line for each
//  finding with its level. The cross-check section has the outcome in its
//  summary, the speeds in rpmText, and the findings of each read in
//  failuresText. The read test section and the recovery scan section have the
//  test's data. The surface test section has the verdict in its summary, and the
//  tracks with bad sectors in failuresText. A suite's result section has its
//  steps. A section has a health when the test judges one. outcomeText is
//  empty for a test that completed, and otherwise is the way it ended.
//
////////////////////////////////////////////////////////////////////////////////

struct RunSection
{
    RunSectionKind              kind       = RunSectionKind::Other;
    std::wstring                heading;
    bool                        hasHealth  = false;
    DriveHealth                 health     = DriveHealth::Untested;
    std::wstring                healthText;
    std::wstring                outcomeText;
    bool                        isFailure  = false;

    std::vector<SpeedReading>   readings;
    SpeedRange                  range;
    double                      meanRpm    = 0.0;
    std::wstring                rpmText;
    std::wstring                summaryText;

    std::vector<VerifySector>   sectors;
    std::vector<VerifySector>   secondHalf;
    bool                        hasSecondHalf = false;
    std::wstring                optionsText;
    std::wstring                failuresText;

    StepperRun                  stepper;

    AlignmentRun                        alignment;
    DriveTestPageModel::AlignmentLines  alignmentLines;
    ReadTestData                        readTest;
    RecoveryScanData                    recovery;

    std::vector<DriveSuiteRun::StepView>  steps;
};





////////////////////////////////////////////////////////////////////////////////
//
//  RunPageModel
//
//  A saved run's page as data: a header with the test and date as its title
//  and one line of the drive, the computer, and the result, then a section
//  for each test the run has, filled from the saved results. The header's
//  link goes to the run's drive.
//
////////////////////////////////////////////////////////////////////////////////

class RunPageModel
{
public:
    static constexpr const wchar_t  * kGoToDriveText = L"Go to drive";
    static constexpr const wchar_t  * kMissingText   = L"This run is no longer saved.";

    //  The run's page. `drive` and `computer` are the catalog's entries for
    //  the run, or null for one it no longer has, and `referenceDisk` the
    //  label of the reference disk, or empty for none.
    void  Set (const DiagnosticRun & run, const Drive * drive, const Computer * computer, const std::wstring & referenceDisk = {});

    //  A page for a run that is not saved.
    void  SetMissing ();

    bool  IsValid () const { return m_isValid; }

    const DriveHeaderModel          & GetHeader   () const { return m_header; }
    const std::vector<RunSection>   & GetSections () const { return m_sections; }
    DriveHealth                       GetHealth   () const { return m_health; }

    //  "Speed test, 2026-12-13 10:20": what ran and when.
    static std::wstring  GetTitleText (const DiagnosticRun & run);

    static RunSection  MakeSection (const DiagnosticReport & report, const std::wstring & referenceDisk = {});

private:
    static void  FillSpeed     (const DiagnosticReport & report, RunSection & section);
    static void  FillVerify    (const DiagnosticReport & report, RunSection & section);
    static void  FillCapture   (const DiagnosticReport & report, RunSection & section);
    static void  FillStepper   (const DiagnosticReport & report, RunSection & section);
    static void  FillAlignment (const DiagnosticReport & report, RunSection & section);
    static void  FillCrossCheck(const DiagnosticReport & report, RunSection & section);
    static void  FillReadTest  (const DiagnosticReport & report, RunSection & section);
    static void  FillRecovery  (const DiagnosticReport & report, RunSection & section);
    static void  FillSurface   (const DiagnosticReport & report, const std::wstring & referenceDisk, RunSection & section);
    static void  FillOutcome   (const DiagnosticReport & report, RunSection & section);
    static void  FillSuiteText (const wchar_t * heading, const DiagnosticReport & report, RunSection & section);

    DriveHeaderModel         m_header;
    std::vector<RunSection>  m_sections;
    DriveHealth              m_health  = DriveHealth::Untested;
    bool                     m_isValid = false;
};
