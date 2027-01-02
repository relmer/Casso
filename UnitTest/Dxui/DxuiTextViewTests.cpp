#include "Pch.h"

#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"
#include "MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextViewTests
//
//  Columns, the hanging indent of a wrapped last cell, character selection
//  across cells and rows, and scrolling. Cells are 8 by 16 pixels at 96 DPI,
//  inside a 6-pixel pad.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiTextViewTests)
{
public:

    static DxuiTextView::Row  MakeRow (std::vector<std::wstring> cells, bool warning = false)
    {
        DxuiTextView::Row  row;

        row.cells   = std::move (cells);
        row.warning = warning;

        return row;
    }


    static void  LayOut (DxuiTextView & view, LONG width, LONG height)
    {
        DxuiDpiScaler  scaler;

        scaler.SetDpi (96);
        view.SetCellSize (8, 16);
        view.Layout (RECT { 0, 0, width, height }, scaler);
    }


    static void  Mouse (DxuiTextView & view, DxuiMouseEventKind kind, int x, int y)
    {
        DxuiMouseEvent  ev;

        ev.kind        = kind;
        ev.button      = DxuiMouseButton::Left;
        ev.positionDip = POINT { x, y };

        view.OnMouse (ev);
    }


    TEST_METHOD (LastCell_WrapsAtASpaceUnderItsOwnFirstCharacter)
    {
        DxuiTextView  view;

        LayOut (view, 12 + 16 * 8, 400);
        view.SetRows ({ MakeRow ({ L"10", L"PRINT AAAA BBBB CCCC" }) });

        Assert::AreEqual (2, view.GetLineCount(), L"Sixteen columns less the number and its gap leave twelve, so the statement wraps once");

        //  The second line's fifth column is the first character after the
        //  number's column and gap, which is where the wrapped run begins.
        Assert::AreEqual (14, view.HitTest (POINT { 6 + 4 * 8, 6 + 16 + 4 }).offset,
            L"and the wrapped run starts with BBBB, under the P of PRINT");
    }


    //  A view has no lines until it has a cell size.
    TEST_METHOD (LineRow_OfALineNotLaidOut_IsMinusOne)
    {
        DxuiTextView  view;

        view.SetRows ({ MakeRow ({ L"above" }), MakeRow ({ L"below" }) });

        Assert::AreEqual (0,  view.GetLineCount());
        Assert::AreEqual (-1, view.GetLineRow (0));

        LayOut (view, 400, 400);

        Assert::AreEqual (1,  view.GetLineRow (1));
        Assert::AreEqual (-1, view.GetLineRow (2));
        Assert::AreEqual (-1, view.GetLineRow (-1));
    }


    //  A picture row is as many lines as the picture is tall, and the picture
    //  is drawn once, a pixel a DIP.
    TEST_METHOD (Picture_TakesTheLinesOfItsHeightAndIsDrawnOnce)
    {
        DxuiTextView          view;
        DxuiTextView::Row     row     = MakeRow ({ L"" });
        auto                  picture = std::make_shared<DxuiTextView::Picture>();
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        int                   drawn   = 0;

        picture->bgra.assign (10 * 40, 0xFF336699);
        picture->width  = 10;
        picture->height = 40;
        row.picture     = picture;

        LayOut (view, 400, 400);
        view.SetRows ({ MakeRow ({ L"above" }), row, MakeRow ({ L"below" }) });

        Assert::AreEqual (5, view.GetLineCount(), L"a line above, three for 40 pixels of 16-pixel lines, and one below");

        view.Paint (painter, text, theme);

        for (const RecordedTextCall & call : text.Calls())
        {
            drawn += (call.kind == RecordedTextKind::DrawFramebuffer) ? 1 : 0;
        }

        Assert::AreEqual (1,  drawn);
        Assert::AreEqual (10, text.GetLastFramebufferWidth());
    }


    //  A row's wrap indent starts each wrapped line that many characters past
    //  the last cell's first, as source code wraps under its operand.
    TEST_METHOD (WrapIndent_StartsAWrappedLinePastTheCellsFirstCharacter)
    {
        DxuiTextView       view;
        DxuiTextView::Row  row = MakeRow ({ L"10", L"X LDA AAAA BBBB" });

        row.wrapIndent = 6;

        LayOut (view, 12 + 16 * 8, 400);
        view.SetRows ({ row });

        Assert::AreEqual (2, view.GetLineCount());
        Assert::AreEqual (14, view.HitTest (POINT { 6 + 10 * 8, 6 + 16 + 4 }).offset, L"BBBB starts under the first A");
        Assert::AreEqual (15, view.HitTest (POINT { 6 + 11 * 8, 6 + 16 + 4 }).offset);
    }


    //  A row with a wrap indent continues its last cell that many characters
    //  in, so a help row's description wraps under itself.
    TEST_METHOD (WrapIndent_StartsEachWrappedLineThatFarIn)
    {
        DxuiTextView        view;
        DxuiTextView::Row   row  = MakeRow ({ L"SYN   AAAA BBBB CCCC" });



        row.wrapIndent = 6;

        LayOut (view, 12 + 16 * 8, 400);
        view.SetRows ({ row });

        Assert::AreEqual (2, view.GetLineCount(), L"sixteen columns, so the row wraps once");
        Assert::AreEqual (16, view.HitTest (POINT { 6 + 6 * 8, 6 + 16 + 4 }).offset,
            L"the wrapped line starts six columns in, with CCCC under AAAA");
    }


    //  An inverse span is filled with its color, and its characters are drawn
    //  in the background color over the fill.
    //  A rule in a row shorter than a line of text is drawn inside that row,
    //  clear of the text above and below it.
    TEST_METHOD (Rule_IsDrawnInsideItsShortRow)
    {
        DxuiTextView           view;
        DxuiTextView::Row      rule    = MakeRow ({ L"" });
        MockDxuiPainter        painter;
        MockDxuiTextRenderer   text;
        MockDxuiTheme          theme;
        float                  above   = -1.0f;
        float                  below   = -1.0f;
        float                  top     = -1.0f;
        float                  height  = 0.0f;
        int                    drawn   = 0;

        rule.height = 0.75f;
        rule.rule   = true;

        LayOut (view, 400, 400);
        view.SetRows ({ MakeRow ({ L"above" }), rule, MakeRow ({ L"below" }) });
        view.Paint (painter, text, theme);

        for (const RecordedTextCall & call : text.Calls())
        {
            above = call.text == L"above" ? call.y : above;
            below = call.text == L"below" ? call.y : below;
        }

        for (const RecordedPaintCall & call : painter.Calls())
        {
            if (call.kind == RecordedPaintKind::FillRect && call.argb == MockDxuiTheme::s_kDivider)
            {
                drawn++;
                top    = call.y;
                height = call.height;
            }
        }

        Assert::AreEqual (1, drawn, L"one rule");
        Assert::IsTrue   (above >= 0.0f && below > above, L"both lines of text are drawn");
        Assert::IsTrue   (top >= above + 16.0f + 3.0f, std::format (L"clear of the line above: text {}, rule {}", above, top).c_str());
        Assert::IsTrue   (top + height <= below - 3.0f, std::format (L"clear of the line below: rule {}, text {}", top, below).c_str());
    }


    //  A fixed cell, as a line number is, stays in place when the text
    //  scrolls sideways; the cells after it move.
    TEST_METHOD (NoWrap_AFixedCellStaysInPlaceWhenTheTextScrolls)
    {
        DxuiTextView           view;
        MockDxuiTheme          theme;
        float                  number[2] = { -1.0f, -1.0f };
        float                  line[2]   = { -1.0f, -1.0f };

        view.SetNoWrap     (true);
        view.SetFixedCells (1);
        LayOut (view, 200, 100);
        view.SetRows ({ MakeRow ({ L"12", L"x = " + std::wstring (100, L'y') }) });

        for (int pass = 0; pass < 2; pass++)
        {
            MockDxuiPainter       painter;
            MockDxuiTextRenderer  text;

            view.SetLeftColumn (pass * 5);
            view.Paint (painter, text, theme);

            for (const RecordedTextCall & call : text.Calls())
            {
                number[pass] = call.text == L"12"               ? call.x : number[pass];
                line[pass]   = call.text.starts_with (L"x = ") ? call.x : line[pass];
            }
        }

        Assert::IsTrue   (number[0] >= 0.0f && line[0] >= 0.0f, L"both cells are drawn");
        Assert::AreEqual (number[0], number[1], L"the number stays");
        Assert::AreEqual (line[0] - 5.0f * 8.0f, line[1], L"the text moves five columns left");
    }


    TEST_METHOD (Span_Inverse_FillsItsColorAndDrawsInTheBackground)
    {
        DxuiTextView           view;
        DxuiTextView::Row      row     = MakeRow ({ L"10", L"PRINT \"^DX\"" });
        DxuiTextView::Span     span;
        MockDxuiPainter        painter;
        MockDxuiTextRenderer   text;
        MockDxuiTheme          theme;
        bool                   filled  = false;
        bool                   drawn   = false;

        span.cell    = 1;
        span.start   = 7;
        span.length  = 2;
        span.argb    = 0xFF112233;
        span.inverse = true;
        row.spans.push_back (span);

        LayOut (view, 400, 400);
        view.SetRows ({ row });
        view.Paint (painter, text, theme);

        for (const RecordedPaintCall & call : painter.Calls())
        {
            filled = filled || (call.kind == RecordedPaintKind::FillRect && call.argb == 0xFF112233 && call.width == 16.0f && call.height == 16.0f);
        }

        for (const RecordedTextCall & call : text.Calls())
        {
            drawn = drawn || (call.text == L"^D" && call.argb == theme.ContentBackground());
        }

        Assert::IsTrue (filled, L"The span's two cells are filled with its color");
        Assert::IsTrue (drawn,  L"and its characters are drawn in the background color");
    }


    TEST_METHOD (SelectionText_SpansCellsAndRows)
    {
        DxuiTextView  view;

        LayOut (view, 400, 400);
        view.SetRows ({ MakeRow ({ L"A", L"one" }), MakeRow ({ L"B", L"two" }) });

        view.Select (DxuiTextView::Position { 0, 2 }, DxuiTextView::Position { 1, 3 });

        Assert::AreEqual (std::wstring (L"one\r\nB\tt"), view.GetSelectionText(),
            L"A tab separates cells and a line break separates rows");
    }


    //  With the same rows set again, as a source view rebuilds them for a new
    //  mark, the selection and a drag in progress are unaffected; new text
    //  clears them.
    TEST_METHOD (UpdateRows_KeepsTheSelectionAndTheDrag)
    {
        DxuiTextView  view;

        LayOut (view, 400, 400);
        view.SetRows ({ MakeRow ({ L"A", L"one" }), MakeRow ({ L"B", L"two" }) });

        Mouse (view, DxuiMouseEventKind::Down, 6 + 3 * 8, 6 + 4);
        Mouse (view, DxuiMouseEventKind::Move, 6 + 4 * 8, 6 + 4);

        view.UpdateRows ({ MakeRow ({ L"A", L"one" }), MakeRow ({ L"B", L"two" }) });

        Assert::IsTrue   (view.IsInteracting(), L"the drag goes on");

        Mouse (view, DxuiMouseEventKind::Move, 6 + 5 * 8, 6 + 16 + 4);
        Mouse (view, DxuiMouseEventKind::Up,   6 + 5 * 8, 6 + 16 + 4);

        Assert::AreEqual (std::wstring (L"one\r\nB\ttw"), view.GetSelectionText());

        view.UpdateRows ({ MakeRow ({ L"A", L"o" }) });
        Assert::AreEqual (std::wstring (L"o"), view.GetSelectionText(), L"each end is cut back to the rows");

        view.SetRows ({ MakeRow ({ L"A", L"one" }) });
        Assert::IsFalse  (view.HasSelection());
    }


    //  A capped column lines its cells up at the cap; a longer cell pushes
    //  only the next cell of that row along.
    TEST_METHOD (ColumnCap_ALongCellPushesOnlyItsRowsNextCell)
    {
        DxuiTextView  view;
        float         shortX = 0.0f;
        float         longX  = 0.0f;
        float         y      = 0.0f;

        LayOut (view, 800, 400);
        view.SetColumnCap (0, 6);
        view.SetRows ({ MakeRow ({ L"ab", L"one" }), MakeRow ({ L"abcdefghijkl", L"two" }) });

        Assert::IsTrue   (view.GetCellAnchorPx (0, 1, shortX, y));
        Assert::IsTrue   (view.GetCellAnchorPx (1, 1, longX,  y));
        Assert::AreEqual (6.0f + 8.0f * 8.0f,  shortX, 0.5f, L"the cap and the gap");
        Assert::AreEqual (6.0f + 14.0f * 8.0f, longX,  0.5f, L"its own cell and the gap");
    }


    //  Without wrapping, a long last cell is one line, a bar along the bottom
    //  scrolls it, and a point maps to the column scrolled to.
    TEST_METHOD (NoWrap_ALongLineIsOneLineScrolledSideways)
    {
        DxuiTextView  view;
        std::wstring  text (200, L'x');
        int           unscrolled = 0;

        LayOut (view, 200, 400);
        view.SetNoWrap (true);
        view.SetRows ({ MakeRow ({ L"A", text }) });

        Assert::AreEqual (1, view.GetLineCount(), L"not wrapped");
        Assert::IsTrue   (view.IsHorzScrollbarVisible());

        unscrolled = view.HitTest (POINT { 100, 6 + 4 }).offset;

        view.SetLeftColumn (10);
        Assert::AreEqual (10, view.GetLeftColumn());
        Assert::AreEqual (unscrolled + 10, view.HitTest (POINT { 100, 6 + 4 }).offset, L"ten columns along");

        view.SetLeftColumn (100000);
        Assert::IsTrue   (view.GetLeftColumn() < 202, L"no further than the end");

        view.SetNoWrap (false);
        Assert::AreEqual (0, view.GetLeftColumn());
        Assert::IsTrue   (view.GetLineCount() > 1, L"wrapped again");
    }


    //  A bold run is measured bold, so the text after it starts where the
    //  bold run ends, not where the same characters end in the regular face.
    TEST_METHOD (Proportional_MeasuresABoldRunBold)
    {
        DxuiTextView          view;
        DxuiTextView::Row     row = MakeRow ({ L"XXXYY" });
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        DxuiTextView::Span    bold;

        bold.length = 3;
        bold.bold   = true;
        row.spans.push_back (bold);
        text.SetBoldGlyphWidth (9.0f);

        LayOut (view, 400, 400);
        view.SetProportional (true);
        view.SetRows ({ row });
        view.Paint (painter, text, theme);

        Assert::AreEqual (2, view.HitTest (POINT { 6 + 18, 6 + 4 }).offset, L"Two bold characters are 18 wide, not 14");
        Assert::AreEqual (4, view.HitTest (POINT { 6 + 27 + 7, 6 + 4 }).offset, L"and a regular one after them starts at 27");
    }


    //  An empty last cell adds nothing to how far the text scrolls sideways,
    //  not even the gap ahead of it: a view wide enough for every character
    //  has no bar along the bottom. The ten characters end at column 14, and
    //  the view has room for 14 beside its scroll bar.
    TEST_METHOD (NoWrap_AnEmptyLastCellDoesNotScroll)
    {
        DxuiTextView  view;



        LayOut (view, 12 + 10 + 14 * 8, 400);
        view.SetNoWrap (true);
        view.SetRows ({ MakeRow ({ L"ab", L"0123456789", L"" }) });

        Assert::AreEqual (14, view.GetVisibleColumns());
        Assert::IsFalse  (view.IsHorzScrollbarVisible(), L"the empty cell's gap is not text to scroll to");

        view.SetRows ({ MakeRow ({ L"ab", L"0123456789", L"x" }) });
        Assert::IsTrue   (view.IsHorzScrollbarVisible(), L"a character there is");
    }


    //  A clipped column's text is cut off at the right edge and adds nothing
    //  to the sideways scroll. A long cell in a column ahead of it scrolls.
    TEST_METHOD (NoWrap_AClippedColumnIsCutOffRatherThanScrolled)
    {
        DxuiTextView  view;



        LayOut (view, 200, 400);
        view.SetNoWrap             (true);
        view.SetFirstClippedColumn (2);
        view.SetRows ({ MakeRow ({ L"1", L"lda #$41", std::wstring (200, L'x') }) });

        Assert::IsFalse (view.IsHorzScrollbarVisible(), L"the long annotation is cut off");

        view.SetRows ({ MakeRow ({ L"1", std::wstring (200, L'y'), L"A=41" }) });
        Assert::IsTrue  (view.IsHorzScrollbarVisible(), L"a long line of code scrolls");
    }


    //  The horizontal wheel scrolls sideways, a turn to the right toward the
    //  line's end, and the top line stays the same.
    TEST_METHOD (TheHorizontalWheelScrollsSideways)
    {
        DxuiTextView                    view;
        std::vector<DxuiTextView::Row>  rows;
        DxuiMouseEvent                  ev;



        LayOut (view, 200, 100);
        view.SetNoWrap (true);

        for (int i = 0; i < 40; i++)
        {
            rows.push_back (MakeRow ({ L"A", std::wstring (200, L'x') }));
        }

        view.SetRows (std::move (rows));
        view.SetTopLine (5);

        ev.kind            = DxuiMouseEventKind::Wheel;
        ev.positionDip     = POINT { 100, 20 };
        ev.wheelDelta      = 1.0f;
        ev.wheelHorizontal = true;
        (void) view.OnMouse (ev);

        Assert::IsTrue   (view.GetLeftColumn() > 0, L"along the line");
        Assert::AreEqual (5, view.GetTopLine(), L"not down the lines");
    }


    TEST_METHOD (Drag_SelectsFromTheCharacterPressedToTheOneReleased)
    {
        DxuiTextView  view;

        LayOut (view, 400, 400);
        view.SetRows ({ MakeRow ({ L"A", L"one" }), MakeRow ({ L"B", L"two" }) });

        Mouse (view, DxuiMouseEventKind::Down, 6 + 3 * 8, 6 + 4);
        Mouse (view, DxuiMouseEventKind::Move, 6 + 5 * 8, 6 + 16 + 4);
        Mouse (view, DxuiMouseEventKind::Up,   6 + 5 * 8, 6 + 16 + 4);

        Assert::AreEqual (std::wstring (L"one\r\nB\ttw"), view.GetSelectionText());
        Assert::IsFalse  (view.IsInteracting());
    }


    TEST_METHOD (Commands_CopyNeedsASelection_SelectAllTakesEverything)
    {
        DxuiTextView  view;
        bool          enabled = true;

        LayOut (view, 400, 400);
        view.SetRows ({ MakeRow ({ L"A", L"one" }), MakeRow ({ L"B", L"two" }) });

        Assert::IsTrue   (view.QueryCommand (DxuiStandardCommand::Copy, enabled));
        Assert::IsFalse  (enabled, L"Nothing selected, nothing to copy");

        Assert::IsTrue   (view.InvokeCommand (DxuiStandardCommand::SelectAll));
        Assert::AreEqual (std::wstring (L"A\tone\r\nB\ttwo"), view.GetSelectionText());
    }


    TEST_METHOD (Wheel_ScrollsWhenTheLinesOutnumberTheView)
    {
        DxuiTextView                    view;
        std::vector<DxuiTextView::Row>  rows;
        DxuiMouseEvent                  ev;

        for (int i = 0; i < 100; i++)
        {
            rows.push_back (MakeRow ({ std::to_wstring (i) }));
        }

        LayOut (view, 400, 12 + 16 * 10);
        view.SetRows (std::move (rows));

        Assert::IsTrue   (view.IsScrollbarVisible());

        ev.kind       = DxuiMouseEventKind::Wheel;
        ev.wheelDelta = -1.0f;
        view.OnMouse (ev);

        Assert::AreEqual (DxuiTextView::kWheelLines, view.GetTopLine());
    }


    TEST_METHOD (Keys_ScrollOnlyWithoutCtrlOrAlt)
    {
        DxuiTextView                    view;
        std::vector<DxuiTextView::Row>  rows;
        DxuiKeyEvent                    down     = { DxuiKeyEventKind::Down, VK_DOWN, false, false, false, false };
        DxuiKeyEvent                    ctrlDown = { DxuiKeyEventKind::Down, VK_DOWN, false, false, true,  false };
        DxuiKeyEvent                    altEnd   = { DxuiKeyEventKind::Down, VK_END,  false, false, false, true  };

        for (int i = 0; i < 100; i++)
        {
            rows.push_back (MakeRow ({ std::to_wstring (i) }));
        }

        LayOut (view, 400, 12 + 16 * 10);
        view.SetRows (std::move (rows));

        Assert::IsFalse  (view.OnKey (ctrlDown), L"Ctrl+Down is a shortcut, left to the host");
        Assert::IsFalse  (view.OnKey (altEnd),   L"Alt+End is a shortcut, left to the host");
        Assert::AreEqual (0, view.GetTopLine(),  L"and neither scrolls");

        Assert::IsTrue   (view.OnKey (down));
        Assert::AreEqual (1, view.GetTopLine(),  L"Down alone scrolls a line");
    }


    //  With row focus on, a press focuses its row, and the keys move it: a
    //  row, a page, the top and bottom row in view, and the first and last
    //  row, scrolled into view. Ctrl+Up is left to the host.
    TEST_METHOD (RowFocus_APressFocusesARowAndTheKeysMoveIt)
    {
        DxuiTextView                    view;
        std::vector<DxuiTextView::Row>  rows;
        auto                            key = [&view] (WPARAM vk, bool ctrl)
        {
            return view.OnKey (DxuiKeyEvent { DxuiKeyEventKind::Down, vk, false, false, ctrl, false });
        };



        for (int i = 0; i < 100; i++)
        {
            rows.push_back (MakeRow ({ std::to_wstring (i) }));
        }

        LayOut (view, 400, 12 + 16 * 10);
        view.SetRowFocus (true);
        view.SetRows     (std::move (rows));

        Mouse (view, DxuiMouseEventKind::Down, 6 + 4, 6 + 2 * 16 + 4);
        Mouse (view, DxuiMouseEventKind::Up,   6 + 4, 6 + 2 * 16 + 4);
        Assert::AreEqual (2, view.GetFocusRow(), L"the row pressed");

        Assert::IsTrue   (key (VK_DOWN, false));
        Assert::AreEqual (3, view.GetFocusRow());
        Assert::IsTrue   (key (VK_UP, false));
        Assert::AreEqual (2, view.GetFocusRow());
        Assert::IsTrue   (key (VK_NEXT, false));
        Assert::AreEqual (12, view.GetFocusRow(), L"a page of ten rows");
        Assert::AreEqual (3, view.GetTopLine(), L"scrolled into view");

        Assert::IsTrue   (key (VK_HOME, false));
        Assert::AreEqual (3, view.GetFocusRow(), L"the top row in view");
        Assert::IsTrue   (key (VK_END, false));
        Assert::AreEqual (12, view.GetFocusRow(), L"the bottom row in view");
        Assert::IsTrue   (key (VK_PRIOR, true));
        Assert::AreEqual (3, view.GetFocusRow(), L"Ctrl+Page Up: the top row in view");
        Assert::IsTrue   (key (VK_NEXT, true));
        Assert::AreEqual (12, view.GetFocusRow(), L"Ctrl+Page Down: the bottom row in view");

        Assert::IsTrue   (key (VK_END, true));
        Assert::AreEqual (99, view.GetFocusRow(), L"Ctrl+End: the last row");
        Assert::AreEqual (90, view.GetTopLine());
        Assert::IsTrue   (key (VK_HOME, true));
        Assert::AreEqual (0, view.GetFocusRow(), L"Ctrl+Home: the first row");
        Assert::AreEqual (0, view.GetTopLine());

        Assert::IsFalse  (key (VK_UP, true), L"Ctrl+Up is a shortcut");
    }


    //  With a caret cell, the keys move the caret in that cell: by character
    //  across rows, by word with Ctrl, to the cell's ends with Home and End,
    //  and a row with Up and Down, at the same column. Shift selects,
    //  and the focused row follows the caret.
    TEST_METHOD (Caret_TheKeysMoveTheCaretInItsCell)
    {
        DxuiTextView  view;
        auto          key = [&view] (WPARAM vk, bool ctrl, bool shift = false)
        {
            return view.OnKey (DxuiKeyEvent { DxuiKeyEventKind::Down, vk, false, shift, ctrl, false });
        };
        auto          at  = [&view] (int row, int column)
        {
            DxuiTextView::Position  caret = view.GetCaret();

            return caret.row == row && caret.offset == 3 + column;   // the cell starts past "10" and a tab
        };



        LayOut (view, 400, 400);
        view.SetRowFocus  (true);
        view.SetCaretCell (1);
        view.SetRows      ({ MakeRow ({ L"10", L"int foo = bar;" }), MakeRow ({ L"11", L"x" }), MakeRow ({ L"12", L"return 0;" }) });
        view.SetFocusRow  (0);

        Assert::IsTrue (at (0, 0), L"a focused row puts the caret at the start of the cell");

        Assert::IsTrue (key (VK_RIGHT, false));
        Assert::IsTrue (at (0, 1));
        Assert::IsTrue (key (VK_RIGHT, true));
        Assert::IsTrue (at (0, 4), L"Ctrl+Right: the start of the next word");
        Assert::IsTrue (key (VK_RIGHT, true));
        Assert::IsTrue (key (VK_RIGHT, true));
        Assert::IsTrue (at (0, 10), L"past the =");
        Assert::IsTrue (key (VK_LEFT, true));
        Assert::IsTrue (at (0, 8), L"Ctrl+Left: back to the =");

        Assert::IsTrue (key (VK_DOWN, false));
        Assert::IsTrue (at (1, 1), L"Down: the end of a shorter row");
        Assert::AreEqual (1, view.GetFocusRow(), L"the focused row follows the caret");
        Assert::IsTrue (key (VK_DOWN, false));
        Assert::IsTrue (at (2, 8), L"and back to the column on a longer row");

        Assert::IsTrue (key (VK_HOME, false));
        Assert::IsTrue (at (2, 0));
        Assert::IsTrue (key (VK_LEFT, false));
        Assert::IsTrue (at (1, 1), L"Left from the start: the end of the row above");
        Assert::IsTrue (key (VK_END, false, true));
        Assert::IsFalse (view.HasSelection(), L"already at the end");
        Assert::IsTrue (key (VK_HOME, false, true));
        Assert::AreEqual (std::wstring (L"x"), view.GetSelectionText(), L"Shift+Home selects to the start");

        Assert::IsTrue (key (VK_HOME, true));
        Assert::IsTrue (at (0, 0), L"Ctrl+Home: the first row");
        Assert::IsTrue (key (VK_END, true));
        Assert::IsTrue (at (2, 9), L"Ctrl+End: the end of the last row");
    }


    //  Ctrl+Up and Ctrl+Down scroll a line, the caret on its row.
    TEST_METHOD (Caret_CtrlUpAndDownScrollALine)
    {
        DxuiTextView                    view;
        std::vector<DxuiTextView::Row>  rows;
        auto                            key = [&view] (WPARAM vk)
        {
            return view.OnKey (DxuiKeyEvent { DxuiKeyEventKind::Down, vk, false, false, true, false });
        };



        for (int i = 0; i < 100; i++)
        {
            rows.push_back (MakeRow ({ std::to_wstring (i), L"text" }));
        }

        LayOut (view, 400, 12 + 16 * 10);
        view.SetRowFocus  (true);
        view.SetCaretCell (1);
        view.SetRows      (std::move (rows));
        view.SetFocusRow  (5);

        Assert::IsTrue   (key (VK_DOWN));
        Assert::AreEqual (1, view.GetTopLine(), L"Ctrl+Down: a line down");
        Assert::AreEqual (5, view.GetCaret().row, L"the caret on its row");
        Assert::IsTrue   (key (VK_UP));
        Assert::AreEqual (0, view.GetTopLine());
        Assert::AreEqual (5, view.GetCaret().row);
    }


    //  The caret is drawn in its cell while the view has the focus.
    TEST_METHOD (Caret_IsDrawnWhileTheViewHasTheFocus)
    {
        DxuiTheme             theme = DxuiTheme::Light();
        DxuiTextView          view;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        auto                  hasCaret = [&painter, &theme]
        {
            return std::ranges::any_of (painter.Calls(), [&theme] (const RecordedPaintCall & call)
            {
                return call.kind == RecordedPaintKind::FillRect && call.argb == (theme.Foreground() | 0xFF000000u) && call.width <= 2.0f;
            });
        };



        LayOut (view, 400, 400);
        view.SetCaretCell (1);
        view.SetRows      ({ MakeRow ({ L"10", L"int" }) });

        view.Paint (painter, text, theme);
        Assert::IsFalse (hasCaret(), L"not while the view lacks the focus");

        view.OnFocusChanged (true);
        painter.Reset();
        view.Paint (painter, text, theme);
        Assert::IsTrue  (hasCaret(), L"a caret just placed is on");
    }


    //  The focused row is drawn as a list draws its selected row, while the
    //  view has the focus and no text is selected.
    TEST_METHOD (RowFocus_TheFocusedRowIsFilledWhileTheViewHasTheFocus)
    {
        DxuiTheme             theme = DxuiTheme::Light();
        DxuiTextView          view;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        auto                  isFilled = [&painter, &theme]
        {
            return std::ranges::any_of (painter.Calls(), [&theme] (const RecordedPaintCall & call)
            {
                return call.kind == RecordedPaintKind::FillRoundedRect && call.argb == theme.ContentSelection() && call.y == 6.0f + 16.0f;
            });
        };



        LayOut (view, 400, 400);
        view.SetRowFocus (true);
        view.SetRows     ({ MakeRow ({ L"one" }), MakeRow ({ L"two" }) });
        view.SetFocusRow (1);

        view.Paint (painter, text, theme);
        Assert::IsFalse (isFilled(), L"not while the view lacks the focus");

        view.OnFocusChanged (true);
        painter.Reset();
        view.Paint (painter, text, theme);
        Assert::IsTrue  (isFilled(), L"the second row");

        view.SelectAll();
        painter.Reset();
        view.Paint (painter, text, theme);
        Assert::IsFalse (isFilled(), L"not while text is selected");
    }


    TEST_METHOD (WarningRow_StartsItsTextAfterTheMark)
    {
        DxuiTextView  view;

        LayOut (view, 400, 400);
        view.SetRows ({ MakeRow ({ L"Line 10: the file ends" }, true) });

        Assert::AreEqual (0, view.HitTest (POINT { 6 + DxuiTextView::kWarningCells * 8, 6 + 4 }).offset,
            L"The first character is past the warning mark");
    }


    static DxuiTextView::FindResult  Find (const std::vector<std::wstring> & rows, const std::wstring & needle, bool matchCase, bool forward,
                                           DxuiTextView::Position from, DxuiTextView::Position & outStart)
    {
        return DxuiTextView::FindInRows (rows, needle, matchCase, false, forward, from, outStart);
    }


    TEST_METHOD (Find_MatchesCaseOnlyWhenAsked)
    {
        std::vector<std::wstring>  rows  = { L"lda #$00", L"LDA $0300" };
        DxuiTextView::Position     start;

        Assert::IsTrue   (Find (rows, L"LDA", true, true, {}, start) == DxuiTextView::FindResult::Found);
        Assert::AreEqual (1, start.row, L"matching case skips the lowercase lda");
        Assert::AreEqual (0, start.offset);

        Assert::IsTrue   (Find (rows, L"LDA", false, true, {}, start) == DxuiTextView::FindResult::Found);
        Assert::AreEqual (0, start.row, L"ignoring case finds the first one");

        Assert::IsTrue   (Find (rows, L"Lda", true, true, {}, start) == DxuiTextView::FindResult::NotFound,
                          L"neither row has it in that case");
    }


    TEST_METHOD (Find_ForwardStartsAtAndBackwardBeforeThePosition)
    {
        std::vector<std::wstring>  rows  = { L"one two one", L"two one" };
        DxuiTextView::Position     start;

        Assert::IsTrue   (Find (rows, L"one", true, true, { 0, 1 }, start) == DxuiTextView::FindResult::Found);
        Assert::AreEqual (0, start.row);
        Assert::AreEqual (8, start.offset, L"forward, the next one along the row");

        Assert::IsTrue   (Find (rows, L"one", true, true, { 0, 9 }, start) == DxuiTextView::FindResult::Found);
        Assert::AreEqual (1, start.row,    L"forward, on to the next row");
        Assert::AreEqual (4, start.offset);

        Assert::IsTrue   (Find (rows, L"one", true, false, { 1, 4 }, start) == DxuiTextView::FindResult::Found);
        Assert::AreEqual (0, start.row,    L"backward, a match at the position itself is not before it");
        Assert::AreEqual (8, start.offset);

        Assert::IsTrue   (Find (rows, L"one", true, false, { 0, 8 }, start) == DxuiTextView::FindResult::Found);
        Assert::AreEqual (0, start.row);
        Assert::AreEqual (0, start.offset, L"backward, the earlier one on the same row");
    }


    TEST_METHOD (Find_GoesRoundPastEitherEnd)
    {
        std::vector<std::wstring>  rows  = { L"BRK", L"NOP", L"BRK" };
        DxuiTextView::Position     start;

        Assert::IsTrue   (Find (rows, L"BRK", true, true, { 2, 1 }, start) == DxuiTextView::FindResult::Wrapped,
                          L"forward past the last one goes round to the top");
        Assert::AreEqual (0, start.row);

        Assert::IsTrue   (Find (rows, L"BRK", true, false, { 0, 0 }, start) == DxuiTextView::FindResult::Wrapped,
                          L"backward past the first one goes round to the bottom");
        Assert::AreEqual (2, start.row);

        Assert::IsTrue   (Find (rows, L"NOP", true, true, { 1, 1 }, start) == DxuiTextView::FindResult::Wrapped,
                          L"the only match, found again from just past it");
        Assert::AreEqual (1, start.row);
    }


    TEST_METHOD (Find_NoMatchOrNothingToFind)
    {
        std::vector<std::wstring>  rows  = { L"LDA #$00", L"RTS" };
        DxuiTextView::Position     start = { 7, 7 };

        Assert::IsTrue   (Find (rows, L"JMP", false, true,  {}, start) == DxuiTextView::FindResult::NotFound);
        Assert::IsTrue   (Find (rows, L"JMP", false, false, {}, start) == DxuiTextView::FindResult::NotFound);
        Assert::IsTrue   (Find (rows, L"",    false, true,  {}, start) == DxuiTextView::FindResult::NotFound, L"an empty needle matches nothing");
        Assert::IsTrue   (Find ({},   L"RTS", false, true,  {}, start) == DxuiTextView::FindResult::NotFound, L"no text");
        Assert::AreEqual (7, start.row, L"a failed search leaves the answer alone");
    }


    static DxuiTextView::FindResult  FindWord (const std::vector<std::wstring> & rows, const std::wstring & needle, bool matchCase, bool forward,
                                               DxuiTextView::Position from, DxuiTextView::Position & outStart)
    {
        return DxuiTextView::FindInRows (rows, needle, matchCase, true, forward, from, outStart);
    }


    TEST_METHOD (FindWord_SkipsAMatchInsideALongerWord)
    {
        std::vector<std::wstring>  rows  = { L"STAX STA_1 XSTA 2STA STA" };
        DxuiTextView::Position     start;

        Assert::IsTrue   (Find (rows, L"STA", true, true, {}, start) == DxuiTextView::FindResult::Found);
        Assert::AreEqual (0, start.offset, L"without whole words, the start of STAX matches");

        Assert::IsTrue   (FindWord (rows, L"STA", true, true, {}, start) == DxuiTextView::FindResult::Found);
        Assert::AreEqual (21, start.offset, L"a letter, an underscore or a digit on either side is part of the word");

        Assert::IsTrue   (FindWord (rows, L"STA", true, false, { 0, 21 }, start) == DxuiTextView::FindResult::Wrapped,
                          L"backward, every earlier one is inside a word, so the search goes round");
        Assert::AreEqual (21, start.offset);

        Assert::IsTrue   (FindWord ({ L"STAX", L"LDSTA" }, L"STA", true, true, {}, start) == DxuiTextView::FindResult::NotFound);
    }


    TEST_METHOD (FindWord_MatchesAtTheLineStartAndEnd)
    {
        std::vector<std::wstring>  rows  = { L"BRK", L"NOP BRK", L"BRK NOP" };
        DxuiTextView::Position     start;

        Assert::IsTrue   (FindWord (rows, L"BRK", true, true, {}, start) == DxuiTextView::FindResult::Found);
        Assert::AreEqual (0, start.row,    L"the whole line");
        Assert::AreEqual (0, start.offset);

        Assert::IsTrue   (FindWord (rows, L"BRK", true, true, { 0, 1 }, start) == DxuiTextView::FindResult::Found);
        Assert::AreEqual (1, start.row,    L"at the line's end");
        Assert::AreEqual (4, start.offset);

        Assert::IsTrue   (FindWord (rows, L"BRK", true, true, { 1, 5 }, start) == DxuiTextView::FindResult::Found);
        Assert::AreEqual (2, start.row,    L"at the line's start");
        Assert::AreEqual (0, start.offset);

        Assert::IsTrue   (FindWord (rows, L"BRK", true, false, { 2, 0 }, start) == DxuiTextView::FindResult::Found);
        Assert::AreEqual (1, start.row,    L"backward, at the line's end");
        Assert::AreEqual (4, start.offset);
    }


    TEST_METHOD (FindWord_PunctuationAndTabsEndAWord)
    {
        std::vector<std::wstring>  rows  = { L"$C030,X", L"(ptr),Y", L"1000:\tLDA" };
        DxuiTextView::Position     start;

        Assert::IsTrue   (FindWord (rows, L"C030", true, true, {}, start) == DxuiTextView::FindResult::Found);
        Assert::AreEqual (0, start.row);
        Assert::AreEqual (1, start.offset, L"between a dollar sign and a comma");

        Assert::IsTrue   (FindWord (rows, L"ptr", true, true, {}, start) == DxuiTextView::FindResult::Found);
        Assert::AreEqual (1, start.row);
        Assert::AreEqual (1, start.offset, L"between parentheses");

        Assert::IsTrue   (FindWord (rows, L"1000", true, true, {}, start) == DxuiTextView::FindResult::Found);
        Assert::AreEqual (2, start.row,    L"before a colon");

        Assert::IsTrue   (FindWord (rows, L"LDA", true, true, {}, start) == DxuiTextView::FindResult::Found);
        Assert::AreEqual (6, start.offset, L"after the tab between cells");

        Assert::IsTrue   (FindWord (rows, L"C03", true, true, {}, start) == DxuiTextView::FindResult::NotFound,
                          L"a digit after it is still part of the word");
    }


    TEST_METHOD (FindWord_WorksWithAndWithoutMatchingCase)
    {
        std::vector<std::wstring>  rows  = { L"ldax lda", L"LDA" };
        DxuiTextView::Position     start;

        Assert::IsTrue   (FindWord (rows, L"LDA", false, true, {}, start) == DxuiTextView::FindResult::Found);
        Assert::AreEqual (0, start.row,    L"ignoring case, the lowercase whole word");
        Assert::AreEqual (5, start.offset, L"not the start of ldax");

        Assert::IsTrue   (FindWord (rows, L"LDA", true, true, {}, start) == DxuiTextView::FindResult::Found);
        Assert::AreEqual (1, start.row,    L"matching case, only the capitals");
        Assert::AreEqual (0, start.offset);

        Assert::IsTrue   (FindWord (rows, L"LDA", false, false, { 0, 5 }, start) == DxuiTextView::FindResult::Wrapped,
                          L"backward from the lowercase one, ldax is skipped and the search goes round");
        Assert::AreEqual (1, start.row);
    }


    TEST_METHOD (SelectMatch_SelectsEachMatchInTurnAndScrollsItIntoView)
    {
        DxuiTextView                    view;
        std::vector<DxuiTextView::Row>  rows;

        for (int i = 0; i < 100; i++)
        {
            rows.push_back (MakeRow ({ (i == 5 || i == 80) ? L"STA $C030" : L"NOP" }));
        }

        LayOut (view, 400, 12 + 16 * 10);
        view.SetRows (std::move (rows));

        Assert::IsTrue   (view.SelectMatch (L"sta", false, false, true) == DxuiTextView::FindResult::Found);
        Assert::AreEqual (std::wstring (L"STA"), view.GetSelectionText(), L"the match is selected");
        Assert::AreEqual (0, view.GetTopLine(), L"row 5 is already in view");

        Assert::IsTrue   (view.SelectMatch (L"sta", false, false, true) == DxuiTextView::FindResult::Found);
        Assert::AreEqual (std::wstring (L"STA"), view.GetSelectionText());
        Assert::AreEqual (80 - 10 + 1, view.GetTopLine(), L"row 80 is scrolled to the bottom of the view");

        Assert::IsTrue   (view.SelectMatch (L"sta", false, false, true) == DxuiTextView::FindResult::Wrapped);
        Assert::AreEqual (5, view.GetTopLine(), L"round to row 5, scrolled back up to it");

        Assert::IsTrue   (view.SelectMatch (L"sta", false, false, false) == DxuiTextView::FindResult::Wrapped);
        Assert::AreEqual (80 - 10 + 1, view.GetTopLine(), L"backward from row 5 goes round to row 80");

        Assert::IsTrue   (view.SelectMatch (L"LDA", false, false, true) == DxuiTextView::FindResult::NotFound);
        Assert::AreEqual (std::wstring (L"STA"), view.GetSelectionText(), L"a failed search keeps the selection");
    }


    TEST_METHOD (SelectMatch_ScrollsToTheWrappedLineAMatchIsOn)
    {
        DxuiTextView                    view;
        std::vector<DxuiTextView::Row>  rows;

        for (int i = 0; i < 20; i++)
        {
            rows.push_back (MakeRow ({ L"NOP" }));
        }

        //  The last row wraps over several lines, and the match is on its last.
        rows.push_back (MakeRow ({ L"AAAA BBBB CCCC DDDD EEEE FFFF GGGG HHHH IIII KKKK JUMP" }));

        LayOut (view, 12 + 16 * 8, 12 + 16 * 4);
        view.SetRows (std::move (rows));

        Assert::IsTrue   (view.GetLineCount() - view.GetFirstLineOfRow (20) > 4, L"the row wraps over more lines than the view shows");

        Assert::IsTrue   (view.SelectMatch (L"JUMP", true, false, true) == DxuiTextView::FindResult::Found);
        Assert::AreEqual (view.GetLineCount() - 4, view.GetTopLine(), L"the match's line shows, at the bottom of the view, not the row's first");
    }

    //  A view that follows its end stays at the bottom through a smaller
    //  layout, and keeps its place through new rows once scrolled up.
    TEST_METHOD (FollowEnd_StaysAtTheBottomThroughALayout)
    {
        DxuiTextView                    view;
        std::vector<DxuiTextView::Row>  rows;



        for (int i = 0; i < 100; i++)
        {
            rows.push_back (MakeRow ({ std::format (L"line {}", i) }));
        }

        view.SetFollowEnd (true);
        LayOut (view, 400, 12 + 16 * 10);
        view.SetRows (rows);
        view.SetTopLine (view.GetLineCount());

        LayOut (view, 400, 12 + 16 * 5);
        Assert::AreEqual (95, view.GetTopLine(), L"still at the bottom after shrinking");

        LayOut (view, 400, 0);
        LayOut (view, 400, 12 + 16 * 10);
        Assert::AreEqual (90, view.GetTopLine(), L"still at the bottom after a collapse");

        view.SetTopLine (20);
        rows.push_back (MakeRow ({ L"more" }));
        view.SetRows (rows);
        Assert::AreEqual (20, view.GetTopLine(), L"scrolled up, new rows keep its place");
    }


    //  A view that fills a pane starts its text at the pane's text inset in
    //  place of its pad, and moves neither its first line nor its scrollbar.
    //  106 DPI is where the inset in pixels is not the sum of its parts
    //  converted one at a time.
    TEST_METHOD (PaneTextInset_MovesTheTextNotTheTopOrTheScrollbar)
    {
        constexpr int   kDpis[]   = { 96, 106, 120, 144, 168 };
        constexpr LONG  kLeft     = 30;
        constexpr LONG  kTop      = 20;
        constexpr LONG  kWidth    = 400;
        constexpr LONG  kHeight   = 200;
        constexpr LONG  kBarSweep = 40;
        constexpr int   kPadDip   = 6;   // the view's own pad, every side
        constexpr int   kRowCount = 100;



        for (int dpi : kDpis)
        {
            DxuiTextView                    plain;
            DxuiTextView                    inset;
            std::vector<DxuiTextView::Row>  rows;
            DxuiDpiScaler                   scaler;
            float                           plainX   = 0.0f;
            float                           insetX   = 0.0f;
            float                           plainY   = 0.0f;
            float                           insetY   = 0.0f;
            float                           plainTop = 0.0f;
            float                           insetTop = 0.0f;
            float                           bottom   = 0.0f;
            int                             overBar  = 0;
            std::wstring                    at       = std::format (L"at {} DPI", dpi);



            for (int i = 0; i < kRowCount; i++)
            {
                rows.push_back (MakeRow ({ std::to_wstring (i) }));
            }

            scaler.SetDpi (dpi);
            inset.SetPaneTextInset (true);

            for (DxuiTextView * view : { &plain, &inset })
            {
                view->SetCellSize (8, 16);
                view->Layout      (RECT { kLeft, kTop, kLeft + kWidth, kTop + kHeight }, scaler);
                view->SetRows     (rows);
            }

            Assert::IsTrue (plain.GetCellAnchorPx (0, 0, plainX, plainY), at.c_str());
            Assert::IsTrue (inset.GetCellAnchorPx (0, 0, insetX, insetY), at.c_str());
            plain.GetLinesSpanPx (plainTop, bottom);
            inset.GetLinesSpanPx (insetTop, bottom);

            Assert::AreEqual ((float) (kLeft + scaler.ToPx (kPadDip)),                            plainX, (L"without it, the text starts a pad in " + at).c_str());
            Assert::AreEqual ((float) (kLeft + DxuiPaneMetrics::GetContentTextInsetPx (scaler)), insetX, (L"with it, at the pane's text inset " + at).c_str());
            Assert::AreEqual (plainY,   insetY,   (L"the first line is where it was " + at).c_str());
            Assert::AreEqual (plainTop, insetTop, (L"and so is the top " + at).c_str());

            Assert::IsTrue (inset.IsScrollbarVisible(), at.c_str());

            for (LONG x = kLeft + kWidth - kBarSweep; x < kLeft + kWidth; x++)
            {
                POINT  pt = { x, kTop + kHeight / 2 };

                Assert::AreEqual (plain.IsOverScrollbar (pt), inset.IsOverScrollbar (pt), (L"the scrollbar is where it was " + at).c_str());
                overBar += inset.IsOverScrollbar (pt) ? 1 : 0;
            }

            Assert::IsTrue (overBar > 0, (L"and the sweep crossed it " + at).c_str());
        }
    }


    TEST_METHOD (NoWrap_KeepsARowOnOneLine_AndScrollsSideways)
    {
        DxuiTextView  view;

        LayOut (view, 12 + 16 * 8, 400);
        view.SetNoWrap (true);
        view.SetRows ({ MakeRow ({ L"SYSTEM.APPLE 32 3-Sep-85 Datafile" }) });

        Assert::AreEqual (1, view.GetLineCount());
        Assert::IsTrue   (view.IsHorzScrollbarVisible());

        view.ScrollColumns (7);

        Assert::AreEqual (7, view.GetLeftColumn());
        Assert::AreEqual (7, view.HitTest (POINT { 6, 6 + 4 }).offset, L"The character at the left edge is the one scrolled to");

        view.ScrollColumns (1000);

        Assert::AreEqual (33 - 16, view.GetLeftColumn(), L"The row's last character stops at the right edge");
    }


    TEST_METHOD (NoWrap_HasNoHorizontalBar_WhenRowsFit)
    {
        DxuiTextView  view;

        LayOut (view, 400, 400);
        view.SetNoWrap (true);
        view.SetRows ({ MakeRow ({ L"SHORT" }) });

        view.ScrollColumns (3);

        Assert::IsFalse  (view.IsHorzScrollbarVisible());
        Assert::AreEqual (0, view.GetLeftColumn());
    }


    TEST_METHOD (NoWrap_Off_WrapsTheRow_AndResetsTheScroll)
    {
        DxuiTextView  view;

        LayOut (view, 12 + 16 * 8, 400);
        view.SetNoWrap (true);
        view.SetRows ({ MakeRow ({ L"PRINT AAAA BBBB CCCC DDDD" }) });
        view.ScrollColumns (5);
        view.SetNoWrap (false);

        Assert::AreEqual (2, view.GetLineCount());
        Assert::AreEqual (0, view.GetLeftColumn());
        Assert::IsFalse  (view.IsHorzScrollbarVisible());
    }


    TEST_METHOD (Wheel_WithShift_ScrollsSideways)
    {
        DxuiTextView    view;
        DxuiMouseEvent  ev;

        LayOut (view, 12 + 16 * 8, 400);
        view.SetNoWrap (true);
        view.SetRows ({ MakeRow ({ std::wstring (60, L'X') }) });

        ev.kind       = DxuiMouseEventKind::Wheel;
        ev.wheelDelta = -1.0f;
        ev.shift      = true;
        view.OnMouse (ev);

        Assert::AreEqual (DxuiTextView::kWheelColumns, view.GetLeftColumn());
    }


    //  A span draws its characters in its own color, and the rest of the cell
    //  in the text color, each stretch of one color as one string.
    TEST_METHOD (Span_DrawsItsCharactersInItsColor)
    {
        DxuiTextView           view;
        DxuiTextView::Row      row     = MakeRow ({ L"10", L"LDA #1" });
        MockDxuiPainter        painter;
        MockDxuiTextRenderer   text;
        MockDxuiTheme          theme;
        bool                   colored = false;
        bool                   plain   = false;

        row.spans.push_back ({ 1, 0, 3, 0xFF112233 });

        LayOut (view, 400, 400);
        view.SetRows ({ row });
        view.Paint (painter, text, theme);

        for (const RecordedTextCall & call : text.Calls())
        {
            colored = colored || (call.text == L"LDA" && call.argb == 0xFF112233);
            plain   = plain   || (call.text == L" #1" && call.argb != 0xFF112233);
        }

        Assert::IsTrue (colored, L"The span's characters are in its color");
        Assert::IsTrue (plain,   L"and the rest of the cell in the text color");
    }


    //  Proportional text is laid out once a paint has measured its
    //  characters, and a point is hit-tested by those measured places.
    TEST_METHOD (Proportional_LaysOutAndHitTestsByMeasuredPlaces)
    {
        DxuiTextView          view;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;

        LayOut (view, 400, 400);
        view.SetProportional (true);
        view.SetRows ({ MakeRow ({ L"Format", L"WOZ 2" }), MakeRow ({ L"", L"second line" }) });

        Assert::AreEqual (0, view.GetLineCount(), L"Nothing is laid out until a paint measures the characters");

        view.Paint (painter, text, theme);

        Assert::AreEqual (2, view.GetLineCount());
        Assert::AreEqual (0,  view.HitTest (POINT { 0, 6 + 4 }).offset, L"The row's left edge is its first character");
        Assert::AreEqual (12, view.HitTest (POINT { 399, 6 + 4 }).offset, L"and past its end is the end of its text");

        view.SelectAll();
        Assert::AreEqual (std::wstring (L"Format\tWOZ 2\r\n\tsecond line"), view.GetSelectionText());
    }


    //  A double-click selects a word, and a third click on the same spot
    //  selects everything.
    TEST_METHOD (TripleClick_SelectsEverything)
    {
        DxuiTextView  view;

        LayOut (view, 400, 400);
        view.SetRows ({ MakeRow ({ L"A", L"one two" }), MakeRow ({ L"B", L"three" }) });

        for (int click = 0; click < 2; click++)
        {
            Mouse (view, DxuiMouseEventKind::Down, 6 + 3 * 8, 6 + 4);
            Mouse (view, DxuiMouseEventKind::Up,   6 + 3 * 8, 6 + 4);
        }

        Assert::AreEqual (std::wstring (L"one"), view.GetSelectionText(), L"Two clicks select the word");

        Mouse (view, DxuiMouseEventKind::Down, 6 + 3 * 8, 6 + 4);
        Mouse (view, DxuiMouseEventKind::Up,   6 + 3 * 8, 6 + 4);

        Assert::AreEqual (std::wstring (L"A\tone two\r\nB\tthree"), view.GetSelectionText(), L"and a third selects everything");
    }


    //  The horizontal bar takes a line's height, so a view whose rows just fit
    //  needs the vertical bar as well.
    TEST_METHOD (NoWrap_HorizontalBar_CanBringOnTheVerticalBar)
    {
        DxuiTextView                    view;
        std::vector<DxuiTextView::Row>  rows (10, MakeRow ({ std::wstring (60, L'X') }));

        LayOut (view, 12 + 16 * 8, 12 + 16 * 10);
        view.SetNoWrap (true);
        view.SetRows (std::move (rows));

        Assert::IsTrue (view.IsHorzScrollbarVisible());
        Assert::IsTrue (view.IsScrollbarVisible());
    }


    //  A zoomable picture with a ping, 100 pixels square, on the second line.
    static void  SetMapRows (DxuiTextView & view)
    {
        DxuiTextView::Row  row     = MakeRow ({ L"" });
        auto               picture = std::make_shared<DxuiTextView::Picture>();

        picture->bgra.assign (100 * 100, 0xFF336699);
        picture->width  = 100;
        picture->height = 100;
        picture->pingX  = 50;
        picture->pingY  = 50;
        picture->zoom   = true;
        row.picture     = picture;

        LayOut (view, 400, 400);
        view.SetRows ({ MakeRow ({ L"above" }), row });
    }


    static void  Wheel (DxuiTextView & view, int x, int y, float notches, bool ctrl = false)
    {
        DxuiMouseEvent  ev;

        ev.kind        = DxuiMouseEventKind::Wheel;
        ev.positionDip = POINT { x, y };
        ev.wheelDelta  = notches;
        ev.ctrl        = ctrl;

        view.OnMouse (ev);
    }


    //  The view routes Ctrl with the wheel and a drag over a map picture to
    //  its pictures: Ctrl with the wheel zooms, the wheel alone doesn't, a
    //  drag pans instead of selecting, and the map's ping animates.
    TEST_METHOD (WheelAndDragOverAMap_GoToThePictures)
    {
        DxuiTextView  view;

        SetMapRows (view);
        Wheel (view, 6 + 50, 6 + 16 + 50, 4.0f);

        Assert::AreEqual (1.0f, view.GetPictures().GetMapZoom(), L"the wheel alone doesn't zoom the map");

        Wheel (view, 6 + 50, 6 + 16 + 50, 4.0f, true);

        Assert::IsTrue   (view.GetPictures().GetMapZoom() > 1.0f);
        Assert::AreEqual (0, view.GetTopLine(), L"Ctrl with the wheel zooms the map rather than scroll the text");

        Mouse (view, DxuiMouseEventKind::Down, 6 + 50, 6 + 16 + 50);
        Mouse (view, DxuiMouseEventKind::Move, 6 + 40, 6 + 16 + 50);

        Assert::IsTrue  (view.GetPictures().IsPanning());
        Assert::IsFalse (view.HasSelection(), L"a drag on the map doesn't select text");

        Mouse (view, DxuiMouseEventKind::Up, 6 + 40, 6 + 16 + 50);

        Assert::IsFalse (view.GetPictures().IsPanning());
        Assert::IsTrue  (view.GetPictures().IsPinging());
    }


    TEST_METHOD (GetTipAt_IsTheTipOfTheSpanAtThePoint)
    {
        DxuiTextView        view;
        DxuiTextView::Row   row  = MakeRow ({ L"Marks 0   RIP 0" });
        DxuiTextView::Span  tipped;
        RECT                span = {};



        tipped.start  = 10;
        tipped.length = 5;
        tipped.tip    = L"Deaths";
        row.spans     = { tipped };

        LayOut (view, 400, 400);
        view.SetRows ({ MakeRow ({ L"above" }), row });

        Assert::AreEqual (std::wstring (L"Deaths"), view.GetTipAt (POINT { 6 + 11 * 8, 6 + 20 }, span));
        Assert::AreEqual ((LONG) (6 + 10 * 8), span.left);
        Assert::AreEqual ((LONG) (6 + 15 * 8), span.right);
        Assert::AreEqual ((LONG) (6 + 16),     span.top);

        Assert::IsTrue (view.GetTipAt (POINT { 6 + 2 * 8,  6 + 20 }, span).empty(), L"Text with no tip");
        Assert::IsTrue (view.GetTipAt (POINT { 6 + 20 * 8, 6 + 20 }, span).empty(), L"Past the end of the line");
        Assert::IsTrue (view.GetTipAt (POINT { 6 + 11 * 8, 6 + 4 },  span).empty(), L"The line above");
        Assert::IsTrue (view.GetTipAt (POINT { 6 + 11 * 8, 6 + 60 }, span).empty(), L"Below the text");
    }


    //  Replacing a picture with one of the same size doesn't clear the
    //  selection. With another size, the text is laid out again.
    TEST_METHOD (SetPicture_OfTheSameSize_DoesNotMoveTheText)
    {
        DxuiTextView  view;
        auto          space   = std::make_shared<DxuiTextView::Picture>();
        auto          drawn   = std::make_shared<DxuiTextView::Picture>();
        auto          taller  = std::make_shared<DxuiTextView::Picture>();
        size_t        lines   = 0;



        space->width   = 100;
        space->height  = 100;
        *drawn         = *space;
        *taller        = *space;
        taller->height = 200;
        drawn->bgra.assign  (100 * 100, 0xFF336699);
        taller->bgra.assign (100 * 200, 0xFF336699);

        LayOut (view, 400, 400);
        view.SetRows ({ MakeRow ({ L"A", L"one" }), MakeRow ({ L"" }), MakeRow ({ L"B", L"two" }) });
        view.SetPicture (1, space);

        lines = (size_t) view.GetLineCount();
        Assert::IsTrue (lines > 3, L"the space is several lines");

        Mouse (view, DxuiMouseEventKind::Down, 6 + 3 * 8, 6 + 4);
        Mouse (view, DxuiMouseEventKind::Move, 6 + 6 * 8, 6 + 4);
        Mouse (view, DxuiMouseEventKind::Up,   6 + 6 * 8, 6 + 4);

        view.SetPicture (1, drawn);

        Assert::AreEqual (lines, (size_t) view.GetLineCount());
        Assert::IsTrue   (view.GetRows()[1].picture == drawn);
        Assert::IsTrue   (view.HasSelection());

        view.SetPicture (1, taller);
        Assert::IsTrue   ((size_t) view.GetLineCount() > lines);

        view.SetPicture (9, drawn);
    }


    //  A press and a drag on the text go to the selection.
    TEST_METHOD (Drag_GoesToTheSelection)
    {
        DxuiTextView  view;

        LayOut (view, 400, 400);
        view.SetRows ({ MakeRow ({ L"A", L"one" }), MakeRow ({ L"B", L"two" }) });

        Mouse (view, DxuiMouseEventKind::Down, 6 + 3 * 8, 6 + 4);
        Mouse (view, DxuiMouseEventKind::Move, 6 + 5 * 8, 6 + 16 + 4);
        Mouse (view, DxuiMouseEventKind::Up,   6 + 5 * 8, 6 + 16 + 4);

        Assert::AreEqual (std::wstring (L"one\r\nB\ttw"), view.GetSelectionText());
        Assert::IsFalse  (view.IsInteracting());
    }


    //  Proportional text is laid out once a paint has measured its
    //  characters.
    TEST_METHOD (Proportional_LaysOutOnceAPaintMeasures)
    {
        DxuiTextView          view;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;

        LayOut (view, 400, 400);
        view.SetProportional (true);
        view.SetRows ({ MakeRow ({ L"Format", L"WOZ 2" }), MakeRow ({ L"", L"second line" }) });

        Assert::AreEqual (0, view.GetLineCount(), L"Nothing is laid out until a paint measures the characters");

        view.Paint (painter, text, theme);

        Assert::AreEqual (2, view.GetLineCount());
    }
};
