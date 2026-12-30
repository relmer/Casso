#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveCheckHistory.h"
#include "CassoExplorer/Model/DriveHeaderModel.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAction
//
//  The commands of a drive's page. FullSuite is the primary button, with
//  QuickSuite beside it, before the single tests.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveAction : Byte
{
    FullSuite,
    QuickSuite,
    Speed,
    ReadWrite,
    CaptureTrack,
    Stepper,
    Alignment,
    ReadTest,
    RecoveryScan,
    SurfaceTest
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckTile
//
//
//  A check's newest result about the drive. statusText is the health and the
//  date. reasonText is what the graph doesn't have, and nextText is empty for
//  a good result. noteText is about the retest, which a result that isn't good
//  has. tipText has every finding, and is empty when they are all on the tile.
//  A check with no run has no history to open.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveCheckTile
{
    DriveCheck       check      = DriveCheck::Speed;
    std::wstring     name;
    DriveHealth      health     = DriveHealth::Untested;
    std::wstring     statusText;
    std::wstring     reasonText;
    std::wstring     nextText;
    std::wstring     noteText;
    std::wstring     tipText;
    DriveCheckGraph  graph;
    bool             hasHistory = false;
    bool             hasRetest  = false;
    bool             canRetest  = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveButtonGroup
//
//  The section of the drive's page that a button is in.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveButtonGroup
{
    DriveTests,
    DiskTests,
    Tools,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveActionButton
//
////////////////////////////////////////////////////////////////////////////////

struct DriveActionButton
{
    DriveAction       action    = DriveAction::Speed;
    std::wstring      label;
    bool              isEnabled = false;
    DriveButtonGroup  group     = DriveButtonGroup::DriveTests;
    bool              isErasing = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRunState
//
//  What a running test leaves a drive's page to start: every command when
//  Idle, none when Busy, which is a test on another drive of the computer or
//  a suite on any other, and the way back to the test when it is on this
//  drive. SurfaceHere is the surface test on this drive, and QuickHere the
//  quick suite.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveRunState : Byte
{
    Idle,
    Busy,
    SuiteHere,
    QuickHere,
    SurfaceHere,
    TestHere
};





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModel
//
//  A drive's page as data: its header, with the kind, where it is attached,
//  the date of its last test and whether it is verified, a tile for each
//  check, and the single-test commands. A 3.5-inch drive has no tests and no
//  commands. A command is enabled while the drive is detected on a connected
//  computer.
//
////////////////////////////////////////////////////////////////////////////////

class DrivePageModel
{
public:
    void  Set (const Drive                    & drive,
               const Computer                 * computer,
               bool                             isComputerConnected,
               const std::vector<DiagnosticRun> & runs,
               DriveRunState                    runState  = DriveRunState::Idle,
               const DiskDiagnosis            & diagnosis = DiskDiagnosis());

    //  The verdict on the drive from the runs on more than one disk, with the
    //  run to do next on a second line.
    void  SetDiagnosis (const DiagnosticCatalogData & catalog, const DiskDiagnosis & diagnosis);

    bool  IsValid   () const { return m_isValid; }
    bool  HasTests  () const { return m_hasTests; }
    bool  CanRun    () const { return m_canRun; }

    const std::string                     & GetDriveId       () const { return m_driveId; }
    const std::string                     & GetLabel         () const { return m_label; }
    const std::wstring                    & GetKindText      () const { return m_kindText; }
    const std::wstring                    & GetWhereText     () const { return m_whereText; }
    const std::wstring                    & GetLastTestedText() const { return m_lastTestedText; }
    const DriveHeaderModel                & GetHeader        () const { return m_header; }
    const std::vector<DriveCheckTile>     & GetTiles         () const { return m_tiles; }
    const std::vector<DriveActionButton>  & GetButtons       () const { return m_buttons; }

    std::wstring                GetVerifiedText () const;
    const DriveCheckHistory   & GetHistory      (DriveCheck check) const { return m_histories[(size_t) check]; }

    //  The state of each result that a verified drive has, one to a line;
    //  empty for a verified drive.
    const std::wstring  & GetRequirementText () const { return m_requirementText; }
    std::wstring          GetNoTestsText     () const { return kNoTestsText; }

    //  Empty for a drive with no verdict.
    const std::wstring  & GetDiagnosisText () const { return m_diagnosisText; }

    static std::wstring  GetSingleTestsHeadingText ();
    static std::wstring  GetDiskTestsHeadingText   ();
    static std::wstring  GetToolsHeadingText       ();

    //  The prompt before a check is run again: the disk it needs, and whether
    //  the test erases it.
    static std::wstring  GetRetestTitle (DriveCheck check);
    static std::wstring  GetRetestText  (DriveCheck check, const std::wstring & drive);
    static DriveAction   GetAction      (DriveCheck check);
    static bool          IsErasing      (DriveCheck check) { return check == DriveCheck::Stepper || check == DriveCheck::ReadWrite; }

    static bool          IsTestable   (DriveKind kind);
    static std::wstring  GetCheckName (DriveCheck check);

private:
    static constexpr size_t      kCheckCount          = 4;
    static constexpr DriveCheck  kChecks[kCheckCount] = { DriveCheck::Speed, DriveCheck::Stepper, DriveCheck::ReadWrite, DriveCheck::Alignment };
    static constexpr const wchar_t  * kNoTestsText = L"No tests are available for this drive yet.";
    static constexpr const wchar_t  * kErasesNote  = L"Erases the disk in the drive";

    void  BuildHeader          ();
    void  BuildTiles           ();
    void  BuildButtons         ();
    void  AddSuiteButtons      ();
    void  AddSingleTestButtons ();
    void  AddDiskTestButtons   ();

    DriveCheckTile  MakeTile (DriveCheck check) const;

    std::string                                 m_driveId;
    std::string                                 m_label;
    std::wstring                                m_kindText;
    std::wstring                                m_whereText;
    std::wstring                                m_lastTestedText;
    DriveHeaderModel                            m_header;
    std::vector<DriveCheckTile>                 m_tiles;
    std::vector<DriveActionButton>              m_buttons;
    std::array<DriveCheckHistory, kCheckCount>  m_histories;
    bool                                        m_isVerified      = false;
    std::wstring                                m_requirementText;
    std::wstring                                m_verifyHelpText;
    std::wstring                                m_diagnosisText;
    bool                                        m_isValid         = false;
    bool                                        m_hasTests        = false;
    bool                                        m_canRun          = false;
    DriveRunState                               m_runState        = DriveRunState::Idle;
};
