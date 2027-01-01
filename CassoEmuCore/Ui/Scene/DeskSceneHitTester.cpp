#include "Pch.h"

#include "Ui/Scene/DeskSceneHitTester.h"

#include "Render/SceneCamera.h"
#include "Ui/Chrome/DriveWidget.h"
#include "Ui/Scene/DeskSceneLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneHitTester::RayHitsBox
//
//  Standard slab intersection. Division by a zero direction component yields
//  +/-inf, which the min/max comparisons handle correctly (the IEEE trick the
//  branchless form relies on); a NaN from 0/0 fails every comparison and
//  reports a miss, which is the safe answer for a degenerate ray.
//
////////////////////////////////////////////////////////////////////////////////

bool DeskSceneHitTester::RayHitsBox (const float   origin[3],
                                     const float   dir[3],
                                     const float   boxMin[3],
                                     const float   boxMax[3],
                                     float       & outTNear)
{
    float   tNear = -FLT_MAX;
    float   tFar  = FLT_MAX;



    for (int axis = 0; axis < 3; axis++)
    {
        float   t1 = (boxMin[axis] - origin[axis]) / dir[axis];
        float   t2 = (boxMax[axis] - origin[axis]) / dir[axis];

        tNear = std::max (tNear, std::min (t1, t2));
        tFar  = std::min (tFar, std::max (t1, t2));
    }

    if (!(tNear <= tFar) || tFar < 0.0f)
    {
        return false;
    }

    outTNear = std::max (tNear, 0.0f);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneHitTester::TryGetRayEntry
//
//  Measured in world units, so devices whose models are scaled differently
//  compare fairly.
//
////////////////////////////////////////////////////////////////////////////////

bool DeskSceneHitTester::TryGetRayEntry (const DeskSceneComposition & comp,
                                         const float                  world[16],
                                         const float                  boxMin[3],
                                         const float                  boxMax[3],
                                         float                        screenX,
                                         float                        screenY,
                                         float                      & outDistance)
{
    float  invViewProj[16] = {};
    float  invWorld[16]    = {};
    float  origin[3]       = {};
    float  dir[3]          = {};
    float  modelOrigin[3]  = {};
    float  modelDir[3]     = {};
    float  modelEntry[3]   = {};
    float  worldEntry[3]   = {};
    float  tNear           = 0.0f;
    bool   isHit           = false;



    isHit = SceneCamera::Inverse44 (comp.viewProj, invViewProj) &&
            SceneCamera::ScreenRayFromPx (invViewProj, comp.viewportPx, screenX, screenY, origin, dir) &&
            SceneCamera::Inverse44 (world, invWorld) &&
            SceneCamera::TransformPoint (invWorld, origin, modelOrigin);

    if (isHit)
    {
        SceneCamera::TransformVector (invWorld, dir, modelDir);
        isHit = RayHitsBox (modelOrigin, modelDir, boxMin, boxMax, tNear);
    }

    for (int axis = 0; isHit && axis < 3; axis++)
    {
        modelEntry[axis] = modelOrigin[axis] + modelDir[axis] * tNear;
    }

    isHit = isHit && SceneCamera::TransformPoint (world, modelEntry, worldEntry);

    if (isHit)
    {
        outDistance = std::hypot (worldEntry[0] - origin[0], worldEntry[1] - origin[1], worldEntry[2] - origin[2]);
    }

    return isHit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneHitTester::Classify
//
//  The glass is tested first and outranks everything: it is the one surface
//  whose hit carries a payload (the emulated pixel), and no device geometry
//  overlaps it in the composition. Drives then compete on nearest entry
//  distance, and within a drive the region boxes resolve in declaration
//  order -- eject before body, the 2D band's precedence.
//
////////////////////////////////////////////////////////////////////////////////

SceneHitResult DeskSceneHitTester::Classify (const DeskSceneComposition       & comp,
                                             const CurvedDisplaySurface       & glass,
                                             const std::vector<DeskRegionBox> & driveRegions,
                                             float                              screenX,
                                             float                              screenY,
                                             int                                displayW,
                                             int                                displayH,
                                             bool                               includeGlass,
                                             const std::vector<DeskTiltGrip> *  tiltGrips,
                                             const float *                      monitorWorld,
                                             const float *                      monitorBoundsMin,
                                             const float *                      monitorBoundsMax,
                                             const float *                      driveBoundsMin,
                                             const float *                      driveBoundsMax,
                                             const DeskRegionBox *              driveDoorBoxes,
                                             const float *                      recorderBoundsMin,
                                             const float *                      recorderBoundsMax,
                                             const float *                      recorderKeyBoxes,
                                             size_t                             recorderKeyCount)
{
    SceneHitResult   result;
    float            invViewProj[16] = {};
    float            origin[3]       = {};
    float            dir[3]          = {};
    float            bestT           = FLT_MAX;



    // The monitor's placement, tilt and all. The caller hands one in when the
    // bezel has moved, because the tube and its marks travel with it -- test
    // them against where they were drawn, not against where the untilted
    // model puts them.
    const float *    monWorld        = (monitorWorld != nullptr) ? monitorWorld : comp.monitorWorld;



    if (!SceneCamera::Inverse44 (comp.viewProj, invViewProj) ||
        !SceneCamera::ScreenRayFromPx (invViewProj, comp.viewportPx, screenX, screenY, origin, dir))
    {
        return result;
    }

    // OCCLUSION, before anything may claim. A click is a ray, and a ray that
    // reaches a drive's door THROUGH the monitor's case -- or through the
    // drive's own lid from behind -- is not a click on the door, however
    // squarely it lands on the region box. Each device's whole body is
    // ray-tested here, and the entry distances decide who stands in front:
    // a surface may only claim the click if no OTHER device's body begins
    // nearer along the ray.
    //
    // Bodies as bounds boxes rather than triangle meshes, deliberately: the
    // question is which DEVICE is in front, not which of its 250k triangles,
    // and the boxes are tight around cases that are themselves box-shaped.
    //
    // ABSENT BOUNDS MEAN NO OCCLUSION INFORMATION, NOT "NOTHING IS IN FRONT".
    // A caller that supplies no monitor body gets the pre-occlusion behavior:
    // the glass claims what it covers. Starting `monitorFrontal` at false
    // instead made the picture unclickable for every such caller, which is
    // the opposite of a refinement.
    float  tMonitorBody   = FLT_MAX;
    float  tDriveBody[2]  = { FLT_MAX, FLT_MAX };
    float  tRecorderBody  = FLT_MAX;
    bool   monitorFrontal = (monitorBoundsMin == nullptr || monitorBoundsMax == nullptr);

    if (includeGlass && monitorBoundsMin != nullptr && monitorBoundsMax != nullptr)
    {
        float  invWorld[16]   = {};
        float  modelOrigin[3] = {};
        float  modelDir[3]    = {};
        float  tNear          = 0.0f;

        if (SceneCamera::Inverse44 (monWorld, invWorld) &&
            SceneCamera::TransformPoint (invWorld, origin, modelOrigin))
        {
            SceneCamera::TransformVector (invWorld, dir, modelDir);

            if (RayHitsBox (modelOrigin, modelDir, monitorBoundsMin, monitorBoundsMax, tNear))
            {
                tMonitorBody = tNear;

                // Model +Y is INTO the case from its face: a ray whose Y runs
                // positive approaches from the front. From behind, nothing on
                // the monitor -- least of all the picture -- is clickable.
                monitorFrontal = modelDir[1] > 0.0f;
            }
        }
    }

    if (driveBoundsMin != nullptr && driveBoundsMax != nullptr)
    {
        for (int drive = 0; drive < comp.driveCount; drive++)
        {
            float  invWorld[16]   = {};
            float  modelOrigin[3] = {};
            float  modelDir[3]    = {};
            float  tNear          = 0.0f;

            if (SceneCamera::Inverse44 (comp.driveWorld[drive], invWorld) &&
                SceneCamera::TransformPoint (invWorld, origin, modelOrigin))
            {
                SceneCamera::TransformVector (invWorld, dir, modelDir);

                if (RayHitsBox (modelOrigin, modelDir, driveBoundsMin, driveBoundsMax, tNear))
                {
                    tDriveBody[drive] = tNear;
                }
            }
        }
    }

    // The recorder's body too. Beside the monitor it never overlaps the
    // glass, but the drives and the recorder slide up IN FRONT of the glass
    // when auto-hidden, and in fullscreen the glass fills the screen: there
    // a recorder that did not count let the picture take every click on it.
    if (comp.hasRecorder != 0 && recorderBoundsMin != nullptr && recorderBoundsMax != nullptr)
    {
        float  invWorld[16]   = {};
        float  modelOrigin[3] = {};
        float  modelDir[3]    = {};
        float  tNear          = 0.0f;

        if (SceneCamera::Inverse44 (comp.recorderWorld, invWorld) &&
            SceneCamera::TransformPoint (invWorld, origin, modelOrigin))
        {
            SceneCamera::TransformVector (invWorld, dir, modelDir);

            if (RayHitsBox (modelOrigin, modelDir, recorderBoundsMin, recorderBoundsMax, tNear))
            {
                tRecorderBody = tNear;
            }
        }
    }

    if (includeGlass && monitorFrontal &&
        CurvedDisplayMath::EmulatedPixelFromScreenPx (glass, monWorld, comp.viewProj,
                                                      comp.viewportPx, screenX, screenY,
                                                      displayW, displayH, result.emulatedPixel))
    {
        // The picture is the monitor's; a drive or the recorder standing
        // nearer along the ray means the ray is not looking at the picture.
        bool  occluded = tRecorderBody < tMonitorBody - kOcclusionSlackMm;

        for (int drive = 0; drive < comp.driveCount; drive++)
        {
            occluded = occluded || (tDriveBody[drive] < tMonitorBody - kOcclusionSlackMm);
        }

        if (!occluded)
        {
            result.target = SceneHitResult::Target::Glass;
            return result;
        }

        result.emulatedPixel = POINT {};
    }

    // The bezel's tilt marks. They are on the monitor rather than on a drive,
    // so they get their own pass -- and they join the same nearest-wins
    // contest, so a drive standing in front of the monitor still takes the
    // click.
    if (tiltGrips != nullptr && !tiltGrips->empty())
    {
        float   invWorld[16]   = {};
        float   modelOrigin[3] = {};
        float   modelDir[3]    = {};

        if (SceneCamera::Inverse44 (monWorld, invWorld) &&
            SceneCamera::TransformPoint (invWorld, origin, modelOrigin))
        {
            SceneCamera::TransformVector (invWorld, dir, modelDir);

            for (const DeskTiltGrip & grip : *tiltGrips)
            {
                float   tNear = 0.0f;

                if (!RayHitsBox (modelOrigin, modelDir, grip.boxMin, grip.boxMax, tNear))
                {
                    continue;
                }

                if (tNear < bestT)
                {
                    bestT                = tNear;
                    result.target        = SceneHitResult::Target::BezelTilt;
                    result.tiltDirection = grip.direction;
                    result.driveIndex    = -1;
                }
            }
        }
    }

    for (int drive = 0; drive < comp.driveCount; drive++)
    {
        float   invWorld[16]   = {};
        float   modelOrigin[3] = {};
        float   modelDir[3]    = {};

        if (!SceneCamera::Inverse44 (comp.driveWorld[drive], invWorld) ||
            !SceneCamera::TransformPoint (invWorld, origin, modelOrigin))
        {
            continue;
        }

        SceneCamera::TransformVector (invWorld, dir, modelDir);

        // From behind, a drive has no clickable face: its regions are front
        // furniture, and the box that describes one extends through air the
        // real part does not occupy.
        if (modelDir[1] <= 0.0f)
        {
            continue;
        }

        // THE DOOR FIRST, AND THE WHOLE DOOR. It is the one part of a drive
        // that moves, so its target is handed in posed rather than read from
        // the fixed list below -- and it is tested ahead of that list because
        // where it travels to, on the //c, is out over the lid and past every
        // box the case owns.
        if (driveDoorBoxes != nullptr)
        {
            const DeskRegionBox &  door  = driveDoorBoxes[drive];
            float                  tNear = 0.0f;
            float                  lo[3] = { door.boxMin[0], door.boxMin[1], door.boxMin[2] };
            float                  hi[3] = { door.boxMax[0], door.boxMax[1], door.boxMax[2] };

            if (hi[0] > lo[0])
            {
                lo[0] -= kDoorHitPadMm;       hi[0] += kDoorHitPadMm;
                lo[1] -= kDoorHitFrontPadMm;  hi[1] += kDoorHitPadMm;
                lo[2] -= kDoorHitPadMm;       hi[2] += kDoorHitPadMm;

                if (RayHitsBox (modelOrigin, modelDir, lo, hi, tNear) && tNear < bestT)
                {
                    bestT             = tNear;
                    result.target     = SceneHitResult::Target::Drive;
                    result.driveIndex = drive;
                    result.region     = DriveWidgetRegion::Eject;
                    continue;
                }
            }
        }

        for (const DeskRegionBox & box : driveRegions)
        {
            float   tNear = 0.0f;

            if (!RayHitsBox (modelOrigin, modelDir, box.boxMin, box.boxMax, tNear))
            {
                continue;
            }

            // Anything else standing nearer along the ray owns it: the
            // monitor's case, or the other drive's body. The device's OWN
            // body is exempt -- a door region rightly begins in front of the
            // case it is mounted on.
            {
                bool  occluded = tMonitorBody < tNear - kOcclusionSlackMm;

                for (int other = 0; other < comp.driveCount; other++)
                {
                    occluded = occluded ||
                               (other != drive && tDriveBody[other] < tNear - kOcclusionSlackMm);
                }

                if (occluded)
                {
                    continue;
                }
            }

            if (tNear < bestT)
            {
                bestT             = tNear;
                result.target     = SceneHitResult::Target::Drive;
                result.driveIndex = drive;
                result.region     = box.region;
            }

            // Declaration order is precedence WITHIN a drive: the first box
            // hit settles this drive's region, and only a strictly nearer
            // drive can override it.
            break;
        }
    }

    if (comp.hasRecorder != 0 && recorderBoundsMin != nullptr && recorderBoundsMax != nullptr)
    {
        float  occluderT = tMonitorBody;

        for (int drive = 0; drive < comp.driveCount; drive++)
        {
            occluderT = std::min (occluderT, tDriveBody[drive]);
        }

        ClassifyRecorder (comp, origin, dir, recorderBoundsMin, recorderBoundsMax,
                          occluderT, bestT, result, recorderKeyBoxes, recorderKeyCount);
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneHitTester::ClassifyRecorder
//
//  The whole case is the target: a click anywhere on the recorder means the
//  same thing, which is picking a tape. Tested from any side, since it has
//  no front furniture whose box would extend through air behind it.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneHitTester::ClassifyRecorder (const DeskSceneComposition & comp,
                                           const float                  origin[3],
                                           const float                  dir[3],
                                           const float                  boxMin[3],
                                           const float                  boxMax[3],
                                           float                        occluderT,
                                           float                      & bestT,
                                           SceneHitResult             & result,
                                           const float *                keyBoxes,
                                           size_t                       keyCount)
{
    float   keyT           = FLT_MAX;
    float   invWorld[16]   = {};
    float   modelOrigin[3] = {};
    float   modelDir[3]    = {};
    float   tNear          = 0.0f;



    if (!SceneCamera::Inverse44 (comp.recorderWorld, invWorld) ||
        !SceneCamera::TransformPoint (invWorld, origin, modelOrigin))
    {
        return;
    }

    SceneCamera::TransformVector (invWorld, dir, modelDir);

    if (!RayHitsBox (modelOrigin, modelDir, boxMin, boxMax, tNear))
    {
        return;
    }

    // Another device's body standing nearer along the ray hides it.
    if (occluderT < tNear - kOcclusionSlackMm || tNear >= bestT)
    {
        return;
    }

    bestT              = tNear;
    result.target      = SceneHitResult::Target::Recorder;
    result.driveIndex  = -1;
    result.region      = {};
    result.recorderKey = -1;

    // Then which key, if any: the nearest key box the same ray enters.
    for (size_t key = 0; keyBoxes != nullptr && key < keyCount; key++)
    {
        const float *  box   = keyBoxes + key * 6;
        float          lo[3] = { box[0] - kKeyHitPadMm, box[1] - kKeyHitPadMm, box[2] };
        float          hi[3] = { box[3] + kKeyHitPadMm, box[4] + kKeyHitPadMm, box[5] + kKeyHitPadMm };
        float          t     = 0.0f;

        if (box[3] > box[0] && RayHitsBox (modelOrigin, modelDir, lo, hi, t) && t < keyT)
        {
            keyT               = t;
            result.recorderKey = (int) key;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneHitTester::IsOverApple3Drive
//
////////////////////////////////////////////////////////////////////////////////

bool DeskSceneHitTester::IsOverApple3Drive (const DeskSceneComposition & comp,
                                            const float                  world[16],
                                            float                        screenX,
                                            float                        screenY)
{
    float  boxMin[3] = { kApple3DriveMinXMm, 0.0f,                kApple3DriveMinZMm };
    float  boxMax[3] = { kApple3DriveMaxXMm, kApple3DriveDepthMm, kApple3DriveMaxZMm };
    float  distance  = 0.0f;



    return TryGetRayEntry (comp, world, boxMin, boxMax, screenX, screenY, distance);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneHitTester::GetApple3DriveFront
//
//  The machine's model has the keyboard at its front, and the drive is in the
//  sloped face behind it. The slope leans back by the face's depth over its
//  height.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneHitTester::GetApple3DriveFront (const float world[16],
                                              float       outWorld[16],
                                              float       outMin[3],
                                              float       outMax[3])
{
    float  rise      = kApple3DriveMaxZMm - kApple3DriveMinZMm;
    float  length    = std::hypot (rise, kApple3DriveDepthMm);
    float  cosLean   = rise / length;
    float  sinLean   = kApple3DriveDepthMm / length;
    float  local[16] = {};



    SceneCamera::Identity44 (local);

    local[5]  = cosLean;
    local[6]  = -sinLean;
    local[9]  = sinLean;
    local[10] = cosLean;
    local[14] = kApple3DriveMinZMm;

    SceneCamera::Mul44 (local, world, outWorld);

    outMin[0] = kApple3DriveMinXMm;
    outMin[1] = 0.0f;
    outMin[2] = 0.0f;
    outMax[0] = kApple3DriveMaxXMm;
    outMax[1] = kApple3DriveDepthMm;
    outMax[2] = length;
}
