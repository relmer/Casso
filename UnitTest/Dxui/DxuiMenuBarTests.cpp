#include "Pch.h"

#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"
#include "MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiMenuBarTests
//
//  The menu bar's state machine: opening, switching, dismissing, and keyboard
//  navigation.
//
//  Driven through the plain-coordinate handlers rather than framework events,
//  which is why the bar's interaction logic is testable at all -- no window,
//  no popup host, no device.
//
//  The two numbering schemes get specific attention: the submenu vector holds
//  separators while every index the bar deals in counts only selectable rows,
//  so a hit test or a keyboard move that used the raw index would land one row
//  off after the first separator.
//
//  Mnemonic parsing is covered here too, since the ampersand is stripped for
//  display and its position drives the underline -- and both must agree.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiMenuBarTests)
{
public:

    static constexpr int   s_kStripX            = 0;
    static constexpr int   s_kStripY            = 32;
    static constexpr int   s_kStripWidth        = 800;
    static constexpr int   s_kResizedStripWidth = 1600;
    static constexpr UINT  s_kTestDpi           = 96;


    //  One command per row, shared with the bar's item lists. A checkable
    //  row is one whose command supplies a checked functor.
    std::vector<std::shared_ptr<DxuiCommand>>  m_commands;

    std::shared_ptr<const DxuiCommand>  Cmd (const wchar_t *         label,
                                             const wchar_t *         accel,
                                             std::function<void()>   dispatch  = nullptr,
                                             std::function<bool()>   isChecked = nullptr,
                                             bool                    enabled   = true)
    {
        std::shared_ptr<DxuiCommand>  cmd = std::make_shared<DxuiCommand>();



        cmd->label       = label;
        cmd->accelerator = accel;
        cmd->dispatch    = std::move (dispatch);
        cmd->isChecked   = std::move (isChecked);

        if (!enabled)
        {
            cmd->isEnabled = [] () { return false; };
        }

        m_commands.push_back (std::move (cmd));
        return m_commands.back();
    }

    DxuiPopupMenuItem  Row (std::shared_ptr<const DxuiCommand> cmd) { return DxuiPopupMenuItem::ForCommand (std::move (cmd)); }
    DxuiPopupMenuItem  Sep()                                       { return DxuiPopupMenuItem::ForSeparator();              }


    std::vector<DxuiMenuBarItem>  MakeTestItems()
    {
        std::vector<DxuiMenuBarItem>  items;



        items.push_back ({ L"&File", 0, {
            Row (Cmd (L"&New",     L"Ctrl+N")),
            Row (Cmd (L"&Open",    L"Ctrl+O")),
            Sep(),
            Row (Cmd (L"E&xit",    L"")),
        } });
        items.push_back ({ L"&Edit", 0, {
            Row (Cmd (L"&Cut",     L"Ctrl+X")),
            Row (Cmd (L"C&opy",    L"Ctrl+C")),
            Row (Cmd (L"&Paste",   L"Ctrl+V", nullptr, nullptr, false)),
        } });
        items.push_back ({ L"&View", 0, {
            Row (Cmd (L"&Toolbar", L"", nullptr, [] () { return false; })),
            Row (Cmd (L"&Status",  L"", nullptr, [] () { return false; })),
        } });
        return items;
    }

    TEST_METHOD (SetItems_AutoDerivesAltLetterFromAmpersand)
    {
        DxuiMenuBar                   bar;
        std::vector<DxuiMenuBarItem>  items = MakeTestItems();


        bar.SetItems (std::move (items));

        Assert::AreEqual (3, bar.GetMenuCount());
        Assert::IsFalse (bar.IsOpen());
        Assert::AreEqual (-1, bar.OpenIndex());
    }


    TEST_METHOD (HandleAltKey_OpensMatchingMenu)
    {
        DxuiMenuBar  bar;


        bar.SetItems (MakeTestItems());

        Assert::IsTrue  (bar.HandleAltKey (L'f'));
        Assert::IsTrue  (bar.IsOpen());
        Assert::AreEqual (0, bar.OpenIndex());
        Assert::IsTrue  (bar.IsOpenByKeyboard());
    }


    TEST_METHOD (HandleAltKey_UpperCaseAlsoMatches)
    {
        DxuiMenuBar  bar;


        bar.SetItems (MakeTestItems());

        Assert::IsTrue  (bar.HandleAltKey (L'E'));
        Assert::AreEqual (1, bar.OpenIndex());
    }


    TEST_METHOD (HandleAltKey_NoMatchReturnsFalse)
    {
        DxuiMenuBar  bar;


        bar.SetItems (MakeTestItems());

        Assert::IsFalse (bar.HandleAltKey (L'q'));
        Assert::IsFalse (bar.IsOpen());
    }


    TEST_METHOD (HoverAfterClick_OpensAdjacentMenuWithoutClick)
    {
        DxuiMenuBar           bar;
        MockDxuiTextRenderer  text;
        RECT                  fileTitle = {};
        RECT                  editTitle = {};


        bar.SetItems (MakeTestItems());
        bar.Layout (s_kStripX, s_kStripY, s_kStripWidth, 96, &text);

        fileTitle = bar.GetMenuRect (0);
        editTitle = bar.GetMenuRect (1);

        // First click opens File.
        Assert::IsTrue (bar.HandleMouseDown ((fileTitle.left + fileTitle.right) / 2,
                                             (fileTitle.top  + fileTitle.bottom) / 2));
        Assert::AreEqual (0, bar.OpenIndex());

        // Hovering Edit (without clicking) swaps the active submenu.
        Assert::IsTrue (bar.HandleMouseMove ((editTitle.left + editTitle.right) / 2,
                                             (editTitle.top  + editTitle.bottom) / 2));
        Assert::AreEqual (1, bar.OpenIndex());
        Assert::IsTrue  (bar.IsOpen());
    }


    TEST_METHOD (HoverWithoutClick_DoesNotOpen)
    {
        DxuiMenuBar           bar;
        MockDxuiTextRenderer  text;
        RECT                  fileTitle = {};


        bar.SetItems (MakeTestItems());
        bar.Layout (s_kStripX, s_kStripY, s_kStripWidth, s_kTestDpi, &text);

        fileTitle = bar.GetMenuRect (0);

        bar.HandleMouseMove ((fileTitle.left + fileTitle.right) / 2,
                             (fileTitle.top  + fileTitle.bottom) / 2);

        Assert::AreEqual (0, bar.GetHoverIndex());
        Assert::IsFalse (bar.IsOpen());
    }


    TEST_METHOD (MouseLeave_ClearsHoveredMenuTitle)
    {
        DxuiMenuBar           bar;
        MockDxuiTextRenderer  text;
        RECT                  fileTitle = {};


        bar.SetItems (MakeTestItems());
        bar.Layout (s_kStripX, s_kStripY, s_kStripWidth, 96, &text);

        fileTitle = bar.GetMenuRect (0);

        bar.HandleMouseMove ((fileTitle.left + fileTitle.right) / 2,
                             (fileTitle.top  + fileTitle.bottom) / 2);
        Assert::AreEqual (0, bar.GetHoverIndex());

        bar.ClearHover();

        Assert::AreEqual (-1, bar.GetHoverIndex());
    }


    TEST_METHOD (Layout_WithDifferentWidths_PreservesInterItemSpacing)
    {
        DxuiMenuBar           bar;
        MockDxuiTextRenderer  text;
        RECT                  firstFile     = {};
        RECT                  firstEdit     = {};
        RECT                  secondFile    = {};
        RECT                  secondEdit    = {};
        RECT                  resizedBounds = { s_kStripX, s_kStripY, s_kResizedStripWidth, s_kStripY };
        DxuiDpiScaler         scaler;
        int                   firstGap      = 0;
        int                   secondGap     = 0;
        int                   firstAdvance  = 0;
        int                   secondAdvance = 0;


        bar.SetItems (MakeTestItems());
        text.SetCannedMetrics (L"File", { 64, 16 });
        text.SetCannedMetrics (L"Edit", { 52, 16 });
        bar.Layout (s_kStripX, s_kStripY, s_kStripWidth, s_kTestDpi, &text);
        firstFile = bar.GetMenuRect (0);
        firstEdit = bar.GetMenuRect (1);
        firstGap = firstEdit.left - firstFile.right;
        firstAdvance = firstEdit.left - firstFile.left;

        scaler.SetDpi (s_kTestDpi);
        bar.Layout (resizedBounds, scaler);
        secondFile = bar.GetMenuRect (0);
        secondEdit = bar.GetMenuRect (1);
        secondGap = secondEdit.left - secondFile.right;
        secondAdvance = secondEdit.left - secondFile.left;

        Assert::AreEqual (firstGap, secondGap);
        Assert::AreEqual (firstAdvance, secondAdvance);
    }


    TEST_METHOD (MenuStripContentWidthPx_IsLastTitleRightEdge)
    {
        DxuiMenuBar           bar;
        MockDxuiTextRenderer  text;
        int                   lastRight = 0;


        bar.SetItems (MakeTestItems());

        // Nothing is laid out yet, so there is no strip content to keep on
        // the strip.
        Assert::AreEqual (0, bar.GetMenuStripContentWidthPx());

        bar.Layout (s_kStripX, s_kStripY, s_kStripWidth, s_kTestDpi, &text);

        // The reported width is the right edge of the last title -- the
        // minimum client width that keeps every title on the strip.
        lastRight = bar.GetMenuRect (bar.GetMenuCount() - 1).right;
        Assert::IsTrue   (lastRight > 0);
        Assert::AreEqual (lastRight, bar.GetMenuStripContentWidthPx());
    }


    TEST_METHOD (ArrowRight_AdvancesActiveMenu)
    {
        DxuiMenuBar  bar;


        bar.SetItems (MakeTestItems());
        bar.Open (0, true);

        Assert::IsTrue (bar.HandleKey (VK_RIGHT));
        Assert::AreEqual (1, bar.OpenIndex());
        Assert::IsTrue (bar.HandleKey (VK_RIGHT));
        Assert::AreEqual (2, bar.OpenIndex());
        // Wraps around.
        Assert::IsTrue (bar.HandleKey (VK_RIGHT));
        Assert::AreEqual (0, bar.OpenIndex());
    }


    TEST_METHOD (ArrowLeft_RetreatsActiveMenu)
    {
        DxuiMenuBar  bar;


        bar.SetItems (MakeTestItems());
        bar.Open (0, true);

        // Wraps to last.
        Assert::IsTrue (bar.HandleKey (VK_LEFT));
        Assert::AreEqual (2, bar.OpenIndex());
        Assert::IsTrue (bar.HandleKey (VK_LEFT));
        Assert::AreEqual (1, bar.OpenIndex());
    }


    TEST_METHOD (ArrowDownUp_MovesHighlightSkippingSeparators)
    {
        DxuiMenuBar  bar;


        bar.SetItems (MakeTestItems());
        bar.Open (0, true);

        // File has rows: New (0), Open (1), [separator], Exit (2). Highlight starts at 0.
        Assert::AreEqual (0, bar.GetHighlightIndex());
        Assert::IsTrue   (bar.HandleKey (VK_DOWN));
        Assert::AreEqual (1, bar.GetHighlightIndex());
        Assert::IsTrue   (bar.HandleKey (VK_DOWN));
        Assert::AreEqual (2, bar.GetHighlightIndex());
        // Down again wraps to row 0.
        Assert::IsTrue   (bar.HandleKey (VK_DOWN));
        Assert::AreEqual (0, bar.GetHighlightIndex());
        // Up wraps backwards.
        Assert::IsTrue   (bar.HandleKey (VK_UP));
        Assert::AreEqual (2, bar.GetHighlightIndex());
    }


    TEST_METHOD (ArrowDown_SkipsDisabledRow)
    {
        DxuiMenuBar  bar;


        bar.SetItems (MakeTestItems());
        bar.Open (1, true);    // Edit menu: Cut(0), Copy(1), Paste(2 disabled)

        Assert::AreEqual (0, bar.GetHighlightIndex());
        Assert::IsTrue   (bar.HandleKey (VK_DOWN));
        Assert::AreEqual (1, bar.GetHighlightIndex());
        // Skip disabled Paste and wrap to Cut.
        Assert::IsTrue   (bar.HandleKey (VK_DOWN));
        Assert::AreEqual (0, bar.GetHighlightIndex());
    }


    TEST_METHOD (Escape_DismissesAndReturnsFocusable)
    {
        DxuiMenuBar  bar;


        bar.SetItems (MakeTestItems());
        bar.Open (1, true);

        Assert::IsTrue (bar.IsOpen());
        Assert::IsTrue (bar.HandleKey (VK_ESCAPE));
        Assert::IsFalse (bar.IsOpen());
        Assert::AreEqual (-1, bar.OpenIndex());

        // Caller can re-establish keyboard focus on the strip via SetFocusedMenu;
        // verify that the menu bar accepts a focus-only state without re-opening.
        bar.SetFocusedMenu (1);
        Assert::IsTrue  (bar.HasFocus());
        Assert::AreEqual (1, bar.GetFocusedMenu());
        Assert::IsFalse (bar.IsOpen());
    }


    //  A menu opened for display only ends that way when it closes, so the
    //  user's next open takes the pointer.
    TEST_METHOD (OpenForDisplay_EndsAtTheClose)
    {
        DxuiMenuBar  bar;


        bar.SetItems (MakeTestItems());
        bar.OpenForDisplay (1);

        Assert::IsTrue  (bar.IsOpen());
        Assert::IsTrue  (bar.IsOpenForDisplay());

        bar.Close();
        bar.Open (1, false);

        Assert::IsTrue  (bar.IsOpen());
        Assert::IsFalse (bar.IsOpenForDisplay());
    }


    TEST_METHOD (Enter_DispatchesHighlightedRowAndCloses)
    {
        DxuiMenuBar                   bar;
        std::vector<DxuiMenuBarItem>  items;
        int                           dispatched = 0;


        items.push_back ({ L"&Run", 0, {
            Row (Cmd (L"&Go", L"", [&] { dispatched = 42; })),
        } });
        bar.SetItems (std::move (items));
        bar.Open (0, true);

        Assert::IsTrue (bar.HandleKey (VK_RETURN));
        Assert::AreEqual (42, dispatched);
        Assert::IsFalse (bar.IsOpen());
    }


    TEST_METHOD (CheckQuery_RendersCheckGlyphWhenTrue)
    {
        DxuiMenuBar                   bar;
        MockDxuiPainter               painter;
        MockDxuiTextRenderer          text;
        MockDxuiTheme                 theme;
        std::vector<DxuiMenuBarItem>  items;
        bool                          isChecked  = true;
        bool                          foundCheck = false;


        items.push_back ({ L"&View", 0, {
            Row (Cmd (L"&Toolbar", L"", nullptr, [&] { return isChecked; })),
        } });
        bar.SetItems (std::move (items));
        bar.Layout (s_kStripX, s_kStripY, s_kStripWidth, 96, &text);
        bar.Open (0, true);
        bar.PaintDropdown (painter, text, theme, 96);

        // Look for a DrawString carrying the check glyph (U+2713).
        for (const RecordedTextCall & call : text.Calls())
        {
            if (call.kind == RecordedTextKind::DrawString && call.text == L"\u2713")
            {
                foundCheck = true;
                break;
            }
        }

        Assert::IsTrue (foundCheck);

        // Now flip the query to false; the glyph must NOT be drawn.
        isChecked = false;
        text.Reset();
        bar.PaintDropdown (painter, text, theme, 96);
        for (const RecordedTextCall & call : text.Calls())
        {
            Assert::IsFalse (call.kind == RecordedTextKind::DrawString && call.text == L"\u2713");
        }
    }


    TEST_METHOD (DisabledItem_DoesNotDispatchOnEnter)
    {
        DxuiMenuBar                   bar;
        std::vector<DxuiMenuBarItem>  items;
        int                           dispatched = 0;


        items.push_back ({ L"&File", 0, {
            Row (Cmd (L"&Disabled", L"", [&] { dispatched++; }, nullptr, false)),
        } });
        bar.SetItems (std::move (items));
        bar.Open (0, true);

        // FirstEnabledRow lands on the first non-separator row even if disabled,
        // because there are no enabled rows; Enter must still be a no-op.
        Assert::IsFalse (bar.HandleKey (VK_RETURN));
        Assert::AreEqual (0, dispatched);
        Assert::IsTrue (bar.IsOpen());     // not closed
    }


    TEST_METHOD (Separator_NotClickableAndNotHittable)
    {
        DxuiMenuBar           bar;
        MockDxuiTextRenderer  text;
        int                   dispatched  = 0;
        RECT                  dd          = {};
        int                   newCenterY  = 0;
        int                   sepCenterY  = 0;
        int                   exitCenterY = 0;


        std::vector<DxuiMenuBarItem>  items;
        items.push_back ({ L"&File", 0, {
            Row (Cmd (L"&New",  L"", [&] { dispatched++; })),
            Sep(),
            Row (Cmd (L"E&xit", L"", [&] { dispatched++; })),
        } });
        bar.SetItems (std::move (items));
        bar.Layout (s_kStripX, s_kStripY, s_kStripWidth, 96, &text);
        bar.Open (0, true);

        dd = bar.GetDropdownRect();

        // The separator occupies the band between New and Exit. The bands come
        // from the metrics the bar was laid out with -- it was laid out at 96
        // dpi above, so these are the same numbers it used. Hard-coded row and
        // separator heights here were stale the moment the menu was resized.
        {
            DxuiMenuMetrics  m    = DxuiMenuMetrics::FromSystem (96);
            int              rowH = m.rowHeightPx;
            int              sepH = m.separatorHeightPx;

            newCenterY  = dd.top + rowH / 2;
            sepCenterY  = dd.top + rowH + sepH / 2;
            exitCenterY = dd.top + rowH + sepH + rowH / 2;
        }

        Assert::IsTrue (bar.HandleMouseUp ((dd.left + dd.right) / 2, newCenterY));
        Assert::AreEqual (1, dispatched);

        bar.Open (0, true);
        Assert::IsFalse (bar.HandleMouseUp ((dd.left + dd.right) / 2, sepCenterY));
        Assert::AreEqual (1, dispatched);     // unchanged

        // Exit row still works.
        Assert::IsTrue (bar.HandleMouseUp ((dd.left + dd.right) / 2, exitCenterY));
        Assert::AreEqual (2, dispatched);
    }


    TEST_METHOD (Separator_PaintedAsDivider)
    {
        DxuiMenuBar           bar;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        bool                  foundDivider = false;


        bar.SetItems (MakeTestItems());
        bar.Layout (s_kStripX, s_kStripY, s_kStripWidth, 96, &text);
        bar.Open (0, true);
        bar.PaintDropdown (painter, text, theme, 96);

        // A separator paints a divider-colored FillRect with very thin height (~1 dip).
        for (const RecordedPaintCall & call : painter.Calls())
        {
            if (call.kind == RecordedPaintKind::FillRect &&
                call.argb == MockDxuiTheme::s_kDivider &&
                call.height <= 2.0f)
            {
                foundDivider = true;
                break;
            }
        }

        Assert::IsTrue (foundDivider);
    }


    TEST_METHOD (Layout_UsesMeasuredTextWidthAndConsistentGap)
    {
        DxuiMenuBar                   bar;
        MockDxuiTextRenderer          text;
        std::vector<DxuiMenuBarItem>  items;
        RECT                          shortTitle = {};
        RECT                          longTitle  = {};


        items.push_back ({ L"&A", 0, {} });
        items.push_back ({ L"&LongLabel", 0, {} });
        text.SetCannedMetrics (L"A",         SIZE { 10, 16 });
        text.SetCannedMetrics (L"LongLabel", SIZE { 80, 16 });

        bar.SetItems (std::move (items));
        bar.Layout (s_kStripX, s_kStripY, s_kStripWidth, 96, &text);

        shortTitle = bar.GetMenuRect (0);
        longTitle = bar.GetMenuRect (1);

        Assert::IsTrue ((longTitle.right - longTitle.left) > (shortTitle.right - shortTitle.left));
        Assert::AreEqual ((LONG) 4, longTitle.left - shortTitle.right);
    }



    //
    //  Regression: menu item widths are cached after a successful
    //  measurement and reused when a later Layout (e.g. a window
    //  resize) measures zero width. Without the cache the second
    //  Layout would collapse every item onto the cramped fallback
    //  width, jamming the strip.
    //
    TEST_METHOD (Layout_ReusesCachedWidth_WhenRemeasureReturnsZero)
    {
        DxuiMenuBar                   bar;
        MockDxuiTextRenderer          text;
        std::vector<DxuiMenuBarItem>  items;
        RECT                          shortFirst  = {};
        RECT                          longFirst   = {};
        RECT                          shortSecond = {};
        RECT                          longSecond  = {};


        items.push_back ({ L"&A", 0, {} });
        items.push_back ({ L"&LongLabel", 0, {} });
        text.SetCannedMetrics (L"A",         SIZE { 10, 16 });
        text.SetCannedMetrics (L"LongLabel", SIZE { 80, 16 });

        bar.SetItems (std::move (items));

        // First pass measures successfully and caches the widths.
        bar.Layout (s_kStripX, s_kStripY, s_kStripWidth, 96, &text);

        shortFirst = bar.GetMenuRect (0);
        longFirst = bar.GetMenuRect (1);

        // Second pass (simulating resize) measures zero width. The
        // cached widths must be reused, so the rects are unchanged.
        text.SetMeasureReturnsZero (true);
        bar.Layout (s_kStripX, s_kStripY, s_kStripWidth, 96, &text);

        shortSecond = bar.GetMenuRect (0);
        longSecond = bar.GetMenuRect (1);

        Assert::AreEqual (shortFirst.right - shortFirst.left, shortSecond.right - shortSecond.left);
        Assert::AreEqual (longFirst.right  - longFirst.left,  longSecond.right  - longSecond.left);
        Assert::IsTrue ((longSecond.right - longSecond.left) > (shortSecond.right - shortSecond.left));
    }


    TEST_METHOD (ClickOutsideOpenMenu_DismissesMenu)
    {
        DxuiMenuBar           bar;
        MockDxuiTextRenderer  text;


        bar.SetItems (MakeTestItems());
        bar.Layout (s_kStripX, s_kStripY, s_kStripWidth, 96, &text);
        bar.Open (0, false);

        // Click far below the dropdown.
        Assert::IsFalse (bar.HandleMouseDown (s_kStripWidth - 1, 4000));
        Assert::IsFalse (bar.IsOpen());
    }


    TEST_METHOD (ClickSameTitleAgain_DismissesMenu)
    {
        DxuiMenuBar           bar;
        MockDxuiTextRenderer  text;
        RECT                  fileTitle = {};
        int                   cx        = 0;
        int                   cy        = 0;


        bar.SetItems (MakeTestItems());
        bar.Layout (s_kStripX, s_kStripY, s_kStripWidth, 96, &text);

        fileTitle = bar.GetMenuRect (0);
        cx = (fileTitle.left + fileTitle.right) / 2;
        cy = (fileTitle.top  + fileTitle.bottom) / 2;

        Assert::IsTrue (bar.HandleMouseDown (cx, cy));
        Assert::IsTrue (bar.IsOpen());
        Assert::IsTrue (bar.HandleMouseDown (cx, cy));
        Assert::IsFalse (bar.IsOpen());
    }


    TEST_METHOD (SubmenuMnemonic_DispatchesAndCloses)
    {
        DxuiMenuBar                   bar;
        std::vector<DxuiMenuBarItem>  items;
        int                           dispatched = 0;


        items.push_back ({ L"&File", 0, {
            Row (Cmd (L"&New",  L"", [&] { dispatched = 1; })),
            Row (Cmd (L"&Open", L"", [&] { dispatched = 2; })),
        } });
        bar.SetItems (std::move (items));
        bar.Open (0, true);

        // 'O' should dispatch Open and close.
        Assert::IsTrue (bar.HandleKey ((WPARAM) 'O'));
        Assert::AreEqual (2, dispatched);
        Assert::IsFalse (bar.IsOpen());
    }


    //  File: New, a Recent submenu of two rows, Exit. Edit: Cut.
    std::vector<DxuiMenuBarItem>  MakeItemsWithSubmenu (int & outDispatched)
    {
        std::vector<DxuiMenuBarItem>    items;
        std::vector<DxuiPopupMenuItem>  recent = { Row (Cmd (L"First, drive &1", L"", [&outDispatched] { outDispatched = 1; })),
                                                   Row (Cmd (L"&Second",         L"", [&outDispatched] { outDispatched = 2; })) };



        items.push_back ({ L"&File", 0, {
            Row (Cmd (L"&New", L"", [&outDispatched] { outDispatched = 10; })),
            DxuiPopupMenuItem::ForSubmenu (Cmd (L"&Recent", L""), std::move (recent)),
            Row (Cmd (L"E&xit", L"", [&outDispatched] { outDispatched = 11; })),
        } });
        items.push_back ({ L"&Edit", 0, { Row (Cmd (L"&Cut", L"")) } });

        return items;
    }


    TEST_METHOD (Submenu_RightOpensItAndLeftClosesOnlyIt)
    {
        DxuiMenuBar  bar;
        int          dispatched = 0;



        bar.SetItems (MakeItemsWithSubmenu (dispatched));
        bar.Open (0, true);

        Assert::IsTrue (bar.HandleKey (VK_DOWN));
        Assert::IsTrue (bar.HandleKey (VK_RIGHT));
        Assert::AreEqual (0, bar.OpenIndex(), L"Right on the submenu's row stays in the menu");

        Assert::IsTrue (bar.HandleKey (VK_DOWN));
        Assert::IsTrue (bar.HandleKey (VK_RETURN));
        Assert::AreEqual (2, dispatched, L"Down moved inside the submenu");
        Assert::IsFalse (bar.IsOpen());

        bar.Open (0, true);
        bar.HandleKey (VK_DOWN);
        bar.HandleKey (VK_RETURN);
        Assert::IsTrue (bar.HandleKey (VK_LEFT));
        Assert::AreEqual (0, bar.OpenIndex(), L"Left closes the submenu that Enter opened");
        Assert::AreEqual (1, bar.GetHighlightIndex());

        Assert::IsTrue (bar.HandleKey (VK_LEFT));
        Assert::AreEqual (1, bar.OpenIndex(), L"and with it closed, swaps menus");
    }


    TEST_METHOD (Submenu_RightInsideItSwapsToTheNextMenu)
    {
        DxuiMenuBar  bar;
        int          dispatched = 0;



        bar.SetItems (MakeItemsWithSubmenu (dispatched));
        bar.Open (0, true);
        bar.HandleKey (VK_DOWN);
        bar.HandleKey (VK_RIGHT);

        Assert::IsTrue (bar.HandleKey (VK_RIGHT));
        Assert::AreEqual (1, bar.OpenIndex());
    }


    TEST_METHOD (Submenu_EscapeClosesOneLevelAndF10ClosesAll)
    {
        DxuiMenuBar  bar;
        int          dispatched = 0;



        bar.SetItems (MakeItemsWithSubmenu (dispatched));
        bar.Open (0, true);
        bar.HandleKey (VK_DOWN);
        bar.HandleKey (VK_RIGHT);

        Assert::IsTrue (bar.HandleKey (VK_ESCAPE));
        Assert::IsTrue (bar.IsOpen());
        Assert::IsTrue (bar.HandleKey (VK_ESCAPE));
        Assert::IsFalse (bar.IsOpen());

        bar.Open (0, true);
        bar.HandleKey (VK_DOWN);
        bar.HandleKey (VK_RIGHT);
        Assert::IsTrue (bar.HandleKey (VK_F10));
        Assert::IsFalse (bar.IsOpen());
    }


    TEST_METHOD (Submenu_AccessKeysActInTheInnermostMenu)
    {
        DxuiMenuBar  bar;
        int          dispatched = 0;



        bar.SetItems (MakeItemsWithSubmenu (dispatched));
        bar.Open (0, true);

        Assert::IsTrue (bar.HandleKey ((WPARAM) 'R'));
        Assert::IsTrue (bar.IsOpen(), L"R opens the submenu");
        Assert::IsFalse (bar.HandleKey ((WPARAM) 'X'), L"X is a row of the menu, not of the submenu");
        Assert::IsTrue (bar.HandleKey ((WPARAM) '1'), L"a digit is an access key too");
        Assert::AreEqual (1, dispatched);
        Assert::IsFalse (bar.IsOpen());
    }


    TEST_METHOD (HiddenRows_DoNotShiftKeys)
    {
        // Hidden rows are dropped from the popup, so its row indices differ
        // from the item list's.
        DxuiMenuBar                   bar;
        std::vector<DxuiMenuBarItem>  items;
        std::shared_ptr<DxuiCommand>  hidden     = std::make_shared<DxuiCommand>();
        int                           dispatched = 0;



        hidden->label     = L"&Hidden";
        hidden->dispatch  = [&] { dispatched = 1; };
        hidden->isVisible = [] () { return false; };

        items.push_back ({ L"&File", 0, {
            Row (hidden),
            Row (Cmd (L"&Open", L"", [&] { dispatched = 2; })),
            Row (Cmd (L"&Save", L"", nullptr, nullptr, false)),
            Row (Cmd (L"E&xit", L"", [&] { dispatched = 3; })),
        } });
        bar.SetItems (std::move (items));

        bar.Open (0, true);
        Assert::IsFalse (bar.HandleKey ((WPARAM) 'H'), L"a hidden row has no key");
        Assert::IsTrue (bar.HandleKey ((WPARAM) 'O'));
        Assert::AreEqual (2, dispatched);

        bar.Open (0, true);
        bar.HandleKey (VK_DOWN);
        Assert::IsTrue (bar.HandleKey (VK_RETURN));
        Assert::AreEqual (3, dispatched);
    }


    TEST_METHOD (RowBuilder_RunsEachTimeTheMenuOpens)
    {
        DxuiMenuBar  bar;
        int          built      = 0;
        int          dispatched = 0;



        bar.SetItems (MakeTestItems());
        bar.SetRowBuilder (1, [&] ()
        {
            built++;
            return std::vector<DxuiPopupMenuItem> { Row (Cmd (L"&Built", L"", [&dispatched, built] { dispatched = built; })) };
        });
        Assert::AreEqual (0, built);

        bar.Open (1, true);
        bar.Open (1, true);
        Assert::AreEqual (1, built, L"an open menu isn't built again");

        bar.Open (0, true);
        bar.Open (1, true);
        Assert::AreEqual (2, built);
        Assert::IsTrue (bar.HandleKey ((WPARAM) 'B'));
        Assert::AreEqual (2, dispatched);
    }
};

