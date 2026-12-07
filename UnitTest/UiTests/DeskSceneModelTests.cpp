#include "Pch.h"
#include "../EhmTestHelper.h"

#include "Ui/Chrome/DriveWidget.h"
#include "Devices/Printer/MeshBlob.h"
#include "Devices/Printer/MeshNormals.h"
#include "Devices/Printer/ObjMeshParser.h"
#include "Ui/Scene/DeskSceneModel.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneModelTests
//
//  Model load and discovery over synthetic OBJ/MTL text: sub-mesh split by
//  material color, glass surface derivation, UV synthesis exactness, lamp
//  discovery, and region box order. The glass fixture is generated with the
//  SAME spherical-sag formula as scripts/modelgen/gen_monitor2c.py (rect,
//  front plane, radius = 3.0 x half-diagonal), so the derivation is exercised
//  against the shipping geometry's shape, just at test-sized resolution --
//  UnitTest carries no resources by design, and the real embedded model goes
//  through this exact code path in the app.
//
////////////////////////////////////////////////////////////////////////////////

// The synthetic monitor glass: the generator's rect and radius.
static constexpr float   s_kGlassX0    = 29.0f;
static constexpr float   s_kGlassX1    = 219.0f;
static constexpr float   s_kGlassZ0    = 77.0f;
static constexpr float   s_kGlassZ1    = 197.0f;
static constexpr float   s_kGlassBaseY = 6.0f;





////////////////////////////////////////////////////////////////////////////////
//
//  LoadFromText
//
//  DeskSceneModel loads a BAKED blob now, and these fixtures stay written as
//  OBJ text because that is the form a person can read and edit. Baking each
//  one here keeps the fixtures legible and, incidentally, puts every case
//  below through the same pack and unpack the build performs on the shipping
//  models.
//
////////////////////////////////////////////////////////////////////////////////

static HRESULT LoadFromText (DeskSceneModel    & model,
                             DeskDeviceKind      kind,
                             const std::string & obj,
                             const std::string & mtl)
{
    std::vector<ObjTriangle>           triangles;
    std::vector<std::string>           names;
    std::vector<uint8_t>               blob;
    HRESULT                            hr        = S_OK;
    std::vector<std::array<float, 3>>  normals;



    hr = ObjMeshParser::Parse (obj, mtl, triangles, names);
    CHR (hr);

    MeshNormals::Compute (triangles, MeshNormals::kDefaultSmoothingDeg, normals);

    hr = MeshBlob::Write (triangles, names, normals, blob);
    CHR (hr);

    hr = model.Load (kind, blob);

Error:
    return hr;
}




TEST_CLASS (DeskSceneModelTests)
{
public:

    static float GlassRadius()
    {
        float   halfW = (s_kGlassX1 - s_kGlassX0) * 0.5f;
        float   halfH = (s_kGlassZ1 - s_kGlassZ0) * 0.5f;

        return 3.0f * std::sqrt (halfW * halfW + halfH * halfH);
    }

    // Emits one axis-aligned box (8 vertices, 6 quad faces) under `mtl`.
    static void AppendBox (std::string & obj, int & vertexBase,
                           float x0, float y0, float z0,
                           float x1, float y1, float z1,
                           const char * mtl)
    {
        char   line[128] = {};
        float  xs[2]     = { x0, x1 };
        float  ys[2]     = { y0, y1 };
        float  zs[2]     = { z0, z1 };
        int    b         = vertexBase;

        for (int i = 0; i < 8; i++)
        {
            sprintf_s (line, "v %g %g %g\n", xs[(i >> 0) & 1], ys[(i >> 1) & 1], zs[(i >> 2) & 1]);
            obj += line;
        }

        sprintf_s (line, "usemtl %s\n", mtl);
        obj += line;

        {
            int   quads[6][4] = { { 0, 1, 3, 2 }, { 4, 5, 7, 6 }, { 0, 1, 5, 4 },
                                  { 2, 3, 7, 6 }, { 0, 2, 6, 4 }, { 1, 3, 7, 5 } };

            for (int q = 0; q < 6; q++)
            {
                sprintf_s (line, "f %d %d %d %d\n",
                           b + quads[q][0] + 1, b + quads[q][1] + 1,
                           b + quads[q][2] + 1, b + quads[q][3] + 1);
                obj += line;
            }
        }

        vertexBase += 8;
    }

    // Emits the spherical-sag glass grid with the generator's exact formula.
    static void AppendGlassGrid (std::string & obj, int & vertexBase, int cols, int rows)
    {
        char    line[128] = {};
        float   cx        = (s_kGlassX0 + s_kGlassX1) * 0.5f;
        float   cz        = (s_kGlassZ0 + s_kGlassZ1) * 0.5f;
        float   radius    = GlassRadius();
        float   halfW     = (s_kGlassX1 - s_kGlassX0) * 0.5f;
        float   halfH     = (s_kGlassZ1 - s_kGlassZ0) * 0.5f;
        float   halfDiag  = std::sqrt (halfW * halfW + halfH * halfH);
        float   maxSag    = radius - std::sqrt (radius * radius - halfDiag * halfDiag);
        int     b         = vertexBase;

        for (int r = 0; r <= rows; r++)
        {
            for (int c = 0; c <= cols; c++)
            {
                float   x   = s_kGlassX0 + (s_kGlassX1 - s_kGlassX0) * (float) c / (float) cols;
                float   z   = s_kGlassZ0 + (s_kGlassZ1 - s_kGlassZ0) * (float) r / (float) rows;
                float   rr  = std::sqrt ((x - cx) * (x - cx) + (z - cz) * (z - cz));
                float   sag = radius - std::sqrt (radius * radius - rr * rr);
                float   y   = s_kGlassBaseY - (maxSag - sag);

                sprintf_s (line, "v %g %g %g\n", x, y, z);
                obj += line;
            }
        }

        obj += "usemtl glass\n";

        for (int r = 0; r < rows; r++)
        {
            for (int c = 0; c < cols; c++)
            {
                int   v00 = b + r * (cols + 1) + c + 1;
                int   v01 = v00 + 1;
                int   v10 = v00 + (cols + 1);
                int   v11 = v10 + 1;

                sprintf_s (line, "f %d %d %d %d\n", v00, v01, v11, v10);
                obj += line;
            }
        }

        vertexBase += (rows + 1) * (cols + 1);
    }

    static std::string Mtl()
    {
        return
            "newmtl case\nKd 0.833 0.784 0.659\n"
            "newmtl glass\nKd 0.05 0.09 0.07\n"
            "newmtl lamp\nKd 0.29 0.87 0.38\n"
            "newmtl led\nKd 0.90 0.12 0.10\n"
            "newmtl door\nKd 0.16 0.16 0.18\n"
            "newmtl tab\nKd 0.23 0.23 0.25\n";
    }

    static std::string MonitorObj (bool withGlass = true)
    {
        std::string   obj;
        int           base = 0;

        AppendBox (obj, base, 0.0f, 0.0f, 0.0f, 248.0f, 280.0f, 226.0f, "case");
        AppendBox (obj, base, 210.0f, -5.0f, 45.0f, 218.0f, -4.0f, 52.0f, "lamp");

        if (withGlass)
        {
            AppendGlassGrid (obj, base, 8, 6);
        }

        return obj;
    }

    // The synthetic door assembly, matching the generator's layout: the door
    // bar with the latch tab proud of it. The hinge is the bar's top-back
    // edge: (y, z) = (s_kDoorBackY, s_kDoorTopZ).
    static constexpr float   s_kDoorBackY = -1.0f;
    static constexpr float   s_kDoorTopZ  = 61.0f;

    static std::string DriveObj (bool withDoor = true)
    {
        std::string   obj;
        int           base = 0;

        AppendBox (obj, base, 0.0f, 0.0f, 0.0f, 155.0f, 222.0f, 86.0f, "case");
        AppendBox (obj, base, 65.0f, -2.6f, 13.0f, 71.0f, -0.6f, 19.0f, "led");

        if (withDoor)
        {
            AppendBox (obj, base, 14.0f, -2.3f, 52.0f, 141.0f, s_kDoorBackY, s_kDoorTopZ, "door");
            AppendBox (obj, base, 65.5f, -3.1f, 53.5f, 89.5f, -2.3f, 59.5f, "tab");
        }

        return obj;
    }

    //  THE HD20SC'S MODEL NUMBER IS SET GLYPH BY GLYPH, left to right from
    //  the badge, and a character without a glyph is skipped.
    TEST_METHOD (HardDisk_Label_Follows_Its_Text)
    {
        std::vector<Dxui3DRenderer::Vertex>  twenty;
        std::vector<Dxui3DRenderer::Vertex>  thirtyTwo;
        std::vector<Dxui3DRenderer::Vertex>  skipped;
        std::vector<Dxui3DRenderer::Vertex>  five;
        float                                rightTwenty = -FLT_MAX;
        float                                rightFive   = -FLT_MAX;



        DeskSceneModel::StampHardDiskLabel (twenty,    L"20SC");
        DeskSceneModel::StampHardDiskLabel (thirtyTwo, L"32SC");
        DeskSceneModel::StampHardDiskLabel (skipped,   L"20?SC");
        DeskSceneModel::StampHardDiskLabel (five,      L"5SC");

        Assert::IsFalse  (twenty.empty());
        Assert::IsFalse  (thirtyTwo.empty());
        Assert::AreEqual (twenty.size(), skipped.size(), L"the unknown character adds nothing");

        for (const Dxui3DRenderer::Vertex & v : twenty) { rightTwenty = std::max (rightTwenty, v.x); }
        for (const Dxui3DRenderer::Vertex & v : five)   { rightFive   = std::max (rightFive,   v.x); }

        Assert::IsTrue (rightFive < rightTwenty, L"one digit ends nearer the badge than two");
    }

    TEST_METHOD (Monitor_Splits_Glass_And_Derives_The_Surface)
    {
        DeskSceneModel   model;



        AssertSucceeded (LoadFromText (model, DeskDeviceKind::Monitor2c, MonitorObj(), Mtl()));
        Assert::IsTrue  (model.HasGlass());

        {
            const CurvedDisplaySurface &  surface = model.Surface();

            Assert::AreEqual (s_kGlassX0, surface.x0, 0.01f);
            Assert::AreEqual (s_kGlassX1, surface.x1, 0.01f);
            Assert::AreEqual (s_kGlassZ0, surface.z0, 0.01f);
            Assert::AreEqual (s_kGlassZ1, surface.z1, 0.01f);

            // The loader lifts the glass (verts + surface together) clear of
            // the coplanar cavity front.
            Assert::AreEqual (s_kGlassBaseY - DeskSceneModel::kGlassLiftMm, surface.baseY, 0.01f);

            // The radius is DERIVED from the measured sag; it must land on
            // the generator's parameter within grid-resolution error.
            Assert::AreEqual (GlassRadius(), surface.radius, GlassRadius() * 0.01f);
            Assert::IsTrue   (CurvedDisplayMath::IsValid (surface));
        }
    }

    TEST_METHOD (Glass_Uvs_Are_Exact_At_The_Rect_Corners)
    {
        DeskSceneModel   model;



        AssertSucceeded (LoadFromText (model, DeskDeviceKind::Monitor2c, MonitorObj(), Mtl()));

        for (const Dxui3DRenderer::Vertex & v : model.GlassVerts())
        {
            if (std::abs (v.x - s_kGlassX0) < 0.01f && std::abs (v.z - s_kGlassZ1) < 0.01f)
            {
                Assert::AreEqual (0.0f, v.u, 1e-4f);
                Assert::AreEqual (0.0f, v.v, 1e-4f);
            }

            if (std::abs (v.x - s_kGlassX1) < 0.01f && std::abs (v.z - s_kGlassZ0) < 0.01f)
            {
                Assert::AreEqual (1.0f, v.u, 1e-4f);
                Assert::AreEqual (1.0f, v.v, 1e-4f);
            }
        }
    }

    TEST_METHOD (Glass_Tint_Is_White_So_The_Picture_Passes_Through)
    {
        DeskSceneModel   model;



        AssertSucceeded (LoadFromText (model, DeskDeviceKind::Monitor2c, MonitorObj(), Mtl()));
        Assert::IsFalse (model.GlassVerts().empty());

        for (const Dxui3DRenderer::Vertex & v : model.GlassVerts())
        {
            Assert::AreEqual (1.0f, v.r);
            Assert::AreEqual (1.0f, v.g);
            Assert::AreEqual (1.0f, v.b);
            Assert::AreEqual (1.0f, v.a);
        }
    }

    TEST_METHOD (Monitor_Missing_Glass_Is_A_Broken_Asset)
    {
        UnitTestHelpers::ExpectedEhmAssert  expect;
        DeskSceneModel                      model;



        // Two guards fire: BuildGlassSurface's empty-glass check and Load's
        // CHRA on the propagated failure.
        AssertFailed (LoadFromText (model, DeskDeviceKind::Monitor2c, MonitorObj (false), Mtl()));
        expect.RequireCount (2);
    }

    TEST_METHOD (Drive_Finds_Its_Lamp_And_Nests_Eject_Inside_Body)
    {
        DeskSceneModel   model;



        AssertSucceeded (LoadFromText (model, DeskDeviceKind::DiskII, DriveObj(), Mtl()));
        Assert::IsFalse (model.HasGlass());
        Assert::IsFalse (model.LampVerts().empty());
        Assert::AreEqual ((size_t) 1, model.Lamps().size());

        // The lamp anchor is the LED box's center.
        Assert::AreEqual (68.0f, model.Lamps()[0].center[0], 0.01f);
        Assert::AreEqual (16.0f, model.Lamps()[0].center[2], 0.01f);

        // ...and the lens face plus its per-axis half-extents, which is what
        // the scene shapes its glow from. The box spans y -2.6..-0.6 and 6 mm
        // on each in-plane axis, and the viewer is at -Y, so the face is the
        // MOST NEGATIVE y -- a mid-Y anchor would bury the glow in the lens.
        Assert::AreEqual (-2.6f, model.Lamps()[0].frontY,  0.01f);
        Assert::AreEqual ( 3.0f, model.Lamps()[0].radiusX, 0.01f);
        Assert::AreEqual ( 3.0f, model.Lamps()[0].radiusZ, 0.01f);

        // THREE boxes -- the slot band, the finger notch, the body -- and no
        // padlock among them: the write-protect badge is not stamped on a
        // faceplate any more, it hangs beside the mounted disk's NAME. The
        // region only exists for a model that carries the stamp, so a drive
        // that does not carry it must not contribute a degenerate box at the
        // model's origin -- which, padded by the badge's hit slack, would be a
        // live target sitting on the case's bottom-left corner, quietly taking
        // clicks that mean browse.
        Assert::IsTrue (model.PadlockVerts().empty());
        Assert::AreEqual ((size_t) 3, model.RegionBoxes().size());
        Assert::IsTrue (model.RegionBoxes()[0].region == DriveWidgetRegion::Eject);
        Assert::IsTrue (model.RegionBoxes()[1].region == DriveWidgetRegion::Eject);
        Assert::IsTrue (model.RegionBoxes()[2].region == DriveWidgetRegion::Body);

        // Both eject boxes sit inside the body box -- precedence by
        // declaration order, like the 2D widget's eject-inside-body rects.
        for (size_t eject = 0; eject < 2; eject++)
        {
            for (int axis = 0; axis < 3; axis++)
            {
                Assert::IsTrue (model.RegionBoxes()[eject].boxMin[axis] >= model.RegionBoxes()[2].boxMin[axis]);
                Assert::IsTrue (model.RegionBoxes()[eject].boxMax[axis] <= model.RegionBoxes()[2].boxMax[axis]);
            }
        }
    }

    // The 3.5-inch drive's case as cad_floppy35.py builds it, at test size:
    // the case, its lamp, and the back of its slot 6.5 mm behind the face.
    static std::string Floppy35Obj()
    {
        std::string   obj;
        int           base = 0;

        AppendBox (obj, base, 0.0f, 0.0f, 0.0f, 140.0f, 200.0f, 50.0f, "case");
        AppendBox (obj, base, 7.0f, -0.3f, 30.0f, 10.0f, 0.2f, 32.0f, "led");
        AppendBox (obj, base, 15.4f, 6.5f, 32.0f, 116.2f, 7.0f, 37.0f, "slot_back");

        return obj;
    }

    //  A 3.5-INCH DRIVE LOADS WITH ITS LAMP AND ITS SLOT, which is where the
    //  scene draws a disk that is in the drive. The back of the slot is drawn
    //  as part of the case.
    TEST_METHOD (Floppy35_Finds_Its_Lamp_And_Slot)
    {
        DeskSceneModel  model;
        const float   * slot = nullptr;



        AssertSucceeded (LoadFromText (model, DeskDeviceKind::HardDisk20SC, Floppy35Obj(), Mtl()));
        Assert::AreEqual ((size_t) 1, model.Lamps().size());
        Assert::IsTrue (model.HasSlot());

        slot = model.SlotBox();
        Assert::AreEqual (15.4f,  slot[0], 0.01f);
        Assert::AreEqual (6.5f,   slot[1], 0.01f);
        Assert::AreEqual (32.0f,  slot[2], 0.01f);
        Assert::AreEqual (116.2f, slot[3], 0.01f);
        Assert::AreEqual (37.0f,  slot[5], 0.01f);
        Assert::AreEqual ((size_t) 2 * 12 * 3, model.OpaqueVerts().size(), L"the case and the back of the slot are drawn");
    }

    //  A GRAINED FINISH IS REQUESTED BY NAME and keeps the part's color:
    //  `grain_coarse` and `grain_fine` set their pebble values, any other
    //  name sets none, and the pebbled black marker sets exactly 1.
    TEST_METHOD (Grain_Prefix_Sets_The_Pebble_And_Keeps_The_Color)
    {
        DeskSceneModel   model;
        std::string      obj;
        int              base = 0;
        std::string      mtl  = Mtl() +
                                "newmtl grain_coarse_cap\nKd 0.851 0.839 0.800\n"
                                "newmtl grain_fine_body\nKd 0.816 0.812 0.788\n"
                                "newmtl plate\nKd 0.135 0.130 0.150\n";
        int              seen[3] = {};



        Assert::AreEqual (DeskSceneModel::kGrainCoarse, DeskSceneModel::GetGrainFinish ("grain_coarse_front_cap"));
        Assert::AreEqual (DeskSceneModel::kGrainFine,   DeskSceneModel::GetGrainFinish ("grain_fine"));
        Assert::AreEqual (0.0f,                         DeskSceneModel::GetGrainFinish ("case"));
        Assert::AreEqual (0.0f,                         DeskSceneModel::GetGrainFinish ("coarse_grain"));

        AppendBox (obj, base, 0.0f, 0.0f, 0.0f, 155.0f, 222.0f, 86.0f, "case");
        AppendBox (obj, base, 65.0f, -2.6f, 13.0f, 71.0f, -0.6f, 19.0f, "led");
        AppendBox (obj, base, 0.0f, -10.0f, 0.0f, 10.0f, -5.0f, 10.0f, "grain_coarse_cap");
        AppendBox (obj, base, 20.0f, -10.0f, 0.0f, 30.0f, -5.0f, 10.0f, "grain_fine_body");
        AppendBox (obj, base, 40.0f, -10.0f, 0.0f, 50.0f, -5.0f, 10.0f, "plate");

        AssertSucceeded (LoadFromText (model, DeskDeviceKind::HardDisk20SC, obj, mtl));

        for (const Dxui3DRenderer::Vertex & v : model.OpaqueVerts())
        {
            if (v.pebble == DeskSceneModel::kGrainCoarse)
            {
                Assert::AreEqual (0.851f, v.r, 1e-3f);
                Assert::AreEqual (0.800f, v.b, 1e-3f);
                seen[0]++;
            }
            else if (v.pebble == DeskSceneModel::kGrainFine)
            {
                Assert::AreEqual (0.816f, v.r, 1e-3f);
                Assert::AreEqual (0.788f, v.b, 1e-3f);
                seen[1]++;
            }
            else if (v.pebble == 1.0f)
            {
                Assert::AreEqual (DeskSceneModel::kPlateMatteRgb[0], v.r, 1e-3f);
                seen[2]++;
            }
            else
            {
                Assert::AreEqual (0.0f, v.pebble);
            }
        }

        Assert::IsTrue (seen[0] > 0 && seen[1] > 0 && seen[2] > 0);
    }

    //  A HARD DISK HAS NO SLOT, and the disk in a drive is drawn only where a
    //  slot is.
    TEST_METHOD (HardDisk_Has_No_Slot)
    {
        DeskSceneModel                       model;
        std::vector<Dxui3DRenderer::Vertex>  disk;



        AssertSucceeded (LoadFromText (model, DeskDeviceKind::HardDisk20SC, DriveObj (false), Mtl()));
        Assert::IsFalse (model.HasSlot());

        model.BuildDiskInSlot (disk);
        Assert::IsTrue (disk.empty());
    }

    //  A DISK IN A 3.5-INCH DRIVE is drawn as its back edge in the slot:
    //  inside the slot's width and height, behind the case's front, and in
    //  front of the back of the slot.
    TEST_METHOD (Disk_In_The_Slot_Sits_Inside_It)
    {
        DeskSceneModel                       model;
        std::vector<Dxui3DRenderer::Vertex>  disk;
        const float                        * slot  = nullptr;
        float                                front = FLT_MAX;



        AssertSucceeded (LoadFromText (model, DeskDeviceKind::HardDisk20SC, Floppy35Obj(), Mtl()));
        slot = model.SlotBox();

        model.BuildDiskInSlot (disk);
        Assert::IsFalse (disk.empty());

        for (const Dxui3DRenderer::Vertex & v : disk)
        {
            Assert::IsTrue (v.x > slot[0] && v.x < slot[3], L"inside the slot's width");
            Assert::IsTrue (v.z > slot[2] && v.z < slot[5], L"inside the slot's height");
            Assert::IsTrue (v.y <= slot[1], L"in front of the back of the slot");
            Assert::IsTrue (v.nx != 0.0f || v.ny != 0.0f || v.nz != 0.0f, L"lit");
            front = std::min (front, v.y);
        }

        Assert::IsTrue (front > model.FrontPlaneY(), L"behind the case's front");
        Assert::IsTrue (front < slot[1] - 3.0f, L"far enough in front of the back of the slot to be seen");
    }

    //
    //  A DOOR IS A SMALL THING TO HIT, and an open one is smaller still: it
    //  has swung up into the case, or -- on the //c -- travelled out over the
    //  lid as a bar a few millimeters tall. What does not move, and what the
    //  eye finds on the face anyway, is the notch it lies in. So the notch is
    //  the target, all of it.
    //
    //  The check that matters is that eject reaches BELOW the shut door's
    //  bottom edge, in each drive's own model space. That lower stretch of the
    //  recess is the part a hand actually goes into, and a box that merely
    //  wrapped the door would leave it exactly as dead as it was.
    //
    TEST_METHOD (Eject_Reaches_The_Whole_Finger_Notch_Not_Just_Behind_The_Door)
    {
        // Off the shipping meshes: the shut door's bottom edge, then the floor
        // and the ceiling of the recess it lies in. DiskII.mesh's door begins
        // at z 44.1 over a notch_liner open down to 25.4; Disk2c.mesh's lever
        // begins at 25.9 over a notch whose floor is cad_disk2c.py's
        // SLOT_Z0 - 12.
        const DeskDeviceKind  kinds[]       = { DeskDeviceKind::DiskII, DeskDeviceKind::Disk2c };
        constexpr float       doorBottomZ[] = { 44.14f, 25.90f };
        constexpr float       notchFloorZ[] = { 25.42f, 13.90f };
        constexpr float       notchTopZ[]   = { 78.75f, 46.00f };



        for (size_t i = 0; i < std::size (kinds); i++)
        {
            DeskSceneModel   model;
            float            lowestEjectZ  = FLT_MAX;
            float            highestEjectZ = -FLT_MAX;
            float            columnWidth   = 0.0f;
            float            caseWidth     = 0.0f;

            AssertSucceeded (LoadFromText (model, kinds[i], DriveObj(), Mtl()));

            for (const DeskRegionBox & box : model.RegionBoxes())
            {
                if (box.region != DriveWidgetRegion::Eject)
                {
                    continue;
                }

                // The lowest eject box IS the notch column: nothing else on
                // either face reaches under the slot.
                if (box.boxMin[2] < lowestEjectZ)
                {
                    lowestEjectZ = box.boxMin[2];
                    columnWidth  = box.boxMax[0] - box.boxMin[0];
                }

                highestEjectZ = std::max (highestEjectZ, box.boxMax[2]);
            }

            // The body box lists last, and it is the whole case.
            caseWidth = model.RegionBoxes().back().boxMax[0] -
                        model.RegionBoxes().back().boxMin[0];

            Assert::IsTrue (lowestEjectZ  <= notchFloorZ[i], L"eject stops above the notch's floor");
            Assert::IsTrue (highestEjectZ >= notchTopZ[i],   L"eject stops below the notch's top");
            Assert::IsTrue (lowestEjectZ  <  doorBottomZ[i], L"eject reaches no further down than the door");

            // Still a COLUMN, though. Reaching the recess by dropping the
            // full-width slot band instead would take the face's plain corners
            // with it, where a click means browse rather than eject.
            Assert::IsTrue (columnWidth < caseWidth * 0.5f, L"the notch box claims half the face");
        }
    }

    TEST_METHOD (Ground_Footprint_Always_Has_Area_And_Stays_Inside_The_Box)
    {
        // The contact shadow is sized from this rect, so a footprint with no
        // area on one axis means no shadow at all -- silently, since a
        // zero-area rect draws nothing. That is exactly how the monitor lost
        // its shadow: its shell TAPERS 6 mm from front edge to back, so a
        // narrow ground band found only the front edge and reported a
        // footprint one line deep. The band is proportional to the model's
        // height for that reason, and a degenerate patch falls back to the
        // box rather than collapsing.
        const DeskDeviceKind  kinds[] = { DeskDeviceKind::Monitor2c, DeskDeviceKind::DiskII };

        for (DeskDeviceKind kind : kinds)
        {
            DeskSceneModel   model;
            float            boundsMin[3] = {};
            float            boundsMax[3] = {};
            float            footMin[2]   = {};
            float            footMax[2]   = {};

            AssertSucceeded (LoadFromText (model, kind,
                                          (kind == DeskDeviceKind::Monitor2c) ? MonitorObj() : DriveObj(),
                                          Mtl()));

            model.BoundsMin    (boundsMin);
            model.BoundsMax    (boundsMax);
            model.FootprintMin (footMin);
            model.FootprintMax (footMax);

            Assert::IsTrue (footMax[0] > footMin[0],
                            L"footprint must have width -- a zero-area rect draws no shadow");
            Assert::IsTrue (footMax[1] > footMin[1],
                            L"footprint must have depth -- a zero-area rect draws no shadow");

            for (int axis = 0; axis < 2; axis++)
            {
                Assert::IsTrue (footMin[axis] >= boundsMin[axis] &&
                                footMax[axis] <= boundsMax[axis],
                                L"the contact patch cannot reach outside the model's own box");
            }
        }
    }

    TEST_METHOD (Identity_Colors_Are_Farther_Apart_Than_The_Match_Epsilon)
    {
        // Sub-meshes are identified by Kd VALUE within kKdEpsilon per channel,
        // so any two identity colors closer than that would make the split
        // order-dependent -- and a MODEL color that drifts inside epsilon of
        // one is swept into that sub-mesh silently. That is not hypothetical:
        // the monitor's screen-cavity color was (0.070, 0.075, 0.080), inside
        // epsilon of the glass Kd on all three channels, so the entire recess
        // was classified as glass and dropped (the scene builds its own tube).
        // Nothing looked wrong until a second dark part was added next to a
        // lamp and vanished. This pins the palette's own separation; the
        // generators carry the matching rule for the colors they invent.
        const float *  palette[] =
        {
            DeskSceneModel::kGlassKd,
            DeskSceneModel::kMonitorLampKd,
            DeskSceneModel::kDriveLampKd,
            DeskSceneModel::kDriveDoorKd,
            DeskSceneModel::kDriveLatchKd,
        };

        for (size_t a = 0; a < std::size (palette); a++)
        {
            for (size_t b = a + 1; b < std::size (palette); b++)
            {
                bool  separated = false;

                for (int c = 0; c < 3; c++)
                {
                    separated = separated ||
                                std::abs (palette[a][c] - palette[b][c]) > DeskSceneModel::kKdEpsilon;
                }

                Assert::IsTrue (separated,
                                L"two identity colors are within the match epsilon on every "
                                L"channel -- the sub-mesh split would depend on test order");
            }
        }
    }

    TEST_METHOD (Drive_Splits_The_Door_And_Finds_The_Hinge)
    {
        DeskSceneModel   model;
        float            pivotY = 0.0f;
        float            pivotZ = 0.0f;



        AssertSucceeded (LoadFromText (model, DeskDeviceKind::DiskII, DriveObj(), Mtl()));
        Assert::IsFalse (model.DoorVerts().empty());

        // The pole is the CANTILEVER's center, a fixed point inside the drive
        // -- deliberately not the door's own top-back edge, which is a hinge.
        // Deriving it from the assembly made the mechanism a function of the
        // door's bounding box, so remodeling the door moved the mechanism.
        model.DoorPivot (pivotY, pivotZ);
        Assert::AreEqual (DeskSceneModel::kDiskIiDoorPoleY, pivotY, 0.01f);
        Assert::AreEqual (DeskSceneModel::kDiskIiDoorPoleZ, pivotZ, 0.01f);
        Assert::IsTrue   (pivotY > 0.0f, L"the pole belongs inside the drive");

        // The door left the opaque batch: nothing opaque remains in the
        // door bar's proud slab in front of the faceplate.
        for (const Dxui3DRenderer::Vertex & v : model.OpaqueVerts())
        {
            bool  inDoorSlab = v.y < -0.9f && v.y > -3.2f &&
                               v.z > 52.5f && v.z < 60.5f &&
                               v.x > 30.0f && v.x < 130.0f;

            Assert::IsFalse (inDoorSlab);
        }
    }

    TEST_METHOD (Drive_Missing_Door_Is_A_Broken_Asset)
    {
        UnitTestHelpers::ExpectedEhmAssert  expect;
        DeskSceneModel                      model;



        AssertFailed (LoadFromText (model, DeskDeviceKind::DiskII, DriveObj (false), Mtl()));
        expect.RequireCount (1);
    }

    // What the pole and the angle are FOR, asserted as the pose they produce
    // rather than as two numbers. This is the check that would have caught the
    // door swinging out toward the camera, which is what it used to do.
    TEST_METHOD (Door_Fully_Open_Rises_Into_The_Notch_Instead_Of_Swinging_Out)
    {
        // The closed pose of the door's bottom edge, on the drive face at the
        // slot frame's bottom -- the two points the mechanism was solved from.
        const float  kClosedY = -1.0f;
        const float  kClosedZ = 44.144f;

        std::vector<Dxui3DRenderer::Vertex>   base (1);
        std::vector<Dxui3DRenderer::Vertex>   open;

        base[0].y = kClosedY;
        base[0].z = kClosedZ;

        DeskSceneModel::RotateDoorVerts (base,
                                         DeskSceneModel::kDiskIiDoorPoleY,
                                         DeskSceneModel::kDiskIiDoorPoleZ,
                                         DeskSceneModel::kDiskIiDoorOpenRad,
                                         open);

        // It RISES: the bottom edge ends up at the notch's top, some 37 mm
        // above where it started, which is what leaves only that edge showing.
        Assert::AreEqual (78.75f, open[0].z, 0.5f);

        // And it does NOT come toward the viewer. The old mechanism drove the
        // bottom edge to negative y -- out of the drive and into the room.
        Assert::IsTrue (open[0].y > kClosedY,
                        L"the door must travel back into the drive, not out at the viewer");
        Assert::AreEqual (0.0f, open[0].y, 0.5f);
    }

    //
    //  THE //c's LATCH TRAVELS A PATH, and what this pins down is that the
    //  path has no corner in it. It reported as a stutter partway through the
    //  eject animation, and there were two reasons for one symptom:
    //
    //    - the two legs are 4 mm and 13 mm and each got HALF the timeline, so
    //      the latch crawled back and then trebled its speed going up.
    //    - and it turned ninety degrees between two frames.
    //
    //  Splitting by distance fixes the first. Only an arc fixes the second,
    //  and the second is the one the eye actually catches -- so that is what
    //  this measures: the angle between one frame's step and the next, over a
    //  sampling finer than the animation will ever be drawn at. The old path
    //  turns 90 degrees in a single step. Anything that reintroduces a corner
    //  will show up here as tens of degrees, whatever it does to the speed.
    //
    TEST_METHOD (Sliding_Door_Turns_Its_Corner_As_An_Arc_Not_A_Kink)
    {
        constexpr int    kSamples    = 128;
        constexpr float  kMaxTurnDeg = 15.0f;

        std::vector<Dxui3DRenderer::Vertex>   base (1);
        std::vector<float>                    py (kSamples + 1);
        std::vector<float>                    pz (kSamples + 1);
        float                                 worstDeg = 0.0f;

        for (int i = 0; i <= kSamples; i++)
        {
            std::vector<Dxui3DRenderer::Vertex>   at;

            DeskSceneModel::SlideDoorVerts (base,
                                            DeskSceneModel::kDisk2cDoorInMm,
                                            DeskSceneModel::kDisk2cDoorUpMm,
                                            (float) i / (float) kSamples,
                                            at);
            py[i] = at[0].y;
            pz[i] = at[0].z;
        }

        // Ends where it is supposed to, or the rest of this measures a path to
        // the wrong place very smoothly.
        Assert::AreEqual (DeskSceneModel::kDisk2cDoorInMm, py[kSamples], 1e-3f);
        Assert::AreEqual (DeskSceneModel::kDisk2cDoorUpMm, pz[kSamples], 1e-3f);

        for (int i = 0; i + 2 <= kSamples; i++)
        {
            float  ay = py[i + 1] - py[i];
            float  az = pz[i + 1] - pz[i];
            float  by = py[i + 2] - py[i + 1];
            float  bz = pz[i + 2] - pz[i + 1];
            float  la = std::sqrt (ay * ay + az * az);
            float  lb = std::sqrt (by * by + bz * bz);

            if (la > 1e-6f && lb > 1e-6f)
            {
                float  dot = std::clamp ((ay * by + az * bz) / (la * lb), -1.0f, 1.0f);

                worstDeg = (std::max) (worstDeg, std::acos (dot) * 180.0f / 3.14159265f);
            }
        }

        Assert::IsTrue (worstDeg < kMaxTurnDeg,
                        L"the door's path turns a corner instead of an arc");
    }

    // The far end has to FIT: the notch is 35.7 mm deep, and a door that swings
    // deeper than that would pass through the back of its own pocket.
    TEST_METHOD (Door_Fully_Open_Stays_Within_The_Notch_Depth)
    {
        std::vector<Dxui3DRenderer::Vertex>   base (1);
        std::vector<Dxui3DRenderer::Vertex>   open;

        base[0].y = -1.0f;
        base[0].z = 78.75f;     // the door's top edge, closed

        DeskSceneModel::RotateDoorVerts (base,
                                         DeskSceneModel::kDiskIiDoorPoleY,
                                         DeskSceneModel::kDiskIiDoorPoleZ,
                                         DeskSceneModel::kDiskIiDoorOpenRad,
                                         open);

        Assert::IsTrue (open[0].y < 35.72f, L"the door swings past the notch's floor");
    }

    TEST_METHOD (Rotating_The_Door_Keeps_The_Hinge_And_Swings_The_Bottom_Out)
    {
        DeskSceneModel                        model;
        std::vector<Dxui3DRenderer::Vertex>   open;
        float                                 pivotY = 0.0f;
        float                                 pivotZ = 0.0f;



        AssertSucceeded (LoadFromText (model, DeskDeviceKind::DiskII, DriveObj(), Mtl()));
        model.DoorPivot (pivotY, pivotZ);

        DeskSceneModel::RotateDoorVerts (model.DoorVerts(), pivotY, pivotZ,
                                         1.5707963f, open);
        Assert::AreEqual (model.DoorVerts().size(), open.size());

        for (size_t i = 0; i < open.size(); i++)
        {
            const Dxui3DRenderer::Vertex &  before = model.DoorVerts()[i];
            const Dxui3DRenderer::Vertex &  after  = open[i];
            float                           dy     = before.y - pivotY;
            float                           dz     = before.z - pivotZ;

            // Rigid about the hinge: at 90 degrees, depth below the hinge
            // becomes travel toward the viewer (-Y), and proudness becomes
            // height. X and the baked tint never move.
            Assert::AreEqual (before.x,     after.x, 1e-4f);
            Assert::AreEqual (pivotY + dz,  after.y, 1e-3f);
            Assert::AreEqual (pivotZ - dy,  after.z, 1e-3f);
            Assert::AreEqual (before.r,     after.r, 1e-6f);
        }
    }

    //
    //  THE PADLOCK IS NOT ON THE DRIVE ANY MORE. It used to be stamped in the
    //  faceplate's top-right corner, and this test held it to the same
    //  quarter-inch margin every other mark there obeys.
    //
    //  What replaced that test is the opposite assertion, because the reason
    //  the badge moved is worth pinning down: write protection is a fact about
    //  the MOUNTED IMAGE, not about the hardware. Stamping it on the case put
    //  it on a drive that never wore one, and left it unchanged while the
    //  thing it describes was swapped out underneath. It now hangs beside the
    //  disk's name, in both the 2D widget's label and the 3D scene's name
    //  strip, where changing disks changes it.
    //
    //  BuildPadlockStamp itself is still here and still correct -- a model
    //  that asks for a badge gets one, with its region box. Nothing asks.
    //
    TEST_METHOD (Neither_Drive_Stamps_A_Padlock_On_Its_Case)
    {
        const DeskDeviceKind  kinds[] = { DeskDeviceKind::DiskII, DeskDeviceKind::Disk2c };

        for (DeskDeviceKind kind : kinds)
        {
            DeskSceneModel   model;

            AssertSucceeded (LoadFromText (model, kind, DriveObj(), Mtl()));
            Assert::IsTrue (model.PadlockVerts().empty());

            for (const DeskRegionBox & box : model.RegionBoxes())
            {
                Assert::IsFalse (box.region == DriveWidgetRegion::Padlock);
            }
        }
    }

    //
    //  Shading moved to the pixel shader, so what the model owes the renderer
    //  is the FACE NORMAL, not a pre-multiplied Lambert ramp. This replaces a
    //  test that asserted the tints varied across the body -- true only while
    //  the shade was baked into them, and the very thing that had to stop.
    //
    TEST_METHOD (Opaque_Verts_Carry_Face_Normals)
    {
        DeskSceneModel   model;
        bool             sawTwoNormals = false;
        float            firstN[3]     = {};
        bool             haveFirst     = false;



        AssertSucceeded (LoadFromText (model, DeskDeviceKind::DiskII, DriveObj(), Mtl()));
        Assert::IsFalse (model.OpaqueVerts().empty());

        const std::vector<Dxui3DRenderer::Vertex> & verts = model.OpaqueVerts();

        // Emitted as a triangle list, so the three vertices of each face must
        // agree: flat shading is the contract, and a mismatch here would show
        // up as a gradient across a face that should be uniform.
        Assert::AreEqual (size_t (0), verts.size() % 3,
            L"opaque verts must be whole triangles");

        for (size_t i = 0; i < verts.size(); i += 3)
        {
            const Dxui3DRenderer::Vertex  & v   = verts[i];
            float                           len = std::sqrt (v.nx * v.nx + v.ny * v.ny + v.nz * v.nz);

            Assert::AreEqual (1.0f, v.a);

            // A degenerate triangle legitimately leaves the normal zero,
            // which the shader reads as unlit. Anything else must be unit.
            if (len > 1e-4f)
            {
                Assert::AreEqual (1.0f, len, 1e-3f, L"face normals must be unit length");

                for (size_t k = 1; k < 3; k++)
                {
                    Assert::AreEqual (v.nx, verts[i + k].nx, 1e-6f);
                    Assert::AreEqual (v.ny, verts[i + k].ny, 1e-6f);
                    Assert::AreEqual (v.nz, verts[i + k].nz, 1e-6f);
                }

                if (!haveFirst)
                {
                    firstN[0] = v.nx;  firstN[1] = v.ny;  firstN[2] = v.nz;
                    haveFirst = true;
                }
                else if (std::abs (v.nx - firstN[0]) > 1e-3f ||
                         std::abs (v.ny - firstN[1]) > 1e-3f ||
                         std::abs (v.nz - firstN[2]) > 1e-3f)
                {
                    sawTwoNormals = true;
                }
            }
        }

        Assert::IsTrue (haveFirst,     L"a loaded body must carry normals at all");
        Assert::IsTrue (sawTwoNormals, L"a box has faces pointing different ways");
    }

};
