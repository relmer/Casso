#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/RecoveryScanRun.h"
#include "CassoExplorer/Window/DiskReadPage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanPage
//
//  The page of a recovery scan. Before the scan starts, the page has what it
//  does and Start. While it runs, the page has the picture of the disk and Stop.
//  After it ends or is stopped, the page has what was recovered, the sectors that
//  weren't, and Save disk image. The window saves the run.
//
//  For a drive that isn't verified, a scan with errors has a note that the drive
//  may be at fault.
//
////////////////////////////////////////////////////////////////////////////////

class RecoveryScanPage : public DiskReadPage
{
public:
    static constexpr const wchar_t  * kTitle = L"Recovery scan";

    //  A scan that ended is passed to this function once. The window saves it
    //  and returns the saved run's id, or an empty one.
    using RunEndedFn = std::function<std::string (const std::string & link, RecoveryScanRun & run)>;
    using VerifiedFn = std::function<bool (const std::string & driveId)>;

    RecoveryScanPage (ExplorerContext & context, IDriveTestHost & host);

    void  SetOnRunEnded (RunEndedFn fn) { m_onRunEnded = std::move (fn); }
    void  SetIsVerified (VerifiedFn fn) { m_isVerified = std::move (fn); }

    void  Open      (const DriveRef & drive, const std::string & diskId = std::string()) override;
    bool  IsRunning () const override { return m_run.GetState() == RecoveryScanRun::State::Running; }

    bool  Start     ();
    void  Refresh   ();

    RecoveryScanRun  & GetRun () { return m_run; }

protected:
    bool          HasSettings    () const override { return m_run.GetState() == RecoveryScanRun::State::Setup; }
    void          CreateControls () override;
    std::wstring  GetIntroText   () const override;
    Byte          GetTestId      () const override { return DiskRecoveryScan::kTestId; }
    void          ApplyStatus    () override;

private:
    std::wstring  GetNote () const;

    void  CreateEnded ();
    void  Stop        ();
    void  Restart     ();
    void  SaveImage   ();

    RecoveryScanRun         m_run;
    RunEndedFn              m_onRunEnded;
    VerifiedFn              m_isVerified;
    RecoveryScanRun::State  m_builtState = RecoveryScanRun::State::Setup;
};
