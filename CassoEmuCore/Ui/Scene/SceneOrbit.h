#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SceneOrbit
//
//  The inspection orbit's rates and limits, shared by the desk scene and the
//  printer window so a drag, a slide or a compass click turns either scene
//  by the same amount, and the math both apply to their yaw and pitch.
//
////////////////////////////////////////////////////////////////////////////////

class SceneOrbit
{
public:
    // A drag across the full viewport sweeps this many radians; a Shift+slide
    // turns this much per wheel notch. The stored pitch is clamped to the
    // limit so it cannot wind up while pinned.
    static constexpr float  kDragSweepRad = 3.6f;
    static constexpr float  kRadPerNotch  = 0.06f;
    static constexpr float  kPitchLimit   = 1.6f;

    // The narrowest viewport the per-pixel rate is derived from, so a tiny
    // viewport does not turn a pixel of drag into a large turn.
    static constexpr float  kMinSweepWidthPx = 200.0f;

    // How far a press may travel before it becomes an orbit drag.
    static constexpr int    kDragSlopPx = 4;

    // A compass arrow click's fixed turn. Yaw takes more than pitch: the
    // interesting sides of a machine are around it, not above it.
    static constexpr float  kCompassStepYawRad   = 0.2618f;   // 15 degrees
    static constexpr float  kCompassStepPitchRad = 0.1745f;   // 10 degrees

    // Yaw plus a turn, wrapped into [-pi, pi].
    static float  AddYaw         (float yawRad, float deltaRad);

    // Pitch plus a turn, clamped to [lo, hi].
    static float  AddPitch       (float pitchRad, float deltaRad, float loRad, float hiRad);

    // Radians per pixel of drag for a viewport this many pixels wide.
    static float  GetRadPerPx    (float viewportWidthPx);

    // The eye orbited about `at`: the base eye swung by `yawRad` around the
    // vertical axis and raised by `pitchRad`, with the elevation above the
    // horizontal clamped to [minElevRad, maxElevRad], at the base distance.
    static void   GetOrbitEye    (const float   baseEye[3],
                                  const float   at[3],
                                  float         yawRad,
                                  float         pitchRad,
                                  float         minElevRad,
                                  float         maxElevRad,
                                  float         outEye[3]);

    // How much the field of view's tangent has to grow for a world-space box
    // to stay inside the view's sides and bottom edge, seen from `eye`
    // looking at `at`. 1 when the box already fits. `limit` is the largest
    // allowed distance from the view's center, as a fraction of the half
    // view. The top edge is not tested.
    static float  GetFitScale    (const float   eye[3],
                                  const float   at[3],
                                  const float   boxMin[3],
                                  const float   boxMax[3],
                                  float         tanHalfFovY,
                                  float         aspect,
                                  float         limit);
};
