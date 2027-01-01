#include "Pch.h"
#include "../EhmTestHelper.h"

#include "Render/SceneCamera.h"
#include "Ui/Scene/DeskDrivePlan.h"
#include "Ui/Scene/DeskSceneHitTester.h"
#include "Ui/Scene/DeskSceneLayout.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneStackTests
//
//  The Apple /// on the desk: the ProFile on the machine, the Monitor /// on
//  that, and the Disk /// drives in one stack at the right. The bounds are the
//  baked models' in Resources/Models.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DeskSceneStackTests)
{
public:

    static constexpr float  kToleranceMm = 0.01f;

    //  The Monitor ///'s feet, from their fronts to their backs.
    static constexpr float  kFeetFrontY  = 54.0f;
    static constexpr float  kFeetBackY   = 187.0f;

    struct Box
    {
        float  lo[3] = {};
        float  hi[3] = {};
    };

    static void AddExtra (DeskSceneMetrics & metrics, DeskDriveModel model, DeskDriveSpot spot, int level)
    {
        DeskExtraMetrics  & extra = metrics.extras[metrics.extraCount++];
        Box                 box;



        switch (model)
        {
            case DeskDriveModel::Apple3Body: box = { { 0.0f, -180.0f, 0.0f },  { 444.5f, 283.9f, 149.1f } }; break;
            case DeskDriveModel::ProFile:    box = { { 0.0f, 0.0f,    -10.0f }, { 438.9f, 228.2f, 101.5f } }; break;
            default:                         box = { { 0.0f, -3.0f,   0.0f },  { 159.9f, 229.0f, 98.9f } };  break;
        }

        extra.model = model;
        extra.spot  = spot;
        extra.level = level;
        memcpy (extra.min, box.lo, sizeof (extra.min));
        memcpy (extra.max, box.hi, sizeof (extra.max));
    }

    //  The machine with drive 2 beside it. Drive 1 is the built-in drive.
    static DeskSceneMetrics MakeApple3()
    {
        DeskSceneMetrics  metrics;
        Box               monitor = { { 0.1f, 0.1f,  0.0f }, { 436.5f, 317.8f, 269.3f } };
        Box               drive   = { { 0.0f, -3.0f, 0.0f }, { 159.9f, 229.0f, 98.9f } };



        memcpy (metrics.monitorMin, monitor.lo, sizeof (metrics.monitorMin));
        memcpy (metrics.monitorMax, monitor.hi, sizeof (metrics.monitorMax));
        memcpy (metrics.driveMin,   drive.lo,   sizeof (metrics.driveMin));
        memcpy (metrics.driveMax,   drive.hi,   sizeof (metrics.driveMax));

        metrics.glass.x0       = 95.0f;
        metrics.glass.x1       = 341.8f;
        metrics.glass.z0       = 60.0f;
        metrics.glass.z1       = 229.2f;
        metrics.glass.baseY    = 6.0f;
        metrics.glass.radius   = 400.0f;
        metrics.driveSpot      = DeskDriveSpot::RightStack;
        metrics.driveHidden[0] = 1;

        AddExtra (metrics, DeskDriveModel::Apple3Body, DeskDriveSpot::UnderMonitor, 0);

        return metrics;
    }

    static Box GetBox (const float world[16], const float lo[3], const float hi[3])
    {
        Box    box        = { { FLT_MAX, FLT_MAX, FLT_MAX }, { -FLT_MAX, -FLT_MAX, -FLT_MAX } };
        float  corners[2][3] = {};



        memcpy (corners[0], lo, sizeof (corners[0]));
        memcpy (corners[1], hi, sizeof (corners[1]));

        for (const float (& corner)[3] : corners)
        {
            float  point[3] = {};

            Assert::IsTrue (SceneCamera::TransformPoint (world, corner, point));

            for (int axis = 0; axis < 3; axis++)
            {
                box.lo[axis] = std::min (box.lo[axis], point[axis]);
                box.hi[axis] = std::max (box.hi[axis], point[axis]);
            }
        }

        return box;
    }

    static Box GetExtraBox (const DeskSceneComposition & comp, const DeskSceneMetrics & metrics, int index)
    {
        return GetBox (comp.extraWorld[index], metrics.extras[index].min, metrics.extras[index].max);
    }

    //  How far in front of the eye the nearest or farthest corner of an extra
    //  drive is.
    static float GetDepth (const DeskSceneComposition & comp, const DeskSceneMetrics & metrics, int index, bool isFarthest)
    {
        const DeskExtraMetrics  & extra = metrics.extras[index];
        float                     depth = isFarthest ? 0.0f : FLT_MAX;



        for (int corner = 0; corner < 8; corner++)
        {
            float  model[3] = { (corner & 1) ? extra.max[0] : extra.min[0],
                                (corner & 2) ? extra.max[1] : extra.min[1],
                                (corner & 4) ? extra.max[2] : extra.min[2] };
            float  world[3] = {};
            float  eye[3]   = {};



            Assert::IsTrue (SceneCamera::TransformPoint (comp.extraWorld[index], model, world));
            Assert::IsTrue (SceneCamera::TransformPoint (comp.view, world, eye));

            depth = isFarthest ? std::max (depth, -eye[2]) : std::min (depth, -eye[2]);
        }

        return depth;
    }

    //  Where the top edge of the machine's face is, front to back.
    static float GetFaceTopZ (const DeskSceneComposition & comp)
    {
        float  edge[3]  = { 0.0f, DeskSceneLayout::kApple3FaceTopYMm, 149.1f };
        float  world[3] = {};



        Assert::IsTrue (SceneCamera::TransformPoint (comp.extraWorld[0], edge, world));

        return world[2];
    }

    static void AssertNear (float expected, float actual, const wchar_t * what)
    {
        Assert::IsTrue (std::abs (expected - actual) < kToleranceMm, std::format (L"{}: {} is not {}", what, actual, expected).c_str());
    }

    static DeskSceneComposition Compose (const DeskSceneMetrics & metrics, int driveCount)
    {
        DeskSceneComposition  comp;
        RECT                  viewport = { 0, 0, 1600, 1000 };



        AssertSucceeded (DeskSceneLayout::Compute (viewport, 96, driveCount, metrics, comp));

        return comp;
    }


    //  Each item is on top of the one below it.
    TEST_METHOD (TheMonitorIsOnTheProFileAndTheProFileIsOnTheApple3)
    {
        DeskSceneMetrics      metrics   = MakeApple3();
        DeskSceneComposition  comp;
        Box                   body;
        Box                   proFile;
        Box                   monitor;
        float                 feetFront = 0.0f;
        float                 feetBack  = 0.0f;



        AddExtra (metrics, DeskDriveModel::ProFile, DeskDriveSpot::UnderMonitor, 1);

        comp      = Compose (metrics, 2);
        body      = GetExtraBox (comp, metrics, 0);
        proFile   = GetExtraBox (comp, metrics, 1);
        monitor   = GetBox (comp.monitorWorld, metrics.monitorMin, metrics.monitorMax);
        feetFront = monitor.hi[2] - kFeetFrontY;
        feetBack  = monitor.hi[2] - kFeetBackY;

        AssertNear (body.hi[1] - DeskSceneLayout::kApple3LipMm, proFile.lo[1], L"the ProFile's feet are on the top behind the lip");
        AssertNear (proFile.hi[1], monitor.lo[1], L"the monitor's bottom is at the ProFile's top");
        AssertNear (GetFaceTopZ (comp), proFile.hi[2], L"the ProFile's front is at the top of the machine's face");
        AssertNear (proFile.hi[2], monitor.hi[2] + metrics.monitorMin[1], L"the monitor's front is in line with the ProFile's");
        AssertNear (body.lo[0] + body.hi[0],      proFile.lo[0] + proFile.hi[0], L"the ProFile is centered on the machine");
        AssertNear (proFile.lo[0] + proFile.hi[0], monitor.lo[0] + monitor.hi[0], L"the monitor is centered on the ProFile");

        Assert::IsTrue (feetFront <= proFile.hi[2] && feetBack >= proFile.lo[2], L"the monitor's feet are on the ProFile");
    }


    //  The order of the drive plan doesn't matter.
    TEST_METHOD (TheStackIsInLevelOrder)
    {
        DeskSceneMetrics      metrics = MakeApple3();
        DeskSceneComposition  comp;



        metrics.extraCount = 0;
        AddExtra (metrics, DeskDriveModel::ProFile,    DeskDriveSpot::UnderMonitor, 1);
        AddExtra (metrics, DeskDriveModel::Apple3Body, DeskDriveSpot::UnderMonitor, 0);

        comp = Compose (metrics, 1);

        AssertNear (GetExtraBox (comp, metrics, 1).hi[1] - DeskSceneLayout::kApple3LipMm, GetExtraBox (comp, metrics, 0).lo[1], L"the ProFile is on the machine");
    }


    //  With no ProFile, the monitor is on the machine, its front over the
    //  machine's face.
    TEST_METHOD (TheMonitorIsOnTheApple3WithNoProFile)
    {
        DeskSceneMetrics      metrics = MakeApple3();
        DeskSceneComposition  comp    = Compose (metrics, 1);
        Box                   body    = GetExtraBox (comp, metrics, 0);
        Box                   monitor = GetBox (comp.monitorWorld, metrics.monitorMin, metrics.monitorMax);



        AssertNear (body.hi[1] - DeskSceneLayout::kApple3LipMm, monitor.lo[1], L"the monitor's feet are on the top behind the lip");
        AssertNear (GetFaceTopZ (comp), monitor.hi[2] + metrics.monitorMin[1], L"the monitor's front is at the top of the machine's face");
    }


    //  The auto-hide drives are nearer the viewer than any part of the machine,
    //  so they never cut into its keyboard, and they are in the frame with
    //  the desk level.
    TEST_METHOD (TheDockIsInFrontOfTheKeyboard)
    {
        RECT                  viewport   = { 0, 0, 1600, 1000 };
        float                 turns[][2] = { { 0.0f, 0.0f }, { 0.0f, 0.5f }, { 0.6f, 0.3f }, { -0.7f, -0.3f } };
        DeskSceneMetrics      metrics    = MakeApple3();
        DeskSceneComposition  comp;
        DeskSceneView         view;



        AddExtra (metrics, DeskDriveModel::Disk3, DeskDriveSpot::RightStack, 1);
        AddExtra (metrics, DeskDriveModel::Disk3, DeskDriveSpot::RightStack, 2);

        for (const float (& turn)[2] : turns)
        {
            view.orbitYawRad   = turn[0];
            view.orbitPitchRad = turn[1];

            AssertSucceeded (DeskSceneLayout::ComputeSliding (viewport, 96, 2, metrics, 1.0f, 30, comp, view));

            Assert::IsTrue (GetDepth (comp, metrics, 1, true) < GetDepth (comp, metrics, 0, false), L"the drive's far side is nearer than the machine");
            Assert::IsTrue (GetDepth (comp, metrics, 2, true) < GetDepth (comp, metrics, 0, false));
        }

        view = DeskSceneView();
        AssertSucceeded (DeskSceneLayout::ComputeSliding (viewport, 96, 2, metrics, 1.0f, 30, comp, view));
        Assert::IsTrue (comp.extraRectPx[1].top < viewport.bottom && comp.extraRectPx[1].bottom <= viewport.bottom, L"the drive is in the frame");
    }


    //  The strip has every drive side by side, the built-in one among them, on
    //  a machine whose case is not drawn.
    TEST_METHOD (TheStripIsOneRow)
    {
        RECT                  viewport = { 0, 0, 1600, 200 };
        DeskSceneMetrics      metrics  = MakeApple3();
        DeskSceneComposition  comp;
        std::vector<Box>      row;



        metrics.extraCount     = 0;
        metrics.driveHidden[0] = 0;
        AddExtra (metrics, DeskDriveModel::Disk3,   DeskDriveSpot::RightStack,   2);
        AddExtra (metrics, DeskDriveModel::Disk3,   DeskDriveSpot::RightStack,   3);
        AddExtra (metrics, DeskDriveModel::ProFile, DeskDriveSpot::UnderMonitor, 0);

        AssertSucceeded (DeskSceneLayout::ComputeStrip (viewport, 96, 2, metrics, comp, DeskSceneLayout::kDriveBandGazeDownRad));

        row = { GetExtraBox (comp, metrics, 2), GetBox (comp.driveWorld[0], metrics.driveMin, metrics.driveMax),
                GetBox (comp.driveWorld[1], metrics.driveMin, metrics.driveMax), GetExtraBox (comp, metrics, 0), GetExtraBox (comp, metrics, 1) };

        for (size_t i = 0; i < row.size(); i++)
        {
            AssertNear (0.0f, row[i].lo[1], L"each drive is on the desk");

            if (i > 0)
            {
                AssertNear (row[i - 1].hi[0] + DeskSceneLayout::kDriveGapMm, row[i].lo[0], L"each drive is beside the one before it");
            }

            Assert::IsTrue (std::abs (row[i].hi[2] - row[0].hi[2]) < 5.0f, L"their fronts are in line");
        }

        AssertNear (-row.front().lo[0], row.back().hi[0], L"the row is centered");

        for (int i = 0; i < metrics.extraCount; i++)
        {
            Assert::IsFalse (IsRectEmpty (&comp.extraRectPx[i]) != FALSE);
            Assert::IsTrue  (comp.extraRectPx[i].left >= viewport.left && comp.extraRectPx[i].right <= viewport.right, L"each drive is in the frame");
        }
    }


    //  A drive on the strip grows under the pointer into the space above the
    //  strip, and a drive far from the pointer doesn't.
    TEST_METHOD (TheStripMagnifiesUnderThePointer)
    {
        constexpr int         kHeadroomPx = 200;
        RECT                  viewport    = { 0, 600, 1600, 800 };
        DeskSceneMetrics      metrics     = MakeApple3();
        DeskDockHover         hover;
        DeskSceneComposition  plain;
        DeskSceneComposition  rest;
        DeskSceneComposition  grown;



        metrics.extraCount     = 0;
        metrics.driveHidden[0] = 0;
        AddExtra (metrics, DeskDriveModel::Disk3, DeskDriveSpot::RightStack, 2);
        AddExtra (metrics, DeskDriveModel::Disk3, DeskDriveSpot::RightStack, 3);

        AssertSucceeded (DeskSceneLayout::ComputeStrip (viewport, 96, 2, metrics, plain, DeskSceneLayout::kDriveBandGazeDownRad));
        AssertSucceeded (DeskSceneLayout::ComputeStrip (viewport, 96, 2, metrics, rest, DeskSceneLayout::kDriveBandGazeDownRad, kHeadroomPx, hover));

        Assert::IsTrue (std::abs (plain.driveRectPx[0].top    - rest.driveRectPx[0].top)    <= 1, L"the space above the strip moves no drive at rest");
        Assert::IsTrue (std::abs (plain.driveRectPx[0].bottom - rest.driveRectPx[0].bottom) <= 1);
        Assert::IsTrue (std::abs (plain.driveRectPx[0].left   - rest.driveRectPx[0].left)   <= 1);

        hover.pointerPx = (float) (rest.driveRectPx[0].left + rest.driveRectPx[0].right) * 0.5f;
        hover.strength  = 1.0f;

        AssertSucceeded (DeskSceneLayout::ComputeStrip (viewport, 96, 2, metrics, grown, DeskSceneLayout::kDriveBandGazeDownRad, kHeadroomPx, hover));

        Assert::IsTrue (grown.driveWorld[0][0] > rest.driveWorld[0][0] * 1.15f, L"the drive under the pointer grows");
        AssertNear     (rest.extraWorld[1][0], grown.extraWorld[1][0], L"the drive far from the pointer does not");
        Assert::IsTrue (grown.driveRectPx[0].top < rest.driveRectPx[0].top, L"it grows upward");
        Assert::IsTrue (grown.driveRectPx[0].top >= grown.viewportPx.top, std::format (L"it is cut off at the top: {} in a view from {}", grown.driveRectPx[0].top, grown.viewportPx.top).c_str());
        Assert::IsTrue (grown.driveRectPx[0].bottom <= rest.driveRectPx[0].bottom + 1, L"it does not grow over its label");
        Assert::IsTrue (grown.driveRectPx[0].left <= (LONG) hover.pointerPx && (LONG) hover.pointerPx <= grown.driveRectPx[0].right);
    }


    //  With the pair on the drive bar, the other drives have a strip. A machine
    //  with no drives doesn't.
    TEST_METHOD (TheStripTakesExtraDrivesAlone)
    {
        RECT                  viewport = { 0, 0, 1600, 200 };
        DeskSceneMetrics      metrics  = MakeApple3();
        DeskSceneComposition  comp;



        metrics.extraCount = 0;
        Assert::AreEqual (S_FALSE, DeskSceneLayout::ComputeStrip (viewport, 96, 0, metrics, comp, DeskSceneLayout::kDriveBandGazeDownRad));

        AddExtra (metrics, DeskDriveModel::ProFile, DeskDriveSpot::UnderMonitor, 0);
        AssertSucceeded (DeskSceneLayout::ComputeStrip (viewport, 96, 0, metrics, comp, DeskSceneLayout::kDriveBandGazeDownRad));
        Assert::IsFalse (IsRectEmpty (&comp.extraRectPx[0]) != FALSE);
    }


    //  Drives 2, 3, and 4 are centered in the dock, with no gap for the
    //  built-in drive.
    TEST_METHOD (TheDockHasNoGapForTheBuiltInDrive)
    {
        RECT                  viewport = { 0, 0, 1600, 1000 };
        DeskSceneMetrics      metrics  = MakeApple3();
        DeskSceneComposition  comp;
        LONG                  first    = 0;
        LONG                  last     = 0;



        AddExtra (metrics, DeskDriveModel::Disk3, DeskDriveSpot::RightStack, 1);
        AddExtra (metrics, DeskDriveModel::Disk3, DeskDriveSpot::RightStack, 2);

        AssertSucceeded (DeskSceneLayout::ComputeSliding (viewport, 96, 2, metrics, 1.0f, 30, comp));

        first = comp.driveRectPx[1].left;
        last  = comp.extraRectPx[2].right;

        Assert::IsTrue (std::abs (first + last - viewport.right) <= 4, std::format (L"{} to {}", first, last).c_str());
    }


    //  Fullscreen doesn't draw the machine, so its built-in drive is in the
    //  dock.
    TEST_METHOD (TheFullscreenDockHasTheBuiltInDrive)
    {
        DeskSceneMetrics      metrics = MakeApple3();
        DeskSceneComposition  comp;



        AssertSucceeded (DeskSceneLayout::ComputeGlassFill (RECT { 0, 0, 1600, 1000 }, 96, 1600, 1000, metrics, comp, 2, 1.0f, 0));
        Assert::IsFalse (IsRectEmpty (&comp.driveRectPx[0]) != FALSE);
    }


    //  Drive 2 is one of the scene's pair, and drives 3 and 4 are extra
    //  drives. The three are one straight stack that is clear of the machine.
    TEST_METHOD (TheDisk3DrivesAreOneStackAtTheRight)
    {
        DeskSceneMetrics      metrics = MakeApple3();
        DeskSceneComposition  comp;
        Box                   body;
        Box                   drives[3];



        AddExtra (metrics, DeskDriveModel::ProFile, DeskDriveSpot::UnderMonitor, 1);
        AddExtra (metrics, DeskDriveModel::Disk3,   DeskDriveSpot::RightStack,   1);
        AddExtra (metrics, DeskDriveModel::Disk3,   DeskDriveSpot::RightStack,   2);

        comp      = Compose (metrics, 2);
        body      = GetExtraBox (comp, metrics, 0);
        drives[0] = GetBox (comp.driveWorld[1], metrics.driveMin, metrics.driveMax);
        drives[1] = GetExtraBox (comp, metrics, 2);
        drives[2] = GetExtraBox (comp, metrics, 3);

        AssertNear (body.lo[1], drives[0].lo[1], L"drive 2 is on the desk");

        for (int i = 0; i < 3; i++)
        {
            Assert::IsTrue (drives[i].lo[0] > body.hi[0], L"each drive is clear of the machine");
            AssertNear (drives[0].lo[0], drives[i].lo[0], L"the drives are in one column");
            AssertNear (drives[0].hi[2], drives[i].hi[2], L"their fronts are in line");

            if (i > 0)
            {
                AssertNear (drives[i - 1].hi[1], drives[i].lo[1], L"each drive is on the one below");
            }
        }
    }


    //  A click on the slot is on the built-in drive. One on the logo, or on the
    //  keyboard in front of the drive, is on the rest of the machine.
    TEST_METHOD (OnlyTheDrivesFrontIsTheBuiltInDrive)
    {
        DeskSceneMetrics      metrics = MakeApple3();
        DeskSceneComposition  comp    = Compose (metrics, 1);

        struct Case
        {
            float  point[3];
            bool   isDrive;
        };

        const Case  cases[] =
        {
            { { 362.5f,   26.0f, 93.3f }, true  },
            { { 296.0f,   26.0f, 93.3f }, true  },
            { { 90.0f,    15.1f, 73.0f }, false },
            { { 440.0f,   26.0f, 93.3f }, false },
            { { 362.5f, -100.0f, 40.0f }, false },
        };



        for (const Case & test : cases)
        {
            float  world[3] = {};
            float  px[2]    = {};

            Assert::IsTrue   (SceneCamera::TransformPoint (comp.extraWorld[0], test.point, world));
            Assert::IsTrue   (SceneCamera::ProjectToScreen (comp.viewProj, world, comp.viewportPx, px));
            Assert::AreEqual (test.isDrive, DeskSceneHitTester::IsOverApple3Drive (comp, comp.extraWorld[0], px[0], px[1]),
                              std::format (L"the point at x {}, y {}", test.point[0], test.point[1]).c_str());
        }
    }


    //  The disk's name goes on the built-in drive's sloped front, under the
    //  slot, and not on the keyboard in front of it.
    TEST_METHOD (TheBuiltInDrivesLabelIsUnderItsSlot)
    {
        constexpr float       kSlot[3]      = { 362.5f, 26.0f, 93.3f };
        DeskSceneMetrics      metrics       = MakeApple3();
        DeskSceneComposition  comp          = Compose (metrics, 1);
        float                 front[16]     = {};
        float                 boxMin[3]     = {};
        float                 boxMax[3]     = {};
        float                 corners[4][3] = {};
        float                 normal[3]     = {};
        float                 slot[3]       = {};
        float                 slotPx[2]     = {};



        DeskSceneHitTester::GetApple3DriveFront (comp.extraWorld[0], front, boxMin, boxMax);

        Assert::IsTrue (DeskSceneLayout::TryMakeFaceLabelQuad (front, boxMin, boxMax, 8.0f, corners, normal, DeskSceneHitTester::kApple3DriveLabelHeightFrac));
        Assert::IsTrue (SceneCamera::TransformPoint (comp.extraWorld[0], kSlot, slot));
        Assert::IsTrue (SceneCamera::ProjectToScreen (comp.viewProj, slot, comp.viewportPx, slotPx));
        Assert::IsTrue (DeskSceneLayout::GetFacing (comp.viewProj, corners[0], normal) > DeskSceneLayout::kFaceLabelFullFacing, L"the label faces the viewer");

        for (const auto & corner : corners)
        {
            float  px[2] = {};

            Assert::IsTrue (SceneCamera::ProjectToScreen (comp.viewProj, corner, comp.viewportPx, px));
            Assert::IsTrue (DeskSceneHitTester::IsOverApple3Drive (comp, comp.extraWorld[0], px[0], px[1]), L"the label is on the drive");
            Assert::IsTrue (px[1] > slotPx[1], L"the label is below the slot");
        }
    }


    //  The built-in drive has no Disk /// on the desk, so there is no gap for it.
    TEST_METHOD (NoGapIsLeftForTheBuiltInDrive)
    {
        DeskSceneMetrics      metrics = MakeApple3();
        DeskSceneComposition  comp;
        Box                   drive;



        AddExtra (metrics, DeskDriveModel::Disk3, DeskDriveSpot::RightStack, 0);

        comp  = Compose (metrics, 1);
        drive = GetExtraBox (comp, metrics, 1);

        AssertNear (GetExtraBox (comp, metrics, 0).hi[0] + DeskSceneLayout::kRecorderGapMm, drive.lo[0], L"the first drive on the desk is next to the machine");
    }


    //  A tall stack raises the monitor and not the person at the desk.
    TEST_METHOD (AProFileDoesNotRaiseTheEye)
    {
        DeskSceneMetrics  metrics  = MakeApple3();
        float             plain[3] = {};
        float             tall[3]  = {};



        Assert::IsTrue (DeskSceneLayout::TryGetEyePoint (Compose (metrics, 1).viewProj, plain));

        AddExtra (metrics, DeskDriveModel::ProFile, DeskDriveSpot::UnderMonitor, 1);

        Assert::IsTrue (DeskSceneLayout::TryGetEyePoint (Compose (metrics, 1).viewProj, tall));

        Assert::AreEqual (DeskSceneLayout::kMaxEyeAboveDeskMm, tall[1], 1.0f, L"the eye is at a seated person's height");
        Assert::AreEqual (plain[1], tall[1], 1.0f, L"the ProFile doesn't raise the eye");
    }


    //  A //e's drives are the lowest things on the desk, so their labels need
    //  room below it. An Apple ///'s keyboard is lower than its drives.
    TEST_METHOD (OnlyDrivesAtTheFrontNeedRoomForLabels)
    {
        DeskSceneMetrics  apple3 = MakeApple3();
        DeskSceneMetrics  apple2 = MakeApple3();
        DeskSceneMetrics  none   = MakeApple3();



        apple2.extraCount = 0;
        none.extraCount   = 0;

        Assert::IsFalse (DeskSceneLayout::HasLabelsUnderDesk (apple3, 2));
        Assert::IsTrue  (DeskSceneLayout::HasLabelsUnderDesk (apple2, 2));
        Assert::IsFalse (DeskSceneLayout::HasLabelsUnderDesk (none,   0));

        AddExtra (none, DeskDriveModel::HardDisk20SC, DeskDriveSpot::LeftStack, 0);
        Assert::IsTrue  (DeskSceneLayout::HasLabelsUnderDesk (none,   0));
    }


    //  The machine is in the middle of the window, top to bottom.
    TEST_METHOD (TheDefaultViewIsCenteredTopToBottom)
    {
        static constexpr RECT  s_kViewports[] =
        {
            { 0, 0, 1218, 829 },
            { 0, 0, 1600, 1000 },
            { 0, 0, 1000, 1000 },
        };
        static constexpr int   kMostOffPx     = 6;

        DeskSceneMetrics  metrics = MakeApple3();



        for (const RECT & viewport : s_kViewports)
        {
            DeskSceneComposition  comp;
            int                   above = 0;
            int                   below = 0;



            AssertSucceeded (DeskSceneLayout::Compute (viewport, 96, 2, metrics, comp));

            above = comp.sceneRectPx.top    - viewport.top;
            below = viewport.bottom - comp.sceneRectPx.bottom;

            Assert::IsTrue (std::abs (above - below) <= kMostOffPx,
                            std::format (L"{} x {}: {} pixels above, {} below", viewport.right, viewport.bottom, above, below).c_str());
        }
    }


    //  At 100%, the keyboard and the drive beside the machine are both next to
    //  the window's edges. A window fitted to one box around the machine and
    //  the drive has room for a keyboard as wide as the two together.
    TEST_METHOD (TheWindowAt100PercentFitsTheMachineAndItsDrives)
    {
        static constexpr int   kDisplayW    = 560;
        static constexpr int   kDisplayH    = 384;
        static constexpr LONG  kMostEmptyPx = 12;



        for (int drives = 0; drives <= 3; drives++)
        {
            DeskSceneMetrics      metrics = MakeApple3();
            DeskSceneComposition  comp;
            SIZE                  center  = {};
            RECT                  devices = {};
            std::wstring          where   = std::format (L"{} drives beside the machine", drives);



            for (int level = 0; level < drives; level++)
            {
                AddExtra (metrics, DeskDriveModel::Disk3, DeskDriveSpot::RightStack, level);
            }

            center = DeskSceneLayout::CenterSizeForDisplayPx (kDisplayW, kDisplayH, 96, 1, metrics);
            AssertSucceeded (DeskSceneLayout::Compute ({ 0, 0, center.cx, center.cy }, 96, 1, metrics, comp));

            devices = comp.monitorRectPx;

            for (int i = 0; i < metrics.extraCount; i++)
            {
                UnionRect (&devices, &devices, &comp.extraRectPx[i]);
            }

            Assert::IsTrue (devices.left >= 0 && devices.right <= center.cx,             (where + L" are in the window").c_str());
            Assert::IsTrue (devices.left <= kMostEmptyPx,                                (where + L": the left edge").c_str());
            Assert::IsTrue (center.cx - devices.right <= kMostEmptyPx,                   (where + L": the right edge").c_str());
            Assert::AreEqual ((float) kDisplayH, DeskSceneLayout::MeasurePictureHeightPx (comp, metrics.glass, kDisplayW, kDisplayH), 3.0f, where.c_str());
        }
    }
};
