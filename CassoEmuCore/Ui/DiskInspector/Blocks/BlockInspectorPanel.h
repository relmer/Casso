#pragma once

#include "Pch.h"

#include "Config/DiskInspectorPrefs.h"
#include "Ui/DiskInspector/Blocks/BlockAreaButtons.h"
#include "Ui/DiskInspector/Blocks/BlockCompareSession.h"
#include "Ui/DiskInspector/Blocks/BlockContentsView.h"
#include "Ui/DiskInspector/Blocks/BlockDifferenceText.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderView.h"
#include "Ui/DiskInspector/Blocks/BlockHexPane.h"
#include "Ui/DiskInspector/Blocks/BlockInspectorInterfaces.h"
#include "Ui/DiskInspector/Blocks/BlockInspectorLayout.h"
#include "Ui/DiskInspector/Blocks/BlockJobQueue.h"
#include "Ui/DiskInspector/Blocks/BlockPanelSplitters.h"
#include "Ui/DiskInspector/Blocks/BlockSelector.h"
#include "Ui/DiskInspector/Blocks/BlockToolbarRow.h"
#include "Ui/DiskInspector/InspectorView.h"

class BlockDifferencesView;
class BlockFieldsView;
class BlockHexView;
class BlockImageFile;
class BlockImageTabs;
class BlockIssuesView;
class BlockInspectorModel;
class BlockMapView;
class BlockStripView;
class FloatingGroup;
class OverlayChip;
struct BlockField;
struct BlockEditState;
struct InspectorCommands;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel
//
//  Block mode's content between the menu bar and the status band, laid out
//  by BlockInspectorLayout. The toolbar row is across the top. Under it,
//  the map of one volume is the left column, under the partition bar for
//  a card and the A and B tabs while comparing, with the platter's corner
//  groups: the overlays at the bottom left and the zoom at the bottom
//  right. The right column has the tabs, Contents, Issues and, while
//  comparing, Differences, with the search box in their row; then
//  the current block: its header line with the path of what it is part of,
//  and its hex view beside its fields. Splitters part the columns, the tabs
//  from the block, and the hex view from the fields.
//
//  There is one selection: the current block and the Contents row it is
//  part of. A Contents row, a map cell, a link in the path, and a block
//  number in the fields or the hex view each set both. Back and Forward
//  step through the selections.
//
//  The model's reads run as jobs on the window's BlockInspectorWorker: a
//  block is loaded before it is drawn. While a job is queued or running,
//  input to the panel is ignored and the model isn't read.
//
////////////////////////////////////////////////////////////////////////////////

class BlockInspectorPanel : public DxuiPanel, public IBlockView, public IBlockDisplay, public IBlockCompareHost
{
public:
    using PressedFn = std::function<void (IDxuiControl * child)>;
    using ChangedFn = std::function<void ()>;
    using ActionFn  = std::function<void ()>;
    using HintFn    = std::function<void (const std::wstring & hint)>;

    BlockInspectorPanel  ();
    ~BlockInspectorPanel () override;

    //  `commands` is the window's commands, for the toolbar row; null for a
    //  panel with no toolbar row, as in a test.
    void  Init (BlockInspectorModel * model, BlockInspectorWorker * worker, const IDxuiTheme * theme, HWND hwnd, IDxuiTextRenderer * text,
                const InspectorCommands * commands = nullptr);

    void  SetOnChildPressed (PressedFn fn) { m_onPressed = std::move (fn); }
    void  SetOnChanged      (ChangedFn fn) { m_onChanged = std::move (fn); }
    void  SetOnJobQueued    (ActionFn fn)  { m_onQueued  = std::move (fn); }
    void  SetOnCopy         (ActionFn fn)  { m_onCopy    = std::move (fn); }
    void  SetOnHint         (HintFn fn)    { m_onHint    = std::move (fn); }

    //  The infobar over the tabs: the volume's verdict and first finding,
    //  with Repair... while Repair is available; empty text hides it.
    void                  SetNotice (const std::wstring & text, bool isBad, bool canRepair, ActionFn onRepair);
    const DxuiInfoBar   & GetNotice () const { return *m_notice; }

    //  Reads the model again after a change, once the current block is
    //  loaded. A block not loaded yet is loaded by a job first.
    void  Refresh () override;

    //  The controls enabled or disabled, and the progress read, from the
    //  worker's jobs. The window calls it on each frame.
    void  UpdateBusy ();

    //  The map's zoom control from the map's zoom and the cursor, on each
    //  frame. True when the control grew or shrank.
    bool  UpdateZoom (const POINT * cursorPx);

    IBlockJobs  & GetJobs   ()       { return m_jobs; }
    bool          IsBusy    () const { return m_jobs.IsBusy(); }
    bool          IsLongJob () const { return m_jobs.IsLongJob(); }

    //  A block number typed in decimal, or in hex after '$'.
    static bool  TryParseBlock (const std::wstring & text, uint32_t & outBlock);

    //  The one selection: the current block and the Contents row it is part
    //  of, and their history.
    BlockSelector        & GetSelector ()       { return m_selector; }
    const BlockSelector  & GetSelector () const { return m_selector; }

    //  A block selected, and the keyboard focus moved to the hex view.
    void  OpenBlock (uint32_t block);

    //  Editing, as Edit block turns on and off: typing in the hex view
    //  changes the block only while it is on. The edit controls' state is
    //  the window's.
    void               SetEditing   (bool isEditing) override;
    bool               IsEditing    () const override { return m_isEditing; }
    bool               IsEditingB   () const override;

    //  The view the edit commands act on, and its caret's block and offset.
    BlockHexView  * GetEditHexView  () const override;
    bool            TryGetCaretByte (uint32_t & outBlock, int & outOffset) const override;

    //  Whether `focused` is a hex view; if it is, the edit commands act on
    //  its image.
    bool               SelectEditView (const IDxuiControl * focused);

    //  A key for a focused hex view, sent to that view alone; false when
    //  `focused` isn't a hex view.
    bool               SendKeyToHexView (IDxuiControl * focused, const DxuiKeyEvent & ev, bool & outHandled);
    void               SetEditState     (const BlockEditState & state) override;
    BlockHeaderView  & GetHeader        () override       { return m_header; }

    //  The overlays, as the corner chips and the View menu turn them.
    bool  IsFilesOn      () const override { return m_isFilesOn; }
    bool  IsDiffsOn      () const override { return m_isDiffsOn; }
    void  SetFilesOn     (bool isOn) override;
    void  SetDiffsOn     (bool isOn) override;

    //  While comparing, the tabs select Contents or the Differences list.
    enum class Tab { Contents, Issues, Differences };

    //  The comparison's coordination: the active image, the Differences
    //  rows in both images, and stepping through them.
    BlockCompareSession  & GetCompare () { return m_compare; }

    //  IBlockCompareHost: the Differences tab shown, and a comparison that
    //  just opened, with the Differences overlay on.
    void  ShowDifferencesTab () override;
    void  OnComparisonOpened () override;

    void                    ShowTab            (Tab tab);
    Tab                     GetShownTab        () const { return m_tab; }
    bool                    IsDifferencesShown () const;
    BlockDifferencesView  & GetDifferences     () const { return *m_diffs; }
    BlockIssuesView       & GetIssues          () const { return *m_issues; }
    BlockImageTabs        & GetImageTabs       () const { return *m_imageTabs; }
    DxuiToolbar           * GetToolbar         () const { return m_toolbar.GetToolbar(); }
    BlockToolbarRow       & GetToolbarRow      ()       { return m_toolbar; }
    BlockStripView        & GetStrip           () const { return *m_strip; }

    //  The Contents tab and its search box.
    BlockContentsView        & GetContents ()       { return m_contents; }
    const BlockContentsView  & GetContents () const { return m_contents; }
    DxuiSegmentedControl     & GetTabs     () const { return *m_tabs; }

    //  The rects of the last layout.
    const BlockInspectorLayout::Frames  & GetFrames () const { return m_frames; }

    //  Where the fields go: placed by the width until the button over them
    //  is pressed, then beside or below the hex views as chosen.
    void                               SetFieldsPlace (BlockInspectorLayout::FieldsPlace place);
    BlockInspectorLayout::FieldsPlace  GetFieldsPlace () const { return m_fieldsPlace; }

    //  The splitters' places and the fields' collapse, as one mode's
    //  BlockPanes has them. The window's maximized state isn't the panel's.
    void  SetPanes (const BlockPanes & panes);
    void  GetPanes (BlockPanes & inOut) const;

    //  The buttons over the fields and, while comparing, over the hex views.
    const BlockAreaButtons  & GetAreaButtons () const { return m_buttons; }

    //  The current block as a hex dump with its text, for Copy block.
    std::wstring  BuildBlockText () const override;

    //  A block selected with the caret on a byte, so an undo or a redo is
    //  seen as it happens.
    void  ShowBlockByte (uint32_t block, int offset) override;

    //  The keys to the toolbar's Go to box, as Ctrl+G and Go > Go to block
    //  move them; a block typed there and Enter go to it.
    void  FocusGoTo () override { m_toolbar.FocusGoTo(); }
    bool  GoToTyped (const std::wstring & text);

    //  "Selected: " and the current Contents row, for the status line.
    std::wstring  GetSelectionLine () const override;

    //  The tip for a byte of the hex view under a point: its field, and what
    //  its color marks. False where there is no byte.
    bool  GetHexTooltip   (POINT pointPx, std::wstring & outText, RECT & outAnchorPx, vector<DxuiTooltipSwatch> & outSwatches) const override;
    bool  GetStripTooltip (POINT pointPx, std::wstring & outText, RECT & outAnchorPx) const override;

    BlockMapView  & GetMap     () const override { return *m_map; }
    BlockHexView  * GetHexView () const override { return &m_hexPane.GetHexView(); }

    //  The hex view and the fields, with their rows while comparing.
    const BlockHexPane  & GetHexPane () const { return m_hexPane; }

    void     Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void     Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool     OnMouse           (const DxuiMouseEvent & ev) override;
    LPCWSTR  GetCursorForPoint (POINT clientPx) const override;

private:
    static constexpr uint32_t  kShortJobWaitMs = 30;   // how long a block read is waited for before a frame is drawn without it

    //  The fields list as wide as its rows.
    void  FitFields   ();
    int   GetFitMapPx (const DxuiDpiScaler & scaler);

    void            InitCorners      ();
    void            InitBlockArea    ();
    void            InitHexEvents    ();
    void            InitTabs         ();
    void            InitHexMenu      (HWND hwnd);

    //  The rows this panel adds to a hex view's menu: A's, or B's while
    //  comparing.
    void            AddHexMenuItems  (bool isB, std::vector<DxuiPopupMenuItem> & items);

    bool            OnType           (uint64_t offset, bool isHexColumn, bool isHighNibble, wchar_t ch, bool isB);
    void            OpenByte         (uint64_t offset, bool isB);
    void            CopyBlockAcross  (bool isIntoB);
    bool            OnNavigateKey    (const DxuiKeyEvent & ev);
    void            ShowBytes        (bool isScroll = false);
    bool            DescribeBlock    (uint32_t block, bool isB, std::wstring & outReason, uint32_t & ioArgb) const;
    void            Present          ();
    void            RefreshScrolled  ();
    void            PresentScrolled  ();
    void            LayoutMap        (const RECT & column, const DxuiDpiScaler & scaler);
    void            LayoutTabs       (const BlockInspectorLayout::Frames & frames, const DxuiDpiScaler & scaler);
    void            LayoutNotices    (const RECT & area, const DxuiDpiScaler & scaler);
    void            InitStrip        ();
    void            ShowStrip        ();
    void            ShowIssues       ();
    void            NotifyChanged    () const;
    bool            RouteMouse       (const DxuiMouseEvent & ev);
    bool            OnAreaButton     (const DxuiMouseEvent & ev);
    IDxuiControl  * FindChildAt      (POINT point) const;

    BlockInspectorModel   * m_model           = nullptr;
    IDxuiTextRenderer     * m_text            = nullptr;
    DxuiDpiScaler           m_scaler;
    BlockMapView          * m_map             = nullptr;
    FloatingGroup         * m_chipsGroup      = nullptr;
    DxuiZoomControl       * m_zoomControl     = nullptr;
    OverlayChip           * m_filesChip       = nullptr;
    OverlayChip           * m_diffsChip       = nullptr;
    OverlayChip           * m_issuesChip      = nullptr;
    BlockContentsView       m_contents;
    BlockSelector           m_selector;
    BlockPanelSplitters     m_splitters;
    BlockJobQueue           m_jobs;
    BlockHeaderView         m_header;
    BlockHexPane            m_hexPane;
    PressedFn               m_onPressed;
    ChangedFn               m_onChanged;
    ActionFn                m_onQueued;

    ActionFn            m_onCopy;
    ActionFn            m_onRepair;
    DxuiInfoBar       * m_notice         = nullptr;
    HintFn              m_onHint;
    bool                m_isFilesOn      = true;
    bool                m_isDiffsOn      = true;
    bool                m_isIssuesOn     = true;
    const void        * m_issuesFitFile  = nullptr;   // the image last zoomed to its issues
    const IDxuiTheme  * m_theme          = nullptr;
    bool                m_isEditing      = false;
    bool                m_isEditingB     = false;   // B's view was clicked or typed in last, so the edit commands act on B
    IDxuiControl      * m_mouseOwner     = nullptr; // the child a press went to, which has the moves and the release

    InspectorViewContext                 m_viewContext;
    BlockInspectorLayout::Frames         m_frames;
    int                                  m_mapPx         = 0;   // the left column's fitted width at the last layout
    bool                                 m_isRestoring   = false;   // SetPanes ran; the next layout checks the fields' least height
    BlockDifferencesView               * m_diffs         = nullptr;
    DxuiSegmentedControl               * m_tabs          = nullptr;
    Tab                                  m_tab           = Tab::Contents;
    BlockIssuesView                    * m_issues        = nullptr;
    BlockImageTabs                     * m_imageTabs     = nullptr;
    BlockToolbarRow                      m_toolbar;
    BlockStripView                     * m_strip         = nullptr;
    DxuiInfoBar                        * m_compareNotice = nullptr;
    BlockCompareSession                  m_compare;
    BlockAreaButtons                     m_buttons;
    BlockInspectorLayout::FieldsPlace    m_fieldsPlace   = BlockInspectorLayout::FieldsPlace::Auto;
};
