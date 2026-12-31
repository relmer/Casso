#include "Pch.h"

#include "Core/UnicodeSymbols.h"
#include "Devices/Disk/Inspector/InspectorFormat.h"
#include "Ui/DiskInspector/Blocks/BlockFieldsView.h"
#include "Core/NumberFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::BlockFieldsView
//
////////////////////////////////////////////////////////////////////////////////

BlockFieldsView::BlockFieldsView()
{
    m_list.SetParent                  (this);
    m_list.SetShowHeader              (true);
    m_list.SetPreciseAutoFit          (true);
    m_list.SetHorizontalScrollEnabled (true);
    m_list.SetFontDip                 (kFontDip);
    m_list.SetAlwaysShowSelection     (true);
    m_list.SetOnSelectionChanged      ([this] (int row)
    {
        if (m_onSelect && row >= 0 && row < (int) m_fields.size())
        {
            m_onSelect (&m_fields[(size_t) row]);
        }
    });

    ShowColumns();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::SetFields
//
////////////////////////////////////////////////////////////////////////////////

void BlockFieldsView::SetFields (vector<BlockField> fields)
{
    m_fields   = std::move (fields);
    m_hoverRow = -1;

    ShowRows();
    m_list.EnsureVisible (0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::UpdateFields
//
////////////////////////////////////////////////////////////////////////////////

void BlockFieldsView::UpdateFields (vector<BlockField> fields)
{
    m_fields   = std::move (fields);
    m_hoverRow = m_hoverRow < (int) m_fields.size() ? m_hoverRow : -1;

    ShowRows();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::SetOtherFields
//
////////////////////////////////////////////////////////////////////////////////

void BlockFieldsView::SetOtherFields (vector<BlockField> fields)
{
    m_others = std::move (fields);

    if (IsComparing() != m_isCompareShown)
    {
        ShowColumns();
    }

    ShowRows();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::SetColumnNames
//
////////////////////////////////////////////////////////////////////////////////

void BlockFieldsView::SetColumnNames (const SideNames & names)
{
    bool  isNew = names.a != m_names.a || names.b != m_names.b;



    m_names = names;

    if (isNew && m_isCompareShown)
    {
        ShowColumns();
        ShowRows();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::ShowColumns
//
//  Each column fitted to its cells but the last, which stretches.
//
////////////////////////////////////////////////////////////////////////////////

void BlockFieldsView::ShowColumns()
{
    vector<DxuiListView::Column>  columns;
    vector<std::wstring>          titles = { L"Offset", L"Field" };



    m_isCompareShown = IsComparing();

    if (m_isCompareShown)
    {
        titles.push_back (m_names.a);
        titles.push_back (m_names.b);
    }
    else
    {
        titles.push_back (L"Value");
    }

    for (const std::wstring & title : titles)
    {
        DxuiListView::Column  column;

        column.title = title;
        column.elide = DxuiElide::Tail;
        columns.push_back (column);
    }

    columns.back().stretch = true;

    m_list.SetColumns (std::move (columns));
    m_list.ResetAutoFit();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::ShowRows
//
//  A row for each field: its offset in hex, muted, its label, and its
//  value, or each image's value while comparing. A value that links to a
//  block is in the link color.
//
////////////////////////////////////////////////////////////////////////////////

void BlockFieldsView::ShowRows()
{
    vector<vector<DxuiListView::Cell>>  rows;
    wchar_t                             at[16] = {};



    for (const BlockField & field : m_fields)
    {
        const BlockField            * other = IsComparing() ? FindOther (m_others, field) : nullptr;
        vector<DxuiListView::Cell>    line (m_isCompareShown ? 4 : 3);

        swprintf_s (at, L"%04X", field.offset);

        line[kOffsetColumn].text = at;
        line[kOffsetColumn].dim  = true;
        line[kLabelColumn].text  = field.label;
        line[kValueColumn].text  = FormatValue (field);
        line[kValueColumn].argb  = field.link != BlockField::kNoLink ? m_linkArgb : 0;

        if (m_isCompareShown)
        {
            line[kOtherColumn].text = other != nullptr ? FormatValue (*other) : std::wstring();
            line[kOtherColumn].argb = other != nullptr && other->link != BlockField::kNoLink ? m_linkArgb : 0;
        }

        rows.push_back (std::move (line));
    }

    m_list.SetRows (std::move (rows));

    //  Each column but the last, which stretches, is as wide as its title
    //  and its widest value.
    for (size_t column = 0; column + 1 < m_list.GetColumnCount(); column++)
    {
        m_list.AutoFitColumnToContent (column);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::FormatValue
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockFieldsView::FormatValue (const BlockField & field)
{
    std::wstring  text = field.value;



    if (field.link != BlockField::kNoLink)
    {
        text += (text.empty() ? std::wstring() : std::wstring (L"  ")) + s_kpszRightArrow + L" block " + NumberFormat::FormatInteger (field.link);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::FindOther
//
////////////////////////////////////////////////////////////////////////////////

const BlockField * BlockFieldsView::FindOther (const vector<BlockField> & others, const BlockField & field)
{
    for (const BlockField & other : others)
    {
        if (other.offset == field.offset && other.label == field.label)
        {
            return &other;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::IsDifferent
//
//  A field B doesn't have differs.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockFieldsView::IsDifferent (const BlockField & field, const BlockField * other)
{
    return other == nullptr || FormatValue (field) != FormatValue (*other);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::Layout
//
//  The heading line on top, and the list under it.
//
////////////////////////////////////////////////////////////////////////////////

void BlockFieldsView::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    RECT  list = boundsPx;



    SetBounds (boundsPx);

    m_scaler = scaler;
    list.top = std::min (list.bottom, list.top + (LONG) scaler.ToPx ((int) kRowDip));

    m_list.Layout (list, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::FindRowAt
//
////////////////////////////////////////////////////////////////////////////////

int BlockFieldsView::FindRowAt (POINT pointPx) const
{
    RECT  list = m_list.GetBounds();
    int   row  = -1;



    if (!IsVisible() || PtInRect (&list, pointPx) == FALSE)
    {
        return -1;
    }

    row = m_list.HitTestRow (pointPx.x - list.left, pointPx.y - list.top);

    return row >= 0 && row < (int) m_fields.size() ? row : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::FindColumnAt
//
//  The column of a row's cell under a point, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int BlockFieldsView::FindColumnAt (int row, POINT pointPx) const
{
    RECT  list = m_list.GetBounds();
    RECT  cell = {};
    POINT at   = { pointPx.x - list.left, pointPx.y - list.top };



    for (size_t column = 0; column < (m_isCompareShown ? 4u : 3u); column++)
    {
        if (m_list.GetCellRectPx (row, column, cell) && PtInRect (&cell, at))
        {
            return (int) column;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::FindValueColumnAt
//
////////////////////////////////////////////////////////////////////////////////

int BlockFieldsView::FindValueColumnAt (POINT pointPx) const
{
    int  row    = FindRowAt (pointPx);
    int  column = row >= 0 ? FindColumnAt (row, pointPx) : -1;



    if (!IsComparing() || (column != kValueColumn && column != kOtherColumn))
    {
        return -1;
    }

    return column == kValueColumn ? 0 : 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::FindLinkAt
//
//  A value cell with a link. While comparing, each value column follows
//  the link in that image's field.
//
////////////////////////////////////////////////////////////////////////////////

const BlockField * BlockFieldsView::FindLinkAt (POINT pointPx, bool & outIsOther) const
{
    int                 row    = FindRowAt (pointPx);
    int                 column = row >= 0 ? FindColumnAt (row, pointPx) : -1;
    const BlockField  * field  = nullptr;



    outIsOther = column == kOtherColumn;

    if (column != kValueColumn && column != kOtherColumn)
    {
        return nullptr;
    }

    field = &m_fields[(size_t) row];
    field = outIsOther ? FindOther (m_others, *field) : field;

    return field != nullptr && field->link != BlockField::kNoLink ? field : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::GetCursorForPoint
//
//  IDC_HAND over a link; otherwise the list's cursor, such as the resize
//  arrows over a header's divider.
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR BlockFieldsView::GetCursorForPoint (POINT clientPx) const
{
    bool  isOther = false;



    if (FindLinkAt (clientPx, isOther) != nullptr)
    {
        return IDC_HAND;
    }

    return static_cast<const IDxuiControl &> (m_list).GetCursorForPoint (clientPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::GetTooltip
//
////////////////////////////////////////////////////////////////////////////////

bool BlockFieldsView::GetTooltip (POINT pointPx, std::wstring & outText, RECT & outAnchorPx) const
{
    RECT  list  = m_list.GetBounds();
    bool  isCut = IsVisible() && PtInRect (&list, pointPx) && m_list.GetClippedCellText (pointPx.x - list.left, pointPx.y - list.top, outText);



    if (isCut)
    {
        outAnchorPx = { pointPx.x, pointPx.y, pointPx.x + 1, pointPx.y + 1 };
    }

    return isCut;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::OnMouse
//
//  A press on a link follows it; every other event goes to the list. A
//  move reports the field under the pointer.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockFieldsView::OnMouse (const DxuiMouseEvent & ev)
{
    int                 row     = ev.kind == DxuiMouseEventKind::Leave ? -1 : FindRowAt (ev.positionDip);
    bool                isOther = false;
    const BlockField  * link    = nullptr;



    if ((ev.kind == DxuiMouseEventKind::Move || ev.kind == DxuiMouseEventKind::Enter || ev.kind == DxuiMouseEventKind::Leave) && row != m_hoverRow)
    {
        m_hoverRow = row;

        if (m_onHover)
        {
            m_onHover (row >= 0 ? &m_fields[(size_t) row] : nullptr);
        }
    }

    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left)
    {
        link = FindLinkAt (ev.positionDip, isOther);
    }

    if (link != nullptr && (isOther ? m_onFollowOther : m_onFollow))
    {
        (isOther ? m_onFollowOther : m_onFollow) (link);
        return true;
    }

    return m_list.AsControl().OnMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::Paint
//
//  The heading, then the list, then the bars beside the fields that differ
//  while comparing.
//
////////////////////////////////////////////////////////////////////////////////

void BlockFieldsView::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT     bounds = GetBounds();
    RECT     list   = m_list.GetBounds();
    RECT     cell   = {};
    float    font   = m_scaler.ToPxf (kFontDip);
    float    pad    = m_scaler.ToPxf (kPadDip) / 2.0f;
    float    top    = 0.0f;
    HRESULT  hr     = S_OK;



    if (!IsVisible())
    {
        return;
    }

    if ((theme.Accent() | 0xFF000000u) != m_linkArgb)
    {
        m_linkArgb = theme.Accent() | 0xFF000000u;
        ShowRows();
    }

    hr = text.DrawString (m_heading.c_str(), (float) bounds.left, (float) bounds.top, (float) (bounds.right - bounds.left), (float) (list.top - bounds.top),
                          theme.HeadingForeground(), font, DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::SemiBold, false);
    IGNORE_RETURN_VALUE (hr, S_OK);

    m_list.SetTheme (&theme);
    m_list.Paint (painter, text, theme);

    for (int row = m_list.GetTopRow(); IsComparing() && row < (int) m_fields.size(); row++)
    {
        if (!m_list.GetCellRectPx (row, kOffsetColumn, cell))
        {
            break;
        }

        if (IsDifferent (m_fields[(size_t) row], FindOther (m_others, m_fields[(size_t) row])))
        {
            painter.FillRect ((float) list.left, (float) (list.top + cell.top), m_scaler.ToPxf (kBarDip), (float) (cell.bottom - cell.top), m_differenceArgb);
        }
    }

    //  An empty list has its line where its first row would be.
    if (m_fields.empty() && !m_emptyText.empty())
    {
        top = (float) (list.top + m_list.GetHeaderHeightPx()) + pad;

        hr = text.DrawString (m_emptyText.c_str(), (float) list.left + pad, top, (float) (list.right - list.left) - 2.0f * pad, (float) list.bottom - top,
                              theme.ForegroundMuted(), font, DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Top, DxuiFontWeight::Normal, true);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::MeasureHeightPx
//
//  With no fields, room for the empty line under the header.
//
////////////////////////////////////////////////////////////////////////////////

int BlockFieldsView::MeasureHeightPx() const
{
    int  rows = std::max (1, (int) m_fields.size());



    return m_scaler.ToPx ((int) kRowDip) + m_list.GetHeaderHeightPx() + rows * m_scaler.ToPx (m_list.GetRowHeightDip()) + m_scaler.ToPx ((int) kPadDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::MeasureLeastHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int BlockFieldsView::MeasureLeastHeightPx() const
{
    return m_scaler.ToPx ((int) kRowDip) + m_list.GetHeaderHeightPx() + kLeastRows * m_scaler.ToPx (m_list.GetRowHeightDip()) + m_scaler.ToPx ((int) kPadDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView::MeasureWidthPx
//
//  The heading's width or every column fitted to its cells, whichever is
//  wider, and the list's vertical scroll bar.
//
////////////////////////////////////////////////////////////////////////////////

int BlockFieldsView::MeasureWidthPx (IDxuiTextRenderer & text) const
{
    float    font    = m_scaler.ToPxf (kFontDip);
    float    heading = 0.0f;
    float    height  = 0.0f;
    int      columns = 0;
    HRESULT  hr      = S_OK;



    hr = text.MeasureStringWeighted (m_heading.c_str(), font, DxuiTheme::GetUiFace(), DxuiFontWeight::SemiBold, heading, height);
    IGNORE_RETURN_VALUE (hr, S_OK);

    for (size_t column = 0; column < (m_isCompareShown ? 4u : 3u); column++)
    {
        columns += m_list.MeasureColumnContentPx (text, column);
    }

    return std::max ((int) std::ceil (heading), columns + m_list.GetScrollbarWidthPx()) + m_scaler.ToPx ((int) kPadDip);
}
