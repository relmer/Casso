#include "Pch.h"


using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbarOverflowTests
//
//  Every toolbar overflows: entries that do not fit move into a "..." See
//  more menu, whether or not its host asked for one. The entries here are
//  icons alone, so their widths do not depend on a label's.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiToolbarOverflowTests)
{
public:

    static std::vector<DxuiToolbar::Entry> MakeEntries (int count)
    {
        std::vector<DxuiToolbar::Entry>  entries ((size_t) count);

        for (int i = 0; i < count; i++)
        {
            auto  command = std::make_shared<DxuiCommand>();

            command->id    = i + 1;
            command->glyph = L"x";

            entries[(size_t) i].command = command;
        }

        return entries;
    }


    TEST_METHOD (AToolbarThatNeverAskedForSeeMoreStillOverflows)
    {
        DxuiToolbar    bar;
        DxuiDpiScaler  scaler;

        scaler.SetDpi (96);
        bar.SetEntries   (MakeEntries (6));
        bar.PlanForWidth (120, scaler);

        Assert::IsTrue  (bar.IsInSeeMore (6),                       L"the rightmost entry goes into the menu");
        Assert::IsFalse (bar.IsInSeeMore (1),                       L"the leftmost stays on the strip");
        Assert::IsFalse (bar.IsInSeeMore (DxuiToolbar::kSeeMoreId), L"and the button shows");
    }


    TEST_METHOD (AToolbarWithRoomShowsNoSeeMoreButton)
    {
        DxuiToolbar    bar;
        DxuiDpiScaler  scaler;

        scaler.SetDpi (96);
        bar.SetEntries   (MakeEntries (3));
        bar.PlanForWidth (4000, scaler);

        Assert::IsFalse (bar.IsInSeeMore (3));
        Assert::IsTrue  (bar.IsInSeeMore (DxuiToolbar::kSeeMoreId), L"an empty menu shows no button");
    }


    //  An absent entry adds nothing to the strip's width, and it isn't in See
    //  more, so the See more button is hidden too.
    TEST_METHOD (AnAbsentEntryIsNeitherOnTheStripNorInSeeMore)
    {
        DxuiToolbar                      bar;
        DxuiDpiScaler                    scaler;
        std::vector<DxuiToolbar::Entry>  entries   = MakeEntries (3);
        bool                             isPresent = false;
        int                              shortPx   = 0;



        entries[1].isPresent = [&isPresent] () { return isPresent; };

        scaler.SetDpi (96);
        bar.SetEntries   (std::move (entries));
        bar.PlanForWidth (4000, scaler);
        shortPx = bar.GetPlannedWidthPx();

        Assert::IsFalse (bar.IsInSeeMore (2));
        Assert::IsTrue  (bar.IsInSeeMore (DxuiToolbar::kSeeMoreId), L"no button for an absent entry");

        isPresent = true;
        bar.PlanForWidth (4000, scaler);

        Assert::IsTrue (bar.GetPlannedWidthPx() > shortPx);
    }


    //  A label with a compact form is shortened as soon as the entries don't
    //  all fit, before another entry loses its label, and is drawn in full
    //  again on a wider strip.
    TEST_METHOD (ACompactLabelIsUsedOnlyWhenTheEntriesDontFit)
    {
        DxuiToolbar                      bar;
        DxuiDpiScaler                    scaler;
        std::vector<DxuiToolbar::Entry>  entries   = MakeEntries (2);
        auto                             reading   = std::make_shared<DxuiCommand>();
        auto                             other     = std::make_shared<DxuiCommand>();
        RECT                             otherRect = {};
        int                              fullPx    = 0;
        int                              compactPx = 0;
        int                              otherPx   = 0;



        reading->id               = 1;
        reading->labelText        = [] () { return std::wstring (L"2 MHz (1 MHz software requested)"); };
        reading->compactLabelText = [] () { return std::wstring (L"2 MHz (1 MHz SW REQ)"); };
        other->id                 = 2;
        other->glyph              = L"x";
        other->label              = L"Controller";
        entries[0].command        = reading;
        entries[1].command        = other;

        scaler.SetDpi (96);
        bar.SetLabelCollapse (true);
        bar.SetEntries       (std::move (entries));
        bar.PlanForWidth     (4000, scaler);
        fullPx = bar.GetPlannedWidthPx();

        bar.PlanForWidth (fullPx, scaler);
        Assert::AreEqual (fullPx, bar.GetPlannedWidthPx(), L"in full when it fits exactly");

        bar.Layout (RECT { 0, 0, fullPx, 32 }, scaler);
        Assert::IsTrue (bar.TryGetEntryRect (2, otherRect));
        otherPx = otherRect.right - otherRect.left;

        bar.Layout (RECT { 0, 0, fullPx - 1, 32 }, scaler);
        compactPx = bar.GetPlannedWidthPx();
        Assert::IsTrue   (compactPx < fullPx, L"shortened when it doesn't");
        Assert::IsTrue   (bar.TryGetEntryRect (2, otherRect));
        Assert::AreEqual (otherPx, (int) (otherRect.right - otherRect.left), L"with the other label in place");

        bar.PlanForWidth (4000, scaler);
        Assert::AreEqual (fullPx, bar.GetPlannedWidthPx(), L"and in full again");
    }
};
