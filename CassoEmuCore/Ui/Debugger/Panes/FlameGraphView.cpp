#include "Pch.h"

#include "Ui/Debugger/Panes/FlameGraphView.h"


#include "Core/TextEncoding.h"
#include "Ui/Debugger/DebuggerStatusText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FlameGraphView::SetData
//
//  A snapshot of a running machine has no profile; the last one read stays.
//  A new tree has another node order, so the zoom and a click waiting for
//  its second move to the node with the same routines from Top level down;
//  with none, the zoom goes back to Top level and the click is dropped.
//
////////////////////////////////////////////////////////////////////////////////

void FlameGraphView::SetData (const std::optional<ProfileData> & profile)
{
    std::vector<uint64_t>  zoomPath;
    std::vector<uint64_t>  clickPath;
    std::vector<uint64_t>  selectedPath;
    std::optional<size_t>  clicked;
    std::optional<size_t>  zoomed;



    if (!profile.has_value())
    {
        return;
    }

    zoomPath = GetPath (m_tree, m_routines, m_zoom);

    if (m_selected.has_value())
    {
        selectedPath = GetPath (m_tree, m_routines, *m_selected);
    }

    if (m_click.has_value())
    {
        clickPath = GetPath (m_tree, m_routines, m_click->node);
    }

    m_tree     = profile->tree;
    m_routines = profile->routines;
    m_topTip   = profile->GetTopLevelTip();
    zoomed     = FindPath (m_tree, m_routines, zoomPath);
    clicked    = FindPath (m_tree, m_routines, clickPath);
    m_selected = m_selected.has_value() ? FindPath (m_tree, m_routines, selectedPath) : std::nullopt;

    m_view = (zoomed.has_value() || m_zoom == 0) ? m_view : kWholeView;
    m_zoom = zoomed.value_or (0);

    if (m_click.has_value() && clicked.has_value())
    {
        m_click->node = *clicked;
    }
    else
    {
        m_click.reset();
    }

    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlameGraphView::GetPath
//
//  The routines from Top level down to node, each its address and kind;
//  empty for a node past the tree's end. A node's caller is the nearest
//  node before it one level up.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<uint64_t> FlameGraphView::GetPath (const std::vector<ProfileTreeEntry> & tree, const std::vector<ProfileRoutineEntry> & routines, size_t node)
{
    std::vector<uint64_t>  path;
    int                    depth = 0;



    if (node >= tree.size())
    {
        return path;
    }

    depth = tree[node].depth;

    for (size_t i = node + 1; i > 0 && depth >= 0; i--)
    {
        const ProfileTreeEntry  & entry = tree[i - 1];

        if (entry.depth == depth && entry.routine < routines.size())
        {
            path.push_back (routines[entry.routine].GetKey());
            depth--;
        }
    }

    std::ranges::reverse (path);
    return path;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlameGraphView::FindPath
//
//  The node whose routines from Top level down are path; none for an empty
//  path or one the tree no longer has.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> FlameGraphView::FindPath (const std::vector<ProfileTreeEntry> & tree, const std::vector<ProfileRoutineEntry> & routines, const std::vector<uint64_t> & path)
{
    for (size_t i = 0; i < tree.size() && !path.empty(); i++)
    {
        if (tree[i].depth + 1 == (int) path.size() && GetPath (tree, routines, i) == path)
        {
            return i;
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlameGraphView::SetZoom
//
////////////////////////////////////////////////////////////////////////////////

void FlameGraphView::SetZoom (size_t node)
{
    m_zoom = (node < m_tree.size()) ? node : 0;
    m_view = kWholeView;

    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlameGraphView::SetView
//
////////////////////////////////////////////////////////////////////////////////

void FlameGraphView::SetView (const View & view)
{
    m_view = view;

    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlameGraphView::ZoomAround
//
//  The place under x stays under it, except where the view is at an edge of
//  the graph.
//
////////////////////////////////////////////////////////////////////////////////

FlameGraphView::View FlameGraphView::ZoomAround (int x, double factor) const
{
    double  width = std::max (1.0, (double) (m_boundsDip.right - m_boundsDip.left));
    double  place = std::clamp (((double) x - (double) m_boundsDip.left) / width, 0.0, 1.0);
    double  span  = m_view.second - m_view.first;
    double  next  = std::clamp (span * factor, kMinView, 1.0);
    double  first = std::clamp (m_view.first + place * (span - next), 0.0, 1.0 - next);



    return (next >= 1.0) ? kWholeView : View { first, first + next };
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlameGraphView::Pan
//
////////////////////////////////////////////////////////////////////////////////

FlameGraphView::View FlameGraphView::Pan (double share) const
{
    double  span  = m_view.second - m_view.first;
    double  first = std::clamp (m_view.first + share * span, 0.0, 1.0 - span);



    return View { first, first + span };
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlameGraphView::LayoutBars
//
//  The tree is depth first, so a node's parent is the last node before it a
//  level up, and its callees are the nodes after it a level down until one
//  at its level or above. The places are doubles until a bar is cut to the
//  view, since the graph can be far wider than the view.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<FlameGraphView::Bar> FlameGraphView::LayoutBars (
    const std::vector<ProfileTreeEntry>  & tree,
    size_t                                 zoom,
    float                                  left,
    float                                  width,
    const View                           & view)
{
    struct Span
    {
        size_t  node  = 0;
        int     row   = 0;
        double  x     = 0.0;
        double  width = 0.0;
    };

    std::vector<Bar>                  bars;
    std::vector<int>                  parents (tree.size(), -1);
    std::vector<std::vector<size_t>>  callees (tree.size());
    std::vector<size_t>               open;
    std::vector<size_t>               chain;
    std::vector<Span>                 pending;
    int                               above   = 0;
    double                            whole   = (double) width / (view.second - view.first);
    double                            right   = (double) left + (double) width;



    if (zoom >= tree.size() || width <= 0.0f)
    {
        return bars;
    }

    for (size_t i = 0; i < tree.size(); i++)
    {
        while (!open.empty() && tree[open.back()].depth >= tree[i].depth)
        {
            open.pop_back();
        }

        if (!open.empty())
        {
            parents[i] = (int) open.back();
            callees[open.back()].push_back (i);
        }

        open.push_back (i);
    }

    for (int node = parents[zoom]; node >= 0; node = parents[(size_t) node])
    {
        chain.push_back ((size_t) node);
    }

    for (size_t i = chain.size(); i-- > 0;)
    {
        bars.push_back (Bar { chain[i], above++, left, width });
    }

    pending.push_back (Span { zoom, above, (double) left - view.first * whole, whole });

    while (!pending.empty())
    {
        Span    span = pending.back();
        double  x    = span.x;
        double  from = std::max (span.x, (double) left);
        double  to   = std::min (span.x + span.width, right);

        pending.pop_back();
        bars.push_back (Bar { span.node, span.row, (float) from, (float) (to - from) });

        for (size_t callee : callees[span.node])
        {
            double  share = (tree[span.node].total != 0) ? span.width * (double) tree[callee].total / (double) tree[span.node].total : 0.0;

            if (share >= 1.0 && x < right && x + share > (double) left)
            {
                pending.push_back (Span { callee, span.row + 1, x, share });
            }

            x += share;
        }
    }

    return bars;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlameGraphView::GetRoutineColor
//
//  Mid-tones, light enough for dark text and dark enough for the light theme's
//  page around them. The first eight are for eight routines only, and the
//  second eight are shared by the rest.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t FlameGraphView::GetRoutineColor (size_t routine)
{
    static constexpr size_t                    kFirst  = 8;
    static constexpr std::array<uint32_t, 16>  kColors =
    {
        0xFF5B9BD5, 0xFFED9A4C, 0xFF6DBE6D, 0xFFB884D6, 0xFFE3C55A, 0xFFE07070, 0xFF56C3B6, 0xFFD784B0,
        0xFF8C8CE0, 0xFFA9B84C, 0xFFC99A6E, 0xFF5FA8B8, 0xFFF0A898, 0xFF8FB58A, 0xFFA58BA8, 0xFF98C4D8,
    };



    return kColors[(routine < kFirst) ? routine : kFirst + routine % (kColors.size() - kFirst)];
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlameGraphView::FindBarAt
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> FlameGraphView::FindBarAt (POINT point) const
{
    float  row = m_scaler.ToPxf ((float) kRowDip);



    for (size_t i = 0; i < m_bars.size(); i++)
    {
        const Bar  & bar = m_bars[i];
        float        top = GetRowTop (bar.row);

        if ((float) point.x >= bar.x && (float) point.x < bar.x + bar.width && (float) point.y >= top && (float) point.y < top + row)
        {
            return i;
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlameGraphView::TryGetTipAt
//
//  The routine, its own and its total cycles with their shares of the
//  whole profile, and its calls.
//
////////////////////////////////////////////////////////////////////////////////

bool FlameGraphView::TryGetTipAt (POINT point, std::wstring & text) const
{
    std::optional<size_t>      bar  = FindBarAt (point);
    const ProfileTreeEntry   * node = nullptr;
    double                     all  = 0.0;



    if (!m_visible || !bar.has_value())
    {
        return false;
    }

    node = &m_tree[m_bars[*bar].node];
    all  = std::max (1.0, (double) m_tree[0].total);

    text = std::format (L"{}\nSelf: {} cycles ({:.1f}%)\nTotal: {} cycles ({:.1f}%)\nCalls: {}",
                        TextEncoding::NarrowToWide ((m_routines[node->routine].kind == RoutineKind::Top) ? m_topTip : (m_tipHead ? m_tipHead (m_routines[node->routine]) : m_routines[node->routine].GetTipHead())),
                        DebuggerStatusText::FormatCount (node->self), 100.0 * (double) node->self / all,
                        DebuggerStatusText::FormatCount (node->total), 100.0 * (double) node->total / all, DebuggerStatusText::FormatCount (node->calls));
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlameGraphView::Layout
//
////////////////////////////////////////////////////////////////////////////////

void FlameGraphView::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    m_boundsDip = boundsPx;
    m_scaler    = scaler;

    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlameGraphView::Relayout
//
////////////////////////////////////////////////////////////////////////////////

void FlameGraphView::Relayout()
{
    m_bars = LayoutBars (m_tree, m_zoom, (float) m_boundsDip.left, (float) (m_boundsDip.right - m_boundsDip.left), m_view);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlameGraphView::FindRoutineAt
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> FlameGraphView::FindRoutineAt (POINT point) const
{
    std::optional<size_t>  bar = FindBarAt (point);



    return bar.has_value() ? std::optional<size_t> (m_tree[m_bars[*bar].node].routine) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlameGraphView::GetRowTop
//
////////////////////////////////////////////////////////////////////////////////

float FlameGraphView::GetRowTop (int row) const
{
    return (float) m_boundsDip.top + m_scaler.ToPxf ((float) kRowDip) * (float) row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlameGraphView::Paint
//
//  Each bar a pixel short of its row and of its neighbor, so the bars stay
//  apart, with its routine's name where it fits.
//
////////////////////////////////////////////////////////////////////////////////

void FlameGraphView::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    DxuiFontHandle  font  = theme.BodyFont();
    float           row   = m_scaler.ToPxf ((float) kRowDip);
    float           label = m_scaler.ToPxf ((float) kLabelDip);
    float           pad   = m_scaler.ToPxf (4.0f);
    std::wstring    name;
    HRESULT         hr    = S_OK;



    if (!m_visible || m_boundsDip.right <= m_boundsDip.left)
    {
        return;
    }

    painter.PushClip ((float) m_boundsDip.left, (float) m_boundsDip.top, (float) (m_boundsDip.right - m_boundsDip.left), (float) (m_boundsDip.bottom - m_boundsDip.top));

    for (const Bar & bar : m_bars)
    {
        float     top     = GetRowTop (bar.row);
        size_t    routine = m_tree[bar.node].routine;
        uint32_t  fill    = GetRoutineColor (m_routines[routine].colorIndex.value_or (routine));

        if (top >= (float) m_boundsDip.bottom)
        {
            continue;
        }

        painter.FillRect (bar.x, top, std::max (1.0f, bar.width - 1.0f), row - 1.0f, fill);

        if (bar.width < label)
        {
            continue;
        }

        name = TextEncoding::NarrowToWide (m_routines[routine].GetName());

        hr = text.PushClipRect (bar.x, top, bar.width - 1.0f, row - 1.0f);
        IGNORE_RETURN_VALUE (hr, S_OK);

        hr = text.DrawString (name.c_str(), bar.x + pad, top, bar.width - 2.0f * pad, row - 1.0f,
                              DxuiColor::ChooseInkFor (fill, 0xFF101010, 0xFFF8F8F8), m_scaler.ToPxf (font.sizeDip), font.face,
                              DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        IGNORE_RETURN_VALUE (hr, S_OK);

        hr = text.PopClipRect();
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    //  The clicked routine's other bars in a white ring, with a dark line
    //  inside it, so the ring is visible on a pale bar too; then the clicked
    //  bar in marching dashes over them.
    for (const Bar & bar : m_bars)
    {
        bool   isOther = m_selected.has_value() && *m_selected != bar.node && m_tree[bar.node].routine == m_tree[*m_selected].routine;
        float  ring    = std::max (1.0f, std::round (m_scaler.ToPxf (kOtherRingDip)));
        float  inner   = std::max (1.0f, std::round (m_scaler.ToPxf (1.0f)));
        float  width   = std::max (1.0f, bar.width - 1.0f);



        if (isOther)
        {
            painter.OutlineRect (bar.x + ring * 0.5f, GetRowTop (bar.row) + ring * 0.5f, std::max (1.0f, width - ring), row - 1.0f - ring, ring, kOtherRingArgb);
            painter.OutlineRect (bar.x + ring + inner * 0.5f, GetRowTop (bar.row) + ring + inner * 0.5f, std::max (1.0f, width - 2.0f * ring - inner),
                                 std::max (1.0f, row - 1.0f - 2.0f * ring - inner), inner, kOtherLineArgb);
        }
    }

    for (const Bar & bar : m_bars)
    {
        float  thick = std::max (1.0f, std::round (m_scaler.ToPxf (2.0f)));

        if (m_selected == bar.node)
        {
            (void) DxuiMarquee::DrawRect (painter, bar.x + thick * 0.5f, GetRowTop (bar.row) + thick * 0.5f, std::max (1.0f, bar.width - 1.0f - thick), row - 1.0f - thick,
                                          m_scaler.ToPxf (DxuiMarquee::kDashDip), thick, m_nowMs);
        }
    }

    painter.PopClip();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlameGraphView::Animate
//
//  The clicked bar's dashes march while it is in view.
//
////////////////////////////////////////////////////////////////////////////////

bool FlameGraphView::Animate (int64_t nowMs)
{
    m_nowMs = nowMs;

    return m_visible && m_selected.has_value();
}






//
//  FlameGraphView::OnMouse
//
//  A second click within the system's double-click time and distance of the
//  first goes to the routine the first was on; otherwise a click zooms.
//
////////////////////////////////////////////////////////////////////////////////

bool FlameGraphView::OnMouse (const DxuiMouseEvent & ev)
{
    std::optional<size_t>        bar      = FindBarAt (ev.positionDip);
    ULONGLONG                    now      = GetTickCount64();
    bool                         isDouble = false;
    size_t                       node     = 0;
    const ProfileRoutineEntry  * routine  = nullptr;



    if (ev.kind != DxuiMouseEventKind::Up || ev.button != DxuiMouseButton::Left || !bar.has_value())
    {
        return false;
    }

    isDouble = m_click.has_value() && now - m_click->time <= (ULONGLONG) DxuiSystemSettings::Instance().GetDoubleClickMs() &&
               std::abs (ev.positionDip.x - m_click->at.x) <= DxuiSystemSettings::Instance().GetDoubleClickSizePx().cx &&
               std::abs (ev.positionDip.y - m_click->at.y) <= DxuiSystemSettings::Instance().GetDoubleClickSizePx().cy;

    node = m_bars[*bar].node;

    if (isDouble)
    {
        m_click.reset();
        SetZoom (node);

        if (m_onZoom)
        {
            m_onZoom (node);
        }

        return true;
    }

    routine    = &m_routines[m_tree[node].routine];
    m_click    = Click { now, ev.positionDip, node };
    m_selected = node;

    if (m_select)
    {
        m_select (m_tree[node].routine);
    }

    if (routine->procedure != nullptr && m_activateProcedure)
    {
        m_activateProcedure (*routine->procedure);
    }
    else if (routine->procedure == nullptr && routine->kind != RoutineKind::Top && m_activate)
    {
        m_activate (routine->GetAt());
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlameGraphView::GetZoomX
//
////////////////////////////////////////////////////////////////////////////////

int FlameGraphView::GetZoomX() const
{
    auto  bar = std::ranges::find_if (m_bars, [this] (const Bar & each) { return m_selected == each.node; });



    return (bar != m_bars.end()) ? (int) (bar->x + bar->width / 2.0f) : (m_boundsDip.left + m_boundsDip.right) / 2;
}
