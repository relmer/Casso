#include "Pch.h"

#include "MockDxuiTextRenderer.h"
#include "MockDxuiPainter.h"
#include "MockDxuiTheme.h"
#include "Ui/Chrome/CassoTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBarKeyboardTests
//
//  The infobar's buttons and close box from the keyboard.
//
////////////////////////////////////////////////////////////////////////////////

namespace DxuiInfoBarKeyboardTests
{
    struct Fixture
    {
        DxuiInfoBar          bar;
        std::vector<size_t>  pressed;
        int                  dismissed = 0;

        explicit Fixture (const std::vector<std::wstring> & labels, bool isDismissible)
        {
            DxuiDpiScaler  scaler;



            scaler.SetDpi (96);
            bar.SetText        (L"A disk changed.");
            bar.SetActions     (labels);
            bar.SetDismissible (isDismissible);
            bar.SetOnAction    ([this] (size_t index) { pressed.push_back (index); });
            bar.SetOnDismiss   ([this] () { dismissed++; });
            bar.Layout         (RECT { 0, 0, 600, 60 }, scaler);
        }

        bool  Press (WPARAM vk, bool isShift = false)
        {
            DxuiKeyEvent  ev = {};



            ev.kind  = DxuiKeyEventKind::Down;
            ev.vk    = vk;
            ev.shift = isShift;

            return bar.OnKey (ev);
        }

        //  The places of the focus rings drawn.
        std::vector<RecordedPaintCall>  PaintRings()
        {
            MockDxuiPainter                 painter;
            MockDxuiTextRenderer            text;
            MockDxuiTheme                   theme;
            std::vector<RecordedPaintCall>  rings;



            bar.Paint (painter, text, theme);

            for (const RecordedPaintCall & call : painter.Calls())
            {
                if (call.kind == RecordedPaintKind::OutlineRoundedRect && call.argb == theme.FocusRing())
                {
                    rings.push_back (call);
                }
            }

            return rings;
        }
    };





    TEST_CLASS (DxuiInfoBarKeyboardTests)
    {
    public:

        TEST_METHOD (OnlyABarWithSomethingToPressIsInTheTabOrder)
        {
            Assert::IsFalse (Fixture ({}, false).bar.IsFocusable());
            Assert::IsTrue  (Fixture ({ L"Reload" }, false).bar.IsFocusable());
            Assert::IsTrue  (Fixture ({}, true).bar.IsFocusable());
        }


        TEST_METHOD (TabStopsOnEachButtonAndTheCloseBoxThenMovesOn)
        {
            Fixture  f ({ L"Reload", L"Keep" }, true);



            f.bar.OnFocusChanged (true);
            f.bar.OnFocusEntered (true);
            Assert::AreEqual (0, f.bar.GetFocusStop());
            Assert::IsTrue   (f.Press (VK_TAB));
            Assert::IsTrue   (f.Press (VK_TAB));
            Assert::AreEqual (2, f.bar.GetFocusStop(), L"the close box");
            Assert::IsFalse  (f.Press (VK_TAB), L"Tab moves on to the next control");

            f.bar.OnFocusChanged (false);
            f.bar.OnFocusChanged (true);
            f.bar.OnFocusEntered (false);
            Assert::AreEqual (2, f.bar.GetFocusStop(), L"Shift+Tab starts at the last");
            Assert::IsTrue   (f.Press (VK_TAB, true));
            Assert::IsTrue   (f.Press (VK_TAB, true));
            Assert::IsFalse  (f.Press (VK_TAB, true));
        }


        TEST_METHOD (EnterAndSpacePressTheFocusedButton)
        {
            Fixture  f ({ L"Reload", L"Keep" }, true);



            f.bar.OnFocusChanged (true);
            Assert::IsTrue (f.Press (VK_RETURN));
            Assert::IsTrue (f.Press (VK_RIGHT));
            Assert::IsTrue (f.Press (VK_SPACE));
            Assert::IsTrue (f.pressed == std::vector<size_t> ({ 0, 1 }));

            Assert::IsTrue   (f.Press (VK_RIGHT));
            Assert::IsTrue   (f.Press (VK_RETURN));
            Assert::AreEqual (1, f.dismissed, L"on the close box");
        }


        TEST_METHOD (EscClosesOnlyABarWithACloseBox)
        {
            Fixture  closable ({ L"Reload" }, true);
            Fixture  fixed    ({ L"Reload" }, false);



            closable.bar.OnFocusChanged (true);
            fixed.bar.OnFocusChanged    (true);

            Assert::IsTrue   (closable.Press (VK_ESCAPE));
            Assert::AreEqual (1, closable.dismissed);
            Assert::IsFalse  (fixed.Press (VK_ESCAPE), L"Esc is left to the host");
        }


        TEST_METHOD (ABarWithoutTheFocusTakesNoKeys)
        {
            Fixture  f ({ L"Reload" }, true);



            Assert::IsFalse (f.Press (VK_RETURN));
            Assert::IsFalse (f.Press (VK_ESCAPE));

            f.bar.OnFocusChanged (true);
            f.bar.SetVisible     (false);
            Assert::AreEqual (-1, f.bar.GetFocusStop(), L"a hidden bar loses the focus");
        }


        TEST_METHOD (AnActionThatReplacesTheButtonsKeepsTheStopInRange)
        {
            Fixture  f ({ L"Reload", L"Keep" }, false);



            f.bar.SetOnAction    ([&f] (size_t) { f.bar.SetActions ({ L"Save as..." }); });
            f.bar.OnFocusChanged (true);
            (void) f.Press (VK_TAB);
            Assert::IsTrue   (f.Press (VK_RETURN));
            Assert::AreEqual (0, f.bar.GetFocusStop());

            f.bar.SetActions ({});
            Assert::AreEqual (-1, f.bar.GetFocusStop());
        }


        TEST_METHOD (TheFocusRingIsOnTheFocusedStop)
        {
            Fixture                         f ({ L"Reload" }, true);
            std::vector<RecordedPaintCall>  rings;
            RECT                            close = f.bar.GetDismissBounds();



            Assert::AreEqual ((size_t) 0, f.PaintRings().size());

            f.bar.OnFocusChanged (true);
            Assert::AreEqual ((size_t) 1, f.PaintRings().size(), L"on the button");

            (void) f.Press (VK_TAB);
            rings = f.PaintRings();
            Assert::AreEqual ((size_t) 1, rings.size(), L"on the close box");
            Assert::IsTrue   (rings[0].x <= (float) close.left && rings[0].x + rings[0].width >= (float) close.right);

            f.bar.SetFocusCueVisible (false);
            Assert::AreEqual ((size_t) 0, f.PaintRings().size(), L"a click's focus has no ring");
        }


        TEST_METHOD (TheFocusRingIsVisibleInEveryTheme)
        {
            constexpr float  kNonTextRatio = 3.0f;
            CassoTheme       themes[]      = { CassoTheme::MakeSkeuomorphic(), CassoTheme::MakeDarkModern(), CassoTheme::MakeRetroTerminal(), CassoTheme::MakePhosphor() };



            for (const CassoTheme & theme : themes)
            {
                for (uint32_t tint : { theme.InfoBarBackground(), theme.InfoBarWarningBackground(), theme.InfoBarErrorBackground() })
                {
                    float  ratio = DxuiColor::ComputeContrastRatio (theme.FocusRing(), DxuiColor::Composite (tint, theme.Background()));

                    Assert::IsTrue (ratio >= kNonTextRatio, std::format (L"{:.2f} over {:08X}", ratio, theme.Background()).c_str());
                }
            }
        }


        TEST_METHOD (TabInADialogWalksThroughTheBar)
        {
            DxuiPanel         root;
            DxuiFocusManager  focus;
            DxuiDpiScaler     scaler;
            DxuiInfoBar     * bar   = root.CreateChild<DxuiInfoBar> (L"A notice.");
            DxuiButton      * after = root.CreateChild<DxuiButton>  (L"OK");



            scaler.SetDpi (96);
            bar->SetActions ({ L"Restart" });
            bar->Layout     (RECT { 0, 0, 600, 60 },   scaler);
            after->Layout   (RECT { 0, 100, 90, 130 }, scaler);

            focus.SetRowEpsilonDip (8.0f);
            focus.Attach           (&root);
            focus.Rebuild();
            Assert::AreEqual ((size_t) 2, focus.GetTabOrderCount());

            (void) focus.HandleKey (DxuiFocusKey::Tab);
            Assert::IsTrue   (focus.GetFocusedControl() == bar);
            Assert::AreEqual (0, bar->GetFocusStop());
        }
    };
}
