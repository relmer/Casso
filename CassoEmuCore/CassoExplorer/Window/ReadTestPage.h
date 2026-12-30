#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/DiskReadPage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage
//
//  The page of a read test. Before the test starts, the page has what it does
//  and Start. While it runs, the page has the picture of the disk and Stop.
//  After it ends, the page has the verdict, Save disk image, a button for each other
//  drive that can read the disk, and with unreadable sectors a button for the
//  recovery scan. The window saves the run.
//
//  A read in another drive starts with a prompt to move the disk with the same
//  side up, since the test can't write an ID on it. The page then compares the
//  two tests when the second one ends.
//
//  Every button and picture is a stop of the page. A change of state creates the
//  controls again, at the next ApplyPending.
//
////////////////////////////////////////////////////////////////////////////////

class ReadTestPage : public DiskReadPage
{
public:
    static constexpr const wchar_t  * kTitle = L"Read test";

    //  A test that ended is passed to this function once. The window saves it
    //  and returns the saved run's id, or an empty one.
    using RunEndedFn = std::function<std::string (const std::string & link, ReadTestRun & run)>;
    using DrivesFn   = std::function<std::vector<DriveRef> (const std::string & driveId)>;

    ReadTestPage (ExplorerContext & context, IDriveTestHost & host);

    void  SetOnRunEnded     (RunEndedFn fn) { m_onRunEnded     = std::move (fn); }

    //  The other drives that can read the disk now, and the window's page
    //  change to one of them, which calls Open for it.
    void  SetGetOtherDrives (DrivesFn fn)   { m_getOtherDrives = std::move (fn); }
    void  SetOnReadOther    (DriveFn fn)    { m_onReadOther    = std::move (fn); }
    void  SetOnVerify       (DriveFn fn)    { m_onVerify       = std::move (fn); }
    void  SetOnRecover      (DriveFn fn)    { m_onRecover      = std::move (fn); }

    void  Open         (const DriveRef & drive, const std::string & diskId = std::string()) override;
    bool  IsRunning    () const override { return m_run.GetState() == ReadTestRun::State::Running; }

    bool  Start        ();
    void  Refresh      ();
    void  ApplyPending () override;

    using DiskReadPage::FindSavedDisk;

    ReadTestRun  & GetRun      ()       { return m_run; }
    bool           IsComparing () const { return m_first.has_value(); }

protected:
    bool          HasSettings    () const override { return m_run.GetState() == ReadTestRun::State::Setup; }
    void          CreateControls () override;
    std::wstring  GetIntroText   () const override;
    Byte          GetTestId      () const override { return ReadTestData::kTestId; }
    void          ApplyStatus    () override;

private:
    struct First
    {
        ReadTestView::Side  side;
        std::string         runId;
        std::string         diskId;
    };

    void  CreateEnded ();
    void  Stop        ();
    void  Restart     ();
    void  SaveImage   ();
    void  ReadOther   (const DriveRef & other, const std::wstring & name);

    ReadTestRun           m_run;
    RunEndedFn            m_onRunEnded;
    DrivesFn              m_getOtherDrives;
    DriveFn               m_onReadOther;
    DriveFn               m_onVerify;
    DriveFn               m_onRecover;
    std::optional<First>  m_first;
    std::optional<First>  m_nextFirst;
    std::string           m_pendingId;
    ReadTestRun::State    m_builtState = ReadTestRun::State::Setup;
};
