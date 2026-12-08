#pragma once

#include "Pch.h"

#include "Ui/IInkPen.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TextRendererInkPen
//
//  Writes through a Dxui text renderer, onto whatever target it has bound:
//  the desk scene's label texture.
//
////////////////////////////////////////////////////////////////////////////////

class TextRendererInkPen : public IInkPen
{
public:
    explicit TextRendererInkPen (IDxuiTextRenderer & text) : m_text (text) {}

    float  MeasureLetter (wchar_t letter, float sizePx) override;
    void   MeasureLine   (float sizePx, float & outHeight, float & outBaseline) override;
    void   DrawLetter    (wchar_t letter, float x, float top, float width, float height, float sizePx,
                          uint32_t argb, float slant, float pivotY) override;

private:
    IDxuiTextRenderer  & m_text;
};
