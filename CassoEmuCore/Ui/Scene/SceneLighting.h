#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SceneLighting
//
//  The room the 3D scenes are lit in, shared by the desk scene and the
//  printer window: the two ceiling fixtures, the ambient bounce, the shading
//  ramp and sheen, each fixture's shadow frustum, the lamp glow bands, and
//  the contact shadow under a device. One copy, so a device drawn in either
//  scene is lit by the same room.
//
//  World space is the desk's: X right, Y up, Z toward the viewer,
//  millimeters, with y = 0 the surface the devices stand on.
//
////////////////////////////////////////////////////////////////////////////////

class SceneLighting
{
public:
    // The room's two ceiling fixtures in world space.
    static constexpr float  kRoomLightsWorld[2][3] =
    {
        { -610.0f, 1524.0f, 450.0f },     // 2 ft left, 5 ft up, slightly forward
        { 2134.0f, 1524.0f, 450.0f },     // 7 ft right, same height
    };

    static constexpr int    kRoomLightCount = 2;

    // The room's lighting for a model placed by `world` (model to world,
    // row-vector), in that model's own coordinates: fixtures, ramp, sheen
    // and ambient. Shadows and a device lamp are the caller's to add.
    static Dxui3DRenderer::Lighting  MakeRoomLighting (const float world[16]);

    // One fixture's view-projection over a sphere of the scene, for its
    // shadow map. False when the fixture is inside the sphere.
    static bool  TryMakeLightViewProj (int         light,
                                       const float center[3],
                                       float       radius,
                                       float       outVp[16]);

    // Lamp glow: concentric bands seated on the lens, drawn only while lit.
    // A lens rendered as flat shaded geometry reads as colored plastic no
    // matter how saturated the tint. Two things sell "lit": a core that
    // blows out toward WHITE (an emitter overruns its own hue at the middle
    // -- a uniformly saturated disc always reads as paint), and light
    // spilling PAST the lens onto the housing around it. Premultiplied
    // source-over (the renderer's only blend) is indistinguishable from
    // additive here because everything it covers is dark housing. Drawn
    // depth-test-free after the scene, so the transparent rim never writes
    // depth over the device behind it.
    //
    // Each band is { radius as a multiple of the lens radius, alpha, how far
    // the color is pushed toward white }, interpolated across the fan.
    struct GlowBand
    {
        float  radiusScale;
        float  alpha;
        float  whiteMix;
    };

    // Toned down from a near-white core: an indicator LED behind a tinted
    // lens is a small bright thing, but it is not a highlight, and blowing
    // its center to 0.80 white cost it the green it is supposed to read as.
    //
    // Toned down again, and further out this time. The bands are additive
    // over whatever they cover, and what they cover on these machines is a
    // CREAM case -- already near the top of the range before the halo adds
    // anything. Every one of these numbers was set looking at a lamp on the
    // Disk II's matte black faceplate, where the same alpha has most of the
    // range to climb through and reads as a glow instead of a wash.
    static constexpr GlowBand  kGlowProfile[] =
    {
        { 0.00f, 0.58f, 0.50f },   // hot core, still colored
        { 0.45f, 0.44f, 0.26f },
        { 1.00f, 0.24f, 0.00f },   // the lens rim: full hue
        { 1.90f, 0.07f, 0.00f },   // spill onto the housing
        { 3.40f, 0.00f, 0.00f },
    };

    static constexpr float  kGlowLiftMm        = 0.35f;
    static constexpr int    kGlowSegments      = 24;

    // How much of the way to the housing's edge the outermost band may reach.
    // Short of 1 because the bound is a flat box and the case's corners are
    // rounded away from it.
    static constexpr float  kGlowEdgeMargin    = 0.82f;

    // Contact shadow alpha stops: darkest at the silhouette, a knee part of
    // the way out, and gone at the margin.
    static constexpr float  kShadowAlpha      = 0.70f;
    static constexpr float  kShadowMidStop    = 0.30f;   // fraction of the margin
    static constexpr float  kShadowMidAlpha   = 0.30f;
    static constexpr int    kShadowCornerSegs = 4;

    // The contact shadow over a ground footprint (model x, y at height
    // groundZ): a filled core plus a penumbra skirt with rounded corners.
    static void  BuildContactShadow (const float                           footMin[2],
                                     const float                           footMax[2],
                                     float                                 groundZ,
                                     float                                 marginSideMm,
                                     float                                 marginDepthMm,
                                     std::vector<Dxui3DRenderer::Vertex> & out);
};
