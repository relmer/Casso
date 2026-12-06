#pragma once

#include "Pch.h"

#include "Ui/IInkPen.h"

struct DxuiIconImage;





////////////////////////////////////////////////////////////////////////////////
//
//  BitmapInkPen
//
//  Writes over a copy of an image in memory, with Direct2D on a WIC bitmap,
//  so no window or graphics device is involved: a tape recording's icon in
//  Casso Explorer, with its title on the cassette's label.
//
////////////////////////////////////////////////////////////////////////////////

class BitmapInkPen : public IInkPen
{
public:
    //  Letters drawn between Begin and End land on a copy of `background`,
    //  which End returns.
    HRESULT  Begin (const DxuiIconImage & background);
    HRESULT  End   (DxuiIconImage & outImage);

    float    MeasureLetter (wchar_t letter, float sizePx) override;
    void     MeasureLine   (float sizePx, float & outHeight, float & outBaseline) override;
    void     DrawLetter    (wchar_t letter, float x, float top, float width, float height, float sizePx,
                            uint32_t argb, float slant, float pivotY) override;

private:
    HRESULT  CreateFactories ();
    HRESULT  CreateLayout    (wchar_t letter, float sizePx, float width, float height, IDWriteTextLayout ** outLayout);

    ComPtr<ID2D1Factory>          m_d2dFactory;
    ComPtr<IDWriteFactory>        m_dwriteFactory;
    ComPtr<IWICImagingFactory>    m_wicFactory;
    ComPtr<IWICBitmap>            m_bitmap;
    ComPtr<ID2D1RenderTarget>     m_target;
    ComPtr<ID2D1SolidColorBrush>  m_brush;
    int                           m_widthPx  = 0;
    int                           m_heightPx = 0;
};
