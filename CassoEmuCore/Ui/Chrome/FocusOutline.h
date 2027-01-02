#pragma once

#include "Pch.h"

#include "Ui/Chrome/CassoTheme.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FocusOutline
//
//  The keyboard focus mark for something that has no control to paint one,
//  such as a drive in the desk scene. It is drawn just outside its bounds, as
//  the flat drive widget's is.
//
////////////////////////////////////////////////////////////////////////////////

class FocusOutline : public IDxuiControl
{
public:
    void  Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler) override
    {
        m_gapPx  = scaler.ToPx (kGapDp);
        m_linePx = std::max (1, scaler.ToPx (kLineDp));
        SetBounds (boundsPx);
    }

    void  Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & dxuiTheme) override
    {
        RECT                rc    = GetBounds();
        const CassoTheme  & theme = static_cast<const CassoTheme &> (dxuiTheme);



        (void) text;

        if (IsRectEmpty (&rc))
        {
            return;
        }

        painter.OutlineRect ((float) (rc.left   - m_gapPx),
                             (float) (rc.top    - m_gapPx),
                             (float) (rc.right  - rc.left + m_gapPx * 2),
                             (float) (rc.bottom - rc.top  + m_gapPx * 2),
                             (float) m_linePx,
                             theme.link);
    }

private:
    static constexpr int  kGapDp  = 2;
    static constexpr int  kLineDp = 1;

    int  m_gapPx  = kGapDp;
    int  m_linePx = kLineDp;
};
