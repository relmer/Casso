#include "Pch.h"

#include "CassoExplorer/Model/DrivePageModel.h"
#include "CassoExplorer/Model/DriveVerification.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/DiskDiagnosisText.h"
#include "CassoLink/Diagnostics/DriveAssignment.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/StepperTest.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"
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
    std::wstring  lastTest   = DriveTestTreeModel::GetLastTestText (runs);
    bool          isAttached = computer != nullptr && !drive.computerId.empty();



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

    m_health[(size_t) DriveCheck::Speed]           = DriveTestTreeModel::GetLatestTestHealth (DriveSpeedTest::kTestId,  runs, diagnosis);
    m_health[(size_t) DriveCheck::FormatAndVerify] = DriveTestTreeModel::GetLatestTestHealth (TrackVerifyTest::kTestId, runs, diagnosis);
    m_health[(size_t) DriveCheck::Stepper]         = DriveTestTreeModel::GetLatestTestHealth (StepperTest::kTestId,     runs, diagnosis);
    m_health[(size_t) DriveCheck::Alignment]       = DriveTestTreeModel::GetLatestTestHealth (AlignmentTest::kTestId,   runs, diagnosis);

    m_isVerified  = DriveVerification::IsVerified (runs, diagnosis);
    m_missingText = DriveVerification::GetMissingText (DriveVerification::Evaluate (runs, diagnosis));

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
//  DrivePageModel::SetVerified
//
////////////////////////////////////////////////////////////////////////////////

void DrivePageModel::SetVerified (bool isVerified)
{
    m_isVerified = isVerified;

    BuildHeader();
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
        m_header.badgeKind = m_isVerified ? DriveBadgeKind::Success : DriveBadgeKind::Warning;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::SetCheckHealth
//
////////////////////////////////////////////////////////////////////////////////

void DrivePageModel::SetCheckHealth (DriveCheck check, DriveHealth health)
{
    m_health[(size_t) check] = health;

    BuildTiles();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::BuildTiles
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

    for (DriveCheck check : { DriveCheck::Speed, DriveCheck::Stepper, DriveCheck::FormatAndVerify, DriveCheck::Alignment })
    {
        DriveCheckTile  tile;



        tile.check      = check;
        tile.name       = GetCheckName (check);
        tile.health     = m_health[(size_t) check];
        tile.detailText = GetTileDetailText (tile.health);

        m_tiles.push_back (std::move (tile));
    }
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



    m_buttons.push_back (DriveActionButton { DriveAction::FullSuite,  isFullHere  ? kRunningText : L"Run full suite",  isFullHere  || canStart });
    m_buttons.push_back (DriveActionButton { DriveAction::QuickSuite, isQuickHere ? kRunningText : L"Run quick suite", isQuickHere || canStart });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::AddSingleTestButtons
//
////////////////////////////////////////////////////////////////////////////////

void DrivePageModel::AddSingleTestButtons()
{
    bool  isEnabled = m_canRun && (m_runState == DriveRunState::Idle || m_runState == DriveRunState::TestHere);



    m_buttons.push_back (DriveActionButton { DriveAction::Speed,           L"Speed",             isEnabled });
    m_buttons.push_back (DriveActionButton { DriveAction::FormatAndVerify, L"Format and verify", isEnabled });
    m_buttons.push_back (DriveActionButton { DriveAction::Stepper,         L"Stepper test",      isEnabled });
    m_buttons.push_back (DriveActionButton { DriveAction::Alignment,       L"Alignment test",    isEnabled });
    m_buttons.push_back (DriveActionButton { DriveAction::CaptureTrack,    L"Capture a track",   isEnabled });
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



    m_buttons.push_back (DriveActionButton { DriveAction::ReadTest,     L"Read test",     isEnabled, true });
    m_buttons.push_back (DriveActionButton { DriveAction::RecoveryScan, L"Recovery scan", isEnabled, true });
    m_buttons.push_back (DriveActionButton { DriveAction::SurfaceTest,  L"Surface test",  isSurface, true });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::GetDiskTestsHeadingText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DrivePageModel::GetDiskTestsHeadingText()
{
    return L"Test a disk";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::GetSingleTestsHeadingText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DrivePageModel::GetSingleTestsHeadingText()
{
    return L"Single tests";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::GetTileDetailText
//
//  The result in a few words. A check that has been run adds the date of the
//  run here.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DrivePageModel::GetTileDetailText (DriveHealth health)
{
    return DriveTestTreeModel::GetHealthText (health);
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
        case DriveCheck::Speed:           name = L"Speed";             break;
        case DriveCheck::Stepper:         name = L"Stepper";           break;
        case DriveCheck::FormatAndVerify: name = L"Format and verify"; break;
        case DriveCheck::Alignment:       name = L"Alignment";         break;
    }

    return name;
}





