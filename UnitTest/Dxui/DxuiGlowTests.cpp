#include "Pch.h"

#include "MockDxuiPainter.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiGlowTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiGlowTests)
{
public:
    static constexpr float     kTolerance = 0.02f;
    static constexpr uint32_t  kLight     = 0xFF20C040u;


    static float  GetAlpha (uint32_t argb)
    {
        return (float) (argb >> 24) / 255.0f;
    }


    TEST_METHOD (GetFalloff_IsFullAtTheEdge_AndNoneAtTheSpread)
    {
        Assert::AreEqual (1.0f,  DxuiGlow::GetFalloff (0.0f,  10.0f));
        Assert::AreEqual (0.25f, DxuiGlow::GetFalloff (5.0f,  10.0f));
        Assert::AreEqual (0.0f,  DxuiGlow::GetFalloff (10.0f, 10.0f));
        Assert::AreEqual (0.0f,  DxuiGlow::GetFalloff (12.0f, 10.0f));
        Assert::AreEqual (0.0f,  DxuiGlow::GetFalloff (0.0f,  0.0f), L"no spread");
    }


    //  The opacity at a distance left of the area is what every rectangle
    //  that covers it adds up to.
    TEST_METHOD (DrawHalo_AddsUpToTheFalloff_AtEachDistance)
    {
        MockDxuiPainter  painter;



        DxuiGlow::DrawHalo (painter, 100.0f, 100.0f, 50.0f, 20.0f, 0.0f, 10.0f, kLight, 0.6f);

        for (float distance : { 0.0f, 2.0f, 5.0f, 9.0f })
        {
            float  opacity = 0.0f;



            for (const RecordedPaintCall & call : painter.Calls())
            {
                if (call.x <= 100.0f - distance)
                {
                    opacity += (1.0f - opacity) * GetAlpha (call.argb);
                }
            }

            Assert::AreEqual (0.6f * DxuiGlow::GetFalloff (distance, 10.0f), opacity, kTolerance);
        }
    }


    TEST_METHOD (DrawBeam_IsBrightestAtTheCenter_AndGoneAtTheSpread)
    {
        MockDxuiPainter  painter;



        DxuiGlow::DrawBeam (painter, 0.0f, 100.0f, 50.0f, 20.0f, 10.0f, kLight, 0.5f);

        const std::vector<RecordedPaintCall>  & calls = painter.Calls();

        Assert::AreEqual<size_t> (4, calls.size());
        Assert::AreEqual (90.0f, calls[0].y);
        Assert::AreEqual (0.0f,  GetAlpha (calls[0].argb));
        Assert::AreEqual (0.5f,  GetAlpha (calls[1].argbSecond), kTolerance);
        Assert::AreEqual (0.5f,  GetAlpha (calls[2].argb),       kTolerance);
        Assert::AreEqual (120.0f, calls[3].y);
        Assert::AreEqual (0.0f,  GetAlpha (calls[3].argbSecond));

        for (size_t index = 1; index < calls.size(); index++)
        {
            Assert::AreEqual (calls[index - 1].argbSecond, calls[index].argb, L"no step between two parts");
        }
    }
};
