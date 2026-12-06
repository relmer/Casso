#include "Pch.h"

#include "Ui/TextRendererInkPen.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TextRendererInkPen::MeasureLetter
//
////////////////////////////////////////////////////////////////////////////////

float TextRendererInkPen::MeasureLetter (wchar_t letter, float sizePx)
{
    wchar_t  text[2] = { letter, 0 };
    float    w       = 0.0f;
    float    h       = 0.0f;
    HRESULT  hr      = S_OK;



    hr = m_text.MeasureString (text, sizePx, kpszFace, w, h);
    IGNORE_RETURN_VALUE (hr, S_OK);

    return w;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TextRendererInkPen::MeasureLine
//
////////////////////////////////////////////////////////////////////////////////

void TextRendererInkPen::MeasureLine (float sizePx, float & outHeight, float & outBaseline)
{
    HRESULT  hr = S_OK;



    hr = m_text.GetLineMetrics (sizePx, kpszFace, DxuiFontWeight::Normal, outHeight, outBaseline);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TextRendererInkPen::DrawLetter
//
////////////////////////////////////////////////////////////////////////////////

void TextRendererInkPen::DrawLetter (wchar_t letter, float x, float top, float width, float height, float sizePx,
                                     uint32_t argb, float slant, float pivotY)
{
    wchar_t  text[2] = { letter, 0 };
    HRESULT  hr      = S_OK;



    m_text.PushTextSkew (slant, pivotY);

    hr = m_text.DrawString (text, x, top, width, height, argb, sizePx, kpszFace,
                            DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);

    m_text.PopTextSkew();
}
