#include "Pch.h"
#include "../EhmTestHelper.h"

#include "CrtPostProcess.h"
#include "Render/CurvedDisplayMath.h"
#include "Render/SceneCamera.h"
#include "Ui/Scene/DeskDrivePlan.h"
#include "Ui/Scene/DeskSceneLayout.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneLayoutTests
//
//  Composition rules for the desk scene: deterministic placement, drive count
//  from machine config, containment at extreme aspects, the sceneScale
//  formula's DPI behavior, and the FR-016 single-camera / position-derived
//  parallax invariants -- a below-center drive must show its top face, an
//  off-center drive its inward flank, purely from placement under the one
//  shared camera.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DeskSceneLayoutTests)
{
public:

    // The emulated grid, which is what fixes the picture's band on the glass.
    static constexpr int    kDisplayW         = 560;
    static constexpr int    kDisplayH         = 384;

    // A boundary point solved to land exactly on a screen edge may round to
    // either side of it.
    static constexpr float  kEdgeTolerancePx  = 0.5f;

    // The room left under sliding drives for their labels.
    static constexpr int    kSlideClearPx     = 30;

    // Metrics mirroring the real models: Monitor //c 248x280x226 with the
    // generated glass rect, Disk II 155x222x86 (model space X/Y-back/Z-up).
    static DeskSceneMetrics MakeMetrics()
    {
        DeskSceneMetrics  metrics;

        metrics.monitorMin[0] = 0.0f;    metrics.monitorMax[0] = 248.0f;
        metrics.monitorMin[1] = -5.0f;   metrics.monitorMax[1] = 280.0f;
        metrics.monitorMin[2] = -2.0f;   metrics.monitorMax[2] = 226.0f;

        metrics.driveMin[0]   = 0.0f;    metrics.driveMax[0]   = 155.0f;
        metrics.driveMin[1]   = -5.0f;   metrics.driveMax[1]   = 222.0f;
        metrics.driveMin[2]   = -2.0f;   metrics.driveMax[2]   = 86.0f;

        metrics.glass.x0      = 29.0f;   metrics.glass.x1      = 219.0f;
        metrics.glass.z0      = 77.0f;   metrics.glass.z1      = 197.0f;
        metrics.glass.baseY   = 6.0f;
        metrics.glass.radius  = 2.2f * std::sqrt (95.0f * 95.0f + 60.0f * 60.0f);

        return metrics;
    }

    // The picture's screen bounds: the band sampled densely over the whole
    // sheet and projected through the composition, so the result is where the
    // raster's curved corners and bulging edges actually land, not where a
    // flat rect through the same camera would put them. Deliberately denser
    // than the solve's own sampling, which is what makes this a check rather
    // than a restatement of it.
    static void MeasureBandBoundsPx (const DeskSceneComposition & comp,
                                     const CurvedDisplaySurface & glass,
                                     float                        outMinPx[2],
                                     float                        outMaxPx[2])
    {
        constexpr int  kSamples = 17;

        float   bandU0 = 0.0f;
        float   bandV0 = 0.0f;
        float   bandU1 = 1.0f;
        float   bandV1 = 1.0f;



        CurvedDisplayMath::ComputePictureBand (glass, kDisplayW, kDisplayH,
                                               bandU0, bandV0, bandU1, bandV1);

        outMinPx[0] = outMinPx[1] =  FLT_MAX;
        outMaxPx[0] = outMaxPx[1] = -FLT_MAX;

        for (int iu = 0; iu < kSamples; iu++)
        {
            for (int iv = 0; iv < kSamples; iv++)
            {
                float   fu         = (float) iu / (float) (kSamples - 1);
                float   fv         = (float) iv / (float) (kSamples - 1);
                float   modelPt[3] = {};
                float   worldPt[3] = {};
                float   px[2]      = {};

                CurvedDisplayMath::ModelPointFromUv (glass,
                                                     bandU0 + fu * (bandU1 - bandU0),
                                                     bandV0 + fv * (bandV1 - bandV0),
                                                     modelPt);

                Assert::IsTrue (SceneCamera::TransformPoint (comp.monitorWorld, modelPt, worldPt));
                Assert::IsTrue (SceneCamera::ProjectToScreen (comp.viewProj, worldPt, comp.viewportPx, px));

                outMinPx[0] = std::min (outMinPx[0], px[0]);
                outMaxPx[0] = std::max (outMaxPx[0], px[0]);
                outMinPx[1] = std::min (outMinPx[1], px[1]);
                outMaxPx[1] = std::max (outMaxPx[1], px[1]);
            }
        }
    }

    // Projects every world-space corner of a device's remapped model box and
    // asserts it lands inside the viewport.
    static void AssertRectInside (const RECT & inner, const RECT & outer, const wchar_t * what)
    {
        Assert::IsTrue (inner.right > inner.left && inner.bottom > inner.top,
                        (std::wstring (what) + L" -- the rect is empty").c_str());
        Assert::IsTrue (inner.left   >= outer.left  &&
                        inner.top    >= outer.top   &&
                        inner.right  <= outer.right &&
                        inner.bottom <= outer.bottom,
                        std::format (L"{} -- ({},{})-({},{}) is not inside ({},{})-({},{})", what,
                                     inner.left, inner.top, inner.right, inner.bottom,
                                     outer.left, outer.top, outer.right, outer.bottom).c_str());
    }


    static void AssertDeviceContained (const DeskSceneComposition & comp,
                                       const float                  world[16],
                                       const float                  modelMin[3],
                                       const float                  modelMax[3])
    {
        for (int corner = 0; corner < 8; corner++)
        {
            float   modelPt[3] = { (corner & 1) ? modelMax[0] : modelMin[0],
                                   (corner & 2) ? modelMax[1] : modelMin[1],
                                   (corner & 4) ? modelMax[2] : modelMin[2] };
            float   worldPt[3] = {};
            float   screen[2]  = {};

            Assert::IsTrue (SceneCamera::TransformPoint (world, modelPt, worldPt));
            Assert::IsTrue (SceneCamera::ProjectToScreen (comp.viewProj, worldPt, comp.viewportPx, screen));

            Assert::IsTrue (screen[0] >= comp.viewportPx.left - 1.0f);
            Assert::IsTrue (screen[0] <= comp.viewportPx.right + 1.0f);
            Assert::IsTrue (screen[1] >= comp.viewportPx.top - 1.0f);
            Assert::IsTrue (screen[1] <= comp.viewportPx.bottom + 1.0f);
        }
    }

    // How much of drive 0's lid the composition shows: the projected drop
    // from the back-top edge to the front-top edge, over the drive's whole
    // projected height. Zero looking straight on, growing with the gaze.
    static float ProjectedTopFaceFraction (const DeskSceneComposition & comp,
                                           const DeskSceneMetrics     & metrics)
    {
        float  cx            = (metrics.driveMin[0] + metrics.driveMax[0]) * 0.5f;
        float  frontTop[3]   = { cx, metrics.driveMin[1], metrics.driveMax[2] };
        float  backTop[3]    = { cx, metrics.driveMax[1], metrics.driveMax[2] };
        float  frontLow[3]   = { cx, metrics.driveMin[1], metrics.driveMin[2] };
        float  world[3]      = {};
        float  pxFrontTop[2] = {};
        float  pxBackTop[2]  = {};
        float  pxFrontLow[2] = {};


        Assert::IsTrue (SceneCamera::TransformPoint (comp.driveWorld[0], frontTop, world));
        Assert::IsTrue (SceneCamera::ProjectToScreen (comp.viewProj, world, comp.viewportPx, pxFrontTop));

        Assert::IsTrue (SceneCamera::TransformPoint (comp.driveWorld[0], backTop, world));
        Assert::IsTrue (SceneCamera::ProjectToScreen (comp.viewProj, world, comp.viewportPx, pxBackTop));

        Assert::IsTrue (SceneCamera::TransformPoint (comp.driveWorld[0], frontLow, world));
        Assert::IsTrue (SceneCamera::ProjectToScreen (comp.viewProj, world, comp.viewportPx, pxFrontLow));

        return (pxFrontTop[1] - pxBackTop[1]) / (pxFrontLow[1] - pxBackTop[1]);
    }

    TEST_METHOD (Compute_Is_Deterministic)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1120, 768 };
        DeskSceneComposition  a;
        DeskSceneComposition  b;



        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, a));
        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, b));

        Assert::AreEqual (0, memcmp (&a, &b, sizeof (a)));
    }

    TEST_METHOD (A_Drive_On_A_Disk_IIc_Sits_Back_For_Its_Door)
    {
        DeskSceneMetrics      metrics  = MakeMetrics();
        RECT                  vp       = { 0, 0, 1120, 768 };
        DeskSceneComposition  comp;
        float                 lo[3]    = {};
        float                 hi[3]    = {};
        float                 front[3] = {};



        AddExtraModel (metrics, DeskDriveModel::Disk2c,       DeskDriveSpot::RightStack, 0);
        AddExtraModel (metrics, DeskDriveModel::Disk2c,       DeskDriveSpot::RightStack, 1);
        AddExtraModel (metrics, DeskDriveModel::Apple35Drive, DeskDriveSpot::RightStack, 2);
        metrics.extras[0].doorClearMm = 10.0f;
        metrics.extras[1].doorClearMm = 10.0f;

        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 0, metrics, comp));

        for (int i = 0; i < 3; i++)
        {
            GetWorldBox (comp.extraWorld[i], metrics.extras[i].min, metrics.extras[i].max, lo, hi);
            front[i] = hi[2];
        }

        Assert::IsTrue (std::abs (front[0] - front[1] - 10.0f) < 0.01f, L"a Disk //c on a Disk //c sits back by the door's clearance");
        Assert::IsTrue (std::abs (front[1] - front[2] - 10.0f) < 0.01f, L"so does a drive on the upper one");
    }

    TEST_METHOD (Sliding_Frames_The_Monitor_Alone_At_Every_Progress)
    {
        DeskSceneMetrics      metrics   = MakeMetrics();
        RECT                  vp        = { 0, 0, 1120, 768 };
        DeskSceneComposition  alone;
        float                 steps[]   = { 0.0f, 0.5f, 1.0f };



        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 0, metrics, alone));

        for (float progress : steps)
        {
            DeskSceneComposition  sliding;



            AssertSucceeded (DeskSceneLayout::ComputeSliding (vp, 96, 2, metrics, progress, kSlideClearPx, sliding));

            Assert::AreEqual (0, memcmp (alone.viewProj, sliding.viewProj, sizeof (alone.viewProj)), L"the camera is the monitor-only camera");
            Assert::AreEqual (0, memcmp (alone.monitorWorld, sliding.monitorWorld, sizeof (alone.monitorWorld)), L"the monitor stays on the desk");
            Assert::AreEqual (0, memcmp (&alone.glassRectPx, &sliding.glassRectPx, sizeof (RECT)));
        }
    }

    TEST_METHOD (Sliding_At_Zero_Omits_The_Devices)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1120, 768 };
        DeskSceneComposition  comp;



        metrics.hasRecorder = true;

        AssertSucceeded (DeskSceneLayout::ComputeSliding (vp, 96, 2, metrics, 0.0f, kSlideClearPx, comp));

        Assert::AreEqual (0, comp.driveCount);
        Assert::AreEqual (0, comp.hasRecorder);
    }

    TEST_METHOD (Slide_Span_Runs_From_The_Leftmost_To_The_Rightmost_Sliding_Device)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1120, 768 };
        DeskSceneComposition  comp;
        RECT                  bounds  = {};



        AddExtraModel (metrics, DeskDriveModel::ProFile, DeskDriveSpot::LeftStack, 0);

        AssertSucceeded (DeskSceneLayout::ComputeSliding (vp, 96, 2, metrics, 1.0f, kSlideClearPx, comp));

        Assert::IsTrue (DeskSceneLayout::GetSlideBoundsPx (comp, bounds));
        Assert::AreEqual (std::min (comp.driveRectPx[0].left,  comp.driveRectPx[1].left),  bounds.left);
        Assert::AreEqual (std::max (comp.driveRectPx[0].right, comp.driveRectPx[1].right), bounds.right);
        Assert::IsTrue (bounds.left > comp.extraRectPx[0].left, L"the hard disk on the desk does not slide");
        Assert::IsTrue (bounds.left > vp.left && bounds.right < vp.right, L"the bounds are narrower than the window");
    }

    TEST_METHOD (Slide_Span_Is_Empty_With_The_Slide_Down)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1120, 768 };
        DeskSceneComposition  comp;
        RECT                  bounds  = {};



        AssertSucceeded (DeskSceneLayout::ComputeSliding (vp, 96, 2, metrics, 0.0f, kSlideClearPx, comp));

        Assert::IsFalse (DeskSceneLayout::GetSlideBoundsPx (comp, bounds));
    }

    // The drive bar is drawn over the scene, so it must stay under the drives
    // all the way up.
    TEST_METHOD (Sliding_Drive_Bar_Stays_Under_The_Rising_Drives)
    {
        constexpr int     kBarPx  = 90;
        constexpr int     kGapPx  = 8;
        DeskSceneMetrics  metrics = MakeMetrics();
        RECT              vp      = { 0, 0, 1120, 768 };
        float             before  = 0.0f;



        for (int step = 1; step <= 20; step++)
        {
            float                 progress = (float) step / 20.0f;
            float                 share    = 0.0f;
            DeskSceneComposition  comp;
            RECT                  bounds   = {};

            AssertSucceeded (DeskSceneLayout::ComputeSliding (vp, 96, 2, metrics, progress, kBarPx + kGapPx, comp));

            share = DeskSceneLayout::GetBarShareUnderDevices (comp, vp.bottom, kGapPx, kBarPx, progress);

            Assert::IsTrue (DeskSceneLayout::GetSlideBoundsPx (comp, bounds));
            Assert::IsTrue (share >= before, L"the bar only rises");
            Assert::IsTrue (share == 0.0f || (float) vp.bottom - share * kBarPx >= (float) bounds.bottom - 1.0f,
                            L"the bar's top is under the drives");

            before = share;
        }

        Assert::AreEqual (1.0f, before, L"the bar ends fully up");
    }


    TEST_METHOD (Sliding_Drive_Bar_Follows_The_Progress_With_No_Sliding_Devices)
    {
        DeskSceneComposition  comp;

        Assert::AreEqual (0.4f, DeskSceneLayout::GetBarShareUnderDevices (comp, 768, 8, 90, 0.4f));
    }


    TEST_METHOD (Sliding_Raises_The_Drives_In_Front_Of_The_Monitor)
    {
        DeskSceneMetrics      metrics       = MakeMetrics();
        RECT                  vp            = { 0, 0, 1120, 768 };
        DeskSceneComposition  quarter;
        DeskSceneComposition  half;
        DeskSceneComposition  full;
        float                 driveBackZ    = 0.0f;
        float                 monitorFrontZ = -metrics.monitorMin[1];



        AssertSucceeded (DeskSceneLayout::ComputeSliding (vp, 96, 2, metrics, 0.25f, kSlideClearPx, quarter));
        AssertSucceeded (DeskSceneLayout::ComputeSliding (vp, 96, 2, metrics, 0.5f,  kSlideClearPx, half));
        AssertSucceeded (DeskSceneLayout::ComputeSliding (vp, 96, 2, metrics, 1.0f,  kSlideClearPx, full));

        Assert::AreEqual (2, full.driveCount);
        Assert::IsTrue (quarter.driveRectPx[0].top > half.driveRectPx[0].top, L"the drives rise as the slide progresses");
        Assert::IsTrue (half.driveRectPx[0].top > full.driveRectPx[0].top);
        Assert::IsTrue (full.driveRectPx[0].top < vp.bottom, L"fully up, the drives are in the frame");
        Assert::IsTrue (full.driveRectPx[0].bottom <= vp.bottom - kSlideClearPx + 1, L"fully up, the fronts and the labels are inside the frame");

        // Model Y points back and maps to world -Z at the row's scale (cell 0),
        // so a drive's back is its world Z less its scaled rearmost model Y.
        driveBackZ = full.driveWorld[0][14] - full.driveWorld[0][0] * metrics.driveMax[1];
        Assert::IsTrue (driveBackZ >= monitorFrontZ + DeskSceneLayout::kSlideMonitorGapMm - 0.01f,
                        L"the drives are wholly in front of the monitor, never inside it");
        Assert::IsTrue (full.driveWorld[0][0] < 1.0f, L"nearer the eye than the monitor, the drives are scaled to look its size");
    }

    //  THE DOCK MAGNIFIES UNDER THE POINTER: the drive under it grows, a drive
    //  far from it does not, the row spreads so nothing overlaps, and every
    //  back stays clear of the monitor.
    TEST_METHOD (Dock_Magnifies_Under_The_Pointer)
    {
        DeskSceneMetrics      metrics       = MakeMetrics();
        RECT                  vp            = { 0, 0, 1120, 768 };
        DeskSceneComposition  rest;
        DeskSceneComposition  grown;
        DeskDockHover         hover;
        float                 lo[3]         = {};
        float                 hi[3]         = {};
        float                 prevRight     = -FLT_MAX;
        float                 monitorFrontZ = -metrics.monitorMin[1];



        for (int i = 0; i < 4; i++)
        {
            AddExtraModel (metrics, DeskDriveModel::Apple35Drive, DeskDriveSpot::RightStack, i);
        }

        AssertSucceeded (DeskSceneLayout::ComputeSliding (vp, 96, 2, metrics, 1.0f, kSlideClearPx, rest));

        hover.pointerPx = (float) (rest.driveRectPx[0].left + rest.driveRectPx[0].right) * 0.5f;
        hover.strength  = 1.0f;

        AssertSucceeded (DeskSceneLayout::ComputeSliding (vp, 96, 2, metrics, 1.0f, kSlideClearPx, grown, DeskSceneView {}, hover));

        float  most = grown.dockFullScale * DeskSceneLayout::kDockMostOfFullSize;

        Assert::IsTrue (most > rest.driveWorld[0][0], L"the most is bigger than the dock's rest size");
        Assert::IsTrue (grown.driveWorld[0][0] > most * 0.97f && grown.driveWorld[0][0] <= most + 1e-4f,
                        L"the drive under the pointer grows to the most and no more");
        Assert::IsTrue (grown.driveRectPx[0].bottom <= vp.bottom - kSlideClearPx + 1, L"the grown drive and its label are in the frame");
        Assert::IsTrue (std::abs (grown.extraWorld[3][0] - rest.extraWorld[3][0]) < 1e-4f, L"a drive far from the pointer does not");
        Assert::IsTrue (grown.driveRectPx[0].left <= (LONG) hover.pointerPx && (LONG) hover.pointerPx <= grown.driveRectPx[0].right,
                        L"the grown drive is still under the pointer");

        for (int i = -2; i < 4; i++)
        {
            const float  * world = (i < 0) ? grown.driveWorld[i + 2] : grown.extraWorld[i];
            const float  * mlo   = (i < 0) ? metrics.driveMin : metrics.extras[i].min;
            const float  * mhi   = (i < 0) ? metrics.driveMax : metrics.extras[i].max;

            GetWorldBox (world, mlo, mhi, lo, hi);
            Assert::IsTrue (lo[0] >= prevRight - 0.01f, L"the grown row does not overlap");
            Assert::IsTrue (lo[2] >= monitorFrontZ + DeskSceneLayout::kSlideMonitorGapMm - 0.01f, L"every back is clear of the monitor");
            prevRight = hi[0];
        }
    }

    //  A DOCK WITH ONE DRIVE GROWS IT IN PLACE: to the most, centered
    //  where it was, wherever on it the pointer is.
    TEST_METHOD (Dock_With_One_Drive_Grows_In_Place)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1120, 768 };
        DeskSceneComposition  rest;
        DeskSceneComposition  grown;
        DeskDockHover         hover;
        float                 lo[3]   = {};
        float                 hi[3]   = {};
        float                 restCx  = 0.0f;



        metrics.hasRecorder = false;
        AddExtraModel (metrics, DeskDriveModel::Apple35Plus, DeskDriveSpot::RightStack, 0);

        AssertSucceeded (DeskSceneLayout::ComputeSliding (vp, 96, 0, metrics, 1.0f, kSlideClearPx, rest));

        hover.pointerPx = (float) rest.extraRectPx[0].left + 2.0f;
        hover.strength  = 1.0f;

        AssertSucceeded (DeskSceneLayout::ComputeSliding (vp, 96, 0, metrics, 1.0f, kSlideClearPx, grown, DeskSceneView {}, hover));

        GetWorldBox (rest.extraWorld[0], metrics.extras[0].min, metrics.extras[0].max, lo, hi);
        restCx = (lo[0] + hi[0]) * 0.5f;
        GetWorldBox (grown.extraWorld[0], metrics.extras[0].min, metrics.extras[0].max, lo, hi);

        Assert::IsTrue (std::abs (grown.extraWorld[0][0] - grown.dockFullScale * DeskSceneLayout::kDockMostOfFullSize) < 1e-4f,
                        L"the drive grows to the most");
        Assert::IsTrue (grown.extraRectPx[0].bottom <= vp.bottom - kSlideClearPx + 1, L"the grown drive and its label are in the frame");
        Assert::IsTrue (std::abs ((lo[0] + hi[0]) * 0.5f - restCx) < 0.01f, L"the drive does not move sideways");
    }

    //  A HARD DISK STAYS ON THE DESK UNDER AUTO-HIDE: only the floppy drives
    //  and the recorder are in the dock, and the hard disk is drawn whether
    //  the dock is up or down.
    TEST_METHOD (Sliding_Keeps_The_Hard_Disk_On_The_Desk)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1120, 768 };
        DeskSceneComposition  hidden;
        DeskSceneComposition  full;



        AddExtraModel (metrics, DeskDriveModel::ProFile,      DeskDriveSpot::LeftStack,  0);
        AddExtraModel (metrics, DeskDriveModel::Apple35Drive, DeskDriveSpot::RightStack, 0);

        AssertSucceeded (DeskSceneLayout::ComputeSliding (vp, 96, 2, metrics, 0.0f, kSlideClearPx, hidden));
        AssertSucceeded (DeskSceneLayout::ComputeSliding (vp, 96, 2, metrics, 1.0f, kSlideClearPx, full));

        Assert::IsTrue  (hidden.IsExtraShown (0), L"the hard disk is on the desk with the dock down");
        Assert::IsFalse (hidden.IsExtraShown (1), L"the docked drive is not drawn with the dock down");
        Assert::AreEqual (0, full.extraDocked[0]);
        Assert::AreEqual (1, full.extraDocked[1]);
        Assert::IsTrue  (memcmp (hidden.extraWorld[0], full.extraWorld[0], sizeof (full.extraWorld[0])) == 0,
                         L"the hard disk does not move with the dock");
        Assert::IsTrue  (full.extraRectPx[0].right <= full.monitorRectPx.left + 1, L"the hard disk is in its stack left of the monitor");
    }

    //  A DESK WITH NO DISK II SLIDES ITS OTHER DRIVES: a //c Plus has only
    //  3.5-inch drives, and they rise in front of the monitor like a pair.
    TEST_METHOD (Sliding_Raises_The_Extra_Drives_Without_A_Disk_II)
    {
        DeskSceneMetrics      metrics       = MakeMetrics();
        RECT                  vp            = { 0, 0, 1120, 768 };
        DeskSceneComposition  hidden;
        DeskSceneComposition  full;
        float                 lo[3]         = {};
        float                 hi[3]         = {};
        float                 left          = 0.0f;
        float                 monitorFrontZ = -metrics.monitorMin[1];



        AddExtraModel (metrics, DeskDriveModel::Apple35Drive, DeskDriveSpot::RightStack, 0);
        AddExtraModel (metrics, DeskDriveModel::Apple35Drive, DeskDriveSpot::RightStack, 1);

        AssertSucceeded (DeskSceneLayout::ComputeSliding (vp, 96, 0, metrics, 0.0f, kSlideClearPx, hidden));
        AssertSucceeded (DeskSceneLayout::ComputeSliding (vp, 96, 0, metrics, 1.0f, kSlideClearPx, full));

        Assert::IsFalse (hidden.IsExtraShown (0) || hidden.IsExtraShown (1), L"hidden, the drives are not drawn");
        Assert::IsTrue  (full.IsExtraShown (0) && full.IsExtraShown (1));
        Assert::IsTrue  (full.extraRectPx[0].bottom == full.extraRectPx[1].bottom ||
                         std::abs (full.extraRectPx[0].bottom - full.extraRectPx[1].bottom) <= 2, L"the dock is one row, not a stack");
        Assert::IsTrue (full.extraRectPx[0].top < vp.bottom, L"fully up, the drives are in the frame");
        Assert::IsTrue (full.extraRectPx[0].bottom <= vp.bottom - kSlideClearPx + 1, L"their fronts are inside the frame");

        GetWorldBox (full.extraWorld[0], metrics.extras[0].min, metrics.extras[0].max, lo, hi);
        Assert::IsTrue (lo[2] >= monitorFrontZ + DeskSceneLayout::kSlideMonitorGapMm - 0.01f,
                        L"the drives are wholly in front of the monitor");
        left = lo[0];
        GetWorldBox (full.extraWorld[1], metrics.extras[1].min, metrics.extras[1].max, lo, hi);
        Assert::IsTrue (std::abs ((left + hi[0]) * 0.5f) < 1.0f, L"the row is centered under the monitor");
    }

    // In a tall frame the desk is far above the bottom, and the drives stop
    // below it, at the floor.
    TEST_METHOD (Sliding_Drives_Stop_At_The_Floor_Of_A_Tall_Frame)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1120, 1400 };
        DeskSceneComposition  comp;



        AssertSucceeded (DeskSceneLayout::ComputeSliding (vp, 96, 2, metrics, 1.0f, kSlideClearPx, comp));

        Assert::IsTrue (comp.driveRectPx[0].bottom <= vp.bottom - kSlideClearPx + 1, L"clear of the floor");
        Assert::IsTrue (comp.driveRectPx[0].bottom >= vp.bottom - kSlideClearPx - 2, L"and no farther above it");
    }


    TEST_METHOD (Sliding_Row_Rests_At_Half_True_Size_When_That_Fits)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1120, 768 };
        DeskSceneComposition  comp;



        // With this recorder, the row at its true size is wider than the frame,
        // and at half that size it is not.
        metrics.hasRecorder    = true;
        metrics.recorderMin[0] = 0.0f;   metrics.recorderMax[0] = 230.0f;
        metrics.recorderMin[1] = 0.0f;   metrics.recorderMax[1] = 150.0f;
        metrics.recorderMin[2] = 0.0f;   metrics.recorderMax[2] = 50.0f;

        AssertSucceeded (DeskSceneLayout::ComputeSliding (vp, 96, 2, metrics, 1.0f, kSlideClearPx, comp));

        Assert::AreEqual (comp.dockFullScale * 0.5f, comp.driveWorld[0][0], 0.001f);
    }

    TEST_METHOD (Sliding_Row_Fits_Within_The_Frame)
    {
        DeskSceneMetrics      metrics     = MakeMetrics();
        RECT                  narrow      = { 0, 0, 700, 900 };
        RECT                  wide        = { 0, 0, 2400, 768 };
        DeskSceneComposition  comp;
        float                 narrowScale = 0.0f;



        // A recorder about the size of the real one, so the row is wider than
        // the monitor.
        metrics.hasRecorder    = true;
        metrics.recorderMin[0] = 0.0f;   metrics.recorderMax[0] = 230.0f;
        metrics.recorderMin[1] = 0.0f;   metrics.recorderMax[1] = 150.0f;
        metrics.recorderMin[2] = 0.0f;   metrics.recorderMax[2] = 50.0f;

        AssertSucceeded (DeskSceneLayout::ComputeSliding (narrow, 96, 2, metrics, 1.0f, kSlideClearPx, comp));

        Assert::IsTrue (comp.driveRectPx[0].left    >= narrow.left,  L"the row is inside the frame on the left");
        Assert::IsTrue (comp.recorderRectPx.right   <= narrow.right, L"the recorder is inside the frame on the right");

        narrowScale = comp.driveWorld[0][0];

        AssertSucceeded (DeskSceneLayout::ComputeSliding (wide, 96, 2, metrics, 1.0f, kSlideClearPx, comp));

        Assert::IsTrue (comp.driveWorld[0][0] > narrowScale, L"only a row wider than the frame is shrunk to fit");
        Assert::IsTrue (comp.recorderRectPx.right <= wide.right);
    }

    static void AddExtra (DeskSceneMetrics & metrics, DeskDriveModel model, DeskDriveSpot spot, int level, float w, float d, float h)
    {
        DeskExtraMetrics  & extra = metrics.extras[metrics.extraCount++];



        extra.model  = model;
        extra.spot   = spot;
        extra.level  = level;
        extra.max[0] = w;
        extra.max[1] = d;
        extra.max[2] = h;
    }


    //  THE HD20SC SITS TO THE LEFT OF THE STACK, clear of the drives, and
    //  inside the frame, in the fitted and the sliding compositions alike.
    TEST_METHOD (HardDisk_Sits_Left_Of_The_Stack)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1600, 900 };
        DeskSceneComposition  comp;



        AddExtra (metrics, DeskDriveModel::HardDisk20SC, DeskDriveSpot::LeftStack, 0, 245.0f, 290.0f, 76.0f);

        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, comp));

        Assert::AreEqual (1, comp.extraCount);
        Assert::IsTrue   (comp.extraWorld[0][12] + 245.0f <= comp.driveWorld[0][12] + metrics.driveMin[0], L"the hard disk is left of the drives, without overlap");
        Assert::IsTrue   (comp.extraRectPx[0].left  >= vp.left,                  L"and inside the frame");

        AssertSucceeded (DeskSceneLayout::ComputeSliding (vp, 96, 2, metrics, 1.0f, kSlideClearPx, comp));

        Assert::AreEqual (1, comp.extraCount);
        Assert::IsTrue   (comp.extraRectPx[0].left  >= vp.left);
        Assert::IsTrue   (comp.extraWorld[0][12] + 245.0f * comp.extraWorld[0][0] <= comp.driveWorld[0][12] + metrics.driveMin[0] * comp.driveWorld[0][0]);
    }


    //  A ProFile under the monitor lifts it by the ProFile's height, and the
    //  Disk II pair stacks on the right, the upper drive standing on the
    //  lower.
    TEST_METHOD (ProFile_UnderTheMonitor_DrivesStackOnTheRight)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1600, 900 };
        DeskSceneComposition  comp;
        DeskSceneComposition  plain;



        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 0, metrics, plain));

        AddExtra (metrics, DeskDriveModel::ProFile, DeskDriveSpot::UnderMonitor, 0, 439.0f, 225.0f, 114.0f);
        metrics.driveSpot     = DeskDriveSpot::RightStack;
        metrics.driveLevel[0] = 0;
        metrics.driveLevel[1] = 1;

        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, comp));

        Assert::AreEqual (1, comp.extraCount);
        Assert::AreEqual (114.0f, comp.monitorWorld[13] + metrics.monitorMin[2], 0.01f, L"the monitor's feet are on the ProFile");
        Assert::IsTrue   (comp.driveWorld[1][13] > comp.driveWorld[0][13], L"drive 2 stands on drive 1");
        Assert::AreEqual (comp.driveWorld[0][12], comp.driveWorld[1][12], 0.01f, L"in one column");
        Assert::IsTrue   (comp.driveWorld[0][12] + metrics.driveMin[0] >= comp.extraWorld[0][12] + 439.0f, L"right of the ProFile");
    }


    //  A Sider stands on the left, beside the machine, with the monitor on
    //  the desk and the Disk II pair stacked on the right.
    TEST_METHOD (Sider_OnTheLeft_DrivesStackOnTheRight)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1600, 900 };
        DeskSceneComposition  comp;



        AddExtra (metrics, DeskDriveModel::Sider, DeskDriveSpot::LeftStack, 0, 86.4f, 406.4f, 190.5f);
        metrics.driveSpot     = DeskDriveSpot::RightStack;
        metrics.driveLevel[0] = 0;
        metrics.driveLevel[1] = 1;

        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, comp));

        Assert::AreEqual (1, comp.extraCount);
        Assert::AreEqual (0.0f, comp.monitorWorld[13], 0.01f, L"the monitor is on the desk");
        Assert::IsTrue   (comp.extraRectPx[0].right <= comp.driveRectPx[0].left, L"the Sider is left of the drives");
    }


    //  Two Siders at one level of the left stack stand side by side on the
    //  desk, not one on top of the other.
    TEST_METHOD (TwoSiders_StandSideBySide)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1600, 900 };
        DeskSceneComposition  comp;



        AddExtra (metrics, DeskDriveModel::Sider, DeskDriveSpot::LeftStack, 0, 86.4f, 406.4f, 190.5f);
        AddExtra (metrics, DeskDriveModel::Sider, DeskDriveSpot::LeftStack, 0, 86.4f, 406.4f, 190.5f);

        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, comp));

        Assert::AreEqual (2, comp.extraCount);
        Assert::AreEqual (0.0f, comp.extraWorld[0][13], 0.01f, L"the first Sider is on the desk");
        Assert::AreEqual (0.0f, comp.extraWorld[1][13], 0.01f, L"the second Sider is on the desk");
        Assert::IsTrue   (comp.extraWorld[0][12] + 86.4f <= comp.extraWorld[1][12], L"the second Sider is right of the first, without overlap");
    }


    //  Hard disks on the left and floppies on the right, each a stack, with
    //  nothing under the monitor.
    TEST_METHOD (Stacks_OnBothSides)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1600, 900 };
        DeskSceneComposition  comp;



        AddExtra (metrics, DeskDriveModel::ProFile,      DeskDriveSpot::LeftStack,  0, 439.0f, 225.0f, 114.0f);
        AddExtra (metrics, DeskDriveModel::HardDisk20SC, DeskDriveSpot::LeftStack,  1, 245.0f, 290.0f, 76.0f);
        AddExtra (metrics, DeskDriveModel::UniDisk35,    DeskDriveSpot::RightStack, 0, 175.0f, 200.0f, 50.0f);
        metrics.driveSpot     = DeskDriveSpot::RightStack;
        metrics.driveLevel[0] = 1;
        metrics.driveLevel[1] = 2;

        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, comp));

        Assert::AreEqual (0.0f, comp.monitorWorld[13], 0.01f, L"the monitor is on the desk");
        Assert::AreEqual (114.0f, comp.extraWorld[1][13], 0.01f, L"the HD20SC stands on the ProFile");
        Assert::IsTrue   (comp.driveWorld[0][13] >= 50.0f - 0.01f, L"drive 1 stands on the UniDisk");
        Assert::IsTrue   (comp.extraRectPx[0].right <= comp.driveRectPx[0].left, L"the left stack is left of the right one");
    }

    //  A model's bounds, as the baked model in Resources/Models has them. The
    //  feet are below z = 0.
    static void AddExtraModel (DeskSceneMetrics & metrics, DeskDriveModel model, DeskDriveSpot spot, int level)
    {
        DeskExtraMetrics  & extra = metrics.extras[metrics.extraCount++];
        float               lo[3] = { 0.0f, -0.9f, -3.0f };
        float               hi[3] = { 120.65f, 218.55f, 46.99f };



        if (model == DeskDriveModel::HardDisk20SC)
        {
            lo[1] = -0.3f;
            hi[0] = 245.0f;  hi[1] = 296.0f;  hi[2] = 76.0f;
        }
        else if (model == DeskDriveModel::ProFile)
        {
            lo[1] = -0.85f;   lo[2] = -10.0f;
            hi[0] = 438.91f;  hi[1] = 227.27f;  hi[2] = 101.51f;
        }
        else if (model == DeskDriveModel::Sider)
        {
            lo[1] = 0.0f;
            hi[0] = 86.4f;  hi[1] = 406.4f;  hi[2] = 190.5f;
        }

        extra.model = model;
        extra.spot  = spot;
        extra.level = level;
        memcpy (extra.min, lo, sizeof (lo));
        memcpy (extra.max, hi, sizeof (hi));
    }


    //  The world box of a model box placed by `world`.
    static void GetWorldBox (const float world[16], const float modelMin[3], const float modelMax[3], float outMin[3], float outMax[3])
    {
        for (int axis = 0; axis < 3; axis++)
        {
            outMin[axis] =  FLT_MAX;
            outMax[axis] = -FLT_MAX;
        }

        for (int corner = 0; corner < 8; corner++)
        {
            float  modelPt[3] = { (corner & 1) ? modelMax[0] : modelMin[0],
                                  (corner & 2) ? modelMax[1] : modelMin[1],
                                  (corner & 4) ? modelMax[2] : modelMin[2] };
            float  worldPt[3] = {};

            Assert::IsTrue (SceneCamera::TransformPoint (world, modelPt, worldPt));

            for (int axis = 0; axis < 3; axis++)
            {
                outMin[axis] = std::min (outMin[axis], worldPt[axis]);
                outMax[axis] = std::max (outMax[axis], worldPt[axis]);
            }
        }
    }


    //  The drives as DeskDrivePlan places them, composed as the shell
    //  composes them: the Disk II pair is the scene's drives, and every other
    //  drive on the desk is an extra. Every placed box is clear of every
    //  other, and every drive on the desk is placed.
    static void AssertPlacedWithoutOverlap (const std::vector<DeskDrive> & drives,
                                            DeskClassPlace                 floppies,
                                            DeskClassPlace                 hardDisks,
                                            bool                           beside)
    {
        constexpr float  kTouchMm = 0.5f;

        DeskSceneMetrics                   metrics    = MakeMetrics();
        RECT                               vp         = { 0, 0, 1600, 900 };
        DeskSceneComposition               comp;
        std::vector<DeskDrivePlacement>    plan       = DeskDrivePlan::Place (drives, floppies, hardDisks, metrics.monitorMax[0] - metrics.monitorMin[0], beside);
        int                                driveCount = 0;
        int                                onDesk     = 0;
        std::vector<std::array<float, 6>>  boxes;
        std::wstring                       what       = std::format (L"{} drives, floppies {}, hard disks {}, beside {}", drives.size(), (int) floppies, (int) hardDisks, beside);



        for (const DeskDrivePlacement & placed : plan)
        {
            if (placed.spot == DeskDriveSpot::DriveBar)
            {
                continue;
            }

            onDesk++;

            if (DeskDrivePlan::IsDiskII (placed.drive.model))
            {
                driveCount++;
                metrics.driveSpot = placed.spot;

                if (placed.drive.drive >= 0 && placed.drive.drive < 2)
                {
                    metrics.driveLevel[placed.drive.drive] = placed.level;
                }
            }
            else
            {
                AddExtraModel (metrics, placed.drive.model, placed.spot, placed.level);
            }
        }

        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, driveCount, metrics, comp));
        Assert::AreEqual (onDesk, comp.driveCount + comp.extraCount, (L"every drive on the desk is placed: " + what).c_str());

        {
            std::array<float, 6>  box = {};

            GetWorldBox (comp.monitorWorld, metrics.monitorMin, metrics.monitorMax, &box[0], &box[3]);
            boxes.push_back (box);

            for (int i = 0; i < comp.driveCount; i++)
            {
                GetWorldBox (comp.driveWorld[i], metrics.driveMin, metrics.driveMax, &box[0], &box[3]);
                boxes.push_back (box);
            }

            for (int i = 0; i < comp.extraCount; i++)
            {
                GetWorldBox (comp.extraWorld[i], metrics.extras[i].min, metrics.extras[i].max, &box[0], &box[3]);
                boxes.push_back (box);
            }
        }

        for (size_t a = 0; a < boxes.size(); a++)
        {
            for (size_t b = a + 1; b < boxes.size(); b++)
            {
                bool  overlaps = true;

                for (int axis = 0; axis < 3; axis++)
                {
                    overlaps = overlaps && boxes[a][axis] < boxes[b][axis + 3] - kTouchMm && boxes[b][axis] < boxes[a][axis + 3] - kTouchMm;
                }

                Assert::IsFalse (overlaps, std::format (L"boxes {} ({:.1f} {:.1f} {:.1f} - {:.1f} {:.1f} {:.1f}) and {} ({:.1f} {:.1f} {:.1f} - {:.1f} {:.1f} {:.1f}) overlap: {}",
                                                        a, boxes[a][0], boxes[a][1], boxes[a][2], boxes[a][3], boxes[a][4], boxes[a][5],
                                                        b, boxes[b][0], boxes[b][1], boxes[b][2], boxes[b][3], boxes[b][4], boxes[b][5], what).c_str());
            }
        }
    }


    //  EVERY CONFIGURATION THE MACHINE TAB ALLOWS is placed without overlap:
    //  a //e's Disk II drives with a SCSI card's hard disks, a ProFile, a
    //  UniDisk 3.5 chain and a 3.5 controller card's drives; a //c's drives
    //  with a UniDisk chain; and a //c Plus's built-in drive with its chain.
    //  Each with every class place, and the floppy pair beside the monitor
    //  or under it.
    TEST_METHOD (EveryConfiguration_PlacesTheDrivesWithoutOverlap)
    {
        constexpr DeskClassPlace  kPlaces[] = { DeskClassPlace::Auto, DeskClassPlace::Desk, DeskClassPlace::Bar };

        std::vector<std::vector<DeskDrive>>  configs;



        for (int diskIi = 0; diskIi <= 2; diskIi++)
        {
            for (int scsi : { 0, 1, 2, 3, 7 })
            {
                for (int proFile = 0; proFile <= 1; proFile++)
                {
                    for (int uniDisk : { 0, 1, 2, 4 })
                    {
                        for (int apple35 = 0; apple35 <= 2; apple35++)
                        {
                            std::vector<DeskDrive>  drives;

                            for (int i = 0; i < diskIi;  i++) { drives.push_back ({ DeskDriveModel::DiskII,       6, i }); }
                            for (int i = 0; i < scsi;    i++) { drives.push_back ({ DeskDriveModel::HardDisk20SC, 7, i }); }
                            for (int i = 0; i < proFile; i++) { drives.push_back ({ DeskDriveModel::ProFile,      4, i }); }
                            for (int i = 0; i < uniDisk; i++) { drives.push_back ({ DeskDriveModel::UniDisk35,    5, i }); }
                            for (int i = 0; i < apple35; i++) { drives.push_back ({ DeskDriveModel::Apple35Drive, 2, i }); }

                            configs.push_back (drives);
                        }
                    }
                }
            }
        }

        for (int diskIi = 0; diskIi <= 2; diskIi++)
        {
            for (int sider = 1; sider <= 2; sider++)
            {
                for (int proFile = 0; proFile <= 1; proFile++)
                {
                    std::vector<DeskDrive>  drives;

                    for (int i = 0; i < diskIi;  i++) { drives.push_back ({ DeskDriveModel::DiskII,  6, i }); }
                    for (int i = 0; i < sider;   i++) { drives.push_back ({ DeskDriveModel::Sider,   7, i }); }
                    for (int i = 0; i < proFile; i++) { drives.push_back ({ DeskDriveModel::ProFile, 4, i }); }

                    configs.push_back (drives);
                }
            }
        }

        for (int uniDisk = 0; uniDisk <= 3; uniDisk++)
        {
            for (int external = 0; external <= 1; external++)
            {
                std::vector<DeskDrive>  drives = { { DeskDriveModel::Disk2c, 0, 0, true } };

                for (int i = 0; i < uniDisk; i++) { drives.push_back ({ DeskDriveModel::UniDisk35, 0, i + 1 }); }

                if (external != 0)
                {
                    drives.push_back ({ DeskDriveModel::Disk2c, 0, 1 });
                }

                configs.push_back (drives);
            }
        }

        for (int apple35 = 0; apple35 <= 2; apple35++)
        {
            for (int uniDisk = 0; uniDisk <= 2; uniDisk++)
            {
                for (int floppy = 0; floppy <= 1; floppy++)
                {
                    std::vector<DeskDrive>  drives = { { DeskDriveModel::Apple35Plus, 0, 0, true } };

                    for (int i = 0; i < apple35; i++) { drives.push_back ({ DeskDriveModel::Apple35Drive, 0, i + 1 }); }
                    for (int i = 0; i < uniDisk; i++) { drives.push_back ({ DeskDriveModel::UniDisk35,    0, apple35 + i + 1 }); }
                    for (int i = 0; i < floppy;  i++) { drives.push_back ({ DeskDriveModel::Disk2c,       0, apple35 + uniDisk + 1 }); }

                    configs.push_back (drives);
                }
            }
        }

        for (const std::vector<DeskDrive> & drives : configs)
        {
            for (DeskClassPlace floppies : kPlaces)
            {
                for (DeskClassPlace hardDisks : kPlaces)
                {
                    AssertPlacedWithoutOverlap (drives, floppies, hardDisks, false);
                    AssertPlacedWithoutOverlap (drives, floppies, hardDisks, true);
                }
            }
        }
    }


    //  Zooming out from the fitted view, then back in, is about the middle of
    //  the window, so the desk stays centered wherever the pointer is.
    TEST_METHOD (ZoomingOutFromTheFittedViewStaysCentered)
    {
        static constexpr float  kNotch = 1.15f;
        static constexpr float  kPtrX  = -0.15f;
        static constexpr float  kPtrY  = -0.84f;

        DeskSceneView           view;



        DeskSceneLayout::ZoomViewAt (view, 1.0f / kNotch, kPtrX, kPtrY);

        Assert::AreEqual (1.0f / kNotch, view.zoom, 0.0001f);
        Assert::AreEqual (0.0f, view.panX, 0.0001f, L"across, zoomed out");
        Assert::AreEqual (0.0f, view.panY, 0.0001f, L"down, zoomed out");

        DeskSceneLayout::ZoomViewAt (view, 1.0f, kPtrX, kPtrY);

        Assert::AreEqual (0.0f, view.panX, 0.0001f, L"across, back at the fitted size");
        Assert::AreEqual (0.0f, view.panY, 0.0001f, L"down, back at the fitted size");
    }


    //  Zooming in is about the pointer: the point under it doesn't move.
    TEST_METHOD (ZoomingInKeepsThePointUnderThePointer)
    {
        static constexpr float  kPtrX = 0.4f;
        static constexpr float  kPtrY = -0.3f;

        DeskSceneView           view;



        DeskSceneLayout::ZoomViewAt (view, 2.0f, kPtrX, kPtrY);

        Assert::AreEqual (kPtrX, view.zoom * kPtrX + view.panX, 0.0001f);
        Assert::AreEqual (kPtrY, view.zoom * kPtrY + view.panY, 0.0001f);
    }


    //  THE EYE IS AT THE CAMERA: in front of the desk, a seated
    //  viewer's distance from the monitor.
    TEST_METHOD (Eye_IsInFrontOfTheDesk)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1600, 900 };
        DeskSceneComposition  comp;
        float                 eye[3]  = {};



        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, comp));

        Assert::IsTrue (DeskSceneLayout::TryGetEyePoint (comp.viewProj, eye));
        Assert::IsTrue (eye[2] > DeskSceneLayout::kViewingDistanceMm * 0.5f,
                        std::format (L"the eye is in front of the desk, at z {}", eye[2]).c_str());
        Assert::IsTrue (std::fabs (eye[0]) < 1.0f, L"and on its centerline");
    }


    //  A DRIVE'S HOVER LABEL LIES ON ITS FRONT, parallel to it and just in
    //  front of it, across the middle of the face, and faces the viewer.
    TEST_METHOD (FaceLabel_LiesOnTheDrivesFront)
    {
        DeskSceneMetrics      metrics       = MakeMetrics();
        RECT                  vp            = { 0, 0, 1600, 900 };
        DeskSceneComposition  comp;
        float                 corners[4][3] = {};
        float                 normal[3]     = {};
        float                 frontPt[3]    = {};
        float                 front[3]      = {};
        float                 center[3]     = {};



        AddExtraModel (metrics, DeskDriveModel::UniDisk35, DeskDriveSpot::RightStack, 0);
        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 0, metrics, comp));

        Assert::IsTrue (DeskSceneLayout::TryMakeFaceLabelQuad (comp.extraWorld[0], metrics.extras[0].min, metrics.extras[0].max, 6.0f, corners, normal));

        frontPt[0] = (metrics.extras[0].min[0] + metrics.extras[0].max[0]) * 0.5f;
        frontPt[1] = metrics.extras[0].min[1];
        frontPt[2] = (metrics.extras[0].min[2] + metrics.extras[0].max[2]) * 0.5f;
        Assert::IsTrue (SceneCamera::TransformPoint (comp.extraWorld[0], frontPt, front));

        for (int c = 0; c < 4; c++)
        {
            float  ahead = (corners[c][0] - front[0]) * normal[0] + (corners[c][1] - front[1]) * normal[1] + (corners[c][2] - front[2]) * normal[2];

            Assert::IsTrue (ahead > 0.0f && ahead < 2.0f, std::format (L"corner {} is {} mm in front of the face", c, ahead).c_str());

            for (int axis = 0; axis < 3; axis++)
            {
                center[axis] += corners[c][axis] * 0.25f;
            }
        }

        Assert::IsTrue (corners[1][0] > corners[0][0], L"left to right as the face is seen");
        Assert::IsTrue (corners[0][1] > corners[2][1], L"top above bottom");
        Assert::IsTrue (DeskSceneLayout::GetFacing (comp.viewProj, center, normal) > 0.8f, L"seen nearly square on");
    }


    //  THE LABEL FADES OUT AS THE FACE TURNS AWAY and is gone from behind,
    //  where it has no thickness.
    TEST_METHOD (FaceLabel_FadesEdgeOnAndHidesFromBehind)
    {
        Assert::AreEqual (0.0f, DeskSceneLayout::GetFaceLabelAlpha (-0.5f), L"from behind");
        Assert::AreEqual (0.0f, DeskSceneLayout::GetFaceLabelAlpha (0.05f), L"edge-on");
        Assert::AreEqual (1.0f, DeskSceneLayout::GetFaceLabelAlpha (1.0f),  L"square on");
        Assert::IsTrue   (DeskSceneLayout::GetFaceLabelAlpha (0.25f) > 0.0f && DeskSceneLayout::GetFaceLabelAlpha (0.25f) < 1.0f, L"turning away");
    }


    TEST_METHOD (Empty_Viewport_Reports_S_FALSE)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 10, 10, 10, 300 };
        DeskSceneComposition  comp;



        Assert::AreEqual (S_FALSE, DeskSceneLayout::Compute (vp, 96, 2, metrics, comp));
    }

    TEST_METHOD (Invalid_Drive_Count_Asserts)
    {
        UnitTestHelpers::ExpectedEhmAssert  expect;
        DeskSceneMetrics                    metrics = MakeMetrics();
        RECT                                vp      = { 0, 0, 800, 600 };
        DeskSceneComposition                comp;



        AssertFailed (DeskSceneLayout::Compute (vp, 96, 3, metrics, comp));
        expect.RequireCount (1);
    }

    TEST_METHOD (Drive_Rects_Project_Disjoint_And_Ordered)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1120, 900 };
        DeskSceneComposition  comp;



        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, comp));

        // Both drives project to real rects inside the viewport, drive 0
        // left of drive 1 with a gap between them (the tooltip anchors and
        // drop targets the 2D widgets' OuterRects used to provide).
        for (int i = 0; i < 2; i++)
        {
            Assert::IsTrue (comp.driveRectPx[i].right > comp.driveRectPx[i].left);
            Assert::IsTrue (comp.driveRectPx[i].bottom > comp.driveRectPx[i].top);
            Assert::IsTrue (comp.driveRectPx[i].left >= vp.left);
            Assert::IsTrue (comp.driveRectPx[i].right <= vp.right);
        }

        Assert::IsTrue (comp.driveRectPx[0].right <= comp.driveRectPx[1].left);
    }

    //
    //  THE ORBIT TURNS THE MODELS, NOT THE EYE -- so from half a turn away
    //  the same two drives project mirrored: the one on the left appears on
    //  the right. The mirroring is what a user sees, and it is pinned first.
    //
    //  WHICH SIDE MOVES IS ALSO PART OF THE CONTRACT. The camera stays where
    //  it is and the devices' world transforms carry the rotation, because
    //  everything lit and shadowed is anchored in WORLD space: turning the
    //  eye instead leaves the room's lights fixed relative to the machines,
    //  so the shading and both shadow passes never change as the scene
    //  spins. A composition whose world matrices came back unchanged under
    //  yaw would be the camera-orbit regression, and is failed here.
    //
    //  And an absurd pitch must stay finite rather than blow up: ten radians
    //  is a legal number and the symptom of mishandling it is NaN rects, not
    //  an exception.
    //
    TEST_METHOD (Orbit_Yaw_Mirrors_The_View_And_Pitch_Clamps)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1120, 900 };
        DeskSceneComposition  front;
        DeskSceneComposition  behind;
        DeskSceneComposition  above;
        DeskSceneView         spun;
        DeskSceneView         wound;



        spun.orbitYawRad    = 3.1415927f;
        wound.orbitPitchRad = 10.0f;

        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, front));
        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, behind, 0, spun));
        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, above, 0, wound));

        // From the front, drive 0 is left of drive 1; from behind, mirrored.
        Assert::IsTrue (front.driveRectPx[0].right <= front.driveRectPx[1].left);
        Assert::IsTrue (behind.driveRectPx[1].right <= behind.driveRectPx[0].left);

        // The MODELS carried the turn: their world transforms differ, and
        // the camera's did not move.
        {
            bool  driveTurned   = false;
            bool  monitorTurned = false;

            for (int i = 0; i < 16; i++)
            {
                driveTurned   = driveTurned ||
                                std::abs (front.driveWorld[0][i] - behind.driveWorld[0][i]) > 1e-4f;
                monitorTurned = monitorTurned ||
                                std::abs (front.monitorWorld[i] - behind.monitorWorld[i]) > 1e-4f;
            }

            Assert::IsTrue (driveTurned);
            Assert::IsTrue (monitorTurned);
        }

        for (int i = 0; i < 16; i++)
        {
            Assert::AreEqual (front.viewProj[i], behind.viewProj[i], 1e-4f);
        }

        // Ten radians of pitch clamps to a steep look-down and still projects
        // finite geometry.
        for (int i = 0; i < 2; i++)
        {
            Assert::IsTrue (above.driveRectPx[i].right >= above.driveRectPx[i].left);
            Assert::IsTrue (above.driveRectPx[i].right - above.driveRectPx[i].left < 100000);
        }
    }

    //
    //  A MODERATE ORBIT KEEPS THE SCENE IN FRAME. The eye pivots about the
    //  gaze target, so a half-radian of yaw must leave the monitor's rect
    //  overlapping the viewport's middle third horizontally -- if it slides
    //  to an edge, the pivot is not the target and inspection is a fight.
    //
    TEST_METHOD (Orbit_Moderate_Yaw_Keeps_The_Monitor_Near_Center)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1120, 900 };
        DeskSceneComposition  comp;
        DeskSceneView         view;



        view.orbitYawRad   = 0.6f;
        view.orbitPitchRad = 0.2f;

        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, comp, 0, view));

        {
            long  cx = (comp.monitorRectPx.left + comp.monitorRectPx.right) / 2;

            Assert::IsTrue (cx > vp.right / 3,     L"monitor slid to the left edge");
            Assert::IsTrue (cx < vp.right * 2 / 3, L"monitor slid to the right edge");
        }
    }

    TEST_METHOD (Drive_Count_Maps_To_Placements)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1120, 768 };
        DeskSceneComposition  zero;
        DeskSceneComposition  one;
        DeskSceneComposition  two;



        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 0, metrics, zero));
        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 1, metrics, one));
        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, two));

        Assert::AreEqual (0, zero.driveCount);
        Assert::AreEqual (1, one.driveCount);
        Assert::AreEqual (2, two.driveCount);

        // A single drive centers on the scene axis; two flank it
        // symmetrically. Translation lives in row 3 of the world matrix,
        // offset by the model's own center -- devices are placed at true
        // size, so that offset is the whole correction.
        {
            float   driveCx = (metrics.driveMin[0] + metrics.driveMax[0]) * 0.5f;

            Assert::AreEqual (-driveCx, one.driveWorld[0][12], 0.01f);
            Assert::IsTrue   (two.driveWorld[0][12] < two.driveWorld[1][12]);
            Assert::AreEqual (-(two.driveWorld[0][12] + driveCx),
                              two.driveWorld[1][12] + driveCx, 0.01f);
        }
    }

    TEST_METHOD (Scene_Is_Contained_At_Extreme_Aspects)
    {
        DeskSceneMetrics  metrics = MakeMetrics();
        RECT              shapes[] = { { 0, 0, 1120, 768 },
                                       { 0, 0, 3000, 420 },
                                       { 0, 0, 420, 3000 },
                                       { 40, 60, 1000, 700 } };



        for (const RECT & vp : shapes)
        {
            DeskSceneComposition  comp;

            AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, comp));

            AssertDeviceContained (comp, comp.monitorWorld, metrics.monitorMin, metrics.monitorMax);
            AssertDeviceContained (comp, comp.driveWorld[0], metrics.driveMin, metrics.driveMax);
            AssertDeviceContained (comp, comp.driveWorld[1], metrics.driveMin, metrics.driveMax);
        }
    }

    TEST_METHOD (Every_Element_Rect_Lies_Inside_The_Scene_At_Every_Dpi)
    {
        DeskSceneMetrics  metrics  = MakeMetrics();
        RECT              viewport = { 0, 0, 1280, 800 };
        UINT              dpis[]   = { 96, 120, 144, 168, 192, 240, 288 };



        //  The pixel rects are what the chrome lays out against, hangs
        //  tooltips from, and offers as drop targets. Each one has to sit
        //  inside the scene it belongs to, and the scene inside the viewport,
        //  at every DPI a monitor reports -- a rect that escapes at 240 puts
        //  a drop target where nothing is drawn.
        for (UINT dpi : dpis)
        {
            for (int driveCount = 0; driveCount <= 2; driveCount++)
            {
                DeskSceneComposition  comp;
                std::wstring          where = std::format (L"dpi {} with {} drive(s)", dpi, driveCount);

                AssertSucceeded (DeskSceneLayout::Compute (viewport, dpi, driveCount, metrics, comp));

                //  The glass is checked against the scene, not the housing:
                //  the sheet bulges toward the viewer and stands proud of the
                //  housing's front face, so its projection can reach a few
                //  pixels past the housing's own box and still be right.
                AssertRectInside (comp.sceneRectPx,   viewport,         (where + L": scene in viewport").c_str());
                AssertRectInside (comp.monitorRectPx, comp.sceneRectPx, (where + L": monitor in scene").c_str());
                AssertRectInside (comp.glassRectPx,   comp.sceneRectPx, (where + L": glass in scene").c_str());

                for (int i = 0; i < driveCount; i++)
                {
                    AssertRectInside (comp.driveRectPx[i], comp.sceneRectPx,
                                      (where + std::format (L": drive {} in scene", i)).c_str());
                    Assert::IsTrue (comp.driveLabelPx[i].x >= comp.sceneRectPx.left &&
                                    comp.driveLabelPx[i].x <= comp.sceneRectPx.right,
                                    (where + std::format (L": drive {} label anchor in scene", i)).c_str());
                }
            }
        }
    }


    TEST_METHOD (Strip_Row_Is_Contained_At_Every_Gaze)
    {
        DeskSceneMetrics  metrics  = MakeMetrics();
        RECT              shapes[] = { { 0, 0, 1120, 300 },
                                       { 0, 0, 900, 500 },
                                       { 0, 0, 3000, 200 },
                                       { 20, 40, 700, 460 } };
        float             gazes[]  = { 0.0f,
                                       DeskSceneLayout::kGazeDownRad,
                                       DeskSceneLayout::kDriveBandGazeDownRad,
                                       0.7f };



        // The standoff is solved in the gaze's frame, so a steep look-down
        // contains the row as exactly as a straight-on one -- solving in
        // world axes cropped the near-front edge off the band.
        for (const RECT & vp : shapes)
        {
            for (float gaze : gazes)
            {
                DeskSceneComposition  comp;

                AssertSucceeded (DeskSceneLayout::ComputeStrip (vp, 96, 2, metrics, comp, gaze));

                AssertDeviceContained (comp, comp.driveWorld[0], metrics.driveMin, metrics.driveMax);
                AssertDeviceContained (comp, comp.driveWorld[1], metrics.driveMin, metrics.driveMax);
            }
        }
    }

    TEST_METHOD (Steeper_Gaze_Shows_More_Of_The_Drive_Top)
    {
        DeskSceneMetrics      metrics    = MakeMetrics();
        RECT                  vp         = { 0, 0, 1120, 300 };
        DeskSceneComposition  shallow;
        DeskSceneComposition  steep;
        float                 topShallow = 0.0f;
        float                 topSteep   = 0.0f;



        AssertSucceeded (DeskSceneLayout::ComputeStrip (vp, 96, 2, metrics, shallow,
                                                        DeskSceneLayout::kGazeDownRad));
        AssertSucceeded (DeskSceneLayout::ComputeStrip (vp, 96, 2, metrics, steep,
                                                        DeskSceneLayout::kDriveBandGazeDownRad));

        // How much lid the viewer sees: the projected gap between the drive's
        // front-top edge and the back-top edge, as a fraction of the whole
        // drive's projected height. The band's gaze is calibrated to the 2D
        // widget's 56 dp case top over its 104 dp faceplate.
        topShallow = ProjectedTopFaceFraction (shallow, metrics);
        topSteep   = ProjectedTopFaceFraction (steep, metrics);

        Assert::IsTrue (topSteep > topShallow * 1.5f);
    }

    TEST_METHOD (SceneScale_Halves_When_Dpi_Doubles)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1120, 768 };
        DeskSceneComposition  at96;
        DeskSceneComposition  at192;



        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, at96));
        AssertSucceeded (DeskSceneLayout::Compute (vp, 192, 2, metrics, at192));

        Assert::IsTrue   (at96.sceneScale > 0.0f);
        Assert::AreEqual (at96.sceneScale, at192.sceneScale * 2.0f, 1e-4f);
    }

    TEST_METHOD (CenterSizeForDisplayPx_Round_Trips_Through_Compute)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        SIZE                  center  = DeskSceneLayout::CenterSizeForDisplayPx (1120, 768, 96, 2, metrics);
        RECT                  vp      = { 0, 0, center.cx, center.cy };
        DeskSceneComposition  comp;



        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, comp));

        // The Ctrl+0 contract: at the solved center, the picture's ACTUAL
        // on-screen height -- measured through the band placement, sag, and
        // gaze keystone -- lands at the requested size within quantization
        // slack.
        {
            float   measured = DeskSceneLayout::MeasurePictureHeightPx (comp, metrics.glass, 1120, 768);

            Assert::IsTrue (std::abs (measured - 768.0f) <= 3.0f);
        }

        // And the glass rect sits inside the viewport.
        Assert::IsTrue (comp.glassRectPx.left >= 0 && comp.glassRectPx.top >= 0);
        Assert::IsTrue (comp.glassRectPx.right <= center.cx && comp.glassRectPx.bottom <= center.cy);
    }

    TEST_METHOD (Below_Center_Drive_Shows_Its_Top_Face)
    {
        DeskSceneMetrics      metrics     = MakeMetrics();
        RECT                  vp          = { 0, 0, 1120, 768 };
        DeskSceneComposition  comp;
        float                 frontTop[3] = {};
        float                 backTop[3]  = {};
        float                 frontPx[2]  = {};
        float                 backPx[2]   = {};



        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, comp));

        // Top edge of the drive, front (model y min) vs back (model y max),
        // both through the left drive's world transform.
        {
            float   frontModel[3] = { 77.5f, metrics.driveMin[1], metrics.driveMax[2] };
            float   backModel[3]  = { 77.5f, metrics.driveMax[1], metrics.driveMax[2] };

            Assert::IsTrue (SceneCamera::TransformPoint (comp.driveWorld[0], frontModel, frontTop));
            Assert::IsTrue (SceneCamera::TransformPoint (comp.driveWorld[0], backModel, backTop));
        }

        Assert::IsTrue (SceneCamera::ProjectToScreen (comp.viewProj, frontTop, vp, frontPx));
        Assert::IsTrue (SceneCamera::ProjectToScreen (comp.viewProj, backTop, vp, backPx));

        // Seen from above: the back of the lid projects HIGHER on screen than
        // the front edge, so the top face has visible area (FR-016 parallax).
        Assert::IsTrue (backPx[1] < frontPx[1] - 1.0f);
    }

    TEST_METHOD (Off_Center_Drive_Shows_Its_Inward_Flank)
    {
        DeskSceneMetrics      metrics      = MakeMetrics();
        RECT                  vp           = { 0, 0, 1120, 768 };
        DeskSceneComposition  comp;
        float                 frontEdge[3] = {};
        float                 backEdge[3]  = {};
        float                 frontPx[2]   = {};
        float                 backPx[2]    = {};



        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, comp));

        // The LEFT drive's RIGHT (inward) side: front and back bottom
        // corners of that flank.
        {
            float   frontModel[3] = { metrics.driveMax[0], metrics.driveMin[1], 40.0f };
            float   backModel[3]  = { metrics.driveMax[0], metrics.driveMax[1], 40.0f };

            Assert::IsTrue (SceneCamera::TransformPoint (comp.driveWorld[0], frontModel, frontEdge));
            Assert::IsTrue (SceneCamera::TransformPoint (comp.driveWorld[0], backModel, backEdge));
        }

        Assert::IsTrue (SceneCamera::ProjectToScreen (comp.viewProj, frontEdge, vp, frontPx));
        Assert::IsTrue (SceneCamera::ProjectToScreen (comp.viewProj, backEdge, vp, backPx));

        // The deeper edge pulls toward the screen center (rightward for the
        // left drive): the inward flank has visible projected width.
        Assert::IsTrue (backPx[0] > frontPx[0] + 1.0f);
    }


    //
    //  The framing is a lens on top of the fitted composition, so an identity
    //  view has to leave the composition bit-for-bit alone. Anything else and
    //  every existing expectation about the scene silently shifts.
    //
    TEST_METHOD (Identity_View_Changes_Nothing)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1120, 768 };
        DeskSceneComposition  plain;
        DeskSceneComposition  framed;
        DeskSceneView         view;



        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, plain));
        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, framed, 0, view));

        Assert::AreEqual (0, memcmp (&plain, &framed, sizeof (plain)),
            L"a default DeskSceneView must be a no-op");
    }


    //
    //  Zoom magnifies about the CENTER of the viewport, so a point already at
    //  the center stays put while everything else moves outward from it.
    //
    TEST_METHOD (Zoom_Magnifies_About_The_Viewport_Center)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1120, 768 };
        DeskSceneComposition  plain;
        DeskSceneComposition  zoomed;
        DeskSceneView         view;
        float                 plainW  = 0.0f;
        float                 zoomedW = 0.0f;

        view.zoom = 2.0f;

        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, plain));
        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, zoomed, 0, view));

        plainW  = (float) (plain.glassRectPx.right  - plain.glassRectPx.left);
        zoomedW = (float) (zoomed.glassRectPx.right - zoomed.glassRectPx.left);

        Assert::IsTrue (zoomedW > plainW * 1.8f,
            L"2x zoom must roughly double the projected glass width -- and the "
            L"GLASS RECT proves the projected bounds followed the lens, not "
            L"just the camera, so the CRT still lands where the glass is.");
    }


    //
    //  Pan shifts the composition without resizing it. Both have to hold: a
    //  transform that moved things by scaling them would pass a position
    //  check alone.
    //
    TEST_METHOD (Pan_Shifts_Without_Resizing)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  vp      = { 0, 0, 1120, 768 };
        DeskSceneComposition  plain;
        DeskSceneComposition  panned;
        DeskSceneView         view;
        int                   plainW  = 0;
        int                   pannedW = 0;

        view.panX = 0.5f;      // half an NDC unit right == a quarter viewport

        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, plain));
        AssertSucceeded (DeskSceneLayout::Compute (vp, 96, 2, metrics, panned, 0, view));

        plainW  = plain.glassRectPx.right  - plain.glassRectPx.left;
        pannedW = panned.glassRectPx.right - panned.glassRectPx.left;

        Assert::IsTrue (panned.glassRectPx.left > plain.glassRectPx.left,
            L"+panX moves the scene right");
        Assert::IsTrue (std::abs (pannedW - plainW) <= 1,
            L"and must not change its size while doing so");
    }


    //
    //  Depth is deliberately untouched by the lens. The shadow maps are built
    //  against the same world, so a transform that shifted z would slide every
    //  shadow off the thing casting it.
    //
    TEST_METHOD (View_Transform_Leaves_Depth_Alone)
    {
        float          plain[16]  = {};
        float          framed[16] = {};
        DeskSceneView  view;
        int            row        = 0;

        view.zoom = 3.0f;
        view.panX = 0.4f;
        view.panY = -0.2f;

        SceneCamera::PerspectiveFovRH (0.8f, 1.5f, 1.0f, 5000.0f, plain);
        memcpy (framed, plain, sizeof (plain));

        DeskSceneLayout::ApplyViewTransform (view, framed);

        for (row = 0; row < 4; row++)
        {
            Assert::AreEqual (plain[row * 4 + 2], framed[row * 4 + 2], 1e-6f,
                L"the z column must survive the lens untouched");
            Assert::AreEqual (plain[row * 4 + 3], framed[row * 4 + 3], 1e-6f,
                L"and so must w, or the perspective divide changes meaning");
        }
    }

    // Projects a billboard's four world corners and returns their screen
    // bounds, which is the whole of what the sizing contract is about.
    static void MeasureQuadPx (const DeskSceneComposition & comp,
                               const float                  corners[4][3],
                               RECT                       & outPx)
    {
        float  pxMin[2] = {};
        float  pxMax[2] = {};

        Assert::IsTrue (SceneCamera::ProjectToScreen (comp.viewProj, corners[0], comp.viewportPx, pxMin));

        pxMax[0] = pxMin[0];
        pxMax[1] = pxMin[1];

        for (int corner = 1; corner < 4; corner++)
        {
            float  px[2] = {};

            Assert::IsTrue (SceneCamera::ProjectToScreen (comp.viewProj, corners[corner], comp.viewportPx, px));

            pxMin[0] = std::min (pxMin[0], px[0]);  pxMax[0] = std::max (pxMax[0], px[0]);
            pxMin[1] = std::min (pxMin[1], px[1]);  pxMax[1] = std::max (pxMax[1], px[1]);
        }

        outPx.left   = (LONG) std::lround (pxMin[0]);
        outPx.top    = (LONG) std::lround (pxMin[1]);
        outPx.right  = (LONG) std::lround (pxMax[0]);
        outPx.bottom = (LONG) std::lround (pxMax[1]);
    }


    // The clip w of a world point: its distance in front of the eye, which
    // is what the billboard's four corners must all agree on.
    static float MeasureClipW (const DeskSceneComposition & comp, const float worldPt[3])
    {
        return worldPt[0] * comp.viewProj[3]  + worldPt[1] * comp.viewProj[7] +
               worldPt[2] * comp.viewProj[11] + comp.viewProj[15];
    }


    TEST_METHOD (Camera_Basis_Is_Orthonormal_And_Square_To_The_Gaze)
    {
        DeskSceneMetrics      metrics  = MakeMetrics();
        DeskSceneComposition  comp;
        RECT                  viewport = { 0, 0, 1600, 1000 };
        float                 right[3] = {};
        float                 up[3]    = {};
        float                 rl       = 0.0f;
        float                 ul       = 0.0f;



        Assert::AreEqual (S_OK, DeskSceneLayout::Compute (viewport, 96, 2, metrics, comp));

        DeskSceneLayout::GetCameraBasis (comp.view, right, up);

        rl = std::sqrt (right[0] * right[0] + right[1] * right[1] + right[2] * right[2]);
        ul = std::sqrt (up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);

        Assert::AreEqual (1.0f, rl, 1e-5f, L"camera right must be unit length");
        Assert::AreEqual (1.0f, ul, 1e-5f, L"camera up must be unit length");

        Assert::AreEqual (0.0f, right[0] * up[0] + right[1] * up[1] + right[2] * up[2], 1e-5f,
            L"right and up must be square to each other, or the quad shears");
    }


    TEST_METHOD (World_Per_Pixel_Grows_With_Distance)
    {
        DeskSceneMetrics      metrics    = MakeMetrics();
        DeskSceneComposition  comp;
        RECT                  viewport   = { 0, 0, 1600, 1000 };
        float                 anchor[3]  = {};
        float                 farther[3] = {};
        float                 nearX      = 0.0f;
        float                 nearY      = 0.0f;
        float                 farX       = 0.0f;
        float                 farY       = 0.0f;



        Assert::AreEqual (S_OK, DeskSceneLayout::Compute (viewport, 96, 2, metrics, comp));

        anchor[0] = comp.driveLabelWorld[0][0];
        anchor[1] = comp.driveLabelWorld[0][1];
        anchor[2] = comp.driveLabelWorld[0][2];

        // Straight back along the gaze, which in this world frame is -Z.
        farther[0] = anchor[0];
        farther[1] = anchor[1];
        farther[2] = anchor[2] - 500.0f;

        Assert::IsTrue (DeskSceneLayout::GetWorldPerPixel (comp, anchor,  nearX, nearY));
        Assert::IsTrue (DeskSceneLayout::GetWorldPerPixel (comp, farther, farX,  farY));

        Assert::IsTrue (farY > nearY, L"a pixel must cover more world further away");
        Assert::IsTrue (farX > nearX, L"and the same across as down");
    }


    TEST_METHOD (World_Per_Pixel_Follows_The_Zoom)
    {
        DeskSceneMetrics      metrics  = MakeMetrics();
        DeskSceneComposition  plain;
        DeskSceneComposition  zoomed;
        DeskSceneView         view;
        RECT                  viewport = { 0, 0, 1600, 1000 };
        float                 plainX   = 0.0f;
        float                 plainY   = 0.0f;
        float                 zoomX    = 0.0f;
        float                 zoomY    = 0.0f;



        view.zoom = 2.0f;

        Assert::AreEqual (S_OK, DeskSceneLayout::Compute (viewport, 96, 2, metrics, plain));
        Assert::AreEqual (S_OK, DeskSceneLayout::Compute (viewport, 96, 2, metrics, zoomed, 0, view));

        Assert::IsTrue (DeskSceneLayout::GetWorldPerPixel (plain,  plain.driveLabelWorld[0],  plainX, plainY));
        Assert::IsTrue (DeskSceneLayout::GetWorldPerPixel (zoomed, zoomed.driveLabelWorld[0], zoomX,  zoomY));

        // A doubled zoom halves the world a pixel covers. Reading the scale
        // off kFovY instead of the composition's own proj would miss this and
        // size the name wrong at every zoom but 1.0.
        Assert::AreEqual (plainY * 0.5f, zoomY, plainY * 0.01f,
            L"a doubled zoom must halve the world per pixel");
        Assert::AreEqual (plainX * 0.5f, zoomX, plainX * 0.01f,
            L"and the same across");
    }


    TEST_METHOD (World_Per_Pixel_Rejects_A_Point_Behind_The_Eye)
    {
        DeskSceneMetrics      metrics   = MakeMetrics();
        DeskSceneComposition  comp;
        RECT                  viewport  = { 0, 0, 1600, 1000 };
        float                 behind[3] = {};
        float                 perPxX    = 1.0f;
        float                 perPxY    = 1.0f;



        Assert::AreEqual (S_OK, DeskSceneLayout::Compute (viewport, 96, 2, metrics, comp));

        // Well behind the camera, which sits forward of the whole scene.
        behind[0] = comp.driveLabelWorld[0][0];
        behind[1] = comp.driveLabelWorld[0][1];
        behind[2] = comp.driveLabelWorld[0][2] + 100000.0f;

        Assert::IsFalse (DeskSceneLayout::GetWorldPerPixel (comp, behind, perPxX, perPxY));

        Assert::AreEqual (0.0f, perPxX, L"a refused query must not leave a stale scale behind");
        Assert::AreEqual (0.0f, perPxY, L"and the same down");
    }


    TEST_METHOD (Label_Quad_Covers_The_Requested_Pixels)
    {
        DeskSceneMetrics      metrics       = MakeMetrics();
        DeskSceneComposition  comp;
        RECT                  viewport      = { 0, 0, 1600, 1000 };
        SIZE                  labelPx       = { 120, 16 };
        int                   gapPx         = 4;
        float                 corners[4][3] = {};
        RECT                  quadPx        = {};



        Assert::AreEqual (S_OK, DeskSceneLayout::Compute (viewport, 96, 2, metrics, comp));

        Assert::IsTrue (DeskSceneLayout::TryMakeDriveLabelQuad (comp, 0, labelPx, gapPx, corners));

        MeasureQuadPx (comp, corners, quadPx);

        Assert::AreEqual (labelPx.cx, quadPx.right - quadPx.left,
            L"the quad must be exactly as wide as it was asked for");
        Assert::AreEqual (labelPx.cy, quadPx.bottom - quadPx.top,
            L"and exactly as tall");

        // Centered on the anchor and hung the gap below it: the placement the
        // chrome strip had, which is what keeps the tooltip rect honest.
        Assert::AreEqual (comp.driveLabelPx[0].x, (quadPx.left + quadPx.right) / 2,
            L"centered on the drive's anchor");
        Assert::AreEqual (comp.driveLabelPx[0].y + gapPx, quadPx.top,
            L"hung the gap below that anchor");
    }


    TEST_METHOD (Label_Quad_Offset_Moves_It_Beside_The_Anchor)
    {
        DeskSceneMetrics      metrics       = MakeMetrics();
        DeskSceneComposition  comp;
        RECT                  viewport      = { 0, 0, 1600, 1000 };
        SIZE                  labelPx       = { 24, 16 };
        int                   gapPx         = 4;
        int                   offsetPx      = 70;
        float                 corners[4][3] = {};
        RECT                  quadPx        = {};



        Assert::AreEqual (S_OK, DeskSceneLayout::Compute (viewport, 96, 2, metrics, comp));

        Assert::IsTrue (DeskSceneLayout::TryMakeDriveLabelQuad (comp, 1, labelPx, gapPx, corners, offsetPx));

        MeasureQuadPx (comp, corners, quadPx);

        // An info icon beside a drive's name: its own quad, the same size and
        // height below the anchor, centered that many pixels to the right.
        Assert::AreEqual (labelPx.cx, quadPx.right - quadPx.left,
            L"an offset quad keeps the width it was asked for");
        Assert::AreEqual (comp.driveLabelPx[1].x + offsetPx, (quadPx.left + quadPx.right) / 2,
            L"centered the offset to the right of the anchor");
        Assert::AreEqual (comp.driveLabelPx[1].y + gapPx, quadPx.top,
            L"and hung the same gap below it");
    }


    TEST_METHOD (Label_Quad_Keeps_Its_Pixel_Size_Through_The_Orbit)
    {
        DeskSceneMetrics      metrics          = MakeMetrics();
        DeskSceneComposition  front;
        DeskSceneComposition  turned;
        DeskSceneView         view;
        RECT                  viewport         = { 0, 0, 1600, 1000 };
        SIZE                  labelPx          = { 120, 16 };
        float                 frontQuad[4][3]  = {};
        float                 turnedQuad[4][3] = {};
        RECT                  frontPx          = {};
        RECT                  turnedPx         = {};



        // Forty degrees of yaw is where the bleed showed, and where the
        // reverted in-scene quad had foreshortened the name away.
        view.orbitYawRad = 0.6981317f;

        Assert::AreEqual (S_OK, DeskSceneLayout::Compute (viewport, 96, 2, metrics, front));
        Assert::AreEqual (S_OK, DeskSceneLayout::Compute (viewport, 96, 2, metrics, turned, 0, view));

        Assert::IsTrue (DeskSceneLayout::TryMakeDriveLabelQuad (front,  0, labelPx, 4, frontQuad));
        Assert::IsTrue (DeskSceneLayout::TryMakeDriveLabelQuad (turned, 0, labelPx, 4, turnedQuad));

        MeasureQuadPx (front,  frontQuad,  frontPx);
        MeasureQuadPx (turned, turnedQuad, turnedPx);

        Assert::AreEqual (frontPx.right - frontPx.left, turnedPx.right - turnedPx.left,
            L"the name must not narrow as the scene turns");
        Assert::AreEqual (frontPx.bottom - frontPx.top, turnedPx.bottom - turnedPx.top,
            L"nor shorten");
    }


    TEST_METHOD (Label_Quad_Keeps_Its_Pixel_Size_At_Any_Zoom)
    {
        DeskSceneMetrics      metrics       = MakeMetrics();
        DeskSceneComposition  comp;
        DeskSceneView         view;
        RECT                  viewport      = { 0, 0, 1600, 1000 };
        SIZE                  labelPx       = { 120, 16 };
        float                 corners[4][3] = {};
        RECT                  quadPx        = {};



        view.zoom = 2.5f;
        view.panY = -0.3f;

        Assert::AreEqual (S_OK, DeskSceneLayout::Compute (viewport, 96, 2, metrics, comp, 0, view));

        Assert::IsTrue (DeskSceneLayout::TryMakeDriveLabelQuad (comp, 0, labelPx, 4, corners));

        MeasureQuadPx (comp, corners, quadPx);

        Assert::AreEqual (labelPx.cx, quadPx.right - quadPx.left,
            L"leaning in must not enlarge the type");
        Assert::AreEqual (labelPx.cy, quadPx.bottom - quadPx.top,
            L"nor stretch it");
    }


    TEST_METHOD (Label_Quad_Corners_Share_The_Anchor_Depth)
    {
        DeskSceneMetrics      metrics       = MakeMetrics();
        DeskSceneComposition  comp;
        DeskSceneView         view;
        RECT                  viewport      = { 0, 0, 1600, 1000 };
        SIZE                  labelPx       = { 200, 20 };
        float                 corners[4][3] = {};
        float                 anchorW       = 0.0f;



        view.orbitYawRad   = 0.6f;
        view.orbitPitchRad = 0.2f;

        Assert::AreEqual (S_OK, DeskSceneLayout::Compute (viewport, 96, 2, metrics, comp, 0, view));

        Assert::IsTrue (DeskSceneLayout::TryMakeDriveLabelQuad (comp, 1, labelPx, 4, corners));

        anchorW = MeasureClipW (comp, comp.driveLabelWorld[1]);

        // ONE depth across the whole quad is what makes the occlusion exact.
        // A quad tilted in depth would be cut by the case along a line that
        // has nothing to do with where the case crosses the name on screen.
        for (int corner = 0; corner < 4; corner++)
        {
            Assert::AreEqual (anchorW, MeasureClipW (comp, corners[corner]), anchorW * 1e-4f,
                L"every corner must sit at the drive's own distance");
        }
    }


    TEST_METHOD (Label_Quad_Refuses_An_Absent_Drive)
    {
        DeskSceneMetrics      metrics       = MakeMetrics();
        DeskSceneComposition  comp;
        RECT                  viewport      = { 0, 0, 1600, 1000 };
        SIZE                  labelPx       = { 120, 16 };
        SIZE                  emptyPx       = { 0, 0 };
        float                 corners[4][3] = {};



        Assert::AreEqual (S_OK, DeskSceneLayout::Compute (viewport, 96, 1, metrics, comp));

        Assert::IsFalse (DeskSceneLayout::TryMakeDriveLabelQuad (comp, 1, labelPx, 4, corners),
            L"a drive the composition never placed has no name to hang");
        Assert::IsFalse (DeskSceneLayout::TryMakeDriveLabelQuad (comp, -1, labelPx, 4, corners));
        Assert::IsFalse (DeskSceneLayout::TryMakeDriveLabelQuad (comp, 0, emptyPx, 4, corners),
            L"an empty measurement is not a quad");
    }


    TEST_METHOD (Fullscreen_Shows_The_Whole_Picture_At_Every_Screen_Shape)
    {
        // The defect this pins: the glass is only about 1.4:1 and the raster
        // nearly fills it, so a camera positioned to COVER a 16:9 screen with
        // the glass crops the glass vertically and removes a dozen scanlines
        // from each end of the picture, in text mode as well as graphics.
        // Every screen shape must show the whole raster.
        const RECT  screens[] = { {   0,   0, 1024,  768 },     // 4:3
                                  {   0,   0, 1440,  960 },     // 3:2
                                  {   0,   0, 1920, 1200 },     // 16:10
                                  {   0,   0, 1920, 1080 },     // 16:9
                                  {   0,   0, 3440, 1440 },     // 21:9
                                  { 100, 100, 1180, 2020 } };   // portrait, offset origin



        for (const RECT & screen : screens)
        {
            DeskSceneMetrics      metrics    = MakeMetrics();
            DeskSceneComposition  comp;
            float                 bandMin[2] = {};
            float                 bandMax[2] = {};

            Assert::AreEqual (S_OK, DeskSceneLayout::ComputeGlassFill (screen, 96, kDisplayW, kDisplayH,
                                                                       metrics, comp));

            MeasureBandBoundsPx (comp, metrics.glass, bandMin, bandMax);

            Assert::IsTrue (bandMin[0] >= (float) screen.left   - kEdgeTolerancePx,
                L"the picture's left edge is off screen");
            Assert::IsTrue (bandMax[0] <= (float) screen.right  + kEdgeTolerancePx,
                L"the picture's right edge is off screen");
            Assert::IsTrue (bandMin[1] >= (float) screen.top    - kEdgeTolerancePx,
                L"the picture's top edge is off screen");
            Assert::IsTrue (bandMax[1] <= (float) screen.bottom + kEdgeTolerancePx,
                L"the picture's bottom edge is off screen");
        }
    }


    TEST_METHOD (Fullscreen_Fills_A_Wide_Screen_Top_To_Bottom)
    {
        // Contained, not merely uncropped: on a screen wider than the glass
        // the picture's own height is the binding constraint, so it reaches
        // both edges and all the slack falls on the sides.
        DeskSceneMetrics      metrics    = MakeMetrics();
        DeskSceneComposition  comp;
        RECT                  screen     = { 0, 0, 1920, 1080 };
        float                 bandMin[2] = {};
        float                 bandMax[2] = {};



        Assert::AreEqual (S_OK, DeskSceneLayout::ComputeGlassFill (screen, 96, kDisplayW, kDisplayH,
                                                                   metrics, comp));

        MeasureBandBoundsPx (comp, metrics.glass, bandMin, bandMax);

        Assert::AreEqual (0.0f,    bandMin[1], kEdgeTolerancePx);
        Assert::AreEqual (1080.0f, bandMax[1], kEdgeTolerancePx);
        Assert::IsTrue   (bandMin[0] > 0.0f, L"a 16:9 screen is wider than the picture");
    }


    TEST_METHOD (Fullscreen_Drives_Slide_Up_Without_Moving_The_Glass)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  screen  = { 0, 0, 1920, 1080 };
        DeskSceneComposition  glass;
        DeskSceneComposition  hidden;
        DeskSceneComposition  raised;



        Assert::AreEqual (S_OK, DeskSceneLayout::ComputeGlassFill (screen, 96, kDisplayW, kDisplayH, metrics, glass));
        Assert::AreEqual (S_OK, DeskSceneLayout::ComputeGlassFill (screen, 96, kDisplayW, kDisplayH, metrics, hidden,
                                                                   2, 0.0f, kSlideClearPx));
        Assert::AreEqual (S_OK, DeskSceneLayout::ComputeGlassFill (screen, 96, kDisplayW, kDisplayH, metrics, raised,
                                                                   2, 1.0f, kSlideClearPx));

        Assert::AreEqual (0, memcmp (glass.viewProj, raised.viewProj, sizeof (glass.viewProj)), L"the camera is the same with the drives up");
        Assert::AreEqual (0, memcmp (&glass.glassRectPx, &raised.glassRectPx, sizeof (RECT)));
        Assert::AreEqual (0, hidden.driveCount, L"hidden, the drives are out of the composition");
        Assert::AreEqual (2, raised.driveCount);
        Assert::IsTrue (raised.driveRectPx[0].left >= screen.left && raised.driveRectPx[1].right <= screen.right,
                        L"the row fits the screen's width");
        Assert::IsTrue (raised.driveRectPx[0].bottom <= screen.bottom - kSlideClearPx + 1,
                        L"the fronts and the labels are on screen");
    }


    TEST_METHOD (Fullscreen_Drive_Row_Is_Centered_On_The_Screen)
    {
        // The glass is off-center in the case, and the camera aims at the
        // glass, so a row centered on the case would land off to one side.
        DeskSceneMetrics      metrics = MakeMetrics();
        RECT                  screen  = { 0, 0, 1920, 1080 };
        DeskSceneComposition  comp;
        float                 rowMid  = 0.0f;



        metrics.glass.x0 = 10.0f;
        metrics.glass.x1 = 200.0f;

        Assert::AreEqual (S_OK, DeskSceneLayout::ComputeGlassFill (screen, 96, kDisplayW, kDisplayH, metrics, comp,
                                                                   2, 1.0f, kSlideClearPx));

        rowMid = (float) (comp.driveRectPx[0].left + comp.driveRectPx[1].right) * 0.5f;

        Assert::AreEqual (960.0f, rowMid, 4.0f, L"the row is centered left to right");
    }


    TEST_METHOD (Slide_Front_Top_Ignores_The_Lids)
    {
        DeskSceneMetrics      metrics  = MakeMetrics();
        RECT                  vp       = { 0, 0, 1120, 768 };
        DeskSceneComposition  comp;
        LONG                  frontTop = 0;



        AssertSucceeded (DeskSceneLayout::ComputeSliding (vp, 96, 2, metrics, 1.0f, kSlideClearPx, comp));

        Assert::IsTrue (DeskSceneLayout::GetSlideFrontTopPx (comp, metrics, frontTop));
        Assert::IsTrue (frontTop > comp.driveRectPx[0].top, L"the lid behind the face projects higher and is left out");
        Assert::IsTrue (frontTop < comp.driveRectPx[0].bottom);

        AssertSucceeded (DeskSceneLayout::ComputeSliding (vp, 96, 2, metrics, 0.0f, kSlideClearPx, comp));

        Assert::IsFalse (DeskSceneLayout::GetSlideFrontTopPx (comp, metrics, frontTop), L"no devices, no faces");
    }


    TEST_METHOD (Fullscreen_Glass_Still_Covers_A_Screen_Shaped_Like_The_Glass)
    {
        // And where covering costs no picture, nothing changed: the glass
        // covers the whole screen and the monitor's case stays off it.
        DeskSceneMetrics      metrics = MakeMetrics();
        DeskSceneComposition  comp;
        float                 glassW  = metrics.glass.x1 - metrics.glass.x0;
        float                 glassH  = metrics.glass.z1 - metrics.glass.z0;
        RECT                  screen  = { 0, 0, (LONG) lroundf (1200.0f * glassW / glassH), 1200 };



        Assert::AreEqual (S_OK, DeskSceneLayout::ComputeGlassFill (screen, 96, kDisplayW, kDisplayH,
                                                                   metrics, comp));

        Assert::AreEqual (screen.left,   comp.glassRectPx.left);
        Assert::AreEqual (screen.top,    comp.glassRectPx.top);
        Assert::AreEqual (screen.right,  comp.glassRectPx.right);
        Assert::AreEqual (screen.bottom, comp.glassRectPx.bottom);
    }


    TEST_METHOD (Fullscreen_Asks_For_The_Glass_Alone_And_The_Desk_Does_Not)
    {
        // The flag the renderer reads to skip the case, the bezel and the
        // lamp and put black beside the tube instead.
        DeskSceneMetrics      metrics = MakeMetrics();
        DeskSceneComposition  full;
        DeskSceneComposition  desk;
        RECT                  screen  = { 0, 0, 1920, 1080 };



        Assert::AreEqual (S_OK, DeskSceneLayout::ComputeGlassFill (screen, 96, kDisplayW, kDisplayH,
                                                                   metrics, full));
        Assert::AreEqual (S_OK, DeskSceneLayout::Compute (screen, 96, 2, metrics, desk));

        Assert::AreEqual (1, full.glassOnly);
        Assert::AreEqual (0, desk.glassOnly, L"the windowed desk shows the whole monitor");
    }


    TEST_METHOD (Fullscreen_Refuses_An_Empty_Screen_Or_Display)
    {
        DeskSceneMetrics      metrics = MakeMetrics();
        DeskSceneComposition  comp;
        RECT                  screen  = { 0, 0, 1920, 1080 };



        Assert::AreEqual (S_FALSE, DeskSceneLayout::ComputeGlassFill (RECT{ 0, 0, 0, 1080 }, 96,
                                                                      kDisplayW, kDisplayH, metrics, comp));

        {
            UnitTestHelpers::ExpectedEhmAssert  expect;

            Assert::AreEqual (E_INVALIDARG, DeskSceneLayout::ComputeGlassFill (screen, 96, 0, kDisplayH,
                                                                               metrics, comp));
        }
    }


    //  Name and caption rows that would run past the viewport's bottom are
    //  reported, so they go on the drive's front instead of being cut off.
    TEST_METHOD (LabelRows_PastTheViewportBottom_AreReported)
    {
        RECT  viewport = { 0, 0, 1920, 960 };



        Assert::IsFalse (DeskSceneLayout::DoLabelRowsLeaveViewport (viewport, 880, 4, 30), L"both rows fit");
        Assert::IsTrue  (DeskSceneLayout::DoLabelRowsLeaveViewport (viewport, 900, 4, 30), L"the caption row runs off");
        Assert::IsFalse (DeskSceneLayout::DoLabelRowsLeaveViewport (viewport, 896, 4, 30), L"rows ending at the edge fit");
    }

};
