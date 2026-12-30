#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestTreeActions.h"
#include "CassoExplorer/Window/DriveTestServices.h"

struct ExplorerContext;
struct RunDropTarget;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor
//
//  The drive test window's changes to its tree, wired to input: rename in
//  place, the context menu, delete with a confirmation, and drag and drop of
//  a drive. The rules are DriveTestTreeActions'; this class has the edit box,
//  the menu, the confirmation, and the drag.
//
//  F2 renames the selected computer or drive in a text box over its label.
//  Enter commits a label that is not empty, Escape cancels, and a press
//  outside the box commits a label that is not empty and cancels otherwise.
//  The Menu key and Shift+F10 open the menu of the selected node at its
//  label, and a right-click opens the menu of the node under it. Delete does
//  what the menu's Delete does. A drive that is pressed and dragged past the
//  system's drag distance is dropped on a computer or on Not attached, and a
//  run on another drive, a disk, or a side of a disk. Several runs can be
//  selected and dragged, and their menu has what can be done with all of them.
//  Escape cancels the drag.
//
//  Each change is saved by the rules. Then the window rebuilds its tree and
//  pages and selects the node the change affected.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestTreeEditor
{
public:
    using NodeFn = std::function<void (const std::wstring & nodeId)>;

    static constexpr int  kRenameEdgeDip = 8;

    DriveTestTreeEditor (ExplorerContext & context, DxuiWindow & window, DriveTestServices & services, NodeFn selectNode, NodeFn onChanged);
    ~DriveTestTreeEditor();

    //  Makes the edit box, above the tree.
    void  Create (DxuiTreeView & tree);

    //  Places the edit box over its label again after the window is laid
    //  out. Does nothing before Create.
    void  Layout();

    bool  IsRenaming () const { return !m_renameId.empty(); }
    bool  IsDragging () const { return m_tree != nullptr && m_tree->IsDragging(); }

    //  Whether the keys are the editor's: while renaming, every key, and
    //  F2, Delete, and the menu keys when the tree has the keyboard.
    bool  HandleKey (const DxuiKeyEvent & ev);

    //  Whether the editor used the event: the edit box's.
    bool  HandleMouse (const DxuiMouseEvent & ev);

    bool  BeginRename (const std::wstring & nodeId);
    void  EndRename   (bool isCommitted);
    bool  Delete      (const std::wstring & nodeId);

private:
    static constexpr const wchar_t  * kCaption       = L"Casso Drive Test";

    std::vector<DxuiPopupMenuItem>  GetMenuRows (const std::wstring & nodeId);

    //  The selected runs when the node is one of several, or the node's run.
    std::vector<DriveTestSelection>  GetSelectedRuns (const std::wstring & nodeId) const;

    bool           HandleRenameKey   (const DxuiKeyEvent & ev);
    bool           CanDrag           (const std::wstring & nodeId) const;
    bool           TryGetDropTarget  (const std::wstring & draggedId, const std::wstring & overId, DriveMoveTarget & outTarget, std::wstring & outNodeId) const;
    bool           TryGetRunTarget   (const std::wstring & draggedId, const std::wstring & overId, RunDropTarget & outTarget) const;
    void           Drop              (const std::wstring & draggedId, const std::wstring & targetId);
    bool           TryGetRenameRect  (const std::wstring & nodeId, RECT & outRect);
    bool           IsLabelAcceptable () const;
    void           Apply             (HRESULT hr, const std::wstring & selectNodeId);
    void           MoveDriveTo       (const std::string & driveId, const DriveMoveTarget & target);
    void           MoveRuns          (const DriveTestSelection & selection, const std::vector<std::string> & runIds, const std::string & toDriveId);
    void           ReplaceDrive      (const std::string & driveId, const ComputerDriveOption & option);
    DxuiCommand  & AddMenuCommand    (std::vector<DxuiPopupMenuItem> & items, const std::wstring & label, const std::wstring & accelerator, bool isEnabled, std::function<void()> dispatch);
    void           ChooseDisk        (const std::wstring & nodeId, const DriveTestSelection & selection);
    void           AddMoveToRows     (std::vector<DxuiPopupMenuItem> & rows, const std::string & driveId);
    void           DropRuns          (const std::vector<DriveTestSelection> & selected, const RunDropTarget & target);
    void           MoveSelected      (const std::vector<DriveTestSelection> & selected, const std::string & toDriveId);
    bool           DeleteSelected    (const std::vector<DriveTestSelection> & selected);
    void           SwapSides         (const std::wstring & nodeId, const DriveTestSelection & selection);
    void           AddSelectedRows   (std::vector<DxuiPopupMenuItem> & items, const std::wstring & nodeId, const std::vector<DriveTestSelection> & selected);
    void           AddRunMoveRows    (std::vector<DxuiPopupMenuItem> & rows, const DriveTestSelection & selection, const std::vector<std::string> & runIds);
    void           AddReplaceRows    (std::vector<DxuiPopupMenuItem> & rows, const std::string & driveId);
    void           AddSubmenu        (std::vector<DxuiPopupMenuItem> & items, const DriveTestMenuEntry & entry, std::vector<DxuiPopupMenuItem> rows);
    void           AddEntryRow       (std::vector<DxuiPopupMenuItem> & items, const DriveTestMenuEntry & entry, const std::wstring & nodeId, const DriveTestSelection & selection);

    ExplorerContext                           & m_context;
    DxuiWindow                                & m_window;
    DriveTestServices                         & m_services;
    NodeFn                                      m_selectNode;
    NodeFn                                      m_onChanged;
    DxuiTreeView                              * m_tree        = nullptr;
    DxuiTextInput                             * m_box         = nullptr;
    std::vector<std::shared_ptr<DxuiCommand>>   m_menuCommands;

    std::wstring                                m_renameId;
};
