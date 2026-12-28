#pragma once

#include "Pch.h"

class CommDataSplit;
class CommSignalGraph;





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphSplit
//
//  The serial or network log's pane under its bar: the graph, and the list
//  and hex view under it with a splitter between. It places the parts, which
//  stay children of the window. In a pane made taller the list gets taller,
//  and the graph stays at the height its lanes were set to.
//
////////////////////////////////////////////////////////////////////////////////

class CommGraphSplit : public IDxuiControl
{
public:
    CommGraphSplit (CommSignalGraph * graph, DxuiSplitter * splitter, CommDataSplit * data);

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
    CommSignalGraph  * m_graph    = nullptr;
    DxuiSplitter     * m_splitter = nullptr;
    CommDataSplit    * m_data     = nullptr;
    DxuiDpiScaler      m_scaler;
};
