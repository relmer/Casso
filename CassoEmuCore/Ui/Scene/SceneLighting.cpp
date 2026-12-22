#include "Pch.h"

#include "Ui/Scene/SceneLighting.h"

#include "Render/SceneCamera.h"
#include "Ui/Scene/DeskSceneModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SceneLighting::MakeRoomLighting
//
//  The room's two ceiling fixtures, moved into the coordinates of the model
//  about to be drawn, with the ramp, sheen and ambient every model shares.
//
//  The ramp rolls off exponentially rather than clamping: a face can keep
//  getting brighter without landing on the ceiling its neighbor is already
//  stuck against. The gain sets the knee where the old clamp sat, since
//  1 - exp(-1.6) is about 0.8.
//
////////////////////////////////////////////////////////////////////////////////

Dxui3DRenderer::Lighting SceneLighting::MakeRoomLighting (const float world[16])
{
    Dxui3DRenderer::Lighting   out;
    float                      toModel[16] = {};



    // Where the fixtures are for THIS model, solved from its placement, so
    // shading and the world-space shadow maps agree about the light.
    if (SceneCamera::Inverse44 (world, toModel))
    {
        SceneCamera::TransformPoint (toModel, kRoomLightsWorld[0], out.light0);
        SceneCamera::TransformPoint (toModel, kRoomLightsWorld[1], out.light1);
    }

    // The lights are moved into model space through the inverse placement, so
    // for a device placed at a uniform scale below 1, every light is farther
    // away by 1 / scale, and the falloff dimmed it. The reference distance is
    // scaled to match, so a scaled device is lit as brightly as at full size.
    {
        float  scale = std::sqrt (world[0] * world[0] + world[1] * world[1] + world[2] * world[2]);



        out.refDist = (scale > 0.0f) ? DeskSceneModel::kLightRefMm / scale : DeskSceneModel::kLightRefMm;
    }

    out.span    = DeskSceneModel::kShadeSpan;
    out.gain    = 2.05f;

    // Every model shares the same axis convention -- X right, Y back, Z up --
    // so one direction serves them all: the seated eye is in front (-Y) and
    // about ten degrees above, looking down.
    out.eye[0] =  0.0f;
    out.eye[1] = -0.985f;
    out.eye[2] =  0.174f;

    // Molded plastic has a broad soft sheen, and without it relief on a face
    // viewed near head-on has nothing to read by: the flanks foreshorten to
    // a pixel or two at this camera angle, while a highlight on the rounded
    // edge stays put. A wide lobe, because a matte case is not a mirror.
    out.specStrength = 0.22f;
    out.specPower    = 20.0f;

    // Ceiling bounce above, desk bounce below -- and BOTH generous, because
    // two ceiling fixtures alone cannot light a room. A vertical front face
    // catches only about a fifth of a lamp directly overhead (N.L ~ 0.2), so
    // a scene lit by those two lights and a token 0.16 floor rendered a
    // cream-colored case as mid-gray. What actually lights the front of a
    // machine on a desk is the room: walls, ceiling, window, the desk
    // itself. That is what this stands in for, so it carries real weight
    // rather than just keeping shadows off pure black.
    //
    // Slightly warm above and warmer still below, since the bounce picks up
    // the desk's own color on the way back up.
    //
    // SPREAD FURTHER APART THAN THEY WERE, around the same midpoint. The
    // shader takes ambient as lerp(down, up, n.z), so how far apart these two
    // sit IS how much a shadowed surface can still say about which way it
    // faces -- and it was barely anything: a vertical wall landed at the
    // midpoint, 85% of the flat lid beside it.
    //
    // That is what made the //c's lid ribs go thin under the monitor. A
    // groove reads by the contrast between its two walls, the direct term
    // supplies that contrast, and inside a shadow the direct term is mostly
    // gone -- leaving the ribs to be drawn by a 15% ambient difference, which
    // is a hairline where the lit ones are bands. Widening the spread is the
    // fix that does not touch the shadow: relief keeps its modeling in the
    // dark, exactly as relief does in a real room, where what fills a shadow
    // is sky and bounce and not a uniform gray.
    //
    // The MIDPOINT is held, so nothing facing the viewer changes value at
    // all. Only the difference between up-facing and down-facing grows.
    out.ambientUp[0]   = 0.359f;
    out.ambientUp[1]   = 0.350f;
    out.ambientUp[2]   = 0.331f;
    out.ambientDown[0] = 0.208f;
    out.ambientDown[1] = 0.200f;
    out.ambientDown[2] = 0.181f;

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SceneLighting::TryMakeLightViewProj
//
//  A perspective frustum from the fixture just wide enough to hold the
//  sphere, with a little air so a texel at the very edge is never the one
//  being read.
//
////////////////////////////////////////////////////////////////////////////////

bool SceneLighting::TryMakeLightViewProj (
    int          light,
    const float  center[3],
    float        radius,
    float        outVp[16])
{
    constexpr float  kFitMargin   = 1.08f;
    constexpr float  kMaxSine     = 0.99f;
    constexpr float  kInsideSlack = 1.01f;
    constexpr float  kMinNearMm   = 1.0f;



    const float    * eye          = kRoomLightsWorld[light];
    float            dx           = eye[0] - center[0];
    float            dy           = eye[1] - center[1];
    float            dz           = eye[2] - center[2];
    float            dist         = std::sqrt (dx * dx + dy * dy + dz * dz);
    float            fovY         = 0.0f;
    float            view[16]     = {};
    float            proj[16]     = {};
    bool             fits         = dist > radius * kInsideSlack;



    if (fits)
    {
        fovY = 2.0f * std::asin ((std::min) (kMaxSine, radius / dist)) * kFitMargin;

        SceneCamera::LookAtRH         (eye, center, view);
        SceneCamera::PerspectiveFovRH (fovY, 1.0f, (std::max) (kMinNearMm, dist - radius),
                                        dist + radius, proj);
        SceneCamera::Mul44            (view, proj, outVp);
    }

    return fits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SceneLighting::BuildContactShadow
//
//  A filled core over the ground footprint, then a penumbra skirt: four side
//  bands and four rounded corners, each running from the silhouette at full
//  darkness out to nothing. Two alpha stops across the margin rather than one,
//  for the same reason the glow has bands: a linear ramp reads as a gray
//  gradient, while a fast-then-slow falloff reads as a shadow.
//
//  Model space, so the caller's world matrix places it with the device.
//  Black premultiplied: the color channels are zero at every alpha.
//
////////////////////////////////////////////////////////////////////////////////

void SceneLighting::BuildContactShadow (
    const float                           footMin[2],
    const float                           footMax[2],
    float                                 groundZ,
    float                                 marginSideMm,
    float                                 marginDepthMm,
    std::vector<Dxui3DRenderer::Vertex> & out)
{
    const float  * lo = footMin;
    const float  * hi = footMax;
    float          z  = groundZ;



    out.clear();

    if (lo[0] >= hi[0] || lo[1] >= hi[1])
    {
        return;
    }

    auto  vertexAt = [&] (float x, float y, float alpha) -> Dxui3DRenderer::Vertex
    {
        return Dxui3DRenderer::Vertex { x, y, z, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, alpha };
    };

    auto  quad = [&] (float x0, float y0, float a0, float x1, float y1, float a1,
                      float x2, float y2, float a2, float x3, float y3, float a3)
    {
        out.push_back (vertexAt (x0, y0, a0));
        out.push_back (vertexAt (x1, y1, a1));
        out.push_back (vertexAt (x2, y2, a2));

        out.push_back (vertexAt (x0, y0, a0));
        out.push_back (vertexAt (x2, y2, a2));
        out.push_back (vertexAt (x3, y3, a3));
    };

    // Core: the footprint itself, mostly hidden by the device standing on it
    // but visible under overhangs and between the feet.
    quad (lo[0], lo[1], kShadowAlpha, hi[0], lo[1], kShadowAlpha,
          hi[0], hi[1], kShadowAlpha, lo[0], hi[1], kShadowAlpha);

    // The penumbra's two stops, as a fraction of whichever axis's margin.
    const float  stops[3][2] =
    {
        { 0.0f,           kShadowAlpha    },
        { kShadowMidStop, kShadowMidAlpha },
        { 1.0f,           0.0f            },
    };

    for (int band = 0; band < 2; band++)
    {
        float  f0 = stops[band][0],     a0 = stops[band][1];
        float  f1 = stops[band + 1][0], a1 = stops[band + 1][1];
        float  s0 = f0 * marginSideMm,  s1 = f1 * marginSideMm;
        float  d0 = f0 * marginDepthMm, d1 = f1 * marginDepthMm;

        quad (lo[0], lo[1] - d0, a0, hi[0], lo[1] - d0, a0,        // front (-Y)
              hi[0], lo[1] - d1, a1, lo[0], lo[1] - d1, a1);
        quad (lo[0], hi[1] + d1, a1, hi[0], hi[1] + d1, a1,        // back (+Y)
              hi[0], hi[1] + d0, a0, lo[0], hi[1] + d0, a0);
        quad (lo[0] - s1, lo[1], a1, lo[0] - s0, lo[1], a0,        // left
              lo[0] - s0, hi[1], a0, lo[0] - s1, hi[1], a1);
        quad (hi[0] + s0, lo[1], a0, hi[0] + s1, lo[1], a1,        // right
              hi[0] + s1, hi[1], a1, hi[0] + s0, hi[1], a0);
    }

    // Corners: a fan per corner, swept through the same two bands so the
    // penumbra turns the corner instead of squaring off. The sweep rides the
    // per-axis margins, so it traces an ellipse quadrant, not a circle.
    const float  corners[4][4] =
    {
        { lo[0], lo[1], -1.0f, -1.0f },
        { hi[0], lo[1],  1.0f, -1.0f },
        { hi[0], hi[1],  1.0f,  1.0f },
        { lo[0], hi[1], -1.0f,  1.0f },
    };

    for (int c = 0; c < 4; c++)
    {
        float  cx = corners[c][0];
        float  cy = corners[c][1];

        for (int band = 0; band < 2; band++)
        {
            float  f0 = stops[band][0],     a0 = stops[band][1];
            float  f1 = stops[band + 1][0], a1 = stops[band + 1][1];

            for (int s = 0; s < kShadowCornerSegs; s++)
            {
                float  t0  = 1.5707963f * (float) s       / (float) kShadowCornerSegs;
                float  t1  = 1.5707963f * (float) (s + 1) / (float) kShadowCornerSegs;
                float  ux0 = corners[c][2] * std::cos (t0) * marginSideMm;
                float  uy0 = corners[c][3] * std::sin (t0) * marginDepthMm;
                float  ux1 = corners[c][2] * std::cos (t1) * marginSideMm;
                float  uy1 = corners[c][3] * std::sin (t1) * marginDepthMm;

                quad (cx + ux0 * f0, cy + uy0 * f0, a0,
                      cx + ux1 * f0, cy + uy1 * f0, a0,
                      cx + ux1 * f1, cy + uy1 * f1, a1,
                      cx + ux0 * f1, cy + uy0 * f1, a1);
            }
        }
    }
}





