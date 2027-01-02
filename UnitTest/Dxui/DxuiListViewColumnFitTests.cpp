#include "Pch.h"
#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"
#include "MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiListViewColumnFitTests
//
//  Column widths belong to the view rather than to what it is showing: a
//  refill leaves them where they are, and a divider double-click fits one to
//  its content on demand.
//
//  Fitting needs the text renderer, which only the paint pass holds, so a fit
//  is asked for by the click and taken on the next paint.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiListViewColumnFitTests)
{
public:

    static constexpr int  kDividerX = 200;   // the Name column's right edge



    struct Fixture
    {
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        DxuiListView          list;

        void  Build (const wchar_t * name)
        {
            DxuiDpiScaler                                 scaler;
            std::vector<DxuiListView::Column>             cols;
            std::vector<std::vector<DxuiListView::Cell>>  data;
            int                                           i = 0;

            scaler.SetDpi (96);

            cols.push_back (DxuiListView::Column { L"Name", 200 });
            cols.push_back (DxuiListView::Column { L"Size", 100 });

            for (i = 0; i < 40; i++)
            {
                data.push_back ({ DxuiListView::Cell { name, false },
                                  DxuiListView::Cell { L"1 KB", false } });
            }

            list.SetColumns        (std::move (cols));
            list.SetShowHeader     (true);
            list.SetPreciseAutoFit (true);   // as the file browser does
            list.SetRows           (std::move (data));
            list.Layout            (RECT { 0, 0, 600, 400 }, scaler);
        }

        void  Paint()
        {
            painter.Reset();
            list.Paint (painter, text, theme);
        }

        void  PressDivider()
        {
            DxuiMouseEvent  ev;

            ev.button      = DxuiMouseButton::Left;
            ev.positionDip = POINT { kDividerX, 10 };   // inside the header strip

            ev.kind = DxuiMouseEventKind::Down;
            list.AsControl().OnMouse (ev);

            ev.kind = DxuiMouseEventKind::Up;
            list.AsControl().OnMouse (ev);
        }
    };



    TEST_METHOD (ARefillLeavesTheColumnsWhereTheyAre)
    {
        Fixture                                       f;
        std::vector<std::vector<DxuiListView::Cell>>  wider;
        int                                           before = 0;
        int                                           i      = 0;

        f.Build (L"short.txt");
        f.Paint();

        //  The columns' own total, which grows if a refill re-measures them.
        before = f.list.GetContentWidthPx();

        Assert::IsTrue (before > 0, L"The columns have been measured once");

        //  A folder whose names are far longer arrives.
        for (i = 0; i < 40; i++)
        {
            wider.push_back ({ DxuiListView::Cell { L"a-very-much-longer-file-name-indeed.txt", false },
                               DxuiListView::Cell { L"1 KB", false } });
        }

        f.list.SetRows (std::move (wider));
        f.Paint();

        Assert::AreEqual (before, f.list.GetContentWidthPx(),
                          L"New rows do not re-size the columns");
    }



    TEST_METHOD (ADividerDoubleClickFitsThatColumn)
    {
        Fixture  f;

        f.Build (L"a-name-wider-than-the-column-was-given.txt");
        f.Paint();

        Assert::AreEqual (-1, f.list.GetColumnOverrideWidthPx (0), L"No width of its own yet");

        //  Two presses on the divider inside the double-click time.
        f.PressDivider();
        f.PressDivider();

        //  The fit is taken on the next paint, once the content is measured.
        f.Paint();

        Assert::IsTrue (f.list.GetColumnOverrideWidthPx (0) > 0,
                        L"The column now has a width of its own, fitted to its content");
    }



    //  The file browser's columns: a stretch Name column first, then others.
    static void  BuildWithStretchName (DxuiListView & list)
    {
        DxuiDpiScaler                                 scaler;
        std::vector<std::vector<DxuiListView::Cell>>  rows;
        int                                           i = 0;

        scaler.SetDpi (96);

        for (i = 0; i < 20; i++)
        {
            rows.push_back ({ DxuiListView::Cell { L"file.txt", false }, DxuiListView::Cell { L"TXT", false } });
        }

        list.SetColumns    ({ DxuiListView::Column { L"Name", 200, true }, DxuiListView::Column { L"Type", 100 } });
        list.SetShowHeader (true);
        list.SetRows       (std::move (rows));
        list.Layout        (RECT { 0, 0, 600, 400 }, scaler);
    }



    static int  FindDividerX (const DxuiListView & list, int column)
    {
        int  x = 0;

        for (x = 0; x < 600; x++)
        {
            if (list.HitTestColumnResize (x, 10, 4) == column)
            {
                return x;
            }
        }

        return -1;
    }



    TEST_METHOD (TheStretchColumnsDividerCanBeGrabbed)
    {
        DxuiListView  list;
        int           x = 0;

        BuildWithStretchName (list);

        x = FindDividerX (list, 0);

        //  Name absorbs the spare width by default, which is no reason it
        //  cannot be given a width of its own.
        Assert::IsTrue (x >= 0, L"The Name column's divider can be grabbed");
        Assert::IsTrue (list.AsControl().GetCursorForPoint (POINT { x, 10 }) == IDC_SIZEWE, L"and shows the resize cursor");
    }



    TEST_METHOD (DraggingTheStretchColumnsDivider_ChangesItsWidth)
    {
        DxuiListView    list;
        DxuiMouseEvent  ev;
        int             x = 0;

        BuildWithStretchName (list);

        x = FindDividerX (list, 0);
        Assert::IsTrue (x >= 0);

        ev.button = DxuiMouseButton::Left;

        ev.kind        = DxuiMouseEventKind::Down;
        ev.positionDip = POINT { x, 10 };
        list.AsControl().OnMouse (ev);

        ev.kind        = DxuiMouseEventKind::Move;
        ev.positionDip = POINT { x - 60, 10 };
        list.AsControl().OnMouse (ev);

        ev.kind = DxuiMouseEventKind::Up;
        list.AsControl().OnMouse (ev);

        Assert::IsTrue (list.GetColumnOverrideWidthPx (0) > 0, L"The drag gave Name a width of its own");
    }



    TEST_METHOD (ACellsTextRect_IsWhereAnEditBoxCoversIt)
    {
        DxuiListView  list;
        RECT          first  = {};
        RECT          second = {};

        BuildWithStretchName (list);

        Assert::IsTrue (list.GetCellTextRectPx (0, 0, first));
        Assert::IsTrue (list.GetCellTextRectPx (1, 0, second));

        Assert::AreEqual (second.top - first.top, first.bottom - first.top, L"Rows stack a row apart");
        Assert::IsTrue   (first.top >= list.GetHeaderHeightPx(), L"below the header");
        Assert::IsTrue   (first.left > 0 && first.right > first.left, L"inside the Name column, past its padding");

        list.SetTopRow (5);
        Assert::IsFalse (list.GetCellTextRectPx (0, 0, first), L"A row scrolled out of view has no rect");
    }



    TEST_METHOD (KeyboardMenuPoint_IsUnderTheSelectedName_ScrolledIntoView)
    {
        DxuiListView  list;
        RECT          name   = {};
        RECT          bounds = {};
        POINT         at     = {};

        BuildWithStretchName (list);

        bounds = list.GetBounds();

        list.SetSelectedRow (0);
        list.SetTopRow (5);

        at = list.GetKeyboardMenuPoint();

        Assert::IsTrue   (list.GetCellTextRectPx (0, 0, name), L"The selected row is scrolled back into view");
        Assert::AreEqual (bounds.left + name.left,  at.x);
        Assert::AreEqual (bounds.top  + name.bottom, at.y);
    }



    TEST_METHOD (KeyboardMenuPoint_NothingSelected_IsTheRowsTopLeft)
    {
        DxuiListView  list;
        RECT          bounds = {};
        POINT         at     = {};

        BuildWithStretchName (list);

        bounds = list.GetBounds();
        at     = list.GetKeyboardMenuPoint();

        Assert::AreEqual (bounds.left, at.x);
        Assert::AreEqual (bounds.top + list.GetHeaderHeightPx(), at.y);
    }



    TEST_METHOD (ASinglePressOnADividerFitsNothing)
    {
        Fixture  f;

        f.Build (L"a-name-wider-than-the-column-was-given.txt");
        f.Paint();

        f.PressDivider();
        f.Paint();

        Assert::AreEqual (-1, f.list.GetColumnOverrideWidthPx (0),
                          L"One press starts a drag rather than fitting");
    }


    //  The rows draw by GDI's advances, so the columns are fitted by them too:
    //  a name measured by DirectWrite's narrower advances would be cut short.
    TEST_METHOD (AFittedColumnShowsItsWidestNameWhole)
    {
        MockDxuiPainter                               painter;
        MockDxuiTextRenderer                          text;
        MockDxuiTheme                                 theme;
        DxuiListView                                  list;
        DxuiDpiScaler                                 scaler;
        std::vector<std::vector<DxuiListView::Cell>>  data;
        bool                                          whole = false;

        scaler.SetDpi (96);
        text.SetGdiGlyphWidth (9.0f);

        data.push_back ({ DxuiListView::Cell { L"HardPressed.CDV", false } });

        list.SetColumns        ({ DxuiListView::Column { L"Name", 0 } });
        list.SetShowHeader     (true);
        list.SetPreciseAutoFit (true);
        list.SetRows           (std::move (data));
        list.Layout            (RECT { 0, 0, 600, 400 }, scaler);
        list.Paint             (painter, text, theme);

        for (const RecordedTextCall & call : text.Calls())
        {
            whole = whole || (call.kind == RecordedTextKind::DrawString && call.text == L"HardPressed.CDV");
        }

        Assert::IsTrue (whole, L"the name is drawn whole");
    }

    //  A requested fit is measured by GDI's advances too, so the values of a
    //  fixed column fitted to them are drawn whole.
    TEST_METHOD (AFitAskedForShowsTheWidestValueWhole)
    {
        static constexpr int  kSizeDip = 80;

        MockDxuiPainter                               painter;
        MockDxuiTextRenderer                          text;
        MockDxuiTheme                                 theme;
        DxuiListView                                  list;
        DxuiDpiScaler                                 scaler;
        std::vector<std::vector<DxuiListView::Cell>>  data;
        bool                                          whole = false;

        scaler.SetDpi (96);
        text.SetGdiGlyphWidth (9.0f);

        data.push_back ({ DxuiListView::Cell { L"120 bytes", false } });

        list.SetColumns    ({ DxuiListView::Column { L"Size", kSizeDip } });
        list.SetShowHeader (true);
        list.SetRows       (std::move (data));
        list.Layout        (RECT { 0, 0, 600, 400 }, scaler);

        list.AutoFitColumnToContent (0);
        list.Paint (painter, text, theme);

        for (const RecordedTextCall & call : text.Calls())
        {
            whole = whole || (call.kind == RecordedTextKind::DrawString && call.text == L"120 bytes");
        }

        Assert::IsTrue (whole, L"the size is drawn whole");
    }



    //  Keeps every text measured, so a test can tell which cells were.
    class CountingTextRenderer : public MockDxuiTextRenderer
    {
    public:
        HRESULT  MeasureString (const wchar_t * text, float fontSizeDip, const wchar_t * fontFamily, float & outWidthDip, float & outHeightDip) override
        {
            measured.push_back (text);
            return MockDxuiTextRenderer::MeasureString (text, fontSizeDip, fontFamily, outWidthDip, outHeightDip);
        }

        int  CountMeasured (const wchar_t * text) const
        {
            return (int) std::count (measured.begin(), measured.end(), std::wstring (text));
        }

        std::vector<std::wstring>  measured;
    };



    static std::vector<std::vector<DxuiListView::Cell>>  MakeRows (const wchar_t * value)
    {
        constexpr int                                 kRows = 4;
        std::vector<std::vector<DxuiListView::Cell>>  rows;



        for (int i = 0; i < kRows; i++)
        {
            rows.push_back ({ DxuiListView::Cell { value, false } });
        }

        return rows;
    }



    //  A debugger pane refills every frame. In the monospaced face a cell no
    //  longer than one already measured cannot widen its column, so only a
    //  longer one, or one with characters outside printable ASCII, is
    //  measured again.
    TEST_METHOD (AMonospacedCellNoLongerThanOneMeasuredIsNotMeasuredAgain)
    {
        MockDxuiPainter       painter;
        MockDxuiTheme         theme;
        CountingTextRenderer  text;
        DxuiListView          list;
        DxuiDpiScaler         scaler;
        int                   before = 0;



        scaler.SetDpi (96);

        list.SetColumns        ({ DxuiListView::Column { L"Value", 0 } });
        list.SetShowHeader     (true);
        list.SetMonospace      (true);
        list.SetPreciseAutoFit (true);
        list.SetRefitOnSetRows (true);
        list.SetRows           (MakeRows (L"$12"));
        list.Layout            (RECT { 0, 0, 600, 400 }, scaler);
        list.Paint             (painter, text, theme);

        Assert::AreEqual (1, text.CountMeasured (L"$12"), L"the first of four equal cells is measured, the rest are not");

        before = list.GetContentWidthPx();

        list.SetRows (MakeRows (L"$34"));
        list.Paint   (painter, text, theme);

        Assert::AreEqual (0, text.CountMeasured (L"$34"), L"text as long is not measured");

        list.SetRows (MakeRows (L"$123456789ABC"));
        list.Paint   (painter, text, theme);

        Assert::AreEqual (1, text.CountMeasured (L"$123456789ABC"), L"longer text is");
        Assert::IsTrue (list.GetContentWidthPx() > before, L"and widens the column");

        list.SetRows (MakeRows (L"\x2192"));
        list.Paint   (painter, text, theme);

        Assert::AreEqual (4, text.CountMeasured (L"\x2192"), L"an arrow is measured however short");
    }


    //  A monospaced cell too narrow for its text is cut at the edge, unless
    //  its column has another cut chosen.
    TEST_METHOD (AMonospacedColumnCanEndCutTextInAnEllipsis)
    {
        const std::wstring  kText = L"Received, 10 dropped (overrun)";



        for (DxuiElide elide : { DxuiElide::None, DxuiElide::Tail })
        {
            MockDxuiPainter       painter;
            MockDxuiTextRenderer  text;
            MockDxuiTheme         theme;
            DxuiListView          list;
            DxuiDpiScaler         scaler;
            DxuiListView::Column  column { L"Direction", 60 };
            bool                  isWhole = false;



            scaler.SetDpi (96);
            column.elide = elide;

            list.SetColumns   ({ column });
            list.SetMonospace (true);
            list.SetRows      (MakeRows (kText.c_str()));
            list.Layout       (RECT { 0, 0, 600, 400 }, scaler);
            list.Paint        (painter, text, theme);

            isWhole = std::ranges::any_of (text.Calls(), [&] (const auto & call) { return call.text == kText; });

            Assert::AreEqual (elide == DxuiElide::None, isWhole);
        }
    }


    //  A list whose rows come from a provider never measures them; the text
    //  noted for a fitted column is measured at the next paint, once, and
    //  the column is as wide as the widest of it. A reset, as a text zoom
    //  makes, measures the noted text again.
    TEST_METHOD (NotedTextFitsAProvidersColumn)
    {
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        DxuiListView          list;
        DxuiDpiScaler         scaler;
        int                   narrow = 0;
        int                   wide   = 0;



        scaler.SetDpi (96);
        text.SetCannedMetrics (L"Read",                    SIZE { 40,  14 });
        text.SetCannedMetrics (L"Motor command off label", SIZE { 160, 14 });

        list.SetColumns        ({ DxuiListView::Column { L"", 0 }, DxuiListView::Column { L"Detail", 0, true } });
        list.SetShowHeader     (true);
        list.SetPreciseAutoFit (true);
        list.SetRowProvider    (100, [] (int, std::vector<DxuiListView::Cell> & out) { out.assign (2, DxuiListView::Cell { L"x", false }); });
        list.Layout            (RECT { 0, 0, 600, 400 }, scaler);

        list.NoteFitText (0, L"Read");
        list.Paint (painter, text, theme);
        narrow = list.GetColumnEffectiveWidthPx (0);

        list.NoteFitText (0, L"Motor command off label");
        list.Paint (painter, text, theme);
        wide = list.GetColumnEffectiveWidthPx (0);

        Assert::IsTrue   (narrow >= 40,         L"as wide as the first label");
        Assert::IsTrue   (wide   >= 160,        L"as wide as the widest");
        Assert::IsTrue   (wide - narrow >= 120, L"widened by the difference");

        list.NoteFitText (0, L"Read");
        list.Paint (painter, text, theme);
        Assert::AreEqual (wide, list.GetColumnEffectiveWidthPx (0), L"a label noted again changes nothing");

        list.ResetAutoFit();
        list.Paint (painter, text, theme);
        Assert::AreEqual (wide, list.GetColumnEffectiveWidthPx (0), L"measured again after a reset");
    }


    //  A filter set on a column measures the columns again, the noted text
    //  with them, so a provider's fitted column is as wide as the noted text.
    TEST_METHOD (AFilterMeasuresTheNotedTextAgain)
    {
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        DxuiListView          list;
        DxuiDpiScaler         scaler;
        int                   wide   = 0;



        scaler.SetDpi (96);
        text.SetCannedMetrics (L"Motor command off label", SIZE { 160, 14 });

        list.SetColumns        ({ DxuiListView::Column { L"", 0 }, DxuiListView::Column { L"Detail", 0, true } });
        list.SetShowHeader     (true);
        list.SetPreciseAutoFit (true);
        list.SetRowProvider    (100, [] (int, std::vector<DxuiListView::Cell> & out) { out.assign (2, DxuiListView::Cell { L"x", false }); });
        list.Layout            (RECT { 0, 0, 600, 400 }, scaler);

        list.NoteFitText (0, L"Motor command off label");
        list.Paint (painter, text, theme);
        wide = list.GetColumnEffectiveWidthPx (0);

        list.SetColumnFiltered (1, true);
        list.Paint (painter, text, theme);

        Assert::IsTrue   (wide >= 160);
        Assert::AreEqual (wide, list.GetColumnEffectiveWidthPx (0), L"the noted text measured again");
    }


    //  A short header has the sort arrow at a heading's right end, which is
    //  where a filter button is too: the arrow is drawn left of the button.
    TEST_METHOD (ASortArrowAtTheRightEndIsLeftOfTheFilterButton)
    {
        MockDxuiPainter                 painter;
        MockDxuiTextRenderer            text;
        MockDxuiTheme                   theme;
        DxuiListView                    list;
        DxuiDpiScaler                   scaler;
        std::vector<RecordedPaintCall>  lines;



        scaler.SetDpi (96);

        list.SetColumns         ({ DxuiListView::Column { L"Name", 200 }, DxuiListView::Column { L"Kind", 100 } });
        list.SetShowHeader      (true);
        list.SetHeaderHeightDip (20);
        list.SetRows            ({ { DxuiListView::Cell { L"a", false }, DxuiListView::Cell { L"Memory", false } } });
        list.SetColumnFilter    (1, true, true);
        list.SetSortIndicator   (1, false);
        list.Layout             (RECT { 0, 0, 600, 400 }, scaler);
        list.Paint              (painter, text, theme);

        for (const RecordedPaintCall & call : painter.Calls())
        {
            if (call.kind == RecordedPaintKind::DrawLine)
            {
                lines.push_back (call);
            }
        }

        //  The filter button's two strokes, then the arrow's two.
        Assert::AreEqual ((size_t) 4, lines.size());
        Assert::AreEqual (lines[0].y, lines[2].y, L"the arrow is beside the button, not above the title");
        Assert::IsTrue   (lines[2].x + lines[2].width <= lines[0].x, L"the arrow's first stroke ends left of the button");
        Assert::IsTrue   (lines[3].x + lines[3].width <= lines[0].x, L"and its second");
    }


    //  A list set to always have its filter buttons draws one on each
    //  filterable heading without the pointer, and Alt+Down on a heading
    //  opens its filter, as a press on the button does.
    TEST_METHOD (AFilterButtonCanAlwaysBeThereAndOpensFromTheKeyboard)
    {
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        DxuiListView          list;
        DxuiDpiScaler         scaler;
        DxuiKeyEvent          key;
        int                   opened = -1;
        RECT                  place  = {};
        size_t                lines  = 0;



        scaler.SetDpi (96);

        list.SetColumns            ({ DxuiListView::Column { L"Name", 200 }, DxuiListView::Column { L"Kind", 100 } });
        list.SetShowHeader         (true);
        list.SetHeaderHeightDip    (20);
        list.SetRows               ({ { DxuiListView::Cell { L"a", false }, DxuiListView::Cell { L"Memory", false } } });
        list.SetColumnFilter       (1, true, false);
        list.SetFilterAlwaysShown  (true);
        list.SetKeyboardColumnNav  (true);
        list.SetOnHeaderFilter     ([&] (int column, RECT chevron) { opened = column; place = chevron; });
        list.Layout                (RECT { 0, 0, 600, 400 }, scaler);
        list.Paint                 (painter, text, theme);

        for (const RecordedPaintCall & call : painter.Calls())
        {
            lines += (call.kind == RecordedPaintKind::DrawLine) ? 1 : 0;
        }

        Assert::AreEqual ((size_t) 2, lines, L"the button's two strokes");

        key.kind = DxuiKeyEventKind::Down;
        key.vk   = VK_TAB;
        (void) list.OnKey (key);
        (void) list.OnKey (key);
        key.vk   = VK_RIGHT;
        (void) list.OnKey (key);
        key.vk   = VK_DOWN;
        key.alt  = true;
        Assert::IsTrue   (list.OnKey (key));
        Assert::AreEqual (1, opened);
        Assert::AreEqual (300L, place.right, L"under the button at the heading's right end");

        //  Once the column is filtered, a funnel is there instead.
        list.SetColumnFilter (1, true, true);
        painter.Reset();
        lines = 0;
        list.Paint           (painter, text, theme);

        for (const RecordedPaintCall & call : painter.Calls())
        {
            lines += (call.kind == RecordedPaintKind::DrawLine) ? 1 : 0;
        }

        Assert::AreEqual ((size_t) 5, lines, L"the funnel's strokes");
    }


    //  A dense list has the sort arrow above the title, as a taller one does. A
    //  filter button is there only under the pointer, with the keyboard, or
    //  while its column is filtered.
    TEST_METHOD (ADenseHeadingIsAsFileExplorersIs)
    {
        static constexpr float           kDenseFontDip   = 12.0f;
        static constexpr int             kDenseHeaderDip = 22;
        MockDxuiPainter                  painter;
        MockDxuiTextRenderer             text;
        MockDxuiTheme                    theme;
        DxuiListView                     list;
        DxuiDpiScaler                    scaler;
        DxuiKeyEvent                     key;
        DxuiMouseEvent                   mouse;
        std::vector<RecordedPaintCall>   lines;
        auto                             paint = [&]
        {
            painter.Reset();
            lines.clear();
            list.Paint (painter, text, theme);
            std::ranges::copy_if (painter.Calls(), std::back_inserter (lines), [] (const RecordedPaintCall & call) { return call.kind == RecordedPaintKind::DrawLine; });

            return lines.size();
        };



        scaler.SetDpi (96);

        list.SetFontSizeDip       (kDenseFontDip);
        list.SetColumns           ({ DxuiListView::Column { L"Name", 200 }, DxuiListView::Column { L"Kind", 100 } });
        list.SetShowHeader        (true);
        list.SetHeaderHeightDip   (kDenseHeaderDip);
        list.SetRows              ({ { DxuiListView::Cell { L"a", false }, DxuiListView::Cell { L"Memory", false } } });
        list.SetColumnFilter      (1, true, false);
        list.SetKeyboardColumnNav (true);
        list.SetSortIndicator     (1, false);
        list.Layout               (RECT { 0, 0, 600, 400 }, scaler);

        Assert::AreEqual ((size_t) 2, paint(), L"the arrow's two strokes and no button");
        Assert::AreEqual (250.0f, lines[0].x + lines[0].width, 0.6f, L"the arrow is at the heading's middle");
        Assert::IsTrue   (lines[0].y + lines[0].height <= 4.0f, L"and at its top");

        mouse.kind        = DxuiMouseEventKind::Move;
        mouse.positionDip = { 220, kDenseHeaderDip / 2 };
        (void) list.AsControl().OnMouse (mouse);
        Assert::AreEqual ((size_t) 4, paint(), L"the button, under the pointer");

        mouse.positionDip = { 220, 300 };
        (void) list.AsControl().OnMouse (mouse);
        Assert::AreEqual ((size_t) 2, paint());

        key.kind = DxuiKeyEventKind::Down;
        key.vk   = VK_TAB;
        (void) list.OnKey (key);
        (void) list.OnKey (key);
        key.vk   = VK_RIGHT;
        (void) list.OnKey (key);
        Assert::AreEqual (1, list.GetFocusedHeaderColumn());
        Assert::AreEqual ((size_t) 4, paint(), L"with the keyboard");

        list.SetFocusedHeaderColumn (-1);
        Assert::AreEqual ((size_t) 2, paint());

        list.SetColumnFilter (1, true, true);
        Assert::AreEqual ((size_t) 4, paint(), L"filtered");
    }


    //  A column fitted by counting characters makes room for an icon ahead
    //  of a cell's text, as the trace's "next" row has the PC's marker, when
    //  that row comes after the column was first fitted.
    TEST_METHOD (AnIconWidensACountedColumn)
    {
        MockDxuiPainter                        painter;
        MockDxuiTextRenderer                   text;
        MockDxuiTheme                          theme;
        DxuiListView                           list;
        DxuiDpiScaler                          scaler;
        auto                                   marker = std::make_shared<DxuiIconImage>();
        int                                    before = 0;
        int                                    after  = 0;



        scaler.SetDpi (96);

        list.SetColumns        ({ DxuiListView::Column { L"", 0 }, DxuiListView::Column { L"Rest", 0, true } });
        list.SetPreciseAutoFit (false);
        list.SetRowProvider    (1, [&marker] (int row, std::vector<DxuiListView::Cell> & out)
        {
            out.assign (2, DxuiListView::Cell { L"next", false });
            out[0].icon = (row == 1) ? marker : nullptr;
        });
        list.Layout            (RECT { 0, 0, 600, 400 }, scaler);

        list.Paint (painter, text, theme);
        before = list.GetColumnEffectiveWidthPx (0);

        list.SetVirtualRowCount (2);
        list.Paint (painter, text, theme);
        after = list.GetColumnEffectiveWidthPx (0);

        Assert::IsTrue (after > before, L"wider by the icon and its gap");
    }


    //  With grow-to-visible-rows on, a row set after the first paint whose
    //  text measures wider than the column grows it at the next paint: the
    //  width is the text as measured, not a count of its characters.
    TEST_METHOD (GrowToVisibleRows_WidensAFittedColumnForRowsSetLater)
    {
        DxuiListView                                  list;
        std::vector<std::vector<DxuiListView::Cell>>  rows;
        DxuiDpiScaler                                 scaler;
        MockDxuiPainter                               painter;
        MockDxuiTextRenderer                          text;
        MockDxuiTheme                                 theme;
        int                                           before = 0;



        scaler.SetDpi (96);
        list.SetColumns                  ({ DxuiListView::Column { L"Origin", 0, false } });
        list.SetGrowColumnsToVisibleRows (true);
        list.SetRows                     ({ { DxuiListView::Cell { L"ab", false } } });
        list.Layout                      (RECT { 0, 0, 600, 300 }, scaler);
        list.Paint                       (painter, text, theme);

        before = list.GetColumnEffectiveWidthPx (0);

        text.SetCannedMetrics (L"WWWW", SIZE { 400, 16 });
        rows.push_back ({ DxuiListView::Cell { L"WWWW", false } });
        list.SetRows (std::move (rows));
        list.Paint   (painter, text, theme);
        list.Paint   (painter, text, theme);

        Assert::IsTrue (before < 400,                              L"the column started narrower than the new text");
        Assert::IsTrue (list.GetColumnEffectiveWidthPx (0) >= 400, L"and grew to the text as measured");
    }


    //  A column the user dragged isn't grown, however wide the rows set
    //  after it.
    TEST_METHOD (GrowToVisibleRows_LeavesAColumnTheUserSized)
    {
        DxuiListView                                  list;
        std::vector<std::vector<DxuiListView::Cell>>  rows;
        DxuiDpiScaler                                 scaler;
        MockDxuiPainter                               painter;
        MockDxuiTextRenderer                          text;
        MockDxuiTheme                                 theme;



        scaler.SetDpi (96);
        list.SetColumns                  ({ DxuiListView::Column { L"Origin", 0, false } });
        list.SetGrowColumnsToVisibleRows (true);
        list.SetRows                     ({ { DxuiListView::Cell { L"ab", false } } });
        list.Layout                      (RECT { 0, 0, 600, 300 }, scaler);
        list.Paint                       (painter, text, theme);
        list.SetColumnOverrideWidthPx    (0, 90);

        text.SetCannedMetrics (L"WWWW", SIZE { 400, 16 });
        rows.push_back ({ DxuiListView::Cell { L"WWWW", false } });
        list.SetRows (std::move (rows));
        list.Paint   (painter, text, theme);
        list.Paint   (painter, text, theme);

        Assert::AreEqual (90, list.GetColumnEffectiveWidthPx (0), L"the width the user set");
    }


    //  A cell cut short by its column has its whole text as its tip in a
    //  list set to SetCutTextTips, and no tip otherwise; a cell that fits
    //  never has one.
    TEST_METHOD (ACutCellsTipIsItsWholeTextWhenAsked)
    {
        static constexpr const wchar_t * kpszLong = L"$0300: A9 41 8D 00 04 60 EA EA EA EA EA EA";

        MockDxuiPainter                               painter;
        MockDxuiTextRenderer                          text;
        MockDxuiTheme                                 theme;
        DxuiListView                                  list;
        DxuiDpiScaler                                 scaler;
        std::vector<DxuiListView::Column>             cols;
        std::vector<std::vector<DxuiListView::Cell>>  data;
        DxuiTip                                       tip;
        POINT                                         over    = {};
        RECT                                          cell    = {};



        scaler.SetDpi (96);
        cols.push_back (DxuiListView::Column { L"Value", 60 });
        cols.push_back (DxuiListView::Column { L"Type",  300 });
        data.push_back ({ DxuiListView::Cell { kpszLong, false }, DxuiListView::Cell { L"Pointer", false } });

        list.SetColumns (std::move (cols));
        list.SetRows    (std::move (data));
        list.Layout     (RECT { 0, 0, 600, 400 }, scaler);
        list.Paint      (painter, text, theme);

        Assert::IsTrue (list.GetCellTextRectPx (0, 0, cell));
        over = POINT { (cell.left + cell.right) / 2, (cell.top + cell.bottom) / 2 };

        Assert::IsFalse (list.TryGetTip (over, tip), L"no tip with SetCutTextTips off");

        list.SetCutTextTips (true);
        Assert::IsTrue   (list.TryGetTip (over, tip), L"the cut cell's tip");
        Assert::AreEqual (std::wstring (kpszLong), tip.text);

        Assert::IsTrue  (list.GetCellTextRectPx (0, 1, cell));
        Assert::IsFalse (list.TryGetTip (POINT { (cell.left + cell.right) / 2, (cell.top + cell.bottom) / 2 }, tip), L"no tip for a cell that fits");
    }
};
