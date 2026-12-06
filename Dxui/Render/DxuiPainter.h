#pragma once

#include "Render/IDxuiPainter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPainter
//
//  Direct3D 11 geometry painter for the native UI runtime. Owns a
//  vertex / pixel shader pair plus a dynamic vertex buffer; consumers
//  submit colored quads (solid fills, gradients, outlined rects) and
//  the painter batches them into a single draw on `End()`. The painter
//  composites premultiplied-alpha source-over onto whatever render
//  target is bound by the caller.
//
//  Lifetime: `Initialize` allocates GPU resources from the device the
//  caller passes in (typically `D3DRenderer::GetDevice()`).
//  `OnDeviceLost` releases everything; `OnDeviceRestored` rebuilds
//  against the post-restore device. The painter holds non-owning
//  pointers to the device + context for the duration of one
//  Initialize -> Shutdown cycle.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiPainter : public IDxuiPainter
{
public:
    DxuiPainter  () = default;
    ~DxuiPainter ();

    HRESULT Initialize       (ID3D11Device         * pDevice,
                              ID3D11DeviceContext  * pContext);
    void    Shutdown         ();

    HRESULT OnDeviceLost     ();
    HRESULT OnDeviceRestored (ID3D11Device         * pDevice,
                              ID3D11DeviceContext  * pContext);

    //  A target given here is the one DrawCustom and FlushLayer draw into;
    //  without one, both do nothing.
    HRESULT Begin            (int viewportWidthPx,
                              int viewportHeightPx,
                              ID3D11RenderTargetView * pCustomTarget = nullptr);

    void    FillRect         (float xPx,
                              float yPx,
                              float widthPx,
                              float heightPx,
                              uint32_t argbColor) override;

    void    FillGradientRect (float xPx,
                              float yPx,
                              float widthPx,
                              float heightPx,
                              uint32_t argbTop,
                              uint32_t argbBottom) override;

    void    FillHorizontalGradientRect (float xPx,
                                        float yPx,
                                        float widthPx,
                                        float heightPx,
                                        uint32_t argbLeft,
                                        uint32_t argbRight) override;

    void    OutlineRect      (float xPx,
                              float yPx,
                              float widthPx,
                              float heightPx,
                              float thicknessPx,
                              uint32_t argbColor) override;

    void    OutlineRoundedRect (float xPx,
                                float yPx,
                                float widthPx,
                                float heightPx,
                                float radiusPx,
                                float thicknessPx,
                                uint32_t argbColor) override;

    void    FillRoundedRect  (float xPx,
                              float yPx,
                              float widthPx,
                              float heightPx,
                              float radiusPx,
                              uint32_t argbColor) override;

    // Filled circle with analytic edge coverage. Used for round
    // indicators (LEDs, radio dots, toggle thumbs).
    void    FillCircle       (float cxPx,
                              float cyPx,
                              float radiusPx,
                              uint32_t argbColor) override;

    void    FillConvexQuad    (float x0, float y0, float x1, float y1,
                               float x2, float y2, float x3, float y3,
                               uint32_t argbColor) override;
    void    FillEllipse       (float cxPx, float cyPx,
                               float radiusXPx, float radiusYPx,
                               uint32_t argbColor) override;
    void    DrawLine          (float x0, float y0, float x1, float y1,
                               float thicknessPx, uint32_t argbColor) override;
    void    FillTaperedCapsule (float x0, float y0, float r0, float x1, float y1, float r1,
                                float holeRadiusPx, float rimPx, uint32_t argbColor) override;
    void    FillTaperedCapsuleOnPlane (float x0, float y0, const std::array<float, 4> & planeToScreen, float bx, float by, float r0, float r1,
                                       float hole, float rim, uint32_t argbColor) override;
    void    FillRingSector    (float cxPx, float cyPx, float eyePx, float tilt, float r0, float r1, double angle0, double angle1,
                               int hardEdges, uint32_t argbColor) override;
    void    StrokeRingSector  (float cxPx, float cyPx, float eyePx, float tilt, float r, float thicknessPx, double angle0, double angle1,
                               int hardEnds, uint32_t argbColor) override;

    HRESULT End            (ID3D11RenderTargetView * pRtv);
    void    DrawCustom     (const RECT & rectPx, const DxuiCustomDraw & draw) override;
    void    FlushLayer     ()                                                 override;

    //  The host's text flush, which FlushLayer calls after drawing the queued
    //  fills. Without one, FlushLayer draws only the fills.
    void    SetTextFlush   (std::function<HRESULT()> flush) { m_textFlush = std::move (flush); }

    // Global alpha multiplier applied to every vertex's alpha channel.
    // Used by the Settings panel's live-preview state machine to fade
    // the whole UI without touching individual paint call sites. 1.0
    // is opaque (default), 0.0 is fully transparent.
    void    SetShimmerBand (float centerPx, float widthPx, float baseShare) override { m_band = { centerPx, widthPx, baseShare }; }
    void    SetGlobalAlpha (float alpha)            override { m_globalAlpha = (alpha < 0.0f) ? 0.0f : (alpha > 1.0f) ? 1.0f : alpha; }
    void    SetOrigin      (float xPx, float yPx)   override { m_originXPx = xPx; m_originYPx = yPx; }
    void    SetClipRect    (const RECT * clipPx)    override;
    bool    GetClipRect    (RECT & clipPx) const    override;
    float   GetGlobalAlpha () const                 override { return m_globalAlpha; }
    void    PushClip       (float xPx, float yPx, float widthPx, float heightPx) override;
    void    PopClip        ()                                                    override;
    void    SetErase       (bool erase)                                          override { m_erase = erase; }

    int     GetPendingVertexCount () const { return (int) m_vertices.size(); }

    static bool  TryClipRect (const D2D1_RECT_F & clip, float & x0, float & y0, float & x1, float & y1);

private:
    static constexpr size_t  kInitialVertexCapacity = 1024;


    static constexpr float   kShapeFringePx         = 1.0f;


    // Which signed-distance function the pixel shader evaluates for a quad.
    // Solid means no shape: the quad's own edges are the edges, at full
    // coverage, which is how every axis-aligned rect stays crisp. The values
    // must match the kKind constants in Painter.ps.hlsl.
    enum class ShapeKind
    {
        Solid       = 0,
        RoundedBox  = 1,
        RoundedRing = 2,
        Ellipse     = 3,
        Capsule     = 4,
        ConvexQuad  = 5,
        TaperedCapsule = 6,
        RingSector     = 7,     // 7 to 22: plus FillRingSector's hardEdges
        RingStroke     = 23,    // 23 to 26: plus StrokeRingSector's hardEnds
    };


    // Position (NDC), premultiplied color, then the shape: the vertex's
    // position in pixels relative to the shape's own origin, the shape's
    // parameters, and its kind. A convex quad instead carries the vertex's
    // signed distance to each of its four edges, which interpolates exactly
    // because distance to a line is affine in position. The shape fields are
    // zero for a solid quad. A ring stretch has its disk's center on the
    // target and its radii, eye distance and tilt in the disk and ring
    // fields instead, the same in every vertex and not interpolated.
    struct Vertex
    {
        float  x      = 0.0f;
        float  y      = 0.0f;
        float  r      = 0.0f;
        float  g      = 0.0f;
        float  b      = 0.0f;
        float  a      = 0.0f;
        float  localX = 0.0f;
        float  localY = 0.0f;
        float  shape0 = 0.0f;
        float  shape1 = 0.0f;
        float  shape2 = 0.0f;
        float  shape3 = 0.0f;
        float  kind   = 0.0f;
        float  edge0  = 0.0f;
        float  edge1  = 0.0f;
        float  edge2  = 0.0f;
        float  edge3  = 0.0f;
        float  band0  = 0.0f;
        float  band1  = 0.0f;
        float  band2  = 0.0f;
        float  diskX  = 0.0f;
        float  diskY  = 0.0f;
        float  ring0  = 0.0f;
        float  ring1  = 0.0f;
        float  ring2  = 0.0f;
        float  ring3  = 0.0f;
    };


    HRESULT  CreateShaders       ();
    HRESULT  CreatePipelineState ();
    HRESULT  EnsureVertexBuffer  (size_t requiredVerts);
    HRESULT  Flush               (ID3D11RenderTargetView * pRtv);
    void    PushQuad         (float xPx,
                              float yPx,
                              float widthPx,
                              float heightPx,
                              const Vertex & topLeft,
                              const Vertex & topRight,
                              const Vertex & bottomLeft,
                              const Vertex & bottomRight);
    // A quad whose edges come from a signed-distance shape rather than from
    // the quad itself. The quad is the shape's bounds grown by the AA fringe;
    // (localX, localY) is the quad's top-left relative to the shape's origin.
    void    PushShapeQuad    (float xPx,
                              float yPx,
                              float widthPx,
                              float heightPx,
                              float localXPx,
                              float localYPx,
                              ShapeKind kind,
                              float shape0,
                              float shape1,
                              float shape2,
                              float shape3,
                              uint32_t argbColor);
    // A quad over the box around a stretch of the tilted disk between radii
    // r0 and r1, grown by growPx, for FillRingSector and StrokeRingSector.
    void    PushSectorQuad   (float cxPx, float cyPx, float eyePx, float tilt, float r0, float r1, float growPx, double angle0, double angle1,
                              float edge0, float edge1, int kind, uint32_t argbColor);
    void    NdcFromPixel    (float xPx, float yPx, float & outX, float & outY) const;

    static Vertex MakeVertex     (uint32_t argbColor, float alphaMultiplier = 1.0f);
    static void   MakeEdgePlanes (const float px[4],
                                  const float py[4],
                                  float       nx[4],
                                  float       ny[4],
                                  float       offset[4]);
    static Vertex LerpCorners    (const Vertex & topLeft,
                                  const Vertex & topRight,
                                  const Vertex & bottomLeft,
                                  const Vertex & bottomRight,
                                  float          u,
                                  float          v);


    ID3D11Device                    * m_device  = nullptr;   // non-owning
    ID3D11DeviceContext             * m_context = nullptr;   // non-owning

    ComPtr<ID3D11VertexShader>        m_vs;
    ComPtr<ID3D11PixelShader>         m_ps;
    ComPtr<ID3D11InputLayout>         m_layout;
    ComPtr<ID3D11Buffer>              m_vertexBuffer;
    ComPtr<ID3D11BlendState>          m_blendState;
    ComPtr<ID3D11BlendState>          m_eraseBlendState;
    ComPtr<ID3D11RasterizerState>     m_rasterState;
    ComPtr<ID3D11DepthStencilState>   m_depthState;

    size_t                            m_vertexBufferCapacity = 0;
    int                               m_viewportWidthPx      = 0;
    int                               m_viewportHeightPx     = 0;
    bool                              m_betweenBeginEnd      = false;
    bool                              m_erase                = false;
    float                             m_globalAlpha          = 1.0f;
    std::array<float, 3>              m_band                 = {};
    float                             m_originXPx            = 0.0f;
    float                             m_originYPx            = 0.0f;
    bool                              m_hasClip              = false;
    RECT                              m_clipPx               = {};   // after the origin, like the vertices
    ID3D11RenderTargetView          * m_customTarget         = nullptr;   // non-owning, Begin to End

    std::vector<Vertex>               m_vertices;
    std::vector<D2D1_RECT_F>          m_clips;                  // screen pixels, innermost last

    std::function<HRESULT()>          m_textFlush;
};
