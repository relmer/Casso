#pragma once

#include "Pch.h"
#include "Core/DxuiEvents.h"
#include "Core/DxuiPointerPath.h"
#include "Window/IDxuiHostClient.h"


class DxuiTextInput;
class IDxuiControl;
struct DxuiContextMenuRequest;
struct DxuiPopupMenuItem;





////////////////////////////////////////////////////////////////////////////////
//
//  IDxuiMouseRouterHost
//
//  What DxuiMouseRouter calls in its window: the modal overlay, the dialog's
//  press focus, the window's input filters, its own text box menu and its
//  control tree, and the paint batch around each event.
//
////////////////////////////////////////////////////////////////////////////////

class IDxuiMouseRouterHost
{
public:
    virtual ~IDxuiMouseRouterHost() = default;

    virtual IDxuiControl &  GetMouseRoot          ()                              = 0;
    virtual HWND            GetMouseHwnd          () const                        = 0;
    virtual bool            RouteOverlayMouse     (const DxuiMouseEvent & ev)     = 0;   // false when no overlay is up
    virtual void            FocusPressedControl   (POINT clientPx)                = 0;
    virtual bool            RouteFilteredMouse    (const DxuiMouseEvent & ev)     = 0;
    virtual void            HideFocusCue          ()                              = 0;   // a mouse button was pressed
    virtual void            BeginMouseBatch       ()                              = 0;
    virtual void            EndMouseBatch         ()                              = 0;
    virtual void            InvalidateForMouse    ()                              = 0;
    virtual void            ShowContextMenu       (std::vector<DxuiPopupMenuItem> items, POINT atPx) = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiMouseRouter
//
//  Turns the window's mouse messages into DxuiMouseEvents for its control
//  tree. The controls under the pointer are tracked, so each one the
//  pointer leaves, and each on the path when the pointer leaves the window,
//  gets a move to kNowherePx and a Leave event.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiMouseRouter
{
public:
    static constexpr int  kNowherePx = DxuiPointerPath::kNowherePx;

    explicit DxuiMouseRouter (IDxuiMouseRouterHost & host) : m_host (host) {}

    DxuiMessageResult  OnButton (DxuiMouseEventKind kind, DxuiMouseButton button, LPARAM lParam);
    DxuiMessageResult  OnMove   (WPARAM wParam, LPARAM lParam);
    DxuiMessageResult  OnWheel  (WPARAM wParam, LPARAM lParam, bool horizontal);

    //  Whether the window's controls use the middle button, so its presses,
    //  drags and releases are events. By default it does nothing.
    void  SetMiddleButtonUsed (bool isUsed)  { m_isMiddleUsed = isUsed; }
    bool  IsMiddleButtonUsed  () const       { return m_isMiddleUsed; }

    //  The pointer left the client area: the controls get a Leave event, at a
    //  point outside every control, so hover, tips and previews end. Not
    //  while the left button is down, since a drag goes on outside.
    void  SendMouseLeave (bool hasCapture = true);

    //  The controls under the pointer sent the pointer away, as when it
    //  leaves the window, so a hover behind something drawn over them ends.
    void  ClearPointerPath()  { UpdatePointerPath (POINT { kNowherePx, kNowherePx }, true); }

    //  The front-most visible text box under a point among the controls under
    //  `node`, or null.
    static DxuiTextInput *  FindTextBoxAt (const IDxuiControl & node, POINT clientPx);

    //  The menu of the deepest visible control under the request's point
    //  that has one: its rows and where it opens. False when none has one.
    static bool  TryGetContextMenuIn (IDxuiControl                   & control,
                                      const DxuiContextMenuRequest   & request,
                                      std::vector<DxuiPopupMenuItem> & outItems,
                                      POINT                          & outAt);

private:
    DxuiMessageResult  Dispatch          (DxuiMouseEventKind kind, DxuiMouseButton button, int x, int y, float wheelDelta, bool wheelHorizontal = false);
    void               UpdatePointerPath (POINT clientPx, bool leftWindow);

    static bool  ShowScrollbarMenuIn (IDxuiControl & control, HWND hwnd, POINT clientPx);

    IDxuiMouseRouterHost  & m_host;
    DxuiPointerPath         m_pointerPath;          // the controls under the pointer, outermost first
    bool                    m_wheelCtrl    = false;    // Ctrl, by the flags of the wheel message being dispatched
    bool                    m_isMiddleUsed = false;
};
