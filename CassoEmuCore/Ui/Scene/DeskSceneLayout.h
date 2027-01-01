#pragma once

#include "Pch.h"

#include "Render/CurvedDisplayMath.h"
#include "Ui/Scene/DeskDrivePlan.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayout
//
//  Computes the desk scene's composition -- device world transforms, the ONE
//  shared camera, and the scene scale -- from the viewport rect, DPI, drive
//  count, and the measured model metrics. Deterministic and GPU-free so the
//  composition rules (containment, drive count, position-derived perspective)
//  are unit-testable.
//
//  There is exactly one camera per composition (FR-016): every device is
//  truly placed in the one world, so a drive right of center is seen slightly
//  from its left, one below slightly from above -- the perspective IS the
//  placement, never a per-device effect. The world frame is X right, Y up,
//  Z toward the viewer; models (X right, Y back, Z up, front face at y=0)
//  are mounted by a fixed axis remap carried in each device's world matrix.
//
//  The composition echoes the 2D chrome it supersedes: monitor centered with
//  its front at z=0, drives on the ground plane in a forward row -- closer to
//  the viewer, so they read below the monitor exactly where the drive band
//  sat. The camera looks straight ahead at glass-center height (keeping the
//  glass front-facing for the display), and its standoff is solved in closed
//  form so the whole scene is contained at any viewport shape.
//
////////////////////////////////////////////////////////////////////////////////

//  The most drives other than the Disk II pair the desk places.
static constexpr int  kMaxDeskExtras = 16;


//  One drive other than the Disk II pair: its model, where the drive plan put
//  it, its level in a stack (0 the bottom), and its model bounds.
struct DeskExtraMetrics
{
    DeskDriveModel  model  = DeskDriveModel::HardDisk20SC;
    DeskDriveSpot   spot   = DeskDriveSpot::LeftStack;
    int             level  = 0;
    float           min[3] = {};
    float           max[3] = {};

    // How far behind this drive's front whatever stands on it must sit, so
    // its door opens.
    float           doorClearMm = 0.0f;
};


//
//  Measured model dimensions the layout composes with -- passed in rather
//  than read from loaded models so tests can drive synthetic geometry.
//  All values are model space (mm).
//
struct DeskSceneMetrics
{
    float                 monitorMin[3] = {};
    float                 monitorMax[3] = {};
    float                 driveMin[3]   = {};
    float                 driveMax[3]   = {};
    CurvedDisplaySurface  glass;                 // the monitor's surface

    // Model y of each device's FRAME front -- the plane the stack lines up
    // on. Separate from the mins because a protruding bezel or faceplate is
    // not the frame: see DeskSceneModel::FrontPlaneY. Defaulting both to zero
    // leaves synthetic test geometry stacked on the origin plane, which is
    // what a plain box would report anyway.
    float                 monitorFrontY = 0.0f;
    float                 driveFrontY   = 0.0f;

    // How far FORWARD of the shared front plane the drive row must stand for
    // its door to open at all. Zero for a door that stays inside its own
    // case; the //c's latch rises above the lid, and this stack puts a
    // monitor there for it to hit.
    float                 driveDoorClearMm = 0.0f;

    // And how far ABOVE its own lid the same door reaches. A latch that rises
    // needs air over it as well as room in front, and what is directly over
    // the drives in this stack is the monitor's underside. Zero for a door
    // that stays inside its case.
    float                 driveDoorRiseMm  = 0.0f;

    // Ground-plane clearance each device's contact shadow needs, in that
    // device's model mm (side, front-to-back). The containment solve counts
    // it as part of the scene: a shadow lies on the floor BEYOND its device
    // and nearer the camera, so a scene contained to the devices alone
    // projects it straight off the bottom edge. Zero simply contains the
    // devices. Per device rather than one scene-wide pad because the monitor
    // needs a far longer forward shadow than the drives (it is seen nearly
    // head-on, so its floor is edge-on) and it sits BEHIND the drive row --
    // charging the whole scene for the monitor's reach would shrink
    // everything to buy clearance the drives already provide.
    float                 monitorPadSideMm  = 0.0f;
    float                 monitorPadDepthMm = 0.0f;
    float                 drivePadSideMm    = 0.0f;
    float                 drivePadDepthMm   = 0.0f;

    // The cassette recorder, on the desk to the right of the stack. Absent
    // unless `hasRecorder`, which is how a machine with no cassette jacks
    // composes exactly as it did before the recorder existed.
    bool                  hasRecorder         = false;
    float                 recorderMin[3]      = {};
    float                 recorderMax[3]      = {};
    float                 recorderPadSideMm   = 0.0f;
    float                 recorderPadDepthMm  = 0.0f;

    // The hard disks and 3.5-inch drives on the desk, their fronts in line
    // with the drives'. Each is under the monitor, which then sits on top,
    // or in the left or right stack, built up from the desk. Drives with
    // different levels under the monitor are one stack: the Apple /// at the
    // bottom and a ProFile on it. The Disk II
    // pair's spot is `driveSpot`, under the monitor or in the right stack,
    // where each drive's level is `driveLevel`.
    int                   extraCount          = 0;
    DeskExtraMetrics      extras[kMaxDeskExtras];
    DeskDriveSpot         driveSpot           = DeskDriveSpot::UnderMonitor;
    int                   driveLevel[2]       = {};

    // Nonzero for a floppy of the pair that is not drawn: the Apple ///'s
    // drive 1, which its body stands in for. Ints for the same memcmp
    // reason as the composition's flags.
    int                   driveHidden[2]      = {};
};


//
//  One frame's composition. World matrices carry the model->world axis remap
//  plus placement; viewProj is the single shared camera.
//
//
//  The user's own framing on top of the fitted composition: how far in they
//  have zoomed and where they have dragged the scene to.
//
//  This is deliberately NOT part of the containment solve. The solve answers
//  "what standoff shows the whole scene", and that answer should not change
//  because someone leaned in to look at a drive door -- so the zoom is a lens
//  applied AFTER it, in clip space, and the composition it magnifies is
//  always the same one.
//
//  Pan is in NDC, so it is resolution-independent by construction: 0.5 shifts
//  by a quarter of the viewport whatever the window size or DPI, and a window
//  resize cannot slide the scene out from under the user.
//
struct DeskDockHover
{
    float  pointerPx = -1.0f;   // the pointer's client x, or negative for none
    float  strength  = 0.0f;    // 0 at rest, 1 fully magnified
};


//
//  The user's framing of the desk.
//
struct DeskSceneView
{
    float  zoom = 1.0f;    // 1 == the fitted composition
    float  panX = 0.0f;    // NDC, +right
    float  panY = 0.0f;    // NDC, +up

    // The inspection orbit: the MODELS turn about the gaze target, the eye
    // never moves. Yaw is about the world's up axis, pitch about the
    // screen's horizontal, and the room lights stay put in the world -- so
    // turning the scene changes what they light, which is the whole reason
    // the rotation lives on the models rather than the camera. Zero-zero is
    // the composed pose.
    float  orbitYawRad   = 0.0f;
    float  orbitPitchRad = 0.0f;

    bool  IsIdentity () const
    {
        return zoom == 1.0f && panX == 0.0f && panY == 0.0f &&
               orbitYawRad == 0.0f && orbitPitchRad == 0.0f;
    }
};


struct DeskSceneComposition
{
    float  view[16]         = {};
    float  proj[16]         = {};
    float  viewProj[16]     = {};
    RECT   viewportPx       = {};
    float  monitorWorld[16] = {};
    float  driveWorld[2][16] = {};
    int    driveCount       = 0;

    // The fullscreen presentation: draw the tube and nothing else, on black.
    // An int rather than a bool because compositions are compared whole with
    // memcmp -- the plate cache keys off one -- and a bool would add three
    // bytes of padding to that comparison that nothing writes.
    int    glassOnly        = 0;

    float  sceneScale       = 0.0f;   // glass px height / (384 dp at dpi)
    RECT   glassRectPx      = {};     // projected glass bounds -- the CRT target rect
    RECT   sceneRectPx      = {};     // projected scene bounds -- what the composition occupies
    RECT   monitorRectPx    = {};     // projected monitor bounds -- chrome lays out against its edges
    RECT   driveRectPx[2]   = {};     // projected per-drive bounds -- tooltip anchors + drop targets

    // Each drive's FRONT-BOTTOM CENTER projected to the screen: the fixed
    // model point the 2D name strip hangs from. A box's projected bounds
    // swell and swing as it turns, so chrome hung from them swims; one
    // point rides the drive rigidly through any orbit.
    POINT  driveLabelPx[2]  = {};

    // The same anchor in WORLD space, which is what a depth-tested billboard
    // needs and a screen point cannot give. The depth is the whole difficulty
    // here: the name has to sit at the drive's own distance before the
    // monitor's case can stand in front of it.
    float  driveLabelWorld[2][3] = {};

    // The cassette recorder beside the stack. An int for the same memcmp
    // reason as glassOnly; zero leaves the matrix and rect unused.
    int    hasRecorder        = 0;
    float  recorderWorld[16]  = {};
    RECT   recorderRectPx     = {};

    // The extra drives, in DeskSceneMetrics::extras order. A count for the
    // same memcmp reason.
    int    extraCount                      = 0;
    float  extraWorld[kMaxDeskExtras][16]  = {};

    // Nonzero when every extra drive is side by side with the others, so each
    // has room for a label under it.
    int    extrasInRow                     = 0;
    RECT   extraRectPx[kMaxDeskExtras]     = {};

    // Per extra drive under auto-hide: nonzero when it is in the dock rather
    // than in its desk spot, and nonzero when it is not drawn because the
    // dock is down. Ints for the same memcmp reason.
    int    extraDocked[kMaxDeskExtras]     = {};
    int    extraHidden[kMaxDeskExtras]     = {};

    // The scale at which a docked device in front of the monitor looks its
    // true size beside it, and the lowest view tangent of the dock and its
    // labels that is in the frame.
    float  dockFullScale                   = 0.0f;
    float  dockFloorTan                    = 0.0f;

    bool  IsExtraShown (int i) const { return i >= 0 && i < extraCount && extraHidden[i] == 0; }
};


class DeskSceneLayout
{
public:
    // Deterministic for a given (viewport, dpi, driveCount, metrics).
    // Returns S_FALSE (composition zeroed) for an empty viewport, e.g.
    // minimized. `reservedGapPx` keeps at least that many pixels of
    // projected clearance between the monitor's bottom and the drive row --
    // the slot the fixed-height input-mode chrome sits in -- by deepening
    // the drive drop as the scene scales down.
    static HRESULT  Compute (const RECT             & viewportPx,
                             UINT                     dpi,
                             int                      driveCount,
                             const DeskSceneMetrics & metrics,
                             DeskSceneComposition   & out,
                             int                      reservedGapPx = 0,
                             const DeskSceneView    & view = DeskSceneView {});

    // Whether an extra drive goes in the auto-hide dock: the floppies do,
    // and the hard disks are in their desk spots instead.
    static bool     IsDockedExtra  (const DeskExtraMetrics & extra);

    // Auto-hide on the desk: the camera and framing of the monitor and the
    // hard disks on the desk, with the floppy drives and the recorder in a
    // dock in front of the monitor. At a
    // `slideProgress` of 0 they are omitted, and in between they rise from
    // just below the frame. At 1 they are on the desk, or raised off it just
    // far enough for their fronts and `slideClearPx` of labels under them to
    // be inside the frame.
    static HRESULT  ComputeSliding (const RECT             & viewportPx,
                                    UINT                     dpi,
                                    int                      driveCount,
                                    const DeskSceneMetrics & metrics,
                                    float                    slideProgress,
                                    int                      slideClearPx,
                                    DeskSceneComposition   & out,
                                    const DeskSceneView    & view = DeskSceneView {},
                                    const DeskDockHover    & dock = DeskDockHover {});

    // The screen y of the highest point of the sliding devices' front faces,
    // ignoring the bodies behind them. False when there are no devices.
    static bool     GetSlideFrontTopPx (const DeskSceneComposition & comp,
                                        const DeskSceneMetrics     & metrics,
                                        LONG                       & outTopPx);

    // The screen bounds of the sliding devices: the drives, the recorder and
    // the docked extra drives. False when there are none.
    static bool     GetSlideBoundsPx (const DeskSceneComposition & comp, RECT & outBoundsPx);

    // How far up the drive bar is, as a share of its height, so that it stays
    // `gapPx` under the sliding devices: 0 until their bottom is that far
    // above the box's bottom, 1 once it is the bar's height farther. With no
    // sliding devices, `progress`.
    static float    GetBarShareUnderDevices (const DeskSceneComposition & comp,
                                             LONG                         boxBottomPx,
                                             int                          gapPx,
                                             int                          barHeightPx,
                                             float                        progress);

    // Magnify and shift a projection in CLIP SPACE, which is what lets the
    // user's framing ride on top of the fitted composition without disturbing
    // it. Applied before the bounds are projected, so glassRectPx and the
    // drive rects follow the zoom automatically -- the CRT still lands on the
    // glass and clicks still hit the drive they look like they hit.
    //
    // Scaling the projection rather than dollying the camera is deliberate:
    // a dolly changes the perspective, so leaning in to inspect a part would
    // show you a differently-shaped part than the composition does.
    static void     ApplyViewTransform (const DeskSceneView & view, float proj[16]);

    // Changes the zoom to `zoom` about the point (`ndcX`, `ndcY`), so what is
    // under the pointer stays there. At the fitted size and smaller, it zooms
    // about the center instead, so the whole desk stays centered.
    static void     ZoomViewAt (DeskSceneView & view, float zoom, float ndcX, float ndcY);

    // The fullscreen presentation: a straight-on camera at the closest
    // distance that does not crop the picture, showing the tube alone on
    // black (the composition sets `glassOnly`). Closest means the glass
    // covers the viewport; on a viewport wide enough that covering would crop
    // the raster, the picture's containment distance applies instead and the
    // rest of the screen beside the tube is black. `displayW` x `displayH` is
    // the emulated grid, which determines the picture's band on the glass.
    // Same S_FALSE contract for an empty viewport. With a `slideProgress` of 0
    // or more, `driveCount` drives and the recorder slide up in front of the
    // glass, as documented at ComputeSliding.
    static HRESULT  ComputeGlassFill (const RECT             & viewportPx,
                                      UINT                     dpi,
                                      int                      displayW,
                                      int                      displayH,
                                      const DeskSceneMetrics & metrics,
                                      DeskSceneComposition   & out,
                                      int                      driveCount    = 0,
                                      float                    slideProgress = kNoSlide,
                                      int                      slideClearPx  = 0,
                                      const DeskDockHover    & dock          = DeskDockHover {});

    // The fullscreen drive overlay strip: the drive row alone, full model
    // scale, its own contained camera over the strip's viewport band --
    // a composed presentation in its own right, so FR-016 applies within
    // it: each drive's perspective derives from its position under the
    // strip's single camera. Same S_FALSE contract for an empty viewport.
    // `headroomPx` is the space above the viewport that a drive magnified
    // under `dock` may grow into. The composition's viewport includes it.
    static HRESULT  ComputeStrip (const RECT             & viewportPx,
                                  UINT                     dpi,
                                  int                      driveCount,
                                  const DeskSceneMetrics & metrics,
                                  DeskSceneComposition   & out,
                                  float                    gazeDownRad = kGazeDownRad,
                                  int                      headroomPx  = 0,
                                  const DeskDockHover    & dock        = DeskDockHover {});

    // The fixed model->world mount: X right stays, model Z (up) becomes world
    // Y, model Y (back) becomes world -Z, uniformly scaled by `scale`, then
    // translated by (tx, ty, tz).
    static void     MakeDeviceWorld (float tx, float ty, float tz, float scale, float out[16]);

    // Whether the window needs room under the desk for the drives' labels.
    static bool     HasLabelsUnderDesk (const DeskSceneMetrics & metrics, int driveCount);

    // The Ctrl+0 inverse: the center (viewport) size at which the emulator
    // picture -- aspect-fitted INSIDE the projected glass, like the image on
    // a real tube -- lands at the requested pixel size. The glass's own
    // aspect is fixed by the model, so the solve scales the trial center
    // uniformly (one shared factor) on the fitted height; glassPx(center)
    // is piecewise linear, so this converges within a pixel in a few passes.
    static SIZE     CenterSizeForDisplayPx (int                      displayWpx,
                                            int                      displayHpx,
                                            UINT                     dpi,
                                            int                      driveCount,
                                            const DeskSceneMetrics & metrics,
                                            int                      reservedGapPx = 0);

    // The native-scale display height the 2D chrome established; sceneScale
    // is glass px height relative to this at the given DPI.
    static constexpr int    kScreenNativeHDp   = 384;

    // Shared camera: vertical fov, near/far planes (mm). The far plane
    // covers the containment solve's worst case -- an extremely narrow
    // viewport pushes the camera a long way back before the scene fits.
    static constexpr float  kFovY              = 0.35f;
    static constexpr float  kNearMm            = 10.0f;
    static constexpr float  kFarMm             = 30000.0f;

    // Composition: a real desk, measured.
    //
    // Every device sits at TRUE SIZE on one desk surface, and the camera is a
    // seated person's eye -- kViewingDistanceMm back from the monitor's front
    // plane with the eye kEyeAboveMonitorTopMm above the monitor's top, and
    // at most kMaxEyeAboveDeskMm above the desk, which
    // is where a display gets set up. Nothing is scaled or dropped to taste:
    // the drives are seen from a steeper angle than the monitor purely
    // because they stand closer and lower, and the monitor reads nearly
    // head-on because the eye is barely above it. The perspective IS the
    // placement (FR-016), now all the way down to the numbers.
    //
    // The drive row's own distance is the one adjustable placement, and it is
    // still physical: sliding the drives forward on the desk is how you open
    // room between them and the monitor, which is what Compute's gap
    // correction does.
    static constexpr float  kViewingDistanceMm     = 762.0f;   // 30 in, eye to screen

    // How far the orbit may raise or sink the eye's elevation, total. Short
    // of the pole by a few degrees, because at the pole LookAt's fixed up
    // vector is parallel to the gaze and the basis collapses.
    static constexpr float  kOrbitMaxElevRad       = 1.48f;    // ~85 degrees
    static constexpr float  kEyeAboveMonitorTopMm  = 25.0f;

    // The highest a seated person's eye is above the desk. A monitor on a tall
    // stack, such as an Apple /// and a ProFile, is higher and the eye isn't.
    static constexpr float  kMaxEyeAboveDeskMm     = 410.0f;
    static constexpr float  kDriveDeskGapMm        = 45.0f;    // monitor front to drive back

    static constexpr float  kDriveGapMm            = 32.0f;    // between the two drives

    // How far behind the bottom edge of the Apple ///'s sloped face its top
    // edge is, from scripts/modelgen/cad_apple3.py.
    static constexpr float  kApple3FaceTopYMm      = 56.0f;

    // That edge is a lip, this much higher than the top behind it, where the
    // feet of a device on the machine are.
    static constexpr float  kApple3LipMm           = 7.3f;

    // Desk space between the stack's right edge and the cassette recorder,
    // and how far the recorder's key end stands forward of the drives'
    // front plane, so it reads as set down on the desk in front of the
    // stack's corner rather than lined up with it.
    static constexpr float  kRecorderGapMm         = 40.0f;
    static constexpr float  kRecorderForwardMm     = 30.0f;

    // Air over a risen door, on top of the rise itself. Enough that the gap
    // reads as a gap rather than as two parts just failing to touch.
    static constexpr float  kDoorRiseMarginMm      =  6.0f;

    // The furthest the sliding devices are lowered to put them below the
    // frame, and the slide progress that marks an ordinary, unsliding solve.
    static constexpr float  kMaxSlideDropMm        = 4000.0f;

    // How far the sliding drives' backs are ahead of the monitor's frontmost
    // point: enough that the two never share a depth.
    static constexpr float  kSlideMonitorGapMm       = 3.0f;

    // How much nearer than the machine the dock's far side is, as a share of the
    // machine's distance, and the least a dock is scaled to put it there.
    static constexpr float  kDockForwardMargin     = 0.98f;
    static constexpr float  kMinDockForwardScale   = 0.1f;

    // The share of the frame's half-width the sliding row may fill before it
    // is scaled down to fit, so it never touches the window's sides.
    static constexpr float  kSlideFitMargin        = 0.96f;

    // In fullscreen the fitted row is shrunk to this share of its size: at
    // the full screen width it covered too much of the picture.
    static constexpr float  kFullscreenSlideScale  = 0.175f;

    // In a window the row rises at half its true size, so the drives cover
    // less of the monitor, and smaller only where that doesn't fit.
    static constexpr float  kWindowedSlideScale    = 0.5f;

    // The dock magnifies the device under the pointer to this share of its
    // true size, and its neighbors less, out to this many average device
    // widths.
    static constexpr float  kDockMostOfFullSize    = 0.6f;
    static constexpr float  kDockReachWidths       = 2.0f;
    static constexpr float  kNoSlide               = -1.0f;
    static constexpr float  kContainMargin         = 1.005f;

    // Field of view is SOLVED rather than fixed, because the eye position is
    // fixed. Where the camera stands sets the perspective; the fov only
    // decides how much of that view the window shows, so fitting the scene by
    // fov keeps the physical geometry exact at any window shape. Clamped so a
    // pathological viewport cannot produce a fisheye or a pinhole.
    static constexpr float  kMinFovY = 0.12f;
    static constexpr float  kMaxFovY = 1.30f;

    // Breathing room the Ctrl+0 shrink-wrap adds around the scene footprint.
    static constexpr int    kCenterPadPx       = 4;

    // Downward viewing angle: a person at a desk looks slightly down at the
    // hardware, which is also what reveals the top surfaces that make the
    // scene read as 3D instead of a flat front-on cutout.
    static constexpr float  kGazeDownRad       = 0.09f;

    // The drive row composed on its own -- the CRT monitor opted out -- is
    // seen from the angle the 2D drive widget DREW: its receding case top
    // stood 56 dp over a 104 dp faceplate, so the same 0.54 top-to-front
    // ratio is the target. Calibrated, not derived: the flat-projection
    // estimate (0.21 rad from the model's 86 mm height and 222 mm depth)
    // reads far too shallow, because a box this deep at the band's standoff
    // foreshortens its top hard. The old chrome's perspective, actually
    // built this time.
    static constexpr float  kDriveBandGazeDownRad = 0.420f;

    // The picture's actual on-screen height in this composition -- measured
    // through the full transform (band placement on the glass, sag, gaze
    // keystone), so the Ctrl+0 solve targets what the user really sees.
    static float    MeasurePictureHeightPx (const DeskSceneComposition & comp,
                                            const CurvedDisplaySurface & glass,
                                            int                          displayW,
                                            int                          displayH);

    // The camera's own right and up axes in WORLD space, read off the view
    // matrix's rotation. Both are unit length and square to the gaze, so a
    // quad spanned by them faces the camera head-on and all four of its
    // corners share one depth.
    static void     GetCameraBasis (const float view[16], float outRight[3], float outUp[3]);

    // How much world one screen pixel spans at `worldPt`'s depth, across and
    // down. Returns false for a point at or behind the eye plane. Read off
    // the projection the composition actually carries, so the user's zoom is
    // already in the answer rather than something a caller has to reapply.
    static bool     GetWorldPerPixel (const DeskSceneComposition & comp,
                                      const float                  worldPt[3],
                                      float                      & outPerPxX,
                                      float                      & outPerPxY);

    // The four world corners of one drive's name billboard, covering exactly
    // `labelPx` pixels starting `gapPx` below that drive's anchor. Corners
    // come back top-left, top-right, bottom-left, bottom-right. Returns false
    // when the anchor does not project.
    //
    // Pixels go IN and world corners come out, which is the inversion the
    // whole fix rests on: the name is specified in the units it has to be
    // legible in, and the scene is told where that lands.
    //
    // `offsetXPx` moves the quad's center that many pixels right of the
    // anchor, for a part that sits beside the name rather than under it.
    static bool     TryMakeDriveLabelQuad (const DeskSceneComposition & comp,
                                           int                          drive,
                                           const SIZE                 & labelPx,
                                           int                          gapPx,
                                           float                        outCorners[4][3],
                                           int                          offsetXPx = 0);

    // The same quad hung under any world point: a constant pixel size,
    // facing the camera, `gapPx` below the point.
    static bool     TryMakeLabelQuad      (const DeskSceneComposition & comp,
                                           const float                  anchor[3],
                                           const SIZE                 & labelPx,
                                           int                          gapPx,
                                           float                        outCorners[4][3],
                                           int                          offsetXPx = 0,
                                           const float                * world     = nullptr);

    // Whether a drive's name and caption rows, `gapPx` under an anchor at
    // `anchorYPx`, each `rowPx` tall, run past the bottom of the viewport.
    static bool     DoLabelRowsLeaveViewport (const RECT & viewportPx, LONG anchorYPx, int gapPx, LONG rowPx) { return anchorYPx + gapPx + 2 * rowPx > viewportPx.bottom; }

    // The eye point of a view-projection matrix: the one point it sends to
    // clip x = y = w = 0. False for a matrix with none.
    static bool     TryGetEyePoint        (const float viewProj[16], float outEye[3]);

    // A drive's hover label, lying in a plane parallel to the drive's front,
    // kFaceLabelStandoffMm in front of the model's frontmost point: centered
    // across the face, kFaceLabelWidthFrac of its width, its center
    // `heightFrac` of the way up, with `aspect` (width over height).
    // The corners are world space, top-left, top-right, bottom-left,
    // bottom-right as the front is seen; `outNormal` is the face's outward
    // normal in world space. The label turns with the drive.
    static constexpr float  kFaceLabelStandoffMm = 0.6f;
    static constexpr float  kFaceLabelWidthFrac  = 0.8f;
    static constexpr float  kFaceLabelHeightFrac = 0.28f;

    // A Disk II's name goes in the plain band between the DRIVE stencil and
    // the door slot, clear of the IN USE light and the logos below the slot.
    static constexpr float  kDiskIiFaceLabelHeightFrac = 0.74f;

    static bool     TryMakeFaceLabelQuad  (const float  world[16],
                                           const float  modelMin[3],
                                           const float  modelMax[3],
                                           float        aspect,
                                           float        outCorners[4][3],
                                           float        outNormal[3],
                                           float        heightFrac = kFaceLabelHeightFrac);

    // How squarely a face is seen: the cosine between its outward normal and
    // the direction from `center` to the eye. Negative from behind.
    static float    GetFacing             (const float viewProj[16], const float center[3], const float normal[3]);

    // A face label's opacity for its facing: none from behind or edge-on,
    // where a label on the face has no thickness, and full from
    // kFaceLabelFullFacing on.
    static constexpr float  kFaceLabelZeroFacing = 0.15f;
    static constexpr float  kFaceLabelFullFacing = 0.40f;

    static float    GetFaceLabelAlpha     (float facing);

    // A model box's bounds on screen. Leaves `outPx` untouched when a corner
    // doesn't project.
    static void     ProjectModelBox (const float    world[16],
                                     const float    boxMin[3],
                                     const float    boxMax[3],
                                     const float    viewProj[16],
                                     const RECT   & viewportPx,
                                     RECT         & outPx);

private:
    // A device's box in world space.
    struct DeviceBox
    {
        float  lo[3] = {};
        float  hi[3] = {};
    };

    // Two sets of bounds, and the difference matters. `scene` includes each
    // device's contact-shadow ground clearance and is what the camera fit
    // must contain, or the shadows are clipped away. `device` is the hardware
    // alone, and is what the composition REPORTS as its footprint. Ctrl+0
    // shrink-wraps the window around that footprint, so reporting the padded
    // bounds sized the window around a skirt of empty floor.
    //
    // The camera is fitted to each device's box and not to the box around all
    // of them: the Apple ///'s keyboard is far in front of the drive beside
    // it, and the big box has a corner beside the keyboard where the desk is
    // empty.
    struct SceneBounds
    {
        float                   deviceMin[3] = { FLT_MAX, FLT_MAX, FLT_MAX };
        float                   deviceMax[3] = { -FLT_MAX, -FLT_MAX, -FLT_MAX };
        float                   sceneMin[3]  = { FLT_MAX, FLT_MAX, FLT_MAX };
        float                   sceneMax[3]  = { -FLT_MAX, -FLT_MAX, -FLT_MAX };
        std::vector<DeviceBox>  deviceBoxes;
        std::vector<DeviceBox>  sceneBoxes;

        void  Add (const float lo[3], const float hi[3], float padSideMm = 0.0f, float padDepthMm = 0.0f);
    };

    // How much of the view the boxes take, across and down, as tangents from
    // the gaze, and how far right the eye has to move to center them.
    struct ViewSpan
    {
        bool   isSeen        = false;
        float  tanLo[2]      = {};
        float  tanHi[2]      = {};
        float  centerShiftMm = 0.0f;
    };

    static ViewSpan GetViewSpan   (const float view[16], const std::vector<DeviceBox> & boxes);
    static RECT     ProjectBoxes  (const std::vector<DeviceBox> & boxes, const float viewProj[16], const RECT & viewportPx);

    // The camera fit's passes, and the corrections too small to make another.
    static constexpr int    kFitPasses           = 6;
    static constexpr float  kFitTanTolerance     = 0.002f;
    static constexpr float  kFitShiftToleranceMm = 0.5f;

    static void     SolveStandoff (const float             sceneMin[3],
                                   const float             sceneMax[3],
                                   float                   eyeY,
                                   float                   tanHalfY,
                                   float                   tanHalfX,
                                   float                 & outEyeZ);

    // Containment solved in the gaze's frame: returns the camera's DISTANCE
    // along the gaze (not a world Z), so the fit holds at any look-down.
    static void     SolveStandoffTilted (const float             sceneMin[3],
                                         const float             sceneMax[3],
                                         float                   aimY,
                                         float                   aimZ,
                                         float                   gazeDownRad,
                                         float                   tanHalfY,
                                         float                   tanHalfX,
                                         float                 & outDist);

    // The distance at which the WHOLE picture is on screen. Sampled over the
    // picture band's boundary rather than solved from its flat rect, because
    // the band lies on a curved sheet: the sag places each edge's midpoint
    // nearer the camera, and a nearer point projects further off-axis than
    // the corners on either side of it.
    static float    SolvePictureStandoff (const DeskSceneMetrics & metrics,
                                          const float              monitorWorld[16],
                                          int                      displayW,
                                          int                      displayH,
                                          float                    aspect);

    // Places the cassette recorder beside the stack and grows the bounds.
    static void     PlaceRecorder   (const DeskSceneMetrics & metrics,
                                     float                    frontZ,
                                     SceneBounds            & bounds,
                                     DeskSceneComposition   & out);
    static float    GetSetBackMm    (DeskDriveModel bottom);
    static float    GetSeatDropMm   (DeskDriveModel bottom);
    static void     PlaceStack      (const DeskSceneMetrics & metrics,
                                     DeskDriveSpot            spot,
                                     bool                     everyExtra,
                                     int                      driveCount,
                                     float                    driveZ,
                                     float                    frontZ,
                                     SceneBounds            & bounds,
                                     DeskSceneComposition   & out,
                                     bool                     hardDisksOnly = false);
    static void     MagnifyStrip    (const DeskSceneMetrics & metrics,
                                     int                      driveCount,
                                     int                      headroomPx,
                                     const DeskDockHover    & dock,
                                     float                    tanHalfX,
                                     DeskSceneComposition   & out);
    static void     PlaceStripRow   (const DeskSceneMetrics & metrics,
                                     int                      driveCount,
                                     SceneBounds            & bounds,
                                     DeskSceneComposition   & out);

    // One full composition solve at a specific drive drop; Compute wraps it
    // with the gap-reserving correction. A `slideProgress` of 0 or more
    // selects the auto-hide arrangement documented at ComputeSliding.
    static HRESULT  SolveComposition (const RECT             & viewportPx,
                                      UINT                     dpi,
                                      int                      driveCount,
                                      const DeskSceneMetrics & metrics,
                                      float                    dropMm,
                                      DeskSceneComposition   & out,
                                      const DeskSceneView    & view          = DeskSceneView {},
                                      float                    slideProgress = kNoSlide,
                                      int                      slideClearPx  = 0,
                                      const DeskDockHover    & dock          = DeskDockHover {});

    // The tangent range along `axis` (0 is x, 1 is y) a model box, raised by
    // `offsetMm`, covers in a view, widened into [ioLo, ioHi].
    static bool     GetBoxTanRange   (const float              view[16],
                                      const float              world[16],
                                      const float              boxMin[3],
                                      const float              boxMax[3],
                                      float                    offsetMm,
                                      int                      axis,
                                      float                  & ioLo,
                                      float                  & ioHi);

    // The same over every sliding device in a composition.
    static bool     GetSlideTanRange (const DeskSceneComposition & comp,
                                      const DeskSceneMetrics     & metrics,
                                      int                          driveCount,
                                      float                        offsetMm,
                                      int                          axis,
                                      float                      & outLo,
                                      float                      & outHi);

    // Places the drives and the recorder for a sliding composition.
    static void     PlaceSlidingDevices (const DeskSceneMetrics & metrics,
                                         int                      driveCount,
                                         DeskSceneComposition   & out);

    // Scales, fits and raises the placed devices for a slide position, and
    // returns the drive count left in the composition.
    static int      SlideDevices     (DeskSceneComposition       & out,
                                      const DeskSceneMetrics     & metrics,
                                      int                          driveCount,
                                      float                        eyeDistMm,
                                      float                        tanHalfX,
                                      float                        tanHalfY,
                                      int                          viewportH,
                                      float                        slideProgress,
                                      int                          slideClearPx,
                                      float                        centerXMm,
                                      float                        trueSizeShare,
                                      float                        fittedShare);

    // Moves the dock in front of the machine under the monitor, with no change
    // to where it is on the screen.
    static void     BringDockForward (DeskSceneComposition       & out,
                                      const DeskSceneMetrics     & metrics,
                                      int                          driveCount,
                                      const float                  eye[3]);
    static void     GetNearFarDepth  (const float                  view[16],
                                      const float                  world[16],
                                      const float                  boxMin[3],
                                      const float                  boxMax[3],
                                      float                      & ioNear,
                                      float                      & ioFar);
    static void     ApplyWorld       (const float                  transform[16],
                                      float                        ioWorld[16]);

    // The bottom edge a docked device grows about: its back on the desk,
    // which is clear of the monitor, or its front on the strip, which is
    // where its label is.
    enum class DockPivot
    {
        Back,
        Front,
    };

    // Grows the docked devices near the pointer, as a macOS dock does, and
    // spreads the row to make room. `tanHalfX` and `viewportPx` map the
    // pointer into the view.
    static void     MagnifyDock      (DeskSceneComposition       & out,
                                      const DeskSceneMetrics     & metrics,
                                      int                          driveCount,
                                      const DeskDockHover        & dock,
                                      float                        tanHalfX,
                                      const RECT                 & viewportPx,
                                      DockPivot                    pivot = DockPivot::Back);

    // The scale of the first docked device at rest.
    static float    GetDockRestScale (const DeskSceneComposition & comp,
                                      int                          driveCount);

    // A docked device: its world matrix in the composition, its model's
    // bounds, and its span in world x at rest.
    struct DockItem
    {
        float        * world;
        const float  * lo;
        const float  * hi;
        float          x0;
        float          w;
    };

    // The docked devices grown for the pointer at pointerX on the row at
    // rest, each from its world matrix at rest in `rest`.
    static void     GrowDock         (std::vector<DockItem>                         & items,
                                      const std::vector<std::array<float, 16>>      & rest,
                                      const std::vector<DxuiMagnifiedItem>          & row,
                                      float                                           pointerX,
                                      float                                           strength,
                                      float                                           reach,
                                      DockPivot                                       pivot);

    // Collapses a drive of the pair that is not drawn: a zero world matrix
    // and empty screen rects, so it is neither drawn nor hit.
    static void     HideDrive          (DeskSceneComposition & out, int drive);

    // The drives' and recorder's screen rects and the drives' label anchors.
    static void     ProjectDeviceRects (DeskSceneComposition     & out,
                                        const DeskSceneMetrics   & metrics,
                                        int                        driveCount,
                                        const RECT               & viewportPx);

    // Scales the sliding devices down, about the row's back-bottom center,
    // until the row fits within a horizontal tangent.
    static void     FitSlideDevices  (DeskSceneComposition       & comp,
                                      const DeskSceneMetrics     & metrics,
                                      int                          driveCount,
                                      float                        limitTanX,
                                      float                        pivotX,
                                      float                        pivotZ);

    // Scales every sliding device uniformly about (pivotX, the desk, pivotZ).
    static void     ScaleSlideDevices (DeskSceneComposition      & comp,
                                       int                         driveCount,
                                       float                       factor,
                                       float                       pivotX,
                                       float                       pivotZ);

    // The offset, up or down, that puts the sliding devices' lowest point on
    // a vertical tangent.
    static float    SolveFloorOffset (const DeskSceneComposition & comp,
                                      const DeskSceneMetrics     & metrics,
                                      int                          driveCount,
                                      float                        floorTan);

    // How far the sliding devices are moved up or down to put them past a
    // vertical tangent.
    static float    SolveSlideOffset (const DeskSceneComposition & comp,
                                      const DeskSceneMetrics     & metrics,
                                      int                          driveCount,
                                      float                        direction,
                                      float                        limitTan);
};
