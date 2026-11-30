#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockContentsView.h"
#include "Ui/DiskInspector/Blocks/BlockDifferenceText.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderView.h"
#include "Ui/DiskInspector/Blocks/BlockHexPane.h"
#include "Ui/DiskInspector/Blocks/BlockInspectorInterfaces.h"
#include "Ui/DiskInspector/Blocks/BlockInspectorLayout.h"
#include "Ui/DiskInspector/Blocks/BlockJobQueue.h"
#include "Ui/DiskInspector/Blocks/BlockPanelSplitters.h"
#include "Ui/DiskInspector/Blocks/BlockSelector.h"
#include "Ui/DiskInspector/InspectorView.h"

class BlockDifferencesView;
class BlockFieldsView;
class BlockHexView;
class BlockImageFile;
class BlockImageTabs;
class BlockIssuesView;
class BlockInspectorModel;
class BlockMapView;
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

class BlockInspectorPanel : public DxuiPanel, public IBlockView, public IBlockDisplay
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
    void                 SetNotice (const std::wstring & text, bool isBad, bool canRepair, ActionFn onRepair);
    const DxuiInfoBar  & GetNotice () const { return *m_notice; }

    //  Reads the model again after a change, once the current block is
    //  loaded. A block not loaded yet is loaded by a job first.
    void  Refresh () override;

    //  The controls enabled or disabled, and the progress read, from the
    //  worker's jobs. The window calls it on each frame.
    void  UpdateBusy ();

    //  The map's zoom control from the map's zoom and the cursor, on each
    //  frame. True when the control grew or shrank.
    bool  UpdateZoom (HWND owner);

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
    void               SetEditState (const BlockEditState & state) override;
    BlockHeaderView  & GetHeader    () override       { return m_header; }

    //  The overlays, as the corner chips and the View menu turn them.
    bool  IsFilesOn      () const override { return m_isFilesOn; }
    bool  IsDiffsOn      () const override { return m_isDiffsOn; }
    void  SetFilesOn     (bool isOn) override;
    void  SetDiffsOn     (bool isOn) override;

    //  While comparing, the tabs select Contents or the Differences list.
    enum class Tab { Contents, Issues, Differences };

    void                    ShowDifferences          () override { ShowTab (Tab::Differences); }
    void                    StepDifference           (bool isForward) override;
    size_t                  GetDifferenceStepCount   () const override;
    std::wstring            FormatDifferencePosition () const override;

    //  The image whose map and Contents are drawn: A's model, or B's.
    BlockInspectorModel   & GetActiveModel     () const;

    void                    ShowTab            (Tab tab);
    Tab                     GetShownTab        () const { return m_tab; }
    bool                    IsDifferencesShown () const;
    BlockDifferencesView  & GetDifferences     () const { return *m_diffs; }
    BlockIssuesView       & GetIssues          () const { return *m_issues; }
    BlockImageTabs        & GetImageTabs       () const { return *m_imageTabs; }
    DxuiToolbar           * GetToolbar         () const { return m_tools; }

    //  The Contents tab and its search box.
    BlockContentsView        & GetContents ()       { return m_contents; }
    const BlockContentsView  & GetContents () const { return m_contents; }
    DxuiTabStrip             & GetTabs     () const { return *m_tabs; }

    //  The rects of the last layout.
    const BlockInspectorLayout::Frames  & GetFrames () const { return m_frames; }

    //  The current block as a hex dump with its text, for Copy block.
    std::wstring  BuildBlockText () const override;

    //  A block selected with the caret on a byte, so an undo or a redo is
    //  seen as it happens.
    void  ShowBlockByte (uint32_t block, int offset) override;

    //  "Selected: " and the current Contents row, for the status line.
    std::wstring  GetSelectionLine () const override;

    //  The popup host for a cut-off field row's tip.
    void  SetPopupHost (DxuiHwndSource * host) { m_hexPane.SetPopupHost (host); }

    //  The tip for a byte of the hex view under a point: its field, and what
    //  its color marks. False where there is no byte.
    bool  GetHexTooltip (POINT pointPx, std::wstring & outText, RECT & outAnchorPx, vector<DxuiTooltipSwatch> & outSwatches) const override;

    BlockMapView  & GetMap     () const override { return *m_map; }
    BlockHexView  * GetHexView () const override { return &m_hexPane.GetHexView(); }

    //  The hex view and the fields, with their rows while comparing.
    const BlockHexPane  & GetHexPane () const { return m_hexPane; }

    void     Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void     Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool     OnMouse           (const DxuiMouseEvent & ev) override;
    LPCWSTR  GetCursorForPoint (POINT clientPx) const override;

private:
    //  The fields list as wide as its rows.
    void  FitFields ();

    void            InitCorners      ();
    void            InitBlockArea    ();
    void            InitHexEvents    ();
    void            InitTabs         ();
    void            InitHexMenu      (HWND hwnd);
    bool            OnType           (uint64_t offset, bool isHexColumn, bool isHighNibble, wchar_t ch);
    bool            OnNavigateKey    (const DxuiKeyEvent & ev);
    void            ShowBytes        ();
    void            Present          ();
    void            LayoutMap        (const RECT & column, const DxuiDpiScaler & scaler);
    void            LayoutTabs       (const BlockInspectorLayout::Frames & frames, const DxuiDpiScaler & scaler);
    void            SetToolEntries   (bool isComparing);
    void            SelectDifference (const BlockDifferenceItem & item);
    void            SetActiveImage   (bool isB);
    void            ApplyActiveImage (bool isB);
    void            SetCompareNotice ();
    void            LayoutNotices    (const RECT & area, const DxuiDpiScaler & scaler);
    void            InitImageTabs    ();
    void            PlaceMap         ();
    void            PresentDiffs     ();
    void            NotifyChanged    () const;
    bool            RouteMouse       (const DxuiMouseEvent & ev);
    bool            RouteToolbar     (const DxuiMouseEvent & ev);
    IDxuiControl  * FindChildAt      (POINT point) const;

    BlockInspectorModel   * m_model           = nullptr;
    IDxuiTextRenderer     * m_text            = nullptr;
    DxuiDpiScaler           m_scaler;
    BlockMapView          * m_map             = nullptr;
    FloatingGroup         * m_chipsGroup      = nullptr;
    DxuiZoomControl       * m_zoomControl     = nullptr;
    OverlayChip           * m_filesChip       = nullptr;
    OverlayChip           * m_diffsChip       = nullptr;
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
    const IDxuiTheme  * m_theme          = nullptr;
    bool                m_isEditing      = false;
    IDxuiControl      * m_mouseOwner     = nullptr; // the child a press went to, which has the moves and the release

    InspectorViewContext           m_viewContext;
    BlockInspectorLayout::Frames   m_frames;
    BlockDifferencesView         * m_diffs          = nullptr;
    DxuiTabStrip                 * m_tabs           = nullptr;
    Tab                            m_tab            = Tab::Contents;
    BlockIssuesView              * m_issues         = nullptr;
    BlockImageTabs               * m_imageTabs      = nullptr;
    DxuiToolbar                  * m_tools          = nullptr;
    const InspectorCommands      * m_commands       = nullptr;
    bool                           m_isToolsCompare = false;   // the toolbar has the comparison's buttons
    bool                           m_isToolsPressed = false;   // a press on the toolbar has its release to come
    DxuiInfoBar                  * m_compareNotice  = nullptr;
    vector<int8_t>                 m_kindsA;                   // the kind of the difference that covers each of A's blocks
    vector<int8_t>                 m_kindsB;
    bool                           m_isActiveB      = false;   // B's map and Contents are drawn
    uint32_t                       m_pairA          = BlockDifferenceItem::kNoBlock;   // a Differences row's block in A
    uint32_t                       m_pairB          = BlockDifferenceItem::kNoBlock;   // and in B, compared with it while A's is current
    const BlockImageFile         * m_shownOther     = nullptr; // the other image the list was last built for
    uint32_t                       m_diffGeneration = 0;
};
