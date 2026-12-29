#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/WarpRenderHarness.h"
#include "Ui/DiskInspector/PlatterRenderer.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDeviceLossTests
//
//  What a driver update does to the drawing code: its device is gone and another
//  one takes its place. Each drawing test draws a picture on one software
//  device, moves to a second, and draws the same picture again. Anything
//  cached from the first device fails to draw on the second.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiDeviceLossTests)
{
public:

    static constexpr int       kSize  = 128;
    static constexpr uint32_t  kInk   = 0xFFFFFFFF;
    static constexpr uint32_t  kColor = 0xFF20A0E0;



    struct Target
    {
        WarpRenderHarness               harness { D3D11_CREATE_DEVICE_BGRA_SUPPORT };
        ComPtr<ID3D11Texture2D>         texture;
        ComPtr<ID3D11RenderTargetView>  rtv;
        std::vector<uint32_t>           pixels;
    };



    static void MakeTarget (Target & target)
    {
        const float  clear[4] = { 0.0f, 0.0f, 0.0f, 1.0f };



        Assert::IsTrue (target.harness.IsAvailable(), L"no WARP device with BGRA support");
        AssertSucceeded (target.harness.MakeTarget (kSize, kSize, target.texture, target.rtv));
        target.harness.GetContext()->ClearRenderTargetView (target.rtv.Get(), clear);
    }



    //  Text, a vector icon, an SVG icon, both kinds of picture, and text drawn
    //  into a texture: one of everything the text renderer caches.
    static void DrawText (DxuiTextRenderer & text, Target & target)
    {
        static constexpr DxuiVectorIconLayer  s_kLayer = { 1 };
        static constexpr DxuiVectorIcon       s_kIcon  = { L"M2 2H18V18H2Z", 20.0f, &s_kLayer, 1 };
        static const std::string              s_svg    = "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 16 16\"><path fill=\"#ff8000\" d=\"M0 0h16v16H0z\"/></svg>";

        std::vector<uint32_t>       picture (16 * 16, kColor);
        ComPtr<IDXGISurface>        surface;
        ID3D11ShaderResourceView  * srv     = nullptr;
        ComPtr<ID3D11Device>        srvDevice;



        AssertSucceeded (target.texture.As (&surface));
        AssertSucceeded (text.BindBackBuffer (surface.Get(), USER_DEFAULT_SCREEN_DPI, USER_DEFAULT_SCREEN_DPI));

        AssertSucceeded (text.BeginDraw());
        AssertSucceeded (text.DrawString      (L"Casso", 4.0f, 4.0f, 100.0f, 30.0f, kInk, 20.0f, L"Segoe UI"));
        AssertSucceeded (text.FillVectorIcon  (s_kIcon, 4.0f, 40.0f, 24.0f, kInk, kColor));
        AssertSucceeded (text.DrawSvgIcon     (s_svg, 40.0f, 40.0f, 16.0f));
        AssertSucceeded (text.DrawFramebuffer (picture.data(), 16, 16, 64.0f, 40.0f, 16.0f, 16.0f, true));
        AssertSucceeded (text.DrawIconBitmap  (picture.data(), 16, 16, 90.0f, 40.0f, 16.0f, 16.0f));
        AssertSucceeded (text.EndDraw());

        AssertSucceeded (text.BeginDrawToTexture (32, 32));
        AssertSucceeded (text.EndDrawToTexture   (&srv));

        srv->GetDevice (&srvDevice);
        Assert::IsTrue (srvDevice.Get() == target.harness.GetDevice(), L"the texture is from another device");

        AssertSucceeded (target.harness.ReadBack (target.texture.Get(), target.pixels));
    }



    static int CountDrawn (const std::vector<uint32_t> & pixels)
    {
        return static_cast<int> (std::ranges::count_if (pixels, [] (uint32_t pixel) { return (pixel & 0x00FFFFFF) != 0; }));
    }



    TEST_METHOD (LostDeviceCodesAreTheOnesThatNeedANewDevice)
    {
        Assert::IsTrue (EhmIsDeviceLost (DXGI_ERROR_DEVICE_REMOVED));
        Assert::IsTrue (EhmIsDeviceLost (DXGI_ERROR_DEVICE_HUNG));
        Assert::IsTrue (EhmIsDeviceLost (DXGI_ERROR_DEVICE_RESET));
        Assert::IsTrue (EhmIsDeviceLost (DXGI_ERROR_DRIVER_INTERNAL_ERROR));
        Assert::IsTrue (EhmIsDeviceLost (D2DERR_RECREATE_TARGET));

        Assert::IsFalse (EhmIsDeviceLost (S_OK));
        Assert::IsFalse (EhmIsDeviceLost (E_FAIL));
        Assert::IsFalse (EhmIsDeviceLost (E_INVALIDARG));
        Assert::IsFalse (EhmIsDeviceLost (DXGI_ERROR_INVALID_CALL));
        Assert::IsFalse (EhmIsDeviceLost (DXGI_STATUS_OCCLUDED));
    }



    static HRESULT PresentOnALostDevice (HRESULT hrPresent)
    {
        HRESULT  hr = S_OK;



        hr = hrPresent;
        CHRA (hr);

    Error:
        return hr;
    }



    //  The test run fails a test that asserts, so a return is the proof.
    TEST_METHOD (ALostDeviceFailsWithoutAnAssert)
    {
        Assert::AreEqual (DXGI_ERROR_DEVICE_REMOVED, PresentOnALostDevice (DXGI_ERROR_DEVICE_REMOVED));

        {
            UnitTestHelpers::ExpectedEhmAssert  expect;

            Assert::AreEqual (E_FAIL, PresentOnALostDevice (E_FAIL));
        }
    }



    TEST_METHOD (AWatchThatNeverStartedIgnoresTheMessage)
    {
        DxuiDeviceWatch  watch;



        Assert::IsFalse (watch.IsRemovedMessage (DxuiDeviceWatch::GetMessageId(), 0));
        Assert::IsFalse (watch.IsRemovedMessage (DxuiDeviceWatch::GetMessageId(), 1));
        Assert::IsFalse (watch.IsRemovedMessage (WM_PAINT, 0));
    }



    TEST_METHOD (TheTextRendererDrawsTheSameOnANewDevice)
    {
        Target            first;
        Target            second;
        DxuiTextRenderer  text;



        DxuiResetUiThreadIdForTest();
        MakeTarget (first);
        MakeTarget (second);

        AssertSucceeded (text.Initialize (first.harness.GetDevice()));
        DrawText (text, first);
        Assert::IsTrue (CountDrawn (first.pixels) > 0);

        AssertSucceeded (text.OnDeviceLost());
        AssertSucceeded (text.OnDeviceRestored (second.harness.GetDevice()));
        DrawText (text, second);

        Assert::IsTrue (first.pixels == second.pixels, L"the picture changed with the device");
    }



    TEST_METHOD (AnEarlierMeshIsUploadedAgainOnANewDevice)
    {
        Target                                 first;
        Target                                 second;
        Dxui3DRenderer                         renderer;
        Dxui3DRenderer::StaticMesh             mesh;
        ComPtr<ID3D11Device>                   device;
        std::array<Dxui3DRenderer::Vertex, 3>  verts    = {};
        D3D11_VIEWPORT                         viewport = { 0.0f, 0.0f, kSize, kSize, 0.0f, 1.0f };
        const float                            mvp[16]  = { 1, 0, 0, 0,  0, 1, 0, 0,  0, 0, 1, 0,  0, 0, 0, 1 };



        MakeTarget (first);
        MakeTarget (second);

        AssertSucceeded (renderer.Initialize (first.harness.GetDevice(), first.harness.GetContext()));
        AssertSucceeded (renderer.DrawStatic (mesh, verts.data(), verts.size(), 1, mvp, false, viewport, false, false));
        mesh.buffer->GetDevice (&device);
        Assert::IsTrue (device.Get() == first.harness.GetDevice());

        renderer.Shutdown();
        AssertSucceeded (renderer.Initialize (second.harness.GetDevice(), second.harness.GetContext()));
        AssertSucceeded (renderer.DrawStatic (mesh, verts.data(), verts.size(), 1, mvp, false, viewport, false, false));
        mesh.buffer->GetDevice (device.ReleaseAndGetAddressOf());
        Assert::IsTrue (device.Get() == second.harness.GetDevice(), L"the mesh is on the first device");
    }



    static void DrawPlatter (PlatterRenderer & renderer, Target & target)
    {
        DxuiPainter       painter;
        PlatterPlacement  view;
        RECT              rect  = { 0, 0, kSize, kSize };
        HRESULT           drawn = E_FAIL;



        view.centerXPx     = kSize / 2.0f;
        view.centerYPx     = kSize / 2.0f;
        view.outerRadiusPx = kSize / 2.0f - 4.0f;

        AssertSucceeded (painter.Initialize (target.harness.GetDevice(), target.harness.GetContext()));
        AssertSucceeded (painter.Begin (kSize, kSize, target.rtv.Get()));
        painter.DrawCustom (rect, [&] (const DxuiCustomDrawArgs & args)
        {
            if (!renderer.IsReadyFor (args.device))
            {
                AssertSucceeded (renderer.Initialize (args.device));
            }

            drawn = renderer.Render (args, view);
        });
        AssertSucceeded (painter.End (target.rtv.Get()));
        AssertSucceeded (drawn);
        AssertSucceeded (target.harness.ReadBack (target.texture.Get(), target.pixels));
    }



    TEST_METHOD (ThePlatterDrawsTheSameOnANewDevice)
    {
        Target                                    first;
        Target                                    second;
        PlatterRenderer                           renderer;
        vector<Byte>                              cells (4096, PlatterCells::Encode (PlatterKind::DataField));
        std::shared_ptr<PlatterRenderer::Levels>  levels = std::make_shared<PlatterRenderer::Levels>();



        DxuiResetUiThreadIdForTest();
        MakeTarget (first);
        MakeTarget (second);
        PlatterCells::BuildLevels (cells, *levels);

        for (int ring = 0; ring < PlatterRenderer::kRingCount; ring++)
        {
            renderer.SetRing (ring, PlatterRingState::Data, levels);
        }

        DrawPlatter (renderer, first);
        Assert::IsTrue (renderer.IsReadyFor (first.harness.GetDevice()));
        Assert::IsFalse (renderer.IsReadyFor (second.harness.GetDevice()));
        Assert::IsTrue (CountDrawn (first.pixels) > 0);

        DrawPlatter (renderer, second);
        Assert::IsTrue (first.pixels == second.pixels, L"the disk changed with the device");
    }
};
