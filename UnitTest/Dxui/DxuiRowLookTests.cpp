#include "Pch.h"

#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"
#include "MockDxuiTheme.h"
#include "Ui/Chrome/CassoTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRowLookTests
//
//  Explorer's row states, each resolved against a theme whose colors are all
//  different, so each assertion shows which color a state takes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiRowLookTests)
{
public:

    struct Theme : public MockDxuiTheme
    {
        uint32_t  ContentHover() const override { return 0xFF4D4D4Du; }
        uint32_t  ContentSelection() const override { return 0xFF505050u; }
        uint32_t  ContentSelectionEdge() const override { return 0xFFC3C3C3u; }
        uint32_t  ContentSelectionInactive() const override { return 0xFF333333u; }
        uint32_t  ContentSelectionMulti() const override { return 0xFF626262u; }
        uint32_t  ContentSelectionMultiEdge() const override { return 0xFF60CDFFu; }
    };


    //  The light theme's pane-without-focus outline, which the dark theme has
    //  none of.
    struct LightTheme : public Theme
    {
        uint32_t  ContentSelectionInactiveEdge() const override { return 0xFF949494u; }
    };


    TEST_METHOD (SelectedRow_PaneNotFocused_TakesTheInactiveOutline)
    {
        LightTheme   light;
        Theme        dark;

        Assert::AreEqual (0xFF949494u, DxuiRowLook::Resolve (light, true, true, false, false).edge);
        Assert::AreEqual (0u,          DxuiRowLook::Resolve (dark,  true, true, false, false).edge);
    }


    //  A list row's highlight is Explorer's box: 2 dip shorter than the row at
    //  top and bottom, ending 4 dip short of the last column's right edge
    //  rather than running across the empty width past it.
    TEST_METHOD (ListRowHighlight_EndsShortOfTheLastColumn)
    {
        DxuiListView                                   list;
        MockDxuiPainter                                painter;
        MockDxuiTextRenderer                           text;
        MockDxuiTheme                                  theme;
        DxuiDpiScaler                                  scaler;
        std::vector<std::vector<DxuiListView::Cell>>   rows (3, std::vector<DxuiListView::Cell> { { L"a", false }, { L"b", false } });
        bool                                           found = false;

        scaler.SetDpi (96);
        list.SetColumns     ({ DxuiListView::Column { L"A", 100 }, DxuiListView::Column { L"B", 60 } });
        list.SetShowHeader  (false);
        list.Layout         (RECT { 0, 0, 400, 300 }, scaler);
        list.SetRows        (std::move (rows));
        list.SetListFocused (true);
        list.SetSelectedRow (0);

        static_cast<IDxuiControl &> (list).Paint (painter, text, theme);

        for (const RecordedPaintCall & call : painter.Calls())
        {
            if (call.kind == RecordedPaintKind::FillRect && call.argb == theme.ContentSelection())
            {
                found = true;
                Assert::AreEqual (156.0f, call.width,  L"to the last column's edge, less 4 dip");
                Assert::AreEqual (26.0f,  call.height, L"2 dip in at top and bottom of a 30 dip row");
                Assert::AreEqual (2.0f,   call.y);
            }
        }

        Assert::IsTrue (found, L"the selected row is filled");
    }


    //  A theme without an outline for a selected row, as Casso's themes are.
    struct NoEdgeTheme : public MockDxuiTheme
    {
        uint32_t  ContentSelectionEdge() const override { return 0; }
    };


    //  The outline's color on the row the keyboard is on, or zero for none, in
    //  a theme without an outline for a selected row.
    static uint32_t  GetKeyboardRowOutline (bool isEnabled, bool isFocused, int row)
    {
        constexpr float                                kRowHeight = 30.0f;
        DxuiListView                                   list;
        MockDxuiPainter                                painter;
        MockDxuiTextRenderer                           text;
        NoEdgeTheme                                    theme;
        DxuiDpiScaler                                  scaler;
        std::vector<std::vector<DxuiListView::Cell>>   rows (3, std::vector<DxuiListView::Cell> { { L"a", false } });
        uint32_t                                       argb  = 0;

        scaler.SetDpi (96);
        list.SetColumns             ({ DxuiListView::Column { L"A", 100 } });
        list.SetShowHeader          (false);
        list.SetAlwaysShowSelection (true);
        list.SetOutlineFocusedRow   (isEnabled);
        list.Layout                 (RECT { 0, 0, 400, 300 }, scaler);
        list.SetRows                (std::move (rows));
        list.SetListFocused         (isFocused);
        list.SetSelectedRow         (row);

        static_cast<IDxuiControl &> (list).Paint (painter, text, theme);

        for (const RecordedPaintCall & call : painter.Calls())
        {
            if (call.kind == RecordedPaintKind::OutlineRect)
            {
                Assert::AreEqual (0u, argb, L"one row is outlined");
                Assert::AreEqual (row, (int) (call.y / kRowHeight));
                argb = call.argb;
            }
        }

        return argb;
    }


    TEST_METHOD (OutlineFocusedRow_ThemeWithoutAnOutline_TakesTheFocusColor)
    {
        uint32_t  ring = MockDxuiTheme::s_kFocusRing;

        Assert::AreEqual (ring, GetKeyboardRowOutline (true,  true,  0));
        Assert::AreEqual (ring, GetKeyboardRowOutline (true,  true,  2), L"on the row the keyboard moved to");
        Assert::AreEqual (0u,   GetKeyboardRowOutline (true,  false, 0), L"the list has no focus");
        Assert::AreEqual (0u,   GetKeyboardRowOutline (false, true,  0), L"off by default");
    }


    TEST_METHOD (SelectedKeyboardRow_FocusedPane_SelectionAndOutline)
    {
        Theme        t;
        DxuiRowLook  look = DxuiRowLook::Resolve (t, true, true, false, true);

        Assert::AreEqual (0xFF505050u, look.fill);
        Assert::AreEqual (0xFFC3C3C3u, look.edge);
    }


    TEST_METHOD (OtherSelectedRow_FocusedPane_MultiFillAndAccentOutline)
    {
        Theme        t;
        DxuiRowLook  look = DxuiRowLook::Resolve (t, true, false, false, true);

        Assert::AreEqual (0xFF626262u, look.fill);
        Assert::AreEqual (0xFF60CDFFu, look.edge);
    }


    TEST_METHOD (SelectedRow_PaneNotFocused_DarkerThanHover_NoOutline)
    {
        Theme        t;
        DxuiRowLook  look = DxuiRowLook::Resolve (t, true, true, false, false);

        Assert::AreEqual (0xFF333333u, look.fill);
        Assert::AreEqual (0u,          look.edge);
    }


    TEST_METHOD (SelectedAndHovered_PaneNotFocused_HoverFillAndOutline)
    {
        Theme        t;
        DxuiRowLook  look = DxuiRowLook::Resolve (t, true, true, true, false);

        Assert::AreEqual (0xFF4D4D4Du, look.fill);
        Assert::AreEqual (0xFFC3C3C3u, look.edge);
    }


    TEST_METHOD (KeyboardRowNotSelected_FocusedPane_OutlineOnly)
    {
        Theme        t;
        DxuiRowLook  look = DxuiRowLook::Resolve (t, false, true, false, true);

        Assert::AreEqual (0u,          look.fill);
        Assert::AreEqual (0xFFC3C3C3u, look.edge);
    }


    TEST_METHOD (HoveredOnly_HoverFillNoOutline)
    {
        Theme        t;
        DxuiRowLook  look = DxuiRowLook::Resolve (t, false, false, true, true);

        Assert::AreEqual (0xFF4D4D4Du, look.fill);
        Assert::AreEqual (0u,          look.edge);
    }


    //  In every theme the drop target's outline is visible on the pane and
    //  beside the selected row, its fill is not the selected row's, and its
    //  label is readable.
    TEST_METHOD (DropTarget_StandsOutBesideTheSelectedRow_InEveryTheme)
    {
        const std::pair<const wchar_t *, CassoTheme>  themes[] =
        {
            { L"Skeuomorphic",   CassoTheme::MakeSkeuomorphic()  },
            { L"Dark modern",    CassoTheme::MakeDarkModern()    },
            { L"Retro terminal", CassoTheme::MakeRetroTerminal() },
            { L"Phosphor",       CassoTheme::MakePhosphor()      },
        };

        for (const auto & [name, theme] : themes)
        {
            AssertDropTargetStandsOut (theme, name);
        }

        AssertDropTargetStandsOut (DxuiTheme::Dark(),  L"Windows dark");
        AssertDropTargetStandsOut (DxuiTheme::Light(), L"Windows light");
    }


    static void  AssertDropTargetStandsOut (const IDxuiTheme & theme, const wchar_t * name)
    {
        constexpr float  kReadable = 4.5f;
        uint32_t         pane      = theme.ContentBackground() | 0xFF000000u;
        uint32_t         selected  = DxuiColor::Composite (theme.ContentSelection(), pane);
        DxuiRowLook      drop      = DxuiRowLook::ResolveDropTarget (theme);


        Assert::IsTrue (DxuiColor::ComputeContrastRatio (drop.edge, pane)     >= DxuiRowLook::kDropEdgeContrast, name);
        Assert::IsTrue (DxuiColor::ComputeContrastRatio (drop.edge, selected) >= DxuiRowLook::kDropEdgeContrast, name);
        Assert::IsTrue (DxuiColor::ComputeContrastRatio (theme.Foreground(), drop.fill) >= kReadable, name);
        Assert::AreNotEqual (selected, drop.fill, name);
    }
};
