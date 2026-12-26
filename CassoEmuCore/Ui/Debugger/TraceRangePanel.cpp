#include "Pch.h"

#include "Ui/Debugger/TraceRangePanel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRangePanel::Build
//
////////////////////////////////////////////////////////////////////////////////

void TraceRangePanel::Build (std::vector<Row> rows, IDxuiTextRenderer * text)
{
    std::vector<DxuiRadioOption>  options;



    m_rows = std::move (rows);
    m_text = text;

    //  A selection is taken only for an option there is.
    for (const Row & row : m_rows)
    {
        options.push_back (row.option);
    }

    m_radios.SetOptions (std::move (options));

    Adopt (m_radios);

    for (const Row & row : m_rows)
    {
        if (row.field != nullptr)
        {
            Adopt (*row.field);
        }

        if (row.after != nullptr)
        {
            Adopt (*row.after);
        }

        for (DxuiLabel * piece : row.trail)
        {
            Adopt (*piece);
        }

        for (const std::vector<DxuiLabel *> & line : row.lines)
        {
            for (DxuiLabel * piece : line)
            {
                Adopt (*piece);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRangePanel::Select
//
////////////////////////////////////////////////////////////////////////////////

void TraceRangePanel::Select (int row)
{
    m_radios.SetSelected (row);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRangePanel::Layout
//
//  A row with a description is as tall as its description, moved down so
//  its label is as far below the row above as every other row's.
//
////////////////////////////////////////////////////////////////////////////////

void TraceRangePanel::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    std::vector<DxuiRadioOption>  options;
    int                           width = boundsDip.right - boundsDip.left;
    int                           row   = scaler.ToPx (kRowDip);
    int                           gap   = scaler.ToPx (kGapDip);
    int                           y     = boundsDip.top;



    SetBounds (boundsDip);

    for (const Row & entry : m_rows)
    {
        DxuiRadioOption  option = entry.option;
        int              height = option.description.empty() ? row : (std::max) (row, DxuiRadioGroup::MeasureOptionHeightPx (option, width, scaler));



        if (!option.description.empty())
        {
            y += (row - (int) scaler.ToPx ((int) DxuiRadioGroup::s_kLabelLineDip)) / 2;
        }

        option.rect = RECT { boundsDip.left, y, boundsDip.right, y + height };
        options.push_back (std::move (option));
        y += height + (int) entry.lines.size() * scaler.ToPx (kLineDip);
    }

    m_radios.SetOptions (options);
    m_radios.Layout     (boundsDip, scaler);

    for (size_t i = 0; i < m_rows.size() && m_text != nullptr; i++)
    {
        const Row &  entry = m_rows[i];
        const RECT & rect  = options[i].rect;
        int          x     = m_radios.GetLabelRight ((int) i, *m_text);



        if (entry.field != nullptr)
        {
            x += gap;
            entry.field->Layout (RECT { x, rect.top + scaler.ToPx (2), (std::min) (x + (int) scaler.ToPx (entry.fieldDip), (int) boundsDip.right), rect.bottom - scaler.ToPx (2) }, scaler);
            x += scaler.ToPx (entry.fieldDip);
        }

        if (entry.after != nullptr)
        {
            x += gap;
            entry.after->Layout (RECT { x, rect.top, boundsDip.right, rect.bottom }, scaler);
            x += MeasurePx (*entry.after, scaler);
        }

        for (DxuiLabel * piece : entry.trail)
        {
            piece->Layout (RECT { x, rect.top, boundsDip.right, rect.bottom }, scaler);
            x += MeasurePx (*piece, scaler);
        }

        LayoutLines (entry, m_radios.GetLabelLeft ((int) i), rect.bottom, scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRangePanel::LayoutLines
//
//  Each column is as wide as its widest piece, so the pieces of every line
//  start together.
//
////////////////////////////////////////////////////////////////////////////////

void TraceRangePanel::LayoutLines (const Row & entry, int left, int top, const DxuiDpiScaler & scaler)
{
    std::vector<int>  widths;
    int               line   = scaler.ToPx (kLineDip);
    int               column = scaler.ToPx (kColumnDip);
    int               x      = 0;
    size_t            c      = 0;



    for (const std::vector<DxuiLabel *> & pieces : entry.lines)
    {
        widths.resize ((std::max) (widths.size(), pieces.size()), 0);

        for (c = 0; c < pieces.size(); c++)
        {
            widths[c] = (std::max) (widths[c], MeasurePx (*pieces[c], scaler));
        }
    }

    for (const std::vector<DxuiLabel *> & pieces : entry.lines)
    {
        x = left;

        for (c = 0; c < pieces.size(); c++)
        {
            pieces[c]->Layout (RECT { x, top, x + widths[c] + column, top + line }, scaler);
            x += widths[c] + column;
        }

        top += line;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRangePanel::MeasurePx
//
//  The width of a piece's text in the radio labels' font.
//
////////////////////////////////////////////////////////////////////////////////

int TraceRangePanel::MeasurePx (const DxuiLabel & label, const DxuiDpiScaler & scaler) const
{
    float    widthPx  = 0.0f;
    float    heightPx = 0.0f;
    HRESULT  hr       = (m_text != nullptr) ? m_text->MeasureString (label.GetText().c_str(), scaler.ToPxf (DxuiRadioGroup::s_kFontDip), DxuiTheme::kBodyFace, widthPx, heightPx) : E_POINTER;



    IGNORE_RETURN_VALUE (hr, S_OK);

    return (int) std::ceil (widthPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRangePanel::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool TraceRangePanel::OnMouse (const DxuiMouseEvent & ev)
{
    for (size_t i = 0; i < m_rows.size() && ev.kind == DxuiMouseEventKind::Down; i++)
    {
        RECT  bounds = (m_rows[i].field != nullptr) ? m_rows[i].field->GetBounds() : RECT {};



        if (PtInRect (&bounds, ev.positionDip))
        {
            Select ((int) i);
        }
    }

    return DxuiPanel::OnMouse (ev);
}
