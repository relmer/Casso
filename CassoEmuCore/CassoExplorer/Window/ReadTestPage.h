#pragma once

#include "Pch.h"

#include "CassoExplorer/Actions/LinkCompletionGuard.h"
#include "CassoExplorer/Model/ReadTestDrives.h"
#include "CassoExplorer/Model/ReadTestRun.h"
#include "CassoExplorer/Window/DriveTestFormPane.h"
#include "CassoExplorer/Window/DiskChoiceView.h"
#include "CassoExplorer/Window/ReadTestView.h"



struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage
//
//  The page of a read test. Before the test starts, the page has what it does
//  and Start. While it runs, the page has the picture of the disk and Stop.
//  After it ends, the page has the verdict, Save image, and with errors a button
//  for each other drive that can read the disk. The window saves the run.
//
//  A read in another drive starts with a prompt to move the disk with the same
//  side up, since the test can't write an ID on it. The page then compares the
//  two tests when the second one ends.
//
//  Every button and picture is a stop of the page. A change of state creates the
//  controls again, at the next ApplyPending.
//
//  A disk with no ID is picked with the Disk line of a saved test.
//
////////////////////////////////////////////////////////////////////////////////

class ReadTestPage : public DriveTestFormPane
{
public:
    static constexpr int                kButtonGapDip   = 8;
    static constexpr const wchar_t    * kTitle          = L"Read test";
    static constexpr const wchar_t    * kNeverWrites    = L"Never writes to the disk";

    //  A test that ended is passed to this function once. The window saves it
    //  and returns the saved run's id, or an empty one.
    using RunEndedFn = std::function<std::string (const std::string & link, ReadTestRun & run)>;
    using DriveFn    = std::function<void (const std::string & driveId)>;
    using DriveRef   = ReadTestDrives::DriveRef;
    using DrivesFn   = std::function<std::vector<DriveRef> (const std::string & driveId)>;

    ReadTestPage (ExplorerContext & context, IDriveTestHost & host);

    //  With services, a saved test's page has the Disk line.
    void  SetServices       (DriveTestServices & services) { m_services = &services; }

    void  SetOnRunEnded     (RunEndedFn fn) { m_onRunEnded     = std::move (fn); }

    //  The other drives that can read the disk now, and the window's page
    //  change to one of them, which calls Open for it.
    void  SetGetOtherDrives (DrivesFn fn)   { m_getOtherDrives = std::move (fn); }
    void  SetOnReadOther    (DriveFn fn)    { m_onReadOther    = std::move (fn); }
    void  SetOnVerify       (DriveFn fn)    { m_onVerify       = std::move (fn); }

    //  The page for a drive. A test that has ended is cleared, and one that
    //  runs is not. With `diskId`, the test is for that disk.
    void  Open (const DriveRef & drive, const std::string & diskId = std::string());

    bool  Start        ();
    void  Refresh      ();
    void  ApplyPending () override;

    ReadTestRun        & GetRun      ()       { return m_run; }
    const std::string  & GetDriveId  () const { return m_drive.id; }
    const std::string  & GetLink     () const { return m_drive.link; }
    ReadTestView       & GetView     ()       { return m_view; }
    DiskChoiceView     & GetDiskView ()       { return m_diskView; }

    //  The disk of a run that has no ID on it: the one the page was opened
    //  for, or the one that was moved here from another drive.
    const std::string  & GetDiskId   () const { return m_diskId; }

    bool                 IsRunning   () const { return m_run.GetState() == ReadTestRun::State::Running; }
    bool                 IsComparing () const { return m_first.has_value(); }

    //  The count of sectors with zeros in a saved image.
    static std::wstring  GetMissingText (const ReadCounts & counts);

protected:
    void  CreateControls () override;
    void  PlaceControls  (int left, int right, int top) override;

private:
    struct First
    {
        ReadTestView::Side  side;
        std::string         runId;
        std::string         diskId;
    };

    struct Button
    {
        DxuiButton    * control = nullptr;
        int             width   = 0;
    };

    std::string   FindSavedDisk () const;
    std::wstring  GetSetupText  () const;

    static std::wstring  GetSectorsText (int count, const wchar_t * kind);

    void  AddButton     (const std::wstring & label, bool isPrimary, std::function<void()> onClick);
    void  AddGridButton ();
    void  CreateEnded   ();
    void  Stop          ();
    void  Reset         ();
    void  SaveImage     ();
    void  ReadOther     (const DriveRef & other);

    ExplorerContext            & m_context;
    ReadTestRun                  m_run;
    ReadTestView                 m_view;
    DiskChoiceView               m_diskView;
    DriveTestServices          * m_services    = nullptr;   // non-owning
    std::string                  m_diskId;
    LinkCompletionGuard          m_guard;
    RunEndedFn                   m_onRunEnded;
    DrivesFn                     m_getOtherDrives;
    DriveFn                      m_onReadOther;
    DriveFn                      m_onVerify;
    DriveRef                     m_drive;
    std::optional<First>         m_first;
    std::optional<First>         m_nextFirst;
    std::string                  m_pendingId;
    std::string                  m_savedRunId;
    std::wstring                 m_failure;
    ReadTestRun::State           m_builtState  = ReadTestRun::State::Setup;
    DxuiLabel                  * m_title       = nullptr;
    DxuiLabel                  * m_note        = nullptr;
    DxuiLabel                  * m_description = nullptr;
    std::vector<Button>          m_buttons;
};

