#include "Pch.h"

#include "Ui/BitmapInkPen.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BitmapInkPen::Begin
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BitmapInkPen::Begin (const DxuiIconImage & background)
{
    HRESULT                        hr     = S_OK;
    UINT                           stride = (UINT) background.width * sizeof (uint32_t);
    size_t                         pixels = background.bgraPremul.size();
    D2D1_RENDER_TARGET_PROPERTIES  props  = D2D1::RenderTargetProperties (D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                                                                          D2D1::PixelFormat (DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
                                                                          96.0f, 96.0f);



    CBRAEx (background.width > 0 && background.height > 0, E_INVALIDARG);
    CBRAEx (pixels == (size_t) background.width * background.height, E_INVALIDARG);

    hr = CreateFactories();
    CHR (hr);

    m_widthPx  = background.width;
    m_heightPx = background.height;

    hr = m_wicFactory->CreateBitmapFromMemory ((UINT) m_widthPx, (UINT) m_heightPx, GUID_WICPixelFormat32bppPBGRA, stride,
                                               stride * (UINT) m_heightPx,
                                               reinterpret_cast<BYTE *> (const_cast<uint32_t *> (background.bgraPremul.data())),
                                               &m_bitmap);
    CHR (hr);

    hr = m_d2dFactory->CreateWicBitmapRenderTarget (m_bitmap.Get(), props, &m_target);
    CHR (hr);

    hr = m_target->CreateSolidColorBrush (D2D1::ColorF (0.0f, 0.0f, 0.0f, 1.0f), &m_brush);
    CHR (hr);

    //  ClearType blends with an opaque surface, and the label's edges may be
    //  transparent.
    m_target->SetTextAntialiasMode (D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    m_target->BeginDraw();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BitmapInkPen::End
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BitmapInkPen::End (DxuiIconImage & outImage)
{
    HRESULT  hr     = S_OK;
    UINT     stride = (UINT) m_widthPx * sizeof (uint32_t);



    CBRAEx (m_target != nullptr && m_bitmap != nullptr, E_UNEXPECTED);

    hr = m_target->EndDraw();
    CHR (hr);

    outImage.width  = m_widthPx;
    outImage.height = m_heightPx;
    outImage.bgraPremul.assign ((size_t) m_widthPx * m_heightPx, 0);

    hr = m_bitmap->CopyPixels (nullptr, stride, stride * (UINT) m_heightPx, reinterpret_cast<BYTE *> (outImage.bgraPremul.data()));
    CHR (hr);

Error:
    m_brush.Reset();
    m_target.Reset();
    m_bitmap.Reset();

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BitmapInkPen::MeasureLetter
//
////////////////////////////////////////////////////////////////////////////////

float BitmapInkPen::MeasureLetter (wchar_t letter, float sizePx)
{
    constexpr float            kUnboundedPx = 1.0e6f;
    HRESULT                    hr           = S_OK;
    ComPtr<IDWriteTextLayout>  layout;
    DWRITE_TEXT_METRICS        metrics      = {};



    hr = CreateLayout (letter, sizePx, kUnboundedPx, kUnboundedPx, &layout);
    CHR (hr);

    hr = layout->GetMetrics (&metrics);
    CHR (hr);

Error:
    return SUCCEEDED (hr) ? metrics.widthIncludingTrailingWhitespace : 0.0f;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BitmapInkPen::MeasureLine
//
////////////////////////////////////////////////////////////////////////////////

void BitmapInkPen::MeasureLine (float sizePx, float & outHeight, float & outBaseline)
{
    constexpr float            kUnboundedPx = 1.0e6f;
    HRESULT                    hr           = S_OK;
    ComPtr<IDWriteTextLayout>  layout;
    DWRITE_LINE_METRICS        line         = {};
    UINT32                     count        = 0;



    outHeight   = 0.0f;
    outBaseline = 0.0f;

    hr = CreateLayout (L'x', sizePx, kUnboundedPx, kUnboundedPx, &layout);
    CHR (hr);

    hr = layout->GetLineMetrics (&line, 1, &count);
    CHR (hr);

    outHeight   = line.height;
    outBaseline = line.baseline;

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BitmapInkPen::DrawLetter
//
//  The shear matches the Dxui text renderer's: a point at height y moves
//  right by (pivotY - y) * slant.
//
////////////////////////////////////////////////////////////////////////////////

void BitmapInkPen::DrawLetter (wchar_t letter, float x, float top, float width, float height, float sizePx,
                               uint32_t argb, float slant, float pivotY)
{
    HRESULT                    hr = S_OK;
    ComPtr<IDWriteTextLayout>  layout;



    CBRA (m_target != nullptr);

    hr = CreateLayout (letter, sizePx, width, height, &layout);
    CHR (hr);

    m_brush->SetColor (D2D1::ColorF (((argb >> 16) & 0xFF) / 255.0f, ((argb >> 8) & 0xFF) / 255.0f,
                                     (argb & 0xFF) / 255.0f, ((argb >> 24) & 0xFF) / 255.0f));

    m_target->SetTransform (D2D1::Matrix3x2F (1.0f, 0.0f, -slant, 1.0f, slant * pivotY, 0.0f));
    m_target->DrawTextLayout (D2D1::Point2F (x, top), layout.Get(), m_brush.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
    m_target->SetTransform (D2D1::Matrix3x2F::Identity());

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BitmapInkPen::CreateFactories
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BitmapInkPen::CreateFactories()
{
    HRESULT  hr = S_OK;



    if (m_d2dFactory == nullptr)
    {
        hr = D2D1CreateFactory (D2D1_FACTORY_TYPE_SINGLE_THREADED, m_d2dFactory.ReleaseAndGetAddressOf());
        CHR (hr);
    }

    if (m_dwriteFactory == nullptr)
    {
        hr = DWriteCreateFactory (DWRITE_FACTORY_TYPE_SHARED, __uuidof (IDWriteFactory),
                                  reinterpret_cast<IUnknown **> (m_dwriteFactory.ReleaseAndGetAddressOf()));
        CHR (hr);
    }

    if (m_wicFactory == nullptr)
    {
        hr = CoCreateInstance (CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (m_wicFactory.ReleaseAndGetAddressOf()));
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BitmapInkPen::CreateLayout
//
//  One letter, on a single line, centered down the box.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BitmapInkPen::CreateLayout (wchar_t letter, float sizePx, float width, float height, IDWriteTextLayout ** outLayout)
{
    HRESULT                    hr = S_OK;
    ComPtr<IDWriteTextFormat>  format;



    hr = CreateFactories();
    CHR (hr);

    hr = m_dwriteFactory->CreateTextFormat (kpszFace, nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                            DWRITE_FONT_STRETCH_NORMAL, sizePx, L"", &format);
    CHR (hr);

    hr = format->SetWordWrapping (DWRITE_WORD_WRAPPING_NO_WRAP);
    CHR (hr);

    hr = format->SetParagraphAlignment (DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    CHR (hr);

    hr = m_dwriteFactory->CreateTextLayout (&letter, 1, format.Get(), width, height, outLayout);
    CHR (hr);

Error:
    return hr;
}
