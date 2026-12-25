#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MockDxuiTextRenderer
//
//  Recording `IDxuiTextRenderer` implementation. `DrawString` appends
//  a `RecordedTextCall` to an internal vector. `Measure` returns a
//  canned size: callers can register exact (text -> size) pairs via
//  `SetCannedMetrics`; unregistered text falls back to
//      width  = text.size() * 7.0f
//      height = 16.0f
//
//  No DirectWrite factory is created. Every method is allocation-
//  free on the steady state.
//
////////////////////////////////////////////////////////////////////////////////



enum class RecordedTextKind
{
    DrawString,
    FillRect,
    PushClipRect,
    PopClipRect,
    DrawFramebuffer,      // text is unused; width and height are the destination
    DrawLine,             // x and y are the start, width and height the end
};


struct RecordedTextCall
{
    RecordedTextKind  kind         = RecordedTextKind::DrawString;
    std::wstring      text;
    float             x            = 0.0f;
    float             y            = 0.0f;
    float             width        = 0.0f;
    float             height       = 0.0f;
    uint32_t          argb         = 0;
    float             fontSizeDip  = 0.0f;
    std::wstring      fontFamily;
    DxuiTextHAlign    hAlign       = DxuiTextHAlign::Left;
    DxuiTextVAlign    vAlign       = DxuiTextVAlign::Top;
    DxuiFontWeight    weight       = DxuiFontWeight::Normal;
    bool              wrap         = true;
};



struct RecordedVectorIconCall
{
    const DxuiVectorIcon  * icon       = nullptr;
    float                   x          = 0.0f;
    float                   y          = 0.0f;
    float                   size       = 0.0f;
    uint32_t                foreground = 0;
    uint32_t                accent     = 0;
};



class MockDxuiTextRenderer : public IDxuiTextRenderer
{
public:
    MockDxuiTextRenderer  () = default;
    ~MockDxuiTextRenderer() override = default;

    const std::vector<RecordedTextCall>  & Calls () const { return m_calls; }
    void                                   Reset () { m_calls.clear(); m_iconCalls.clear(); m_vectorIconCalls.clear(); }

    //  DrawIconBitmap's destinations, apart from the other calls.
    const std::vector<RecordedTextCall> &  IconCalls() const { return m_iconCalls; }

    //  FillVectorIcon's calls, apart from the other calls.
    const std::vector<RecordedVectorIconCall> &  VectorIconCalls() const { return m_vectorIconCalls; }

    void  SetCannedMetrics  (const std::wstring & text, SIZE sizeDip);

    // Test knob: when true, MeasureString still returns S_OK but
    // reports zero width -- mimicking the transient DirectWrite
    // behavior observed during a live resize, used to verify the
    // menu bar reuses its cached item widths instead of collapsing.
    void  SetMeasureReturnsZero (bool returnsZero) { m_measureReturnsZero = returnsZero; }

    //  Test knob: a bold measurement's glyph width, so text measured bold is
    //  wider than the same text measured regular. Zero measures bold as
    //  regular.
    void  SetBoldGlyphWidth (float widthDip) { m_boldGlyphWidthDip = widthDip; }

    //  Test knob: the glyph width while GDI classic text is on, so text laid
    //  out by GDI's advances measures wider than by DirectWrite's. Zero
    //  measures both the same.
    void  SetGdiGlyphWidth (float widthDip) { m_gdiGlyphWidthDip = widthDip; }

    bool  SetGdiClassicText (bool on) override { return std::exchange (m_gdiClassic, on); }

    //  MeasureString with GDI classic text on, whichever mode is set.
    HRESULT  MeasureStringGdi (const wchar_t * text, float fontSizePx, const wchar_t * fontFamily, float & outWidthPx) override
    {
        bool     was    = SetGdiClassicText (true);
        float    height = 0.0f;
        HRESULT  hr     = MeasureString (text, fontSizePx, fontFamily, outWidthPx, height);



        (void) SetGdiClassicText (was);
        return hr;
    }

    HRESULT  DrawString    (const wchar_t      * text,
                            float                xDip,
                            float                yDip,
                            float                widthDip,
                            float                heightDip,
                            uint32_t             argbColor,
                            float                fontSizeDip,
                            const wchar_t      * fontFamily,
                            DxuiTextHAlign       hAlign,
                            DxuiTextVAlign       vAlign,
                            DxuiFontWeight       weight,
                            bool                 wrap) override;

    HRESULT  PushClipRect  (float xDip, float yDip, float widthDip, float heightDip) override;
    HRESULT  PopClipRect   () override;

    HRESULT  FillRect      (float xDip, float yDip, float widthDip, float heightDip, uint32_t argbColor) override;
    HRESULT  DrawLine      (float x0Dip, float y0Dip, float x1Dip, float y1Dip, float thicknessDip, uint32_t argbColor) override;

    HRESULT  FillVectorIcon (const DxuiVectorIcon & icon, float xDip, float yDip, float sizeDip, uint32_t foreground, uint32_t accent) override;

    HRESULT  MeasureString (const wchar_t * text,
                            float           fontSizeDip,
                            const wchar_t * fontFamily,
                            float         & outWidthDip,
                            float         & outHeightDip) override;

    HRESULT  MeasureStringWeighted (const wchar_t * text,
                                    float           fontSizeDip,
                                    const wchar_t * fontFamily,
                                    DxuiFontWeight  weight,
                                    float         & outWidthDip,
                                    float         & outHeightDip) override;

    //  A line kLineFactor times the font size tall, with its baseline
    //  kBaselineFactor times the font size below the line's top.
    static constexpr float  kLineFactor     = 1.33f;
    static constexpr float  kBaselineFactor = 1.06f;

    HRESULT  GetLineMetrics (float           fontSizeDip,
                             const wchar_t * fontFamily,
                             DxuiFontWeight  weight,
                             float         & outHeightDip,
                             float         & outBaselineDip) override
    {
        (void) fontFamily;
        (void) weight;

        outHeightDip   = fontSizeDip * kLineFactor;
        outBaselineDip = fontSizeDip * kBaselineFactor;
        return S_OK;
    }

    //  Wrapped measurement, modeled rather than laid out, but broken at WORDS
    //  the way a real renderer breaks. Canned metrics still win outright -- a
    //  test that states the size of a block means that size, wrapped or not.
    HRESULT  MeasureStringWrapped (const wchar_t * text,
                                   float           fontSizeDip,
                                   const wchar_t * fontFamily,
                                   float           maxWidthDip,
                                   float         & outWidthDip,
                                   float         & outHeightDip) override;

    //  The wrapped measurement above. Each call's text and weight are added to
    //  WrappedMeasures.
    HRESULT  MeasureStringWrappedWeighted (const wchar_t * text,
                                           float           fontSizeDip,
                                           const wchar_t * fontFamily,
                                           DxuiFontWeight  weight,
                                           float           maxWidthDip,
                                           float         & outWidthDip,
                                           float         & outHeightDip) override;

    //  Each weighted wrapped measurement's text and weight, in order.
    const std::vector<std::pair<std::wstring, DxuiFontWeight>> &  WrappedMeasures() const { return m_wrappedMeasures; }

    //  Greedy word wrap: how many lines `text` needs in a box `maxWidthDip`
    //  wide, at `glyphWidthDip` per character. See the .cpp.
    static int  CountWrappedLines (const std::wstring & text,
                                   float                glyphWidthDip,
                                   float                maxWidthDip);

    HRESULT  DrawIconBitmap (const uint32_t * srcBgraPremul,
                             int              srcWidthPx,
                             int              srcHeightPx,
                             float            destXDip,
                             float            destYDip,
                             float            destWidthDip,
                             float            destHeightDip) override;

    //  Recorded, with the source size kept so a test can tell which buffer
    //  was drawn.
    HRESULT  DrawFramebuffer (const uint32_t * srcBgraPixels,
                              int              srcWidthPx,
                              int              srcHeightPx,
                              float            destXDip,
                              float            destYDip,
                              float            destWidthDip,
                              float            destHeightDip,
                              bool             sharp = false) override;

    int  GetLastFramebufferWidth  () const { return m_lastFramebufferW; }
    int  GetLastFramebufferHeight () const { return m_lastFramebufferH; }

    //  The face the last MeasureString call measured in.
    const std::wstring &  GetLastMeasureFamily() const { return m_lastMeasureFamily; }

private:
    std::vector<RecordedTextCall>                         m_calls;
    std::vector<RecordedTextCall>                         m_iconCalls;
    std::vector<RecordedVectorIconCall>                   m_vectorIconCalls;
    std::map<std::wstring, SIZE>                          m_cannedMetrics;
    std::vector<std::pair<std::wstring, DxuiFontWeight>>  m_wrappedMeasures;
    std::wstring                                          m_lastMeasureFamily;
    bool                                                  m_measureReturnsZero = false;
    float                                                 m_boldGlyphWidthDip  = 0.0f;
    float                                                 m_gdiGlyphWidthDip   = 0.0f;
    bool                                                  m_gdiClassic         = false;
    int                                                   m_lastFramebufferW   = 0;
    int                                                   m_lastFramebufferH   = 0;
};
