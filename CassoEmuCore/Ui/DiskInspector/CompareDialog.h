#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/ComparisonText.h"

class CompareBody;
class IHostDialogs;





////////////////////////////////////////////////////////////////////////////////
//
//  CompareSide
//
//  One side's controls: its heading, the disk to compare, the version of it,
//  and the path of an image file with its Browse button.
//
////////////////////////////////////////////////////////////////////////////////

struct CompareSide
{
    DxuiLabel       title;
    DxuiComboBox    disk;
    DxuiLabel       versionLabel;
    DxuiRadioGroup  version;
    DxuiTextInput   path;
    DxuiButton      browse;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CompareDialog
//
//  "Compare with..." (FR-117): left and right sides. Each side picks a disk
//  (the disk in a drive, or an image file) and, for a disk, which version of
//  it: now or as inserted. An image file is entered by path or with Browse.
//  A window on an image file offers that image, now or as first opened
//  once it has changed, or another image file. Compare is enabled once both sides
//  are complete and differ.
//
////////////////////////////////////////////////////////////////////////////////

class CompareDialog : public DxuiDialogWindow
{
public:
    void  Configure (const IDxuiTheme * theme, int driveCount, const ComparisonSource & a, const ComparisonSource & b, bool isVersioned = true);

    //  Each drive in a sentence, "drive 1". Without them the disk lists have
    //  the drives by number.
    void  SetDriveNames (vector<std::wstring> names) { m_driveNames = std::move (names); }

    //  The app's dialogs, for Browse to open Casso's disk image picker, or
    //  null for Windows' dialogs.
    void  SetHostDialogs (IHostDialogs * dialogs) { m_dialogs = dialogs; }

    bool                      IsChosen  () const { return m_isChosen; }
    const ComparisonSource &  GetSource (int side) const { return m_sources[side]; }

    static constexpr SIZE  kSizeDip = { 720, 320 };

    static vector<std::wstring>  GetDiskLabels    (int driveCount, const vector<std::wstring> & driveNames = {});
    static vector<std::wstring>  GetVersionLabels (int driveCount);
    static ComparisonSource      MakeSource       (int driveCount, int disk, int version, const std::wstring & path);
    static void                  SplitSource      (int driveCount, const ComparisonSource & source, int & disk, int & version);
    static bool                  IsComplete       (const ComparisonSource & source);
    static ComparisonSource      GetDefaultB      (const ComparisonSource & a, const std::wstring & lastPath, bool isVersioned = true);

protected:
    void  OnCreate () override;

private:
    void              InitSide    (int side);
    ComparisonSource  ReadSide    (int side) const;
    void              Validate    ();
    void              OnOkClicked ();
    void              Browse      (int side);

    const IDxuiTheme *               m_theme       = nullptr;   // non-owning
    IHostDialogs *                   m_dialogs     = nullptr;   // non-owning
    int                              m_driveCount  = 0;
    vector<std::wstring>             m_driveNames;
    std::array<ComparisonSource, 2>  m_sources;
    bool                             m_isChosen    = false;
    bool                             m_isVersioned = true;      // the disk has a version other than now

    CompareBody *                    m_body        = nullptr;   // non-owning
    std::array<CompareSide, 2>       m_sides;
    DxuiLabel                        m_error;
    DxuiButton *                     m_ok          = nullptr;   // non-owning
};
