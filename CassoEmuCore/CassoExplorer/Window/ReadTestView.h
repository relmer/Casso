#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/DiskPicture.h"
#include "CassoLink/Diagnostics/ReadTestData.h"



class DiskFileList;
class DiskPictureLegend;
class IDriveTestHost;
struct ReadTestProgress;
struct RecoveryProgress;
struct RecoveryScanData;





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView
//
//  The controls of a read test, for the page of a test and the page of a saved
//  run: Disk | Grid, and under it the picture of the disk with its legend, at the left, and the text and
//  the list of files at the right. With two tests to compare, the two pictures
//  are side by side and the text is under them. A recovery scan's page has the
//  same controls, with the classes of the scan.
//
//  A page calls Create in its CreateControls, adds the controls of GetStops to
//  its walk, and calls Place in its PlaceControls. The page's panel has the
//  controls.
//
////////////////////////////////////////////////////////////////////////////////

class ReadTestView
{
public:
    static constexpr int  kPictureDip   = 380;
    static constexpr int  kGapDip       = 24;
    static constexpr int  kRowGapDip    = 8;
    static constexpr int  kCaptionDip   = 24;
    static constexpr int  kPickerDip    = 28;
    static constexpr int  kButtonDip    = 32;

    using MeasureFn = std::function<int (const DxuiLabel & label, int widthPx)>;
    using ResizeFn  = std::function<void()>;

    struct Side
    {
        ReadTestData  data;
        std::wstring  label;
    };

    //  Where the page puts its buttons: under the text, at columnLeft. bottom is
    //  the end of the rest of the view.
    struct Placed
    {
        int  columnLeft   = 0;
        int  columnBottom = 0;
        int  bottom       = 0;
    };

    ReadTestView (IDriveTestHost & host, MeasureFn measure);

    //  Called after the list of files opened or closed.
    void  SetOnResized (ResizeFn onResized) { m_onResized = std::move (onResized); }

    //  The controls of a running test, which Update fills in, of a test that
    //  ended, and of two tests of one disk, `first` the earlier one.
    void  CreateRunning    (DxuiScrollPanel & panel);
    void  CreateResult     (DxuiScrollPanel & panel, const ReadTestData & data);
    void  CreateComparison (DxuiScrollPanel & panel, const Side & first, const Side & second);

    //  The controls of a recovery scan that runs, which UpdateScan fills in, and
    //  of one that ended. `note` is the last text.
    void  CreateScanRunning (DxuiScrollPanel & panel);
    void  CreateScan        (DxuiScrollPanel & panel, const RecoveryScanData & data, const std::wstring & note);
    void  UpdateScan        (const RecoveryScanData & data, const RecoveryProgress & progress);

    //  A button or a link under the text, after the view's other controls were
    //  created. `measure` returns the width of its label with padding.
    using WidthFn = std::function<int (const std::wstring & label)>;
    DxuiButton  * AddButton (DxuiScrollPanel & panel, const std::wstring & label, DxuiButton::Variant variant, WidthFn measure, std::function<void()> onClick);

    //  Clears the pointers to the controls, which the panel has deleted.
    void  Clear ();

    void  Update (const ReadTestData & data, const ReadTestProgress & progress);

    //  The heading, for a page that has it in its status row. Such a page calls
    //  SetHeadingShown (false) before it creates the view's controls.
    void                  SetHeadingShown (bool isShown) { m_isHeadingShown = isShown; }
    const std::wstring  & GetHeading      () const       { return m_headingText; }

    std::vector<IDxuiControl *>  GetStops  () const;
    DxuiSegmentedControl       * GetPicker () const { return m_picker; }

    Placed  Place (DxuiScrollPanel & panel, int left, int right, int top);

    DiskPicture   * GetPicture (int index) const { return m_pictures[(size_t) index]; }
    DiskFileList  * GetFiles   () const { return m_files; }

    static DiskPicturePalette  GetPalette (const IDxuiTheme & theme);

    //  The cells of a test. `progress` is null for one that ended, `common`
    //  empty for one that isn't compared, and `file` -1 for no file.
    static DiskPicture::CellList  MakeCells (const ReadTestData & data, const ReadTestProgress * progress, const std::vector<Byte> & common, int file);

    static DiskPicture::CellList  MakeScanCells (const RecoveryScanData & data, const RecoveryProgress * progress);

    //  One picture, and the legend of every picture, for a page that
    //  places them itself.
    static DiskPicture        * CreatePicture (IDriveTestHost & host, DxuiScrollPanel & panel, const ReadTestData & data, const std::vector<Byte> & common);
    static DiskPictureLegend  * CreateLegend  (DxuiScrollPanel & panel);

    //  Disk | Grid, for the pictures under it, and its place at the left of
    //  `top`. PlacePicker returns the top of what follows it.
    static DxuiSegmentedControl  * CreatePicker (DxuiScrollPanel & panel, bool isGrid, std::function<void (bool isGrid)> onChange);
    static int                     PlacePicker  (DxuiScrollPanel & panel, DxuiSegmentedControl & picker, const DxuiDpiScaler & scaler, int left, int top);

private:
    void  CreateBelow       (DxuiScrollPanel & panel, DiskPictureLegend * legend);
    void  CreateScanPicture (DxuiScrollPanel & panel, const RecoveryScanData & data);
    void  CreateText        (DxuiScrollPanel & panel, const std::wstring & heading, const std::wstring & detail, const std::wstring & next);
    void  SetHeading        (const std::wstring & heading);
    void  Highlight         (int file);
    void  ApplyGrid         ();
    int   PlaceLabel        (DxuiScrollPanel & panel, DxuiLabel * label, int left, int right, int top) const;

    struct SizedButton
    {
        DxuiButton  * button = nullptr;
        WidthFn       measure;
    };

    IDriveTestHost                & m_host;
    MeasureFn                       m_measure;
    ResizeFn                        m_onResized;
    ReadTestData                    m_data;
    std::array<DiskPicture *, 2>    m_pictures       = {};
    std::array<DxuiLabel *, 2>      m_captions       = {};
    DiskPictureLegend             * m_legend         = nullptr;
    DxuiSegmentedControl          * m_picker         = nullptr;
    DxuiLabel                     * m_heading        = nullptr;
    DxuiLabel                     * m_detail         = nullptr;
    DxuiLabel                     * m_next           = nullptr;
    DiskFileList                  * m_files          = nullptr;
    std::vector<SizedButton>        m_buttons;
    bool                            m_isGrid         = false;
    bool                            m_isHeadingShown = true;
    std::wstring                    m_headingText;
};

