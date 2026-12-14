#include "Pch.h"

#include "CassoExplorer/Model/DrivePageModel.h"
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
    const std::vector<DiagnosticRun> & runs)
{
    std::wstring  lastTest   = DriveTestTreeModel::GetLastTestText (runs);
    bool          isAttached = computer != nullptr && !drive.computerId.empty();



    m_isValid      = true;
    m_driveId      = drive.id;
    m_label        = drive.label;
    m_kindText     = DriveTestTreeModel::GetKindName (drive.kind);
    m_lastTestText = lastTest.empty() ? std::wstring (L"Never") : lastTest;
    m_hasTests     = IsTestable (drive.kind);
    m_canRun       = m_hasTests && isComputerConnected && drive.isDetected;

    if (isAttached)
    {
        m_whereText = TextEncoding::Utf8ToWide (computer->label + ", " + DriveAssignment::GetPositionLabel (drive.position));
    }
    else
    {
        m_whereText = L"Not attached";
    }

    BuildTiles();
    BuildButtons();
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
        tile.healthText = DriveTestTreeModel::GetHealthText (tile.health);

        m_tiles.push_back (std::move (tile));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel::BuildButtons
//
//  The full suite is listed and never enabled yet.
//
////////////////////////////////////////////////////////////////////////////////

void DrivePageModel::BuildButtons()
{
    m_buttons.clear();

    if (!m_hasTests)
    {
        return;
    }

    m_buttons.push_back (DriveActionButton { DriveAction::FullSuite,       L"Full suite",        false });
    m_buttons.push_back (DriveActionButton { DriveAction::Speed,           L"Speed",             m_canRun });
    m_buttons.push_back (DriveActionButton { DriveAction::FormatAndVerify, L"Format and verify", m_canRun });
    m_buttons.push_back (DriveActionButton { DriveAction::CaptureTrack,    L"Capture a track",   m_canRun });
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





