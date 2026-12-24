#include "Pch.h"

#include "DxuiStatusBar.h"

#include "Core/DxuiTextElide.h"
#include "Theme/DxuiTheme.h"
#include "Widgets/DxuiMenuBar.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::GetBandDp
//
////////////////////////////////////////////////////////////////////////////////

int DxuiStatusBar::GetBandDp()
{
    return DxuiMenuBar::GetStripHeightPx (DxuiDpiScaler::kBaseDpi);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::SetFields
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStatusBar::SetFields (std::vector<Field> fields)
{
    m_fields = std::move (fields);
    m_fieldRects.assign (m_fields.size(), RECT {});

    Layout (m_boundsDip, m_scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::SetText
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStatusBar::SetText (size_t index, std::wstring text)
{
    if (index < m_fields.size())
    {
        m_fields[index].text = std::move (text);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::SetOverlay
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStatusBar::SetOverlay (size_t index, std::function<void (IDxuiPainter &, const RECT &)> overlay)
{
    if (index < m_fields.size())
    {
        m_fields[index].overlay = std::move (overlay);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::GetFieldRect
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiStatusBar::GetFieldRect (size_t index) const
{
    return (index < m_fieldRects.size()) ? m_fieldRects[index] : RECT {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::Layout
//
//  Fixed fields first, then the stretch field gets the remainder. With no
//  stretch field the fixed ones sit from the left and the rest is empty; with
//  more than one, only the first stretches and the others are treated as
//  fixed, so the widths always add up.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStatusBar::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    int     totalPx   = boundsDip.right - boundsDip.left;
    int     fixedPx   = 0;
    int     stretchAt = -1;
    int     x         = boundsDip.left;
    size_t  i         = 0;



    SetBounds (boundsDip);
    m_scaler = scaler;
    m_fieldRects.assign (m_fields.size(), RECT {});

    for (i = 0; i < m_fields.size(); i++)
    {
        if (m_fields[i].stretch && stretchAt < 0)
        {
            stretchAt = (int) i;
        }
        else
        {
            fixedPx += (m_fields[i].widthPx >= 0) ? m_fields[i].widthPx : m_scaler.ToPx (m_fields[i].widthDip);
        }
    }

    for (i = 0; i < m_fields.size(); i++)
    {
        int  widthPx = ((int) i == stretchAt) ? (std::max) (totalPx - fixedPx, 0)
                                              : (m_fields[i].widthPx >= 0) ? m_fields[i].widthPx : m_scaler.ToPx (m_fields[i].widthDip);

        m_fieldRects[i] = RECT { x, boundsDip.top, x + widthPx, boundsDip.bottom };
        x += widthPx;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::Paint
//
//  The band, a divider along its top, a divider between fields, and each
//  field's text elided to fit.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStatusBar::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    float    padPx   = m_scaler.ToPxf ((float) kFieldPadDip);
    float    fontPx  = m_scaler.ToPxf (kFontDip);
    float    lineW   = (float) (std::max) (1L, std::lround (m_scaler.ToPxf (1.0f)));
    float    flowX   = (float) m_boundsDip.left + m_scaler.ToPxf (m_leadDip);
    float    gapPx   = m_scaler.ToPxf (kFlowGapDip);
    float    ruleH   = m_scaler.ToPxf (kFlowRuleDip);
    float    limitX  = GetFlowLimitPx (padPx);
    float    textW   = 0.0f;
    float    textH   = 0.0f;
    size_t   i       = 0;
    HRESULT  hr      = S_OK;



    painter.FillRect ((float) m_boundsDip.left, (float) m_boundsDip.top,
                      (float) (m_boundsDip.right - m_boundsDip.left),
                      (float) (m_boundsDip.bottom - m_boundsDip.top), theme.StatusBackground());

    if (m_dividers)
    {
        painter.FillRect ((float) m_boundsDip.left, (float) m_boundsDip.top,
                          (float) (m_boundsDip.right - m_boundsDip.left), lineW, theme.Divider());
    }

    m_elided.assign (m_fields.size(), false);

    for (i = 0; i < m_fields.size() && i < m_fieldRects.size(); i++)
    {
        const RECT &  r      = m_fieldRects[i];
        float         left   = (float) r.left + padPx;
        float         boxW   = 0.0f;
        std::wstring  shown;

        //  A field after flowing ones starts past their text, which is as
        //  wide as it is rather than as wide as their rectangles. A field
        //  further right starts there too when their text runs past its left
        //  edge, and the field's text is cut short to the room left. The
        //  flowing fields listed after this one are drawn there as well.
        left = (std::max) (left, flowX + (m_fields[i].flow ? 0.0f : MeasureFlowAfterPx (text, i, fontPx, gapPx + lineW + gapPx)));
        boxW = (float) r.right - padPx - left;

        if (i > 0 && m_dividers)
        {
            painter.FillRect ((float) r.left, (float) r.top + lineW * 4.0f, lineW,
                              (float) (r.bottom - r.top) - lineW * 8.0f, theme.Divider());
        }

        if (m_fields[i].text.empty())
        {
            continue;
        }

        //  A flowing field follows the one before it, as wide as its text,
        //  or as wide as the room left before a reserved field.
        if (m_fields[i].flow)
        {
            if (flowX >= limitX)
            {
                m_elided[i] = true;
                continue;
            }

            shown       = DxuiTextElide::ToWidth (text, m_fields[i].text, fontPx, DxuiTheme::GetUiFace(), limitX - flowX, DxuiElide::Tail);
            m_elided[i] = shown != m_fields[i].text;

            hr = text.MeasureString (shown.c_str(), fontPx, DxuiTheme::GetUiFace(), textW, textH);

            if (FAILED (hr))
            {
                continue;
            }

            hr = text.DrawString (shown.c_str(), flowX, (float) r.top, textW + 1.0f,
                                  (float) (r.bottom - r.top), theme.ForegroundMuted(), fontPx,
                                  DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::CenterOnCapHeight,
                                  DxuiFontWeight::Normal, false);
            IGNORE_RETURN_VALUE (hr, S_OK);

            flowX += std::ceil (textW) + gapPx;

            if (!m_elided[i])
            {
                painter.FillRect (std::floor (flowX), (float) r.top + ((float) (r.bottom - r.top) - ruleH) * 0.5f,
                                  lineW, ruleH, theme.ForegroundMuted());
            }

            flowX += lineW + gapPx;
            continue;
        }

        if (boxW <= 0.0f)
        {
            continue;
        }

        shown       = DxuiTextElide::ToWidth (text, m_fields[i].text, fontPx, DxuiTheme::GetUiFace(), boxW, DxuiElide::Tail);
        m_elided[i] = shown != m_fields[i].text;

        hr = text.DrawString (shown.c_str(), left, (float) r.top, boxW,
                              (float) (r.bottom - r.top), theme.ForegroundMuted(), fontPx,
                              DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::CenterOnCapHeight,
                              DxuiFontWeight::Normal, false);
        IGNORE_RETURN_VALUE (hr, S_OK);

        if (m_fields[i].overlay)
        {
            m_fields[i].overlay (painter, r);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::GetFlowLimitPx
//
////////////////////////////////////////////////////////////////////////////////

float DxuiStatusBar::GetFlowLimitPx (float padPx) const
{
    for (size_t i = 0; i < m_fields.size() && i < m_fieldRects.size(); i++)
    {
        if (m_fields[i].isReserved && m_fieldRects[i].right > m_fieldRects[i].left)
        {
            return (float) m_fieldRects[i].left - padPx;
        }
    }

    return (float) m_boundsDip.right - padPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::MeasureFlowAfterPx
//
//  `stepPx` is the room one flowing field takes past its text: the gap, the
//  divider, and the gap after it.
//
////////////////////////////////////////////////////////////////////////////////

float DxuiStatusBar::MeasureFlowAfterPx (IDxuiTextRenderer & text, size_t index, float fontPx, float stepPx) const
{
    float    totalPx = 0.0f;
    float    textW   = 0.0f;
    float    textH   = 0.0f;
    size_t   i       = 0;
    HRESULT  hr      = S_OK;



    for (i = index + 1; i < m_fields.size(); i++)
    {
        if (!m_fields[i].flow || m_fields[i].text.empty())
        {
            continue;
        }

        hr = text.MeasureString (m_fields[i].text.c_str(), fontPx, DxuiTheme::GetUiFace(), textW, textH);

        if (SUCCEEDED (hr))
        {
            totalPx += std::ceil (textW) + stepPx;
        }
    }

    return totalPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::GetAccessibleName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiStatusBar::GetAccessibleName() const
{
    std::wstring  name;



    for (const Field & field : m_fields)
    {
        if (field.text.empty())
        {
            continue;
        }

        if (!name.empty())
        {
            name += L", ";
        }

        name += field.text;
    }

    return name;
}
