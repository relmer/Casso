#pragma once

#include "Pch.h"

#include "Devices/Printer/PrinterTypes.h"
#include "Ui/PrinterPaperPath.h"
#include "Ui/PrinterSceneModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Printer3DScene
//
//  The printer window's 3D presentation: the ImageWriter II model, lit by
//  the same room as the desk scene, with the fanfold content texture on a
//  sheet that comes up the platen's front under the print head, over the
//  platen, out behind the clear cover, and curls away above the rear
//  housing. The head rides along the print line as ink is laid down, and
//  the front-panel lamps light by their meaning on the real machine.
//
//  Drawn through the scoped Dxui3DRenderer from the panel window's
//  before-present hook, so the scene composites under the Dxui panel chrome.
//  The printed CONTENT stays the flat 2D canvas the testable pipeline
//  produced; this class only presents it.
//
////////////////////////////////////////////////////////////////////////////////

class Printer3DScene
{
public:
    Printer3DScene  () = default;
    ~Printer3DScene () = default;

    // Non-owning device/context -- pass the panel window's (its swap chain
    // lives on that device, not the emulator renderer's).
    HRESULT  Initialize (ID3D11Device * device, ID3D11DeviceContext * context);

    //  Releases everything made from the device, but not the model. Call
    //  Initialize with the new device next, and SetContent for the paper.
    void     ReleaseDevice ();

    bool     IsInitialized () const { return m_renderer.IsInitialized(); }

    // Install the printer's baked model. Fails when the model is missing a
    // part the scene is placed against; the scene then has no model and
    // draws nothing, and the caller displays the flat paper view instead.
    HRESULT  SetModel (std::span<const uint8_t> meshBlob);

    bool     HasModel () const { return m_hasModel; }

    // Upload the composed fanfold canvas (premultiplied BGRA). Call when the
    // content changes; the paper mesh samples it every frame.
    HRESULT  SetContent (const uint32_t * bgra, int width, int height);

    // Paced head position across the printable width, 0..1.
    void     SetHeadColumn01 (float x01);

    // Front-panel lamp inputs: `online` lights Select and `error` lights the
    // red Error lamp. Power is lit while the printer is drawn, and the
    // two print quality lamps follow the selected quality.
    void     SetLeds (bool online, bool error);

    // The quality shown by the two print quality lamps.
    void     SetPrintQuality (PrintQuality quality) { m_quality = quality; }

    // Preview magnification, 1 = fit (default). The camera narrows its field
    // of view by this factor, so 2 shows the paper at twice the size without
    // moving the eye or rebuilding any geometry. Clamped to a sane range.
    void     SetZoom (float zoom);

    // Horizontal pan, normalized: 0 = centered, +/-1 = a paper edge centered in
    // the view. Slides the camera sideways without moving the eye in. The
    // caller bounds it.
    void     SetPanX (float panXNorm);

    // Whole-world vertical pan, normalized: 0 = resting frame, -1 = the hard
    // stop. Moves the ENTIRE printer + paper (not the backdrop) down, so
    // panning past the paper's scroll limit nudges the machine itself rather
    // than hitting a wall. Clamped, so it can never leave view.
    void     SetWorldPanY (float panYNorm);

    // Camera vertical framing, in units of GetCamPanYSpanMm: 0 = default eye,
    // positive = up. Slides the eye and look-at together, the vertical
    // partner of SetPanX. The caller bounds it.
    void     SetCameraPanY (float panYNorm);

    // What a full pan covers, in mm, and the view's height in mm at the
    // camera's target, so a drag can move the printer by the pointer's
    // travel.
    float         GetPanXSpanMm    () const;
    static float  GetCamPanYSpanMm ();
    float         GetViewHeightMm  (float aspect) const;

    // The printer's span about the camera's resting target, in mm on
    // screen at the current orbit: across it, and up it. The camera looks
    // down, so a vertical pan of 1 mm moves the view yPerPan mm up the
    // screen.
    void          GetPanExtentsMm  (float & xLo, float & xHi, float & yLo, float & yHi, float & yPerPan) const;

    // The camera's orbit about the printer: yaw swings the eye around it and
    // pitch raises or lowers it, both in radians, 0 = the authored view. The
    // eye's elevation is clamped between just above the desk and nearly
    // overhead.
    void     SetOrbit (float yawRad, float pitchRad);

    // The orbit pitch range within the eye's elevation bounds, so a pitch
    // pinned at a limit turns back at once.
    static void  GetPitchRange (float & loRad, float & hiRad);

    // The flat color the scene fills behind the printer, packed ARGB.
    void     SetBackdropColor (uint32_t argb) { m_backdropArgb = argb; }

    // How much paper has fed PAST the head, as a fraction of the content
    // canvas (0 = fresh sheet, its leading edge at the print line; 1 = the
    // whole canvas has risen out of the printer).
    void     SetPaperFeed01 (float feed01);

    // Draw the scene into the currently bound render target, restricted to
    // `targetPx` (window pixel coordinates). Call from the window's
    // before-present hook.
    void     Render (const RECT & targetPx);

private:
    using Vertex = Dxui3DRenderer::Vertex;

    struct Frame
    {
        D3D11_VIEWPORT  viewport     = {};
        float           world[16]    = {};
        float           proj[16]     = {};
        float           viewProj[16] = {};
        float           mvp[16]      = {};
        int             targetW      = 0;
        int             targetH      = 0;
        float           eyeYawRad    = 0.0f;   // the eye's direction around the printer
        float           eyeElevShift = 0.0f;   // the eye's elevation above the authored one
    };

    bool   TryGetTargetSize (int & outWidth, int & outHeight) const;
    void   BuildFrame       (const RECT & targetPx, int targetW, int targetH, Frame & frame) const;
    void   BuildEye         (float eye[3], float at[3], Frame & frame) const;
    float  GetFovY          (float aspect) const;
    void   BuildWorld       (float out[16]) const;
    void   BuildPaper       ();
    void   BuildHead        ();
    void   BuildLamps       ();
    void   BuildBackdrop    ();
    float  GetLampIntensity (PrinterLampRole role) const;

    Dxui3DRenderer::Lighting  MakeLighting (const Frame & frame) const;

    HRESULT  RenderShadowMaps (const Frame & frame);
    HRESULT  RenderOcclusion  (const Frame & frame);
    HRESULT  DrawCasters      (const float mvp[16], const D3D11_VIEWPORT & viewport, bool paperTextured);
    HRESULT  DrawScene        (const Frame & frame);

    Dxui3DRenderer           m_renderer;
    ID3D11DeviceContext    * m_context       = nullptr;   // non-owning
    PrinterSceneModel        m_model;
    bool                     m_hasModel      = false;
    PrinterPaperPath::Layout m_paperLayout;

    static constexpr uint32_t  kDefaultBackdropArgb = 0xFF4A505A;

    uint32_t        m_backdropArgb  = kDefaultBackdropArgb;
    float           m_head01        = 0.0f;
    float           m_paperFeed01   = 1.0f;
    float           m_zoom          = 1.0f;
    float           m_panX          = 0.0f;   // world-space horizontal camera offset, mm
    float           m_worldPanY     = 0.0f;   // world-space vertical shift of the printer, mm
    float           m_camPanY       = 0.0f;   // world-space vertical camera offset, mm
    float           m_orbitYaw      = 0.0f;   // camera orbit about the printer, radians
    float           m_orbitPitch    = 0.0f;
    bool            m_ledOnline     = true;   // Select: printer online / ready
    PrintQuality    m_quality       = PrintQuality::Draft;
    bool            m_ledError      = false;  // Error: paper out / fault
    int             m_contentWidth  = 0;
    int             m_contentHeight = 0;
    bool            m_shadowsReady  = false;
    float           m_lightVp[2][16] = {};

    // The model's batches parked on the GPU, re-uploaded when the revision
    // moves (once per SetModel).
    Dxui3DRenderer::StaticMesh  m_opaqueMesh;
    Dxui3DRenderer::StaticMesh  m_clearMesh;
    uint32_t                    m_geometryRev = 0;

    // The clear parts with their translucency applied, and the per-frame
    // batches, reused across frames to avoid churn.
    std::vector<Vertex>   m_clear;
    std::vector<Vertex>   m_contactShadow;
    std::vector<Vertex>   m_backdrop;
    std::vector<Vertex>   m_paper;
    std::vector<Vertex>   m_head;
    std::vector<Vertex>   m_lamps;
    std::vector<Vertex>   m_glow;
};
