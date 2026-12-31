#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/DriveTestAreaPane.h"
#include "CassoExplorer/Window/DriveTestWalk.h"
#include "CassoExplorer/Window/IDriveTestPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWalkAsserts
//
//  Checks of the keyboard walk of the drive test window, for the tests of each
//  page. A page walk checks one page: Tab visits every control that is visible
//  and enabled once, in reading order, and Shift+Tab visits them back. A
//  window walk checks the walk across the window's parts: the tree, the Back
//  button of a test, the Export report button, and the page.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestWalkAsserts
{
public:

    //  Whether a control and every control it is in are visible.
    static bool  IsShown (const IDxuiControl & control)
    {
        for (const IDxuiControl * at = &control; at != nullptr; at = at->GetParent())
        {
            if (!at->IsVisible())
            {
                return false;
            }
        }

        return true;
    }


    //  Whether a picker has a choice to pick other than the one picked. While
    //  a test runs, the page's pickers display their choice and have no other.
    static bool  HasOtherChoice (const IDxuiControl & control)
    {
        const DxuiSegmentedControl  * picker = dynamic_cast<const DxuiSegmentedControl *> (&control);
        bool                          other  = picker == nullptr;



        for (int each = 0; !other && each < (int) picker->GetSegments().size(); each++)
        {
            other = each != picker->GetSelected() && picker->IsSegmentEnabled (each);
        }

        return other;
    }


    //  The visible, enabled controls under `root` that are Tab stops.
    static void  CollectStops (const IDxuiControl & root, std::vector<const IDxuiControl *> & outStops)
    {
        for (size_t each = 0; each < root.GetChildCount(); each++)
        {
            const IDxuiControl  * child = root.GetChild (each);

            if (child->IsFocusable() && child->IsEnabled() && child->GetTabStopAnchor() == nullptr && IsShown (*child) && HasOtherChoice (*child))
            {
                outStops.push_back (child);
            }

            CollectStops (*child, outStops);
        }
    }


    //  The outermost scroll panel a control is in, or null.
    static const IDxuiControl *  FindArea (const IDxuiControl & control)
    {
        const IDxuiControl  * area = nullptr;



        for (const IDxuiControl * at = &control; at != nullptr; at = at->GetParent())
        {
            area = (dynamic_cast<const DxuiScrollPanel *> (at) != nullptr) ? at : area;
        }

        return area;
    }


    //  The control that every control of the page is in: the outermost scroll
    //  panel, or its parent for a test's page, which has one for each area. A
    //  page with no scroll panel has the outermost control the focus is in. Null
    //  when no control has the focus.
    static const IDxuiControl *  FindPanel (const IDriveTestPane & page)
    {
        const IDxuiControl  * focused = page.GetFocusedControl();
        const IDxuiControl  * area    = (focused != nullptr) ? FindArea (*focused) : nullptr;
        const IDxuiControl  * top     = nullptr;
        bool                  isApart = dynamic_cast<const DriveTestAreaPane *> (&page) != nullptr;



        for (const IDxuiControl * at = focused; at != nullptr; at = at->GetParent())
        {
            top = at;
        }

        return (area == nullptr) ? top : isApart ? area->GetParent() : area;
    }


    //  Whether `a` comes before `b` reading the page: above it, or in the
    //  same row and to its left. Controls in two areas compare as their areas do,
    //  since a control in an area that scrolls can be past its bottom.
    static bool  IsBefore (const IDxuiControl & a, const IDxuiControl & b)
    {
        const IDxuiControl  * areaA   = FindArea (a);
        const IDxuiControl  * areaB   = FindArea (b);
        bool                  isApart = areaA != areaB && areaA != nullptr && areaB != nullptr;
        RECT                  ra      = isApart ? areaA->GetBounds() : a.GetBounds();
        RECT                  rb      = isApart ? areaB->GetBounds() : b.GetBounds();



        return ra.bottom <= rb.top || (ra.top < rb.bottom && rb.top < ra.bottom && ra.left < rb.left);
    }


    static constexpr size_t  kMaxStops = 1000;


    static DxuiKeyEvent  MakeTab (bool isShift)
    {
        DxuiKeyEvent  tab;



        tab.kind  = DxuiKeyEventKind::Down;
        tab.vk    = VK_TAB;
        tab.shift = isShift;

        return tab;
    }


    //  The controls Tab visits in the page from its first, or Shift+Tab visits
    //  from its last. A walk that has more than `limit` stops fails, so a loop
    //  ends.
    static void  WalkPage (IDriveTestPane & page, size_t limit, bool isForward, std::vector<const IDxuiControl *> & outWalked)
    {
        DxuiKeyEvent  key = MakeTab (!isForward);



        outWalked.clear();

        page.ClearFocus();
        page.HandleFocusEntered (isForward);

        if (page.GetFocusedControl() == nullptr)
        {
            return;
        }

        do
        {
            outWalked.push_back (page.GetFocusedControl());
            Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (outWalked.size() <= limit, L"Tab moves out of the page after its last stop");
        }
        while (page.HandleTabKey (key));
    }


    //  From the page's first stop to its last, Tab moves the focus to every
    //  visible, enabled control of the page once, in reading order, and
    //  Shift+Tab moves it back through the same controls. A page that may have
    //  no stops may have no focus after the focus enters it.
    static void  AssertPageWalk (IDriveTestPane & page, const wchar_t * state, bool mayHaveNoStops = false)
    {
        using Microsoft::VisualStudio::CppUnitTestFramework::Assert;

        std::vector<const IDxuiControl *>  stops;
        std::vector<const IDxuiControl *>  walked;
        std::vector<const IDxuiControl *>  back;
        std::wstring                       label  = state;
        std::wstring                       missed;
        const IDxuiControl               * panel  = nullptr;



        page.ClearFocus();
        page.HandleFocusEntered (true);

        if (mayHaveNoStops && page.GetFocusedControl() == nullptr)
        {
            Assert::IsNull (page.GetFocusedControl(), (label + L": no stop has the focus").c_str());
            return;
        }

        panel = FindPanel (page);
        Assert::IsNotNull (panel, (label + L": the page has a control with the focus").c_str());

        CollectStops (*panel, stops);
        Assert::IsFalse (stops.empty(), (label + L": the page has controls").c_str());

        WalkPage (page, stops.size(), true, walked);

        for (size_t each = 0; each < walked.size(); each++)
        {
            Assert::IsTrue (std::find (stops.begin(), stops.end(), walked[each]) != stops.end(), std::format (L"{}: stop {} is visible and enabled", label, each).c_str());
            Assert::IsTrue (each == 0 || IsBefore (*walked[each - 1], *walked[each]), std::format (L"{}: stop {} follows stop {} in reading order", label, each, each - 1).c_str());
        }

        for (const IDxuiControl * stop : stops)
        {
            missed += (std::find (walked.begin(), walked.end(), stop) == walked.end()) ? L" [" + stop->GetAccessibleName() + L"]" : L"";
        }

        Assert::IsTrue (missed.empty(), (label + L": these visible, enabled controls aren't Tab stops:" + missed).c_str());

        WalkPage (page, stops.size(), false, back);

        std::reverse (back.begin(), back.end());
        Assert::IsTrue (back == walked, (label + L": Shift+Tab moves through the same controls back").c_str());
    }


    //  The window's walk, from the tree. Tab visits, in order, the Back button
    //  when a test is open, the Export report button when it is enabled, each
    //  control of the page, and then the tree again. Shift+Tab visits the same
    //  in the reverse order. Between the steps, the page has the focus on a
    //  visible, enabled control while the keyboard is in it, and on no control
    //  while it is in another part, so the focus is never in a control that is
    //  not there. A page with no control is passed over.
    static void  AssertWindowWalk (IDriveTestPane & page, bool hasBack, bool hasExport, const wchar_t * state)
    {
        using Microsoft::VisualStudio::CppUnitTestFramework::Assert;
        using Step = std::pair<DriveTestZone, const IDxuiControl *>;

        DriveTestWalk::Parts               parts;
        std::vector<const IDxuiControl *>  stops;
        std::vector<Step>                  order;
        std::vector<Step>                  forward;
        std::vector<Step>                  backward;
        std::wstring                       label = state;



        parts.hasBack   = hasBack;
        parts.hasExport = hasExport;
        parts.page      = &page;

        WalkPage (page, kMaxStops, true, stops);
        page.ClearFocus();

        if (hasBack)
        {
            order.push_back ({ DriveTestZone::Back, nullptr });
        }

        if (hasExport)
        {
            order.push_back ({ DriveTestZone::Export, nullptr });
        }

        for (const IDxuiControl * stop : stops)
        {
            Assert::IsTrue (IsShown (*stop) && stop->IsEnabled(), (label + L": a stop of the page is visible and enabled").c_str());

            order.push_back ({ DriveTestZone::Page, stop });
        }

        WalkWindow (page, parts, false, order.size(), label, forward);
        WalkWindow (page, parts, true,  order.size(), label, backward);

        Assert::IsTrue (forward == order, (label + L": Tab visits the Tree, Back, Export report, and the page in order, and wraps to the tree").c_str());

        std::reverse (backward.begin(), backward.end());
        Assert::IsTrue (backward == order, (label + L": Shift+Tab visits them in reverse, and wraps to the tree").c_str());
    }


    //  The steps from the tree back to the tree. As the window does when it
    //  moves to a zone, the page has no focus after a step to another part.
    static void  WalkWindow (IDriveTestPane & page, const DriveTestWalk::Parts & parts, bool isBackward, size_t limit, const std::wstring & label, std::vector<std::pair<DriveTestZone, const IDxuiControl *>> & outSteps)
    {
        using Microsoft::VisualStudio::CppUnitTestFramework::Assert;

        DriveTestZone  zone = DriveTestZone::Tree;
        DxuiKeyEvent   key  = MakeTab (isBackward);



        outSteps.clear();
        page.ClearFocus();

        do
        {
            zone = DriveTestWalk::Move (zone, key, parts);

            if (zone != DriveTestZone::Page)
            {
                page.ClearFocus();
            }

            if (zone == DriveTestZone::Page)
            {
                Assert::IsNotNull (page.GetFocusedControl(), (label + L": the page has the focus on a control while the keyboard is in it").c_str());
                Assert::IsTrue (IsShown (*page.GetFocusedControl()) && page.GetFocusedControl()->IsEnabled(), (label + L": the focused control is visible and enabled").c_str());
            }
            else
            {
                Assert::IsNull (page.GetFocusedControl(), (label + L": the page has no focus while the keyboard is in another part").c_str());
            }

            if (zone != DriveTestZone::Tree)
            {
                outSteps.push_back ({ zone, (zone == DriveTestZone::Page) ? page.GetFocusedControl() : nullptr });
            }

            Assert::IsTrue (outSteps.size() <= limit, (label + L": the walk comes back to the tree").c_str());
        }
        while (zone != DriveTestZone::Tree);
    }
};
