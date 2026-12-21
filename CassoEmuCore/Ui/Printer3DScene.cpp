#include "Pch.h"

#include "Printer3DScene.h"

#include "Render/SceneCamera.h"
#include "Ui/Scene/SceneLighting.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Scene constants. World space is the desk scene's: X right, Y up, Z toward
//  the viewer, millimeters, the printer's feet on y = 0 and its front face at
//  z = 0.
//
////////////////////////////////////////////////////////////////////////////////

// Camera: in front and above, looking down far enough to see into the
// carriage well under the cover, with the printer low in the frame and room
// above it for about a page of paper.
static constexpr float   s_kEye[3]   = { 0.0f, 470.0f, 700.0f };
static constexpr float   s_kAt[3]    = { 0.0f, 190.0f, -130.0f };

// How far the camera may slide, in mm, at the ends of each pan.
static constexpr float   s_kWorldPanYSpanMm = 120.0f;
static constexpr float   s_kCamPanYSpanMm   = 210.0f;

// The room-light shadow maps. The printer is about half a meter across, so
// a 2048 map puts a texel at about a quarter of a millimeter.
static constexpr UINT    s_kShadowTexels  = 2048;
static constexpr float   s_kShadowBias    = 0.0016f;
static constexpr float   s_kShadowStrength = 0.55f;





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::Initialize
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Printer3DScene::Initialize (ID3D11Device * device, ID3D11DeviceContext * context)
{
    m_context = context;

    return m_renderer.Initialize (device, context);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::SetModel
//
//  Loads the model and lays the paper path against its platen. The sheet
//  wraps the platen to well past its top, under the paper bail's rollers,
//  runs back under the cover, and turns upright behind the cover's rear edge,
//  leaning back 15 degrees over the rear housing. Those angles and lengths
//  are checked against the cover's inside and the rear housing's top, so the
//  sheet clears both.
//
//  The clear parts get their translucency here, premultiplied, so they can
//  sit on the GPU between frames.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Printer3DScene::SetModel (std::span<const uint8_t> meshBlob)
{
    constexpr float  kPaperGapMm    = 0.5f;
    constexpr float  kPeelLeanDeg   = 75.0f;
    constexpr float  kRunMm         = 18.0f;
    constexpr float  kBendRadiusMm  = 22.0f;
    constexpr float  kRiseLeanDeg   = 15.0f;
    constexpr float  kRiseMm        = 150.0f;
    constexpr float  kCurlRadiusMm  = 55.0f;
    constexpr float  kCurlSweepDeg  = 140.0f;
    constexpr float  kDegToRad      = std::numbers::pi_v<float> / 180.0f;
    constexpr float  kClearAlpha    = 0.30f;



    HRESULT                 hr     = S_OK;
    const PrinterPlaten   & platen = m_model.GetPlaten();



    m_hasModel = false;

    hr = m_model.Load (meshBlob);
    CHR (hr);

    m_paperLayout.printLineY = platen.y - platen.radius - kPaperGapMm;
    m_paperLayout.printLineZ = platen.z;
    m_paperLayout.wrapRadius = platen.radius + kPaperGapMm;
    m_paperLayout.peelLean   = kPeelLeanDeg * kDegToRad;
    m_paperLayout.runMm      = kRunMm;
    m_paperLayout.bendRadius = kBendRadiusMm;
    m_paperLayout.riseLean   = kRiseLeanDeg * kDegToRad;
    m_paperLayout.riseMm     = kRiseMm;
    m_paperLayout.curlRadius = kCurlRadiusMm;
    m_paperLayout.curlSweep  = kCurlSweepDeg * kDegToRad;

    m_clear = m_model.GetClearVerts();

    for (Vertex & v : m_clear)
    {
        v.a  = kClearAlpha;
        v.r *= kClearAlpha;
        v.g *= kClearAlpha;
        v.b *= kClearAlpha;
    }

    m_geometryRev++;
    m_hasModel = true;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::SetContent
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Printer3DScene::SetContent (const uint32_t * bgra, int width, int height)
{
    HRESULT   hr = S_OK;



    hr = m_renderer.UpdateContentTexture (bgra, width, height);
    CHR (hr);

    m_contentWidth  = width;
    m_contentHeight = height;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::SetHeadColumn01
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::SetHeadColumn01 (float x01)
{
    m_head01 = std::clamp (x01, 0.0f, 1.0f);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::SetPaperFeed01
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::SetPaperFeed01 (float feed01)
{
    m_paperFeed01 = std::clamp (feed01, 0.0f, 1.0f);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::SetZoom
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::SetZoom (float zoom)
{
    constexpr float  kMaxZoom = 4.0f;



    m_zoom = std::clamp (zoom, 1.0f, kMaxZoom);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::SetPanX
//
//  At full pan a paper edge sits under the eye; the zoom-narrowed field of
//  view then frames that edge.
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::SetPanX (float panXNorm)
{
    const PrinterLine  & paper     = m_model.GetPaperLine();
    float                halfWidth = (paper.maxX - paper.minX) * 0.5f;



    m_panX = std::clamp (panXNorm, -1.0f, 1.0f) * halfWidth;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::SetWorldPanY
//
//  Clamped to the downward half only: the printer is anchored to the bottom
//  of the window, so an upward world pan, which would float the machine off
//  the bottom edge, is not allowed. Only the rubber band at the top of the
//  scrollback nudges the world.
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::SetWorldPanY (float panYNorm)
{
    m_worldPanY = std::clamp (panYNorm, -1.0f, 0.0f) * s_kWorldPanYSpanMm;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::SetCameraPanY
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::SetCameraPanY (float panYNorm)
{
    m_camPanY = std::clamp (panYNorm, -1.0f, 1.0f) * s_kCamPanYSpanMm;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::SetLeds
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::SetLeds (bool online, bool error)
{
    m_ledOnline = online;
    m_ledError  = error;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::GetLampIntensity
//
//  The two print quality lamps encode the quality as the real panel does:
//  the left lamp alone is draft, the right alone standard, and both near
//  letter quality.
//
////////////////////////////////////////////////////////////////////////////////

float Printer3DScene::GetLampIntensity (PrinterLampRole role) const
{
    constexpr float  kStandardFrom = 1.0f / 3.0f;
    constexpr float  kLetterFrom   = 2.0f / 3.0f;



    bool   isDraft    = m_ledQuality01 < kStandardFrom;
    bool   isLetter   = m_ledQuality01 >= kLetterFrom;
    bool   lit        = false;



    switch (role)
    {
        case PrinterLampRole::Power:     lit = true;                   break;
        case PrinterLampRole::Select:    lit = m_ledOnline;            break;
        case PrinterLampRole::Error:     lit = m_ledError;             break;
        case PrinterLampRole::Quality0:  lit = isDraft || isLetter;    break;
        case PrinterLampRole::Quality1:  lit = !isDraft;               break;
    }

    return lit ? 1.0f : 0.0f;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::AppendBox
//
//  An axis-aligned box as twelve lit triangles, with one normal per face
//  so the edges stay crisp.
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::AppendBox (
    std::vector<Vertex> & out,
    const float           lo[3],
    const float           hi[3],
    const float           rgb[3])
{
    // Each face: the axis it faces along, which way, and its four corners as
    // indices into the eight box corners (bit 0 x, bit 1 y, bit 2 z).
    static constexpr int  s_kFaces[6][6] =
    {
        { 0, -1, 0, 4, 6, 2 },
        { 0,  1, 1, 3, 7, 5 },
        { 1, -1, 0, 1, 5, 4 },
        { 1,  1, 2, 6, 7, 3 },
        { 2, -1, 0, 2, 3, 1 },
        { 2,  1, 4, 5, 7, 6 },
    };



    for (const int * face : s_kFaces)
    {
        Vertex  corner[4];

        for (int i = 0; i < 4; i++)
        {
            int  c = face[2 + i];

            corner[i].x = (c & 1) ? hi[0] : lo[0];
            corner[i].y = (c & 2) ? hi[1] : lo[1];
            corner[i].z = (c & 4) ? hi[2] : lo[2];
            corner[i].r = rgb[0];
            corner[i].g = rgb[1];
            corner[i].b = rgb[2];
            corner[i].a = 1.0f;

            corner[i].nx = (face[0] == 0) ? (float) face[1] : 0.0f;
            corner[i].ny = (face[0] == 1) ? (float) face[1] : 0.0f;
            corner[i].nz = (face[0] == 2) ? (float) face[1] : 0.0f;
        }

        out.push_back (corner[0]);
        out.push_back (corner[1]);
        out.push_back (corner[2]);

        out.push_back (corner[0]);
        out.push_back (corner[2]);
        out.push_back (corner[3]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::BuildPaper
//
//  The sheet across the paper marker's width. The content canvas's width is
//  the paper's, so its height in millimeters follows from its aspect, and
//  SetPaperFeed01 is the fraction of that height that has fed past the
//  print line.
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::BuildPaper()
{
    constexpr float  kDefaultAspect = 1584.0f / 1368.0f;   // a letter page on the default canvas
    constexpr float  kUnderMm       = 30.0f;               // down the platen's front, below the print line
    constexpr float  kBlankU        = 0.005f;              // inside the tractor strip: always paper white



    const PrinterLine  & paper  = m_model.GetPaperLine();
    float                width  = paper.maxX - paper.minX;
    float                aspect = (m_contentWidth > 0) ? (float) m_contentHeight / (float) m_contentWidth
                                                       : kDefaultAspect;
    float                length = width * aspect;



    PrinterPaperPath::Build (m_paperLayout, paper.minX, paper.maxX, kUnderMm,
                             length * m_paperFeed01, length, kBlankU, m_paper);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::BuildHead
//
//  The carriage on its two rails under the platen, the print head standing
//  on it in front of the platen, and the ribbon guide at its nose with the
//  ribbon across the print line. All of it sits in the open space in
//  front of the platen.
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::BuildHead()
{
    constexpr float  kHeadRgb[3]   = { 0.050f, 0.050f, 0.055f };
    constexpr float  kGuideRgb[3]  = { 0.120f, 0.120f, 0.130f };
    constexpr float  kSledRgb[3]   = { 0.300f, 0.300f, 0.310f };
    constexpr float  kFinRgb[3]    = { 0.420f, 0.420f, 0.430f };
    constexpr float  kRibbonRgb[3] = { 0.020f, 0.020f, 0.025f };



    const PrinterLine    & line   = m_model.GetHeadLine();
    const PrinterPlaten  & platen = m_model.GetPlaten();
    float                  x      = line.minX + m_head01 * (line.maxX - line.minX);
    float                  y      = platen.y - platen.radius;   // the print line
    float                  z      = platen.z;



    m_head.clear();

    // Each part as x half-width, then y and z extents from the print line.
    {
        struct Part { float halfW, y0, y1, z0, z1; const float * rgb; };

        const Part  parts[] =
        {
            { 24.0f, -40.0f, 14.0f, -30.0f, -24.0f, kSledRgb   },   // the sled across both rails
            { 10.0f, -27.0f, -10.0f, -24.0f, -15.0f, kSledRgb  },   // its column up to the head
            { 13.0f, -27.0f, -5.0f, -15.0f, 16.0f, kHeadRgb    },   // the head
            { 13.0f, -25.0f, -9.0f, 16.0f, 18.5f, kFinRgb      },   // its heat sink
            { 12.0f, -5.0f, -1.5f, -6.0f, 6.0f, kGuideRgb      },   // the ribbon guide at the nose
            { 30.0f, -1.4f, -1.0f, -3.0f, 3.0f, kRibbonRgb     },   // the ribbon across the print line
        };

        for (const Part & part : parts)
        {
            float  lo[3] = { x - part.halfW, y + part.y0, z + part.z0 };
            float  hi[3] = { x + part.halfW, y + part.y1, z + part.z1 };

            AppendBox (m_head, lo, hi, part.rgb);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::BuildLamps
//
//  Each lamp's lens tinted by its role and state. A lit lens is drawn at
//  full color and unlit by the room, since it is the light; a dark one is a
//  dim lens that takes the room's light like the panel around it. Lit lamps
//  also get the desk scene's glow bands, laid flat on the lens: these lamps
//  face up.
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::BuildLamps()
{
    constexpr float  kGreenRgb[3] = { 0.400f, 1.000f, 0.520f };
    constexpr float  kRedRgb[3]   = { 1.000f, 0.260f, 0.180f };
    constexpr float  kOffDim      = 0.22f;
    constexpr float  kTwoPi       = 2.0f * std::numbers::pi_v<float>;
    constexpr int    kBandCount   = (int) std::size (SceneLighting::kGlowProfile);



    const std::vector<Vertex> & base = m_model.GetLampVerts();



    m_lamps = base;
    m_glow.clear();

    for (const PrinterLampAnchor & lamp : m_model.GetLamps())
    {
        const float  * rgb       = (lamp.role == PrinterLampRole::Error) ? kRedRgb : kGreenRgb;
        float          intensity = GetLampIntensity (lamp.role);
        bool           lit       = intensity > 0.0f;

        for (size_t i = lamp.firstVertex; i < lamp.firstVertex + lamp.vertexCount; i++)
        {
            Vertex &  v = m_lamps[i];

            v.r = rgb[0] * (lit ? 1.0f : kOffDim);
            v.g = rgb[1] * (lit ? 1.0f : kOffDim);
            v.b = rgb[2] * (lit ? 1.0f : kOffDim);

            if (lit)
            {
                v.nx = 0.0f;
                v.ny = 0.0f;
                v.nz = 0.0f;
            }
        }

        if (!lit)
        {
            continue;
        }

        auto  vertexAt = [&] (const SceneLighting::GlowBand & band, float angle) -> Vertex
        {
            Vertex  v;

            v.x = lamp.center[0] + lamp.radiusX * band.radiusScale * std::cos (angle);
            v.y = lamp.center[1] + lamp.radiusY * band.radiusScale * std::sin (angle);
            v.z = lamp.topZ + SceneLighting::kGlowLiftMm;
            v.r = (rgb[0] + (1.0f - rgb[0]) * band.whiteMix) * band.alpha * intensity;
            v.g = (rgb[1] + (1.0f - rgb[1]) * band.whiteMix) * band.alpha * intensity;
            v.b = (rgb[2] + (1.0f - rgb[2]) * band.whiteMix) * band.alpha * intensity;
            v.a = band.alpha * intensity;

            return v;
        };

        for (int i = 0; i < SceneLighting::kGlowSegments; i++)
        {
            float  a0 = kTwoPi * (float) i       / (float) SceneLighting::kGlowSegments;
            float  a1 = kTwoPi * (float) (i + 1) / (float) SceneLighting::kGlowSegments;

            m_glow.push_back (vertexAt (SceneLighting::kGlowProfile[0], 0.0f));
            m_glow.push_back (vertexAt (SceneLighting::kGlowProfile[1], a0));
            m_glow.push_back (vertexAt (SceneLighting::kGlowProfile[1], a1));

            for (int band = 1; band < kBandCount - 1; band++)
            {
                const SceneLighting::GlowBand &  inner = SceneLighting::kGlowProfile[band];
                const SceneLighting::GlowBand &  outer = SceneLighting::kGlowProfile[band + 1];

                m_glow.push_back (vertexAt (inner, a0));
                m_glow.push_back (vertexAt (outer, a0));
                m_glow.push_back (vertexAt (outer, a1));

                m_glow.push_back (vertexAt (inner, a0));
                m_glow.push_back (vertexAt (outer, a1));
                m_glow.push_back (vertexAt (inner, a1));
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::BuildBackdrop
//
//  A full-target quad in clip space, drawn with an identity matrix and
//  cropped to the paper rect by the scissor: the scene paints the
//  background because the panel does not fill this rect.
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::BuildBackdrop()
{
    constexpr float  kCorners[6][2] = { { -1, 1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { 1, -1 }, { -1, -1 } };
    constexpr float  kByte          = 255.0f;



    float  a = (float) ((m_backdropArgb >> 24) & 0xFF) / kByte;
    float  r = (float) ((m_backdropArgb >> 16) & 0xFF) / kByte * a;
    float  g = (float) ((m_backdropArgb >>  8) & 0xFF) / kByte * a;
    float  b = (float) ((m_backdropArgb      ) & 0xFF) / kByte * a;



    m_backdrop.clear();

    for (const float * c : kCorners)
    {
        Vertex  v;

        v.x = c[0];
        v.y = c[1];
        v.r = r;
        v.g = g;
        v.b = b;
        v.a = a;

        m_backdrop.push_back (v);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::BuildWorld
//
//  Model space to world: model X stays X, model Z (up) becomes world Y, and
//  model Y (back) becomes world -Z, as the desk scene places its devices.
//  World pan moves the whole printer and its paper down together.
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::BuildWorld (float out[16]) const
{
    memset (out, 0, 16 * sizeof (float));

    out[0]  = 1.0f;
    out[6]  = -1.0f;
    out[9]  = 1.0f;
    out[13] = m_worldPanY;
    out[15] = 1.0f;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::TryGetTargetSize
//
//  The size of the bound render target. The scene draws over the whole of it
//  with the paper rect folded into the projection, because the occlusion pass
//  reads its buffer by target pixel.
//
////////////////////////////////////////////////////////////////////////////////

bool Printer3DScene::TryGetTargetSize (int & outWidth, int & outHeight) const
{
    HRESULT                          hr       = S_OK;
    ComPtr<ID3D11RenderTargetView>   rtv;
    ComPtr<ID3D11Resource>           resource;
    ComPtr<ID3D11Texture2D>          texture;
    D3D11_TEXTURE2D_DESC             desc     = {};
    bool                             found    = false;



    CBRA (m_context);

    m_context->OMGetRenderTargets (1, rtv.GetAddressOf(), nullptr);
    CBR (rtv);

    rtv->GetResource (resource.GetAddressOf());

    hr = resource.As (&texture);
    CHR (hr);

    texture->GetDesc (&desc);

    outWidth  = (int) desc.Width;
    outHeight = (int) desc.Height;
    found     = true;

Error:
    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::BuildFrame
//
//  The frame's matrices. Zoom narrows the field of view about a fixed eye,
//  so the paper grows in place instead of the near plane cutting into the
//  printer. A viewport narrower than square widens the field of view by the
//  shortfall, so the printer's width stays in view at any window size;
//  wider viewports use the authored framing.
//
//  The projection then maps the view into the paper rect's part of the
//  target, and the viewport is the whole target. The occlusion pass reads
//  its buffer by target pixel and rebuilds positions with the projection's
//  inverse, so both have to match.
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::BuildFrame (const RECT & targetPx, int targetW, int targetH, Frame & frame) const
{
    constexpr float  kFovY      = 34.0f * std::numbers::pi_v<float> / 180.0f;
    constexpr float  kFitAspect = 1.0f;
    constexpr float  kNearMm    = 10.0f;
    constexpr float  kFarMm     = 5000.0f;



    float   w          = (float) (targetPx.right - targetPx.left);
    float   h          = (float) (targetPx.bottom - targetPx.top);
    float   aspect     = w / h;
    float   fovY       = kFovY / m_zoom;
    float   eye[3]     = { s_kEye[0] + m_panX, s_kEye[1] + m_camPanY, s_kEye[2] };
    float   at[3]      = { s_kAt[0]  + m_panX, s_kAt[1]  + m_camPanY, s_kAt[2]  };
    float   view[16]   = {};
    float   lens[16]   = {};
    float   toRect[16] = {};



    if (aspect < kFitAspect)
    {
        fovY = 2.0f * std::atan (std::tan (fovY * 0.5f) * (kFitAspect / aspect));
    }

    SceneCamera::LookAtRH         (eye, at, view);
    SceneCamera::PerspectiveFovRH (fovY, aspect, kNearMm, kFarMm, lens);

    // Clip x and y scaled and offset into the rect: x' = x * sx + w * ox.
    toRect[0]  = w / (float) targetW;
    toRect[5]  = h / (float) targetH;
    toRect[10] = 1.0f;
    toRect[12] = (2.0f * (float) targetPx.left + w) / (float) targetW - 1.0f;
    toRect[13] = 1.0f - (2.0f * (float) targetPx.top + h) / (float) targetH;
    toRect[15] = 1.0f;

    SceneCamera::Mul44 (lens, toRect, frame.proj);

    BuildWorld         (frame.world);
    SceneCamera::Mul44 (view, frame.proj, frame.viewProj);
    SceneCamera::Mul44 (frame.world, frame.viewProj, frame.mvp);

    frame.viewport          = {};
    frame.viewport.Width    = (float) targetW;
    frame.viewport.Height   = (float) targetH;
    frame.viewport.MaxDepth = 1.0f;
    frame.targetW           = targetW;
    frame.targetH           = targetH;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::MakeLighting
//
//  The desk scene's room, in the printer's model space, with the shadow
//  lookups when the maps are ready.
//
////////////////////////////////////////////////////////////////////////////////

Dxui3DRenderer::Lighting Printer3DScene::MakeLighting (const Frame & frame) const
{
    Dxui3DRenderer::Lighting  lighting = SceneLighting::MakeRoomLighting (frame.world);



    if (m_shadowsReady)
    {
        for (int k = 0; k < SceneLighting::kRoomLightCount; k++)
        {
            SceneCamera::Mul44 (frame.world, m_lightVp[k], lighting.shadowMatrix[k]);
        }

        lighting.shadowTexel    = 1.0f / (float) s_kShadowTexels;
        lighting.shadowBias     = s_kShadowBias;
        lighting.shadowStrength = s_kShadowStrength;
    }

    return lighting;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::DrawCasters
//
//  Everything solid: the body, the head, and the paper. The depth-only
//  passes draw these with the pass's matrix; the color pass draws the
//  paper with its content texture.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Printer3DScene::DrawCasters (const float mvp[16], const D3D11_VIEWPORT & viewport, bool paperTextured)
{
    HRESULT  hr = S_OK;



    hr = m_renderer.DrawStatic (m_opaqueMesh,
                                m_model.GetOpaqueVerts().data(),
                                m_model.GetOpaqueVerts().size(),
                                m_geometryRev, mvp, false, viewport, true);
    CHRA (hr);

    hr = m_renderer.DrawTriangles (m_head.data(), m_head.size(), mvp, false, viewport, true);
    CHRA (hr);

    if (!m_paper.empty())
    {
        hr = m_renderer.DrawTriangles (m_paper.data(), m_paper.size(), mvp, paperTextured, viewport, true);
        CHRA (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::RenderShadowMaps
//
//  One map per ceiling fixture, over a sphere around the printer and the
//  paper above it. Redrawn every frame, since the head and the paper move.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Printer3DScene::RenderShadowMaps (const Frame & frame)
{
    constexpr float  kPaperRiseMm = 220.0f;   // the paper above the printer



    HRESULT  hr        = S_OK;
    float    lo[3]     = {};
    float    hi[3]     = {};
    float    center[3] = {};
    float    radius    = 0.0f;
    bool     made      = false;



    m_shadowsReady = false;

    m_model.GetBoundsMin (lo);
    m_model.GetBoundsMax (hi);

    // The model's box in world space, with the paper's rise on top.
    center[0] = (lo[0] + hi[0]) * 0.5f;
    center[1] = (lo[2] + hi[2] + kPaperRiseMm) * 0.5f + m_worldPanY;
    center[2] = -(lo[1] + hi[1]) * 0.5f;
    radius    = 0.5f * std::sqrt ((hi[0] - lo[0]) * (hi[0] - lo[0]) +
                                  (hi[1] - lo[1]) * (hi[1] - lo[1]) +
                                  (hi[2] - lo[2] + kPaperRiseMm) * (hi[2] - lo[2] + kPaperRiseMm));

    for (int k = 0; k < SceneLighting::kRoomLightCount; k++)
    {
        float  mvp[16] = {};

        made = SceneLighting::TryMakeLightViewProj (k, center, radius, m_lightVp[k]);
        CBRA (made);

        hr = m_renderer.BeginShadowPass (k, s_kShadowTexels);
        CHRA (hr);

        SceneCamera::Mul44 (frame.world, m_lightVp[k], mvp);

        hr = DrawCasters (mvp, frame.viewport, false);
        m_renderer.EndShadowPass();
        CHRA (hr);
    }

    m_shadowsReady = true;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::RenderOcclusion
//
//  The screen-space occlusion, from the camera's view of the same solids,
//  so the well under the cover and the gaps around the platen darken.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Printer3DScene::RenderOcclusion (const Frame & frame)
{
    HRESULT  hr          = S_OK;
    HRESULT  hrEnd       = S_OK;
    float    invProj[16] = {};
    bool     inverted    = false;



    inverted = SceneCamera::Inverse44 (frame.proj, invProj);
    CBRA (inverted);

    hr = m_renderer.BeginOcclusionPass (frame.targetW, frame.targetH);
    CHRA (hr);

    hr    = DrawCasters (frame.mvp, frame.viewport, false);
    hrEnd = m_renderer.EndOcclusionPass (frame.proj, invProj);
    CHRA (hr);
    CHRA (hrEnd);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::DrawScene
//
//  The color pass, multisampled. The backdrop and the contact shadow first,
//  with no depth; then the solids, depth-tested; then the lamp glows and the
//  clear plastic, tested but writing no depth, so the mechanism and the
//  paper read through the cover and nothing behind a glow is cut away.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Printer3DScene::DrawScene (const Frame & frame)
{
    constexpr float  kShadowSideMm  = 14.0f;
    constexpr float  kShadowDepthMm = 40.0f;



    HRESULT  hr           = S_OK;
    HRESULT  hrEnd        = S_OK;
    float    identity[16] = {};
    float    lo[3]        = {};
    float    footLo[2]    = {};
    float    footHi[2]    = {};
    bool     begun        = false;



    SceneCamera::Identity44 (identity);

    m_model.GetBoundsMin    (lo);
    m_model.GetFootprintMin (footLo);
    m_model.GetFootprintMax (footHi);

    SceneLighting::BuildContactShadow (footLo, footHi, lo[2], kShadowSideMm, kShadowDepthMm, m_contactShadow);

    hr = m_renderer.BeginMultisampledScene();
    CHRA (hr);

    begun = true;

    hr = m_renderer.BeginDepthPass();
    CHRA (hr);

    m_renderer.SetLighting (MakeLighting (frame));

    hr = m_renderer.DrawTriangles (m_backdrop.data(), m_backdrop.size(), identity, false, frame.viewport);
    CHRA (hr);

    hr = m_renderer.DrawTriangles (m_contactShadow.data(), m_contactShadow.size(), frame.mvp, false, frame.viewport);
    CHRA (hr);

    m_renderer.SetOcclusionEnabled (true);

    hr = DrawCasters (frame.mvp, frame.viewport, true);
    CHRA (hr);

    hr = m_renderer.DrawTriangles (m_lamps.data(), m_lamps.size(), frame.mvp, false, frame.viewport, true);
    CHRA (hr);

    if (!m_glow.empty())
    {
        hr = m_renderer.DrawTriangles (m_glow.data(), m_glow.size(), frame.mvp, false, frame.viewport, true, false);
        CHRA (hr);
    }

    hr = m_renderer.DrawStatic (m_clearMesh, m_clear.data(), m_clear.size(), m_geometryRev,
                                frame.mvp, false, frame.viewport, true, false);
    CHRA (hr);

Error:
    m_renderer.SetOcclusionEnabled (false);

    if (begun)
    {
        hrEnd = m_renderer.EndMultisampledScene();

        if (SUCCEEDED (hr))
        {
            hr = hrEnd;
        }
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::Render
//
//  Shadow maps first and outside the scissor, since they fill separate
//  targets. Then, cropped to the paper rect, the occlusion and the color
//  pass. Per-frame geometry is rebuilt into reused vectors, so the paper
//  follows live print content with no invalidation bookkeeping.
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::Render (const RECT & targetPx)
{
    HRESULT  hr          = S_OK;
    Frame    frame;
    int      targetW     = 0;
    int      targetH     = 0;
    bool     hasTarget   = false;
    bool     isReady     = m_renderer.IsInitialized() && m_hasModel;
    bool     hasArea     = targetPx.right > targetPx.left && targetPx.bottom > targetPx.top;



    BAIL_OUT_IF (!isReady || !hasArea, S_OK);

    hasTarget = TryGetTargetSize (targetW, targetH);
    CBR (hasTarget);

    BuildFrame    (targetPx, targetW, targetH, frame);
    BuildPaper();
    BuildHead();
    BuildLamps();
    BuildBackdrop();

    hr = RenderShadowMaps (frame);
    CHR (hr);

    m_renderer.SetScissor (&targetPx);

    hr = RenderOcclusion (frame);
    CHR (hr);

    hr = DrawScene (frame);
    CHR (hr);

Error:
    m_renderer.SetScissor (nullptr);
    return;
}





