#include "Pch.h"

#include "Debugger/RoutineProfile.h"
#include "Ui/Debugger/Panes/ProfileZoom.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileZoomTests
//
//  The Profiler's zoom: the stack back and forward move through, where a
//  profile from history goes by the cycles it covers, and the zoom and pan
//  of the timeline's range within the profile's.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (ProfileZoomTests)
    {
    public:

        using Range = ProfileZoom::Range;

        static constexpr int64_t  kFrame = (int64_t) RoutineProfile::kCyclesPerFrame;


        //  Back and forward move through the states pushed; a push after going
        //  back drops the states that were ahead.
        TEST_METHOD (BackAndForwardMoveThroughTheStates)
        {
            ProfileZoom         zoom;
            ProfileZoom::State  first;
            ProfileZoom::State  second;
            ProfileZoom::State  third;



            first.view  = Range { 0, 100 * kFrame };
            second.view = Range { 0, 50 * kFrame };
            third.view  = Range { 50 * kFrame, 100 * kFrame };

            Assert::IsFalse (zoom.CanGoBack());

            zoom.Push (first);
            zoom.Push (second);
            Assert::IsTrue  (zoom.Back());
            Assert::IsTrue  (zoom.GetState().view == first.view);
            Assert::IsTrue  (zoom.Back());
            Assert::IsFalse (zoom.GetState().view.has_value(), L"the whole profile");
            Assert::IsFalse (zoom.Back(), L"nothing before the first state");
            Assert::IsTrue  (zoom.Forward());
            Assert::IsTrue  (zoom.GetState().view == first.view);

            zoom.Push (third);
            Assert::IsFalse (zoom.CanGoForward(), L"the second state was dropped");
            Assert::IsTrue  (zoom.Back() && zoom.GetState().view == first.view);
        }


        //  A profile is taken once, by its build, and is the view's when it is
        //  of the range requested last; a build the pane didn't request is a
        //  whole new profile and empties the stack.
        TEST_METHOD (AProfileOfTheRangeRequestedIsTheViews)
        {
            using Target = ProfileZoom::Target;

            ProfileZoom         zoom;
            ProfileZoom::State  zoomed;
            Range               view   = { 100, 900 };
            Range               closer = { 300, 400 };



            Assert::IsTrue (zoom.RouteLive (true, 1, 1) == Target::Whole, L"a profile counted as the machine ran");
            Assert::IsTrue (zoom.Route (CycleRange (0, 1000), 1) == Target::Whole, L"the period's profile");
            Assert::IsTrue (zoom.Route (CycleRange (0, 1000), 1) == Target::None,  L"the same build in the next snapshot");

            zoomed.view = view;
            zoom.Push       (zoomed);
            zoom.SetRequest (view);
            Assert::IsTrue (zoom.Route (CycleRange (0, 1000), 1) == Target::None, L"a build from before the request");
            Assert::IsTrue (zoom.Route (CycleRange (100, 900), 2) == Target::View);

            zoom.SetRequest (closer);
            Assert::IsTrue (zoom.Route (CycleRange (100, 900), 3) == Target::None, L"a range requested before the last request");
            Assert::IsTrue (zoom.Route (CycleRange (300, 400), 4) == Target::View);

            Assert::IsTrue  (zoom.Route (CycleRange (500, 2000), 5) == Target::Whole, L"a build the pane didn't request");
            Assert::IsFalse (zoom.CanGoBack(), L"a whole new profile empties the stack");
        }


        //  A PROFILE COUNTED AS THE MACHINE RAN IS TAKEN ONCE WHILE ITS TOTALS
        //  ARE THE SAME, so a stopped machine's snapshots don't rebuild the
        //  lists. New totals, or a profile from history in between, take it
        //  again.
        TEST_METHOD (ALiveProfileIsTakenOncePerTotals)
        {
            using Target = ProfileZoom::Target;

            ProfileZoom  zoom;



            Assert::IsTrue (zoom.RouteLive (true, 100, 400) == Target::Whole);
            Assert::IsTrue (zoom.RouteLive (true, 100, 400) == Target::None,  L"the same profile in the next snapshot");
            Assert::IsTrue (zoom.RouteLive (true, 101, 404) == Target::Whole, L"the machine ran");
            Assert::IsTrue (zoom.RouteLive (true, 0, 0)     == Target::Whole, L"PROFILE RESET");

            Assert::IsTrue (zoom.Route (CycleRange (0, 1000), 1) == Target::Whole);
            Assert::IsTrue (zoom.RouteLive (true, 0, 0) == Target::Whole, L"after a profile from history");
        }


        //  The ranges requested are capped, the oldest going first, and the
        //  latest request is routed as it was for.
        TEST_METHOD (RequestedRangesAreCapped)
        {
            using Target = ProfileZoom::Target;

            ProfileZoom  zoom;
            int64_t      count = (int64_t) ProfileZoom::kMaxRequested * 2;



            Assert::IsTrue (zoom.Route (CycleRange (0, 100000), 1) == Target::Whole);

            for (int64_t i = 0; i < count; i++)
            {
                zoom.SetRequest (Range { i, i + 500 });
            }

            Assert::IsTrue (zoom.Route (CycleRange ((uint64_t) (count - 1), (uint64_t) (count + 499)), 2) == Target::View);
        }


        //  The default view of a short history is wider than the history. A
        //  notch in narrows it from the history's width, and a history no
        //  wider than the narrowest view has no zoom.
        TEST_METHOD (AViewWiderThanTheProfileZoomsIn)
        {
            Range                 limit = { 0, 300 * kFrame };
            Range                 wide  = { 0, 600 * kFrame };
            Range                 brief = { 0, ProfileZoom::kMinCycles / 2 };
            std::optional<Range>  in    = ProfileZoom::ZoomAround (wide, 0, 0.8, limit);



            Assert::IsTrue  (in.has_value());
            Assert::AreEqual (240 * kFrame, in->second - in->first);
            Assert::IsFalse (ProfileZoom::ZoomAround (brief, 0, 0.8, brief).has_value());
        }


        //  After a zoom the cycle under the pointer is at the same place, the
        //  view is within the profile's range and at least the narrowest
        //  view's width, and a zoom out to all of it, or past, is no zoom.
        TEST_METHOD (AZoomKeepsTheAnchorAndStaysInTheProfile)
        {
            Range                 limit = { 0, 1000 * kFrame };
            std::optional<Range>  in    = ProfileZoom::ZoomAround (limit, 500 * kFrame, 0.5, limit);
            std::optional<Range>  edge  = ProfileZoom::ZoomAround (limit, 0, 0.5, limit);
            std::optional<Range>  tiny  = ProfileZoom::ZoomAround (limit, 500 * kFrame, 0.000001, limit);



            Assert::IsTrue  (in == Range { 250 * kFrame, 750 * kFrame }, L"half as wide, centered on the anchor");
            Assert::IsTrue  (edge == Range { 0, 500 * kFrame }, L"at the left edge, the anchor stays at the left");
            Assert::AreEqual (ProfileZoom::kMinCycles, tiny->second - tiny->first, L"no narrower than the least");
            Assert::IsFalse (ProfileZoom::ZoomAround (*in, 500 * kFrame, 4.0, limit).has_value(), L"zoomed out past the profile");

            Assert::IsTrue  (ProfileZoom::Pan (*in, 1000 * kFrame, limit) == Range { 500 * kFrame, 1000 * kFrame }, L"a pan stops at the profile's end");
            Assert::IsFalse (ProfileZoom::Pan (limit, kFrame, limit).has_value(), L"nothing to pan at no zoom");
        }


        //  A DRAG IS OF THE CYCLES IT CROSSES, not of whole frames, dragged
        //  either way and within the profile. One narrower than the least is
        //  widened to it.
        TEST_METHOD (ADragIsOfTheCyclesItCrosses)
        {
            constexpr int64_t  kLeast = ProfileZoom::kMinCycles;
            Range              limit  = { 10 * kFrame, 100 * kFrame };



            Assert::IsTrue (ProfileZoom::GetCyclesBetween (20 * kFrame + 5, 20 * kFrame + 505, limit) == Range { 20 * kFrame + 5, 20 * kFrame + 505 }, L"part of a frame");
            Assert::IsTrue (ProfileZoom::GetCyclesBetween (22 * kFrame + 5, 20 * kFrame + 5, limit) == Range { 20 * kFrame + 5, 22 * kFrame + 5 }, L"dragged right to left");
            Assert::IsTrue (ProfileZoom::GetCyclesBetween (30 * kFrame, 30 * kFrame, limit) == Range { 30 * kFrame, 30 * kFrame + kLeast }, L"the least");
            Assert::IsTrue (ProfileZoom::GetCyclesBetween (100 * kFrame, 200 * kFrame, limit) == Range { 100 * kFrame - kLeast, 100 * kFrame }, L"the least, at the end");
            Assert::IsTrue (ProfileZoom::GetCyclesBetween (0, 200 * kFrame, limit) == limit, L"within the profile");
        }


        //  A PERIOD SINCE THE START OF HISTORY IS FROM CYCLE 0, so a new
        //  profile's cycles are the ones its frames cover, but never more than
        //  the period.
        TEST_METHOD (AProfilesCyclesAreTheOnesItsFramesCover)
        {
            std::vector<ProfileFrameEntry>  frames = { { 400, {}, 0, 10 }, { 410, {}, 0, 10 } };
            uint64_t                        cycles = (uint64_t) kFrame;



            Assert::IsTrue (ProfileZoom::GetExtent ({ 0, 500 * cycles }, frames, cycles) == Range { 400 * kFrame, 420 * kFrame });
            Assert::IsTrue (ProfileZoom::GetExtent ({ 400 * cycles + 5, 419 * cycles }, frames, cycles) == Range { 400 * kFrame + 5, 419 * kFrame }, L"within the period");
            Assert::IsTrue (ProfileZoom::GetExtent ({ 5, 500 }, {}, cycles) == Range { 5, 500 }, L"no frames");
        }


        //  A zoom in by a step from a view a drag made, narrower than the
        //  steps go to, doesn't widen it.
        TEST_METHOD (AZoomInNeverWidensTheView)
        {
            Range                 limit  = { 0, 100 * kFrame };
            Range                 narrow = { 50 * kFrame, 50 * kFrame + 60 };
            std::optional<Range>  in     = ProfileZoom::ZoomAround (narrow, 50 * kFrame + 30, 0.5, limit);



            Assert::IsTrue   (in.has_value());
            Assert::AreEqual ((int64_t) 60, in->second - in->first);
        }
    };
}
