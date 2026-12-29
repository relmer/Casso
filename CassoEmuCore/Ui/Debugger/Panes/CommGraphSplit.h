#pragma once

#include "Pch.h"

class CommSignalGraph;
class LogOverview;





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphSplit
//
//  The pane of a log with a graph, under its bar: a strip with the whole
//  timeline, the graph, another part at their right end if it has one, and the
//  list and its hex view under them with a splitter between. It places the parts, which stay children of
//  the window. In a pane made taller the list gets taller,
//  and the graph stays at the height its lanes were set to.
//
////////////////////////////////////////////////////////////////////////////////

class CommGraphSplit : public IDxuiControl
{
public:
    using MinimumFn = std::function<int ()>;
    using WidthFn   = std::function<int (int heightPx)>;

    //  `data` is the part under the graph, and `minimum` returns its least
    //  height.
    CommGraphSplit (LogOverview * overview, CommSignalGraph * graph, DxuiSplitter * splitter, IDxuiControl * data, MinimumFn minimum);

    //  A part at the right end of the graph, as tall as it, the width the
    //  function returns for that height, up to half the pane.
    void                SetBeside           (IDxuiControl * beside, WidthFn width) { m_beside = beside; m_besideWidth = std::move (width); }

    //  Hides the graph, its strip, the part beside them, and the splitter, or
    //  shows them.
    void                SetGraphShown       (bool isShown);

    //  The least height the parts fit in. The graph's part of it is the
    //  graph's height, or its natural height when that is less.
    int                 GetMinimumDip       () const;

    //  The splitter at a new place, from its drag or its keys.
    void                OnSplitterMoved     (int positionDip);

    void                Layout              (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void                Paint               (IDxuiPainter &, IDxuiTextRenderer &, const IDxuiTheme &) override {}
    void                OnVisibilityChanged () override;
    DxuiAccessibleRole  GetAccessibleRole   () const override { return DxuiAccessibleRole::Panel; }

private:
    static constexpr int  kBesideGapDip = 8;

    LogOverview      * m_overview     = nullptr;
    CommSignalGraph  * m_graph        = nullptr;
    DxuiSplitter     * m_splitter     = nullptr;
    IDxuiControl     * m_data         = nullptr;
    IDxuiControl     * m_beside       = nullptr;
    MinimumFn          m_minimum;
    WidthFn            m_besideWidth;
    bool               m_isGraphShown = true;
    DxuiDpiScaler      m_scaler;
};
