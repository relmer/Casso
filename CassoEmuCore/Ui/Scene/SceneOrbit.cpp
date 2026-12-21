#include "Pch.h"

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





