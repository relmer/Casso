#pragma once

#include "Render/IDxuiTextRenderer.h"
#include "Render/DxuiRenderTargets.h"
#include "Render/DxuiRenderIcons.h"
#include "Render/DxuiGdiText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextRenderer
//
//  Direct2D-on-Direct3D11 text renderer. Owns a Direct2D device +
//  context bound to a back-buffer surface acquired from the swap chain
//  via `IDXGISurface`, plus a DirectWrite factory and a tiny cache of
//  text formats keyed by `(family, weight, size, dpi)`. Geometry
//  emitted between `BeginDraw` and `EndDraw` composites on top of
//  whatever the D3D pipeline drew earlier in the same frame.
//
//  Lifetime: `Initialize` allocates the Direct2D factory + device
//  against the shared `ID3D11Device` (which MUST have been created
//  with `D3D11_CREATE_DEVICE_BGRA_SUPPORT`). `BindBackBuffer` rebinds
//  the target bitmap whenever the swap chain resizes. `OnDeviceLost`
//  drops every D2D resource so a subsequent `OnDeviceRestored` can
//  rebuild against the new device.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiTextRenderer : public IDxuiTextRenderer
{
public:
    DxuiTextRenderer  () = default;
    ~DxuiTextRenderer ();

    HRESULT  Initialize       (ID3D11Device * pDevice);
    void     Shutdown         ();

    // Hand DirectWrite a font covering a private-use range. Every string drawn
    // afterward resolves those codepoints to it, so a caller puts the character
    // in an ordinary wide string and nothing else has to know a second font
    // exists -- no family argument, no separate draw call, no measuring around
    // it.
    //
    // Static because renderers are per window: the main window, every popup and
    // every modal each build their own, so registering against an instance
    // would leave the glyphs to whichever window happened to be first. Call it
    // once at startup, before any window exists; a format built beforehand
    // keeps the fallback it was made with.
    static HRESULT  AddSymbolFont (const void * pFontBytes,
                                   size_t       byteCount,
                                   uint32_t     firstCodepoint,
                                   uint32_t     lastCodepoint);

    // Whether AddSymbolFont succeeded. Chrome that shows a symbol INSTEAD of
    // the words has to ask: registration is best-effort at startup, and
    // without it a private-use codepoint draws as a missing-glyph box that
    // names nothing at all.
    static bool  HasSymbolFont () { return s_fontFallback != nullptr; }

    //  Whether a font family with this name is installed. Private-use glyphs
    //  in a missing face render as nothing, so a caller choosing between icon
    //  fonts checks first.
    static bool  IsFontFamilyInstalled (const wchar_t * family);

    //  The height of text wrapped at a width, in DIPs, measured as DrawString
    //  lays it out, for sizing a window before its renderer exists.
    static HRESULT  MeasureWrappedDip (const wchar_t * text, float fontSizeDip, const wchar_t * fontFamily, DxuiFontWeight weight,
                                       float widthDip, float & outHeightDip);
    static HRESULT  MeasureLineDip    (const wchar_t * text, float fontSizeDip, const wchar_t * fontFamily, DxuiFontWeight weight,
                                       float & outWidthDip);

    // A theme's typography: the face drawn for DxuiTheme::kBodyFace and the
    // scale it is drawn at, the text glow, and whether color glyphs are drawn
    // in the text color. Changed only through the setters below, which assign
    // each change a generation no other change has, so a renderer drops its
    // caches when the typography it uses changes.
    struct Typography
    {
        ComPtr<IDWriteFontCollection1>  bodyFaceFonts;
        std::wstring                    bodyFaceFamily;
        const void                    * bodyFaceSource   = nullptr;
        float                           bodyFaceScale    = 1.0f;
        uint8_t                         glowAlpha        = 0;
        float                           glowRadiusEm     = 0.0f;
        bool                            monochromeGlyphs = false;
        uint32_t                        generation       = 0;
    };

    // The process default typography, set from the emulator's theme. A
    // window with a different theme attaches a typography (AttachTypography),
    // and every renderer drawing for that window or a window it owns uses it.
    static HRESULT  SetBodyFace               (const void * pFontBytes,
                                               size_t       byteCount,
                                               float        sizeScale)   { return SetBodyFace (s_typography, pFontBytes, byteCount, sizeScale); }
    static void          ClearBodyFace             ()                         { ClearBodyFace (s_typography); }
    static void          SetTextGlow               (uint8_t alpha, float radiusEm) { SetTextGlow (s_typography, alpha, radiusEm); }
    static void          SetMonochromeGlyphsForced (bool forced)              { SetMonochromeGlyphsForced (s_typography, forced); }
    static Typography  & GetDefaultTypography      ()                         { return s_typography; }

    static HRESULT  SetBodyFace               (Typography & typography,
                                               const void * pFontBytes,
                                               size_t       byteCount,
                                               float        sizeScale);
    static void     ClearBodyFace             (Typography & typography);
    static void     SetTextGlow               (Typography & typography, uint8_t alpha, float radiusEm);
    static void     SetMonochromeGlyphsForced (Typography & typography, bool forced);

    // A window's typography, for the window and every window it owns. Null
    // returns them to the process default. The typography must outlive the
    // attachment, so a window detaches it before it is destroyed.
    static void     AttachTypography          (HWND hwnd, const Typography * typography);

    // The typography attached to a window or the nearest window that owns
    // it, or the process default.
    static const Typography &  FindTypography (HWND hwnd);

    // The window this renderer draws for, whose typography it uses.
    void     SetTypographyWindow (HWND hwnd);

    // A typography used in place of the window's, or null to go back to the
    // window's. The typography must outlive its use here.
    void     SetFixedTypography  (const Typography * typography);

    // Incremented whenever the body face changes. A layout measured at an
    // older value is out of date and is measured again.
    static uint32_t GetTypographyGeneration   ()            { return s_typographyGeneration; }

    HRESULT  BindBackBuffer   (IDXGISurface * pBackBufferSurface,
                               UINT           dpiX,
                               UINT           dpiY);
    void     UnbindBackBuffer ();

    HRESULT  BeginDraw        ();
    HRESULT  EndDraw          ();

    HRESULT  BeginDrawOffscreen () { return m_targets.BeginDrawOffscreen(); }
    HRESULT  EndDrawComposite   () { return m_targets.EndDrawComposite(); }

    // Record this pass instead of drawing it, and replay it at EndDrawDeferred.
    //
    // WHAT THE PAGE PASS USES, because it interleaves with the painter: the
    // panel tree emits D2D text and D3D fills in one walk, and the text is
    // only on top because the painter flushes first. Direct2D does not hold a
    // batch that long -- past a few hundred draws it flushes on its own, and
    // whatever it already put on the back buffer the fills then cover.
    //
    // A command list has no pixels, so there is nothing for an early flush to
    // land on; it accumulates until Close and replays where the caller says.
    // BeginDrawOffscreen solves the same problem with a real bitmap, and pays
    // a full-screen clear and a full-screen blit every frame for it -- 16 ms
    // at 2880x1824, which is the window-area cost GH #131 is about. This pays
    // neither.
    HRESULT  BeginDrawDeferred () { return m_targets.BeginDrawDeferred(); }
    HRESULT  EndDrawDeferred   () { return m_targets.EndDrawDeferred(); }

    // Replays the command list so far onto the back buffer and continues the
    // pass in a new one, so a fill drawn after this covers the text drawn
    // before it. IDxuiPainter::FlushLayer calls it through the host's text
    // flush, after drawing the queued fills. Pushed clips, the origin and any
    // skew apply in the new command list too. A no-op outside a deferred pass.
    HRESULT  FlushDeferred     () { return m_targets.FlushDeferred(); }

    // Glyphs as a TEXTURE. See IDxuiTextRenderer for what these are for;
    // the target is created on demand and grown to fit, and the view handed
    // back stays valid until the next BeginDrawToTexture.
    HRESULT  BeginDrawToTexture   (UINT widthPx, UINT heightPx) override { return m_targets.BeginDrawToTexture (widthPx, heightPx); }
    HRESULT  EndDrawToTexture     (ID3D11ShaderResourceView ** outSrv) override { return m_targets.EndDrawToTexture (outSrv); }
    void     GetDrawToTextureSize (UINT & outWidthPx, UINT & outHeightPx) const override { m_targets.GetDrawToTextureSize (outWidthPx, outHeightPx); }

    // Source-compatibility aliases for existing call sites that
    // reference `DxuiTextRenderer::HAlign` / `::VAlign`. The canonical
    // names are the namespace-scope enums declared in IDxuiTextRenderer.h.
    using HAlign = DxuiTextHAlign;
    using VAlign = DxuiTextVAlign;

    HRESULT  DrawString       (const wchar_t * text,
                               float           xDip,
                               float           yDip,
                               float           widthDip,
                               float           heightDip,
                               uint32_t        argbColor,
                               float           fontSizeDip,
                               const wchar_t * fontFamily,
                               DxuiTextHAlign  hAlign = DxuiTextHAlign::Left,
                               DxuiTextVAlign  vAlign = DxuiTextVAlign::Top,
                               DxuiFontWeight  weight = DxuiFontWeight::Normal,
                               bool            wrap   = true) override;

    // A run of printable ASCII drawn as one glyph run with every advance a
    // cell, so it needs no layout at all; any other character is drawn alone
    // in its cell through DrawString.
    HRESULT  DrawCells        (const wchar_t        * text,
                               float                  xDip,
                               float                  yDip,
                               float                  cellWidthDip,
                               float                  heightDip,
                               uint32_t               argbColor,
                               const DxuiFontHandle & font) override;

    // Push an axis-aligned clip rect onto the d2d context. All
    // subsequent DrawString / FillRect calls are clipped to the
    // intersection of currently-active clips until the matching
    // PopClipRect. Used by single-line text inputs to clip their
    // scrolling text content to the visible inner rect.
    HRESULT  PushClipRect     (float xDip, float yDip, float widthDip, float heightDip) override;
    HRESULT  EraseRoundedRect (float xDip, float yDip, float widthDip, float heightDip, float radiusDip);
    HRESULT  PopClipRect      () override;

    void     PushTextSkew     (float tanX, float yPivotDip) override;
    void     PopTextSkew      () override;
    void     PushTextRotation (float degrees, float cxDip, float cyDip) override;
    void     PopTextRotation  () override;

    void     PushMonochromeGlyphs () override { m_monochromeGlyphs = true;  }
    void     PopMonochromeGlyphs  () override { m_monochromeGlyphs = false; }

    HRESULT  BeginShadowCapture () override                                             { return m_targets.BeginShadowCapture(); }
    HRESULT  EndShadowCapture   (float spreadDip, float blurDip, float opacity) override { return m_targets.EndShadowCapture (spreadDip, blurDip, opacity); }

    HRESULT  FillEllipse      (float cxDip, float cyDip, float radiusXDip, float radiusYDip, uint32_t argbColor) override;
    HRESULT  FillVectorIcon   (const DxuiVectorIcon & icon, float xDip, float yDip, float sizeDip, uint32_t foreground, uint32_t accent) override { return m_icons.FillVectorIcon (icon, xDip, yDip, sizeDip, foreground, accent); }
    HRESULT  DrawEllipse      (float cxDip, float cyDip, float radiusXDip, float radiusYDip, float thicknessDip, uint32_t argbColor) override;
    HRESULT  DrawLine         (float x0Dip, float y0Dip, float x1Dip, float y1Dip, float thicknessDip, uint32_t argbColor) override;
    HRESULT  FillPolygon      (const DxuiPointF * points, size_t count, uint32_t argbColor) override;

    HRESULT  FillRect         (float    xDip,
                               float    yDip,
                               float    widthDip,
                               float    heightDip,
                               uint32_t argbColor) override;

    // Uploads a CPU-side BGRA8 framebuffer into a cached ID2D1Bitmap
    // and draws it into the destination rect with linear filtering.
    // Used by the Settings → Theme preview to show the live emulator
    // image inside the mock window. The bitmap is recreated if srcW
    // or srcH changes; otherwise CopyFromMemory uploads the new
    // pixels every call (cheap at 560x384 = 860 KB).
    HRESULT  DrawFramebuffer  (const uint32_t * srcBgraPixels,
                               int              srcWidthPx,
                               int              srcHeightPx,
                               float            destXDip,
                               float            destYDip,
                               float            destWidthDip,
                               float            destHeightDip,
                               bool             sharp = false) override
    {
        return m_icons.DrawFramebuffer (srcBgraPixels, srcWidthPx, srcHeightPx, destXDip, destYDip, destWidthDip, destHeightDip, sharp);
    }

    // Same shape as DrawFramebuffer but keeps its own cache, one bitmap per
    // distinct picture, so the emulator framebuffer cache (refreshed every
    // theme-preview frame) doesn't thrash against icons, and so several
    // pictures can be drawn in one frame. Source pixels MUST be
    // premultiplied BGRA8.
    HRESULT  DrawIconBitmap   (const uint32_t * srcBgraPremul,
                               int              srcWidthPx,
                               int              srcHeightPx,
                               float            destXDip,
                               float            destYDip,
                               float            destWidthDip,
                               float            destHeightDip) override
    {
        return m_icons.DrawIconBitmap (srcBgraPremul, srcWidthPx, srcHeightPx, destXDip, destYDip, destWidthDip, destHeightDip);
    }

    HRESULT  MeasureString    (const wchar_t * text,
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

    HRESULT  MeasurePlaces  (const std::wstring & text,
                             float                fontSizeDip,
                             const wchar_t      * fontFamily,
                             DxuiFontWeight       weight,
                             std::vector<float> & outPlaces) override;

    HRESULT  GetLineMetrics (float           fontSizeDip,
                             const wchar_t * fontFamily,
                             DxuiFontWeight  weight,
                             float         & outHeightDip,
                             float         & outBaselineDip) override;

    HRESULT  MeasureStringWrapped (const wchar_t * text,
                                   float           fontSizeDip,
                                   const wchar_t * fontFamily,
                                   float           maxWidthDip,
                                   float         & outWidthDip,
                                   float         & outHeightDip) override;

    HRESULT  MeasureStringWrappedWeighted (const wchar_t * text,
                                           float           fontSizeDip,
                                           const wchar_t * fontFamily,
                                           DxuiFontWeight  weight,
                                           float           maxWidthDip,
                                           float         & outWidthDip,
                                           float         & outHeightDip) override;

    HRESULT  MeasureStringGdi  (const wchar_t * text, float fontSizePx, const wchar_t * fontFamily, float & outWidthPx) override { return m_gdi.MeasureStringGdi (text, fontSizePx, fontFamily, outWidthPx); }
    HRESULT  GetLineHeightGdi  (float fontSizePx, const wchar_t * fontFamily, float & outHeightPx) override { return m_gdi.GetLineHeightGdi (fontSizePx, fontFamily, outHeightPx); }
    bool     SetGdiClassicText (bool on) override  { bool was = m_gdiClassic; m_gdiClassic = on; return was; }

    HRESULT  DrawSvgIcon       (const std::string & svg, float xDip, float yDip, float sizeDip) override { return m_icons.DrawSvgIcon (svg, xDip, yDip, sizeDip); }

    HRESULT  HitTestText       (const wchar_t * text, float fontSizeDip, const wchar_t * fontFamily,
                                float widthDip, float heightDip, DxuiTextHAlign hAlign, DxuiTextVAlign vAlign,
                                float xDip, float yDip, size_t & outIndex) override;

    HRESULT  GetTextRangeRects (const wchar_t * text, float fontSizeDip, const wchar_t * fontFamily,
                                float widthDip, float heightDip, DxuiTextHAlign hAlign, DxuiTextVAlign vAlign,
                                size_t start, size_t length, std::vector<TextRangeRect> & outRects) override;

    HRESULT  OnDeviceLost     ();
    HRESULT  OnDeviceRestored (ID3D11Device * pDevice);

    bool     IsTargetBound    () const { return m_targetBound; }

    // Global alpha multiplier (matches DxuiPainter::SetGlobalAlpha).
    // Pre-multiplied into every brush's alpha channel and into the
    // opacity arg of DrawBitmap so a single switch fades all text,
    // filled rects, and the framebuffer preview uniformly.
    void     SetGlobalAlpha   (float alpha) override { m_globalAlpha = (alpha < 0.0f) ? 0.0f : (alpha > 1.0f) ? 1.0f : alpha; }
    void     SetOrigin        (float xPx, float yPx) override;
    float    GetGlobalAlpha   () const      override { return m_globalAlpha; }

private:
    static D2D1_COLOR_F  ColorFromArgb (uint32_t argbColor);

    static HRESULT       CreateMemoryFontCollection (const void                      * pFontBytes,
                                                     size_t                            byteCount,
                                                     ComPtr<IDWriteFontCollection1>  & outCollection,
                                                     std::wstring                    & outFamilyName);

    static bool          IsBodyFaceRequest          (const wchar_t * family);

    struct TextFormatKey
    {
        std::wstring        family;
        float               sizeDip = 0.0f;
        DxuiFontWeight      weight  = DxuiFontWeight::Normal;

        bool operator < (const TextFormatKey & other) const
        {
            if (family != other.family) { return family < other.family; }
            if (sizeDip != other.sizeDip) { return sizeDip < other.sizeDip; }
            return weight < other.weight;
        }
    };


    // Key for the shaped-text-layout cache. A DirectWrite text layout owns the
    // font-fallback + shaping work, which is expensive and allocation-heavy;
    // caching one per distinct (text, format, alignment, box) lets repeated
    // frames re-draw unchanged chrome via DrawTextLayout with no re-shaping.
    struct LayoutCacheKey
    {
        std::wstring        text;
        std::wstring        family;
        float               sizeDip = 0.0f;
        DxuiFontWeight      weight  = DxuiFontWeight::Normal;
        int                 hAlign  = 0;
        int                 vAlign  = 0;
        bool                wrap    = false;
        float               maxW    = 0.0f;
        float               maxH    = 0.0f;
        bool                gdi     = false;

        bool operator < (const LayoutCacheKey & o) const
        {
            if (gdi     != o.gdi)     { return gdi     < o.gdi;     }
            if (text    != o.text)    { return text    < o.text;    }
            if (family  != o.family)  { return family  < o.family;  }
            if (sizeDip != o.sizeDip) { return sizeDip < o.sizeDip; }
            if (weight  != o.weight)  { return weight  < o.weight;  }
            if (hAlign  != o.hAlign)  { return hAlign  < o.hAlign;  }
            if (vAlign  != o.vAlign)  { return vAlign  < o.vAlign;  }
            if (wrap    != o.wrap)    { return wrap    < o.wrap;    }
            if (maxW    != o.maxW)    { return maxW    < o.maxW;    }
            return maxH < o.maxH;
        }
    };


    HRESULT  EnsureTextFormat (const wchar_t                * family,
                               float                          fontSizeDip,
                               DxuiFontWeight                 weight,
                               IDWriteTextFormat           ** outFormat);


    HRESULT  EnsureCapMidY    (const wchar_t                * family,
                               float                          fontSizeDip,
                               DxuiFontWeight                 weight,
                               IDWriteTextFormat            * format,
                               float                        & outCapMidY);


    // Cached solid-color brush keyed by ARGB (opacity re-applied per use).
    HRESULT  EnsureBrush      (uint32_t                       argb,
                               ID2D1SolidColorBrush        ** outBrush);


    // What DrawCells needs of a face at a size and weight: the face itself,
    // the glyph for each printable ASCII character, and where DrawString
    // puts the baseline below a line's top.
    static constexpr wchar_t  s_kFirstCellChar = L' ';
    static constexpr wchar_t  s_kLastCellChar  = L'~';

    struct CellFont
    {
        ComPtr<IDWriteFontFace>                                     face;
        std::array<UINT16, s_kLastCellChar - s_kFirstCellChar + 1>  glyphs   = {};
        float                                                       baseline = 0.0f;
    };

    HRESULT  EnsureCellFont   (const DxuiFontHandle         & font,
                               const CellFont              ** outFont);

    HRESULT  FindOrMakeCellFont (const DxuiFontHandle       & font,
                                 const CellFont            ** outFont);

    void     DrawCellRun      (const CellFont               & cellFont,
                               const wchar_t                * text,
                               size_t                         count,
                               float                          xDip,
                               float                          yDip,
                               float                          cellWidthDip,
                               float                          fontSizeDip,
                               ID2D1SolidColorBrush         * brush);


    // Cached shaped text layout (see LayoutCacheKey). Alignment / wrapping are
    // set on the layout itself so the shared format is never mutated.
    HRESULT  EnsureLayout     (const wchar_t                * text,
                               const wchar_t                * family,
                               float                          fontSizeDip,
                               DxuiFontWeight                 weight,
                               DxuiTextHAlign                 hAlign,
                               DxuiTextVAlign                 vAlign,
                               bool                           wrap,
                               float                          maxWidthDip,
                               float                          maxHeightDip,
                               IDWriteTextLayout           ** outLayout);


    ComPtr<ID2D1Factory1>       m_d2dFactory;

    ComPtr<ID2D1Device>         m_d2dDevice;
    ComPtr<ID2D1DeviceContext>  m_d2dContext;

    D2D1_MATRIX_3X2_F        m_savedTransform = D2D1::Matrix3x2F::Identity();
    ComPtr<ID2D1Bitmap1>     m_target;

    // The D3D device the D2D one rides on, kept so the text-as-texture
    // target can be created. Everything else here works through D2D.
    ComPtr<ID3D11Device>              m_d3dDevice;


    ComPtr<IDWriteFactory>            m_dwriteFactory;

    // Set by AddSymbolFont, and shared by every renderer in the process. The
    // collection is held only to keep the fallback's reference to it valid;
    // nothing looks a family up in it by name.
    static inline ComPtr<IDWriteFontCollection1>  s_symbolFonts;
    static inline ComPtr<IDWriteFontFallback>     s_fontFallback;

    // One loader for every in-memory font, registered with the shared factory
    // when the first in-memory font is loaded. DirectWrite has no way to
    // unregister a loader that existing formats reference, so a loader per
    // call would accumulate one per theme switch.
    static inline ComPtr<IDWriteInMemoryFontFileLoader>  s_memoryFontLoader;

    // The process default typography. s_typographyGeneration counts changes
    // to every typography, so no two changes have the same generation, and
    // s_attachGeneration counts attachments, so a renderer looks its window's
    // typography up again only after one.
    static constexpr const wchar_t              * s_kpszTypographyProp   = L"DxuiTypography";
    static inline Typography                      s_typography;
    static inline uint32_t                        s_typographyGeneration = 0;
    static inline uint32_t                        s_attachGeneration     = 0;

    // The typography this renderer draws in, the one fixed in place of the
    // window's, the window it was found from, the attachment it was found at,
    // and the generation the caches were built for.
    const Typography                            * m_typography           = &s_typography;
    const Typography                            * m_fixedTypography      = nullptr;
    HWND                                          m_typographyHwnd       = nullptr;
    uint32_t                                      m_attachGeneration     = 0;
    uint32_t                                      m_typographyGeneration = 0;

    void     SyncTypography ();
    HRESULT  DrawGlow       (IDWriteTextLayout      * pLayout,
                             D2D1_POINT_2F            origin,
                             uint32_t                 argbColor,
                             float                    fontSizeDip,
                             D2D1_DRAW_TEXT_OPTIONS   options);

    std::map<TextFormatKey,
             ComPtr<IDWriteTextFormat>>  m_formatCache;

    std::map<TextFormatKey, float>       m_capMidCache;

    std::map<TextFormatKey, CellFont>    m_cellFonts;

    //  The cell font and brush found last, checked ahead of their maps, as a
    //  hex view asks for the same ones for every value it draws.
    const CellFont                     * m_lastCellFont   = nullptr;
    std::wstring                         m_lastCellFamily;
    float                                m_lastCellSize   = 0.0f;
    DxuiFontWeight                       m_lastCellWeight = DxuiFontWeight::Normal;
    ID2D1SolidColorBrush               * m_lastBrush      = nullptr;
    uint32_t                             m_lastBrushArgb  = 0;

    // DrawCellRun's glyphs and advances, kept so a run does not allocate.
    std::vector<UINT16>                  m_cellGlyphs;
    std::vector<FLOAT>                   m_cellAdvances;

    std::map<uint32_t,
             ComPtr<ID2D1SolidColorBrush>>  m_brushCache;

    // The layouts made or used since the last turnover, and the generation
    // before them. See EnsureLayout.
    std::map<LayoutCacheKey,
             ComPtr<IDWriteTextLayout>>     m_layoutCache;
    std::map<LayoutCacheKey,
             ComPtr<IDWriteTextLayout>>     m_oldLayoutCache;

    //  Laid out and drawn by GDI's whole-pixel advances while set.
    bool                              m_gdiClassic = false;

    //  Pushes the stored origin into the D2D transform. Called on BeginDraw
    //  and on a SetOrigin made while drawing.
    void  ApplyOrigin ();

    bool                              m_targetBound = false;
    bool                              m_drawing     = false;
    float                             m_globalAlpha = 1.0f;
    float                             m_originXPx   = 0.0f;
    float                             m_originYPx   = 0.0f;

    // See PushMonochromeGlyphs: while set, DrawString leaves color fonts off.
    bool                              m_monochromeGlyphs = false;

    // The clips PushClipRect has pushed and PopClipRect has not popped, each
    // with the transform it was pushed under. Direct2D requires an empty clip
    // stack at EndDraw, so FlushDeferred pops them and pushes them again in
    // the new recording.
    struct PushedClip
    {
        D2D1_RECT_F        rect      = {};
        D2D1_MATRIX_3X2_F  transform = {};
    };

    std::vector<PushedClip>           m_pushedClips;

    friend class DxuiRenderTargets;
    friend class DxuiRenderIcons;
    friend class DxuiGdiText;

    DxuiRenderTargets  m_targets { *this };
    DxuiRenderIcons    m_icons   { *this };
    DxuiGdiText        m_gdi     { *this };
};
