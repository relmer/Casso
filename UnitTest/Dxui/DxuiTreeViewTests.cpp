#include "Pch.h"

#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"
#include "MockDxuiTheme.h"


using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TreeViewTests
//
//  Hit-testing, keyboard navigation, and the capability-flag driven checkbox
//  behavior. Paint is exercised through the painter mock, which records the
//  primitives rather than drawing them, so no GPU is involved. The
//  hardware-tree-shape tests in HardwareTreeTests build on these primitives.
//
////////////////////////////////////////////////////////////////////////////////



TEST_CLASS (TreeViewTests)
{
public:

    DxuiTreeNode MakeNode (const wchar_t * label,
                       DxuiTreeCapabilityFlag flag,
                       bool checked,
                       const wchar_t * lockReason = L"")
    {
        DxuiTreeNode  n;
        n.label          = label;
        n.capabilityFlag = flag;
        n.checked        = checked;
        n.lockReason     = lockReason;
        return n;
    }


    DxuiTreeView  MakeFlatTree()
    {
        DxuiTreeView               tv;
        std::vector<DxuiTreeNode>  nodes;
        RECT                       rect  = { 0, 0, 200, 220 };

        nodes.push_back (MakeNode (L"speaker",  DxuiTreeCapabilityFlag::Required,       true));
        nodes.push_back (MakeNode (L"joystick", DxuiTreeCapabilityFlag::Optional,       false));
        nodes.push_back (MakeNode (L"mb-rom",   DxuiTreeCapabilityFlag::PlatformLocked, true, L"Bus design relies on this ROM."));

        tv.SetRect (rect);
        tv.SetRowHeight (20);
        tv.SetNodes (std::move (nodes));
        return tv;
    }

    static int CountRowOutlines (const MockDxuiPainter & painter)
    {
        int  outlines = 0;

        for (const RecordedPaintCall & call : painter.Calls())
        {
            if (call.kind == RecordedPaintKind::OutlineRect && call.width == 200.0f)
            {
                outlines++;
            }
        }

        return outlines;
    }



    TEST_METHOD (FocusedTree_OutlinesTheHighlightedRow)
    {
        DxuiTreeView          tv = MakeFlatTree();
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;

        tv.HighlightRow (1);

        //  Unfocused, the highlight fills but nothing outlines it.
        tv.SetFocused (false);
        tv.Paint (painter, text, theme);

        Assert::AreEqual (0, CountRowOutlines (painter), L"An unfocused tree draws no focus outline");

        //  Focused, the same row gains the outline the file list draws.
        painter.Reset();
        tv.SetFocused (true);
        tv.Paint (painter, text, theme);

        Assert::AreEqual (1, CountRowOutlines (painter), L"The focused tree outlines its highlighted row");
    }


    TEST_METHOD (Flatten_VisibleCountMatchesNodeCount)
    {
        DxuiTreeView  tv = MakeFlatTree();
        Assert::AreEqual (3, tv.GetVisibleCount());
    }

    TEST_METHOD (IsInteractive_OnlyOptionalRowsInteractive)
    {
        DxuiTreeView  tv = MakeFlatTree();

        Assert::IsFalse (tv.IsInteractive (0));   // required
        Assert::IsTrue  (tv.IsInteractive (1));   // optional
        Assert::IsFalse (tv.IsInteractive (2));   // platform-locked
    }

    TEST_METHOD (HitTestRow_MapsYToRowIndex)
    {
        DxuiTreeView  tv = MakeFlatTree();

        Assert::AreEqual (0, tv.HitTestRow ( 10,  5));
        Assert::AreEqual (1, tv.HitTestRow ( 10, 25));
        Assert::AreEqual (2, tv.HitTestRow ( 10, 45));
        Assert::AreEqual (-1, tv.HitTestRow ( 10, 250));
    }

    DxuiTreeView  MakeTallTree (int rows, int heightPx)
    {
        DxuiTreeView               tv;
        std::vector<DxuiTreeNode>  nodes;
        int                        i = 0;

        for (i = 0; i < rows; i++)
        {
            nodes.push_back (MakeNode (L"folder", DxuiTreeCapabilityFlag::Optional, false));
        }

        tv.SetRect (RECT { 0, 0, 200, heightPx });
        tv.SetRowHeight (20);
        tv.SetNodes (std::move (nodes));
        return tv;
    }


    TEST_METHOD (Wheel_OffTheTree_DoesNotScrollIt)
    {
        DxuiTreeView    tv = MakeTallTree (10, 100);
        DxuiMouseEvent  ev;



        ev.kind        = DxuiMouseEventKind::Wheel;
        ev.wheelDelta  = -1.0f;
        ev.positionDip = POINT { 300, 50 };

        Assert::IsFalse  (tv.OnMouse (ev), L"the pointer is over the pane beside the tree");
        Assert::AreEqual (0, tv.GetTopRow());

        ev.positionDip = POINT { 50, 50 };

        Assert::IsTrue (tv.OnMouse (ev));
        Assert::IsTrue (tv.GetTopRow() > 0);
    }


    TEST_METHOD (Scroll_TakesTheRowsPastTheFoldWithinReach)
    {
        //  Ten rows of 20 in a 100-high tree: five show, five are below it.
        DxuiTreeView  tv = MakeTallTree (10, 100);

        Assert::AreEqual (5, tv.GetRowCap());
        Assert::AreEqual (5, tv.GetMaxTopRow());
        Assert::IsTrue   (tv.IsScrollbarVisible());

        tv.ScrollRows (3);
        Assert::AreEqual (3, tv.GetTopRow());

        //  The rows move under the pointer with the view.
        Assert::AreEqual (3, tv.HitTestRow (10, 5));
        Assert::AreEqual (7, tv.HitTestRow (10, 85));

        //  Neither end runs past its rows.
        tv.ScrollRows (99);
        Assert::AreEqual (5, tv.GetTopRow());
        tv.ScrollRows (-99);
        Assert::AreEqual (0, tv.GetTopRow());
    }


    //  A row half below the tree is clipped to the rows' area: its check box
    //  and chevron are not drawn under the tree.
    TEST_METHOD (Paint_ClipsARowHalfBelowTheTree)
    {
        DxuiTreeView          tv = MakeTallTree (10, 110);
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;



        tv.Paint (painter, text, theme);

        for (const RecordedPaintCall & call : painter.Calls())
        {
            if (call.y + call.height > 110.0f)
            {
                Assert::IsTrue (call.isClipped && call.clip.bottom <= 110, L"a fill past the bottom of the tree is clipped to it");
            }
        }
    }


    TEST_METHOD (Scroll_IsNotOfferedWhenEveryRowFits)
    {
        DxuiTreeView  tv = MakeTallTree (3, 100);

        Assert::IsFalse (tv.IsScrollbarVisible());
        Assert::AreEqual (0, tv.GetMaxTopRow());

        tv.ScrollRows (2);
        Assert::AreEqual (0, tv.GetTopRow());
    }


    TEST_METHOD (HorzScroll_ReachesTheWidestRowAndTakesItsStripFromTheRows)
    {
        //  Three rows of 20 in a 200 by 100 tree, whose widest row is 500.
        DxuiTreeView  tv = MakeTallTree (3, 100);

        tv.SetRowsExtentPx (500);

        Assert::IsTrue   (tv.IsHorzScrollbarVisible());
        Assert::IsFalse  (tv.IsScrollbarVisible(), L"three rows still fit above the bottom bar");
        Assert::AreEqual (300, tv.GetMaxLeftPx());
        Assert::AreEqual (4, tv.GetRowCap(), L"the bar's strip is not a row");
        Assert::AreEqual (-1, tv.HitTestRow (10, 95), L"a press on the bar is not a press on a row");

        //  The twisty moves left with the view, and neither end overruns.
        Assert::IsTrue   (tv.HitTestTwisty (5, 5, 0));
        tv.SetLeftPx (999);
        Assert::AreEqual (300, tv.GetLeftPx());
        Assert::IsFalse  (tv.HitTestTwisty (5, 5, 0));
        tv.SetLeftPx (-5);
        Assert::AreEqual (0, tv.GetLeftPx());

        //  Rows that fit need no bar, and the view returns to the left edge.
        tv.SetLeftPx (100);
        tv.SetRowsExtentPx (150);
        Assert::IsFalse  (tv.IsHorzScrollbarVisible());
        Assert::AreEqual (0, tv.GetLeftPx());
    }


    TEST_METHOD (EnsureRowVisible_ScrollsTheLeastThatShowsTheRow)
    {
        DxuiTreeView  tv = MakeTallTree (10, 100);

        tv.EnsureRowVisible (7);
        Assert::AreEqual (3, tv.GetTopRow());   // 7 becomes the last row shown

        tv.EnsureRowVisible (2);
        Assert::AreEqual (2, tv.GetTopRow());   // and now the first

        //  A row already in view moves nothing.
        tv.EnsureRowVisible (4);
        Assert::AreEqual (2, tv.GetTopRow());
    }


    TEST_METHOD (Click_OnOptionalCheckbox_Toggles)
    {
        DxuiTreeView  tv           = MakeFlatTree();
        int           x            = 20;   // depth=0, twisty 0..16, checkbox 16..32
        int           y            = 25;
        bool          checkedAfter = false;

        Assert::IsTrue (tv.OnLButtonDown (x, y));
        Assert::IsTrue (tv.OnLButtonUp   (x, y));

        checkedAfter = tv.GetNodeAt (1)->checked;
        Assert::IsTrue (checkedAfter,
            L"Optional row's checkbox click must toggle the underlying node.");
    }

    //  The label toggles the row as the checkbox does, once the tree has
    //  been painted and the label's extent is known. The mock renderer
    //  measures 7 DIP per character, so "joystick" ends 56 past its start,
    //  which is 36: twisty 0..16, checkbox 16..32, then a 4 DIP gap.
    TEST_METHOD (Click_OnOptionalLabel_Toggles)
    {
        DxuiTreeView          tv = MakeFlatTree();
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;



        tv.Paint (painter, text, theme);

        Assert::IsTrue (tv.OnLButtonDown (60, 25));
        Assert::IsTrue (tv.OnLButtonUp   (60, 25));
        Assert::IsTrue (tv.GetNodeAt (1)->checked, L"a click on the label toggles the row");

        Assert::IsTrue  (tv.OnLButtonDown (150, 25));
        Assert::IsTrue  (tv.OnLButtonUp   (150, 25));
        Assert::IsTrue  (tv.GetNodeAt (1)->checked, L"past the label's end a click only selects");
        Assert::AreEqual (1, tv.GetHighlight());
    }

    TEST_METHOD (Click_OnRequiredLabel_NoToggle)
    {
        DxuiTreeView          tv = MakeFlatTree();
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;



        tv.Paint (painter, text, theme);

        tv.HighlightRow (1);

        Assert::IsTrue   (tv.OnLButtonDown (50, 5));
        Assert::IsTrue   (tv.OnLButtonUp   (50, 5));
        Assert::IsTrue   (tv.GetNodeAt (0)->checked, L"a Required row stays on");
        Assert::AreEqual (0, tv.GetHighlight(), L"a click on a Required row's label selects the row");
    }

    TEST_METHOD (Click_OnRequiredCheckbox_NoToggle)
    {
        DxuiTreeView  tv            = MakeFlatTree();
        int           x             = 20;
        int           y             = 5;
        bool          beforeChecked = tv.GetNodeAt (0)->checked;

        Assert::IsTrue (tv.OnLButtonDown (x, y));
        Assert::IsTrue (tv.OnLButtonUp   (x, y));

        Assert::AreEqual (beforeChecked, tv.GetNodeAt (0)->checked,
            L"Required row click must not flip the checked state.");
    }

    TEST_METHOD (Click_OnPlatformLockedCheckbox_NoToggle)
    {
        DxuiTreeView  tv = MakeFlatTree();
        int           x  = 20;
        int           y  = 45;

        Assert::IsTrue (tv.OnLButtonDown (x, y));
        Assert::IsTrue (tv.OnLButtonUp   (x, y));

        Assert::IsTrue (tv.GetNodeAt (2)->checked,
            L"Platform-locked row must remain in its locked-checked state.");
    }

    TEST_METHOD (KeyboardNav_UpDownMovesHighlight)
    {
        DxuiTreeView  tv = MakeFlatTree();
        tv.SetFocused (true);

        Assert::IsTrue (tv.OnKey (VK_DOWN));
        Assert::AreEqual (1, tv.GetHighlight());

        Assert::IsTrue (tv.OnKey (VK_DOWN));
        Assert::AreEqual (2, tv.GetHighlight());

        Assert::IsTrue (tv.OnKey (VK_DOWN));
        Assert::AreEqual (2, tv.GetHighlight(),
            L"Down at last row must not wrap or overshoot.");

        Assert::IsTrue (tv.OnKey (VK_UP));
        Assert::AreEqual (1, tv.GetHighlight());
    }

    TEST_METHOD (HomeEndAndPageKeys_MoveTheHighlight)
    {
        DxuiTreeView               tv;
        std::vector<DxuiTreeNode>  nodes;
        RECT                       rect  = { 0, 0, 200, 100 };

        for (int i = 0; i < 20; i++)
        {
            nodes.push_back (MakeNode (std::format (L"n{}", i).c_str(), DxuiTreeCapabilityFlag::Optional, false));
        }

        tv.SetRect      (rect);
        tv.SetRowHeight (20);
        tv.SetNodes     (std::move (nodes));
        tv.SetFocused   (true);

        Assert::IsTrue   (tv.OnKey (VK_END));
        Assert::AreEqual (19, tv.GetHighlight());

        Assert::IsTrue   (tv.OnKey (VK_PRIOR));
        Assert::AreEqual (19 - (tv.GetRowCap() - 1), tv.GetHighlight(), L"a page is one row less than the rows in view");

        Assert::IsTrue   (tv.OnKey (VK_HOME));
        Assert::AreEqual (0, tv.GetHighlight());

        Assert::IsTrue   (tv.OnKey (VK_NEXT));
        Assert::AreEqual (tv.GetRowCap() - 1, tv.GetHighlight());

        Assert::IsTrue   (tv.OnKey (VK_PRIOR));
        Assert::IsTrue   (tv.OnKey (VK_PRIOR));
        Assert::AreEqual (0, tv.GetHighlight(), L"Page Up stops at the first row");
    }

    TEST_METHOD (KeyboardToggle_OnlyAffectsInteractiveRow)
    {
        DxuiTreeView  tv = MakeFlatTree();
        tv.SetFocused (true);

        Assert::IsTrue (tv.OnKey (VK_DOWN));   // highlight = 1 (optional)
        Assert::IsTrue (tv.OnKey (VK_SPACE));
        Assert::IsTrue (tv.GetNodeAt (1)->checked);

        Assert::IsTrue (tv.OnKey (VK_DOWN));   // highlight = 2 (platform-locked)
        Assert::IsTrue (tv.OnKey (VK_SPACE));
        Assert::IsTrue (tv.GetNodeAt (2)->checked,
            L"Space on a platform-locked row must leave the lock intact.");
    }

    TEST_METHOD (ParentChild_ExpandCollapsedNotShowChildren)
    {
        DxuiTreeView               tv;
        std::vector<DxuiTreeNode>  nodes;
        DxuiTreeNode               parent;
        DxuiTreeNode               child;
        RECT                       rect   = { 0, 0, 200, 200 };

        child.label  = L"sub";
        child.checked = true;
        parent.label = L"parent";
        parent.expanded = false;
        parent.children.push_back (child);
        nodes.push_back (parent);

        tv.SetRect (rect);
        tv.SetRowHeight (20);
        tv.SetNodes (std::move (nodes));

        Assert::AreEqual (1, tv.GetVisibleCount(),
            L"Collapsed parent must hide its child.");

        tv.SetFocused (true);
        Assert::IsTrue (tv.OnKey (VK_RIGHT));
        Assert::AreEqual (2, tv.GetVisibleCount(),
            L"Right-arrow on a collapsed parent must expand it.");

        Assert::IsTrue (tv.OnKey (VK_LEFT));
        Assert::AreEqual (1, tv.GetVisibleCount(),
            L"Left-arrow on an expanded parent must collapse it.");
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  TreeViewNavigationTests
//
//  The navigation-tree additions: ids, children fetched on first expand,
//  hidden checkboxes, selection reports and arrow keys that walk to a parent.
//  The checklist tests above run unchanged against the same control.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (TreeViewNavigationTests)
{
public:

    static DxuiTreeNode MakeLazy (const wchar_t * id, const wchar_t * label)
    {
        DxuiTreeNode  n;

        n.id             = id;
        n.label          = label;
        n.expanded       = false;
        n.childrenLoaded = false;

        return n;
    }

    static DxuiTreeView MakeNavigationTree (int & outFetches)
    {
        DxuiTreeView               tv;
        std::vector<DxuiTreeNode>  roots;
        RECT                       rect = { 0, 0, 300, 400 };

        roots.push_back (MakeLazy (L"casso:", L"Casso"));
        roots.push_back (MakeLazy (L"pc:",    L"This PC"));

        tv.SetRect           (rect);
        tv.SetRowHeight      (20);
        tv.SetShowCheckboxes (false);
        tv.SetNodes          (std::move (roots));
        tv.SetFocused        (true);

        outFetches = 0;

        return tv;
    }

    TEST_METHOD (LazyChildren_AreFetchedOnceOnFirstExpand)
    {
        int           fetches = 0;
        DxuiTreeView  tv      = MakeNavigationTree (fetches);
        std::wstring  askedFor;

        tv.SetChildProvider ([&fetches, &askedFor] (const std::wstring & id)
        {
            std::vector<DxuiTreeNode>  children;
            DxuiTreeNode               folder;

            fetches++;
            askedFor = id;

            folder.id       = id + L"C:\\Disks";
            folder.label    = L"Disks";
            folder.expanded = false;
            children.push_back (folder);

            return children;
        });

        Assert::AreEqual (2, tv.GetVisibleCount());
        Assert::IsTrue   (DxuiTreeView::CanExpand (*tv.GetNodeAt (0)), L"an unasked row shows a twisty");

        Assert::IsTrue   (tv.OnKey (VK_RIGHT));
        Assert::AreEqual (1, fetches);
        Assert::AreEqual (std::wstring (L"casso:"), askedFor);
        Assert::AreEqual (3, tv.GetVisibleCount());

        Assert::IsTrue   (tv.OnKey (VK_LEFT));
        Assert::IsTrue   (tv.OnKey (VK_RIGHT));
        Assert::AreEqual (1, fetches, L"a second expand uses the children already fetched");
        Assert::AreEqual (std::wstring (L"casso:C:\\Disks"), tv.GetNodeAt (1)->id);
    }

    TEST_METHOD (LazyChildren_AnEmptyAnswerLeavesNoTwisty)
    {
        int           fetches = 0;
        DxuiTreeView  tv      = MakeNavigationTree (fetches);

        tv.SetChildProvider ([&fetches] (const std::wstring &) { fetches++; return std::vector<DxuiTreeNode>(); });

        Assert::IsTrue   (tv.OnKey (VK_RIGHT));
        Assert::AreEqual (2, tv.GetVisibleCount());
        Assert::IsFalse  (DxuiTreeView::CanExpand (*tv.GetNodeAt (0)));

        Assert::IsTrue   (tv.OnKey (VK_RIGHT));
        Assert::AreEqual (1, fetches, L"a row known to be empty is not asked again");
    }

    TEST_METHOD (Selection_IsReportedByIdOnArrowsAndClicks)
    {
        int                        fetches = 0;
        DxuiTreeView               tv      = MakeNavigationTree (fetches);
        std::vector<std::wstring>  selected;

        tv.SetOnSelect ([&selected] (const std::wstring & id) { selected.push_back (id); });

        Assert::IsTrue   (tv.OnKey (VK_DOWN));
        Assert::AreEqual (std::wstring (L"pc:"), selected.back());
        Assert::AreEqual (std::wstring (L"pc:"), tv.GetHighlightedId());

        //  A click on the label of the first row.
        Assert::IsTrue   (tv.OnLButtonDown (100, 5));
        Assert::IsTrue   (tv.OnLButtonUp   (100, 5));
        Assert::AreEqual (std::wstring (L"casso:"), selected.back());
        Assert::AreEqual (0, tv.FindRowById (L"casso:"));
        Assert::AreEqual (-1, tv.FindRowById (L"nowhere"));
    }

    TEST_METHOD (CtrlClick_OnLabelReportsTheRowWithoutSelectingIt)
    {
        int                        fetches = 0;
        DxuiTreeView               tv      = MakeNavigationTree (fetches);
        std::vector<std::wstring>  selected;
        std::vector<std::wstring>  ctrlClicked;

        tv.SetOnSelect    ([&selected]    (const std::wstring & id) { selected.push_back (id); });
        tv.SetOnCtrlClick ([&ctrlClicked] (const std::wstring & id) { ctrlClicked.push_back (id); });

        Assert::IsTrue   (tv.OnLButtonDown (100, 5));
        Assert::IsTrue   (tv.OnLButtonUp   (100, 5, true));
        Assert::AreEqual ((size_t) 1, ctrlClicked.size());
        Assert::AreEqual (std::wstring (L"casso:"), ctrlClicked.back());
        Assert::IsTrue   (selected.empty());
        Assert::AreEqual (-1, tv.GetHighlight());

        //  Without Ctrl, the same click selects.
        Assert::IsTrue   (tv.OnLButtonDown (100, 5));
        Assert::IsTrue   (tv.OnLButtonUp   (100, 5));
        Assert::AreEqual (std::wstring (L"casso:"), selected.back());
        Assert::AreEqual ((size_t) 1, ctrlClicked.size());
    }

    TEST_METHOD (HiddenCheckboxes_AreNotHitAndNeverToggle)
    {
        int           fetches = 0;
        DxuiTreeView  tv      = MakeNavigationTree (fetches);
        int           toggles = 0;

        tv.SetOnToggle ([&toggles] (const std::wstring &, bool) { toggles++; });

        //  Where the checkbox would be on a checklist tree.
        Assert::IsFalse (tv.HitTestToggle (20, 5, 0));

        Assert::IsTrue  (tv.OnLButtonDown (20, 5));
        Assert::IsTrue  (tv.OnLButtonUp   (20, 5));
        Assert::IsTrue  (tv.OnKey (VK_SPACE));
        Assert::AreEqual (0, toggles);
        Assert::IsFalse (tv.GetNodeAt (0)->checked);
    }

    TEST_METHOD (LeftArrow_OnACollapsedChildMovesToItsParent)
    {
        int                        fetches = 0;
        DxuiTreeView               tv      = MakeNavigationTree (fetches);
        std::vector<std::wstring>  expanded;

        tv.SetChildProvider ([] (const std::wstring & id)
        {
            DxuiTreeNode  leaf;

            leaf.id    = id + L"leaf";
            leaf.label = L"leaf";

            return std::vector<DxuiTreeNode> { leaf };
        });

        tv.SetOnExpand ([&expanded] (const std::wstring & id, bool isOpen) { if (isOpen) { expanded.push_back (id); } });

        Assert::IsTrue   (tv.OnKey (VK_DOWN));     // This PC
        Assert::IsTrue   (tv.OnKey (VK_RIGHT));    // expand
        Assert::AreEqual (std::wstring (L"pc:"), expanded.back());
        Assert::IsTrue   (tv.OnKey (VK_DOWN));     // the leaf
        Assert::AreEqual (std::wstring (L"pc:leaf"), tv.GetHighlightedId());

        Assert::IsTrue   (tv.OnKey (VK_LEFT));
        Assert::AreEqual (std::wstring (L"pc:"), tv.GetHighlightedId(), L"Left on a leaf walks to its parent");
        Assert::AreEqual (3, tv.GetVisibleCount(), L"and collapses nothing");

        Assert::IsTrue   (tv.OnKey (VK_LEFT));
        Assert::AreEqual (2, tv.GetVisibleCount(), L"Left on an open parent collapses it");
    }

    TEST_METHOD (Ids_FindNodesThatAreNotVisible)
    {
        int           fetches = 0;
        DxuiTreeView  tv      = MakeNavigationTree (fetches);

        tv.SetChildProvider ([] (const std::wstring & id)
        {
            DxuiTreeNode  child;

            child.id    = id + L"child";
            child.label = L"child";

            return std::vector<DxuiTreeNode> { child };
        });

        Assert::IsTrue  (tv.SetRowExpanded (0, true));
        Assert::IsTrue  (tv.SetRowExpanded (0, false));
        Assert::IsFalse (tv.SetRowExpanded (0, false), L"already closed");

        Assert::IsNotNull (tv.FindNodeById (L"casso:child"), L"a collapsed child is still in the tree");
        Assert::AreEqual  (-1, tv.FindRowById (L"casso:child"));
    }


    TEST_METHOD (Divider_IsARowThatCannotBeHitOrSelected)
    {
        DxuiTreeView               tv;
        std::vector<DxuiTreeNode>  roots;
        std::vector<std::wstring>  selected;
        RECT                       rect = { 0, 0, 300, 400 };

        roots.push_back (MakeLazy (L"casso:", L"Casso"));
        roots.push_back (MakeLazy (L"pc:",    L"This PC"));
        roots.back().dividerAbove = true;

        tv.SetRect           (rect);
        tv.SetRowHeight      (20);
        tv.SetShowCheckboxes (false);
        tv.SetNodes          (std::move (roots));
        tv.SetFocused        (true);
        tv.SetOnSelect       ([&selected] (const std::wstring & id) { selected.push_back (id); });

        Assert::AreEqual (3, tv.GetVisibleCount(), L"The divider is a row of its own");
        Assert::IsNull   (tv.GetNodeAt (1), L"with no node behind it");
        Assert::AreEqual (-1, tv.HitTestRow (100, 30), L"A click on the divider hits nothing");

        Assert::IsTrue   (tv.OnKey (VK_DOWN));
        Assert::AreEqual (std::wstring (L"pc:"), selected.back(), L"Down steps over the divider");
        Assert::IsTrue   (tv.OnKey (VK_UP));
        Assert::AreEqual (std::wstring (L"casso:"), selected.back(), L"and so does Up");
        Assert::AreEqual (2, tv.FindRowById (L"pc:"));
    }


    static DxuiTreeNode MakeFolder (const wchar_t * id, std::vector<DxuiTreeNode> children = {}, bool expanded = false)
    {
        DxuiTreeNode  n;

        n.id             = id;
        n.label          = id;
        n.children       = std::move (children);
        n.childrenLoaded = !n.children.empty();
        n.expanded       = expanded && !n.children.empty();
        return n;
    }


    //  A folder as a provider returns it: its children not yet read.
    static DxuiTreeNode MakeUnread (const wchar_t * id, const wchar_t * label = nullptr)
    {
        DxuiTreeNode  n;

        n.id             = id;
        n.label          = (label != nullptr) ? label : id;
        n.childrenLoaded = false;
        n.expanded       = false;
        return n;
    }


    static std::vector<std::wstring> RowIds (const DxuiTreeView & tv)
    {
        std::vector<std::wstring>  ids;

        for (int row = 0; row < tv.GetVisibleCount(); row++)
        {
            ids.push_back (tv.GetNodeAt (row) != nullptr ? tv.GetNodeAt (row)->id : std::wstring());
        }

        return ids;
    }


    //  A removable drive is a row at the top level and another under This PC,
    //  with one id; a change to the drive's folder is shown in both.
    TEST_METHOD (ReplaceChildren_ChangesEveryRowWithTheId)
    {
        DxuiTreeView               tv;
        std::vector<DxuiTreeNode>  roots;
        DxuiTreeNode               pc    = MakeUnread (L"pc");
        DxuiTreeNode               drive = MakeUnread (L"H");
        std::vector<DxuiTreeNode>  fresh;



        drive.childrenLoaded = true;
        drive.expanded       = true;
        drive.children.push_back (MakeUnread (L"H\\old.dsk"));

        pc.childrenLoaded = true;
        pc.expanded       = true;
        pc.children.push_back (drive);

        roots.push_back (pc);
        roots.push_back (drive);

        tv.SetRect      (RECT { 0, 0, 200, 400 });
        tv.SetRowHeight (20);
        tv.SetNodes     (std::move (roots));

        fresh.push_back (MakeUnread (L"H\\new.po"));

        Assert::IsTrue (tv.ReplaceChildren (L"H", std::move (fresh)));
        Assert::IsTrue (RowIds (tv) == std::vector<std::wstring> { L"pc", L"H", L"H\\new.po", L"H", L"H\\new.po" }, L"both rows of the drive have the new image");
    }

    TEST_METHOD (ReplaceChildren_OpensANodeAskedOpenBeforeItsChildrenWereRead)
    {
        DxuiTreeView               tv;
        std::vector<DxuiTreeNode>  roots;
        std::vector<DxuiTreeNode>  fresh;
        bool                       reported = false;

        roots.push_back (MakeUnread (L"lib"));

        tv.SetRect          (RECT { 0, 0, 200, 400 });
        tv.SetRowHeight     (20);
        tv.SetNodes         (std::move (roots));
        tv.SetChildProvider ([] (const std::wstring &) { return std::vector<DxuiTreeNode>(); });
        tv.SetOnExpand      ([&reported] (const std::wstring &, bool expanded) { reported = reported || expanded; });

        tv.SetRowExpanded (tv.FindRowById (L"lib"), true);
        Assert::IsFalse (tv.FindNodeById (L"lib")->expanded, L"Nothing is under it yet, so it stays closed");

        fresh.push_back (MakeUnread (L"docs"));
        Assert::IsTrue (tv.ReplaceChildren (L"lib", std::move (fresh)));

        Assert::IsTrue (tv.FindNodeById (L"lib")->expanded, L"Its children arriving open it, so one click does it");
        Assert::IsTrue (reported, L"and the host hears it opened");
    }


    TEST_METHOD (ReplaceChildren_KeepsWhatIsOpenAndTakesTheNewLabels)
    {
        DxuiTreeView               tv;
        std::vector<DxuiTreeNode>  roots;
        std::vector<DxuiTreeNode>  fresh;

        roots.push_back (MakeFolder (L"a", { MakeFolder (L"a1", { MakeFolder (L"a1x") }, true), MakeFolder (L"a2") }, true));
        roots.push_back (MakeFolder (L"b"));

        tv.SetRect      (RECT { 0, 0, 200, 400 });
        tv.SetRowHeight (20);
        tv.SetNodes     (std::move (roots));

        fresh.push_back (MakeUnread (L"a0"));
        fresh.push_back (MakeUnread (L"a1", L"renamed"));

        Assert::IsTrue (tv.ReplaceChildren (L"a", std::move (fresh)));

        Assert::IsTrue   (std::vector<std::wstring> { L"a", L"a0", L"a1", L"a1x", L"b" } == RowIds (tv),
                          L"A child that stays keeps its open folders; one that went takes its rows with it");
        Assert::AreEqual (std::wstring (L"renamed"), tv.FindNodeById (L"a1")->label, L"and each row shows what was read");
    }


    TEST_METHOD (MapIds_LeavesWhatIsOpenAndHighlightedInPlace)
    {
        DxuiTreeView               tv;
        std::vector<DxuiTreeNode>  roots;

        roots.push_back (MakeFolder (L"a", { MakeFolder (L"a1", { MakeFolder (L"a1x") }, true), MakeFolder (L"a2") }, true));
        roots.push_back (MakeFolder (L"b"));

        tv.SetRect      (RECT { 0, 0, 200, 400 });
        tv.SetRowHeight (20);
        tv.SetNodes     (std::move (roots));
        tv.HighlightRow (tv.FindRowById (L"a1x"));

        tv.MapIds ([] (const std::wstring & id) { return id == L"a2" ? std::wstring() : id.starts_with (L"a1") ? L"new" + id.substr (2) : id; });

        Assert::IsTrue   (std::vector<std::wstring> { L"a", L"new", L"newx", L"b" } == RowIds (tv), L"A node with an empty new id is removed");
        Assert::AreEqual (std::wstring (L"newx"), tv.GetHighlightedId());
    }


    TEST_METHOD (ReplaceChildren_MovesTheHighlightToTheParentOfANodeThatWent)
    {
        DxuiTreeView               tv;
        std::vector<DxuiTreeNode>  roots;
        std::vector<DxuiTreeNode>  fresh;

        roots.push_back (MakeFolder (L"a", { MakeFolder (L"a1"), MakeFolder (L"a2") }, true));

        tv.SetRect      (RECT { 0, 0, 200, 400 });
        tv.SetRowHeight (20);
        tv.SetNodes     (std::move (roots));
        tv.HighlightRow (tv.FindRowById (L"a2"));

        fresh.push_back (MakeUnread (L"a0"));
        fresh.push_back (MakeUnread (L"a1"));
        tv.ReplaceChildren (L"a", std::move (fresh));

        Assert::AreEqual (std::wstring (L"a"), tv.GetHighlightedId());

        tv.HighlightRow (tv.FindRowById (L"a1"));
        tv.ReplaceChildren (L"a", { MakeUnread (L"new"), MakeUnread (L"a1") });

        Assert::AreEqual (std::wstring (L"a1"), tv.GetHighlightedId(), L"A highlighted node that stays keeps the highlight as rows move");
    }


    TEST_METHOD (ReplaceChildren_KeepsTheSameNodeAtTheTop)
    {
        DxuiTreeView               tv;
        std::vector<DxuiTreeNode>  roots;
        std::vector<DxuiTreeNode>  children;
        std::vector<DxuiTreeNode>  fresh;
        std::vector<std::wstring>  ids;

        for (int i = 0; i < 20; i++)
        {
            ids.push_back (L"c" + std::to_wstring (i));
        }

        for (const std::wstring & id : ids)
        {
            children.push_back (MakeFolder (id.c_str()));
            fresh.push_back    (MakeUnread (id.c_str()));
        }

        fresh.insert (fresh.begin(), MakeUnread (L"n1"));
        fresh.insert (fresh.begin(), MakeUnread (L"n0"));
        roots.push_back (MakeFolder (L"r", std::move (children), true));

        tv.SetRect      (RECT { 0, 0, 200, 100 });
        tv.SetRowHeight (20);
        tv.SetNodes     (std::move (roots));
        tv.SetTopRow    (tv.FindRowById (L"c10"));

        tv.ReplaceChildren (L"r", std::move (fresh));

        Assert::AreEqual (tv.FindRowById (L"c10"), tv.GetTopRow(), L"Rows added above what is on screen do not move it");
    }


    TEST_METHOD (ReplaceChildren_ReadsANodeThatGainedChildren)
    {
        DxuiTreeView               tv;
        std::vector<DxuiTreeNode>  roots;
        DxuiTreeNode               card = MakeFolder (L"card");



        card.childrenLoaded = true;
        roots.push_back (MakeFolder (L"pc:", { card }, true));

        tv.SetRect      (RECT { 0, 0, 200, 400 });
        tv.SetRowHeight (20);
        tv.SetNodes     (std::move (roots));

        tv.ReplaceChildren (L"pc:", { MakeUnread (L"card") });

        Assert::IsFalse (tv.GetNodeAt (tv.FindRowById (L"card"))->childrenLoaded, L"a node with nothing under it that now has children is read again");
    }


    TEST_METHOD (ReplaceRoots_KeepsOpenRootsOpen)
    {
        DxuiTreeView               tv;
        std::vector<DxuiTreeNode>  roots;

        roots.push_back (MakeFolder (L"casso:", { MakeFolder (L"k1") }, true));
        roots.push_back (MakeFolder (L"pc:",    { MakeFolder (L"c:") }, false));

        tv.SetRect      (RECT { 0, 0, 200, 400 });
        tv.SetRowHeight (20);
        tv.SetNodes     (std::move (roots));

        tv.ReplaceRoots ({ MakeUnread (L"casso:"), MakeUnread (L"pc:") });

        Assert::IsTrue (std::vector<std::wstring> { L"casso:", L"k1", L"pc:" } == RowIds (tv));
    }


    TEST_METHOD (FindRowById_FollowsExpandCollapseAddAndRemove)
    {
        DxuiTreeView  tv;
        DxuiTreeNode  a = MakeUnread (L"a");

        a.childrenLoaded = true;
        a.expanded       = true;
        a.children.push_back (MakeUnread (L"a1"));
        a.children.push_back (MakeUnread (L"a2"));

        tv.SetNodes ({ a, MakeUnread (L"b") });
        Assert::AreEqual (3, tv.FindRowById (L"b"));
        Assert::AreEqual (2, tv.FindRowById (L"a2"));

        tv.SetRowExpanded (0, false);
        Assert::AreEqual (1,  tv.FindRowById (L"b"),  L"collapsed");
        Assert::AreEqual (-1, tv.FindRowById (L"a2"), L"a collapsed child has no row");

        tv.SetRowExpanded (0, true);
        Assert::AreEqual (3, tv.FindRowById (L"b"), L"expanded");

        Assert::IsTrue  (tv.ReplaceChildren (L"a", { MakeUnread (L"a1") }));
        Assert::AreEqual (2,  tv.FindRowById (L"b"),  L"a child removed");
        Assert::AreEqual (-1, tv.FindRowById (L"a2"));

        Assert::IsTrue  (tv.ReplaceChildren (L"a", { MakeUnread (L"a1"), MakeUnread (L"a3"), MakeUnread (L"a4") }));
        Assert::AreEqual (4, tv.FindRowById (L"b"),  L"children added");
        Assert::AreEqual (3, tv.FindRowById (L"a4"));
        Assert::AreEqual (std::wstring (L"a4"), tv.GetNodeAt (3)->id);
    }


    //  A tree of three rows, 20 pixels each, whose menu has one row named
    //  for the node it was asked for.
    static void  MakeMenuTree (DxuiTreeView & tv, std::vector<std::wstring> & asked)
    {
        tv.SetRect      (RECT { 0, 0, 200, 220 });
        tv.SetRowHeight (20);
        tv.SetNodes     ({ MakeUnread (L"a"), MakeUnread (L"b"), MakeUnread (L"c") });
        tv.SetOnContextMenu ([&asked] (const std::wstring & id)
        {
            std::shared_ptr<DxuiCommand>    command = std::make_shared<DxuiCommand>();
            std::vector<DxuiPopupMenuItem>  items;

            asked.push_back (id);
            command->label = id;
            items.push_back (DxuiPopupMenuItem::ForCommand (command));
            return items;
        });
    }


    static DxuiMouseEvent  MakePress (DxuiMouseEventKind kind, DxuiMouseButton button, int x, int y)
    {
        DxuiMouseEvent  ev;

        ev.kind        = kind;
        ev.button      = button;
        ev.positionDip = { x, y };
        return ev;
    }


    //  A right-press selects the row under it; the menu is asked for that
    //  node, at the pointer.
    TEST_METHOD (ContextMenu_RightClick_SelectsTheRowAndAsksForItsMenu)
    {
        DxuiTreeView                    tv;
        std::vector<std::wstring>       asked;
        std::wstring                    selected;
        DxuiContextMenuRequest          request;
        std::vector<DxuiPopupMenuItem>  items;
        POINT                           at = {};


        MakeMenuTree (tv, asked);
        tv.SetOnSelect ([&selected] (const std::wstring & id) { selected = id; });

        Assert::IsTrue  (tv.OnMouse (MakePress (DxuiMouseEventKind::Down, DxuiMouseButton::Right, 10, 25)), L"the press is used");
        Assert::AreEqual (std::wstring (L"b"), selected);
        Assert::IsFalse (tv.OnMouse (MakePress (DxuiMouseEventKind::Up, DxuiMouseButton::Right, 10, 25)), L"the release is left to the window");

        request.pointPx = { 10, 25 };
        Assert::IsTrue  (tv.TryGetContextMenu (request, items, at));
        Assert::AreEqual (size_t (1), items.size());
        Assert::AreEqual (std::wstring (L"b"), asked.back());
        Assert::AreEqual (25L, at.y, L"at the pointer");

        request.pointPx = { 10, 150 };
        Assert::IsFalse (tv.TryGetContextMenu (request, items, at), L"no menu below the rows");
    }


    //  The Menu key asks for the selected node, at the bottom of its label.
    TEST_METHOD (ContextMenu_Keyboard_AsksForTheSelectedNode)
    {
        DxuiTreeView                    tv;
        std::vector<std::wstring>       asked;
        DxuiContextMenuRequest          request;
        std::vector<DxuiPopupMenuItem>  items;
        POINT                           at = {};


        MakeMenuTree (tv, asked);
        tv.SelectRow (2);

        request.isKeyboard = true;
        Assert::IsTrue   (tv.TryGetContextMenu (request, items, at));
        Assert::AreEqual (std::wstring (L"c"), asked.back());
        Assert::IsTrue   (at.y > 40 && at.y <= 60, L"under the third row's label");
    }


    //  GetKeyboardMenuPoint returns the place the keyboard menu opens, and
    //  false with nothing selected.
    TEST_METHOD (KeyboardMenuPoint_IsTheKeyboardMenusPlace)
    {
        DxuiTreeView                    tv;
        std::vector<std::wstring>       asked;
        DxuiContextMenuRequest          request;
        std::vector<DxuiPopupMenuItem>  items;
        POINT                           menuAt = {};
        POINT                           at     = {};


        MakeMenuTree (tv, asked);
        Assert::IsFalse (tv.GetKeyboardMenuPoint (at), L"nothing selected");

        tv.SelectRow (2);

        request.isKeyboard = true;
        Assert::IsTrue   (tv.TryGetContextMenu (request, items, menuAt));
        Assert::IsTrue   (tv.GetKeyboardMenuPoint (at));
        Assert::AreEqual (menuAt.x, at.x);
        Assert::AreEqual (menuAt.y, at.y);
    }


    //  A tree without a menu ignores the right button and has no menu.
    TEST_METHOD (ContextMenu_None_LeavesTheRightButtonAlone)
    {
        DxuiTreeView                    tv;
        DxuiContextMenuRequest          request;
        std::vector<DxuiPopupMenuItem>  items;
        POINT                           at = {};


        tv.SetRect  (RECT { 0, 0, 200, 220 });
        tv.SetRowHeight (20);
        tv.SetNodes ({ MakeUnread (L"a") });

        Assert::IsFalse (tv.OnMouse (MakePress (DxuiMouseEventKind::Down, DxuiMouseButton::Right, 10, 5)));

        request.pointPx = { 10, 5 };
        Assert::IsFalse (tv.TryGetContextMenu (request, items, at));
    }


    //  The window asks the control under the point, inside its panels.
    TEST_METHOD (ContextMenu_Router_FindsTheTreeInsideAPanel)
    {
        DxuiPanel                       panel;
        DxuiTreeView                  * tv    = panel.CreateChild<DxuiTreeView>();
        std::vector<std::wstring>       asked;
        DxuiContextMenuRequest          request;
        std::vector<DxuiPopupMenuItem>  items;
        POINT                           at    = {};


        panel.SetBounds (RECT { 0, 0, 400, 400 });
        MakeMenuTree (*tv, asked);

        request.pointPx = { 10, 5 };
        Assert::IsTrue   (DxuiMouseRouter::TryGetContextMenuIn (panel, request, items, at));
        Assert::AreEqual (std::wstring (L"a"), asked.back());

        request.pointPx = { 300, 300 };
        Assert::IsFalse  (DxuiMouseRouter::TryGetContextMenuIn (panel, request, items, at), L"outside the tree");
    }


    //  A node with leaf children.
    static DxuiTreeNode  MakeParent (const wchar_t * id, std::initializer_list<const wchar_t *> children)
    {
        DxuiTreeNode  n;

        n.id    = id;
        n.label = id;

        for (const wchar_t * child : children)
        {
            DxuiTreeNode  c;

            c.id    = child;
            c.label = child;
            n.children.push_back (c);
        }

        return n;
    }


    //  A drive drags; a drop on a drive counts as a drop on its computer.
    static void  MakeDragTree (DxuiTreeView & tv, int64_t & nowMs, std::vector<std::wstring> & drops)
    {
        tv.SetRect              (RECT { 0, 0, 200, 220 });
        tv.SetRowHeight         (20);
        tv.SetNodes             ({ MakeParent (L"c1", { L"d1", L"d2" }), MakeParent (L"c2", { L"d3" }) });
        tv.SetAnimationsEnabled (true);
        tv.SetClock             ([&nowMs]() { return nowMs; });
        tv.SetDragHandlers ([] (const std::wstring & id) { return id[0] == L'd'; },
                            [] (const std::wstring & dragged, const std::wstring & over)
                            {
                                std::wstring  target = (over == L"d3" || over == L"c2") ? L"c2" : (over == L"c1" || over == L"d1" || over == L"d2") ? L"c1" : L"";

                                (void) dragged;
                                return target;
                            },
                            [&tv, &drops] (const std::wstring & dragged, const std::wstring & target)
                            {
                                drops.push_back (dragged + L">" + target);
                                tv.SetNodes ({ MakeParent (L"c1", { L"d2" }), MakeParent (L"c2", { L"d1", L"d3" }) });
                            });
    }


    //  A press and a move past the drag distance pick the row up and select
    //  it. Over a row, the drop row is the place it lands; below the rows
    //  there is none, and the no-drop cursor shows.
    TEST_METHOD (Drag_PicksUpTheRowAndMarksWhereItLands)
    {
        DxuiTreeView               tv;
        int64_t                    nowMs = 1000;
        std::vector<std::wstring>  drops;
        std::wstring               selected;


        MakeDragTree (tv, nowMs, drops);
        tv.SetOnSelect ([&selected] (const std::wstring & id) { selected = id; });

        tv.OnMouse (MakePress (DxuiMouseEventKind::Down, DxuiMouseButton::Left, 50, 25));
        Assert::IsFalse  (tv.IsDragging(), L"a press alone is a click");

        Assert::IsTrue   (tv.OnMouse (MakePress (DxuiMouseEventKind::Move, DxuiMouseButton::Left, 50, 90)), L"the move is the drag's");
        Assert::IsTrue   (tv.IsDragging());
        Assert::AreEqual (std::wstring (L"d1"), selected);
        Assert::AreEqual (3, tv.GetDropRow(), L"d3's computer, c2");
        Assert::IsNull   (tv.GetCursorForPoint (POINT { 50, 90 }));

        tv.OnMouse (MakePress (DxuiMouseEventKind::Move, DxuiMouseButton::Left, 50, 150));
        Assert::AreEqual (-1, tv.GetDropRow(), L"nothing below the rows");
        Assert::IsTrue   (tv.GetCursorForPoint (POINT { 50, 150 }) == IDC_NO);
    }


    //  A press on a row that can't be dragged never starts a drag.
    TEST_METHOD (Drag_RowThatCannotBeDragged_IsNeverPickedUp)
    {
        DxuiTreeView               tv;
        int64_t                    nowMs = 1000;
        std::vector<std::wstring>  drops;


        MakeDragTree (tv, nowMs, drops);

        tv.OnMouse (MakePress (DxuiMouseEventKind::Down, DxuiMouseButton::Left, 50, 5));
        tv.OnMouse (MakePress (DxuiMouseEventKind::Move, DxuiMouseButton::Left, 50, 90));
        Assert::IsFalse (tv.IsDragging());
    }


    //  The release drops the row on the place it lands, and the rows slide
    //  from where they were drawn: the dropped row from its copy under the
    //  pointer, the others from their old rows. The slides end after
    //  their time.
    TEST_METHOD (Drag_Release_DropsAndSlidesTheRows)
    {
        DxuiTreeView               tv;
        int64_t                    nowMs = 1000;
        std::vector<std::wstring>  drops;


        MakeDragTree (tv, nowMs, drops);

        tv.OnMouse (MakePress (DxuiMouseEventKind::Down, DxuiMouseButton::Left, 50, 25));
        tv.OnMouse (MakePress (DxuiMouseEventKind::Move, DxuiMouseButton::Left, 50, 90));
        Assert::IsTrue   (tv.OnMouse (MakePress (DxuiMouseEventKind::Up, DxuiMouseButton::Left, 50, 90)));

        Assert::IsFalse  (tv.IsDragging());
        Assert::AreEqual (size_t (1), drops.size());
        Assert::AreEqual (std::wstring (L"d1>c2"), drops[0]);
        Assert::IsTrue   (tv.IsSliding());

        //  d1 is row 3 now, at y 60. Its copy was at y 85: the pointer's 90
        //  less the 5 it was taken below its row's top.
        Assert::AreEqual (25L, tv.GetSlideOffset (tv.FindRowById (L"d1")).y);
        Assert::AreEqual (20L, tv.GetSlideOffset (tv.FindRowById (L"d2")).y, L"d2 moved up a row");
        Assert::AreEqual (0L,  tv.GetSlideOffset (tv.FindRowById (L"c1")).y);

        nowMs += 80;
        Assert::IsTrue   (tv.GetSlideOffset (tv.FindRowById (L"d2")).y > 0 && tv.GetSlideOffset (tv.FindRowById (L"d2")).y < 20, L"part way");

        nowMs += 80;
        Assert::IsFalse  (tv.IsSliding());
        Assert::AreEqual (0L, tv.GetSlideOffset (tv.FindRowById (L"d1")).y);
    }


    static std::wstring  Join (const std::vector<std::wstring> & ids)
    {
        std::wstring  text;



        for (const std::wstring & id : ids)
        {
            text += text.empty() ? id : L" " + id;
        }

        return text;
    }


    static void  Click (DxuiTreeView & tv, int row, bool ctrl = false, bool shift = false, DxuiMouseButton button = DxuiMouseButton::Left)
    {
        DxuiMouseEvent  ev = MakePress (DxuiMouseEventKind::Down, button, 50, row * 20 + 5);



        ev.ctrl  = ctrl;
        ev.shift = shift;
        tv.OnMouse (ev);

        ev.kind = DxuiMouseEventKind::Up;
        tv.OnMouse (ev);
    }


    //  Rows c1, d1, d2, c2, d3, where only the d rows can be selected with
    //  others.
    static void  MakeMarkTree (DxuiTreeView & tv, int64_t & nowMs, std::vector<std::wstring> & drops)
    {
        MakeDragTree (tv, nowMs, drops);

        tv.SetCanMark ([] (const std::wstring & id) { return id[0] == L'd'; });
    }


    TEST_METHOD (Mark_CtrlClick_AddsAndRemovesRowsAndLeavesTheHighlight)
    {
        DxuiTreeView               tv;
        int64_t                    nowMs = 1000;
        std::vector<std::wstring>  drops;
        std::vector<std::wstring>  selected;



        MakeMarkTree (tv, nowMs, drops);
        tv.SetOnSelect ([&selected] (const std::wstring & id) { selected.push_back (id); });

        Click (tv, 1);
        Click (tv, 4, true);
        Assert::AreEqual (std::wstring (L"d1 d3"), Join (tv.GetMarkedWith (L"d1")));
        Assert::AreEqual (std::wstring (L"d1 d3"), Join (tv.GetMarkedWith (L"d3")));
        Assert::AreEqual (std::wstring (L"d2"),    Join (tv.GetMarkedWith (L"d2")), L"a row that isn't selected is alone");
        Assert::AreEqual (std::wstring (L"d1"),    tv.GetHighlightedId());
        Assert::AreEqual (std::wstring (L"d1"),    Join (selected), L"the page doesn't change");

        Click (tv, 0, true);
        Assert::AreEqual (std::wstring (L"c1"), tv.GetHighlightedId(), L"a row that can't be selected with others is selected alone");
        Assert::AreEqual (std::wstring (L"d1"), Join (tv.GetMarkedWith (L"d1")));

        Click (tv, 1);
        Assert::AreEqual (std::wstring (L"d1"), Join (tv.GetMarkedWith (L"d1")), L"a click selects one row");

        Click (tv, 4, true);
        Click (tv, 1, true);
        Assert::AreEqual (std::wstring (L"d3"), Join (tv.GetMarkedWith (L"d3")));
        Assert::AreEqual (std::wstring (L"d3"), tv.GetHighlightedId(), L"the last one left");
    }


    TEST_METHOD (Mark_ShiftClickAndShiftArrows_SelectFromTheLastRowClicked)
    {
        DxuiTreeView               tv;
        int64_t                    nowMs = 1000;
        std::vector<std::wstring>  drops;



        MakeMarkTree (tv, nowMs, drops);

        Click (tv, 1);
        Click (tv, 4, false, true);
        Assert::AreEqual (std::wstring (L"d1 d2 d3"), Join (tv.GetMarkedWith (L"d1")), L"c2, between them, is left out");

        Click (tv, 2, false, true);
        Assert::AreEqual (std::wstring (L"d1 d2"), Join (tv.GetMarkedWith (L"d1")), L"from the same row again");

        Click (tv, 2);
        tv.SetFocused (true);
        Assert::IsTrue   (tv.OnKey (VK_UP, true));
        Assert::AreEqual (std::wstring (L"d1 d2"), Join (tv.GetMarkedWith (L"d1")));
        Assert::AreEqual (std::wstring (L"d1"), tv.GetHighlightedId());

        Assert::IsTrue   (tv.OnKey (VK_DOWN));
        Assert::AreEqual (std::wstring (L"d2"), Join (tv.GetMarkedWith (L"d2")), L"an arrow alone selects one row");
    }


    TEST_METHOD (Mark_RightClickAndDrag_AreForEverySelectedRow)
    {
        DxuiTreeView               tv;
        int64_t                    nowMs = 1000;
        std::vector<std::wstring>  drops;



        MakeMarkTree (tv, nowMs, drops);

        Click (tv, 1);
        Click (tv, 2, true);
        Click (tv, 2, false, false, DxuiMouseButton::Right);
        Assert::AreEqual (std::wstring (L"d1 d2"), Join (tv.GetMarkedWith (L"d2")), L"the menu is for both");

        tv.OnMouse (MakePress (DxuiMouseEventKind::Down, DxuiMouseButton::Left, 50, 45));
        tv.OnMouse (MakePress (DxuiMouseEventKind::Move, DxuiMouseButton::Left, 50, 90));
        Assert::IsTrue   (tv.IsDragging());
        Assert::AreEqual (std::wstring (L"d1 d2"), Join (tv.GetMarkedWith (L"d2")));
        tv.CancelDrag();

        Click (tv, 4, false, false, DxuiMouseButton::Right);
        Assert::AreEqual (std::wstring (L"d3"), Join (tv.GetMarkedWith (L"d3")), L"a right-click on another row selects it alone");
    }


    //  Escape puts the row back: nothing is dropped.
    TEST_METHOD (Drag_Escape_DropsNothing)
    {
        DxuiTreeView               tv;
        int64_t                    nowMs = 1000;
        std::vector<std::wstring>  drops;
        DxuiKeyEvent               escape;


        MakeDragTree (tv, nowMs, drops);
        escape.vk = VK_ESCAPE;

        tv.OnMouse (MakePress (DxuiMouseEventKind::Down, DxuiMouseButton::Left, 50, 25));
        tv.OnMouse (MakePress (DxuiMouseEventKind::Move, DxuiMouseButton::Left, 50, 90));
        Assert::IsTrue  (tv.OnKey (escape));
        Assert::IsFalse (tv.IsDragging());

        tv.OnMouse (MakePress (DxuiMouseEventKind::Up, DxuiMouseButton::Left, 50, 90));
        Assert::IsTrue  (drops.empty());
        Assert::AreEqual (-1, tv.GetDropRow());
    }


    //  With animations off, rows go straight to their places.
    TEST_METHOD (Drag_AnimationsOff_DoesNotSlide)
    {
        DxuiTreeView               tv;
        int64_t                    nowMs = 1000;
        std::vector<std::wstring>  drops;


        MakeDragTree (tv, nowMs, drops);
        tv.SetAnimationsEnabled (false);

        tv.OnMouse (MakePress (DxuiMouseEventKind::Down, DxuiMouseButton::Left, 50, 25));
        tv.OnMouse (MakePress (DxuiMouseEventKind::Move, DxuiMouseButton::Left, 50, 90));
        tv.OnMouse (MakePress (DxuiMouseEventKind::Up, DxuiMouseButton::Left, 50, 90));

        Assert::AreEqual (size_t (1), drops.size());
        Assert::IsFalse  (tv.IsSliding());
        Assert::AreEqual (0L, tv.GetSlideOffset (tv.FindRowById (L"d1")).y);
    }
};