#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DiskPageModel.h"
#include "CassoExplorer/Model/ReadTestDrives.h"
#include "CassoExplorer/Window/DriveTestFormPane.h"
#include "CassoExplorer/Window/DriveTestServices.h"

class DiskFileList;
class DiskPicture;
class DiskPictureLegend;
class DriveTestTile;





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskPage
//
//  The page of a disk, for one side of it: a header with its name, which is renamed
//  in place, the verdict over the latest read in each drive, a picture of each of
//  them, the affected files, the other side's health, and the tests that wrote on
//  the disk. Read test opens the read test for this disk, in the drive that is
//  picked when more than one is connected. The page of one drive's reads of the
//  disk doesn't have it.
//
////////////////////////////////////////////////////////////////////////////////

class TestDiskPage : public DriveTestFormPane
{
public:
    static constexpr int                kPictureGapDip = 24;
    static constexpr int                kColumns       = 2;
    static constexpr int                kDriveWidthDip = 220;
    static constexpr int                kButtonGapDip  = 8;
    static constexpr int                kDotDip        = 20;
    static constexpr const wchar_t    * kReadText      = L"Read test";
    static constexpr const wchar_t    * kAgainText     = L"Read this disk again in:";

    TestDiskPage (IDriveTestHost & host, DriveTestServices & services);

    void  Open         (const DriveTestSelection & selection);
    void  Refresh      ();
    void  ApplyPending () override;

    const DiskPageModel  & GetModel      () const { return m_model; }
    DxuiButton           * GetReadButton () const { return m_read; }

    //  Opens the checklist of the disk; null for a disk that has no failures.
    DxuiButton  * GetCauseButton () const { return m_causeButton; }

    //  The part of the first picture of the disk that is in view; empty for
    //  none.
    RECT  GetPictureRect () const;

protected:
    void  CreateControls () override;
    void  PlaceControls  (int left, int right, int top) override;

private:
    struct WriteRow
    {
        DxuiStatusDot  * dot  = nullptr;
        DxuiLabel      * text = nullptr;
    };

    void  CreatePictures ();
    void  CreateActions  ();
    void  CreateWrites   ();
    int   PlaceVerdict   (int left, int right, int top);
    int   PlacePictures  (int left, int right, int top);
    int   PlaceActions   (int left, int right, int top);
    int   PlaceText      (DxuiLabel * label, int left, int right, int top);
    void  ShowGrid       (bool isGrid);
    void  Rename         (const std::wstring & label);
    bool  CanRead        (const std::string & driveId) const;

    DriveTestServices                      & m_services;
    DiskPageModel                            m_model;
    DriveTestSelection                       m_selection;
    std::vector<ReadTestDrives::DriveRef>    m_drives;
    size_t                                   m_drive          = 0;
    bool                                     m_isGrid         = false;
    std::string                              m_pendingId;
    std::optional<CauseTopic>                m_cause;
    bool                                     m_isCausePending = false;
    std::vector<DiskPicture *>               m_pictures;
    std::vector<DxuiLabel *>                 m_captions;
    std::vector<WriteRow>                    m_writes;
    DiskPictureLegend                      * m_legend         = nullptr;
    DiskFileList                           * m_files          = nullptr;
    DxuiSegmentedControl                   * m_picker         = nullptr;
    DxuiButton                             * m_read           = nullptr;
    DxuiComboBox                           * m_driveBox       = nullptr;
    DxuiLabel                              * m_driveLabel     = nullptr;
    DxuiLabel                              * m_noDrive        = nullptr;
    DriveTestTile                          * m_card           = nullptr;
    DxuiLabel                              * m_detail         = nullptr;
    DxuiLabel                              * m_next           = nullptr;
    DxuiButton                             * m_causeButton    = nullptr;
    DxuiLabel                              * m_older          = nullptr;
    DxuiLabel                              * m_otherSide      = nullptr;
    DxuiLabel                              * m_writesHead     = nullptr;
};
