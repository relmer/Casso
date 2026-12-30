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
    DriveVerificationStatus  status;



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

    status           = DriveVerification::Evaluate (runs, diagnosis);
    m_isVerified     = status.IsVerified();
    m_verifyHelpText = DriveVerification::GetHelpText (status);

    m_requirementText.clear();

    for (const std::wstring & line : DriveVerification::GetRequirementLines (status))
    {
        m_requirementText += (m_requirementText.empty() ? L"" : L"\n") + line;
    }

    BuildHeader();
    BuildTiles();
    BuildButtons();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::SetDiagnosis
//
////////////////////////////////////////////////////////////////////////////////

void DrivePageModel::SetDiagnosis (const DiagnosticCatalogData & catalog, const DiskDiagnosis & diagnosis)
{
    const DiagnosisVerdict  verdict = diagnosis.GetDriveVerdict (m_driveId);
    std::string             text    = (verdict.verdict == DiskVerdict::Undetermined) ? DiskDiagnosisText::kUndeterminedText : DiskDiagnosisText::FormatDrive (verdict.verdict);
    std::string             request = DiskDiagnosisText::FormatRequest (catalog, verdict);



    m_diagnosisText = TextEncoding::Utf8ToWide (text.empty() || request.empty() ? text : text + "\n" + request);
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
//  A result with no graph has the reason it isn't good.
//
////////////////////////////////////////////////////////////////////////////////

DriveCheckTile DrivePageModel::MakeTile (DriveCheck check) const
{
    DriveCheckTile             tile;
    const DriveCheckHistory  & history = m_histories[(size_t) check];
    const DriveCheckRun      * run     = history.GetCurrent();
    std::wstring               recent  = history.GetRecentText();



    tile.check      = check;
    tile.name       = GetCheckName (check);
    tile.health     = history.GetHealth();
    tile.statusText = DriveTestTreeModel::GetHealthText (tile.health);
    tile.hasHistory = !history.GetRuns().empty();
    tile.hasRetest  = tile.health == DriveHealth::Warning || tile.health == DriveHealth::Bad;
    tile.canRetest  = tile.hasRetest && m_canRun && m_runState == DriveRunState::Idle;
    tile.noteText   = (tile.hasRetest && IsErasing (check)) ? kErasesNote : L"";
    tile.nextText   = recent;

    if (run != nullptr)
    {
        tile.statusText += L", " + DriveTestTreeModel::GetShortDate (DriveTestTreeModel::GetLocalTimestamp (run->timestamp));
        tile.graph       = run->graph;
        tile.reasonText  = (tile.graph.kind != DriveGraphKind::None) ? tile.graph.text : tile.hasRetest ? run->reason.summary : std::wstring();
        tile.nextText   += (recent.empty() || run->reason.nextStep.empty() ? L"" : L"\n") + run->reason.nextStep;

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
    static constexpr const wchar_t  * kRunningText = L"Show running suite";
    bool                              canStart     = m_canRun && m_runState == DriveRunState::Idle;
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
    bool  isEnabled = m_canRun && (m_runState == DriveRunState::Idle || m_runState == DriveRunState::TestHere);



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
    bool  isEnabled = m_canRun && (m_runState == DriveRunState::Idle || m_runState == DriveRunState::TestHere);
    bool  isSurface = m_runState == DriveRunState::SurfaceHere || (m_canRun && m_runState == DriveRunState::Idle);



    m_buttons.push_back (DriveActionButton { DriveAction::ReadTest,     L"Read test",     isEnabled, DriveButtonGroup::DiskTests });
    m_buttons.push_back (DriveActionButton { DriveAction::RecoveryScan, L"Recovery scan", isEnabled, DriveButtonGroup::DiskTests });
    m_buttons.push_back (DriveActionButton { DriveAction::SurfaceTest,  L"Surface test",  isSurface, DriveButtonGroup::DiskTests, true });

    //  The capture is last, in a separate section: it examines one track
    //  and doesn't test the drive or the disk.
    m_buttons.push_back (DriveActionButton { DriveAction::CaptureTrack, L"Capture a track", isEnabled, DriveButtonGroup::Tools });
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





