#include "Pch.h"

#include "Render/SceneCamera.h"
#include "Ui/Scene/SceneOrbit.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SceneOrbit::AddYaw
//
//  Yaw wraps rather than clamps: spinning past the back and around is the
//  point of the orbit.
//
////////////////////////////////////////////////////////////////////////////////

float SceneOrbit::AddYaw (float yawRad, float deltaRad)
{
    constexpr float  kPi    = std::numbers::pi_v<float>;
    constexpr float  kTwoPi = 2.0f * kPi;



    float  yaw = yawRad + deltaRad;



    if (yaw > kPi)
    {
        yaw -= kTwoPi;
    }
    else if (yaw < -kPi)
    {
        yaw += kTwoPi;
    }

    return yaw;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SceneOrbit::AddPitch
//
////////////////////////////////////////////////////////////////////////////////

float SceneOrbit::AddPitch (float pitchRad, float deltaRad, float loRad, float hiRad)
{
    return std::clamp (pitchRad + deltaRad, loRad, hiRad);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SceneOrbit::GetRadPerPx
//
//  Derived from the viewport rather than a constant, because the pixel
//  coordinates in the mouse events are DPI-scaled: the same motion of the
//  mouse is the same turn on every monitor.
//
////////////////////////////////////////////////////////////////////////////////

float SceneOrbit::GetRadPerPx (float viewportWidthPx)
{
    return kDragSweepRad / (std::max) (viewportWidthPx, kMinSweepWidthPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SceneOrbit::GetOrbitEye
//
//  The base eye's direction from the target, in yaw and elevation, has the
//  orbit added to it. Negative yaw swings the eye toward -X, and positive
//  pitch raises it. A drag right turns the yaw negative, which brings the left
//  flank into view, and a drag down tips the top toward the viewer.
//
////////////////////////////////////////////////////////////////////////////////

void SceneOrbit::GetOrbitEye (
    const float   baseEye[3],
    const float   at[3],
    float         yawRad,
    float         pitchRad,
    float         minElevRad,
    float         maxElevRad,
    float         outEye[3])
{
    float  dx       = baseEye[0] - at[0];
    float  dy       = baseEye[1] - at[1];
    float  dz       = baseEye[2] - at[2];
    float  flat     = std::sqrt (dx * dx + dz * dz);
    float  dist     = std::sqrt (dx * dx + dy * dy + dz * dz);
    float  baseYaw  = std::atan2 (dx, dz);
    float  baseElev = std::atan2 (dy, flat);
    float  yaw      = baseYaw + yawRad;
    float  elev     = std::clamp (baseElev + pitchRad, minElevRad, maxElevRad);



    outEye[0] = at[0] + dist * std::cos (elev) * std::sin (yaw);
    outEye[1] = at[1] + dist * std::sin (elev);
    outEye[2] = at[2] + dist * std::cos (elev) * std::cos (yaw);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SceneOrbit::GetFitScale
//
//  Each corner of the box goes into view space, where the camera looks down
//  -Z. A corner's distance from the view's center, over the half view, is
//  x / (depth * tan * aspect) across and y / (depth * tan) down. Scaling the
//  tangent by k divides both by k, so the largest ratio over the limit is
//  the scale that brings the worst corner back to the limit. Corners behind
//  the eye are skipped.
//
////////////////////////////////////////////////////////////////////////////////

float SceneOrbit::GetFitScale (
    const float   eye[3],
    const float   at[3],
    const float   boxMin[3],
    const float   boxMax[3],
    float         tanHalfFovY,
    float         aspect,
    float         limit)
{
    constexpr int    kCorners  = 8;
    constexpr float  kMinDepth = 1.0f;



    float  view[16] = {};
    float  scale    = 1.0f;



    SceneCamera::LookAtRH (eye, at, view);

    for (int corner = 0; corner < kCorners; corner++)
    {
        float  world[3] =
        {
            (corner & 1) ? boxMax[0] : boxMin[0],
            (corner & 2) ? boxMax[1] : boxMin[1],
            (corner & 4) ? boxMax[2] : boxMin[2],
        };
        float  seen[3]  = {};
        float  depth    = 0.0f;
        float  across   = 0.0f;
        float  down     = 0.0f;

        if (!SceneCamera::TransformPoint (view, world, seen))
        {
            continue;
        }

        depth = -seen[2];

        if (depth < kMinDepth)
        {
            continue;
        }

        across = std::abs (seen[0]) / (depth * tanHalfFovY * aspect);
        down   = -seen[1] / (depth * tanHalfFovY);

        scale = (std::max) (scale, (std::max) (across, down) / limit);
    }

    return scale;
}
