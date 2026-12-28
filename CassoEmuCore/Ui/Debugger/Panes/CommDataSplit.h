#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/IDebuggerPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommDataSplit
//
//  A log's list, and the hex view under it with a splitter between them. In
//  the serial and network logs they are under the graph. It places the
//  three, which stay children of the window. In a pane made taller the list
//  gets taller, and the hex view stays at the height it was set to.
//
////////////////////////////////////////////////////////////////////////////////

class CommDataSplit : public IDxuiControl
{
public:
    static constexpr int  kDefaultHexDip = 130;
    static constexpr int  kMinHexDip     = 60;

    CommDataSplit (DxuiListView * list, DxuiSplitter * splitter, DxuiHexView * hex, int minListDip);

    void                SetHexShown         (bool isShown);
    bool                IsHexShown          () const { return m_isHexShown; }
    void                SetHexDip           (int dip) { m_hexDip = std::max (dip, kMinHexDip); }
    int                 GetHexDip           () const { return m_hexDip; }

    //  The least height the parts fit in.
    int                 GetMinimumDip       () const;

    //  The splitter at a new place, from its drag or its keys.
    void                OnSplitterMoved     (int positionDip);

    //  The splitter's drag, then the hex view's: a drag in it has its events
    //  until it ends, and a press or the wheel goes to it when over it.
    bool                RouteMouse          (const DxuiMouseEvent & ev, IPaneLayout & layout, IPaneFocus & focus, IPaneTips & tips);

    //  Copy and Select all, for a menu over the hex view.
    void                AddMenuItems        (POINT clientPx, IPaneLayout & layout, PaneMenuItems & items);

    void                Layout              (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void                Paint               (IDxuiPainter &, IDxuiTextRenderer &, const IDxuiTheme &) override {}
    void                OnVisibilityChanged () override;
    DxuiAccessibleRole  GetAccessibleRole   () const override { return DxuiAccessibleRole::Panel; }

private:
    int   GetExtentDip () const;

    DxuiListView   * m_list       = nullptr;
    DxuiSplitter   * m_splitter   = nullptr;
    DxuiHexView    * m_hex        = nullptr;
    int              m_minListDip = 0;
    int              m_hexDip     = kDefaultHexDip;
    bool             m_isHexShown = true;
    DxuiDpiScaler    m_scaler;
};
