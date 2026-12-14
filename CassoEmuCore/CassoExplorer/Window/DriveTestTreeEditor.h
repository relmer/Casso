#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestTreeActions.h"
#include "CassoExplorer/Window/DriveTestServices.h"

struct ExplorerContext;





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
//  system's drag distance is dropped on a computer or on Not attached, and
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
    bool  IsDragging () const { return m_isDragging; }

    //  Whether the keys are the editor's: while renaming, every key, and
    //  F2, Delete, and the menu keys when the tree has the keyboard.
    bool  HandleKey (const DxuiKeyEvent & ev);

    //  Whether the editor used the event: the edit box's, the right button,
    //  and a drag.
    bool  HandleMouse (const DxuiMouseEvent & ev);

    //  The no-drop cursor over a place a dragged drive cannot be dropped;
    //  null for any other point.
    LPCWSTR  GetCursor (POINT point) const;

    bool  BeginRename (const std::wstring & nodeId);
    void  EndRename   (bool isCommitted);
    bool  ShowMenu    (const std::wstring & nodeId, int x, int y);
    bool  Delete      (const std::wstring & nodeId);

private:
    static constexpr const wchar_t  * kCaption       = L"Drive test";
    static constexpr int              kMenuOffsetDip = 24;

    bool  HandleRenameKey    (const DxuiKeyEvent & ev);
    bool  HandleDragMouse    (const DxuiMouseEvent & ev);
    bool  TryGetDropTarget   (POINT point, DriveMoveTarget & outTarget, int & outRow) const;
    bool  TryGetRenameRect   (const std::wstring & nodeId, RECT & outRect);
    bool  IsLabelAcceptable  () const;
    bool  ShowMenuAtKeyboard ();
    void  CancelDrag         ();
    void  FinishDrag         (POINT point);
    void  Apply              (HRESULT hr, const std::wstring & selectNodeId);
    void  MoveDriveTo        (const std::string & driveId, const DriveMoveTarget & target);
    void  MoveRunTo          (const std::string & fromDriveId, const std::string & runId, const std::string & toDriveId);
    void  AddMenuCommand     (std::vector<DxuiPopupMenuItem> & items, const std::wstring & label, const std::wstring & accelerator, bool isEnabled, std::function<void()> dispatch);
    void  AddMoveToRows      (std::vector<DxuiPopupMenuItem> & rows, const std::string & driveId);
    void  AddMoveToRunRows   (std::vector<DxuiPopupMenuItem> & rows, const std::string & driveId, const std::string & runId);
    void  AddEntryRow        (std::vector<DxuiPopupMenuItem> & items, const DriveTestMenuEntry & entry, const std::wstring & nodeId, const DriveTestSelection & selection);

    ExplorerContext                           & m_context;
    DxuiWindow                                & m_window;
    DriveTestServices                         & m_services;
    NodeFn                                      m_selectNode;
    NodeFn                                      m_onChanged;
    DxuiTreeView                              * m_tree        = nullptr;
    DxuiTextInput                             * m_box         = nullptr;
    std::vector<std::shared_ptr<DxuiCommand>>   m_menuCommands;

    std::wstring                                m_renameId;

    std::string                                 m_pressDriveId;
    POINT                                       m_pressPoint  = {};
    bool                                        m_isDragging  = false;
};
