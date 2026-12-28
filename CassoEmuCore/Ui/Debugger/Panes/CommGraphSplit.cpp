#include "Pch.h"

#include "Ui/Debugger/Panes/CommGraphSplit.h"

#include "Ui/Debugger/Panes/CommDataSplit.h"
#include "Ui/Debugger/Panes/CommSignalGraph.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphSplit::CommGraphSplit
//
////////////////////////////////////////////////////////////////////////////////

CommGraphSplit::CommGraphSplit (
    CommSignalGraph  * graph,
    DxuiSplitter     * splitter,
    CommDataSplit    * data) :
    m_graph    (graph),
    m_splitter (splitter),
    m_data     (data)
{
    m_splitter->SetOrientation (DxuiSplitter::Orientation::Horizontal);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphSplit::OnVisibilityChanged
//
////////////////////////////////////////////////////////////////////////////////

void CommGraphSplit::OnVisibilityChanged()
{
    m_graph->SetVisible    (IsVisible());
    m_splitter->SetVisible (IsVisible());
    m_data->SetVisible     (IsVisible());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphSplit::GetMinimumDip
//
////////////////////////////////////////////////////////////////////////////////

int CommGraphSplit::GetMinimumDip() const
{
    int  first = m_graph->GetHeightDip();



    if (m_graph->GetLaneDip() > (float) CommSignalGraph::kLaneDip)
    {
        first = m_graph->GetNaturalHeightDip();
    }

    return first + DxuiSplitter::kSashDip + m_data->GetMinimumDip();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphSplit::OnSplitterMoved
//
////////////////////////////////////////////////////////////////////////////////

void CommGraphSplit::OnSplitterMoved (int positionDip)
{
    m_graph->SetHeightDip (positionDip);
    Layout (RECT (m_boundsDip), m_scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphSplit::Layout
//
//  The splitter's bounds are the whole area. Where the parts don't fit, the
//  graph's lanes are drawn shorter, down to their least height.
//
////////////////////////////////////////////////////////////////////////////////

void CommGraphSplit::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    RECT  graph = boundsPx;
    RECT  data  = boundsPx;
    RECT  sash  = {};



    SetBounds (boundsPx);
    m_scaler = scaler;

    m_splitter->SetLimitsDip   (m_graph->GetMinimumHeightDip(), m_data->GetMinimumDip());
    m_splitter->Layout         (boundsPx, scaler);
    m_splitter->SetPositionDip (m_graph->GetHeightDip());

    sash         = m_splitter->GetSashRect();
    graph.bottom = std::min (sash.top, boundsPx.bottom);
    data.top     = std::min (sash.bottom, boundsPx.bottom);

    m_graph->Layout (graph, scaler);
    m_data->Layout  (data, scaler);
}
