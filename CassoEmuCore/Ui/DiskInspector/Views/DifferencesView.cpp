#include "Pch.h"

#include "Ui/DiskInspector/Views/DifferencesView.h"





static constexpr LPCWSTR  s_kpszOptions[] = { L"Sync widths and counts", L"Volume numbers", L"Dates" };





////////////////////////////////////////////////////////////////////////////////
//
//  DifferencesView::DifferencesView
//
////////////////////////////////////////////////////////////////////////////////

DifferencesView::DifferencesView (InspectorViewContext & context, ComparisonSession & session) :
    InspectorTableView (context),
    m_session          (session)
{
    SetColumns (ComparisonText::GetColumns());
    SetOnSort  ([this] (int column) { OnSort (column); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DifferencesView::Refresh
//
////////////////////////////////////////////////////////////////////////////////

void DifferencesView::Refresh()
{
    m_counts = ComparisonText::CountGroups (m_session.GetListed());
    SetRows (ComparisonText::BuildRows (m_session.GetListed(), m_mask, m_sortColumn, m_isDescending,
                                        m_session.HasResult() ? m_session.GetResult().names : SideNames()));
    FitColumnsToContent();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DifferencesView::GetDifference
//
////////////////////////////////////////////////////////////////////////////////

const Difference * DifferencesView::GetDifference (const TableRow & row) const
{
    const vector<Difference> &  listed = m_session.GetListed();



    return (row.finding >= 0 && row.finding < static_cast<int> (listed.size())) ? &listed[row.finding] : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DifferencesView::OnMouse
//
//  A click on a group toggles it in the filter; a click on an option turns
//  it on or off.
//
////////////////////////////////////////////////////////////////////////////////

bool DifferencesView::OnMouse (const DxuiMouseEvent & ev)
{
    bool  isHandled = false;
    int   id        = 0;



    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left)
    {
        if (m_pills.TryHitFilter (ev.positionDip, id))
        {
            m_mask   ^= (1u << id);
            isHandled = true;
            Refresh();
        }
        else if (m_pills.TryHitOption (ev.positionDip, id))
        {
            ToggleOption (id);
            isHandled = true;
        }
    }

    if (!isHandled)
    {
        isHandled = InspectorTableView::OnMouse (ev);
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DifferencesView::GetTopHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int DifferencesView::GetTopHeightPx() const
{
    return (m_topHeightPx > 0) ? m_topHeightPx : m_scaler.ToPx (2 * kRowDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DifferencesView::PaintTop
//
//  After "Show", a filter pill per group that has differences, with its
//  count, one filtered out drawn without its fill; with none, a line in
//  their place. After "Ignore", the three options, each filled while on.
//
////////////////////////////////////////////////////////////////////////////////

void DifferencesView::PaintTop (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const RECT & top)
{
    FlowPills (text);

    m_pills.Paint (painter, text, theme, m_scaler, top, m_session.IsBusy() ? L"Comparing" : L"No differences");
}





////////////////////////////////////////////////////////////////////////////////
//
//  DifferencesView::OnSort
//
//  A second click on the same column reverses it.
//
////////////////////////////////////////////////////////////////////////////////

void DifferencesView::OnSort (int column)
{
    m_isDescending = (column == m_sortColumn) ? !m_isDescending : false;
    m_sortColumn   = column;

    SetSortIndicator (m_sortColumn, m_isDescending);
    Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DifferencesView::FlowPills
//
//  A pill for each group that has differences, and the options. When the
//  rows take a different height, the list is laid out again below them.
//
////////////////////////////////////////////////////////////////////////////////

void DifferencesView::FlowPills (IDxuiTextRenderer & text)
{
    vector<InspectorPillRows::Pill>  filters;
    vector<InspectorPillRows::Pill>  options;
    int                              height = 0;



    for (int i = 0; i < ComparisonText::kGroupCount; i++)
    {
        if (m_counts[i] > 0)
        {
            filters.push_back ({ i, ComparisonText::FormatGroup (i, m_counts[i]), (m_mask & (1u << i)) != 0 });
        }
    }

    for (int i = 0; i < kOptionCount; i++)
    {
        options.push_back ({ i, s_kpszOptions[i], IsOptionOn (i) });
    }

    m_pills.SetPills (std::move (filters), std::move (options));
    height = m_pills.Flow (text, m_boundsDip, m_scaler);

    if (height != m_topHeightPx)
    {
        m_topHeightPx = height;
        InspectorTableView::Layout (m_boundsDip, m_scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DifferencesView::IsOptionOn
//
////////////////////////////////////////////////////////////////////////////////

bool DifferencesView::IsOptionOn (int option) const
{
    const ComparisonOptions &  options = m_session.GetOptions();



    return (option == 0) ? options.isIgnoringSync : (option == 1) ? options.isIgnoringVolumes : options.isIgnoringDates;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DifferencesView::ToggleOption
//
////////////////////////////////////////////////////////////////////////////////

void DifferencesView::ToggleOption (int option)
{
    ComparisonOptions  options = m_session.GetOptions();



    switch (option)
    {
        case 0:  options.isIgnoringSync    = !options.isIgnoringSync;    break;
        case 1:  options.isIgnoringVolumes = !options.isIgnoringVolumes; break;
        default: options.isIgnoringDates   = !options.isIgnoringDates;   break;
    }

    m_session.SetOptions (options);
    Refresh();
}
