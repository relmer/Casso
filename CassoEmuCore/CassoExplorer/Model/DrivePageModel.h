#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestTreeModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheck
//
//  The checks a drive's health is made of, in the order the page lists them.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveCheck : Byte
{
    Speed,
    Stepper,
    FormatAndVerify,
    Alignment
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAction
//
//  The commands of a drive's page.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveAction : Byte
{
    FullSuite,
    Speed,
    FormatAndVerify,
    CaptureTrack
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckTile
//
////////////////////////////////////////////////////////////////////////////////

struct DriveCheckTile
{
    DriveCheck    check  = DriveCheck::Speed;
    std::wstring  name;
    DriveHealth   health = DriveHealth::Untested;
    std::wstring  healthText;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveActionButton
//
////////////////////////////////////////////////////////////////////////////////

struct DriveActionButton
{
    DriveAction   action    = DriveAction::Speed;
    std::wstring  label;
    bool          isEnabled = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel
//
//  A drive's page as data: its label, kind, where it is attached, the date
//  of its last test, a tile for each check, whether it is verified, and the
//  commands. A 3.5-inch drive has no tests and no commands. A command is
//  enabled while the drive is detected on a connected computer, and the full
//  suite is not enabled yet.
//
////////////////////////////////////////////////////////////////////////////////

class DrivePageModel
{
public:
    void  Set (const Drive                    & drive,
               const Computer                 * computer,
               bool                             isComputerConnected,
               const std::vector<DiagnosticRun> & runs);

    //  The health of a check, which every check lacks until a test reports it.
    void  SetCheckHealth (DriveCheck check, DriveHealth health);
    void  SetVerified    (bool isVerified) { m_isVerified = isVerified; }

    bool  IsValid   () const { return m_isValid; }
    bool  HasTests  () const { return m_hasTests; }
    bool  CanRun    () const { return m_canRun; }

    const std::string                     & GetDriveId       () const { return m_driveId; }
    const std::string                     & GetLabel         () const { return m_label; }
    const std::wstring                    & GetKindText      () const { return m_kindText; }
    const std::wstring                    & GetWhereText     () const { return m_whereText; }
    const std::wstring                    & GetLastTestText  () const { return m_lastTestText; }
    const std::vector<DriveCheckTile>     & GetTiles         () const { return m_tiles; }
    const std::vector<DriveActionButton>  & GetButtons       () const { return m_buttons; }

    std::wstring  GetVerifiedText () const;
    std::wstring  GetNoTestsText  () const { return kNoTestsText; }

    static bool          IsTestable   (DriveKind kind);
    static std::wstring  GetCheckName (DriveCheck check);

private:
    static constexpr const wchar_t  * kNoTestsText = L"No tests are available for this drive yet.";

    void  BuildTiles   ();
    void  BuildButtons ();

    std::string                    m_driveId;
    std::string                    m_label;
    std::wstring                   m_kindText;
    std::wstring                   m_whereText;
    std::wstring                   m_lastTestText;
    std::vector<DriveCheckTile>    m_tiles;
    std::vector<DriveActionButton> m_buttons;
    std::array<DriveHealth, 4>     m_health      = {};
    bool                           m_isVerified  = false;
    bool                           m_isValid     = false;
    bool                           m_hasTests    = false;
    bool                           m_canRun      = false;
};
