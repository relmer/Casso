#include "Pch.h"

#include "EhmTestHelper.h"
#include "Ui/DiskInspector/PlatterRenderer.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterZoomTimingTests
//
//  The disk inspector's platter drawn on this machine's GPU and timed by GPU
//  timestamps, for SC-004. A time on a GPU is a fact about one PC, so the
//  test's OnDemand_ prefix excludes it from every run whose filter doesn't
//  contain OnDemand. It fails on a machine with no hardware device.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PlatterZoomTimingTests)
{
public:

    static constexpr uint32_t  kCells = 51200;



    //  Every cell sync, except the first quarter of the turn, which is data.
    static std::shared_ptr<const PlatterRenderer::Levels> MakeQuarterData()
    {
        std::vector<Byte>                         cells (kCells, PlatterCells::Encode (PlatterKind::Sync));
        std::shared_ptr<PlatterRenderer::Levels>  levels = std::make_shared<PlatterRenderer::Levels>();



        std::fill (cells.begin(), cells.begin() + kCells / 4, PlatterCells::Encode (PlatterKind::DataField));
        PlatterCells::BuildLevels (cells, *levels);

        return levels;
    }


    //  Whether the device is on Microsoft's adapter, the Basic Render Driver
    //  or WARP, by its vendor id.
    static bool  IsSoftwareAdapter (ID3D11Device * device)
    {
        static constexpr UINT  kMicrosoftVendor = 0x1414;

        ComPtr<IDXGIDevice>   dxgi;
        ComPtr<IDXGIAdapter>  adapter;
        DXGI_ADAPTER_DESC     desc   = {};
        HRESULT               hr     = device->QueryInterface (IID_PPV_ARGS (&dxgi));



        if (SUCCEEDED (hr))
        {
            hr = dxgi->GetAdapter (&adapter);
        }

        if (SUCCEEDED (hr))
        {
            hr = adapter->GetDesc (&desc);
        }

        return SUCCEEDED (hr) && desc.VendorId == kMicrosoftVendor;
    }


    //  SC-004 on this machine's GPU: 160 rings of 51,200 cells each, none
    //  shared, drawn at 1400 pixels across from fit to 600x about a point on
    //  track 0 and back, timed by GPU timestamps.
    TEST_METHOD (OnDemand_ZoomFromFitTo600xStaysWithinAFrame)
    {
        static constexpr int    kTarget    = 1400;
        static constexpr int    kSteps     = 120;
        static constexpr double kMaxZoom   = 600.0;
        static constexpr double kRefreshMs = 1000.0 / 60.0;

        ComPtr<ID3D11Device>            device;
        ComPtr<ID3D11DeviceContext>     context;
        ComPtr<ID3D11Texture2D>         texture;
        ComPtr<ID3D11RenderTargetView>  rtv;
        ComPtr<ID3D11Query>             disjoint;
        PlatterRenderer                 renderer;
        PlatterPlacement                view;
        D3D11_TEXTURE2D_DESC            desc     = {};
        D3D11_QUERY_DESC                query    = {};
        DxuiCustomDrawArgs              args;
        std::vector<double>             times;
        int                             step     = 0;
        int                             ring     = 0;
        HRESULT                         created  = E_FAIL;



        created = D3D11CreateDevice (nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context);

        //  Microsoft's software adapter, which a CI runner has, draws on the
        //  CPU, and its frame times measure nothing about a GPU.
        AssertSucceeded (created);
        Assert::IsFalse (IsSoftwareAdapter (device.Get()), L"This machine has no hardware device, so SC-004 can't be measured");

        desc.Width            = kTarget;
        desc.Height           = kTarget;
        desc.MipLevels        = 1;
        desc.ArraySize        = 1;
        desc.Format           = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BindFlags        = D3D11_BIND_RENDER_TARGET;

        AssertSucceeded (device->CreateTexture2D (&desc, nullptr, &texture));
        AssertSucceeded (device->CreateRenderTargetView (texture.Get(), nullptr, &rtv));
        AssertSucceeded (renderer.Initialize (device.Get()));

        for (ring = 0; ring < PlatterRenderer::kRingCount; ring++)
        {
            renderer.SetRing (ring, PlatterRingState::Data, MakeQuarterData());
        }

        args.device         = device.Get();
        args.context        = context.Get();
        args.target         = rtv.Get();
        args.targetWidthPx  = kTarget;
        args.targetHeightPx = kTarget;
        args.rectPx         = { 0, 0, kTarget, kTarget };
        args.clipPx         = args.rectPx;

        query.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
        AssertSucceeded (device->CreateQuery (&query, &disjoint));

        for (step = 0; step <= 2 * kSteps; step++)
        {
            ComPtr<ID3D11Query>                  begin;
            ComPtr<ID3D11Query>                  end;
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT  freq    = {};
            UINT64                               t0      = 0;
            UINT64                               t1      = 0;
            int                                  k       = step <= kSteps ? step : 2 * kSteps - step;
            double                               zoom    = std::pow (kMaxZoom, static_cast<double> (k) / kSteps);
            float                                fit     = kTarget / 2.0f;

            query.Query = D3D11_QUERY_TIMESTAMP;
            AssertSucceeded (device->CreateQuery (&query, &begin));
            AssertSucceeded (device->CreateQuery (&query, &end));

            //  Zoom about the point on track 0 at 12 o'clock.
            view.outerRadiusPx = static_cast<float> (fit * zoom);
            view.centerXPx     = fit;
            view.centerYPx     = static_cast<float> (fit - fit * 0.98 + fit * 0.98 * zoom);

            context->Begin (disjoint.Get());
            context->End   (begin.Get());
            AssertSucceeded (renderer.Render (args, view));
            context->End   (end.Get());
            context->End   (disjoint.Get());

            while (context->GetData (disjoint.Get(), &freq, sizeof (freq), 0) == S_FALSE) {}
            while (context->GetData (begin.Get(), &t0, sizeof (t0), 0) == S_FALSE) {}
            while (context->GetData (end.Get(), &t1, sizeof (t1), 0) == S_FALSE) {}

            if (!freq.Disjoint && step > 0)
            {
                times.push_back (1000.0 * static_cast<double> (t1 - t0) / static_cast<double> (freq.Frequency));
            }
        }

        std::sort (times.begin(), times.end());
        Logger::WriteMessage (std::format (L"platter GPU ms: median {:.3f}, max {:.3f} over {} frames", times[times.size() / 2], times.back(), times.size()).c_str());

        Assert::IsTrue (times[times.size() / 2] <= kRefreshMs);
        Assert::IsTrue (times.back() <= 33.0);
    }
};
