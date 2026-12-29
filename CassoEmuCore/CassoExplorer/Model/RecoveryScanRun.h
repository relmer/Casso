#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveSpeedFeed.h"
#include "CassoExplorer/Model/ReadTestRun.h"
#include "CassoExplorer/Model/TestClock.h"
#include "CassoLink/Diagnostics/RecoveryScanVerdict.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanRun
//
//  A recovery scan's state for one drive, on the window's thread. The scan runs
//  on the link's thread (GetWork), and the shared part has the DiskRecoveryScan,
//  its progress, and the disk's ID.
//
////////////////////////////////////////////////////////////////////////////////

class RecoveryScanRun
{
public:
    using State  = ReadTestRun::State;
    using WorkFn = ReadTestRun::WorkFn;
    using Drive  = ReadTestRun::Drive;

    void   SetDrive (const Drive & drive) { m_drive = drive; }

    State          GetState () const { return m_state; }
    const Drive  & GetDrive () const { return m_drive; }
    bool           CanStart () const { return m_state != State::Running; }
    bool           CanStop  () const { return m_state == State::Running && !m_shared->isCanceled; }

    //  Start builds the shared part; GetWork is the scan for the link's
    //  thread. RequestStop is the user's Stop; the page also cancels the
    //  session.
    void    Start       ();
    WorkFn  GetWork     () const;
    void    RequestStop ();
    void    Reset       ();

    //  Back to Setup from a scan that the link didn't take.
    void    Abandon     ();

    //  The scan on the calling thread with the link given, for a caller that
    //  has no CassoLinkHost.
    HRESULT  RunScan (IDiskRecoveryLink & link);

    //  Returns true once, when the scan has ended.
    bool  Refresh ();

    //  The time since the start, or how long the scan took.
    std::wstring  GetTimeText () const { return m_clock.GetText(); }

    RecoveryScanData  GetData     () const;
    RecoveryProgress  GetProgress () const;

    bool     CanSave    () const { return m_state == State::Ended && m_shared->scan.CanSave(); }
    HRESULT  BuildImage (DiskFormat format, std::vector<Byte> & outImage) const;

    //  The saved run of an ended scan.
    HRESULT  BuildRun (const std::string & timestamp, DiagnosticRun & outRun) const;

private:
    struct Shared
    {
        void              SetProgress (const RecoveryProgress & value);
        RecoveryProgress  GetProgress ();

        DiskRecoveryScan    scan;
        DriveSpeedFeed      disk;   // the ID of the disk
        std::mutex          lock;
        RecoveryProgress    progress;
        std::atomic<bool>   isCanceled { false };
        std::atomic<bool>   isDone     { false };
    };

    static HRESULT  Scan (Shared & shared, IDiskRecoveryLink & link, int drive, const std::function<void()> & onChange);

    Drive                    m_drive;
    std::shared_ptr<Shared>  m_shared;
    TestClock                m_clock;
    State                    m_state = State::Setup;
};
