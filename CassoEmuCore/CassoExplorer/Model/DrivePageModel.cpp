#include "Pch.h"

#include "CassoExplorer/Model/DrivePageModel.h"
#include "CassoExplorer/Model/DriveVerification.h"
#include "CassoLink/Diagnostics/DiskDiagnosisText.h"
#include "CassoLink/Diagnostics/DriveAssignment.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::Set
//
////////////////////////////////////////////////////////////////////////////////

void DrivePageModel::Set (
    const Drive                      & drive,
    const Computer                   * computer,
    bool                               isComputerConnected,
    const std::vector<DiagnosticRun> & runs,
    DriveRunState                      runState,
    const DiskDiagnosis              & diagnosis)
{
    std::wstring             lastTest   = DriveTestTreeModel::GetLastTestText (runs);
    bool                     isAttached = computer != nullptr && !drive.computerId.empty();



    m_isValid      = true;
    m_driveId      = drive.id;
    m_label        = drive.label;
    m_kindText     = DriveTestTreeModel::GetKindName (drive.kind);
    m_lastTestedText = lastTest.empty() ? std::wstring (L"Never tested") : L"Last tested " + lastTest;
    m_hasTests     = IsTestable (drive.kind);
    m_canRun       = m_hasTests && isComputerConnected && drive.isDetected;
    m_runState     = runState;

    if (isAttached)
    {
        m_whereText = TextEncoding::Utf8ToWide (DriveAssignment::GetPositionLabel (drive.position) + " on " + computer->label);
    }
    else
    {
        m_whereText = L"Not attached";
    }

    for (DriveCheck check : kChecks)
    {
        m_histories[(size_t) check].Set (check, runs, diagnosis);
    }

    m_status         = DriveVerification::Evaluate (runs, diagnosis);
    m_isVerified     = m_status.IsVerified();
    m_verifyHelpText = DriveVerification::GetHelpText (m_status);

    m_requirementText.clear();
    m_driveVerdictText.clear();
    m_requestText.clear();
    m_evidenceText.clear();
    m_problems.clear();

    for (const std::wstring & line : DriveVerification::GetRequirementLines (m_status))
    {
        m_requirementText += (m_requirementText.empty() ? L"" : L"\n") + line;
    }

    for (DriveCheck check : kChecks)
    {
        if (m_hasTests && IsProblem (check))
        {
            m_problems.push_back (check);
        }
    }

    BuildHeader();
    BuildVerdict();
    BuildTiles();
    BuildButtons();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::SetDiagnosis
//
//  The verdict's heading and its next step are from the diagnosis when it has
//  them, so the tiles are built again without that step.
//
////////////////////////////////////////////////////////////////////////////////

void DrivePageModel::SetDiagnosis (const DiagnosticCatalogData & catalog, const DiskDiagnosis & diagnosis)
{
    const DiagnosisVerdict  verdict = diagnosis.GetDriveVerdict (m_driveId);



    m_driveVerdictText = TextEncoding::Utf8ToWide (DiskDiagnosisText::FormatDrive (verdict.verdict));
    m_requestText      = TextEncoding::Utf8ToWide (DiskDiagnosisText::FormatRequest (catalog, verdict));
    m_evidenceText     = (verdict.verdict == DiskVerdict::Bad) ? TextEncoding::Utf8ToWide (DiskDiagnosisText::FormatPassedElsewhere (diagnosis.CountPassedElsewhere (m_driveId))) : std::wstring();

    BuildVerdict();
    BuildTiles();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::IsProblem
//
////////////////////////////////////////////////////////////////////////////////

bool DrivePageModel::IsProblem (DriveCheck check) const
{
    DriveHealth  health = m_histories[(size_t) check].GetHealth();



    return health == DriveHealth::Warning || health == DriveHealth::Bad;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::GetProblemHeading
//
//  "Read/write test failed" or "Read/write test has a warning" for one check,
//  and the number of them for more.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DrivePageModel::GetProblemHeading() const
{
    bool  isBad = !m_problems.empty() && m_histories[(size_t) m_problems.front()].GetHealth() == DriveHealth::Bad;



    if (m_problems.size() == 1)
    {
        return GetCheckName (m_problems.front()) + (isBad ? L" test failed" : L" test has a warning");
    }

    return std::format (L"{} tests had problems", m_problems.size());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::BuildVerdict
//
//  The heading is the diagnosis of the drive when there is one, and the checks
//  that aren't good otherwise. The finding is the evidence that the drive is
//  bad, if it is, and each of those checks' results. The next step is the
//  diagnosis's, or the first of those checks'.
//
////////////////////////////////////////////////////////////////////////////////

void DrivePageModel::BuildVerdict()
{
    bool  hasResults = false;



    m_verdict = DriveVerdict();

    if (!m_hasTests)
    {
        return;
    }

    for (DriveCheck check : kChecks)
    {
        hasResults = hasResults || HasResult (check);
    }

    m_verdict.findingText = m_evidenceText;

    for (DriveCheck check : m_problems)
    {
        const DriveCheckRun  * run     = m_histories[(size_t) check].GetCurrent();
        std::wstring           summary = (run != nullptr) ? run->reason.summary : std::wstring();
        std::wstring           line    = (m_problems.size() == 1) ? summary : GetCheckName (check) + L": " + summary;

        m_verdict.health       = DriveTestTreeModel::GetWorstHealth ({ m_verdict.health, m_histories[(size_t) check].GetHealth() });
        m_verdict.findingText += (m_verdict.findingText.empty() ? L"" : L"\n") + line;

        if (m_verdict.adviceText.empty() && run != nullptr)
        {
            m_verdict.adviceText = run->reason.nextStep;
        }
    }

    if (!m_requestText.empty())
    {
        m_verdict.adviceText = m_requestText;
    }

    if (!m_driveVerdictText.empty())
    {
        m_verdict.heading = m_driveVerdictText.substr (0, m_driveVerdictText.find_last_not_of (L'.') + 1);
        m_verdict.health  = DriveHealth::Bad;
    }
    else if (!m_problems.empty())
    {
        m_verdict.heading = GetProblemHeading();
    }
    else
    {
        m_verdict.heading = m_isVerified ? L"Verified: this drive passed every test" : hasResults ? L"No problems found" : L"Not tested yet";
        m_verdict.health  = hasResults ? DriveHealth::Good : DriveHealth::Untested;
    }

    BuildVerifySteps();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::BuildVerifySteps
//
//  A step for the full suite and one for the alignment test or a cross-check,
//  with the state of each. The alignment step's button runs the alignment
//  test, which needs one drive.
//
////////////////////////////////////////////////////////////////////////////////

void DrivePageModel::BuildVerifySteps()
{
    std::vector<std::wstring>  lines       = DriveVerification::GetRequirementLines (m_status);
    bool                       isSuiteHere = m_runState == DriveRunState::SuiteHere;
    DriveVerifyStep            suite;
    DriveVerifyStep            reference;



    if (m_isVerified || lines.size() != 2)
    {
        return;
    }

    m_verdict.verifyText = std::wstring (L"To verify this drive, pass the full suite and either the alignment test or a cross-check.") +
                           (m_status.suite.IsPassed() ? L"" : L" The full suite ends with the alignment test.");

    suite.text      = lines[0];
    suite.action    = DriveAction::FullSuite;
    suite.isEnabled = isSuiteHere || CanStartSuite();

    reference.text      = lines[1];
    reference.action    = DriveAction::Alignment;
    reference.isEnabled = m_canRun && m_runState == DriveRunState::Idle;

    if (!m_status.suite.IsPassed())
    {
        suite.buttonText = isSuiteHere ? kRunningText : L"Run full suite";
        suite.isPrimary  = true;
    }

    if (!m_status.reference.IsPassed())
    {
        reference.buttonText = L"Run alignment test";
        reference.isPrimary  = !suite.isPrimary;
    }

    m_verdict.steps = { suite, reference };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::BuildHeader
//
//  The label, then the kind, where the drive is, and when it was last tested.
//  A drive with tests has a badge that indicates whether it is verified.
//
////////////////////////////////////////////////////////////////////////////////

void DrivePageModel::BuildHeader()
{
    m_header       = DriveHeaderModel();
    m_header.title = TextEncoding::Utf8ToWide (m_label);

    m_header.parts = { m_kindText, m_whereText, m_lastTestedText };

    if (m_hasTests)
    {
        m_header.badgeText = GetVerifiedText();
        m_header.badgeTip  = m_verifyHelpText;
        m_header.badgeKind = m_isVerified ? DriveBadgeKind::Success : DriveBadgeKind::Warning;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::BuildTiles
//
//
//  A tile for each check, none for a drive with no tests.
//
////////////////////////////////////////////////////////////////////////////////

void DrivePageModel::BuildTiles()
{
    m_tiles.clear();

    if (!m_hasTests)
    {
        return;
    }

    for (DriveCheck check : kChecks)
    {
        m_tiles.push_back (MakeTile (check));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::MakeTile
//
//
//  A result with no graph has the reason it isn't good. The next step of the
//  first check that isn't good is in the verdict, and so is the diagnosis's,
//  which is in place of every check's.
//
////////////////////////////////////////////////////////////////////////////////

DriveCheckTile DrivePageModel::MakeTile (DriveCheck check) const
{
    DriveCheckTile             tile;
    const DriveCheckHistory  & history     = m_histories[(size_t) check];
    const DriveCheckRun      * run         = history.GetCurrent();
    std::wstring               recent      = history.GetRecentText();
    bool                       isInVerdict = !m_requestText.empty() || (!m_problems.empty() && m_problems.front() == check);
    std::wstring               nextStep;



    tile.check      = check;
    tile.name       = GetCheckName (check);
    tile.health     = history.GetHealth();
    tile.statusText = DriveTestTreeModel::GetHealthText (tile.health);
    tile.hasHistory = !history.GetRuns().empty();
    tile.hasRetest  = tile.health == DriveHealth::Warning || tile.health == DriveHealth::Bad;
    tile.hasRun     = !tile.hasHistory;
    tile.canRetest  = (tile.hasRetest || tile.hasRun) && m_canRun && m_runState == DriveRunState::Idle;
    tile.noteText   = ((tile.hasRetest || tile.hasRun) && IsErasing (check)) ? kErasesNote : L"";
    tile.nextText   = recent;
    tile.reasonText = tile.hasRun ? GetNotRunText (check) : std::wstring();

    if (run != nullptr)
    {
        tile.statusText += L", " + DriveTestTreeModel::GetShortDate (DriveTestTreeModel::GetLocalTimestamp (run->timestamp));
        tile.graph       = run->graph;
        tile.reasonText  = (tile.graph.kind != DriveGraphKind::None) ? tile.graph.text : tile.hasRetest ? run->reason.summary : std::wstring();
        nextStep         = isInVerdict ? std::wstring() : run->reason.nextStep;
        tile.nextText   += (recent.empty() || nextStep.empty() ? L"" : L"\n") + nextStep;

        //  A tip is only for findings that aren't on the tile. A bar and the
        //  text under it have them all.
        tile.tipText     = (tile.graph.kind != DriveGraphKind::Bar && run->reason.details != tile.reasonText) ? run->reason.details : std::wstring();
    }

    return tile;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::GetAction
//
////////////////////////////////////////////////////////////////////////////////

DriveAction DrivePageModel::GetAction (DriveCheck check)
{
    DriveAction  action = DriveAction::Speed;



    switch (check)
    {
        case DriveCheck::Speed:     action = DriveAction::Speed;           break;
        case DriveCheck::Stepper:   action = DriveAction::Stepper;         break;
        case DriveCheck::ReadWrite: action = DriveAction::ReadWrite; break;
        case DriveCheck::Alignment: action = DriveAction::Alignment;       break;
    }

    return action;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::GetRetestTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DrivePageModel::GetRetestTitle (DriveCheck check)
{
    std::wstring  title;



    switch (check)
    {
        case DriveCheck::Speed:     title = L"Retest speed";             break;
        case DriveCheck::Stepper:   title = L"Retest stepper";           break;
        case DriveCheck::ReadWrite: title = L"Retest read/write"; break;
        case DriveCheck::Alignment: title = L"Retest alignment";         break;
    }

    return title;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::GetRunTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DrivePageModel::GetRunTitle (DriveCheck check)
{
    return GetCheckName (check) + L" test";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::GetNotRunText
//
//  The text of a tile with no result, with the disk a test that only reads
//  needs. A test that erases has the tile's note.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DrivePageModel::GetNotRunText (DriveCheck check)
{
    return (check == DriveCheck::Alignment) ? L"Not run yet. Use a commercial disk."
         : (check == DriveCheck::Speed)     ? L"Not run yet. Use any formatted disk."
                                            : L"Not run yet.";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::GetRetestText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DrivePageModel::GetRetestText (DriveCheck check, const std::wstring & drive)
{
    std::wstring  disk = (check == DriveCheck::Speed)     ? L"any formatted disk"
                       : (check == DriveCheck::Alignment) ? L"an original commercial disk"
                                                          : L"a scratch disk";



    return std::format (L"Put {} in the \"{}\" drive, then choose Start.\n\n{}", disk, drive, IsErasing (check) ? L"The test erases the disk." : L"The test only reads the disk.");
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::BuildButtons
//
//  The primary button for the full suite, the quick suite, the single tests, and
//  then the tests of a disk.
//
////////////////////////////////////////////////////////////////////////////////

void DrivePageModel::BuildButtons()
{
    m_buttons.clear();

    if (!m_hasTests)
    {
        return;
    }

    AddSuiteButtons();
    AddSingleTestButtons();
    AddDiskTestButtons();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::AddSuiteButtons
//
//  For a drive whose suite runs, the button opens the running suite.
//
////////////////////////////////////////////////////////////////////////////////

void DrivePageModel::AddSuiteButtons()
{
    bool                              canStart     = CanStartSuite();
    bool                              isFullHere   = m_runState == DriveRunState::SuiteHere;
    bool                              isQuickHere  = m_runState == DriveRunState::QuickHere;



    m_buttons.push_back (DriveActionButton { DriveAction::FullSuite,  isFullHere  ? kRunningText : L"Run full suite",  isFullHere  || canStart, DriveButtonGroup::DriveTests, true });
    m_buttons.push_back (DriveActionButton { DriveAction::QuickSuite, isQuickHere ? kRunningText : L"Run quick suite", isQuickHere || canStart, DriveButtonGroup::DriveTests, true });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::AddSingleTestButtons
//
////////////////////////////////////////////////////////////////////////////////

void DrivePageModel::AddSingleTestButtons()
{
    bool  isEnabled = CanStartTest();



    m_buttons.push_back (DriveActionButton { DriveAction::Speed,           L"Speed test",        isEnabled });
    m_buttons.push_back (DriveActionButton { DriveAction::ReadWrite,       L"Read/write test",   isEnabled, DriveButtonGroup::DriveTests, true });
    m_buttons.push_back (DriveActionButton { DriveAction::Stepper,         L"Stepper test",      isEnabled, DriveButtonGroup::DriveTests, true });
    m_buttons.push_back (DriveActionButton { DriveAction::Alignment,       L"Alignment test",    isEnabled });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::AddDiskTestButtons
//
////////////////////////////////////////////////////////////////////////////////

void DrivePageModel::AddDiskTestButtons()
{
    bool  isEnabled = CanStartTest();
    bool  isSurface = m_runState == DriveRunState::SurfaceHere || (m_canRun && m_runState == DriveRunState::Idle);



    m_buttons.push_back (DriveActionButton { DriveAction::ReadTest,     L"Read test",     isEnabled, DriveButtonGroup::DiskTests });
    m_buttons.push_back (DriveActionButton { DriveAction::RecoveryScan, L"Recovery scan", isEnabled, DriveButtonGroup::DiskTests });
    m_buttons.push_back (DriveActionButton { DriveAction::SurfaceTest,  L"Surface test",  isSurface, DriveButtonGroup::DiskTests, true });

    //  The capture is last, in a separate section: it examines one track
    //  and doesn't test the drive or the disk.
    m_buttons.push_back (DriveActionButton { DriveAction::CaptureTrack, L"Track capture", isEnabled, DriveButtonGroup::Tools });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::GetDiskTestsHeadingText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DrivePageModel::GetDiskTestsHeadingText()
{
    return L"Test the disk in this drive";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::GetToolsHeadingText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DrivePageModel::GetToolsHeadingText()
{
    return L"Other tools";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::GetSingleTestsHeadingText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DrivePageModel::GetSingleTestsHeadingText()
{
    return L"Test this drive";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::GetVerifiedText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DrivePageModel::GetVerifiedText() const
{
    return m_isVerified ? L"Verified" : L"Not verified";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::IsTestable
//
//  The 3.5-inch drives have no tests yet.
//
////////////////////////////////////////////////////////////////////////////////

bool DrivePageModel::IsTestable (DriveKind kind)
{
    return kind != DriveKind::Unidisk35 && kind != DriveKind::Apple35;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::GetCheckName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DrivePageModel::GetCheckName (DriveCheck check)
{
    std::wstring  name;



    switch (check)
    {
        case DriveCheck::Speed:     name = L"Speed";             break;
        case DriveCheck::Stepper:   name = L"Stepper";           break;
        case DriveCheck::ReadWrite: name = L"Read/write"; break;
        case DriveCheck::Alignment: name = L"Alignment";         break;
    }

    return name;
}





