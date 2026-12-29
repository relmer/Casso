#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveSpeedFeed.h"
#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoExplorer/Model/DriveTestRuns.h"
#include "CassoExplorer/Model/TestClock.h"
#include "CassoLink/Diagnostics/DiagnosticCatalogModel.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "CassoLink/Diagnostics/ReadTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestRun
//
//  A read test's state for one drive, on the window's thread. The test runs on
//  the link's thread (GetWork), and the shared part has the ReadTest and the
//  disk's ID.
//
//  A test can be of a disk that another drive has read (SetCompared). The saved
//  run then has the id of that drive's run and the drive's label.
//
////////////////////////////////////////////////////////////////////////////////

class ReadTestRun
{
public:
    enum class State { Setup, Running, Ended };

    using WorkFn = std::function<HRESULT (CassoLinkHost & host, const DriveTestRuns::ReportFn & report, const DriveTestRuns::CanceledFn & isCanceled)>;

    struct Drive
    {
        int              number     = 1;
        Byte             slot       = 0;
        DriveController  controller = DriveController::DiskII;
        std::wstring     label;
    };

    void   SetDrive    (const Drive & drive)                                       { m_drive = drive; }
    void   SetCompared (const std::string & runId, const std::string & driveLabel) { m_comparedRunId = runId; m_comparedLabel = driveLabel; }

    State          GetState () const { return m_state; }
    const Drive  & GetDrive () const { return m_drive; }
    bool           CanStart () const { return m_state != State::Running; }
    bool           CanStop  () const { return m_state == State::Running && !m_shared->isCanceled; }

    //  Start builds the shared part; GetWork is the test for the link's
    //  thread. RequestStop is the user's Stop; the page also cancels the
    //  session.
    void    Start       ();
    WorkFn  GetWork     () const;
    void    RequestStop ();
    void    Reset       ();

    //  Back to Setup from a test that the link didn't take.
    void    Abandon     ();

    //  The test on the calling thread with the link given, for a caller that
    //  has no CassoLinkHost.
    HRESULT  RunTest (IDiskRecoveryLink & link);

    //  Returns true once, when the test has ended.
    bool  Refresh ();

    //  The time since the start, or how long the test took.
    std::wstring  GetTimeText () const { return m_clock.GetText(); }

    ReadTestData      GetData     () const;
    ReadTestProgress  GetProgress () const { return m_shared != nullptr ? m_shared->test.GetProgress() : ReadTestProgress(); }

    //  The text of the page while the test runs.
    static std::wstring  GetTrackText  (const ReadTestProgress & progress);
    static std::wstring  GetCountText  (const ReadTestData & data, const ReadTestProgress & progress);
    static std::wstring  GetErrorsText (const ReadTestData & data);

    bool     CanSave    () const { return m_state == State::Ended && m_shared->test.CanSave(); }
    HRESULT  BuildImage (DiskFormat format, std::vector<Byte> & outImage, std::vector<size_t> & outMissing) const;

    //  The saved run of an ended test.
    HRESULT  BuildRun (const std::string & timestamp, DiagnosticRun & outRun) const;

private:
    struct Shared
    {
        ReadTest           test;
        DriveSpeedFeed     disk;   // the ID of the disk
        std::atomic<bool>  isCanceled { false };
        std::atomic<bool>  isDone     { false };
    };

    Drive                    m_drive;
    std::string              m_comparedRunId;
    std::string              m_comparedLabel;
    std::shared_ptr<Shared>  m_shared;
    TestClock                m_clock;
    State                    m_state = State::Setup;
};

