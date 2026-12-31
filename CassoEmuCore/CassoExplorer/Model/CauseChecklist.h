#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoLink/Diagnostics/DiskDiagnosis.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CauseTopic
//
//  What a checklist finds out about: a drive, or a disk. A checklist for reads
//  uses read tests only, so it never erases a disk.
//
////////////////////////////////////////////////////////////////////////////////

enum class CauseSubject : Byte
{
    Drive,
    Disk
};


struct CauseTopic
{
    CauseSubject  subject    = CauseSubject::Drive;
    std::string   driveId;
    std::string   diskId;
    bool          isReadOnly = false;

    bool operator== (const CauseTopic &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CauseDrive
//
//  A drive that a step can use: detected, on a connected computer. canStart is
//  false while a test runs there.
//
////////////////////////////////////////////////////////////////////////////////

struct CauseDrive
{
    std::string  id;
    std::string  link;
    bool         canStart = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CauseStep
//
//  A run that counts toward the verdict, as Passed or Failed, or one to do. Next
//  is the one to do first. A step to do is for one disk, or for any other disk
//  when diskId is empty. One with no drive needs a drive that isn't connected.
//
////////////////////////////////////////////////////////////////////////////////

enum class CauseStepState : Byte
{
    Passed,
    Failed,
    Next,
    Later
};


struct CauseStep
{
    std::wstring    text;
    std::wstring    promptText;
    CauseStepState  state    = CauseStepState::Next;
    std::string     driveId;
    std::string     diskId;
    bool            canStart = false;

    bool  IsDone () const { return state == CauseStepState::Passed || state == CauseStepState::Failed; }
};





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklist
//
//  The steps that find out whether a drive or a disk is bad, from the saved
//  runs. A drive's checklist tests another disk in the drive first, and then a
//  disk that failed in another drive. A disk's checklist tests the disk in
//  another drive first, and without one, another disk in the same drive. The
//  verdicts are the ones that DiskDiagnosis has. A bad drive has the steps of
//  its repair.
//
////////////////////////////////////////////////////////////////////////////////

class CauseChecklist
{
public:
    static constexpr const wchar_t  * kOpenText    = L"Find the cause";
    static constexpr const wchar_t  * kRepairText  = L"Repair steps";
    static constexpr const wchar_t  * kStepsText   = L"Steps";
    static constexpr const wchar_t  * kStartText   = L"Start";
    static constexpr const wchar_t  * kConnectText = L"Connect the drive's computer to start a test.";
    static constexpr const wchar_t  * kBusyText    = L"A test is running.";

    void  Set (const CauseTopic & topic, const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs, const std::vector<CauseDrive> & drives);

    const CauseTopic              & GetTopic   () const { return m_topic; }
    const std::wstring            & GetHeading () const { return m_heading; }
    const std::wstring            & GetDetail  () const { return m_detail; }
    DriveHealth                     GetHealth  () const { return m_health; }
    const std::vector<CauseStep>  & GetSteps   () const { return m_steps; }

    //  The checklist to go on with when the other of the drive and the disk is
    //  the suspect, and the text of its button.
    const std::optional<CauseTopic>  & GetOther     () const { return m_other; }
    const std::wstring               & GetOtherText () const { return m_otherText; }

    //  True when a disk's checklist has nothing to find: the disk is bad, or it is
    //  fine and no drive is left to check.
    bool  IsSettled () const { return m_isSettled; }

    //  Why a step to do can't start: its drive isn't connected, or a test runs.
    //  Empty when each one can.
    std::wstring  GetBlockedText () const { return m_isDriveMissing ? kConnectText : m_isBusy ? kBusyText : L""; }

    //  The checklist for a saved run that failed: for its disk when `isDisk`
    //  is set, and otherwise for its drive. Empty for any other run.
    static std::optional<CauseTopic>  FindTopic (const DriveRunsByDrive & runs, const std::string & runId, bool isDisk);

    //  The checklist for a drive that a verdict or a request is about.
    static std::optional<CauseTopic>  FindDriveTopic (const DriveRunsByDrive & runs, const std::string & driveId);

    //  True when a disk's checklist has a test of the disk to go by.
    static bool  HasResults (const DriveRunsByDrive & runs, const CauseTopic & topic);

    //  The text of the button that opens a checklist: kRepairText for a bad
    //  drive, whose cause is known, and otherwise kOpenText.
    static const wchar_t  * GetOpenText (const DriveRunsByDrive & runs, const CauseTopic & topic);

private:
    using Results = std::vector<DiskRunResult>;

    //  A disk's failures in a drive with no later pass there. first and last are
    //  indexes of results.
    struct Streak
    {
        std::string  diskId;
        std::string  driveId;
        size_t       first = 0;
        size_t       last  = 0;
    };

    static std::vector<Streak>  ListStreaks (const Results & results);
    static DiskDiagnosis        Build       (const DriveRunsByDrive & runs, bool isReadOnly);

    void  SetDrive      ();
    void  SetDriveSteps (const std::vector<Streak> & failing, const DiagnosisVerdict & verdict);
    void  SetRepair     (const DiagnosisVerdict & verdict);
    void  SetDisk       ();
    void  SetDiskSteps  (const Streak & newest, const DiagnosisVerdict & verdict);
    void  SetVerdict    (const std::wstring & heading, DriveHealth health, const std::wstring & detail = {});
    void  SetOther      (CauseSubject subject, const std::string & driveId, const std::string & diskId);

    void  AddResults   (size_t first, const std::function<bool (const DiskRunResult &)> & isCounted);
    void  AddKnownDisk (const std::string & diskId, const std::string & driveId, bool isAgain);
    void  AddAnyDisk   (const std::string & driveId, bool isOther, bool isCleaned);
    void  AddElsewhere (const std::string & diskId, const std::string & driveId);
    void  AddStep      (CauseStep step);

    const CauseDrive  * FindDrive      (const std::string & driveId) const;
    const CauseDrive  * FindOtherDrive (const std::string & driveId, const std::string & diskId) const;

    std::wstring  GetDisk         (const std::string & diskId) const;
    std::wstring  GetDrive        (const std::string & driveId) const;
    std::wstring  GetTestText     (const std::wstring & what, const std::string & driveId) const;
    std::wstring  GetPromptText   (const std::wstring & what, const std::string & driveId) const;
    bool          IsPassElsewhere (const Streak & streak, std::string * outDriveId = nullptr) const;

    static std::wstring  Join (const std::vector<std::wstring> & items);

    CauseTopic                       m_topic;
    const DiagnosticCatalogData    * m_catalog        = nullptr;
    const std::vector<CauseDrive>  * m_drives         = nullptr;
    DiskDiagnosis                    m_diagnosis;
    std::wstring                     m_heading;
    std::wstring                     m_detail;
    DriveHealth                      m_health         = DriveHealth::Untested;
    std::vector<CauseStep>           m_steps;
    std::optional<CauseTopic>        m_other;
    std::wstring                     m_otherText;
    bool                             m_isDriveMissing = false;
    bool                             m_isBusy         = false;
    bool                             m_isSettled      = false;
};
