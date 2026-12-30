#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/IDebuggerPane.h"
#include "Ui/Debugger/Panes/ILogHexRows.h"

class CommDataSplit;
class DebuggerPaneLook;
class LogHexSource;
struct DebuggerPaneParts;





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexPart
//
//  The hex view under the list of a log whose rows can have a sector's, a
//  block's or a file's bytes, with the splitter between them and the bar's
//  toggle. It displays the bytes of the selected rows, joined in the list's
//  order, or with no row selected those of the newest row that has any.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class LogHexPart
{
public:
    using ChangeFn = std::function<void ()>;

    explicit LogHexPart (const DebuggerPaneParts & parts);
    ~LogHexPart();

    //  Creates the splitter and the hex view as children of the window.
    //  `onChanged` is called when the user turns the hex view on or off or
    //  moves the splitter, before the dock is laid out again.
    void                         Create         (DxuiListView * list, int minListDip, ChangeFn onChanged);
    void                         Configure      ();

    IDxuiControl               * GetContent     () const;
    int                          GetMinimumDip  () const;
    DxuiSplitter               * GetSplitter    () const { return m_splitter; }
    DxuiHexView                * GetView        () const { return m_view; }

    bool                         IsShown        () const;
    void                         Show           (bool isShown);

    //  Sets whether the bar's toggle is on, and what it does.
    void                         ConfigureToggle (DxuiCommand & command);

    void                         Update         (const ILogHexRows & rows);

    //  ";hex=1;hexHeight=130", and back from a text with it. A text without it
    //  turns the hex view on at its first height.
    std::string                  GetOptionsText () const;
    void                         SetOptionsText (const std::string & text);

    bool                         RouteMouse     (const DxuiMouseEvent & ev);
    void                         AddMenuItems   (POINT clientPx, PaneMenuItems & items);
    bool                         Tick           (int64_t nowMs);
    void                         SetTextZoom    (float zoom);

private:
    void      OnSplitterMoved (int positionDip);
    uint32_t  GetBoxColor     (size_t color) const;
    bool      TryGetByteTipAt (POINT clientPx, DxuiTip & tip) const;

    DxuiWindow                      & m_window;
    IPaneLayout                     & m_layout;
    IPaneRouting                    & m_routing;
    IPaneFocus                      & m_focus;
    IPaneTips                       & m_tips;
    const DebuggerPaneLook          & m_look;
    ChangeFn                          m_onChanged;
    DxuiListView                    * m_list     = nullptr;
    DxuiSplitter                    * m_splitter = nullptr;
    DxuiHexView                     * m_view     = nullptr;
    std::unique_ptr<CommDataSplit>    m_split;
    std::unique_ptr<LogHexSource>     m_source;
    bool                              m_isDue    = true;
    ILogHexRows::Stamp                m_stamp;
    std::vector<int>                  m_selected;
};
