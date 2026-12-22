#include "Pch.h"
#include "../EhmTestHelper.h"

#include "Core/TextEncoding.h"
#include "Devices/Printer/MeshBlob.h"
#include "Devices/Printer/MeshNormals.h"
#include "Devices/Printer/ObjMeshParser.h"
#include "Ui/PrinterSceneModel.h"
#include "Ui/Scene/DeskSceneModel.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterSceneModelTests
//
//  Load over a synthetic printer built from boxes in memory: the split of
//  parts by material name, the markers measured and dropped, the platen's
//  axis and radius, the lamps' roles, and the failure of a model missing any
//  part the scene is placed against.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PrinterSceneModelTests)
{
public:

    // Every part of the synthetic printer: its material and its box.
    struct Part
    {
        const char *  name;
        float         lo[3];
        float         hi[3];
    };

    // Markers sit high above the printer so a vertex from one is easy to spot.
    static constexpr float  kMarkerZ = 500.0f;

    static constexpr Part  kParts[] =
    {
        { "case_body",      { -200.0f,   0.0f,   0.0f }, { 200.0f, 300.0f,  58.0f } },
        { "platen",         { -150.0f, 181.0f,  67.5f }, { 150.0f, 221.0f, 107.5f } },
        { "cover",          { -170.0f, 171.0f,  74.0f }, { 170.0f, 213.0f, 125.0f } },
        { "paper_bail_roller0", { -10.0f, 186.0f, 105.0f }, { 10.0f, 196.0f, 114.0f } },
        { "head_body",      {  -13.0f, 155.0f,  70.0f }, {  13.0f, 177.0f, 101.0f } },
        { "ribbon_yellow",  {  -30.0f, 179.8f,  90.0f }, {  30.0f, 180.2f,  93.0f } },
        { "lamp_power",     {  170.0f, 111.0f,  57.5f }, { 175.0f, 113.0f,  58.8f } },
        { "lamp_select",    {  170.0f,  98.0f,  57.5f }, { 175.0f, 100.0f,  58.8f } },
        { "lamp_error",     {  163.0f, 111.0f,  57.5f }, { 168.0f, 113.0f,  58.8f } },
        { "lamp_quality_0", {  163.0f,  85.0f,  57.5f }, { 168.0f,  87.0f,  58.8f } },
        { "lamp_quality_1", {  170.0f,  85.0f,  57.5f }, { 175.0f,  87.0f,  58.8f } },
        { "paper_anchor",   { -120.0f, 180.0f, kMarkerZ }, { 120.0f, 182.0f, kMarkerZ + 2.0f } },
        { "head_anchor",    { -100.0f, 179.0f, kMarkerZ }, { 100.0f, 181.0f, kMarkerZ + 4.0f } },
        { "front_anchor",   {   -0.5f,   1.5f, kMarkerZ }, {   0.5f,   2.5f, kMarkerZ + 1.0f } },
        { "brand_anchor",   { -180.0f,   1.5f, kMarkerZ }, { -178.0f,  2.5f, kMarkerZ + 1.0f } },
        { "ground_anchor",  { -190.0f,  10.0f, kMarkerZ }, { 190.0f, 250.0f, kMarkerZ + 0.5f } },
    };

    static constexpr size_t  kVertsPerBox = 36;

    // Emits one axis-aligned box (8 vertices, 6 quad faces) under `mtl`.
    static void AppendBox (std::string & obj, int & vertexBase, const Part & part)
    {
        char   line[128] = {};
        int    b         = vertexBase;

        for (int i = 0; i < 8; i++)
        {
            sprintf_s (line, "v %g %g %g\n",
                       ((i >> 0) & 1) ? part.hi[0] : part.lo[0],
                       ((i >> 1) & 1) ? part.hi[1] : part.lo[1],
                       ((i >> 2) & 1) ? part.hi[2] : part.lo[2]);
            obj += line;
        }

        sprintf_s (line, "usemtl %s\n", part.name);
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

    // The synthetic printer, without the part `omit` if one is given, and
    // optionally coloring the case with the pebbled finish marker.
    static HRESULT Load (PrinterSceneModel & model, const char * omit = nullptr, bool pebbledCase = false)
    {
        HRESULT                            hr        = S_OK;
        std::string                        obj;
        std::string                        mtl;
        int                                base      = 0;
        char                               line[128] = {};
        std::vector<ObjTriangle>           triangles;
        std::vector<std::string>           names;
        std::vector<uint8_t>               blob;
        std::vector<std::array<float, 3>>  normals;



        for (const Part & part : kParts)
        {
            bool  isCase = strcmp (part.name, "case_body") == 0;

            if (omit != nullptr && strcmp (part.name, omit) == 0)
            {
                continue;
            }

            AppendBox (obj, base, part);

            if (isCase && pebbledCase)
            {
                sprintf_s (line, "newmtl %s\nKd %g %g %g\n", part.name,
                           DeskSceneModel::kPlatePebbledKd[0],
                           DeskSceneModel::kPlatePebbledKd[1],
                           DeskSceneModel::kPlatePebbledKd[2]);
            }
            else
            {
                sprintf_s (line, "newmtl %s\nKd 0.8 0.8 0.75\n", part.name);
            }

            mtl += line;
        }

        hr = ObjMeshParser::Parse (obj, mtl, triangles, names);
        CHR (hr);

        MeshNormals::Compute (triangles, MeshNormals::kDefaultSmoothingDeg, normals);

        hr = MeshBlob::Write (triangles, names, normals, blob);
        CHR (hr);

        hr = model.Load (blob);

    Error:
        return hr;
    }

    TEST_METHOD (Parts_Split_By_Name)
    {
        PrinterSceneModel  model;
        HRESULT            hr = Load (model);



        Assert::AreEqual (S_OK, hr);

        // The case, the platen, and the bail roller are the body; the cover
        // is clear; the head and the ribbon move with the head; the five
        // lamps are the lamps.
        Assert::AreEqual (3 * kVertsPerBox,                       model.GetOpaqueVerts().size());
        Assert::AreEqual (kVertsPerBox,                           model.GetClearVerts().size());
        Assert::AreEqual (2 * kVertsPerBox,                       model.GetHeadVerts().size());
        Assert::AreEqual (PrinterSceneModel::kLampCount * kVertsPerBox, model.GetLampVerts().size());
    }

    TEST_METHOD (Opaque_Verts_Carry_Normals)
    {
        PrinterSceneModel  model;
        HRESULT            hr = Load (model);



        Assert::AreEqual (S_OK, hr);

        for (const Dxui3DRenderer::Vertex & v : model.GetOpaqueVerts())
        {
            float  len = v.nx * v.nx + v.ny * v.ny + v.nz * v.nz;

            Assert::AreEqual (1.0f, len, 0.001f);
        }
    }

    TEST_METHOD (Markers_Are_Measured_And_Dropped)
    {
        PrinterSceneModel  model;
        HRESULT            hr = Load (model);



        Assert::AreEqual (S_OK, hr);

        for (const std::vector<Dxui3DRenderer::Vertex> * batch :
             { &model.GetOpaqueVerts(), &model.GetClearVerts(), &model.GetLampVerts(), &model.GetHeadVerts() })
        {
            for (const Dxui3DRenderer::Vertex & v : *batch)
            {
                Assert::IsTrue (v.z < kMarkerZ);
            }
        }

        Assert::AreEqual (-120.0f,         model.GetPaperLine().minX);
        Assert::AreEqual ( 120.0f,         model.GetPaperLine().maxX);
        Assert::AreEqual ( 181.0f,         model.GetPaperLine().y);
        Assert::AreEqual (kMarkerZ + 1.0f, model.GetPaperLine().z);

        Assert::AreEqual (-100.0f,         model.GetHeadLine().minX);
        Assert::AreEqual ( 100.0f,         model.GetHeadLine().maxX);
        Assert::AreEqual ( 180.0f,         model.GetHeadLine().y);
        Assert::AreEqual (kMarkerZ + 2.0f, model.GetHeadLine().z);

        Assert::AreEqual (   2.0f, model.GetFrontPlaneY());
        Assert::AreEqual (-179.0f, model.GetBrandAxisX());
    }

    TEST_METHOD (Platen_Axis_And_Radius_Come_From_Its_Box)
    {
        PrinterSceneModel  model;
        HRESULT            hr = Load (model);



        Assert::AreEqual (S_OK, hr);

        Assert::AreEqual ( 201.0f, model.GetPlaten().y);
        Assert::AreEqual (  87.5f, model.GetPlaten().z);
        Assert::AreEqual (  20.0f, model.GetPlaten().radius);
        Assert::AreEqual (-150.0f, model.GetPlaten().minX);
        Assert::AreEqual ( 150.0f, model.GetPlaten().maxX);
    }

    TEST_METHOD (Lamps_Have_Their_Roles_And_Ranges)
    {
        PrinterSceneModel  model;
        HRESULT            hr = Load (model);



        Assert::AreEqual (S_OK, hr);

        for (size_t i = 0; i < PrinterSceneModel::kLampCount; i++)
        {
            const PrinterLampAnchor  & lamp = model.GetLamps()[i];
            const Part               * part = nullptr;

            for (const Part & p : kParts)
            {
                if (strcmp (p.name, PrinterSceneModel::s_kpszLamps[i]) == 0)
                {
                    part = &p;
                }
            }

            Assert::IsNotNull (part);
            Assert::IsTrue    (lamp.role == (PrinterLampRole) i);
            Assert::AreEqual  ((part->lo[0] + part->hi[0]) * 0.5f, lamp.center[0]);
            Assert::AreEqual  ((part->lo[1] + part->hi[1]) * 0.5f, lamp.center[1]);
            Assert::AreEqual  (part->hi[2],                         lamp.topZ);
            Assert::AreEqual  ((part->hi[0] - part->lo[0]) * 0.5f, lamp.radiusX);
            Assert::AreEqual  ((part->hi[1] - part->lo[1]) * 0.5f, lamp.radiusY);
            Assert::AreEqual  (i * kVertsPerBox,                    lamp.firstVertex);
            Assert::AreEqual  (kVertsPerBox,                        lamp.vertexCount);

            // The range contains this lamp's vertices.
            for (size_t v = lamp.firstVertex; v < lamp.firstVertex + lamp.vertexCount; v++)
            {
                Assert::IsTrue (std::fabs (model.GetLampVerts()[v].x - lamp.center[0]) <= lamp.radiusX);
                Assert::IsTrue (std::fabs (model.GetLampVerts()[v].y - lamp.center[1]) <= lamp.radiusY);
            }
        }
    }

    TEST_METHOD (Pebbled_Finish_Marker_Takes_The_Finish)
    {
        PrinterSceneModel  model;
        HRESULT            hr     = Load (model, nullptr, true);
        size_t             pebbly = 0;



        Assert::AreEqual (S_OK, hr);

        for (const Dxui3DRenderer::Vertex & v : model.GetOpaqueVerts())
        {
            if (v.pebble == 1.0f)
            {
                Assert::AreEqual (DeskSceneModel::kPlateMatteRgb[0], v.r);
                pebbly++;
            }
        }

        Assert::AreEqual (kVertsPerBox, pebbly);
    }

    TEST_METHOD (Each_Missing_Required_Part_Fails_The_Load)
    {
        const char *  required[] =
        {
            "platen", "cover", "paper_anchor", "head_anchor",
            "lamp_power", "lamp_select", "lamp_error", "lamp_quality_0", "lamp_quality_1",
        };

        for (const char * omit : required)
        {
            PrinterSceneModel  model;
            HRESULT            hr = Load (model, omit);



            Assert::IsTrue (FAILED (hr), TextEncoding::NarrowToWide (omit).c_str());
            Assert::IsTrue (model.GetOpaqueVerts().empty());
            Assert::IsTrue (model.GetClearVerts().empty());
            Assert::IsTrue (model.GetLampVerts().empty());
        }
    }

    TEST_METHOD (Ground_Marker_Sets_The_Footprint)
    {
        PrinterSceneModel  model;
        HRESULT            hr     = Load (model);
        float              lo[2]  = {};
        float              hi[2]  = {};



        Assert::AreEqual (S_OK, hr);

        model.GetFootprintMin (lo);
        model.GetFootprintMax (hi);

        Assert::AreEqual (-190.0f, lo[0]);
        Assert::AreEqual ( 190.0f, hi[0]);
        Assert::AreEqual (  10.0f, lo[1]);
        Assert::AreEqual ( 250.0f, hi[1]);
    }

    TEST_METHOD (Footprint_Without_A_Ground_Marker_Comes_From_The_Body)
    {
        PrinterSceneModel  model;
        HRESULT            hr     = Load (model, "ground_anchor");
        float              lo[2]  = {};
        float              hi[2]  = {};



        Assert::AreEqual (S_OK, hr);

        model.GetFootprintMin (lo);
        model.GetFootprintMax (hi);

        Assert::AreEqual (-200.0f, lo[0]);
        Assert::AreEqual ( 200.0f, hi[0]);
    }

    TEST_METHOD (Missing_Head_Parts_Still_Load)
    {
        PrinterSceneModel  model;
        HRESULT            hr = Load (model, "head_body");



        Assert::AreEqual (S_OK, hr);
        Assert::AreEqual (kVertsPerBox, model.GetHeadVerts().size());
    }
};
