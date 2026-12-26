#pragma once

#include "Pch.h"

#include "CassoExplorer/Actions/LinkCompletionGuard.h"
#include "CassoExplorer/Model/ReadTestDrives.h"
#include "CassoExplorer/Model/ReadTestRun.h"
#include "CassoExplorer/Window/DriveTestFormPane.h"
#include "CassoExplorer/Window/DiskChoiceView.h"
#include "CassoExplorer/Window/ReadTestView.h"



struct ExplorerContext;
struct ReadCounts;
enum class DiskFormat;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskReadPage
//
//  What the pages of the read test and the recovery scan have in common: a
//  heading and the line that the test never writes, then the text before the test
//  or the view of the disk, the Disk line, and a row of buttons that wraps. The
//  base class submits the work to the drive's link, cancels it, and saves the
//  image.
//
//  A disk with no ID is picked with the Disk line of a saved test.
//
////////////////////////////////////////////////////////////////////////////////

class DiskReadPage : public DriveTestFormPane
{
public:
    static constexpr int              kButtonGapDip = 8;
    static constexpr const wchar_t  * kNeverWrites  = L"Never writes to the disk";

    using DriveFn  = std::function<void (const std::string & driveId)>;
    using DriveRef = ReadTestDrives::DriveRef;

    DiskReadPage (ExplorerContext & context, IDriveTestHost & host);

    //  With services, a saved test's page has the Disk line.
    void  SetServices (DriveTestServices & services) { m_services = &services; }

    //  The page for a drive. A test that has ended is cleared, and one that
    //  runs is not. With `diskId`, the test is for that disk.
    virtual void  Open      (const DriveRef & drive, const std::string & diskId = std::string()) = 0;
    virtual bool  IsRunning () const = 0;

    const std::string  & GetDriveId  () const { return m_drive.id; }
    const std::string  & GetLink     () const { return m_drive.link; }
    ReadTestView       & GetView     ()       { return m_view; }
    DiskChoiceView     & GetDiskView ()       { return m_diskView; }

    //  The disk of a run that has no ID on it: the one the page was opened
    //  for, or the one that was moved here from another drive.
    const std::string  & GetDiskId   () const { return m_diskId; }

    //  The count of sectors with zeros in a saved image.
    static std::wstring  GetMissingText (const ReadCounts & counts);

protected:
    using BuildFn = std::function<HRESULT (DiskFormat format, std::vector<Byte> & outImage)>;

    void  PlaceControls (int left, int right, int top) override;

    //  Clears the controls, and creates the heading and the line under it.
    void  BeginControls (const std::wstring & title);

    //  The text and Start of a page whose test hasn't started. `text` is what
    //  the test does.
    void  CreateSetup    (const std::wstring & text, std::function<void()> onStart);
    void  AddButton      (const std::wstring & label, bool isPrimary, std::function<void()> onClick);
    void  AddGridButton  ();
    void  AddViewStops   ();
    void  CreateDiskView ();

    //  Submits the test to the drive's link. Returns false, with `failure` on
    //  the page, when the link doesn't take it.
    bool  Submit        (int drive, const ReadTestRun::WorkFn & work, const wchar_t * failure);
    void  CancelSession ();

    //  The image goes where the user picks, and a message has the count of its
    //  sectors that weren't read.
    void  SaveImage     (const BuildFn & build, const ReadCounts & counts);

    //  The disk of the saved test, which can be picked after it ends.
    std::string  FindSavedDisk () const;

    ExplorerContext    & m_context;
    ReadTestView         m_view;
    DiskChoiceView       m_diskView;
    DriveTestServices  * m_services = nullptr;   // non-owning
    DriveRef             m_drive;
    std::string          m_diskId;
    std::string          m_savedRunId;
    std::wstring         m_failure;

private:
    struct Button
    {
        DxuiButton  * control = nullptr;
        int           width   = 0;
    };

    static std::wstring  GetSectorsText (int count, const wchar_t * kind);

    LinkCompletionGuard    m_guard;
    DxuiLabel            * m_title       = nullptr;
    DxuiLabel            * m_note        = nullptr;
    DxuiLabel            * m_description = nullptr;
    std::vector<Button>    m_buttons;
};
