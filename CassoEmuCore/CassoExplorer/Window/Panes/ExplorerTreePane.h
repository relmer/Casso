#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/CassoExplorerPrefs.h"
#include "CassoExplorer/Model/HostPathMove.h"
#include "CassoExplorer/Window/Panes/ExplorerPane.h"

struct ExplorerContext;
struct PickerRequest;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane
//
//  The navigation pane: the tree of Casso's places, This PC, the shell's
//  roots and the CassoLink connections; the location revealed in it; its
//  menus and the pane options they set; a node's tip, and a cut-off name
//  drawn whole over its row; and dragging a node. The window routes pointer
//  and key events over the tree here.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerTreePane
{
public:
    explicit ExplorerTreePane (ExplorerContext & context);

    //  The tips of Casso's folders node: in the file manager, in a disk
    //  drive's picker and in the recorder's picker. Then the tip of a folder
    //  on a removable drive that is not connected.
    static constexpr const wchar_t *  kCassoNodeTip     = L"Disk and tape images in the folders Casso has used, most recently used first";
    static constexpr const wchar_t *  kCassoNodeDiskTip = L"Disk images in the folders Casso has used, most recently used first";
    static constexpr const wchar_t *  kCassoNodeTapeTip = L"Tape images in the folders Casso has used, most recently used first";
    static constexpr const wchar_t *  kMissingNodeTip   = L"This folder is on a removable drive which is not currently connected.";

    //  The Casso node's tip for the images the picker lists; with no picker
    //  or a picker for no drive, every image.
    static const wchar_t *            GetCassoNodeTip      (const PickerRequest * picker);

    //  A rename box runs to this far in from the tree's right edge.
    static constexpr int     kRenameEdgeDip   = 8;

    void                              Create               ();
    void                              Configure            ();
    void                              Layout               (const RECT & rect);
    void                              UpdateLabelTip       (const DxuiMouseEvent & ev);
    void                              HideLabelTip         () { m_labelTip.Hide(); }
    void                              UpdateTip            (const DxuiMouseEvent & ev, POINT point);

    //  A node's full path tip: the path of a folder of Casso's whose label is
    //  its name; empty for any other node.
    std::wstring                      GetFullPathTip       (const DxuiTreeNode & node) const;

    std::vector<DxuiPopupMenuItem>    GetScrollbarMenu     (POINT point) const;
    bool                              UpdateScrollbarHover (POINT at) { return m_tree->SetScrollbarHover (at); }
    bool                              TickScrollbars       (int64_t nowMs) { return m_tree->TickScrollbars (nowMs); }
    bool                              TryShortcutKey       (const DxuiKeyEvent & ev, bool & outHandled);
    IDxuiControl                    * GetControl           () const { return m_tree; }
    RECT                              GetBounds            () const { return m_tree->GetBounds(); }
    RECT                              GetNodeBlockRect     (const std::wstring & id) const;
    RECT                              GetNodeRowRect       (const std::wstring & id);
    int                               GetTopRow            () const { return m_tree->GetTopRow(); }
    void                              SetTopRow            (int row) { m_tree->SetTopRow (row); }
    bool                              IsInteracting        () const { return m_tree->IsInteracting(); }
    void                              RevealLocationInTree ();
    void                              RefreshTree          ();
    void                              RefreshTreeIcons     ();
    void                              ReloadChildren       (const std::wstring & id);
    void                              MoveNodes            (const HostPathMove & move);
    void                              ApplyChildChecks     ();
    void                              ExpandNode           (const std::wstring & id) { m_tree->SetRowExpanded (m_tree->FindRowById (id), true); }
    void                              SetActivityPulse     (float pulse) { m_tree->SetActivityPulse (pulse); }
    void                              ApplyNavPaneOptions  ();
    bool                              IsNavOptionOn        (CassoExplorerPrefs::NavOption option) const;

    //  Rows, for a drop and for the folders on display.
    int                   HitTestRow       (POINT client) const { return m_tree->HitTestRow (client.x, client.y); }
    const DxuiTreeNode *  GetNodeAt        (int row) const { return m_tree->GetNodeAt (row); }
    int                   GetVisibleCount  () const { return m_tree->GetVisibleCount(); }
    bool                  HasNode          (const std::wstring & id) const { return m_tree->FindRowById (id) >= 0; }
    int                   GetNodeRow       (const std::wstring & id) const { return m_tree->FindRowById (id); }
    void                  ExpandRowForDrop (int row);
    void                  SetDropRow       (int row) { m_tree->SetDropRow (row); }
    void                  ClearDropTarget  ();
    void                  ReleasePress     ();
    bool                  TryGetRenameRect (const std::wstring & id, RECT & outRect);

    bool  HandleKey           (const DxuiKeyEvent & ev) { return m_tree->OnKey (ev); }
    void  HandleFocusChanged  (bool focused) { m_tree->OnFocusChanged (focused); }

    //  Explorer's row of Cut, Copy, Paste, Rename and Delete for a folder on the disk; a drive has Copy and Paste.
    void  AddTreeIconRow      (std::vector<DxuiPopupMenuItem> & items, const std::wstring & folder, const std::wstring & id, bool drive);

private:
    //  A press on a drive's, a folder's or an image's node, which drags it
    //  once the pointer moves far enough.
    struct TreeDrag
    {
        bool      armed    = false;
        POINT     start    = {};
        Location  location;
    };

    //  A right press, whose menu opens as the button comes up, as Explorer's
    //  does. An empty id is the space below the nodes.
    struct MenuPress
    {
        bool          armed = false;
        std::wstring  id;
    };

    bool  HandleTreeMouse      (const DxuiMouseEvent & ev);
    void  ScrollTreeToRow      (int row);
    int   WalkTreeLabels       (int row, const std::wstring & path);
    int   RevealPartitionSteps (int row, const std::wstring & path, bool underCasso, bool isPartition);
    void  UpdateReadNode       (const std::wstring & id);
    void  ShowLabelTipAt       (POINT point);
    void  ShowTreeContextMenu  (int x, int y, const std::wstring & id);
    void  AddPartitionRows     (std::vector<DxuiPopupMenuItem> & items, const std::wstring & partition);
    void  AddOpenRow           (std::vector<DxuiPopupMenuItem> & items, const Location & location);
    void  AddCassoSubmenu      (std::vector<DxuiPopupMenuItem> & items, const std::wstring & image);
    void  AddCompareRows       (std::vector<DxuiPopupMenuItem> & items, const std::wstring & image);
    void  AddAppleDriveIconRow (std::vector<DxuiPopupMenuItem> & items, const Location & drive);
    void  AddRootRows          (std::vector<DxuiPopupMenuItem> & items, const Location & location, int x, int y);
    void  ShowTreeEmptyMenu    (int x, int y);
    void  AddNavPaneToggle     (std::vector<DxuiPopupMenuItem> & items, const wchar_t * label, CassoExplorerPrefs::NavOption option);

    ExplorerContext  & m_context;
    DxuiTreeView     * m_tree          = nullptr;
    DxuiInPlaceTip     m_labelTip;   // a name the splitter cuts off, shown whole over its row
    bool               m_revealPending = false;   // a node to scroll into view once the tree has a height
    TreeDrag           m_drag;
    MenuPress          m_menuPress;
    std::wstring       m_treeTipId;   // the broken image whose reason is in m_treeTipText
    std::wstring       m_treeTipText;
};