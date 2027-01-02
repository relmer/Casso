#include "Pch.h"

#include "Ui/Debugger/Panes/CommGraphSplit.h"

#include "Ui/Debugger/Panes/CommSignalGraph.h"
#include "Ui/Debugger/Panes/LogOverview.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphSplit::CommGraphSplit
//
////////////////////////////////////////////////////////////////////////////////

CommGraphSplit::CommGraphSplit (
    LogOverview      * overview,
    CommSignalGraph  * graph,
    DxuiSplitter     * splitter,
    IDxuiControl     * data,
    MinimumFn          minimum) :
    m_overview (overview),
    m_graph    (graph),
    m_splitter (splitter),
    m_data     (data),
    m_minimum  (std::move (minimum))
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
    m_overview->SetVisible (IsVisible() && m_isGraphShown);
    m_graph->SetVisible    (IsVisible() && m_isGraphShown);
    m_splitter->SetVisible (IsVisible() && m_isGraphShown);
    m_data->SetVisible     (IsVisible());

    if (m_beside != nullptr)
    {
        m_beside->SetVisible (IsVisible() && m_isGraphShown);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphSplit::SetGraphShown
//
////////////////////////////////////////////////////////////////////////////////

void CommGraphSplit::SetGraphShown (bool isShown)
{
    m_isGraphShown = isShown;
    OnVisibilityChanged();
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

    return m_isGraphShown ? LogOverview::kHeightDip + first + DxuiSplitter::kSashDip + m_minimum() : m_minimum();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphSplit::OnSplitterMoved
//
////////////////////////////////////////////////////////////////////////////////

void CommGraphSplit::OnSplitterMoved (int positionDip)
{
    m_graph->SetHeightDip (positionDip - LogOverview::kHeightDip);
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
    RECT  strip  = {};
    RECT  graph  = boundsPx;
    RECT  data   = boundsPx;
    RECT  sash   = {};
    RECT  beside = {};



    SetBounds (boundsPx);
    m_scaler = scaler;

    if (!m_isGraphShown)
    {
        m_data->Layout (boundsPx, scaler);
        return;
    }

    m_splitter->SetLimitsDip   (LogOverview::kHeightDip + m_graph->GetMinimumHeightDip(), m_minimum());
    m_splitter->Layout         (boundsPx, scaler);
    m_splitter->SetPositionDip (LogOverview::kHeightDip + m_graph->GetHeightDip());

    sash         = m_splitter->GetSashRect();
    graph.bottom = std::min (sash.top, boundsPx.bottom);
    data.top     = std::min (sash.bottom, boundsPx.bottom);

    if (m_beside != nullptr)
    {
        beside      = graph;
        beside.left = graph.right - std::min ((LONG) m_besideWidth (graph.bottom - graph.top), (graph.right - graph.left) / 2);
        graph.right = beside.left - scaler.ToPx (kBesideGapDip);

        m_beside->Layout (beside, scaler);
    }

    strip        = graph;
    strip.bottom = std::min (strip.top + (LONG) scaler.ToPx (LogOverview::kHeightDip), graph.bottom);
    graph.top    = strip.bottom;

    m_overview->Layout (strip, scaler);
    m_graph->Layout    (graph, scaler);
    m_data->Layout     (data, scaler);
}
