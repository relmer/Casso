#include "Pch.h"

#include "Ui/Settings/IWindowCloak.h"
#include "Ui/Settings/SettingsWindowSetup.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsWindowSetupTests
//
//  Where the second of the Settings and Machine configuration windows opens
//  beside the first, and when Settings is cloaked for a CRT preview. Both
//  are rules on rectangles, run with a fake cloak.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SettingsWindowSetupTests)
{
public:

    static constexpr int   kCaptionPx = 32;
    static constexpr RECT  kWorkArea  = { 0, 0, 1920, 1040 };
    static constexpr SIZE  kSizePx    = { 780, 880 };
    static constexpr RECT  kReveal    = { 400, 200, 900, 600 };


    class FakeCloak : public IWindowCloak
    {
    public:
        std::vector<bool>  calls;

        bool IsCloaked() const override
        {
            return !calls.empty() && calls.back();
        }

        void SetCloaked (bool isCloaked) override
        {
            calls.push_back (isCloaked);
        }
    };


    TEST_METHOD (OffsetOrigin_InOpenSpace_IsDownAndRightByTheCaption)
    {
        RECT   other  = { 100, 50, 880, 930 };
        POINT  origin = SettingsWindowSetup::GetOffsetOrigin (other, kWorkArea, kCaptionPx, kSizePx);



        Assert::AreEqual (132L, origin.x);
        Assert::AreEqual (82L,  origin.y);
    }


    TEST_METHOD (OffsetOrigin_AtTheRightEdge_IsToTheLeft)
    {
        RECT   other  = { 1130, 50, 1910, 930 };
        POINT  origin = SettingsWindowSetup::GetOffsetOrigin (other, kWorkArea, kCaptionPx, kSizePx);



        Assert::AreEqual (1130L - kCaptionPx, origin.x);
        Assert::AreEqual (82L, origin.y);
        Assert::IsTrue   (origin.x + kSizePx.cx <= kWorkArea.right);
    }


    TEST_METHOD (OffsetOrigin_AtTheBottomEdge_IsAbove)
    {
        RECT   other  = { 100, 150, 880, 1030 };
        POINT  origin = SettingsWindowSetup::GetOffsetOrigin (other, kWorkArea, kCaptionPx, kSizePx);



        Assert::AreEqual (132L, origin.x);
        Assert::AreEqual (150L - kCaptionPx, origin.y, L"the other window's title bar is below this one's, and visible");
        Assert::IsTrue   (origin.y + kSizePx.cy <= kWorkArea.bottom);
    }


    TEST_METHOD (OffsetOrigin_OnAMonitorLeftOfThePrimary_IsInsideItsWorkArea)
    {
        RECT   workArea = { -1920, 0, 0, 1040 };
        RECT   other    = { -1800, 50, -1020, 930 };
        POINT  origin   = SettingsWindowSetup::GetOffsetOrigin (other, workArea, kCaptionPx, kSizePx);
        RECT   atEdge   = { -790, 50, -10, 930 };



        Assert::AreEqual (-1768L, origin.x);
        Assert::AreEqual (82L,    origin.y);

        origin = SettingsWindowSetup::GetOffsetOrigin (atEdge, workArea, kCaptionPx, kSizePx);

        Assert::AreEqual (-790L - kCaptionPx, origin.x);
        Assert::IsTrue   (origin.x >= workArea.left && origin.x + kSizePx.cx <= workArea.right);
    }


    TEST_METHOD (OffsetOrigin_ForAWindowAsTallAsTheWorkArea_StartsAtItsTop)
    {
        RECT   other  = { 100, 0, 880, 1040 };
        POINT  origin = SettingsWindowSetup::GetOffsetOrigin (other, kWorkArea, kCaptionPx, SIZE { 780, 1040 });



        Assert::AreEqual (132L, origin.x);
        Assert::AreEqual (0L,   origin.y);
    }


    TEST_METHOD (IsOverReveal_OnlyForOverlappingRectangles)
    {
        Assert::IsTrue  (SettingsWindowSetup::IsOverReveal (RECT { 800, 500, 1500, 1000 }, kReveal), L"overlapping");
        Assert::IsFalse (SettingsWindowSetup::IsOverReveal (RECT { 900, 200, 1500, 600 },  kReveal), L"touching at an edge");
        Assert::IsFalse (SettingsWindowSetup::IsOverReveal (RECT { 1000, 700, 1500, 900 }, kReveal), L"separate");
        Assert::IsFalse (SettingsWindowSetup::IsOverReveal (RECT { 800, 500, 1500, 1000 }, RECT {}), L"no picture behind the window");
    }


    TEST_METHOD (Cloak_OnlyDuringAPreviewWithSettingsOverTheReveal)
    {
        FakeCloak  cloak;
        RECT       over  = { 800, 500, 1500, 1000 };
        RECT       apart = { 1000, 700, 1500, 900 };



        SettingsWindowSetup::UpdateCloak (cloak, false, over, kReveal);
        Assert::IsTrue (cloak.calls.empty(), L"no preview");

        SettingsWindowSetup::UpdateCloak (cloak, true, apart, kReveal);
        Assert::IsTrue (cloak.calls.empty(), L"a preview with the windows apart");

        SettingsWindowSetup::UpdateCloak (cloak, true, over, kReveal);
        SettingsWindowSetup::UpdateCloak (cloak, true, over, kReveal);
        Assert::IsTrue (cloak.calls == std::vector<bool> { true }, L"cloaked once for a preview's ticks");

        SettingsWindowSetup::UpdateCloak (cloak, false, over, kReveal);
        Assert::IsTrue (cloak.calls == std::vector<bool> { true, false }, L"uncloaked at the preview's end");
    }


    TEST_METHOD (Cloak_EndsWhenTheWindowsMoveApart)
    {
        FakeCloak  cloak;
        RECT       over  = { 800, 500, 1500, 1000 };
        RECT       apart = { 1000, 700, 1500, 900 };



        SettingsWindowSetup::UpdateCloak (cloak, true, over,  kReveal);
        SettingsWindowSetup::UpdateCloak (cloak, true, apart, kReveal);
        Assert::IsTrue (cloak.calls == std::vector<bool> { true, false });

        SettingsWindowSetup::UpdateCloak (cloak, true, over, kReveal);
        Assert::IsTrue (cloak.IsCloaked(), L"and starts again when they overlap");
    }


    //  ShellSettings ends the cloak this way as Machine configuration closes,
    //  where no preview is active and there is no reveal.
    TEST_METHOD (Cloak_EndsWhenMachineConfigurationCloses)
    {
        FakeCloak  cloak;
        RECT       over = { 800, 500, 1500, 1000 };



        SettingsWindowSetup::UpdateCloak (cloak, true,  over, kReveal);
        SettingsWindowSetup::UpdateCloak (cloak, false, over, RECT {});

        Assert::IsFalse (cloak.IsCloaked());
    }
};
