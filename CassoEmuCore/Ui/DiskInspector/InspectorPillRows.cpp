#include "Pch.h"

#include "Ui/DiskInspector/InspectorPillRows.h"





static constexpr float    s_kPillPadDip   = 12.0f;
static constexpr float    s_kToggleGapDip = 6.0f;
static constexpr float    s_kToggleHDip   = 22.0f;
static constexpr LPCWSTR  s_kpszShow      = L"Show";
static constexpr LPCWSTR  s_kpszIgnore    = L"Ignore";





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorPillRows::SetPills
//
////////////////////////////////////////////////////////////////////////////////

void InspectorPillRows::SetPills (vector<Pill> filters, vector<Pill> options)
{
    m_filters   = std::move (filters);
    m_options = std::move (options);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorPillRows::Flow
//
//  The labels share a width, so both rows of pills start at one edge.
//
////////////////////////////////////////////////////////////////////////////////

int InspectorPillRows::Flow (IDxuiTextRenderer & text, const RECT & bounds, const DxuiDpiScaler & scaler)
{
    int    rowH   = scaler.ToPx (kRowDip);
    int    h      = scaler.ToPx (static_cast<int> (s_kToggleHDip));
    int    gap    = scaler.ToPx (static_cast<int> (s_kToggleGapDip));
    int    pad    = scaler.ToPx (static_cast<int> (s_kPillPadDip));
    float  textPx = scaler.ToPxf (kSmallDip);
    float  w      = 0;
    float  unused = 0;
    int    indent = 0;
    int    x      = 0;
    int    row    = 0;



    auto  measure = [&] (const std::wstring & caption)
    {
        w = 0;
        text.MeasureString (caption.c_str(), textPx, DxuiTheme::kBodyFace, w, unused);
        return static_cast<int> (std::ceil (w));
    };

    auto  place = [&] (int width)
    {
        if (x > indent && x + width > bounds.right)
        {
            x = indent;
            row++;
        }

        RECT  r = { x, bounds.top + row * rowH + (rowH - h) / 2, x + width, bounds.top + row * rowH + (rowH - h) / 2 + h };

        x += width + gap;
        return r;
    };

    indent = bounds.left + std::max (measure (s_kpszShow), measure (s_kpszIgnore)) + 2 * gap;

    x           = indent;
    m_showLabel = { bounds.left, bounds.top, indent, bounds.top + rowH };
    m_filterRects.clear();

    for (const Pill & pill : m_filters)
    {
        m_filterRects.push_back (place (measure (pill.caption) + 2 * pad));
    }

    x = indent;
    row++;
    m_ignoreLabel = { bounds.left, bounds.top + row * rowH, indent, bounds.top + (row + 1) * rowH };
    m_optionRects.clear();

    for (const Pill & pill : m_options)
    {
        m_optionRects.push_back (place (measure (pill.caption) + 2 * pad));
    }

    return (row + 1) * rowH;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorPillRows::Paint
//
//  A pill filtered out, or an option that is off, is drawn without its fill.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorPillRows::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const DxuiDpiScaler & scaler, const RECT & top,
                               const std::wstring & emptyText) const
{
    RECT  r = {};



    auto  paintLabel = [&] (const RECT & rect, LPCWSTR caption)
    {
        text.DrawString (caption, static_cast<float> (rect.left), static_cast<float> (rect.top), static_cast<float> (rect.right - rect.left),
                         static_cast<float> (rect.bottom - rect.top), theme.ForegroundMuted(), scaler.ToPxf (kSmallDip), DxuiTheme::kBodyFace,
                         DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    };

    auto  paintToggle = [&] (const RECT & rect, const std::wstring & caption, bool isFilled)
    {
        painter.FillRoundedRect (static_cast<float> (rect.left), static_cast<float> (rect.top), static_cast<float> (rect.right - rect.left),
                                 static_cast<float> (rect.bottom - rect.top), static_cast<float> (rect.bottom - rect.top) / 2,
                                 isFilled ? theme.SelectionBackground() : theme.Background());
        painter.OutlineRoundedRect (static_cast<float> (rect.left), static_cast<float> (rect.top), static_cast<float> (rect.right - rect.left),
                                    static_cast<float> (rect.bottom - rect.top), static_cast<float> (rect.bottom - rect.top) / 2, scaler.ToPxf (1.0f),
                                    theme.ButtonBorder());
        text.DrawString (caption.c_str(), static_cast<float> (rect.left), static_cast<float> (rect.top), static_cast<float> (rect.right - rect.left),
                         static_cast<float> (rect.bottom - rect.top), isFilled ? theme.Foreground() : theme.ForegroundMuted(), scaler.ToPxf (kSmallDip),
                         DxuiTheme::kBodyFace, DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    };

    for (size_t i = 0; i < m_filters.size() && i < m_filterRects.size(); i++)
    {
        paintToggle (m_filterRects[i], m_filters[i].caption, m_filters[i].isOn);
    }

    if (!m_filters.empty())
    {
        paintLabel (m_showLabel, s_kpszShow);
    }
    else
    {
        r = { top.left, top.top, top.right, top.top + scaler.ToPx (kRowDip) };
        text.DrawString (emptyText.c_str(), static_cast<float> (r.left), static_cast<float> (r.top), static_cast<float> (r.right - r.left),
                         static_cast<float> (r.bottom - r.top), theme.ForegroundMuted(), scaler.ToPxf (kTextDip), DxuiTheme::kBodyFace,
                         DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    }

    paintLabel (m_ignoreLabel, s_kpszIgnore);

    for (size_t i = 0; i < m_options.size() && i < m_optionRects.size(); i++)
    {
        paintToggle (m_optionRects[i], m_options[i].caption, m_options[i].isOn);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorPillRows::TryHitFilter
//
////////////////////////////////////////////////////////////////////////////////

bool InspectorPillRows::TryHitFilter (POINT point, int & outId) const
{
    return TryHit (m_filters, m_filterRects, point, outId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorPillRows::TryHitOption
//
////////////////////////////////////////////////////////////////////////////////

bool InspectorPillRows::TryHitOption (POINT point, int & outId) const
{
    return TryHit (m_options, m_optionRects, point, outId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorPillRows::TryHit
//
////////////////////////////////////////////////////////////////////////////////

bool InspectorPillRows::TryHit (const vector<Pill> & pills, const vector<RECT> & rects, POINT point, int & outId)
{
    for (size_t i = 0; i < pills.size() && i < rects.size(); i++)
    {
        if (PtInRect (&rects[i], point))
        {
            outId = pills[i].id;
            return true;
        }
    }

    return false;
}
