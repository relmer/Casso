#include "Pch.h"

#include "CassoExplorer/Window/DiskPictureLegend.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPictureLegend::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DiskPictureLegend::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPictureLegend::Paint
//
////////////////////////////////////////////////////////////////////////////////

void DiskPictureLegend::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT                bounds  = GetBounds();
    DiskPicturePalette  palette = m_getPalette ? m_getPalette (theme) : DiskPicturePalette();
    float               x       = (float) bounds.left;
    float               y       = (float) bounds.top;
    float               height  = (float) (bounds.bottom - bounds.top);
    float               swatch  = m_scaler.ToPxf (kSwatchDip);
    float               font    = m_scaler.ToPxf (kFontDip);
    float               textW   = 0.0f;
    float               textH   = 0.0f;
    HRESULT             hr      = S_OK;



    if (!IsVisible())
    {
        return;
    }

    for (const Item & item : m_items)
    {
        float     top   = y + (height - swatch) / 2.0f;
        uint32_t  color = item.mark == DiskPictureMark::Good ? palette.good : item.mark == DiskPictureMark::Weak ? palette.weak : palette.bad;

        if (item.mark == DiskPictureMark::Empty)
        {
            painter.OutlineRect (x, top, swatch, swatch, m_scaler.ToPxf (1.0f), theme.Border());
        }
        else
        {
            painter.FillRect (x, top, swatch, swatch, color);
        }

        DiskPicture::PaintMark (painter, item.mark, x + swatch / 2.0f, top + swatch / 2.0f, swatch / 4.0f, m_scaler.ToPxf (1.0f));

        x += swatch + m_scaler.ToPxf (kGapDip);

        hr = text.MeasureString (item.text.c_str(), font, DxuiTheme::GetUiFace(), textW, textH);

        if (FAILED (hr))
        {
            textW = font * (float) item.text.size() * 0.5f;
        }

        text.DrawString (item.text.c_str(), x, y, textW + 2.0f, height, theme.ForegroundMuted(), font, DxuiTheme::GetUiFace(),
                         DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);

        x += textW + m_scaler.ToPxf (kItemDip);
    }
}





