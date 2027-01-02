#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/WarpRenderHarness.h"
#include "Render/SceneCamera.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiOcclusionTests
//
//  The ambient occlusion of a scene in part of a larger target. The back buffer
//  of a resized window is larger than the window, and the shading inside the
//  viewport must not depend on that.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiOcclusionTests)
{
public:

    static constexpr int  kWidth        = 300;
    static constexpr int  kHeight       = 200;
    static constexpr int  kLargeWidth   = 390;
    static constexpr int  kLargeHeight  = 260;
    static constexpr int  kMaxDifferent = 2;      // per color channel



    //  Two triangles with one normal, for the corners in order around it.
    static void AddQuad (vector<Dxui3DRenderer::Vertex> & verts, const float (& corners)[4][3], const float (& normal)[3])
    {
        static constexpr int  s_kOrder[6] = { 0, 1, 2, 0, 2, 3 };



        for (int i : s_kOrder)
        {
            Dxui3DRenderer::Vertex  vert = {};



            vert.x  = corners[i][0];
            vert.y  = corners[i][1];
            vert.z  = corners[i][2];
            vert.r  = 0.8f;
            vert.g  = 0.8f;
            vert.b  = 0.8f;
            vert.a  = 1.0f;
            vert.nx = normal[0];
            vert.ny = normal[1];
            vert.nz = normal[2];

            verts.push_back (vert);
        }
    }



    //  A floor and the wall behind it. The occlusion is in the corner between
    //  them.
    static vector<Dxui3DRenderer::Vertex> MakeCorner()
    {
        vector<Dxui3DRenderer::Vertex>  verts;



        AddQuad (verts, { { -90, -60, 0 }, { 90, -60, 0 }, { 90, 5, 0 }, { -90, 5, 0 } },  { 0, 0, 1 });
        AddQuad (verts, { { -90, 5, 0 },   { 90, 5, 0 },   { 90, 5, 40 }, { -90, 5, 40 } }, { 0, -1, 0 });

        return verts;
    }



    //  Renders the corner in a viewport at the origin given, in a target of the
    //  size given, and returns the pixels of the viewport.
    static void Render (WarpRenderHarness & harness, int targetW, int targetH, int left, int top, bool withOcclusion, vector<uint32_t> & outPixels)
    {
        static constexpr float  s_kEye[3]   = { 0.0f, -80.0f, 60.0f };
        static constexpr float  s_kAt[3]    = { 0.0f, 0.0f, 5.0f };
        static constexpr float  s_kClear[4] = { 0.0f, 0.0f, 0.0f, 1.0f };



        ComPtr<ID3D11Texture2D>         texture;
        ComPtr<ID3D11RenderTargetView>  rtv;
        ID3D11RenderTargetView        * rawRtv      = nullptr;
        Dxui3DRenderer                  renderer;
        Dxui3DRenderer::Lighting        light;
        vector<Dxui3DRenderer::Vertex>  verts       = MakeCorner();
        vector<uint32_t>                all;
        D3D11_VIEWPORT                  viewport    = { (float) left, (float) top, (float) kWidth, (float) kHeight, 0.0f, 1.0f };
        float                           view[16]    = {};
        float                           proj[16]    = {};
        float                           invProj[16] = {};
        float                           mvp[16]     = {};



        SceneCamera::LookAtRH         (s_kEye, s_kAt, view);
        SceneCamera::PerspectiveFovRH (0.8f, (float) kWidth / kHeight, 10.0f, 500.0f, proj);
        SceneCamera::Mul44            (view, proj, mvp);
        Assert::IsTrue (SceneCamera::Inverse44 (proj, invProj));

        std::copy (std::begin (s_kEye), std::end (s_kEye), light.eye);
        light.light0[1] = -80.0f;
        light.light0[2] = 100.0f;
        light.light1[1] = -80.0f;
        light.light1[2] = 100.0f;
        light.refDist   = 120.0f;

        AssertSucceeded (harness.MakeTarget (targetW, targetH, texture, rtv));
        AssertSucceeded (renderer.Initialize (harness.GetDevice(), harness.GetContext()));
        renderer.SetLighting (light);

        rawRtv = rtv.Get();
        harness.GetContext()->OMSetRenderTargets (1, &rawRtv, nullptr);
        harness.GetContext()->ClearRenderTargetView (rawRtv, s_kClear);

        AssertSucceeded (renderer.BeginOcclusionPass (targetW, targetH));
        AssertSucceeded (renderer.DrawTriangles (verts.data(), verts.size(), mvp, false, viewport, true));
        AssertSucceeded (renderer.EndOcclusionPass (viewport, proj, invProj));

        renderer.SetOcclusionEnabled (withOcclusion);

        AssertSucceeded (renderer.BeginDepthPass());
        AssertSucceeded (renderer.DrawTriangles (verts.data(), verts.size(), mvp, false, viewport, true));
        AssertSucceeded (harness.ReadBack (texture.Get(), all));

        outPixels.clear();

        for (int y = 0; y < kHeight; y++)
        {
            auto  row = all.begin() + (ptrdiff_t) (top + y) * targetW + left;



            outPixels.insert (outPixels.end(), row, row + kWidth);
        }
    }



    //  The number of pixels with a color channel that differs by more than
    //  kMaxDifferent.
    static int CountDifferent (const vector<uint32_t> & a, const vector<uint32_t> & b)
    {
        int  count = 0;



        Assert::AreEqual (a.size(), b.size());

        for (size_t i = 0; i < a.size(); i++)
        {
            bool  isDifferent = false;



            for (int shift = 0; shift <= 16; shift += 8)
            {
                int  delta = (int) ((a[i] >> shift) & 0xFF) - (int) ((b[i] >> shift) & 0xFF);



                isDifferent = isDifferent || std::abs (delta) > kMaxDifferent;
            }

            count += isDifferent ? 1 : 0;
        }

        return count;
    }



    TEST_METHOD (OcclusionDarkensACorner)
    {
        WarpRenderHarness  harness;
        vector<uint32_t>   with;
        vector<uint32_t>   without;



        if (!harness.IsAvailable())
        {
            Logger::WriteMessage (L"No WARP device; skipped");
            return;
        }

        Render (harness, kWidth, kHeight, 0, 0, true,  with);
        Render (harness, kWidth, kHeight, 0, 0, false, without);

        Assert::IsTrue (CountDifferent (with, without) > kWidth, L"the corner is darker with occlusion");
    }



    TEST_METHOD (OcclusionIsTheSameInALargerTarget)
    {
        WarpRenderHarness  harness;
        vector<uint32_t>   exact;
        vector<uint32_t>   larger;



        if (!harness.IsAvailable())
        {
            Logger::WriteMessage (L"No WARP device; skipped");
            return;
        }

        Render (harness, kWidth,      kHeight,      0, 0, true, exact);
        Render (harness, kLargeWidth, kLargeHeight, 0, 0, true, larger);

        Assert::AreEqual (0, CountDifferent (exact, larger));
    }



    TEST_METHOD (OcclusionIsTheSameInAViewportAwayFromTheOrigin)
    {
        WarpRenderHarness  harness;
        vector<uint32_t>   exact;
        vector<uint32_t>   moved;



        if (!harness.IsAvailable())
        {
            Logger::WriteMessage (L"No WARP device; skipped");
            return;
        }

        Render (harness, kWidth,      kHeight,      0,  0,  true, exact);
        Render (harness, kLargeWidth, kLargeHeight, 57, 34, true, moved);

        Assert::AreEqual (0, CountDifferent (exact, moved));
    }
};
