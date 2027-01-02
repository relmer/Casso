#include "Pch.h"

#include "Printer3DScene.h"

#include "Render/SceneCamera.h"
#include "Ui/Scene/SceneLighting.h"
#include "Ui/Scene/SceneOrbit.h"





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

// The orbit's elevation range: from just above the desk to nearly overhead,
// short of straight down, where the view's up direction is undefined.
static constexpr float   s_kMinElevRad = 0.05f;
static constexpr float   s_kMaxElevRad = 1.45f;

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
//  Printer3DScene::ReleaseDevice
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::ReleaseDevice()
{
    m_renderer.Shutdown();

    m_context       = nullptr;
    m_shadowsReady  = false;
    m_contentWidth  = 0;
    m_contentHeight = 0;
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
    m_panX = panXNorm * GetPanXSpanMm();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::GetPanXSpanMm
//
//  Half the paper's width.
//
////////////////////////////////////////////////////////////////////////////////

float Printer3DScene::GetPanXSpanMm() const
{
    const PrinterLine  & paper = m_model.GetPaperLine();



    return (paper.maxX - paper.minX) * 0.5f;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::GetCamPanYSpanMm
//
////////////////////////////////////////////////////////////////////////////////

float Printer3DScene::GetCamPanYSpanMm()
{
    return s_kCamPanYSpanMm;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::GetViewHeightMm
//
//  The height the view covers at the camera target's distance, for the
//  current zoom and orbit.
//
////////////////////////////////////////////////////////////////////////////////

float Printer3DScene::GetViewHeightMm (float aspect) const
{
    float  dx   = s_kEye[0] - s_kAt[0];
    float  dy   = s_kEye[1] - s_kAt[1];
    float  dz   = s_kEye[2] - s_kAt[2];
    float  dist = std::sqrt (dx * dx + dy * dy + dz * dz);



    return 2.0f * dist * std::tan (GetFovY (aspect) * 0.5f);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::GetPanExtentsMm
//
//  The box's corners measured along the view's right and up at the current
//  orbit. Model Z is world Y and model Y is world -Z (see BuildWorld).
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::GetPanExtentsMm (float & xLo, float & xHi, float & yLo, float & yHi, float & yPerPan) const
{
    float  lo[3]       = {};
    float  hi[3]       = {};
    float  orbitEye[3] = {};
    float  dx          = 0.0f;
    float  dy          = 0.0f;
    float  dz          = 0.0f;
    float  yaw         = 0.0f;
    float  elev        = 0.0f;
    float  right[3]    = {};
    float  up[3]       = {};



    m_model.GetBoundsMin (lo);
    m_model.GetBoundsMax (hi);

    SceneOrbit::GetOrbitEye (s_kEye, s_kAt, m_orbitYaw, m_orbitPitch, s_kMinElevRad, s_kMaxElevRad, orbitEye);

    dx   = orbitEye[0] - s_kAt[0];
    dy   = orbitEye[1] - s_kAt[1];
    dz   = orbitEye[2] - s_kAt[2];
    yaw  = std::atan2 (dx, dz);
    elev = std::atan2 (dy, std::hypot (dx, dz));

    right[0] = std::cos (yaw);
    right[2] = -std::sin (yaw);

    // Up is the eye's direction tipped a quarter turn further over the top.
    up[0] = -std::sin (elev) * std::sin (yaw);
    up[1] = std::cos (elev);
    up[2] = -std::sin (elev) * std::cos (yaw);

    xLo = (std::numeric_limits<float>::max)();
    yLo = (std::numeric_limits<float>::max)();
    xHi = std::numeric_limits<float>::lowest();
    yHi = std::numeric_limits<float>::lowest();

    for (int i = 0; i < 8; i++)
    {
        float  x = ((i & 1) ? hi[0] : lo[0]) - s_kAt[0];
        float  y = ((i & 4) ? hi[2] : lo[2]) - s_kAt[1];
        float  z = -((i & 2) ? hi[1] : lo[1]) - s_kAt[2];
        float  r = x * right[0] + z * right[2];
        float  u = x * up[0] + y * up[1] + z * up[2];

        xLo = (std::min) (xLo, r);
        xHi = (std::max) (xHi, r);
        yLo = (std::min) (yLo, u);
        yHi = (std::max) (yHi, u);
    }

    yPerPan = up[1];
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
    m_camPanY = panYNorm * s_kCamPanYSpanMm;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::SetOrbit
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::SetOrbit (float yawRad, float pitchRad)
{
    m_orbitYaw   = yawRad;
    m_orbitPitch = pitchRad;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::GetPitchRange
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::GetPitchRange (float & loRad, float & hiRad)
{
    float  baseElev = std::atan2 (s_kEye[1] - s_kAt[1],
                                  std::hypot (s_kEye[0] - s_kAt[0], s_kEye[2] - s_kAt[2]));



    loRad = s_kMinElevRad - baseElev;
    hiRad = s_kMaxElevRad - baseElev;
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
    bool   isDraft    = m_quality == PrintQuality::Draft;
    bool   isLetter   = m_quality == PrintQuality::NearLetter;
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
//  The model's head and ribbon parts, moved along X from their home in the
//  middle of the head line to the head's column.
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::BuildHead()
{
    const PrinterLine  & line   = m_model.GetHeadLine();
    float                home   = (line.minX + line.maxX) * 0.5f;
    float                x      = line.minX + m_head01 * (line.maxX - line.minX);
    float                offset = x - home;



    m_head = m_model.GetHeadVerts();

    for (Vertex & v : m_head)
    {
        v.x += offset;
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
//  The frame's matrices, from the field of view GetFovY returns.
//
//  The projection then maps the view into the paper rect's part of the
//  target, and the viewport is the whole target. The occlusion pass reads
//  its buffer by target pixel and rebuilds positions with the projection's
//  inverse, so both have to match.
//
////////////////////////////////////////////////////////////////////////////////

float Printer3DScene::GetFovY (float aspect) const
{
    constexpr float  kFovY      = 34.0f * std::numbers::pi_v<float> / 180.0f;
    constexpr float  kFitAspect = 1.0f;
    constexpr float  kFitLimit  = 0.96f;



    float   fovY      = kFovY / m_zoom;
    float   fitTan    = std::tan (kFovY * 0.5f);
    float   fitEye[3] = {};
    float   lo[3]     = {};
    float   hi[3]     = {};
    float   boxMin[3] = {};
    float   boxMax[3] = {};



    if (aspect < kFitAspect)
    {
        fovY    = 2.0f * std::atan (std::tan (fovY * 0.5f) * (kFitAspect / aspect));
        fitTan *= kFitAspect / aspect;
    }

    // The printer's box in world space: model Z is world Y and model Y is
    // world -Z (see BuildWorld).
    m_model.GetBoundsMin (lo);
    m_model.GetBoundsMax (hi);

    boxMin[0] = lo[0];  boxMin[1] = lo[2];  boxMin[2] = -hi[1];
    boxMax[0] = hi[0];  boxMax[1] = hi[2];  boxMax[2] = -lo[1];

    SceneOrbit::GetOrbitEye (s_kEye, s_kAt, m_orbitYaw, m_orbitPitch, s_kMinElevRad, s_kMaxElevRad, fitEye);

    return 2.0f * std::atan (std::tan (fovY * 0.5f)
                             * SceneOrbit::GetFitScale (fitEye, s_kAt, boxMin, boxMax, fitTan, aspect, kFitLimit));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::BuildFrame
//
//  The frame's matrices, from the field of view GetFovY returns.
//
//  The projection then maps the view into the paper rect's part of the
//  target, and the viewport is the whole target. The occlusion pass reads
//  its buffer by target pixel and rebuilds positions with the projection's
//  inverse, so both have to match.
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::BuildFrame (const RECT & targetPx, int targetW, int targetH, Frame & frame) const
{
    constexpr float  kNearMm    = 10.0f;
    constexpr float  kFarMm     = 5000.0f;



    float   w          = (float) (targetPx.right - targetPx.left);
    float   h          = (float) (targetPx.bottom - targetPx.top);
    float   aspect     = w / h;
    float   fovY       = GetFovY (aspect);
    float   eye[3]     = {};
    float   at[3]      = {};
    float   view[16]   = {};
    float   lens[16]   = {};
    float   toRect[16] = {};



    BuildEye (eye, at, frame);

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
//  Printer3DScene::BuildEye
//
//  The eye orbited about the authored target, then both slid by the pans:
//  sideways along the view's right, so a pan moves across the screen at
//  any yaw, and vertically in world space. The eye's direction goes in the
//  frame for the lighting's sheen.
//
////////////////////////////////////////////////////////////////////////////////

void Printer3DScene::BuildEye (float eye[3], float at[3], Frame & frame) const
{
    float  orbitEye[3] = {};
    float  dx          = 0.0f;
    float  dy          = 0.0f;
    float  dz          = 0.0f;
    float  baseElev    = std::atan2 (s_kEye[1] - s_kAt[1],
                                     std::hypot (s_kEye[0] - s_kAt[0], s_kEye[2] - s_kAt[2]));
    float  rightX      = 0.0f;
    float  rightZ      = 0.0f;



    SceneOrbit::GetOrbitEye (s_kEye, s_kAt, m_orbitYaw, m_orbitPitch, s_kMinElevRad, s_kMaxElevRad, orbitEye);

    dx = orbitEye[0] - s_kAt[0];
    dy = orbitEye[1] - s_kAt[1];
    dz = orbitEye[2] - s_kAt[2];

    frame.eyeYawRad    = std::atan2 (dx, dz);
    frame.eyeElevShift = std::atan2 (dy, std::hypot (dx, dz)) - baseElev;

    rightX = std::cos (frame.eyeYawRad);
    rightZ = -std::sin (frame.eyeYawRad);

    eye[0] = orbitEye[0] + rightX * m_panX;
    eye[1] = orbitEye[1] + m_camPanY;
    eye[2] = orbitEye[2] + rightZ * m_panX;

    at[0]  = s_kAt[0] + rightX * m_panX;
    at[1]  = s_kAt[1] + m_camPanY;
    at[2]  = s_kAt[2] + rightZ * m_panX;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene::MakeLighting
//
//  The desk scene's room, in the printer's model space, with the shadow
//  lookups when the maps are ready. The sheen's eye direction is turned by
//  the orbit, so a highlight stays where it is in the camera's view. Model X is world
//  X, model Y is world -Z and model Z is world Y.
//
////////////////////////////////////////////////////////////////////////////////

Dxui3DRenderer::Lighting Printer3DScene::MakeLighting (const Frame & frame) const
{
    Dxui3DRenderer::Lighting  lighting = SceneLighting::MakeRoomLighting (frame.world);
    float                     elev     = std::atan2 (lighting.eye[2], std::hypot (lighting.eye[0], lighting.eye[1]))
                                         + frame.eyeElevShift;



    lighting.eye[0] =  std::sin (frame.eyeYawRad) * std::cos (elev);
    lighting.eye[1] = -std::cos (frame.eyeYawRad) * std::cos (elev);
    lighting.eye[2] =  std::sin (elev);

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
    hrEnd = m_renderer.EndOcclusionPass (frame.viewport, frame.proj, invProj);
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





