#include "Pch.h"

#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"
#include "MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbarTests
//
//  The strip driven headlessly through its host-forwarded handlers, with no
//  popup host, so the drop-down is the in-window path and every rect is
//  arithmetic on the mock's fixed glyph width.
//
//  Five commands in two groups. At 96 dpi every entry costs 10 + 15 + 10 =
//  35 px as an icon alone and 35 + 7 + 7 * label px labeled; the strip pads
//  10 px a side, 4 px between neighbors and 18 px across a group change. The
//  widths the overflow tests use are computed from those numbers rather than
//  typed in, so a change to a metric moves the test with it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiToolbarTests)
{
public:

    static constexpr int  s_kGlyphPx   = 7;     // MockDxuiTextRenderer's fixed advance
    static constexpr int  s_kPadPx     = 10;
    static constexpr int  s_kIconPx    = 15;
    static constexpr int  s_kIconGapPx = 7;
    static constexpr int  s_kBarPadPx  = 10;
    static constexpr int  s_kBtnGapPx  = 4;
    static constexpr int  s_kGroupGap  = 18;
    static constexpr int  s_kBandPx    = 42;

    static int  CollapsedPx()                     { return s_kPadPx * 2 + s_kIconPx; }
    static int  LabeledPx   (const wchar_t * s)   { return CollapsedPx() + s_kIconGapPx + s_kGlyphPx * (int) wcslen (s); }


    //
    //  A stub custom entry that records what it was asked and answers with
    //  fixed numbers, so the widget's delegation is visible from outside.
    //
    struct StubEntry : public IDxuiToolbarCustomEntry
    {
        int   widthCalls   = 0;
        int   layoutCalls  = 0;
        int   paintCalls   = 0;
        int   tipCalls     = 0;
        int   clickCalls   = 0;
        bool  lastLabeled  = true;
        bool  consumeClick = true;
        int   minWidth     = -1;    // GetMinWidthPx, or the width when negative
        RECT  lastRc       = {};

        int  GetWidthPx (bool labeled, const DxuiDpiScaler & scaler, IDxuiTextRenderer * text) const override
        {
            (void) scaler; (void) text;
            const_cast<StubEntry *> (this)->widthCalls++;
            return labeled ? 90 : 35;
        }

        int  GetMinWidthPx (bool labeled, const DxuiDpiScaler & scaler, IDxuiTextRenderer * text) const override
        {
            return (minWidth >= 0) ? minWidth : GetWidthPx (labeled, scaler, text);
        }

        void  Layout (const RECT & rc, bool labeled, const DxuiDpiScaler & scaler) override
        {
            (void) scaler;
            layoutCalls++;
            lastRc      = rc;
            lastLabeled = labeled;
        }

        void  Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme,
                     bool hovered, bool pressed, bool labeled) override
        {
            (void) painter; (void) text; (void) theme; (void) hovered; (void) pressed; (void) labeled;
            paintCalls++;
        }

        const wchar_t *  GetTooltipAt (int x, int y, RECT & anchor) const override
        {
            (void) x; (void) y; (void) anchor;
            const_cast<StubEntry *> (this)->tipCalls++;
            return nullptr;
        }

        bool  OnClick (int x, int y) override
        {
            (void) x; (void) y;
            clickCalls++;
            return consumeClick;
        }
    };


    //
    //  Five commands: three in group 0, two in group 1. Every dispatch counts
    //  and remembers who fired; `delta` is the toggle's state and `enabled`
    //  the fourth command's availability.
    //
    struct Fixture
    {
        std::shared_ptr<DxuiCommand>  alpha          = std::make_shared<DxuiCommand>();
        std::shared_ptr<DxuiCommand>  beta           = std::make_shared<DxuiCommand>();
        std::shared_ptr<DxuiCommand>  gamma          = std::make_shared<DxuiCommand>();
        std::shared_ptr<DxuiCommand>  delta          = std::make_shared<DxuiCommand>();
        std::shared_ptr<DxuiCommand>  eps            = std::make_shared<DxuiCommand>();
        std::shared_ptr<DxuiCommand>  rowA           = std::make_shared<DxuiCommand>();
        std::shared_ptr<DxuiCommand>  rowB           = std::make_shared<DxuiCommand>();
        std::shared_ptr<DxuiCommand>  rowC           = std::make_shared<DxuiCommand>();
        int                           dispatched     = 0;
        int                           lastDispatched = -1;
        bool                          deltaChecked   = false;
        bool                          gammaEnabled   = true;
        int                           checkedRow     = 1;
        std::vector<int>              previews;
        std::vector<int>              commits;
        uint64_t                      nowMs          = 10000;
        DxuiToolbar                   bar;
        MockDxuiTextRenderer          text;
        MockDxuiPainter               painter;
        MockDxuiTheme                 theme;
        DxuiDpiScaler                 scaler;

        Fixture()
        {
            DxuiCommand *    cmds[5] = { alpha.get(), beta.get(), gamma.get(), delta.get(), eps.get() };
            const wchar_t *  labels[5] = { L"Alpha", L"Bb", L"Gamma", L"Delta", L"E" };

            for (int i = 0; i < 5; i++)
            {
                cmds[i]->id       = i + 1;
                cmds[i]->label    = labels[i];
                cmds[i]->glyph    = L"x";
                cmds[i]->dispatch = [this, i] () { dispatched++; lastDispatched = i + 1; };
            }

            alpha->tip        = L"Alpha does a thing";
            gamma->isEnabled  = [this] () { return gammaEnabled; };
            delta->isChecked  = [this] () { return deltaChecked; };
            delta->dispatch   = [this] () { deltaChecked = !deltaChecked; dispatched++; lastDispatched = 4; };

            rowA->id = 10; rowA->label = L"Row A"; rowA->isChecked = [this] () { return checkedRow == 0; };
            rowB->id = 11; rowB->label = L"Row B"; rowB->isChecked = [this] () { return checkedRow == 1; };
            rowC->id = 12; rowC->label = L"Row C"; rowC->isChecked = [this] () { return checkedRow == 2; };

            bar.SetTextRenderer (&text);
            bar.SetClock ([this] () { return nowMs; });
        }

        //  alpha (Command), beta (DropDown), gamma (Command) | delta (Toggle), eps (Flyout)
        void  Build (IDxuiToolbarCustomEntry * custom = nullptr, DxuiToolbar::Kind customKind = DxuiToolbar::Kind::Command, bool customIconOnly = false)
        {
            std::vector<DxuiToolbar::Entry>  entries (5);
            std::vector<DxuiPopupMenuItem>   rows;

            entries[0].command = alpha;  entries[0].group = 0;
            entries[1].command = beta;   entries[1].group = 0;  entries[1].kind = DxuiToolbar::Kind::DropDown;
            entries[2].command = gamma;  entries[2].group = 0;
            entries[3].command = delta;  entries[3].group = 1;  entries[3].kind = DxuiToolbar::Kind::Toggle;
            entries[4].command = eps;    entries[4].group = 1;  entries[4].kind = DxuiToolbar::Kind::Flyout;

            if (custom != nullptr)
            {
                entries[2].custom   = custom;
                entries[2].kind     = customKind;
                entries[2].iconOnly = customIconOnly;
            }

            rows.push_back (DxuiPopupMenuItem::ForCommand (rowA));
            rows.push_back (DxuiPopupMenuItem::ForCommand (rowB));
            rows.push_back (DxuiPopupMenuItem::ForCommand (rowC));

            bar.SetEntries      (std::move (entries));
            bar.SetDropDownItems (2, std::move (rows));
            bar.SetDropDownSinks (2,
                                  [this] (int i) { previews.push_back (i); },
                                  [this] (int i) { commits.push_back (i); checkedRow = i; });
        }

        int  FullWidth() const
        {
            return s_kBarPadPx * 2 +
                   LabeledPx (L"Alpha") + s_kBtnGapPx +
                   LabeledPx (L"Bb")    + s_kBtnGapPx +
                   LabeledPx (L"Gamma") + s_kGroupGap +
                   LabeledPx (L"Delta") + s_kBtnGapPx +
                   LabeledPx (L"E");
        }

        void  LayoutAt (int width)
        {
            bar.Layout (RECT { 0, 0, width, s_kBandPx }, scaler);
        }

        //  The center of entry `index`, read back from the layout by hovering
        //  along the strip: the first x whose tooltip anchor is a new rect.
        //  Simpler: entries are laid out left to right at known widths, so
        //  the center is computed the same way the widget computes it.
        POINT  Center (int index, int labeledCount) const
        {
            const wchar_t *  labels[5] = { L"Alpha", L"Bb", L"Gamma", L"Delta", L"E" };
            int              x         = s_kBarPadPx;

            for (int i = 0; i < 5; i++)
            {
                int  w = (i < labeledCount) ? LabeledPx (labels[i]) : CollapsedPx();

                if (i == index)
                {
                    return POINT { x + w / 2, s_kBandPx / 2 };
                }

                x += w + ((i == 2) ? s_kGroupGap : s_kBtnGapPx);
            }

            return POINT { -1, -1 };
        }

        void  Click (POINT p)
        {
            bar.OnToolbarMouseMove   (p.x, p.y);
            bar.OnToolbarLButtonDown (p.x, p.y);
            bar.OnToolbarLButtonUp   (p.x, p.y);
        }
    };


    //  beta leading, gamma centered, delta trailing, in separate groups.
    static void BuildCentered (Fixture & f)
    {
        std::vector<DxuiToolbar::Entry>  entries (3);


        entries[0].command  = f.beta;
        entries[1].command  = f.gamma;
        entries[1].group    = 1;
        entries[1].centered = true;
        entries[2].command  = f.delta;
        entries[2].group    = 2;
        entries[2].trailing = true;

        f.bar.SetEntries (std::move (entries));
    }


    TEST_METHOD (IconOnlyEntry_StaysUnlabeledWithRoomToSpare)
    {
        Fixture                          f;
        std::vector<DxuiToolbar::Entry>  entries (2);


        f.alpha->id = 1;
        f.gamma->id = 3;

        entries[0].command  = f.alpha;
        entries[0].iconOnly = true;
        entries[1].command  = f.gamma;

        f.bar.SetEntries (std::move (entries));
        f.LayoutAt (f.FullWidth());

        Assert::IsFalse (f.bar.IsLabeled (f.alpha->id),
            L"An icon-only entry shows no label however wide the strip is");
        Assert::IsTrue  (f.bar.IsLabeled (f.gamma->id),
            L"while its neighbor, with room, keeps its own");
    }


    TEST_METHOD (TrailingEntry_EndsAtTheStripsFarEnd)
    {
        Fixture                          f;
        std::vector<DxuiToolbar::Entry>  entries (2);
        RECT                             anchor = {};
        int                              width  = f.FullWidth() + 300;


        f.alpha->id = 1;
        f.gamma->id = 3;

        entries[0].command  = f.alpha;
        entries[1].command  = f.gamma;
        entries[1].group    = 1;
        entries[1].trailing = true;
        entries[1].iconOnly = true;   //  so it has a tooltip to find it by

        f.bar.SetEntries (std::move (entries));
        f.LayoutAt (width);

        Assert::IsNotNull (f.bar.GetTooltipAt (width - s_kBarPadPx - 2, s_kBandPx / 2, anchor),
            L"The trailing entry is under the pointer at the strip's far end");
        Assert::AreEqual  ((LONG) (width - s_kBarPadPx), anchor.right,
            L"and ends one pad in from the edge");
        Assert::IsNotNull (f.bar.GetTooltipAt (s_kBarPadPx + 2, s_kBandPx / 2, anchor),
            L"while the leading entry stays at the start");
    }


    TEST_METHOD (TrailingEntry_WithNoRoomToSpare_ClosesUp)
    {
        Fixture                          f;
        std::vector<DxuiToolbar::Entry>  entries (2);
        RECT                             anchor = {};


        f.alpha->id = 1;
        f.gamma->id = 3;

        entries[0].command  = f.alpha;
        entries[1].command  = f.gamma;
        entries[1].group    = 1;
        entries[1].trailing = true;
        entries[1].iconOnly = true;   //  so it has a tooltip to find it by

        f.bar.SetEntries (std::move (entries));

        //  Too narrow even for the trailing entry: it moves into See more too.
        f.LayoutAt (40);
        Assert::IsTrue (f.bar.IsInSeeMore (1));
        Assert::IsTrue (f.bar.IsInSeeMore (3), L"A trailing entry with no room follows the leading ones");

        //  Room for the See more button and the trailing entry, and no more.
        f.LayoutAt (s_kBarPadPx * 2 + CollapsedPx() + s_kGroupGap + CollapsedPx());

        Assert::IsTrue    (f.bar.IsInSeeMore (1), L"The leading entry moves into See more");
        Assert::IsNotNull (f.bar.GetTooltipAt (s_kBarPadPx + CollapsedPx() + s_kGroupGap + 2, s_kBandPx / 2, anchor));
        Assert::AreEqual  ((LONG) (s_kBarPadPx + CollapsedPx() + s_kGroupGap), anchor.left,
            L"and a strip too narrow for a gap leaves the trailing entry right after the See more button");
    }


    TEST_METHOD (CenteredEntry_SitsInTheMiddleOfAWideStrip)
    {
        Fixture  f;
        RECT     rc    = {};
        int      width = f.FullWidth() + 300;


        BuildCentered (f);
        f.LayoutAt (width);

        Assert::IsTrue   (f.bar.TryGetEntryRect (3, rc));
        Assert::AreEqual ((LONG) ((width - LabeledPx (L"Gamma")) / 2), rc.left);
    }


    TEST_METHOD (CenteredEntry_MovesLeftToClearTheTrailingEntry)
    {
        Fixture  f;
        RECT     rc    = {};
        int      width = s_kBarPadPx * 2 + LabeledPx (L"Bb") + s_kGroupGap + LabeledPx (L"Gamma") +
                         s_kGroupGap + LabeledPx (L"Delta") + 6;


        BuildCentered (f);
        f.LayoutAt (width);

        Assert::IsTrue   (f.bar.TryGetEntryRect (3, rc));
        Assert::AreEqual ((LONG) (width - s_kBarPadPx - LabeledPx (L"Delta") - s_kGroupGap), rc.right);
    }


    TEST_METHOD (FreeRect_SpansBetweenLeadingAndTrailingEntries)
    {
        Fixture                          f;
        std::vector<DxuiToolbar::Entry>  entries (2);
        RECT                             span   = {};
        int                              width  = f.FullWidth() + 300;


        f.alpha->id = 1;
        f.gamma->id = 3;

        entries[0].command  = f.alpha;
        entries[1].command  = f.gamma;
        entries[1].group    = 1;
        entries[1].trailing = true;

        f.bar.SetEntries (std::move (entries));
        f.LayoutAt (width);
        span = f.bar.GetFreeRect();

        Assert::AreEqual ((LONG) (s_kBarPadPx + LabeledPx (L"Alpha") + s_kGroupGap), span.left,
            L"The free span starts a group gap after the last leading entry");
        Assert::AreEqual ((LONG) (width - s_kBarPadPx - LabeledPx (L"Gamma") - s_kGroupGap), span.right,
            L"and ends a group gap before the trailing one");
    }


    TEST_METHOD (PlanForWidth_AllLabeledAtFittingWidth)
    {
        Fixture  f;


        f.Build();
        f.LayoutAt (f.FullWidth());

        for (int id = 1; id <= 5; id++)
        {
            Assert::IsTrue (f.bar.IsLabeled (id));
        }

        Assert::AreEqual (s_kBandPx, f.bar.GetBandDp());
    }


    TEST_METHOD (PlanForWidth_FarNarrower_OnlyWhatFitsStaysLabeled)
    {
        Fixture  f;


        f.Build();

        //  Room for Alpha, labeled, and the See more button after it.
        f.LayoutAt (s_kBarPadPx * 2 + LabeledPx (L"Alpha") + s_kGroupGap + CollapsedPx());

        Assert::IsFalse (f.bar.IsInSeeMore (1), L"The leftmost entry stays on the strip");
        Assert::IsTrue  (f.bar.IsLabeled (1),   L"with its label");

        for (int id = 2; id <= 5; id++)
        {
            Assert::IsTrue (f.bar.IsInSeeMore (id), L"and the rest are in See more");
        }
    }


    TEST_METHOD (GetTooltipAt_CheckedToggle_UsesCheckedTip)
    {
        Fixture  f;
        RECT     anchor = {};
        POINT    pDelta = {};



        f.delta->tip        = L"Turn it on";
        f.delta->checkedTip = L"Turn it off";
        f.Build();
        f.LayoutAt (f.FullWidth());

        pDelta = f.Center (3, 5);

        Assert::AreEqual (L"Turn it on",  f.bar.GetTooltipAt (pDelta.x, pDelta.y, anchor));

        f.deltaChecked = true;
        Assert::AreEqual (L"Turn it off", f.bar.GetTooltipAt (pDelta.x, pDelta.y, anchor));
    }


    TEST_METHOD (GetTooltipAt_TipInEveryForm_NullInGap)
    {
        Fixture  f;
        RECT     anchor = {};
        POINT    pAlpha = {};
        POINT    pBeta  = {};
        int      gapX   = 0;


        f.Build();
        f.LayoutAt (f.FullWidth());

        pAlpha = f.Center (0, 5);
        pBeta  = f.Center (1, 5);

        Assert::AreEqual (L"Alpha does a thing", f.bar.GetTooltipAt (pAlpha.x, pAlpha.y, anchor));
        Assert::AreEqual ((LONG) s_kBarPadPx, anchor.left);
        Assert::IsNull   (f.bar.GetTooltipAt (pBeta.x, pBeta.y, anchor));     // labeled, no tip

        gapX = s_kBarPadPx + LabeledPx (L"Alpha") + s_kBtnGapPx / 2;
        Assert::IsNull (f.bar.GetTooltipAt (gapX, s_kBandPx / 2, anchor));
    }


    //
    //  A command's menu label carries the Alt mnemonic marker. An icon-only
    //  button's tooltip, and a labeled button's measured width, use the text
    //  without it, or "&Full screen" shows its ampersand.
    //
    TEST_METHOD (GetTooltipAt_IconOnlyNameDropsMnemonicMarker)
    {
        Fixture                          f;
        std::vector<DxuiToolbar::Entry>  entries (1);
        RECT                             anchor = {};


        f.eps->label = L"&E";
        f.Build();

        f.LayoutAt (f.FullWidth());
        Assert::IsFalse (f.bar.IsInSeeMore (5), L"stripped label fits the same width as \"E\"");
        Assert::IsTrue  (f.bar.IsLabeled (5));

        entries[0].command  = f.eps;
        entries[0].iconOnly = true;

        f.bar.SetEntries (std::move (entries));
        f.LayoutAt (f.FullWidth());
        Assert::AreEqual (L"E", f.bar.GetTooltipAt (s_kBarPadPx + CollapsedPx() / 2, s_kBandPx / 2, anchor));
    }


    //  The strip width at which every entry keeps its label, with alpha's
    //  label drawn as `alphaLabel`.
    static int  FullWidthWithAlpha (const Fixture & f, const wchar_t * alphaLabel)
    {
        return f.FullWidth() - LabeledPx (L"Alpha") + LabeledPx (alphaLabel);
    }


    static bool  WasDrawn (const Fixture & f, const std::wstring & label)
    {
        for (const RecordedTextCall & c : f.text.Calls())
        {
            if (c.kind == RecordedTextKind::DrawString && c.text == label)
            {
                return true;
            }
        }

        return false;
    }


    //
    //  A label fit of ten characters' width: "Alpha Beta Gamma Delta +1"
    //  loses the middle of its description and keeps " +1" whole. The strip
    //  reserves exactly the fitted string's width and paints that string.
    //
    TEST_METHOD (LabelFit_MeasuresAndPaintsTheSameFittedLabel)
    {
        Fixture             f;
        const std::wstring  fitted = L"Alp\x2026lta +1";


        f.alpha->label    = L"Alpha Beta Gamma Delta +1";
        f.alpha->labelFit = DxuiLabelFit { 70.0f, DxuiElide::Middle, L" +1" };
        f.Build();

        f.LayoutAt (FullWidthWithAlpha (f, fitted.c_str()) - 1);
        Assert::IsTrue  (f.bar.IsInSeeMore (5), L"one pixel short of the fitted width moves the last entry into See more");

        f.LayoutAt (FullWidthWithAlpha (f, fitted.c_str()));
        Assert::IsFalse (f.bar.IsInSeeMore (5), L"the entry is measured at the fitted width");
        Assert::IsTrue  (f.bar.IsLabeled (5),   L"and keeps its label");

        f.bar.Paint (f.painter, f.text, f.theme);
        Assert::IsTrue  (WasDrawn (f, fitted), L"and painted with the same fitted text");
    }


    //
    //  A label that can end in more than one marker keeps the longest one it
    //  ends with whole: "(disconnected) +1" is not cut down to "+1".
    //
    TEST_METHOD (LabelFit_KeepsTheLongestKeptSuffixWhole)
    {
        Fixture             f;
        const std::wstring  suffix = L" (disconnected) +1";
        bool                isKept = false;


        f.alpha->label    = L"Alpha Beta Gamma Delta" + suffix;
        f.alpha->labelFit = DxuiLabelFit { 210.0f, DxuiElide::Middle, L" +1", { suffix } };
        f.Build();
        f.LayoutAt (FullWidthWithAlpha (f, f.alpha->label.c_str()));
        f.bar.Paint (f.painter, f.text, f.theme);

        for (const RecordedTextCall & c : f.text.Calls())
        {
            size_t  ellipsis = c.text.find (L'\x2026');

            isKept = isKept || (c.kind == RecordedTextKind::DrawString && ellipsis != std::wstring::npos &&
                                c.text.ends_with (suffix) && ellipsis < c.text.size() - suffix.size());
        }

        Assert::IsTrue (isKept, L"the description loses its middle and the whole suffix stays");
    }


    TEST_METHOD (LabelFit_AbsentMeasuresAndPaintsTheWholeLabel)
    {
        Fixture          f;
        const wchar_t *  whole = L"Alpha Beta Gamma Delta +1";


        f.alpha->label = whole;
        f.Build();

        f.LayoutAt (FullWidthWithAlpha (f, whole) - 1);
        Assert::IsTrue  (f.bar.IsInSeeMore (5));

        f.LayoutAt (FullWidthWithAlpha (f, whole));
        Assert::IsFalse (f.bar.IsInSeeMore (5), L"without a fit the label costs its full width, as before");
        Assert::IsTrue  (f.bar.IsLabeled (5));

        f.bar.Paint (f.painter, f.text, f.theme);
        Assert::IsTrue  (WasDrawn (f, whole));
    }


    //  A Private Use Area character in a label is an icon: it is drawn in the
    //  icon face, between the runs of text on either side.
    TEST_METHOD (Label_DrawsAnIconGlyphInTheIconFace)
    {
        Fixture                        f;
        std::vector<RecordedTextCall>  runs;



        f.alpha->label = L"4 MHz (\xE74E 1 MHz)";
        f.Build();
        f.LayoutAt (FullWidthWithAlpha (f, f.alpha->label.c_str()));
        f.bar.Paint (f.painter, f.text, f.theme);

        for (const RecordedTextCall & c : f.text.Calls())
        {
            if (c.text == L"4 MHz (" || c.text == L"\xE74E" || c.text == L" 1 MHz)")
            {
                runs.push_back (c);
            }
        }

        Assert::AreEqual ((size_t) 3, runs.size());
        Assert::IsTrue   (runs[1].fontFamily != runs[0].fontFamily, L"the icon has its own face");
        Assert::IsTrue   (runs[2].fontFamily == runs[0].fontFamily);
        Assert::IsTrue   (runs[0].x < runs[1].x && runs[1].x < runs[2].x, L"left to right");
    }


    TEST_METHOD (Dispatch_FiresOnceOnDownAndUpOnOneEntry)
    {
        Fixture  f;


        f.Build();
        f.LayoutAt (f.FullWidth());

        f.Click (f.Center (0, 5));

        Assert::AreEqual (1, f.dispatched);
        Assert::AreEqual (1, f.lastDispatched);
    }


    TEST_METHOD (Dispatch_DoesNotFireAcrossEntries)
    {
        Fixture  f;
        POINT    a = {};
        POINT    g = {};


        f.Build();
        f.LayoutAt (f.FullWidth());

        a = f.Center (0, 5);
        g = f.Center (2, 5);

        f.bar.OnToolbarMouseMove   (a.x, a.y);
        f.bar.OnToolbarLButtonDown (a.x, a.y);
        f.bar.OnToolbarMouseMove   (g.x, g.y);
        f.bar.OnToolbarLButtonUp   (g.x, g.y);

        Assert::AreEqual (0, f.dispatched);
    }


    TEST_METHOD (Dispatch_DoesNotFireWhenDisabled)
    {
        Fixture  f;


        f.Build();
        f.LayoutAt (f.FullWidth());

        f.gammaEnabled = false;
        f.Click (f.Center (2, 5));

        Assert::AreEqual (0, f.dispatched);
    }


    TEST_METHOD (Toggle_DrawsPressedFromIsChecked)
    {
        Fixture  f;
        int      fills = 0;


        f.Build();
        f.LayoutAt (f.FullWidth());

        f.bar.Paint (f.painter, f.text, f.theme);
        fills = (int) f.painter.Calls().size();

        f.deltaChecked = true;
        f.painter.Reset();
        f.bar.Paint (f.painter, f.text, f.theme);

        // The checked toggle adds its pressed fill and border, and nothing
        // else on the idle strip changed.
        Assert::AreEqual (fills + 2, (int) f.painter.Calls().size());

        {
            bool  sawPressed = false;

            for (const RecordedPaintCall & c : f.painter.Calls())
            {
                if (c.kind == RecordedPaintKind::FillRoundedRect && c.argb == MockDxuiTheme::s_kButtonPressed)
                {
                    sawPressed = true;
                }
            }

            Assert::IsTrue (sawPressed);
        }
    }


    TEST_METHOD (DropDown_PreviewOnHighlight_SnapBackOnEscape_OneCommitOnEnter)
    {
        Fixture  f;
        POINT    b = {};


        f.Build();
        f.LayoutAt (f.FullWidth());
        b = f.Center (1, 5);

        f.Click (b);
        Assert::IsTrue (f.bar.IsMenuOpen());

        Assert::IsTrue (f.bar.HandleKey (VK_DOWN));                  // row A
        Assert::IsTrue (f.bar.HandleKey (VK_DOWN));                  // row B
        Assert::IsTrue (f.bar.HandleKey (VK_DOWN));                  // row C
        Assert::AreEqual ((size_t) 3, f.previews.size());
        Assert::AreEqual (2, f.previews.back());

        Assert::IsTrue (f.bar.HandleKey (VK_ESCAPE));
        Assert::IsFalse (f.bar.IsMenuOpen());
        Assert::AreEqual ((size_t) 4, f.previews.size());
        Assert::AreEqual (1, f.previews.back());                     // snapped back to the checked row
        Assert::AreEqual ((size_t) 0, f.commits.size());

        // Past the reopen guard, the same button opens the menu again.
        f.nowMs += 1000;
        f.Click (b);
        Assert::IsTrue (f.bar.IsMenuOpen());
        f.bar.HandleKey (VK_DOWN);
        f.bar.HandleKey (VK_DOWN);
        f.bar.HandleKey (VK_DOWN);
        Assert::IsTrue (f.bar.HandleKey (VK_RETURN));
        Assert::IsFalse (f.bar.IsMenuOpen());

        Assert::AreEqual ((size_t) 1, f.commits.size());
        Assert::AreEqual (2, f.commits.back());
        Assert::AreEqual (2, f.checkedRow);
        Assert::AreEqual (2, f.previews.back());                     // no snap-back after a commit
    }


    TEST_METHOD (Flyout_OpensOnDwell_ClosesOnLeave)
    {
        Fixture     f;
        DxuiSlider  slider;
        POINT       e = {};


        f.Build();
        f.bar.SetFlyoutControl (5, &slider, SIZE { 56, 154 });
        f.LayoutAt (f.FullWidth());
        e = f.Center (4, 5);

        Assert::IsFalse (f.bar.IsFlyoutOpen (5));

        f.bar.OnToolbarMouseMove (e.x, e.y);
        Assert::IsTrue (f.bar.IsFlyoutOpen (5));

        // Straight down from the entry stays in the corridor.
        f.bar.OnToolbarMouseMove (e.x, s_kBandPx + 20);
        Assert::IsTrue (f.bar.IsFlyoutOpen (5));

        f.bar.OnToolbarMouseMove (0, s_kBandPx + 20);
        Assert::IsFalse (f.bar.IsFlyoutOpen (5));

        f.bar.OnToolbarMouseMove (e.x, e.y);
        Assert::IsTrue (f.bar.IsFlyoutOpen (5));
        f.bar.OnToolbarMouseLeave();
        Assert::IsFalse (f.bar.IsFlyoutOpen (5));
    }


    TEST_METHOD (Flyout_TakesTheWheelAndThePointerOverIt)
    {
        Fixture     f;
        DxuiSlider  slider;
        POINT       e      = {};
        int         belowY = s_kBandPx + 20;


        f.Build();
        f.bar.SetFlyoutControl (5, &slider, SIZE { 56, 154 });
        f.LayoutAt (f.FullWidth());
        e = f.Center (4, 5);

        Assert::IsFalse (f.bar.IsPointOnFlyout (e.x, belowY));
        Assert::IsFalse (f.bar.OnToolbarWheel  (e.x, belowY, 1.0f));

        f.bar.OnToolbarMouseMove (e.x, e.y);

        Assert::IsTrue  (f.bar.OnToolbarWheel  (e.x, e.y,    1.0f));
        Assert::IsTrue  (f.bar.OnToolbarWheel  (e.x, belowY, 1.0f));
        Assert::IsFalse (f.bar.OnToolbarWheel  (0,   belowY, 1.0f));
        Assert::IsFalse (f.bar.IsPointOnFlyout (e.x, e.y));
    }


    TEST_METHOD (Flyout_MovingIntoSeeMoreClosesIt)
    {
        Fixture     f;
        DxuiSlider  slider;
        POINT       e = {};


        f.Build();
        f.bar.SetFlyoutControl (5, &slider, SIZE { 56, 154 });
        f.LayoutAt (f.FullWidth());
        e = f.Center (4, 5);

        f.bar.OnToolbarMouseMove (e.x, e.y);
        Assert::IsTrue (f.bar.IsFlyoutOpen (5));

        f.LayoutAt (f.FullWidth() - 1);
        Assert::IsTrue  (f.bar.IsInSeeMore (5));
        Assert::IsFalse (f.bar.IsFlyoutOpen (5));
    }


    TEST_METHOD (CustomEntry_ReceivesWidthLayoutPaintTooltipAndClick)
    {
        Fixture    f;
        StubEntry  stub;
        RECT       anchor = {};
        POINT      g      = {};


        f.Build (&stub);
        f.LayoutAt (f.FullWidth() + 100);                            // the stub is wider than Gamma

        Assert::IsTrue   (stub.widthCalls > 0);
        Assert::AreEqual (1, stub.layoutCalls);
        Assert::IsTrue   (stub.lastLabeled);
        Assert::AreEqual (90L, stub.lastRc.right - stub.lastRc.left);

        f.bar.Paint (f.painter, f.text, f.theme);
        Assert::AreEqual (1, stub.paintCalls);

        g = POINT { stub.lastRc.left + 45, s_kBandPx / 2 };
        f.bar.GetTooltipAt (g.x, g.y, anchor);
        Assert::IsTrue (stub.tipCalls > 0);

        // Expanded, the entry itself takes no press.
        f.Click (g);
        Assert::AreEqual (0, stub.clickCalls);
    }


    TEST_METHOD (CustomEntry_IconOnly_IsAButton)
    {
        Fixture    f;
        StubEntry  stub;
        POINT      g = {};


        f.Build (&stub, DxuiToolbar::Kind::Command, true);
        f.LayoutAt (f.FullWidth() + 100);
        Assert::IsFalse (stub.lastLabeled);

        g = POINT { stub.lastRc.left + 17, s_kBandPx / 2 };
        f.Click (g);
        Assert::AreEqual (1, stub.clickCalls);
        Assert::AreEqual (0, f.dispatched);                         // consumed, so the kind did not fire
    }


    //
    //  A hosted control that records focus and the keys it was handed.
    //
    struct StubPanel : public IDxuiControl
    {
        int     focusOn  = 0;
        int     focusOff = 0;
        int     keys     = 0;
        WPARAM  lastVk   = 0;

        void  Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler) override { (void) scaler; SetBounds (boundsDip); }
        void  Paint  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override { (void) painter; (void) text; (void) theme; }
        bool  OnKey  (const DxuiKeyEvent & ev) override { keys++; lastVk = ev.vk; return true; }
        void  OnFocusChanged (bool focused) override { if (focused) { focusOn++; } else { focusOff++; } }
    };


    TEST_METHOD (Keyboard_EnterOnFocusedCommandDispatches_OutlinePaintsFocus)
    {
        Fixture  f;
        int      rings = 0;


        f.Build();
        f.LayoutAt (f.FullWidth());

        f.bar.SetFocusIndex (0);
        Assert::AreEqual (6, f.bar.GetEntryCount(), L"five entries and the See more button");
        Assert::AreEqual (0, f.bar.GetFocusIndex());
        Assert::IsFalse  (f.bar.OwnsKeyboard());

        f.bar.ActivateFocused();
        Assert::AreEqual (1, f.dispatched);
        Assert::AreEqual (1, f.lastDispatched);

        f.bar.Paint (f.painter, f.text, f.theme);

        for (const RecordedPaintCall & c : f.painter.Calls())
        {
            if (c.kind == RecordedPaintKind::OutlineRoundedRect && c.argb == MockDxuiTheme::s_kFocusRing) { rings++; }
        }

        Assert::AreEqual (1, rings);

        f.bar.SetFocusIndex (-1);
        f.painter.Reset();
        f.bar.Paint (f.painter, f.text, f.theme);

        for (const RecordedPaintCall & c : f.painter.Calls())
        {
            Assert::IsFalse (c.kind == RecordedPaintKind::OutlineRoundedRect && c.argb == MockDxuiTheme::s_kFocusRing);
        }
    }


    //  A button that needs Ctrl calls its hint in place of its command without
    //  it, by mouse and by keyboard. The other buttons don't need it.
    TEST_METHOD (NeedsCtrl_RunsOnlyWithCtrlDown)
    {
        bool          isCtrlDown = false;
        int           hints      = 0;
        Fixture       f;
        DxuiKeyEvent  enter      = { DxuiKeyEventKind::Down, VK_RETURN, false, false, false, false };
        DxuiKeyEvent  space      = { DxuiKeyEventKind::Down, VK_SPACE,  false, false, false, false };

        std::vector<DxuiToolbar::Entry>  entries (2);



        entries[0].command       = f.alpha;
        entries[0].needsCtrl     = true;
        entries[0].onWithoutCtrl = [&hints] () { hints++; };
        entries[1].command       = f.gamma;

        DxuiInputState::SetKeyReader ([&isCtrlDown] (int vk) { return (SHORT) (vk == VK_CONTROL && isCtrlDown ? 0x8000 : 0); });

        f.bar.SetEntries       (std::move (entries));
        f.bar.SetKeyboardStops (true);
        f.LayoutAt             (f.FullWidth());
        f.bar.OnFocusEntered   (true);

        f.Click (f.Center (0, 5));
        Assert::IsTrue   (f.bar.OnKey (enter));
        Assert::IsTrue   (f.bar.OnKey (space));
        Assert::AreEqual (3, hints);
        Assert::AreEqual (0, f.dispatched, L"nothing runs without Ctrl");

        isCtrlDown = true;
        enter.ctrl = true;
        space.ctrl = true;

        f.Click (f.Center (0, 5));
        Assert::AreEqual (1, f.dispatched, L"Ctrl+click");
        Assert::IsTrue   (f.bar.OnKey (enter));
        Assert::AreEqual (2, f.dispatched, L"Ctrl+Enter");
        Assert::IsTrue   (f.bar.OnKey (space));
        Assert::AreEqual (3, f.dispatched, L"Ctrl+Space");
        Assert::AreEqual (3, hints);

        f.bar.SetFocusIndex (1);
        Assert::IsFalse  (f.bar.OnKey (enter), L"Ctrl+Enter isn't taken for another button");
        Assert::AreEqual (3, f.dispatched);

        DxuiInputState::SetKeyReader (nullptr);
    }


    //  With keyboard stops on, the bar is one control in a window's tab order:
    //  Tab and the arrows step over a disabled button, Tab past the last
    //  moves the focus out of the bar, and Enter presses the focused button.
    TEST_METHOD (KeyboardStops_TabAndArrowsMoveBetweenEnabledButtons)
    {
        Fixture           f;
        std::vector<int>  stops;
        DxuiKeyEvent      tab      = { DxuiKeyEventKind::Down, VK_TAB,    false, false, false, false };
        DxuiKeyEvent      backTab  = { DxuiKeyEventKind::Down, VK_TAB,    false, true,  false, false };
        DxuiKeyEvent      left     = { DxuiKeyEventKind::Down, VK_LEFT,   false, false, false, false };
        DxuiKeyEvent      right    = { DxuiKeyEventKind::Down, VK_RIGHT,  false, false, false, false };
        DxuiKeyEvent      enter    = { DxuiKeyEventKind::Down, VK_RETURN, false, false, false, false };


        f.gammaEnabled = false;
        f.Build();
        f.LayoutAt (f.FullWidth());
        f.bar.SetKeyboardStops (true);

        Assert::IsTrue (f.bar.IsFocusable(), L"the bar is a tab stop");

        f.bar.OnFocusEntered (true);
        stops.push_back (f.bar.GetFocusIndex());

        while (f.bar.OnKey (tab) && stops.size() < 10)
        {
            stops.push_back (f.bar.GetFocusIndex());
        }

        Assert::IsTrue (stops.size() >= 4, L"Tab moves to each enabled button");
        Assert::AreEqual (0, stops[0]);
        Assert::AreEqual (1, stops[1]);
        Assert::AreEqual (3, stops[2], L"Tab steps over the disabled button");
        Assert::AreEqual (4, stops[3]);

        f.bar.OnFocusEntered (true);
        Assert::IsFalse (f.bar.OnKey (backTab), L"Shift+Tab before the first button moves the focus out of the bar");

        Assert::IsTrue   (f.bar.OnKey (left));
        Assert::AreEqual (0, f.bar.GetFocusIndex(), L"Left stops at the first button");
        Assert::IsTrue   (f.bar.OnKey (right));
        Assert::IsTrue   (f.bar.OnKey (right));
        Assert::AreEqual (3, f.bar.GetFocusIndex(), L"Right steps over the disabled button");

        f.bar.OnFocusEntered (false);
        Assert::AreEqual (stops.back(), f.bar.GetFocusIndex(), L"Shift+Tab into the bar starts on the last button");

        f.bar.OnFocusEntered (true);
        Assert::IsTrue   (f.bar.OnKey (enter));
        Assert::AreEqual (1, f.lastDispatched, L"Enter presses the focused button");

        f.bar.OnFocusChanged (false);
        Assert::AreEqual (-1, f.bar.GetFocusIndex(), L"the mark goes with the focus");
    }


    // With a group gap as narrow as the status bar's, a divider would be drawn
    // over the edge of the ring beside it.
    TEST_METHOD (Keyboard_FocusRingHasNoDividerOverIt)
    {
        constexpr int  kNarrowGapDp = 4;
        Fixture        f;
        auto           countDividers = [&f] (int focus)
        {
            int  dividers = 0;

            f.bar.SetFocusIndex (focus);
            f.painter.Reset();
            f.bar.Paint (f.painter, f.text, f.theme);

            for (const RecordedPaintCall & c : f.painter.Calls())
            {
                if (c.kind == RecordedPaintKind::FillRect && c.argb == f.theme.Divider() && c.width == 1.0f) { dividers++; }
            }

            return dividers;
        };



        f.Build();
        f.bar.SetGroupSeparators (true);
        f.bar.SetGroupGapDp      (kNarrowGapDp);
        f.LayoutAt (f.FullWidth());

        Assert::AreEqual (1, countDividers (-1), L"one divider, between the two groups");
        Assert::AreEqual (1, countDividers (0),  L"focus away from the divider");
        Assert::AreEqual (0, countDividers (2),  L"the ring is to the divider's left");
        Assert::AreEqual (0, countDividers (3),  L"the ring is to the divider's right");
    }


    TEST_METHOD (Keyboard_FocusRingLeavesAWideGapsDivider)
    {
        Fixture  f;
        int      dividers = 0;



        f.Build();
        f.bar.SetGroupSeparators (true);
        f.LayoutAt (f.FullWidth());
        f.bar.SetFocusIndex (2);
        f.bar.Paint (f.painter, f.text, f.theme);

        for (const RecordedPaintCall & c : f.painter.Calls())
        {
            if (c.kind == RecordedPaintKind::FillRect && c.argb == f.theme.Divider() && c.width == 1.0f) { dividers++; }
        }

        Assert::AreEqual (1, dividers);
    }


    TEST_METHOD (Keyboard_EnterOnDropDownOpensItsList)
    {
        Fixture  f;


        f.Build();
        f.LayoutAt (f.FullWidth());

        f.bar.SetFocusIndex (1);
        f.bar.ActivateFocused();

        Assert::IsTrue (f.bar.IsMenuOpen());
        Assert::IsTrue (f.bar.OwnsKeyboard());
        Assert::IsTrue (f.bar.HandleKey (VK_ESCAPE));
        Assert::IsFalse (f.bar.OwnsKeyboard());
        Assert::AreEqual (1, f.bar.GetFocusIndex());
    }


    TEST_METHOD (Keyboard_MouseOpenedDropDownOwnsIt_DwellOpenedFlyoutDoesNot)
    {
        Fixture     f;
        DxuiSlider  slider;
        POINT       b = {};
        POINT       e = {};



        f.Build();
        f.bar.SetFlyoutControl (5, &slider, SIZE { 56, 154 });
        f.LayoutAt (f.FullWidth());
        b = f.Center (1, 5);
        e = f.Center (4, 5);

        // A picker opened by clicking owns the keyboard exactly as one opened
        // by Enter does. The host reads this to decide whether a keystroke
        // belongs to the strip, and it must give the same answer for both
        // halves of a press, so a letter typed over an open picker reaches
        // neither the guest's key route nor its character route.
        Assert::IsFalse (f.bar.OwnsKeyboard());

        f.Click (b);
        Assert::IsTrue (f.bar.IsMenuOpen());
        Assert::IsTrue (f.bar.OwnsKeyboard());

        Assert::IsTrue  (f.bar.HandleKey (VK_ESCAPE));
        Assert::IsFalse (f.bar.OwnsKeyboard());

        // A flyout the pointer opened on dwell does NOT own it: nothing about
        // hovering an entry takes the keyboard away from where it was, so the
        // guest keeps typing while the volume panel is up.
        f.bar.OnToolbarMouseMove (e.x, e.y);
        Assert::IsTrue  (f.bar.IsFlyoutOpen (5));
        Assert::IsFalse (f.bar.OwnsKeyboard());
    }


    TEST_METHOD (Keyboard_EnterOnFlyoutOpensPanel_KeysReachIt_EscapeCloses)
    {
        Fixture    f;
        StubPanel  panel;


        f.Build();
        f.bar.SetFlyoutControl (5, &panel, SIZE { 56, 154 });
        f.LayoutAt (f.FullWidth());

        f.bar.SetFocusIndex (4);
        f.bar.ActivateFocused();

        Assert::IsTrue   (f.bar.IsFlyoutOpen (5));
        Assert::IsTrue   (f.bar.OwnsKeyboard());
        Assert::AreEqual (1, panel.focusOn);
        Assert::AreEqual (0, f.dispatched);                          // Enter opened, it did not toggle

        Assert::IsTrue   (f.bar.HandleKey (VK_UP));
        Assert::IsTrue   (f.bar.HandleKey (VK_HOME));
        Assert::AreEqual (2, panel.keys);
        Assert::AreEqual ((WPARAM) VK_HOME, panel.lastVk);

        // The pointer leaving cannot close a keyboard-opened flyout.
        f.bar.OnToolbarMouseMove (0, 400);
        f.bar.OnToolbarMouseLeave();
        Assert::IsTrue (f.bar.IsFlyoutOpen (5));

        Assert::IsTrue   (f.bar.HandleKey (VK_ESCAPE));
        Assert::IsFalse  (f.bar.IsFlyoutOpen (5));
        Assert::IsFalse  (f.bar.OwnsKeyboard());
        Assert::AreEqual (1, panel.focusOff);
        Assert::AreEqual (4, f.bar.GetFocusIndex());                 // the entry keeps focus

        // Focus moving off the entry closes a flyout it opened.
        f.bar.ActivateFocused();
        Assert::IsTrue (f.bar.IsFlyoutOpen (5));
        f.bar.SetFocusIndex (3);
        Assert::IsFalse (f.bar.IsFlyoutOpen (5));
        Assert::AreEqual (2, panel.focusOff);
    }


    TEST_METHOD (CustomEntry_ClickNotConsumedOnDropDownOpensItsList)
    {
        Fixture    f;
        StubEntry  stub;
        POINT      g = {};


        stub.consumeClick = false;

        f.Build (&stub, DxuiToolbar::Kind::DropDown, true);
        f.bar.SetDropDownItems (3, { DxuiPopupMenuItem::ForCommand (f.rowA), DxuiPopupMenuItem::ForCommand (f.rowB) });
        f.LayoutAt (f.FullWidth() + 100);

        g = POINT { stub.lastRc.left + 17, s_kBandPx / 2 };
        f.Click (g);

        Assert::AreEqual (1, stub.clickCalls);
        Assert::IsTrue   (f.bar.IsMenuOpen());
    }

    //  A pinned entry stays on the strip however narrow it gets, and a custom
    //  entry shrinks toward its minimum to make room for it.
    TEST_METHOD (Pinned_StaysOnTheStrip_AndACustomEntryShrinksForIt)
    {
        Fixture                          f;
        StubEntry                        stub;
        std::vector<DxuiToolbar::Entry>  entries (2);
        int                              wide   = s_kBarPadPx * 2 + CollapsedPx() + s_kBtnGapPx + 90;

        stub.minWidth = 40;

        entries[0].command  = f.alpha;
        entries[0].iconOnly = true;
        entries[0].pinned   = true;
        entries[1].command  = f.beta;
        entries[1].custom   = &stub;

        f.bar.EnableSeeMore (L"m", L"See more");
        f.bar.SetEntries (std::move (entries));

        f.LayoutAt (wide - 30);

        Assert::IsFalse  (f.bar.IsInSeeMore (1), L"The pinned entry stays on the strip");
        Assert::AreEqual (60L, stub.lastRc.right - stub.lastRc.left, L"and the custom entry is narrower by the difference");

        f.LayoutAt (wide - 200);
        Assert::IsFalse  (f.bar.IsInSeeMore (1));
        Assert::AreEqual (40L, stub.lastRc.right - stub.lastRc.left, L"but no more than down to its minimum");
    }


    TEST_METHOD (SeeMore_IsHiddenWhileEverythingFits)
    {
        Fixture  f;

        f.bar.EnableSeeMore (L"m", L"See more");
        f.Build();
        f.LayoutAt (f.FullWidth() + 200);

        for (int id = 1; id <= 5; id++)
        {
            Assert::IsFalse (f.bar.IsInSeeMore (id));
        }

        Assert::IsTrue (f.bar.IsInSeeMore (DxuiToolbar::kSeeMoreId), L"An empty See more menu shows no button");
    }


    TEST_METHOD (SeeMore_TakesEntriesFromTheRightAsTheStripNarrows)
    {
        Fixture  f;
        int      allIcons = s_kBarPadPx * 2 + CollapsedPx() * 5 + s_kBtnGapPx * 3 + s_kGroupGap;

        f.bar.EnableSeeMore (L"m", L"See more");
        f.Build();

        //  Narrower than every entry as an icon: the rightmost go first.
        f.LayoutAt (allIcons - CollapsedPx());

        Assert::IsTrue  (f.bar.IsInSeeMore (5));
        Assert::IsFalse (f.bar.IsInSeeMore (1), L"The leftmost stay on the strip longest");
        Assert::IsFalse (f.bar.IsInSeeMore (DxuiToolbar::kSeeMoreId), L"and the button shows");

        //  Room again: everything comes back.
        f.LayoutAt (f.FullWidth() + 200);
        Assert::IsFalse (f.bar.IsInSeeMore (5));
    }


    TEST_METHOD (SeeMore_OneStepNarrower_MovesAnEntryNotALabel)
    {
        Fixture  f;

        f.bar.EnableSeeMore (L"m", L"See more");
        f.Build();

        //  One pixel short of every label: an entry leaves rather than a
        //  label.
        f.LayoutAt (f.FullWidth() - 1);

        Assert::IsTrue  (f.bar.IsInSeeMore (5), L"the rightmost entry moves into See more");
        Assert::IsFalse (f.bar.IsInSeeMore (1), L"the leftmost stays on the strip");

        for (int id = 1; id <= 4; id++)
        {
            if (!f.bar.IsInSeeMore (id))
            {
                Assert::IsTrue (f.bar.IsLabeled (id), L"every entry left on the strip keeps its label");
            }
        }
    }


    TEST_METHOD (SeeMore_AlwaysHoldsItsOwnEntries)
    {
        Fixture                          f;
        std::vector<DxuiToolbar::Entry>  entries (2);

        f.bar.EnableSeeMore (L"m", L"See more");

        entries[0].command     = f.alpha;
        entries[1].command     = f.beta;
        entries[1].seeMoreOnly = true;

        f.bar.SetEntries (std::move (entries));
        f.LayoutAt (5000);

        Assert::IsFalse (f.bar.IsInSeeMore (1));
        Assert::IsTrue  (f.bar.IsInSeeMore (2), L"However wide the strip");
        Assert::IsFalse (f.bar.IsInSeeMore (DxuiToolbar::kSeeMoreId));
    }



    //  The grab handle is a narrow band of single dots in two alternating
    //  columns, inside the margins at each end of the grip.
    TEST_METHOD (TheGripIsANarrowBandOfAlternatingDots)
    {
        RECT                                grip  = { 0, 0, 12, 30 };
        std::vector<DxuiToolbar::GripDot>   dots  = DxuiToolbar::GetGripDots (grip, false, 1.0f, 4.0f);
        float                               left  = 1000.0f;
        float                               right = -1000.0f;
        std::set<float>                     rows;



        Assert::IsFalse (dots.empty());

        for (const DxuiToolbar::GripDot & each : dots)
        {
            left  = std::min (left,  each.x);
            right = std::max (right, each.x + each.size);
            rows.insert (each.y);

            Assert::AreEqual (1.0f, each.size, L"a single dot");
            Assert::IsTrue   (each.y >= 4.0f && each.y + each.size <= 26.0f, L"inside the margins");
        }

        Assert::AreEqual (3.0f, right - left, L"three dots wide, two columns a dot apart");
        Assert::AreEqual (dots.size(), rows.size(), L"no two dots share a row: the columns alternate");
        Assert::IsTrue   (DxuiToolbar::GetGripDots (grip, false, 0.0f, 4.0f).empty());
    }
};
