#include "Pch.h"

#include "Ui/Scene/DeskSceneLayout.h"

#include "CrtPostProcess.h"
#include "Render/SceneCamera.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::MakeDeviceWorld
//
//  Row-vector convention (world = model * M): row 0 is the image of the model
//  x axis, row 1 of the y axis (back -> world -Z), row 2 of the z axis
//  (up -> world Y), row 3 the translation.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::MakeDeviceWorld (float tx, float ty, float tz, float scale, float out[16])
{
    memset (out, 0, 16 * sizeof (float));
    out[0]  = scale;
    out[6]  = -scale;
    out[9]  = scale;
    out[12] = tx;
    out[13] = ty;
    out[14] = tz;
    out[15] = 1.0f;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::SolveStandoff
//
//  Closed-form containment: for a camera at (0, eyeY, eyeZ) looking straight
//  down -Z, a world point (x, y, z) is inside the frustum when its lateral
//  offsets fit the fov cone at its depth:
//
//      |y - eyeY| <= tanHalfY * (eyeZ - z)
//      |x|        <= tanHalfX * (eyeZ - z)
//
//  Each corner therefore demands eyeZ >= z + offset / tan; the standoff is
//  the maximum demand over all eight corners of the scene bounds, margin
//  applied to the offsets so the scene never kisses the viewport edge.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::SolveStandoff (const float   sceneMin[3],
                                     const float   sceneMax[3],
                                     float         eyeY,
                                     float         tanHalfY,
                                     float         tanHalfX,
                                     float       & outEyeZ)
{
    float   eyeZ = 0.0f;



    for (int corner = 0; corner < 8; corner++)
    {
        float   x = (corner & 1) ? sceneMax[0] : sceneMin[0];
        float   y = (corner & 2) ? sceneMax[1] : sceneMin[1];
        float   z = (corner & 4) ? sceneMax[2] : sceneMin[2];

        eyeZ = std::max (eyeZ, z + std::abs (y - eyeY) * kContainMargin / tanHalfY);
        eyeZ = std::max (eyeZ, z + std::abs (x) * kContainMargin / tanHalfX);
    }

    outEyeZ = eyeZ;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::SolveStandoffTilted
//
//  The same closed form, solved in the GAZE's frame rather than the world's,
//  so containment survives a steep look-down. The camera aims at
//  (0, aimY, aimZ)
//  along f = (0, -sin g, -cos g) from distance `dist`, with up
//  u = (0, cos g, -sin g); for a point q relative to the aim point, its depth
//  is f.q + dist and its lateral offsets are u.q and qx, giving
//
//      dist >= |u.q| / tanHalfY - f.q       and       dist >= |qx| / tanHalfX - f.q
//
//  over all eight corners. Solving in world axes instead (SolveStandoff) is
//  exact only at zero gaze: the tilt rotates the near-bottom corners out of
//  the frustum the untilted solve just fitted, which is what cropped the
//  drive row's front edge.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::SolveStandoffTilted (const float   sceneMin[3],
                                           const float   sceneMax[3],
                                           float         aimY,
                                           float         aimZ,
                                           float         gazeDownRad,
                                           float         tanHalfY,
                                           float         tanHalfX,
                                           float       & outDist)
{
    float   dist  = 0.0f;
    float   sinG  = std::sin (gazeDownRad);
    float   cosG  = std::cos (gazeDownRad);



    for (int corner = 0; corner < 8; corner++)
    {
        float   qx    = (corner & 1) ? sceneMax[0] : sceneMin[0];
        float   qy    = ((corner & 2) ? sceneMax[1] : sceneMin[1]) - aimY;
        float   qz    = ((corner & 4) ? sceneMax[2] : sceneMin[2]) - aimZ;
        float   depth = -sinG * qy - cosG * qz;               // f.q
        float   up    =  cosG * qy - sinG * qz;               // u.q

        dist = std::max (dist, std::abs (up) * kContainMargin / tanHalfY - depth);
        dist = std::max (dist, std::abs (qx) * kContainMargin / tanHalfX - depth);
    }

    outDist = dist;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::Compute
//
//  `reservedGapPx` is inert now and kept only so callers need not change in
//  lockstep. It used to widen a gap between the monitor and the drive row for
//  the input-mode chrome to sit in, by sliding the drives forward and
//  re-solving. There is no such gap to widen any more: the monitor STANDS ON
//  the drives and every front face shares one plane, so the two are adjacent
//  by construction. The input row needs a home of its own rather than a seam
//  to hide in.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DeskSceneLayout::Compute (const RECT             & viewportPx,
                                  UINT                     dpi,
                                  int                      driveCount,
                                  const DeskSceneMetrics & metrics,
                                  DeskSceneComposition   & out,
                                  int                      reservedGapPx,
                                  const DeskSceneView    & view)
{
    HRESULT   hr = S_OK;



    hr = SolveComposition (viewportPx, dpi, driveCount, metrics, kDriveDeskGapMm, out, view);

    (void) reservedGapPx;

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::ComputeSliding
//
//  The devices take no part in the framing, so the monitor is exactly where
//  the monitor-only solve puts it at every point of the slide, and only the
//  drives and the recorder move.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DeskSceneLayout::ComputeSliding (const RECT             & viewportPx,
                                         UINT                     dpi,
                                         int                      driveCount,
                                         const DeskSceneMetrics & metrics,
                                         float                    slideProgress,
                                         int                      slideClearPx,
                                         DeskSceneComposition   & out,
                                         const DeskSceneView    & view,
                                         const DeskDockHover    & dock)
{
    return SolveComposition (viewportPx, dpi, driveCount, metrics, kDriveDeskGapMm, out, view,
                             std::clamp (slideProgress, 0.0f, 1.0f), std::max (slideClearPx, 0), dock);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::GetBoxTanRange
//
//  Widens [ioLo, ioHi] by the view-space tangent (x or y, by `axis`, over
//  depth) of each corner of a model box, raised by `offsetMm` in world Y.
//  Returns false when a corner is at or behind the near plane, where the
//  tangent has no meaning.
//
////////////////////////////////////////////////////////////////////////////////

bool DeskSceneLayout::GetBoxTanRange (const float    view[16],
                                      const float    world[16],
                                      const float    boxMin[3],
                                      const float    boxMax[3],
                                      float          offsetMm,
                                      int            axis,
                                      float        & ioLo,
                                      float        & ioHi)
{
    for (int corner = 0; corner < 8; corner++)
    {
        float   pt[3]      = { (corner & 1) ? boxMax[0] : boxMin[0],
                               (corner & 2) ? boxMax[1] : boxMin[1],
                               (corner & 4) ? boxMax[2] : boxMin[2] };
        float   worldPt[3] = {};
        float   viewPt[3]  = {};
        float   depth      = 0.0f;

        if (!SceneCamera::TransformPoint (world, pt, worldPt))
        {
            return false;
        }

        worldPt[1] += offsetMm;

        if (!SceneCamera::TransformPoint (view, worldPt, viewPt))
        {
            return false;
        }

        depth = -viewPt[2];

        if (depth <= kNearMm)
        {
            return false;
        }

        ioLo = std::min (ioLo, viewPt[axis] / depth);
        ioHi = std::max (ioHi, viewPt[axis] / depth);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::GetSlideTanRange
//
//  The tangent range, along `axis`, the sliding drives and recorder cover when
//  raised by `offsetMm` (negative lowers them).
//
////////////////////////////////////////////////////////////////////////////////

bool DeskSceneLayout::GetSlideTanRange (const DeskSceneComposition  & comp,
                                        const DeskSceneMetrics      & metrics,
                                        int                           driveCount,
                                        float                         offsetMm,
                                        int                           axis,
                                        float                       & outLo,
                                        float                       & outHi)
{
    bool  ok = true;



    outLo = FLT_MAX;
    outHi = -FLT_MAX;

    for (int i = 0; i < driveCount && ok; i++)
    {
        ok = GetBoxTanRange (comp.view, comp.driveWorld[i], metrics.driveMin, metrics.driveMax, offsetMm, axis, outLo, outHi);
    }

    if (ok && comp.hasRecorder != 0)
    {
        ok = GetBoxTanRange (comp.view, comp.recorderWorld, metrics.recorderMin, metrics.recorderMax, offsetMm, axis, outLo, outHi);
    }

    for (int i = 0; ok && i < comp.extraCount; i++)
    {
        ok = comp.extraDocked[i] == 0 ||
             GetBoxTanRange (comp.view, comp.extraWorld[i], metrics.extras[i].min, metrics.extras[i].max, offsetMm, axis, outLo, outHi);
    }

    return ok;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::FitSlideDevices
//
//  When the row is wider than `limitTanX` allows, every sliding device is
//  scaled down uniformly about the row's back-bottom center (`pivotX`, the
//  desk, `pivotZ`), so the backs stay just in front of the monitor and the
//  row stays centered and on the desk. A few passes, because the tangent of a
//  point is not exactly linear in the scale.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::FitSlideDevices (DeskSceneComposition  & comp,
                                       const DeskSceneMetrics & metrics,
                                       int                      driveCount,
                                       float                    limitTanX,
                                       float                    pivotX,
                                       float                    pivotZ)
{
    constexpr int  kFitPasses = 3;



    for (int pass = 0; pass < kFitPasses; pass++)
    {
        float  lo     = 0.0f;
        float  hi     = 0.0f;
        float  extent = 0.0f;
        float  factor = 0.0f;



        if (!GetSlideTanRange (comp, metrics, driveCount, 0.0f, 0, lo, hi))
        {
            return;
        }

        extent = std::max (-lo, hi);

        if (extent <= limitTanX)
        {
            return;
        }

        factor = limitTanX / extent;

        ScaleSlideDevices (comp, driveCount, factor, pivotX, pivotZ);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::ScaleSlideDevices
//
//  Scales every sliding device uniformly about (`pivotX`, the desk, `pivotZ`):
//  the axes of each world matrix shrink, and each translation moves toward
//  the pivot by the same factor.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::ScaleSlideDevices (DeskSceneComposition & comp,
                                         int                    driveCount,
                                         float                  factor,
                                         float                  pivotX,
                                         float                  pivotZ)
{
    constexpr int  kAxisCells = 12;   // rows 0-2 of the matrix, the scaled axes



    // Below -1 are the extra drives, -1 the recorder, and from 0 the drives.
    for (int i = -1 - comp.extraCount; i < driveCount; i++)
    {
        float  * world = (i < -1) ? comp.extraWorld[-2 - i] : (i < 0) ? comp.recorderWorld : comp.driveWorld[i];



        if ((i == -1 && comp.hasRecorder == 0) || (i < -1 && comp.extraDocked[-2 - i] == 0))
        {
            continue;
        }

        for (int cell = 0; cell < kAxisCells; cell++)
        {
            world[cell] *= factor;
        }

        world[12]  = pivotX + (world[12] - pivotX) * factor;
        world[13] *= factor;
        world[14]  = pivotZ + (world[14] - pivotZ) * factor;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::PlaceSlidingDevices
//
//  The dock for a sliding composition, on the desk: the Disk II drives, then
//  the other floppy drives, then the recorder, side by side in one row with
//  their backs kSlideMonitorGapMm in front of the monitor's frontmost point,
//  so no part of a device is ever inside the monitor. The row is then
//  centered under the monitor. The hard disks are in their desk spots, not in
//  the dock. A drive that is not drawn has no gap in the row. SlideDevices
//  scales and raises the row afterward.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::PlaceSlidingDevices (const DeskSceneMetrics & metrics,
                                           int                      driveCount,
                                           DeskSceneComposition   & out)
{
    float  driveW      = metrics.driveMax[0] - metrics.driveMin[0];
    float  forwardMm   = -metrics.monitorMin[1] + kSlideMonitorGapMm + metrics.driveMax[1];
    float  frontZ      = forwardMm - metrics.driveFrontY;
    float  x           = 0.0f;
    float  rowRight    = 0.0f;
    float  shiftX      = 0.0f;
    bool   hasDocked   = false;



    for (int i = 0; i < driveCount; i++)
    {
        MakeDeviceWorld (x - metrics.driveMin[0], 0.0f, forwardMm, 1.0f, out.driveWorld[i]);
        x += (metrics.driveHidden[i] == 0) ? driveW + kDriveGapMm : 0.0f;
    }

    for (int i = 0; i < metrics.extraCount; i++)
    {
        const DeskExtraMetrics  & extra = metrics.extras[i];

        if (!IsDockedExtra (extra))
        {
            continue;
        }

        MakeDeviceWorld (x - extra.min[0], -extra.min[2], frontZ, 1.0f, out.extraWorld[i]);
        out.extraDocked[i] = 1;
        out.extraCount     = metrics.extraCount;
        x                 += (extra.max[0] - extra.min[0]) + kDriveGapMm;
        hasDocked          = true;
    }

    if (driveCount <= 0 && !hasDocked && !metrics.hasRecorder)
    {
        return;
    }

    // The recorder's left edge is kRecorderGapMm right of the row's.
    rowRight = (x > 0.0f) ? x - kDriveGapMm : -kRecorderGapMm;

    if (metrics.hasRecorder)
    {
        SceneBounds  row;

        row.deviceMax[0] = rowRight;
        PlaceRecorder (metrics, frontZ, row, out);
        rowRight = row.deviceMax[0];
    }

    shiftX = -rowRight * 0.5f;

    for (int i = 0; i < driveCount; i++)
    {
        out.driveWorld[i][12] += shiftX;
    }

    out.recorderWorld[12] += shiftX;

    for (int i = 0; i < out.extraCount; i++)
    {
        out.extraWorld[i][12] += (out.extraDocked[i] != 0) ? shiftX : 0.0f;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::SlideDevices
//
//  Scales the placed devices so their fronts look the monitor's size, then by
//  `trueSizeShare`, shrinks the row further if it is wider than the frame,
//  then finds how far they have to be lowered to sit wholly under the frame,
//  and the offset that puts the bottom of their fronts `slideClearPx` above
//  the frame's bottom edge: up from the desk or down below it, so they rise no
//  farther into the picture than that. The slide runs between the two. At 0
//  they are left out, so nothing is drawn or hit-tested below the frame.
//  Returns the drive count left in the composition.
//
//  Their fronts are nearer the eye than the monitor's, so they are scaled by
//  (D - gap) / (D + depth), D the eye's distance to the monitor's front:
//  then a front face projects at the monitor's scale. The pivot is the row's
//  back edge, so the backs stay just in front of the monitor. `fittedShare`
//  shrinks the fitted row further, about the same pivot; `centerXMm` is the x
//  the row is centered on.
//
////////////////////////////////////////////////////////////////////////////////

int DeskSceneLayout::SlideDevices (DeskSceneComposition   & out,
                                   const DeskSceneMetrics & metrics,
                                   int                      driveCount,
                                   float                    eyeDistMm,
                                   float                    tanHalfX,
                                   float                    tanHalfY,
                                   int                      viewportH,
                                   float                    slideProgress,
                                   int                      slideClearPx,
                                   float                    centerXMm,
                                   float                    trueSizeShare,
                                   float                    fittedShare)
{
    float  backZ    = -metrics.monitorMin[1] + kSlideMonitorGapMm;
    float  depthMm  = metrics.driveMax[1] - metrics.driveMin[1];
    float  clearTan = (float) slideClearPx * 2.0f * tanHalfY / (float) std::max (viewportH, 1);
    float  hideMm   = 0.0f;
    float  liftMm   = 0.0f;
    float  offsetMm = 0.0f;



    // PlaceSlidingDevices centers the row on x 0, the monitor's center; the
    // camera may aim elsewhere (fullscreen aims at the glass), so the row is
    // moved under the camera first.
    for (int i = 0; i < driveCount; i++)
    {
        out.driveWorld[i][12] += centerXMm;
    }

    out.recorderWorld[12] += centerXMm;

    for (int i = 0; i < out.extraCount; i++)
    {
        out.extraWorld[i][12] += (out.extraDocked[i] != 0) ? centerXMm : 0.0f;
    }

    out.dockFullScale = (eyeDistMm > depthMm) ? (eyeDistMm - kSlideMonitorGapMm) / (eyeDistMm + depthMm) : 1.0f;

    if (eyeDistMm > depthMm)
    {
        ScaleSlideDevices (out, driveCount, out.dockFullScale, centerXMm, backZ);
    }

    ScaleSlideDevices (out, driveCount, trueSizeShare, centerXMm, backZ);
    FitSlideDevices   (out, metrics, driveCount, tanHalfX * kSlideFitMargin, centerXMm, backZ);
    ScaleSlideDevices (out, driveCount, fittedShare,   centerXMm, backZ);

    hideMm   = SolveSlideOffset (out, metrics, driveCount, -1.0f, -tanHalfY);
    out.dockFloorTan = -tanHalfY + clearTan;

    liftMm   = SolveFloorOffset (out, metrics, driveCount, out.dockFloorTan);
    offsetMm = -hideMm + slideProgress * (hideMm + liftMm);

    for (int i = 0; i < driveCount; i++)
    {
        out.driveWorld[i][13] += offsetMm;
    }

    out.recorderWorld[13] += offsetMm;

    for (int i = 0; i < out.extraCount; i++)
    {
        out.extraWorld[i][13] += (out.extraDocked[i] != 0) ? offsetMm : 0.0f;
    }

    // Down, the dock is not drawn; the hard disks on the desk are.
    if (slideProgress <= 0.0f)
    {
        driveCount      = 0;
        out.hasRecorder = 0;

        for (int i = 0; i < out.extraCount; i++)
        {
            out.extraHidden[i] = (out.extraDocked[i] != 0) ? 1 : out.extraHidden[i];
        }
    }

    out.driveCount = driveCount;

    return driveCount;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::GetNearFarDepth
//
//  Widens [ioNear, ioFar] by the distance in front of the eye of each corner
//  of a model box.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::GetNearFarDepth (const float    view[16],
                                       const float    world[16],
                                       const float    boxMin[3],
                                       const float    boxMax[3],
                                       float        & ioNear,
                                       float        & ioFar)
{
    for (int corner = 0; corner < 8; corner++)
    {
        float   pt[3]      = { (corner & 1) ? boxMax[0] : boxMin[0],
                               (corner & 2) ? boxMax[1] : boxMin[1],
                               (corner & 4) ? boxMax[2] : boxMin[2] };
        float   worldPt[3] = {};
        float   viewPt[3]  = {};



        if (SceneCamera::TransformPoint (world, pt, worldPt) && SceneCamera::TransformPoint (view, worldPt, viewPt))
        {
            ioNear = std::min (ioNear, -viewPt[2]);
            ioFar  = std::max (ioFar, -viewPt[2]);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::BringDockForward
//
//  The dock is just in front of the monitor, where the keyboard of an Apple
//  /// is. Each docked device is moved straight toward the eye, and made
//  smaller to match, until the whole dock is nearer than the machine: on the
//  screen it is the same size in the same place, and in front of the keys at
//  every turn of the desk.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::BringDockForward (DeskSceneComposition   & out,
                                        const DeskSceneMetrics & metrics,
                                        int                      driveCount,
                                        const float              eye[3])
{
    float  machineNear = FLT_MAX;
    float  machineFar  = 0.0f;
    float  dockNear    = FLT_MAX;
    float  dockFar     = 0.0f;
    float  scale       = 1.0f;
    float  toEye[16]   = {};



    for (int i = 0; i < out.extraCount; i++)
    {
        const DeskExtraMetrics  & extra = metrics.extras[i];

        if (out.extraDocked[i] != 0)
        {
            GetNearFarDepth (out.view, out.extraWorld[i], extra.min, extra.max, dockNear, dockFar);
        }
        else if (extra.spot == DeskDriveSpot::UnderMonitor)
        {
            GetNearFarDepth (out.view, out.extraWorld[i], extra.min, extra.max, machineNear, machineFar);
        }
    }

    for (int i = 0; i < driveCount; i++)
    {
        GetNearFarDepth (out.view, out.driveWorld[i], metrics.driveMin, metrics.driveMax, dockNear, dockFar);
    }

    if (out.hasRecorder != 0)
    {
        GetNearFarDepth (out.view, out.recorderWorld, metrics.recorderMin, metrics.recorderMax, dockNear, dockFar);
    }

    if (machineNear >= dockFar)
    {
        return;
    }

    scale = std::max (machineNear * kDockForwardMargin / dockFar, kMinDockForwardScale);

    toEye[0]  = scale;
    toEye[5]  = scale;
    toEye[10] = scale;
    toEye[15] = 1.0f;
    toEye[12] = eye[0] * (1.0f - scale);
    toEye[13] = eye[1] * (1.0f - scale);
    toEye[14] = eye[2] * (1.0f - scale);

    for (int i = 0; i < driveCount; i++)
    {
        ApplyWorld (toEye, out.driveWorld[i]);
    }

    if (out.hasRecorder != 0)
    {
        ApplyWorld (toEye, out.recorderWorld);
    }

    for (int i = 0; i < out.extraCount; i++)
    {
        if (out.extraDocked[i] != 0)
        {
            ApplyWorld (toEye, out.extraWorld[i]);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::ApplyWorld
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::ApplyWorld (const float transform[16], float ioWorld[16])
{
    float  moved[16] = {};



    SceneCamera::Mul44 (ioWorld, transform, moved);
    memcpy (ioWorld, moved, sizeof (moved));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::MagnifyDock
//
//  Each docked device grows about its back-bottom center, so its back is
//  clear of the monitor and its base is on the desk, by an amount that falls
//  off with its distance from the pointer. The row is then laid out again
//  with the grown widths, shifted so the point under the pointer is under it
//  after the change. The magnification is computed from the pointer's place
//  in the row at rest, so the pointer is over the same device as the row
//  grows. A device grows at most to kDockMostOfFullSize of dockFullScale, its
//  true size. A dock with one device grows it in place, whatever part of it
//  the pointer is over. A grown device extends further toward the viewer and
//  lower on screen, so the row is then raised until it is in the frame
//  again. A device grown about its front stays where it is on screen, so it
//  isn't raised.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::MagnifyDock (DeskSceneComposition   & out,
                                   const DeskSceneMetrics & metrics,
                                   int                      driveCount,
                                   const DeskDockHover    & dock,
                                   float                    tanHalfX,
                                   const RECT             & viewportPx,
                                   DockPivot                pivot)
{
    std::vector<DockItem>                 items;
    std::vector<std::array<float, 16>>    rest;
    std::vector<DxuiMagnifiedItem>        row;
    std::vector<std::pair<float, float>>  edges;
    float                                 halfW     = (float) (viewportPx.right - viewportPx.left) * 0.5f;
    float                                 pointer   = 0.0f;
    float                                 reach     = 0.0f;
    float                                 pointerX  = 0.0f;
    float                                 lift      = 0.0f;
    float                                 liftA     = 0.0f;
    float                                 liftB     = 0.0f;
    float                                 centerA   = 0.0f;
    float                                 centerB   = 0.0f;
    size_t                                k         = 0;
    size_t                                nearest   = 0;



    if (dock.strength <= 0.0f || dock.pointerPx < 0.0f || halfW <= 0.0f || tanHalfX <= 0.0f)
    {
        return;
    }

    for (int i = 0; i < driveCount; i++)
    {
        if (metrics.driveHidden[i] == 0)
        {
            items.push_back ({ out.driveWorld[i], metrics.driveMin, metrics.driveMax });
        }
    }

    for (int i = 0; i < out.extraCount; i++)
    {
        if (out.extraDocked[i] != 0 && out.extraHidden[i] == 0)
        {
            items.push_back ({ out.extraWorld[i], metrics.extras[i].min, metrics.extras[i].max });
        }
    }

    if (out.hasRecorder != 0)
    {
        items.push_back ({ out.recorderWorld, metrics.recorderMin, metrics.recorderMax });
    }

    if (items.empty())
    {
        return;
    }

    // Each device's span in world x, and the view tangents of its front
    // corners, which place its edges on screen.
    for (DockItem & item : items)
    {
        float  s = item.world[0];

        item.x0 = item.world[12] + s * item.lo[0];
        item.w  = s * (item.hi[0] - item.lo[0]);
        reach  += item.w;

        for (float edgeX : { item.x0, item.x0 + item.w })
        {
            float  pt[3]     = { edgeX, item.world[13] + s * item.lo[2], item.world[14] - s * item.lo[1] };
            float  viewPt[3] = {};

            if (SceneCamera::TransformPoint (out.view, pt, viewPt) && viewPt[2] < 0.0f)
            {
                edges.push_back ({ viewPt[0] / -viewPt[2], edgeX });
            }
        }
    }

    std::sort (items.begin(), items.end(), [] (const DockItem & a, const DockItem & b) { return a.x0 < b.x0; });
    std::sort (edges.begin(), edges.end());

    if (edges.size() < 2)
    {
        return;
    }

    reach = reach / (float) items.size() * kDockReachWidths;

    // The pointer's world x on the row at rest: between the two device edges
    // it lies between on screen, or past an end at the end's slope.
    pointer = ((dock.pointerPx - (float) viewportPx.left) - halfW) / halfW * tanHalfX;

    while (k + 2 < edges.size() && pointer > edges[k + 1].first)
    {
        k++;
    }

    {
        float  span = edges[k + 1].first - edges[k].first;
        float  t    = (span > 0.0f) ? (pointer - edges[k].first) / span : 0.0f;

        pointerX = edges[k].second + (edges[k + 1].second - edges[k].second) * t;
    }

    if (items.size() == 1)
    {
        pointerX = items[0].x0 + items[0].w * 0.5f;
    }

    for (const DockItem & item : items)
    {
        float  most = (item.world[0] > 0.0f) ? std::max (1.0f, out.dockFullScale * kDockMostOfFullSize / item.world[0]) : 1.0f;

        row.push_back ({ item.x0, item.w, most });
        rest.push_back ({});
        std::copy (item.world, item.world + 16, rest.back().begin());
    }

    if (pivot == DockPivot::Front)
    {
        GrowDock (items, rest, row, pointerX, dock.strength, reach, pivot);
        return;
    }

    // The lift is solved with the pointer at the centers of the devices on
    // either side of it and blended between them by the pointer's place.
    // Solved for the pointer itself, the lift fell between two devices,
    // where neither is fully grown, and rose again at the next, so the row
    // bounced as the pointer crossed it.
    while (nearest + 1 < row.size() && pointerX >= row[nearest + 1].left + row[nearest + 1].width * 0.5f)
    {
        nearest++;
    }

    centerA = row[nearest].left + row[nearest].width * 0.5f;
    centerB = (nearest + 1 < row.size()) ? row[nearest + 1].left + row[nearest + 1].width * 0.5f : centerA;

    GrowDock (items, rest, row, centerA, dock.strength, reach, pivot);
    liftA = SolveSlideOffset (out, metrics, driveCount, 1.0f, out.dockFloorTan);

    GrowDock (items, rest, row, centerB, dock.strength, reach, pivot);
    liftB = SolveSlideOffset (out, metrics, driveCount, 1.0f, out.dockFloorTan);

    lift = (centerB > centerA) ? liftA + (liftB - liftA) * std::clamp ((pointerX - centerA) / (centerB - centerA), 0.0f, 1.0f) : liftA;

    GrowDock (items, rest, row, pointerX, dock.strength, reach, pivot);

    for (DockItem & item : items)
    {
        item.world[13] += lift;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::GrowDock
//
//  The gaps grow with the devices beside them, and the row is moved so the
//  point under the pointer is under it again.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::GrowDock (std::vector<DockItem>                     & items,
                                const std::vector<std::array<float, 16>>  & rest,
                                const std::vector<DxuiMagnifiedItem>      & row,
                                float                                       pointerX,
                                float                                       strength,
                                float                                       reach,
                                DockPivot                                   pivot)
{
    std::vector<DxuiMagnifiedSpan>  spans (row.size());
    DxuiMagnifiedRow::Options       options;



    options.reach  = reach;
    options.anchor = DxuiMagnifiedRow::Anchor::Pointer;
    options.gaps   = DxuiMagnifiedRow::Gaps::Grow;

    DxuiMagnifiedRow::Lay (row, pointerX, strength, options, spans);

    for (size_t i = 0; i < items.size(); i++)
    {
        DockItem &  item    = items[i];
        float       s       = 0.0f;
        float       bottomY = 0.0f;
        float       pivotY  = (pivot == DockPivot::Front) ? item.lo[1] : item.hi[1];
        float       pivotZ  = 0.0f;
        float       grown   = 0.0f;

        std::copy (rest[i].begin(), rest[i].end(), item.world);

        s       = item.world[0];
        bottomY = item.world[13] + s * item.lo[2];
        pivotZ  = item.world[14] - s * pivotY;
        grown   = s * spans[i].scale;

        item.world[0]  = grown;
        item.world[6]  = -grown;
        item.world[9]  = grown;
        item.world[12] = spans[i].left - grown * item.lo[0];
        item.world[13] = bottomY - grown * item.lo[2];
        item.world[14] = pivotZ + grown * pivotY;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::HideDrive
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::HideDrive (DeskSceneComposition & out, int drive)
{
    memset (out.driveWorld[drive], 0, sizeof (out.driveWorld[drive]));
    memset (out.driveLabelWorld[drive], 0, sizeof (out.driveLabelWorld[drive]));

    out.driveRectPx[drive]  = {};
    out.driveLabelPx[drive] = {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::ProjectDeviceRects
//
//  The drives' and the recorder's screen bounds, which are the tooltip
//  anchors and drag-drop targets, and each drive's label anchor: its
//  front-bottom center, one FIXED model point rather than the box's swelling
//  projected bounds.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::ProjectDeviceRects (DeskSceneComposition   & out,
                                          const DeskSceneMetrics & metrics,
                                          int                      driveCount,
                                          const RECT             & viewportPx)
{
    for (int i = 0; i < driveCount; i++)
    {
        float  anchor[3]  = { (metrics.driveMin[0] + metrics.driveMax[0]) * 0.5f, metrics.driveMin[1], metrics.driveMin[2] };
        float  worldPt[3] = {};
        float  px[2]      = {};



        if (i < 2 && metrics.driveHidden[i] != 0)
        {
            HideDrive (out, i);
            continue;
        }

        ProjectModelBox (out.driveWorld[i], metrics.driveMin, metrics.driveMax, out.viewProj, viewportPx, out.driveRectPx[i]);

        if (out.driveRectPx[i].right > out.driveRectPx[i].left &&
            SceneCamera::TransformPoint (out.driveWorld[i], anchor, worldPt) &&
            SceneCamera::ProjectToScreen (out.viewProj, worldPt, viewportPx, px))
        {
            out.driveLabelPx[i].x = (LONG) std::lround (px[0]);
            out.driveLabelPx[i].y = (LONG) std::lround (px[1]);

            out.driveLabelWorld[i][0] = worldPt[0];
            out.driveLabelWorld[i][1] = worldPt[1];
            out.driveLabelWorld[i][2] = worldPt[2];
        }
    }

    if (out.hasRecorder != 0)
    {
        ProjectModelBox (out.recorderWorld, metrics.recorderMin, metrics.recorderMax,
                         out.viewProj, viewportPx, out.recorderRectPx);
    }

    // A drive that is not drawn has no rect, so it is never hit.
    for (int i = 0; i < out.extraCount; i++)
    {
        out.extraRectPx[i] = {};

        if (out.IsExtraShown (i))
        {
            ProjectModelBox (out.extraWorld[i], metrics.extras[i].min, metrics.extras[i].max,
                             out.viewProj, viewportPx, out.extraRectPx[i]);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::GetSlideFrontTopPx
//
//  The screen y of the highest point of the devices' front faces: each
//  drive's and the recorder's front-top edge, both corners, projected. The
//  rest of each body, its lid running back into the scene, is left out, so
//  the result is where the faces a user points at begin. False when the
//  composition has no devices.
//
////////////////////////////////////////////////////////////////////////////////

bool DeskSceneLayout::GetSlideFrontTopPx (const DeskSceneComposition & comp,
                                          const DeskSceneMetrics     & metrics,
                                          LONG                       & outTopPx)
{
    float  topPx = FLT_MAX;



    // Below -1 are the extra drives, -1 the recorder, and from 0 the drives.
    for (int i = -1 - comp.extraCount; i < comp.driveCount; i++)
    {
        const float  * world  = (i < -1) ? comp.extraWorld[-2 - i] : (i < 0) ? comp.recorderWorld : comp.driveWorld[i];
        const float  * boxMin = (i < -1) ? metrics.extras[-2 - i].min : (i < 0) ? metrics.recorderMin : metrics.driveMin;
        const float  * boxMax = (i < -1) ? metrics.extras[-2 - i].max : (i < 0) ? metrics.recorderMax : metrics.driveMax;



        if ((i == -1 && comp.hasRecorder == 0) || (i < -1 && (comp.extraDocked[-2 - i] == 0 || comp.extraHidden[-2 - i] != 0)))
        {
            continue;
        }

        for (int side = 0; side < 2; side++)
        {
            float  pt[3]      = { side ? boxMax[0] : boxMin[0], boxMin[1], boxMax[2] };
            float  worldPt[3] = {};
            float  px[2]      = {};



            if (SceneCamera::TransformPoint (world, pt, worldPt) &&
                SceneCamera::ProjectToScreen (comp.viewProj, worldPt, comp.viewportPx, px))
            {
                topPx = std::min (topPx, px[1]);
            }
        }
    }

    if (topPx == FLT_MAX)
    {
        return false;
    }

    outTopPx = (LONG) std::floor (topPx);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::GetSlideBoundsPx
//
//  The union of the projected bounds of the devices that slide. A hard disk in
//  its desk spot doesn't slide, so it is left out.
//
////////////////////////////////////////////////////////////////////////////////

bool DeskSceneLayout::GetSlideBoundsPx (const DeskSceneComposition & comp, RECT & outBoundsPx)
{
    RECT  bounds = { LONG_MAX, LONG_MAX, LONG_MIN, LONG_MIN };



    // Below -1 are the extra drives, -1 the recorder, and from 0 the drives.
    for (int i = -1 - comp.extraCount; i < comp.driveCount; i++)
    {
        const RECT &  rect = (i < -1) ? comp.extraRectPx[-2 - i] : (i < 0) ? comp.recorderRectPx : comp.driveRectPx[i];



        if ((i == -1 && comp.hasRecorder == 0) || (i < -1 && (comp.extraDocked[-2 - i] == 0 || comp.extraHidden[-2 - i] != 0)) ||
            rect.right <= rect.left)
        {
            continue;
        }

        bounds.left   = std::min (bounds.left,   rect.left);
        bounds.top    = std::min (bounds.top,    rect.top);
        bounds.right  = std::max (bounds.right,  rect.right);
        bounds.bottom = std::max (bounds.bottom, rect.bottom);
    }

    if (bounds.left >= bounds.right)
    {
        return false;
    }

    outBoundsPx = bounds;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::GetBarShareUnderDevices
//
//  The devices travel much farther than the bar's height as they rise, so a
//  bar that rose with the slide's progress would be drawn over them. Following
//  their bottom edge instead, it comes up under them and ends fully up as they
//  stop.
//
////////////////////////////////////////////////////////////////////////////////

float DeskSceneLayout::GetBarShareUnderDevices (const DeskSceneComposition & comp,
                                                LONG                         boxBottomPx,
                                                int                          gapPx,
                                                int                          barHeightPx,
                                                float                        progress)
{
    RECT   bounds = {};
    float  share  = progress;



    if (barHeightPx > 0 && progress < 1.0f && GetSlideBoundsPx (comp, bounds))
    {
        share = std::clamp ((float) (boxBottomPx - bounds.bottom - gapPx) / (float) barHeightPx, 0.0f, 1.0f);
    }

    return share;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::SolveSlideOffset
//
//  The smallest distance, in millimeters, the sliding devices are moved along
//  world Y to put them past a vertical tangent. Moving down (`direction` -1),
//  their highest point ends at `limitTan` or below; moving up (+1), their
//  lowest point ends at it or above. Zero when that is true already, and
//  kMaxSlideDropMm when no distance in range satisfies it. A bisection: the
//  tangent of each point changes monotonically as the devices move.
//
////////////////////////////////////////////////////////////////////////////////

float DeskSceneLayout::SolveSlideOffset (const DeskSceneComposition  & comp,
                                         const DeskSceneMetrics      & metrics,
                                         int                           driveCount,
                                         float                         direction,
                                         float                         limitTan)
{
    constexpr int  kSearchSteps = 24;
    float          lo           = 0.0f;
    float          hi           = kMaxSlideDropMm;



    for (int step = -1; step < kSearchSteps; step++)
    {
        // The first pass tests zero, so devices already past the limit are
        // not moved by the bisection's last interval.
        float  dist    = (step < 0) ? 0.0f : (lo + hi) * 0.5f;
        float  tanLo   = 0.0f;
        float  tanHi   = 0.0f;
        bool   ok      = GetSlideTanRange (comp, metrics, driveCount, dist * direction, 1, tanLo, tanHi);
        bool   reached = ok && ((direction < 0.0f) ? (tanHi <= limitTan) : (tanLo >= limitTan));

        if (step < 0 && reached)
        {
            return 0.0f;
        }

        if (step < 0)
        {
            continue;
        }

        if (reached)
        {
            hi = dist;
        }
        else
        {
            lo = dist;
        }
    }

    return hi;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::SolveFloorOffset
//
//  The distance along world Y, up or down, that puts the sliding devices'
//  lowest point on `floorTan`. A bisection, as in SolveSlideOffset.
//
////////////////////////////////////////////////////////////////////////////////

float DeskSceneLayout::SolveFloorOffset (const DeskSceneComposition  & comp,
                                         const DeskSceneMetrics      & metrics,
                                         int                           driveCount,
                                         float                         floorTan)
{
    constexpr int  kSearchSteps = 24;
    float          lo           = -kMaxSlideDropMm;
    float          hi           = kMaxSlideDropMm;



    for (int step = 0; step < kSearchSteps; step++)
    {
        float  dist  = (lo + hi) * 0.5f;
        float  tanLo = 0.0f;
        float  tanHi = 0.0f;
        bool   ok    = GetSlideTanRange (comp, metrics, driveCount, dist, 1, tanLo, tanHi);

        if (ok && tanLo >= floorTan)
        {
            hi = dist;
        }
        else
        {
            lo = dist;
        }
    }

    return hi;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::ApplyViewTransform
//
//  Post-multiplies the projection by a clip-space zoom and shift:
//
//      x' = zoom * x + panX * w
//      y' = zoom * y + panY * w
//
//  Multiplying the pan by w is what makes it a CAMERA shift rather than a
//  skew -- the offset lands after the perspective divide, so near and far
//  geometry move together instead of shearing apart with depth.
//
//  z is untouched on purpose. Depth has to keep meaning what it meant or the
//  shadow maps, which are built against the same world, stop lining up with
//  what the camera sees.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::ApplyViewTransform (const DeskSceneView & view, float proj[16])
{
    int  row = 0;



    if (view.IsIdentity())
    {
        return;
    }

    for (row = 0; row < 4; row++)
    {
        float  x = proj[row * 4 + 0];
        float  y = proj[row * 4 + 1];
        float  w = proj[row * 4 + 3];

        proj[row * 4 + 0] = x * view.zoom + w * view.panX;
        proj[row * 4 + 1] = y * view.zoom + w * view.panY;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::ZoomViewAt
//
//  The pan solve falls out of the same mapping the projection uses:
//
//      ndc = zoom * u + pan          (u == the un-framed NDC of a point)
//
//  With the point's u fixed, a zoom by k makes the pan
//
//      pan' = c - k * (c - pan)
//
//  The whole desk is in view at the fitted size, so there is no detail to
//  zoom in on, and zooming out about the pointer would move the desk to one
//  side of the window.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::ZoomViewAt (DeskSceneView & view, float zoom, float ndcX, float ndcY)
{
    bool   isWhole = view.zoom <= 1.0f && zoom <= 1.0f;
    float  cx      = isWhole ? 0.0f : ndcX;
    float  cy      = isWhole ? 0.0f : ndcY;
    float  k       = (view.zoom > 0.0f) ? (zoom / view.zoom) : 1.0f;



    view.zoom = zoom;
    view.panX = cx - k * (cx - view.panX);
    view.panY = cy - k * (cy - view.panY);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::SceneBounds::Add
//
//  Adds a device's box in world space, and the ground its contact shadow
//  covers: `padSideMm` to each side and `padDepthMm` toward the viewer. A
//  shadow has no height, and the far side is behind the device.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::SceneBounds::Add (const float lo[3], const float hi[3], float padSideMm, float padDepthMm)
{
    DeviceBox  device = { { lo[0], lo[1], lo[2] }, { hi[0], hi[1], hi[2] } };
    DeviceBox  padded = { { lo[0] - padSideMm, lo[1], lo[2] }, { hi[0] + padSideMm, hi[1], hi[2] + padDepthMm } };



    for (int axis = 0; axis < 3; axis++)
    {
        deviceMin[axis] = std::min (deviceMin[axis], device.lo[axis]);
        deviceMax[axis] = std::max (deviceMax[axis], device.hi[axis]);
        sceneMin[axis]  = std::min (sceneMin[axis],  padded.lo[axis]);
        sceneMax[axis]  = std::max (sceneMax[axis],  padded.hi[axis]);
    }

    deviceBoxes.push_back (device);
    sceneBoxes.push_back  (padded);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::GetViewSpan
//
//  The boxes' extent in the frame, as tangents from the gaze, and how far
//  sideways the eye has to move to center them across it. A corner at or
//  behind the eye is skipped, since the near clip has that case.
//
//  The leftmost point at (xl, dl) and the rightmost at (xr, dr) are equally
//  far from the middle once (xr - s) / dr = -(xl - s) / dl.
//
////////////////////////////////////////////////////////////////////////////////

DeskSceneLayout::ViewSpan DeskSceneLayout::GetViewSpan (const float view[16], const std::vector<DeviceBox> & boxes)
{
    ViewSpan  span;
    float     leftX      = 0.0f;
    float     leftDepth  = 0.0f;
    float     rightX     = 0.0f;
    float     rightDepth = 0.0f;



    for (const DeviceBox & box : boxes)
    {
        for (int corner = 0; corner < 8; corner++)
        {
            float  pt[3]  = { (corner & 1) ? box.hi[0] : box.lo[0],
                              (corner & 2) ? box.hi[1] : box.lo[1],
                              (corner & 4) ? box.hi[2] : box.lo[2] };
            float  eye[3] = {};
            float  depth  = 0.0f;
            float  tanX   = 0.0f;
            float  tanY   = 0.0f;



            if (!SceneCamera::TransformPoint (view, pt, eye) || -eye[2] <= kNearMm)
            {
                continue;
            }

            depth = -eye[2];
            tanX  = eye[0] / depth;
            tanY  = eye[1] / depth;

            if (!span.isSeen || tanX < span.tanLo[0])
            {
                span.tanLo[0] = tanX;
                leftX         = eye[0];
                leftDepth     = depth;
            }

            if (!span.isSeen || tanX > span.tanHi[0])
            {
                span.tanHi[0] = tanX;
                rightX        = eye[0];
                rightDepth    = depth;
            }

            span.tanLo[1] = span.isSeen ? std::min (span.tanLo[1], tanY) : tanY;
            span.tanHi[1] = span.isSeen ? std::max (span.tanHi[1], tanY) : tanY;
            span.isSeen   = true;
        }
    }

    if (span.isSeen)
    {
        span.centerShiftMm = (rightX * leftDepth + leftX * rightDepth) / (leftDepth + rightDepth);
    }

    return span;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::ProjectBoxes
//
//  The bounds on screen of world space boxes. Empty when a corner doesn't
//  project.
//
////////////////////////////////////////////////////////////////////////////////

RECT DeskSceneLayout::ProjectBoxes (const std::vector<DeviceBox> & boxes, const float viewProj[16], const RECT & viewportPx)
{
    RECT   bounds   = {};
    float  pxMin[2] = { FLT_MAX, FLT_MAX };
    float  pxMax[2] = { -FLT_MAX, -FLT_MAX };



    for (const DeviceBox & box : boxes)
    {
        for (int corner = 0; corner < 8; corner++)
        {
            float  pt[3] = { (corner & 1) ? box.hi[0] : box.lo[0],
                             (corner & 2) ? box.hi[1] : box.lo[1],
                             (corner & 4) ? box.hi[2] : box.lo[2] };
            float  px[2] = {};



            if (!SceneCamera::ProjectToScreen (viewProj, pt, viewportPx, px))
            {
                return bounds;
            }

            pxMin[0] = std::min (pxMin[0], px[0]);
            pxMin[1] = std::min (pxMin[1], px[1]);
            pxMax[0] = std::max (pxMax[0], px[0]);
            pxMax[1] = std::max (pxMax[1], px[1]);
        }
    }

    bounds.left   = (LONG) std::floor (pxMin[0]);
    bounds.top    = (LONG) std::floor (pxMin[1]);
    bounds.right  = (LONG) std::ceil  (pxMax[0]);
    bounds.bottom = (LONG) std::ceil  (pxMax[1]);

    return bounds;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::SolveComposition
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DeskSceneLayout::SolveComposition (const RECT             & viewportPx,
                                           UINT                     dpi,
                                           int                      driveCount,
                                           const DeskSceneMetrics & metrics,
                                           float                    dropMm,
                                           DeskSceneComposition   & out,
                                           const DeskSceneView    & view,
                                           float                    slideProgress,
                                           int                      slideClearPx,
                                           const DeskDockHover    & dock)
{
    HRESULT           hr            = S_OK;
    bool              sliding       = slideProgress >= 0.0f;
    int               viewportW     = viewportPx.right - viewportPx.left;
    int               viewportH     = viewportPx.bottom - viewportPx.top;
    float             aspect        = 0.0f;
    float             tanHalfY      = std::tan (kFovY * 0.5f);
    float             tanHalfX      = 0.0f;
    float             monitorCx     = (metrics.monitorMin[0] + metrics.monitorMax[0]) * 0.5f;
    float             monitorW      = metrics.monitorMax[0] - metrics.monitorMin[0];
    float             driveW        = metrics.driveMax[0] - metrics.driveMin[0];
    float             driveCx       = (metrics.driveMin[0] + metrics.driveMax[0]) * 0.5f;
    float             glassCy       = 0.0f;
    float             eyeX          = 0.0f;
    float             eyeY          = 0.0f;
    float             eyeZ          = 0.0f;
    float             forwardMm     = 0.0f;
    float             monitorLiftMm = 0.0f;
    float             underTopMm    = 0.0f;
    std::vector<int>  under;
    int               driveUnder    = 0;
    float             monitorLo[3]  = {};
    float             monitorHi[3]  = {};
    SceneBounds       bounds;
    float             driveTx[2]    = {};



    out = {};

    CBRAEx (driveCount >= 0 && driveCount <= 2, E_INVALIDARG);
    CBRAEx (dpi > 0, E_INVALIDARG);

    BAIL_OUT_IF (viewportW <= 0 || viewportH <= 0, S_FALSE);   // EHM-ALLOW-SFALSE: minimized/zero viewport is a routine skip-this-frame state the caller tests for, not an error

    out.viewportPx = viewportPx;
    out.driveCount = driveCount;
    aspect         = (float) viewportW / (float) viewportH;
    tanHalfX       = tanHalfY * aspect;

    // Monitor: centered on x = 0, front at z = 0, standing ON the drives --
    // its feet land on their lids, so the whole stack is one solid.
    //
    // ...unless the drive's door RISES, and then the stack opens up by
    // exactly what the door needs. The //c's latch travels straight up out of
    // its notch and clears the lid; with the monitor sitting flat on that lid
    // the two share the same millimeters, and the forward clearance alone is
    // a near miss you have to trust rather than a gap you can see. Lifting by
    // the rise plus a margin buys back the gap in the axis the motion is
    // actually in.
    //
    // Sliding, the monitor stays on the desk and the drives are in front of
    // it, so there is no stack to lift it onto.
    //
    // What the drive plan put under the monitor, a hard disk or the Apple ///
    // and its ProFile, lifts it by its height instead, and then no drive is
    // under it.
    for (int i = 0; i < metrics.extraCount; i++)
    {
        if (metrics.extras[i].spot == DeskDriveSpot::UnderMonitor && (!sliding || !IsDockedExtra (metrics.extras[i])))
        {
            under.push_back (i);
        }
    }

    std::stable_sort (under.begin(), under.end(), [&metrics] (int a, int b) { return metrics.extras[a].level < metrics.extras[b].level; });

    driveUnder    = (under.empty() && metrics.driveSpot == DeskDriveSpot::UnderMonitor) ? driveCount : 0;
    monitorLiftMm = (driveUnder > 0 && !sliding) ? (metrics.driveMax[2] - metrics.driveMin[2]) : 0.0f;

    if (driveUnder > 0 && !sliding && metrics.driveDoorRiseMm > 0.0f)
    {
        monitorLiftMm += metrics.driveDoorRiseMm + kDoorRiseMarginMm;
    }

    for (int index : under)
    {
        monitorLiftMm += metrics.extras[index].max[2] - metrics.extras[index].min[2];
    }

    if (!under.empty())
    {
        monitorLiftMm -= GetSeatDropMm (metrics.extras[under.front()].model) + metrics.monitorMin[2];
    }

    MakeDeviceWorld (-monitorCx, monitorLiftMm, 0.0f, 1.0f, out.monitorWorld);

    // Drives: a forward row on the ground plane -- toward the viewer, so
    // they read below the monitor from the straight-ahead camera -- at the
    // band's placement scale. One drive centers; two flank the centerline
    // with a gap.
    // The period stack: the drives sit side by side on the desk and the
    // MONITOR SITS ON TOP OF THEM, which is how these desks were actually
    // built (and how the reference photos are stacked). Two arrangements
    // were tried and rejected first, both for the same reason -- where a
    // device stands decides how distorted it looks. In front of the monitor,
    // a Disk II a foot nearer the eye projects at twice the monitor's
    // apparent size and swamps the picture. Flanking it, the drives sit far
    // enough off-axis that the fov needed to contain them shows each one's
    // whole 220 mm flank and lid, which reads as a crazily elongated box.
    // Stacked under the monitor they are near the view axis and barely below
    // eye level, so the front face is what you see -- as in the photographs.
    //
    // Every front face sits in ONE plane, the monitor's FRAME: a stack whose
    // parts stand at different distances reads as an accident, and it costs
    // the scene depth for nothing -- the nearer part just looks oversized.
    //
    // The frame, NOT the monitor's frontmost point. This monitor's inner bezel
    // stands proud of its frame by design and the tube bulges past even that,
    // so measuring the mesh marched the drives most of an inch toward the
    // viewer -- out of the plane the stack is supposed to share. Each model
    // names its own frame plane; see DeskSceneModel::FrontPlaneY.
    driveTx[0] = (driveUnder == 2) ? -(driveW + kDriveGapMm) * 0.5f : 0.0f;
    driveTx[1] = (driveW + kDriveGapMm) * 0.5f;
    forwardMm  = metrics.driveFrontY - metrics.monitorFrontY;

    // ...except by whatever the drive's door needs to open. The shared
    // front plane is the rule and this is its one exception: a latch that
    // rises above the lid has the monitor in its way, and no amount of
    // coplanarity is worth a door that opens through the thing above it.
    forwardMm += metrics.driveDoorClearMm;

    // The monitor's front is over the front of what is below it. The Apple
    // ///'s face leans back, and the monitor is at the face's top edge, so the
    // machine and the drives beside it are that much farther forward.
    if (!under.empty())
    {
        forwardMm += GetSetBackMm (metrics.extras[under.front()].model);
    }

    (void) dropMm;

    for (int i = 0; i < driveUnder; i++)
    {
        MakeDeviceWorld (driveTx[i] - driveCx, 0.0f, forwardMm, 1.0f, out.driveWorld[i]);
    }

    // Scene bounds in world space: the monitor spans its model box remapped
    // (y_world from model z, z_world from -model y), drives likewise scaled
    // and shifted forward.
    monitorLo[0] = metrics.monitorMin[0] - monitorCx;
    monitorHi[0] = metrics.monitorMax[0] - monitorCx;
    monitorLo[1] = metrics.monitorMin[2] + monitorLiftMm;
    monitorHi[1] = metrics.monitorMax[2] + monitorLiftMm;
    monitorLo[2] = -metrics.monitorMax[1];
    monitorHi[2] = -metrics.monitorMin[1];

    // A device STANDING ON another device has no ground shadow to reserve
    // for: the monitor's would fall on the drive lids it sits on, hidden
    // behind the drives themselves. Reserving it anyway cost the frame a
    // wide band of empty floor on three sides for a shadow nobody can see.
    bounds.Add (monitorLo, monitorHi, (monitorLiftMm > 0.0f) ? 0.0f : metrics.monitorPadSideMm, (monitorLiftMm > 0.0f) ? 0.0f : metrics.monitorPadDepthMm);

    // Sliding, the drives and the recorder are excluded from the framing;
    // PlaceSlidingDevices puts them in front of the monitor afterward.
    for (int i = 0; i < driveUnder; i++)
    {
        float   dlo[3] = { metrics.driveMin[0] - driveCx + driveTx[i],
                           metrics.driveMin[2],
                           forwardMm - metrics.driveMax[1] };
        float   dhi[3] = { metrics.driveMax[0] - driveCx + driveTx[i],
                           metrics.driveMax[2],
                           forwardMm - metrics.driveMin[1] };



        if (!sliding)
        {
            bounds.Add (dlo, dhi, metrics.drivePadSideMm, metrics.drivePadDepthMm);
        }
    }

    // The devices under the monitor, centered on it. The bottom one's front is
    // in the drives' front plane, and one on top of it has its front at the
    // top of the bottom one's face. The bottom one's feet are on the desk.
    for (int index : under)
    {
        const DeskExtraMetrics  & extra = metrics.extras[index];
        float                     back  = (index == under.front()) ? 0.0f : GetSetBackMm (metrics.extras[under.front()].model);
        float                     tx    = -(extra.min[0] + extra.max[0]) * 0.5f;
        float                     tz    = forwardMm - metrics.driveFrontY - back;
        float                     drop  = (under.size() > 1 && index == under[1]) ? GetSeatDropMm (metrics.extras[under.front()].model) : 0.0f;
        float                     ty    = underTopMm - drop - extra.min[2];
        float                     lo[3] = { extra.min[0] + tx, extra.min[2] + ty, tz - extra.max[1] };
        float                     hi[3] = { extra.max[0] + tx, extra.max[2] + ty, tz - extra.min[1] };



        MakeDeviceWorld (tx, ty, tz, 1.0f, out.extraWorld[index]);
        out.extraCount = metrics.extraCount;
        underTopMm     = hi[1];

        bounds.Add (lo, hi);
    }

    // The stacks beside the monitor, the right one first so the recorder
    // lies outside it.
    // Sliding, only the hard disks stay in the stacks; the rest are docked.
    PlaceStack (metrics, DeskDriveSpot::RightStack, false, sliding ? 0 : driveCount - driveUnder, forwardMm, forwardMm - metrics.driveFrontY,
                bounds, out, sliding);

    // The cassette recorder joins both bounds, so the camera fit contains it
    // and its shadow exactly as it does the stack.
    if (metrics.hasRecorder && !sliding)
    {
        PlaceRecorder (metrics, forwardMm - metrics.driveFrontY, bounds, out);
    }

    PlaceStack (metrics, DeskDriveSpot::LeftStack, false, 0, forwardMm, forwardMm - metrics.driveFrontY,
                bounds, out, sliding);

    if (sliding)
    {
        PlaceSlidingDevices (metrics, driveCount, out);
    }

    // The camera looks at the glass center from slightly above (a person at
    // a desk), so top surfaces show and every device picks up its position's
    // parallax automatically. The straight-axis closed form seeds the
    // standoff; a few refine passes then project the actual scene corners
    // and tighten distance AND vertical aim until the scene fills the
    // viewport with just the contain margin -- without this the symmetric
    // frustum wastes the whole top margin on a bottom-heavy scene.
    glassCy = (metrics.glass.z0 + metrics.glass.z1) * 0.5f + monitorLiftMm;

    // The eye is PLACED, not solved: a seated person kViewingDistanceMm from
    // the monitor's front plane, sitting kEyeAboveMonitorTopMm above the
    // monitor's top, looking at the middle of the screen. Every perspective
    // in the frame follows from that one position. A tall stack raises the
    // monitor and not the person, so the eye stops at kMaxEyeAboveDeskMm.
    //
    // Center on everything on the desk, not on the monitor. The orbit pivot is
    // the middle of all the devices, so a scene with the recorder beside the
    // stack is turned as one group rather than about the monitor with the
    // recorder off to one side. The eye and the gaze start there and move
    // sideways until the devices are centered in the frame: the Apple ///'s
    // keyboard is much nearer the eye than a drive beside the machine, so the
    // middle of the desk isn't the middle of the picture.
    {
        float   midX      = (bounds.deviceMin[0] + bounds.deviceMax[0]) * 0.5f;
        float   midZ      = (bounds.deviceMin[2] + bounds.deviceMax[2]) * 0.5f;
        float   at[3]     = { midX, glassCy, 0.0f };
        float   eyeUp     = std::min (metrics.monitorMax[2] + monitorLiftMm + kEyeAboveMonitorTopMm, kMaxEyeAboveDeskMm);
        float   backOff   = 1.0f;
        float   fovY      = 0.0f;

        // Place the eye, solve the fov that shows the whole scene from there,
        // and correct two things per pass.
        //
        // The GAZE re-centers. A symmetric frustum aimed at the middle of the
        // screen has to reach from there down past the drives standing in
        // front of the desk, and then wastes exactly as much frame above the
        // monitor as it spent below -- most of the window empty. Tilting the
        // aim to the middle of what is actually there halves the fov needed
        // and fills the frame. The eye does not move: this is where the
        // person is looking, not where they are sitting.
        //
        // And if the fov still exceeds what anyone takes in at once, they
        // LEAN BACK. Moving the eye away along its own sight line is the
        // physical answer to "it does not all fit", and it keeps a
        // pathological viewport from turning the frame into a fisheye.
        for (int pass = 0; pass < kFitPasses; pass++)
        {
            float     eye[3] = { at[0], glassCy + (eyeUp - glassCy) * backOff, kViewingDistanceMm * backOff };
            ViewSpan  span;

            SceneCamera::LookAtRH (eye, at, out.view);

            // The only free variable is how much of that view the window
            // shows. Widening the fov never moves the camera, so the
            // geometry stays exact while the scene is fitted: for each corner
            // of each device in view space (right-handed, looking down -Z),
            // the half-tangents it demands are |x| / depth and |y| / depth.
            span = GetViewSpan (out.view, bounds.sceneBoxes);

            // Fit the tighter axis: a wide window is bounded by height, a
            // tall one by width.
            tanHalfY = std::max (std::max (std::abs (span.tanLo[1]), std::abs (span.tanHi[1])),
                                 std::max (std::abs (span.tanLo[0]), std::abs (span.tanHi[0])) / aspect) * kContainMargin;
            tanHalfX = tanHalfY * aspect;

            eyeX = eye[0];
            eyeY = eye[1];
            eyeZ = eye[2];

            if (tanHalfY > std::tan (kMaxFovY * 0.5f))
            {
                backOff *= tanHalfY / std::tan (kMaxFovY * 0.5f);
                continue;
            }

            // Tilt the gaze so the scene's vertical span sits centered, and
            // move the eye and the gaze sideways together so its horizontal
            // span does too, then re-solve. Converges in a pass or two; a
            // negligible correction means it already is centered.
            if (!span.isSeen)
            {
                break;
            }

            {
                float   midTan = (span.tanLo[1] + span.tanHi[1]) * 0.5f;

                if (std::abs (midTan) <= kFitTanTolerance && std::abs (span.centerShiftMm) <= kFitShiftToleranceMm)
                {
                    break;
                }

                at[0] += span.centerShiftMm;
                at[1] += midTan * kViewingDistanceMm * backOff;
            }
        }

        // Sliding: done here, against the unrotated view, so the orbit below
        // turns the devices with the monitor.
        if (sliding)
        {
            driveCount = SlideDevices (out, metrics, driveCount, eyeZ - (-metrics.monitorMin[1]),
                                       tanHalfX, tanHalfY, viewportH, slideProgress, slideClearPx, 0.0f,
                                       kWindowedSlideScale, 1.0f);

            MagnifyDock (out, metrics, driveCount, dock, tanHalfX, viewportPx);
        }

        // THE ORBIT ROTATES THE SCENE, NOT THE CAMERA. The eye stays in its
        // solved seat and the DEVICES turn about the gaze target -- yaw about
        // world up, pitch about the screen's horizontal through the same
        // point. On screen the two are the same turntable; under the LIGHTS
        // they are not. The room lights live at fixed world positions, so a
        // swinging camera kept every face lit exactly as it was and the whole
        // rotation read as a trick -- shadows frozen mid-turn. With the
        // models actually turning, the world matrices carry the rotation into
        // the lighting and the shadow passes for free, and the light falls
        // where the new pose says it should.
        //
        // The angles are the INVERSE of the eye swing they replace, so every
        // gesture keeps the direction it had: rotating the camera one way and
        // the world the other way are the same picture.
        //
        // The fov stays frontal, solved for the unrotated pose: re-solving
        // containment per angle would make the scene breathe as it spins,
        // which is worse than the cropping it prevents. At extreme angles the
        // answer is the zoom and pan the user already has.
        if (view.orbitYawRad != 0.0f || view.orbitPitchRad != 0.0f)
        {
            float  cy = std::cos (-view.orbitYawRad);
            float  sy = std::sin (-view.orbitYawRad);
            float  cp = std::cos (view.orbitPitchRad);
            float  sp = std::sin (view.orbitPitchRad);

            // RotY(-yaw) * RotX(+pitch), row-vector convention, then the
            // pivot subtracted and added back: p' = (p - pivot) * R + pivot.
            // The pivot is the middle of the devices at the height of the gaze,
            // so a turn spins the group about its center.
            float  pivot[3] = { midX, at[1], midZ };

            float  rot[16] =
            {
                cy,        sy * sp,        -sy * cp,       0.0f,
                0.0f,      cp,              sp,            0.0f,
                sy,        -cy * sp,        cy * cp,       0.0f,
                0.0f,      0.0f,            0.0f,          1.0f,
            };

            rot[12] = pivot[0] - (pivot[0] * rot[0] + pivot[1] * rot[4] + pivot[2] * rot[8]);
            rot[13] = pivot[1] - (pivot[0] * rot[1] + pivot[1] * rot[5] + pivot[2] * rot[9]);
            rot[14] = pivot[2] - (pivot[0] * rot[2] + pivot[1] * rot[6] + pivot[2] * rot[10]);

            {
                float  rotated[16] = {};

                SceneCamera::Mul44 (out.monitorWorld, rot, rotated);
                memcpy (out.monitorWorld, rotated, sizeof (rotated));

                for (int i = 0; i < out.driveCount; i++)
                {
                    SceneCamera::Mul44 (out.driveWorld[i], rot, rotated);
                    memcpy (out.driveWorld[i], rotated, sizeof (rotated));
                }

                if (out.hasRecorder != 0)
                {
                    SceneCamera::Mul44 (out.recorderWorld, rot, rotated);
                    memcpy (out.recorderWorld, rotated, sizeof (rotated));
                }

                for (int i = 0; i < out.extraCount; i++)
                {
                    SceneCamera::Mul44 (out.extraWorld[i], rot, rotated);
                    memcpy (out.extraWorld[i], rotated, sizeof (rotated));
                }
            }
        }

        // From behind, the machine hides the dock, as it does the monitor's
        // front.
        if (sliding && std::cos (view.orbitYawRad) * std::cos (view.orbitPitchRad) > 0.0f)
        {
            float  eye[3] = { eyeX, eyeY, eyeZ };

            BringDockForward (out, metrics, driveCount, eye);
        }

        fovY = std::clamp (2.0f * std::atan (tanHalfY), kMinFovY, kMaxFovY);

        SceneCamera::PerspectiveFovRH (fovY, aspect, kNearMm, kFarMm, out.proj);

        // The user's framing goes on HERE -- after the containment solve has
        // had its say and before anything is projected -- so every rect below
        // is measured through the same lens the scene is drawn through.
        ApplyViewTransform (view, out.proj);

        SceneCamera::Mul44            (out.view, out.proj, out.viewProj);
    }

    // The HARDWARE's projected footprint, for aspect-matched sizing (Ctrl+0
    // shrink-wraps the window around it). Deliberately the device boxes and
    // not the padded ones: wrapping the window around the contact shadows'
    // ground clearance surrounds the machine with a band of empty floor on the
    // two sides and the near edge.
    out.sceneRectPx = ProjectBoxes (bounds.deviceBoxes, out.viewProj, viewportPx);

    // Projected per-device bounds: each device's model box through its own
    // world matrix. The monitor rect is what the in-scene chrome (the
    // input-mode button row) lays out against.
    ProjectModelBox (out.monitorWorld, metrics.monitorMin, metrics.monitorMax,
                     out.viewProj, viewportPx, out.monitorRectPx);

    ProjectDeviceRects (out, metrics, driveCount, viewportPx);

    // Scene scale and the projected glass rect: the glass's on-screen
    // bounds against the 2D chrome's native 384 dp. All four glass corners
    // project (the downward gaze keystones the quad slightly), and the rect
    // is their bounding box at the monitor's front plane depth.
    {
        float   glassZ    = -metrics.glass.baseY;
        float   pxMin[2]  = { FLT_MAX, FLT_MAX };
        float   pxMax[2]  = { -FLT_MAX, -FLT_MAX };
        bool    projected = true;

        for (int corner = 0; corner < 4; corner++)
        {
            float   pt[3] = { (corner & 1) ? metrics.glass.x1 - monitorCx : metrics.glass.x0 - monitorCx,
                              (corner & 2) ? metrics.glass.z1 : metrics.glass.z0,
                              glassZ };
            float   px[2] = {};

            if (!SceneCamera::ProjectToScreen (out.viewProj, pt, viewportPx, px))
            {
                projected = false;
                break;
            }

            pxMin[0] = std::min (pxMin[0], px[0]);  pxMax[0] = std::max (pxMax[0], px[0]);
            pxMin[1] = std::min (pxMin[1], px[1]);  pxMax[1] = std::max (pxMax[1], px[1]);
        }

        if (projected)
        {
            float   nativeHPx = (float) kScreenNativeHDp * (float) dpi / 96.0f;

            out.sceneScale = (pxMax[1] - pxMin[1]) / nativeHPx;

            out.glassRectPx.left   = (LONG) std::floor (pxMin[0]);
            out.glassRectPx.top    = (LONG) std::floor (pxMin[1]);
            out.glassRectPx.right  = (LONG) std::ceil (pxMax[0]);
            out.glassRectPx.bottom = (LONG) std::ceil (pxMax[1]);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::PlaceRecorder
//
//  The cassette recorder lies flat on the desk to the right of the stack,
//  key end toward the viewer: its left edge kRecorderGapMm clear of whatever
//  the stack's right edge is (the monitor's or a drive's, whichever reaches
//  further), and its front kRecorderForwardMm ahead of the drives' front
//  plane. `frontZ` is that plane in world Z. Grows both bounds by it, the
//  scene bounds by its shadow's ground clearance as well.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::PlaceRecorder (const DeskSceneMetrics & metrics,
                                     float                    frontZ,
                                     SceneBounds            & bounds,
                                     DeskSceneComposition   & out)
{
    float   tx     = bounds.deviceMax[0] + kRecorderGapMm - metrics.recorderMin[0];
    float   tz     = frontZ + kRecorderForwardMm;
    float   lo[3]  = { metrics.recorderMin[0] + tx, metrics.recorderMin[2], tz - metrics.recorderMax[1] };
    float   hi[3]  = { metrics.recorderMax[0] + tx, metrics.recorderMax[2], tz - metrics.recorderMin[1] };



    MakeDeviceWorld (tx, 0.0f, tz, 1.0f, out.recorderWorld);
    out.hasRecorder = 1;

    bounds.Add (lo, hi, metrics.recorderPadSideMm, metrics.recorderPadDepthMm);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::IsDockedExtra
//
////////////////////////////////////////////////////////////////////////////////

bool DeskSceneLayout::IsDockedExtra (const DeskExtraMetrics & extra)
{
    return extra.model != DeskDriveModel::Apple3Body && DeskDrivePlan::GetClass (extra.model) == DeskDriveClass::Floppy;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::HasLabelsUnderDesk
//
//  Whether the drives' labels are at the bottom of the picture, so the window
//  needs room for them under the desk. The Apple ///'s keyboard is far in
//  front of the drives, and their labels are beside it.
//
////////////////////////////////////////////////////////////////////////////////

bool DeskSceneLayout::HasLabelsUnderDesk (const DeskSceneMetrics & metrics, int driveCount)
{
    std::span<const DeskExtraMetrics>  extras (metrics.extras, (size_t) metrics.extraCount);
    bool                               isApple3 = std::ranges::any_of (extras, [] (const DeskExtraMetrics & extra) { return extra.model == DeskDriveModel::Apple3Body; });



    return !isApple3 && (driveCount > 0 || !extras.empty());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::GetSetBackMm
//
//  How far behind a device's front the front of what is on top of it is. Only
//  the Apple ///'s face leans back.
//
////////////////////////////////////////////////////////////////////////////////

float DeskSceneLayout::GetSetBackMm (DeskDriveModel bottom)
{
    return (bottom == DeskDriveModel::Apple3Body) ? kApple3FaceTopYMm : 0.0f;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::GetSeatDropMm
//
//  How far below a device's highest point the feet of what is on top of it
//  are. Only the Apple /// has a lip at the front of its top.
//
////////////////////////////////////////////////////////////////////////////////

float DeskSceneLayout::GetSeatDropMm (DeskDriveModel bottom)
{
    return (bottom == DeskDriveModel::Apple3Body) ? kApple3LipMm : 0.0f;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::PlaceStack
//
//  A stack beside the devices placed so far, kRecorderGapMm clear of their
//  left or right edge: the extra drives with `spot`, or with `everyExtra`
//  all of them, and the first `driveCount` Disk II drives when their spot is
//  `spot`. Level 0 is on the desk and each level is on top of the one below,
//  each centered on the stack's column. Drives of one spot at one level stand
//  side by side, in the order given. The Disk II drives' fronts are at
//  `driveZ` and the extras' at `frontZ`, the drives' front plane. Grows both
//  bounds by the stack.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::PlaceStack (const DeskSceneMetrics & metrics,
                                  DeskDriveSpot            spot,
                                  bool                     everyExtra,
                                  int                      driveCount,
                                  float                    driveZ,
                                  float                    frontZ,
                                  SceneBounds            & bounds,
                                  DeskSceneComposition   & out,
                                  bool                     hardDisksOnly)
{
    struct Item
    {
        int            level;
        DeskDriveSpot  spot;
        float        * world;
        const float  * lo;
        const float  * hi;
        float          z;
        float          doorClearMm;
    };

    std::vector<Item>    items;
    std::vector<size_t>  rowEnds;
    std::vector<float>   rowWidths;
    float                rowW    = 0.0f;
    float                columnW = 0.0f;
    float                columnX = 0.0f;
    float                y       = 0.0f;
    float                backMm  = 0.0f;
    size_t               first   = 0;



    for (int i = 0; i < metrics.extraCount; i++)
    {
        if ((everyExtra || metrics.extras[i].spot == spot) && !(hardDisksOnly && IsDockedExtra (metrics.extras[i])))
        {
            items.push_back ({ metrics.extras[i].level, metrics.extras[i].spot, out.extraWorld[i], metrics.extras[i].min, metrics.extras[i].max, frontZ, metrics.extras[i].doorClearMm });
        }
    }

    for (int i = 0; i < driveCount && i < 2 && !everyExtra && metrics.driveSpot == spot; i++)
    {
        if (metrics.driveHidden[i] == 0)
        {
            items.push_back ({ metrics.driveLevel[i], spot, out.driveWorld[i], metrics.driveMin, metrics.driveMax, driveZ, metrics.driveDoorClearMm });
        }
    }

    if (items.empty())
    {
        return;
    }

    std::stable_sort (items.begin(), items.end(), [] (const Item & a, const Item & b) { return a.level < b.level; });

    // Drives of one spot at one level are a row, side by side, and the column
    // is as wide as the widest row.
    for (size_t i = 0; i < items.size(); i++)
    {
        bool  endsRow = i + 1 == items.size() || items[i + 1].level != items[i].level || items[i + 1].spot != items[i].spot;



        rowW += (i > first ? kDriveGapMm : 0.0f) + (items[i].hi[0] - items[i].lo[0]);

        if (endsRow)
        {
            rowEnds.push_back (i + 1);
            rowWidths.push_back (rowW);
            columnW = std::max (columnW, rowW);
            rowW    = 0.0f;
            first   = i + 1;
        }
    }

    columnX = (spot == DeskDriveSpot::RightStack) ? bounds.deviceMax[0] + kRecorderGapMm + columnW * 0.5f
                                                  : bounds.deviceMin[0] - kRecorderGapMm - columnW * 0.5f;

    first = 0;

    for (size_t row = 0; row < rowEnds.size(); row++)
    {
        float  left    = columnX - rowWidths[row] * 0.5f;
        float  rowTop  = y;
        float  rowBack = 0.0f;



        for (size_t i = first; i < rowEnds[row]; i++)
        {
            const Item  & item  = items[i];
            float         z     = item.z - backMm;
            float         tx    = left - item.lo[0];
            float         ty    = y - item.lo[2];
            float         lo[3] = { item.lo[0] + tx, y, z - item.hi[1] };
            float         hi[3] = { item.hi[0] + tx, y + (item.hi[2] - item.lo[2]), z - item.lo[1] };



            MakeDeviceWorld (tx, ty, z, 1.0f, item.world);
            rowTop  = std::max (rowTop, hi[1]);
            left    = hi[0] + kDriveGapMm;
            rowBack = std::max (rowBack, item.doorClearMm);

            bounds.Add (lo, hi);
        }

        y = rowTop;

        // A drive whose door rises sets whatever stands on it back, so the
        // door opens in front of it.
        backMm += rowBack;
        first   = rowEnds[row];
    }

    out.extraCount = metrics.extraCount;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::ProjectModelBox
//
//  A model box through its world matrix to its screen bounds. Leaves `outPx`
//  untouched when any corner fails to project.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::ProjectModelBox (const float    world[16],
                                       const float    boxMin[3],
                                       const float    boxMax[3],
                                       const float    viewProj[16],
                                       const RECT   & viewportPx,
                                       RECT         & outPx)
{
    float   pxMin[2] = { FLT_MAX, FLT_MAX };
    float   pxMax[2] = { -FLT_MAX, -FLT_MAX };



    for (int corner = 0; corner < 8; corner++)
    {
        float   pt[3]      = { (corner & 1) ? boxMax[0] : boxMin[0],
                               (corner & 2) ? boxMax[1] : boxMin[1],
                               (corner & 4) ? boxMax[2] : boxMin[2] };
        float   worldPt[3] = {};
        float   px[2]      = {};

        if (!SceneCamera::TransformPoint (world, pt, worldPt) ||
            !SceneCamera::ProjectToScreen (viewProj, worldPt, viewportPx, px))
        {
            return;
        }

        pxMin[0] = std::min (pxMin[0], px[0]);  pxMax[0] = std::max (pxMax[0], px[0]);
        pxMin[1] = std::min (pxMin[1], px[1]);  pxMax[1] = std::max (pxMax[1], px[1]);
    }

    outPx.left   = (LONG) std::floor (pxMin[0]);
    outPx.top    = (LONG) std::floor (pxMin[1]);
    outPx.right  = (LONG) std::ceil (pxMax[0]);
    outPx.bottom = (LONG) std::ceil (pxMax[1]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::SolvePictureStandoff
//
//  The band's boundary sampled at its corners AND its edge midpoints. The
//  midpoints are where the sag reaches furthest forward, and the required
//  distance grows with how far forward a point sits, so an edge's midpoint
//  needs a longer standoff than the corners on either side of it. Three
//  samples per edge is exact for a spherical sag rather than an
//  approximation: along any one edge the off-axis distance is constant and
//  the forward bulge peaks at the midpoint.
//
////////////////////////////////////////////////////////////////////////////////

float DeskSceneLayout::SolvePictureStandoff (const DeskSceneMetrics & metrics,
                                             const float              monitorWorld[16],
                                             int                      displayW,
                                             int                      displayH,
                                             float                    aspect)
{
    constexpr int   kEdgeSamples = 3;   // both ends and the middle
    float           monitorCx    = (metrics.monitorMin[0] + metrics.monitorMax[0]) * 0.5f;
    float           glassCx      = (metrics.glass.x0 + metrics.glass.x1) * 0.5f - monitorCx;
    float           glassCy      = (metrics.glass.z0 + metrics.glass.z1) * 0.5f;
    float           planeZ       = -metrics.glass.baseY;
    float           bandU0       = 0.0f;
    float           bandV0       = 0.0f;
    float           bandU1       = 1.0f;
    float           bandV1       = 1.0f;
    float           standoff     = 0.0f;



    CurvedDisplayMath::ComputePictureBand (metrics.glass, displayW, displayH,
                                           bandU0, bandV0, bandU1, bandV1);

    for (int iu = 0; iu < kEdgeSamples; iu++)
    {
        for (int iv = 0; iv < kEdgeSamples; iv++)
        {
            float   fu         = (float) iu / (float) (kEdgeSamples - 1);
            float   fv         = (float) iv / (float) (kEdgeSamples - 1);
            float   modelPt[3] = {};
            float   worldPt[3] = {};

            CurvedDisplayMath::ModelPointFromUv (metrics.glass,
                                                 bandU0 + fu * (bandU1 - bandU0),
                                                 bandV0 + fv * (bandV1 - bandV0),
                                                 modelPt);

            if (!SceneCamera::TransformPoint (monitorWorld, modelPt, worldPt))
            {
                continue;
            }

            standoff = std::max (standoff,
                                 SceneCamera::SolveContainStandoff (worldPt[0] - glassCx,
                                                                    worldPt[1] - glassCy,
                                                                    worldPt[2] - planeZ,
                                                                    kFovY, aspect));
        }
    }

    return standoff;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::GetDockRestScale
//
//  The scale of the first docked device at rest: a drive, else the recorder,
//  else a docked hard disk. Zero when nothing is docked.
//
////////////////////////////////////////////////////////////////////////////////

float DeskSceneLayout::GetDockRestScale (const DeskSceneComposition & comp, int driveCount)
{
    float  scale = 0.0f;



    if (driveCount > 0)
    {
        scale = comp.driveWorld[0][0];
    }
    else if (comp.hasRecorder != 0)
    {
        scale = comp.recorderWorld[0];
    }

    for (int i = 0; scale == 0.0f && i < comp.extraCount; i++)
    {
        if (comp.extraDocked[i] != 0 && comp.extraHidden[i] == 0)
        {
            scale = comp.extraWorld[i][0];
        }
    }

    return scale;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::ComputeGlassFill
//
//  The fullscreen camera. The monitor mounts exactly as in the windowed
//  composition, so the glass surface, the hit tester and the picture band all
//  keep working unchanged; only the camera distance differs, and it is the
//  CLOSEST distance that still shows the whole picture.
//
//  Closest means covering the viewport with the glass, which keeps the
//  monitor's case off screen. But the glass is only about 1.42:1 and the
//  raster nearly fills it, so covering a WIDER viewport crops the glass
//  vertically and the picture with it: on 16:9 that removed 14% of the
//  picture height, a dozen scanlines at each end, in text mode as well as
//  graphics. The cover distance is therefore a minimum rather than the
//  result. Up to about 3:2 the glass still covers the viewport as before;
//  beyond that the containment distance is longer and the camera sits back
//  far enough for the whole raster to fit.
//
//  What remains beside the tube is BLACK, not the monitor. The composition
//  sets `glassOnly` and DeskScene::RenderPlate skips the case, the bezel and
//  the lamp when it is set. Without that, the longer distance exposes a case
//  cropped at the top and bottom but not at the sides.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DeskSceneLayout::ComputeGlassFill (const RECT             & viewportPx,
                                           UINT                     dpi,
                                           int                      displayW,
                                           int                      displayH,
                                           const DeskSceneMetrics & metrics,
                                           DeskSceneComposition   & out,
                                           int                      driveCount,
                                           float                    slideProgress,
                                           int                      slideClearPx,
                                           const DeskDockHover    & dock)
{
    HRESULT           hr          = S_OK;
    int               viewportW   = viewportPx.right - viewportPx.left;
    int               viewportH   = viewportPx.bottom - viewportPx.top;
    float             monitorCx   = (metrics.monitorMin[0] + metrics.monitorMax[0]) * 0.5f;
    float             glassCx     = (metrics.glass.x0 + metrics.glass.x1) * 0.5f - monitorCx;
    float             glassCy     = (metrics.glass.z0 + metrics.glass.z1) * 0.5f;
    float             glassW      = metrics.glass.x1 - metrics.glass.x0;
    float             glassH      = metrics.glass.z1 - metrics.glass.z0;
    float             tanY        = std::tan (kFovY * 0.5f);
    float             aspect      = 0.0f;
    float             standoff    = 0.0f;
    float             halfWpx     = 0.0f;
    float             halfHpx     = 0.0f;
    float             nativeHPx   = 0.0f;
    DeskSceneMetrics  dockMetrics = metrics;



    out = {};

    CBRAEx (dpi > 0, E_INVALIDARG);
    CBRAEx (displayW > 0 && displayH > 0, E_INVALIDARG);

    BAIL_OUT_IF (viewportW <= 0 || viewportH <= 0, S_FALSE);   // EHM-ALLOW-SFALSE: minimized/zero viewport is a routine skip-this-frame state the caller tests for, not an error

    out.viewportPx = viewportPx;
    out.driveCount = 0;
    out.glassOnly  = 1;
    aspect         = (float) viewportW / (float) viewportH;

    MakeDeviceWorld (-monitorCx, 0.0f, 0.0f, 1.0f, out.monitorWorld);

    standoff = std::max (SceneCamera::SolveCoverStandoff (glassW, glassH, kFovY, aspect),
                         SolvePictureStandoff (metrics, out.monitorWorld, displayW, displayH, aspect));

    SceneCamera::SolveStraightOnCamera (glassCx, glassCy, -metrics.glass.baseY, standoff,
                                        kFovY, aspect, kNearMm, kFarMm,
                                        out.view, out.proj, out.viewProj);

    // Aimed at the glass rect's own center, so the rect projects centered and
    // square and needs no corner pass: its half-extents are the off-axis
    // distances over the frustum's span at the standoff. Clamped to the
    // viewport, because a covering glass extends past it and this rect
    // measures the CRT's room ON SCREEN.
    halfWpx = std::min ((float) viewportW * 0.5f,
                        (glassW * 0.5f) / (standoff * tanY * aspect) * ((float) viewportW * 0.5f));
    halfHpx = std::min ((float) viewportH * 0.5f,
                        (glassH * 0.5f) / (standoff * tanY) * ((float) viewportH * 0.5f));

    {
        float  centerX = (float) (viewportPx.left + viewportPx.right) * 0.5f;
        float  centerY = (float) (viewportPx.top + viewportPx.bottom) * 0.5f;

        out.glassRectPx.left   = (LONG) std::floor (centerX - halfWpx);
        out.glassRectPx.top    = (LONG) std::floor (centerY - halfHpx);
        out.glassRectPx.right  = (LONG) std::ceil  (centerX + halfWpx);
        out.glassRectPx.bottom = (LONG) std::ceil  (centerY + halfHpx);
    }

    out.sceneRectPx = viewportPx;

    nativeHPx      = (float) kScreenNativeHDp * (float) dpi / 96.0f;
    out.sceneScale = (halfHpx * 2.0f) / nativeHPx;

    // The drives slide up in front of the glass exactly as they do on the
    // windowed desk, under this camera. The eye is the standoff in front of
    // the glass plane.
    if (slideProgress >= 0.0f && (driveCount > 0 || std::any_of (metrics.extras, metrics.extras + metrics.extraCount, IsDockedExtra)))
    {
        float  eyeDistMm = (-metrics.glass.baseY + standoff) - (-metrics.monitorMin[1]);



        // Fullscreen draws the tube and the dock alone, so the hard disks
        // are not drawn. Neither is an Apple ///, so its built-in drive is in
        // the dock with the others.
        std::fill (std::begin (dockMetrics.driveHidden), std::end (dockMetrics.driveHidden), 0);

        PlaceSlidingDevices (dockMetrics, driveCount, out);

        for (int i = 0; i < out.extraCount; i++)
        {
            out.extraHidden[i] = (out.extraDocked[i] == 0) ? 1 : 0;
        }

        driveCount = SlideDevices (out, dockMetrics, driveCount, eyeDistMm, tanY * aspect, tanY, viewportH,
                                   std::clamp (slideProgress, 0.0f, 1.0f), std::max (slideClearPx, 0),
                                   glassCx, 1.0f, kFullscreenSlideScale);

        // The glass fills the screen, so a device's true size beside it is
        // far too big to grow to. The dock grows from its resting size by
        // the same share it grows by in a window instead.
        out.dockFullScale = GetDockRestScale (out, driveCount) / kWindowedSlideScale;

        MagnifyDock (out, dockMetrics, driveCount, dock, tanY * aspect, viewportPx);

        ProjectDeviceRects (out, dockMetrics, driveCount, viewportPx);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::PlaceStripRow
//
//  Every drive side by side on the ground, fronts in one plane: the hard
//  disks, the pair of drives, then the other floppy drives. Nothing is
//  stacked, since the strip is wide and low: a stack made every drive in it
//  smaller.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::PlaceStripRow (const DeskSceneMetrics & metrics,
                                     int                      driveCount,
                                     SceneBounds            & bounds,
                                     DeskSceneComposition   & out)
{
    struct Item
    {
        float        * world;
        const float  * lo;
        const float  * hi;
        float          z;
    };

    std::vector<Item>  hardDisks;
    std::vector<Item>  drives;
    std::vector<Item>  floppies;
    float              x = 0.0f;



    for (int i = 0; i < metrics.extraCount; i++)
    {
        const DeskExtraMetrics  & extra = metrics.extras[i];
        Item                      item  = { out.extraWorld[i], extra.min, extra.max, -metrics.driveFrontY };



        (IsDockedExtra (extra) ? floppies : hardDisks).push_back (item);
    }

    for (int i = 0; i < driveCount; i++)
    {
        drives.push_back ({ out.driveWorld[i], metrics.driveMin, metrics.driveMax, 0.0f });
    }

    for (const std::vector<Item> * group : { &hardDisks, &drives, &floppies })
    {
        for (const Item & item : *group)
        {
            float  lo[3] = { x, 0.0f, item.z - item.hi[1] };
            float  hi[3] = { x + (item.hi[0] - item.lo[0]), item.hi[2] - item.lo[2], item.z - item.lo[1] };



            MakeDeviceWorld (x - item.lo[0], -item.lo[2], item.z, 1.0f, item.world);
            x = hi[0] + kDriveGapMm;

            bounds.Add (lo, hi, metrics.drivePadSideMm, metrics.drivePadDepthMm);
        }
    }

    out.extraCount  = metrics.extraCount;
    out.extrasInRow = 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::ComputeStrip
//
//  Drives only, full model scale, centered row on the ground plane. The row
//  is symmetric about its center, so the closed-form standoff with the aim at
//  the row's vertical center contains it without the desk composition's
//  asymmetric refine passes -- solved in the gaze's frame, so a steep
//  look-down contains as exactly as a shallow one.
//
//  A machine whose Disk II pair is on the drive bar has a strip too, when it
//  has other drives on the desk.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DeskSceneLayout::ComputeStrip (const RECT             & viewportPx,
                                       UINT                     dpi,
                                       int                      driveCount,
                                       const DeskSceneMetrics & metrics,
                                       DeskSceneComposition   & out,
                                       float                    gazeDownRad,
                                       int                      headroomPx,
                                       const DeskDockHover    & dock)
{
    HRESULT      hr           = S_OK;
    int          viewportW    = viewportPx.right - viewportPx.left;
    int          viewportH    = viewportPx.bottom - viewportPx.top;
    float        aspect       = 0.0f;
    float        tanHalfY     = std::tan (kFovY * 0.5f);
    float        rowCy        = 0.0f;
    float        rowCz        = 0.0f;
    float        dist         = 0.0f;
    float        shiftX       = 0.0f;
    SceneBounds  bounds;



    out = {};

    CBRAEx (driveCount >= 0 && driveCount <= 2, E_INVALIDARG);
    CBRAEx (dpi > 0, E_INVALIDARG);

    BAIL_OUT_IF (viewportW <= 0 || viewportH <= 0, S_FALSE);   // EHM-ALLOW-SFALSE: minimized/zero viewport is a routine skip-this-frame state the caller tests for, not an error
    BAIL_OUT_IF (driveCount == 0 && metrics.extraCount == 0, S_FALSE);   // EHM-ALLOW-SFALSE: a machine with no drives has no strip

    out.viewportPx = viewportPx;
    out.driveCount = driveCount;
    aspect         = (float) viewportW / (float) viewportH;

    // The recorder is placed beside the drives, as on the desk, so the strip
    // that shows the drives shows it too. The row is then shifted sideways to
    // center the whole group, since the camera solve below points straight
    // down the middle.
    PlaceStripRow (metrics, driveCount, bounds, out);

    if (metrics.hasRecorder)
    {
        PlaceRecorder (metrics, -metrics.driveFrontY, bounds, out);
    }

    shiftX                 = -(bounds.sceneMin[0] + bounds.sceneMax[0]) * 0.5f;
    bounds.sceneMin[0]    += shiftX;
    bounds.sceneMax[0]    += shiftX;
    out.recorderWorld[12] += metrics.hasRecorder ? shiftX : 0.0f;

    for (int i = 0; i < driveCount; i++)
    {
        out.driveWorld[i][12] += shiftX;
    }

    for (int i = 0; i < out.extraCount; i++)
    {
        out.extraWorld[i][12] += shiftX;
    }

    // The aim is the row's center in height and in depth. Aiming at the
    // front edge framed the row about that edge, which left the lower part of
    // the view empty below the drives.
    rowCy = (bounds.sceneMin[1] + bounds.sceneMax[1]) * 0.5f;
    rowCz = (bounds.sceneMin[2] + bounds.sceneMax[2]) * 0.5f;

    SolveStandoffTilted (bounds.sceneMin, bounds.sceneMax, rowCy, rowCz, gazeDownRad, tanHalfY, tanHalfY * aspect, dist);

    {
        float   eye[3] = { 0.0f, rowCy + std::sin (gazeDownRad) * dist, rowCz + std::cos (gazeDownRad) * dist };
        float   at[3]  = { 0.0f, rowCy, rowCz };

        SceneCamera::LookAtRH         (eye, at, out.view);
        SceneCamera::PerspectiveFovRH (kFovY, aspect, kNearMm, kFarMm, out.proj);
        SceneCamera::Mul44            (out.view, out.proj, out.viewProj);
    }

    if (headroomPx > 0)
    {
        MagnifyStrip (metrics, driveCount, headroomPx, dock, tanHalfY * aspect, out);
    }

    ProjectDeviceRects (out, metrics, driveCount, out.viewportPx);

    out.sceneRectPx = out.viewportPx;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::MagnifyStrip
//
//  The strip is as tall as its drives at rest, so its viewport is extended
//  upward by `headroomPx` for a grown drive. The projection is scaled and
//  shifted to match, so the drives at rest are in the same place on screen.
//  A drive grows by the share it grows by in the dock, about its front bottom
//  edge, so its label is in the same place.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::MagnifyStrip (const DeskSceneMetrics & metrics,
                                    int                      driveCount,
                                    int                      headroomPx,
                                    const DeskDockHover    & dock,
                                    float                    tanHalfX,
                                    DeskSceneComposition   & out)
{
    float  restH = (float) (out.viewportPx.bottom - out.viewportPx.top);
    float  fullH = restH + (float) headroomPx;



    out.viewportPx.top -= headroomPx;

    for (int row = 0; row < 4; row++)
    {
        out.proj[row * 4 + 1] = (out.proj[row * 4 + 1] * restH - out.proj[row * 4 + 3] * (float) headroomPx) / fullH;
    }

    SceneCamera::Mul44 (out.view, out.proj, out.viewProj);

    for (int i = 0; i < out.extraCount; i++)
    {
        out.extraDocked[i] = 1;
    }

    out.dockFullScale = GetDockRestScale (out, driveCount) / kWindowedSlideScale;

    MagnifyDock (out, metrics, driveCount, dock, tanHalfX, out.viewportPx, DockPivot::Front);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::MeasurePictureHeightPx
//
//  Projects the picture band's top and bottom (at horizontal center) through
//  the glass surface and the composition's camera -- the height includes the
//  sag's forward bulge and the gaze keystone, unlike any texture-space
//  measure.
//
////////////////////////////////////////////////////////////////////////////////

float DeskSceneLayout::MeasurePictureHeightPx (const DeskSceneComposition & comp,
                                               const CurvedDisplaySurface & glass,
                                               int                          displayW,
                                               int                          displayH)
{
    float  bandU0     = 0.0f;
    float  bandV0     = 0.0f;
    float  bandU1     = 1.0f;
    float  bandV1     = 1.0f;
    float  uMid       = 0.0f;
    float  topPx[2]   = {};
    float  botPx[2]   = {};
    float  modelPt[3] = {};
    float  worldPt[3] = {};



    CurvedDisplayMath::ComputePictureBand (glass, displayW, displayH, bandU0, bandV0, bandU1, bandV1);

    uMid = (bandU0 + bandU1) * 0.5f;

    CurvedDisplayMath::ModelPointFromUv (glass, uMid, bandV0, modelPt);

    if (!SceneCamera::TransformPoint (comp.monitorWorld, modelPt, worldPt) ||
        !SceneCamera::ProjectToScreen (comp.viewProj, worldPt, comp.viewportPx, topPx))
    {
        return 0.0f;
    }

    CurvedDisplayMath::ModelPointFromUv (glass, uMid, bandV1, modelPt);

    if (!SceneCamera::TransformPoint (comp.monitorWorld, modelPt, worldPt) ||
        !SceneCamera::ProjectToScreen (comp.viewProj, worldPt, comp.viewportPx, botPx))
    {
        return 0.0f;
    }

    return botPx[1] - topPx[1];
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::CenterSizeForDisplayPx
//
//  The picture aspect-fits inside the projected glass (whose own aspect the
//  model fixes), so the solve measures the FITTED height each pass and scales
//  the trial center uniformly by the shortfall. glassPx(center) is piecewise
//  linear in the center size (the containment standoff scales with whichever
//  axis binds), so a shared factor converges in a couple of passes. Seeded
//  generously above the answer so the first Compute lands in the same linear
//  piece.
//
////////////////////////////////////////////////////////////////////////////////

SIZE DeskSceneLayout::CenterSizeForDisplayPx (int                      displayWpx,
                                              int                      displayHpx,
                                              UINT                     dpi,
                                              int                      driveCount,
                                              const DeskSceneMetrics & metrics,
                                              int                      reservedGapPx)
{
    SIZE   center  = { displayWpx * 2, displayHpx * 3 };
    bool   wrapped = false;



    for (int pass = 0; pass < 7; pass++)
    {
        HRESULT               hr     = S_OK;
        DeskSceneComposition  comp;
        RECT                  vp     = { 0, 0, center.cx, center.cy };
        int                   fh     = 0;
        float                 factor = 0.0f;

        hr = Compute (vp, dpi, driveCount, metrics, comp, reservedGapPx);

        if (hr != S_OK)
        {
            break;
        }

        fh = (int) lroundf (MeasurePictureHeightPx (comp, metrics.glass, displayWpx, displayHpx));

        if (fh <= 0)
        {
            break;
        }

        // Converged: the CURRENT center produces the target picture height
        // (never return a further-updated center the loop has not verified).
        if (std::abs (fh - displayHpx) <= 1)
        {
            break;
        }

        // First correction: shrink-wrap the center around the scene's
        // projected footprint (plus a small pad) so a viewport-aspect
        // mismatch never letterboxes slack above and below the monitor.
        // After that the aspect is settled and pure uniform scaling
        // converges on the linear glassPx(center) piece -- re-wrapping every
        // pass oscillates, because the forward drive row's projection is
        // strongly standoff-dependent.
        factor = (float) displayHpx / (float) fh;

        if (!wrapped)
        {
            center.cx = (LONG) lroundf ((float) (comp.sceneRectPx.right - comp.sceneRectPx.left) * factor) + kCenterPadPx * 2;
            center.cy = (LONG) lroundf ((float) (comp.sceneRectPx.bottom - comp.sceneRectPx.top) * factor) + kCenterPadPx * 2;
            wrapped   = true;
        }
        else
        {
            center.cx = (LONG) lroundf ((float) center.cx * factor);
            center.cy = (LONG) lroundf ((float) center.cy * factor);
        }
    }

    return center;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::GetCameraBasis
//
//  Reads the camera's right and up axes out of the view matrix.
//
//  The rotation block holds the camera basis in its COLUMNS under this file's
//  row-vector convention, because a view transform is the inverse of the
//  camera's placement and a rotation's inverse is its transpose. So right is
//  (m0, m4, m8) and up is (m1, m5, m9), already unit length and mutually
//  square.
//
//  The orbit turns the MODELS rather than the eye, so both axes hold still
//  through a whole orbit. A quad built on them keeps its facing however far
//  the scene has been spun, which is what a name that has to stay readable
//  wants.
//
////////////////////////////////////////////////////////////////////////////////

void DeskSceneLayout::GetCameraBasis (const float view[16], float outRight[3], float outUp[3])
{
    outRight[0] = view[0];
    outRight[1] = view[4];
    outRight[2] = view[8];

    outUp[0]    = view[1];
    outUp[1]    = view[5];
    outUp[2]    = view[9];
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::GetWorldPerPixel
//
//  Inverts the perspective divide at one depth: how much world a single pixel
//  covers there.
//
//  Clip w under this projection IS the distance in front of the eye, so it
//  falls straight out of the fourth column. Screen position is (v * m11 / w)
//  scaled by half the viewport, which rearranges to 2w / (viewport * m11)
//  world units per pixel.
//
//  Taken from the composition's own proj rather than from kFovY, so the
//  clip-space zoom ApplyViewTransform folded in is already counted. Sizing
//  through the fov instead would be right at zoom 1.0 and wrong everywhere
//  else.
//
////////////////////////////////////////////////////////////////////////////////

bool DeskSceneLayout::GetWorldPerPixel (const DeskSceneComposition & comp,
                                        const float                  worldPt[3],
                                        float                      & outPerPxX,
                                        float                      & outPerPxY)
{
    float  w         = worldPt[0] * comp.viewProj[3]  + worldPt[1] * comp.viewProj[7] +
                       worldPt[2] * comp.viewProj[11] + comp.viewProj[15];
    int    viewportW = comp.viewportPx.right  - comp.viewportPx.left;
    int    viewportH = comp.viewportPx.bottom - comp.viewportPx.top;



    outPerPxX = 0.0f;
    outPerPxY = 0.0f;

    if (w <= 0.0f || viewportW <= 0 || viewportH <= 0 ||
        comp.proj[0] <= 0.0f || comp.proj[5] <= 0.0f)
    {
        return false;
    }

    outPerPxX = 2.0f * w / ((float) viewportW * comp.proj[0]);
    outPerPxY = 2.0f * w / ((float) viewportH * comp.proj[5]);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::TryMakeDriveLabelQuad
//
//  Places the name's billboard: a rectangle square to the camera, hung under
//  the drive's anchor, covering the pixel size the caller asked for.
//
//  CONSTANT SCREEN SIZE IS THE POINT. Standing the name in the drive's own
//  plane made it foreshorten and shrink with the pose, so the one thing on
//  screen whose job is to be read went unreadable on a small desk. Spanning
//  the quad with the camera's own axes and sizing it through the pixel scale
//  at its depth gives back the fixed size chrome had, while leaving the name
//  real geometry that the depth buffer can cut.
//
//  All four corners share ONE depth, because right and up are both square to
//  the gaze. That makes the rectangle exact rather than approximate: it
//  covers the requested pixels precisely, and it cannot tilt into the case it
//  is meant to be hidden by.
//
////////////////////////////////////////////////////////////////////////////////

bool DeskSceneLayout::TryMakeDriveLabelQuad (const DeskSceneComposition & comp,
                                             int                          drive,
                                             const SIZE                 & labelPx,
                                             int                          gapPx,
                                             float                        outCorners[4][3],
                                             int                          offsetXPx)
{
    memset (outCorners, 0, sizeof (float) * 4 * 3);

    if (drive < 0 || drive >= 2 || drive >= comp.driveCount)
    {
        return false;
    }

    return TryMakeLabelQuad (comp, comp.driveLabelWorld[drive], labelPx, gapPx, outCorners, offsetXPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::TryGetEyePoint
//
//  A point p maps to clip x, y and w by the matrix's columns 0, 1 and 3, in
//  the row-vector convention: clip_j = p.x m[j] + p.y m[4+j] + p.z m[8+j] +
//  m[12+j]. The eye is where all three are zero, solved by Cramer's rule.
//
////////////////////////////////////////////////////////////////////////////////

bool DeskSceneLayout::TryGetEyePoint (const float viewProj[16], float outEye[3])
{
    static constexpr int  kCols[3] = { 0, 1, 3 };
    double                a[3][3]  = {};
    double                b[3]     = {};
    double                det      = 0.0;
    bool                  isSolved = false;



    for (int r = 0; r < 3; r++)
    {
        a[r][0] = viewProj[kCols[r]];
        a[r][1] = viewProj[4 + kCols[r]];
        a[r][2] = viewProj[8 + kCols[r]];
        b[r]    = -viewProj[12 + kCols[r]];
    }

    det = a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1])
        - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0])
        + a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);

    isSolved = std::fabs (det) > 1e-12;

    for (int axis = 0; axis < 3 && isSolved; axis++)
    {
        double  m[3][3] = {};

        for (int r = 0; r < 3; r++)
        {
            for (int c = 0; c < 3; c++)
            {
                m[r][c] = (c == axis) ? b[r] : a[r][c];
            }
        }

        outEye[axis] = (float) ((m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1])
                               - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
                               + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0])) / det);
    }

    return isSolved;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::TryMakeFaceLabelQuad
//
//  Model space is X right, Y back from the front, Z up, so the front is the
//  model's lowest y and the viewer is at -Y.
//
////////////////////////////////////////////////////////////////////////////////

bool DeskSceneLayout::TryMakeFaceLabelQuad (const float  world[16],
                                            const float  modelMin[3],
                                            const float  modelMax[3],
                                            float        aspect,
                                            float        outCorners[4][3],
                                            float        outNormal[3],
                                            float        heightFrac)
{
    float  faceW     = modelMax[0] - modelMin[0];
    float  faceH     = modelMax[2] - modelMin[2];
    float  halfW     = faceW * kFaceLabelWidthFrac * 0.5f;
    float  halfH     = (aspect > 0.0f) ? halfW / aspect : 0.0f;
    float  cx        = (modelMin[0] + modelMax[0]) * 0.5f;
    float  cz        = modelMin[2] + faceH * heightFrac;
    float  y         = modelMin[1] - kFaceLabelStandoffMm;
    float  inner[3]  = { cx, y + 1.0f, cz };
    float  outer[3]  = { cx, y, cz };
    float  innerW[3] = {};
    float  outerW[3] = {};
    float  length    = 0.0f;
    bool   isMade    = faceW > 0.0f && faceH > 0.0f && halfH > 0.0f;



    // As tall as the face allows, the width following the aspect.
    if (halfH > faceH * 0.5f)
    {
        halfW *= (faceH * 0.5f) / halfH;
        halfH  = faceH * 0.5f;
    }

    for (int corner = 0; isMade && corner < 4; corner++)
    {
        float  model[3] = { (corner & 1) ? cx + halfW : cx - halfW,
                            y,
                            (corner & 2) ? cz - halfH : cz + halfH };

        isMade = SceneCamera::TransformPoint (world, model, outCorners[corner]);
    }

    isMade = isMade && SceneCamera::TransformPoint (world, inner, innerW) && SceneCamera::TransformPoint (world, outer, outerW);

    for (int axis = 0; isMade && axis < 3; axis++)
    {
        outNormal[axis] = outerW[axis] - innerW[axis];
        length         += outNormal[axis] * outNormal[axis];
    }

    isMade = isMade && length > 0.0f;

    for (int axis = 0; isMade && axis < 3; axis++)
    {
        outNormal[axis] /= std::sqrt (length);
    }

    return isMade;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::GetFacing
//
////////////////////////////////////////////////////////////////////////////////

float DeskSceneLayout::GetFacing (const float viewProj[16], const float center[3], const float normal[3])
{
    float  eye[3]   = {};
    float  toEye[3] = {};
    float  length   = 0.0f;
    float  facing   = -1.0f;



    if (TryGetEyePoint (viewProj, eye))
    {
        for (int axis = 0; axis < 3; axis++)
        {
            toEye[axis] = eye[axis] - center[axis];
            length     += toEye[axis] * toEye[axis];
        }

        if (length > 0.0f)
        {
            facing = (toEye[0] * normal[0] + toEye[1] * normal[1] + toEye[2] * normal[2]) / std::sqrt (length);
        }
    }

    return facing;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::GetFaceLabelAlpha
//
////////////////////////////////////////////////////////////////////////////////

float DeskSceneLayout::GetFaceLabelAlpha (float facing)
{
    float  t = (facing - kFaceLabelZeroFacing) / (kFaceLabelFullFacing - kFaceLabelZeroFacing);



    t = std::clamp (t, 0.0f, 1.0f);

    return t * t * (3.0f - 2.0f * t);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout::TryMakeLabelQuad
//
////////////////////////////////////////////////////////////////////////////////

bool DeskSceneLayout::TryMakeLabelQuad (const DeskSceneComposition & comp,
                                        const float                  anchor[3],
                                        const SIZE                 & labelPx,
                                        int                          gapPx,
                                        float                        outCorners[4][3],
                                        int                          offsetXPx,
                                        const float                * world)
{
    float          right[3] = {};
    float          up[3]    = {};
    float          perPxX   = 0.0f;
    float          perPxY   = 0.0f;
    float          halfW    = (float) labelPx.cx * 0.5f;
    float          topPx    = (float) gapPx;
    float          botPx    = (float) (gapPx + labelPx.cy);
    float          centerX  = (float) offsetXPx;
    float          offsX[4] = { centerX - halfW, centerX + halfW, centerX - halfW, centerX + halfW };
    float          offsY[4] = { topPx,  topPx, botPx,  botPx  };



    memset (outCorners, 0, sizeof (float) * 4 * 3);

    if (labelPx.cx <= 0 || labelPx.cy <= 0)
    {
        return false;
    }

    if (!GetWorldPerPixel (comp, anchor, perPxX, perPxY))
    {
        return false;
    }

    GetCameraBasis (comp.view, right, up);

    // With a model's world matrix, the quad lies in the model's front plane
    // (model X across, model Z up), so it turns with the scene like the
    // label on the face does.
    if (world != nullptr)
    {
        static constexpr float  kModelX[3] = { 1.0f, 0.0f, 0.0f };
        static constexpr float  kModelZ[3] = { 0.0f, 0.0f, 1.0f };
        float                   lenR       = 0.0f;
        float                   lenU       = 0.0f;

        SceneCamera::TransformVector (world, kModelX, right);
        SceneCamera::TransformVector (world, kModelZ, up);

        lenR = std::sqrt (right[0] * right[0] + right[1] * right[1] + right[2] * right[2]);
        lenU = std::sqrt (up[0]    * up[0]    + up[1]    * up[1]    + up[2]    * up[2]);

        if (lenR <= 0.0f || lenU <= 0.0f)
        {
            return false;
        }

        for (int axis = 0; axis < 3; axis++)
        {
            right[axis] /= lenR;
            up[axis]    /= lenU;
        }
    }

    for (int corner = 0; corner < 4; corner++)
    {
        float  dx = offsX[corner] * perPxX;
        float  dy = offsY[corner] * perPxY;



        // Screen y runs DOWN while the camera's up runs up, so the offset
        // below the anchor is subtracted rather than added.
        for (int axis = 0; axis < 3; axis++)
        {
            outCorners[corner][axis] = anchor[axis] + dx * right[axis] - dy * up[axis];
        }
    }

    return true;
}
