#include "Pch.h"

#include "MockDxuiControl.h"
#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWindowWalkthroughTests
//
//  A walkthrough given to a window with SetWalkthrough, driven through the
//  messages the window procedure passes to the window's host and through its
//  paint hooks: it paints in the overlay pass with the window dimmed, over a
//  modal overlay too, and while it is open it has every mouse event, key,
//  and character ahead of the input filters, the overlay, and the controls,
//  but Alt+F4. Key releases stop at it, the pointer over it is the arrow, a
//  press under way when it opens ends at the controls, and the character of
//  a key that closes it is discarded.
//
////////////////////////////////////////////////////////////////////////////////

namespace DxuiWindowWalkthroughTests
{
    static constexpr RECT      s_kWindow  = { 0, 0, 800, 600 };
    static constexpr uint32_t  s_kDimArgb = 0xA0000000u;



    ////////////////////////////////////////////////////////////////////////////
    //
    //  WalkthroughWindow
    //
    //  A headless window that counts the events passed to its controls and
    //  to its handlers.
    //
    ////////////////////////////////////////////////////////////////////////////

    class WalkthroughWindow : public DxuiWindow
    {
    public:
        using DxuiWindow::GetSource;

        int   controlMice    = 0;
        int   controlKeys    = 0;
        int   keyUps         = 0;
        int   overPaints     = 0;
        int   overlayPaints  = 0;
        int   overlayKeys    = 0;
        bool  isMousePreview = false;
        bool  isKeyPreview   = false;
        bool  isOverlay      = false;

        DxuiMouseEvent  lastMouse;

        bool  OnMouse (const DxuiMouseEvent & ev) override { controlMice++; lastMouse = ev; return true; }
        bool  OnKey   (const DxuiKeyEvent &)   override { controlKeys++; return true; }

    protected:
        RECT               GetWalkthroughBoundsPx  () const override                                        { return s_kWindow; }
        void               PaintOverWalkthrough    (IDxuiPainter &, IDxuiTextRenderer &, const IDxuiTheme &) override { overPaints++; }
        bool               PreviewWalkthroughMouse (const DxuiMouseEvent &) override                        { return isMousePreview; }
        bool               PreviewWalkthroughKey   (const DxuiKeyEvent &) override                          { return isKeyPreview; }
        bool               HasModalOverlay         () const override                                        { return isOverlay; }
        void               PaintModalOverlay       (IDxuiPainter &, IDxuiTextRenderer &, const IDxuiTheme &) override { overlayPaints++; }
        bool               OnOverlayKey            (WPARAM) override                                        { overlayKeys++; return true; }
        DxuiMessageResult  OnWindowKeyUp           (WPARAM, LPARAM) override                                { keyUps++; return DxuiMessageResult::Handled; }
    };



    struct Rig
    {
        WalkthroughWindow     window;
        DxuiWalkthrough       walkthrough;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        DxuiTheme             theme = DxuiTheme::Dark();

        Rig()
        {
            DxuiWindow::CreateParams  params;
            HRESULT                   hr = S_OK;



            params.initialSizeDip = { s_kWindow.right, s_kWindow.bottom };

            hr = window.CreateHeadless (params);
            Assert::IsTrue (SUCCEEDED (hr), L"the headless window is made");

            window.GetSource()->SetTrackMouseEventForTest ([] (TRACKMOUSEEVENT *) { return TRUE; });
            window.SetWalkthrough (&walkthrough);
        }

        ~Rig()
        {
            window.SetWalkthrough (nullptr);
        }

        //  Whether the window took the message, as its window procedure
        //  would pass it on.
        bool Send (UINT msg, WPARAM wp, LPARAM lp)
        {
            return window.GetSource()->SendClientMessageForTest (msg, wp, lp);
        }

        void Open()
        {
            std::vector<DxuiWalkthroughStep>  steps;



            for (int i = 0; i < 3; i++)
            {
                steps.push_back ({ DxuiWalkthroughStep::kNoArea, std::format (L"Step {}", i + 1), L"Text" });
            }

            walkthrough.Open (std::move (steps));
        }

        bool PaintOverlay()
        {
            painter.Reset();
            text.Reset();

            return window.GetSource()->PaintOverlayForTest (painter, text, theme);
        }

        //  A key with Alt held, as the window's messages deliver it.
        bool SendAltKey (WPARAM vk)
        {
            bool  isTaken = false;



            DxuiInputState::SetKeyReader ([] (int key) { return (SHORT) ((key == VK_MENU) ? 0x8000 : 0); });
            isTaken = Send (WM_SYSKEYDOWN, vk, 1 << 29);
            DxuiInputState::SetKeyReader (nullptr);

            return isTaken;
        }

        //  A click at the middle of one of the card's buttons, as the
        //  window's messages deliver it.
        void Click (DxuiWalkthroughButton button)
        {
            RECT    rect  = walkthrough.GetButtonRect (button);
            LPARAM  point = MAKELPARAM ((rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2);



            (void) Send (WM_MOUSEMOVE,   0,          point);
            (void) Send (WM_LBUTTONDOWN, MK_LBUTTON, point);
            (void) Send (WM_LBUTTONUP,   0,          point);
        }
    };



    TEST_CLASS (DxuiWindowWalkthroughTests)
    {
    public:

        //  THE MIDDLE BUTTON IS DISPATCHED ONLY IN A WINDOW THAT USES IT, its
        //  moves with it, so a control elsewhere that tests for a press alone
        //  doesn't take it as a click.
        TEST_METHOD (TheMiddleButtonIsDispatchedWhereUsed)
        {
            constexpr LPARAM  kPoint = MAKELPARAM (40, 50);
            Rig               rig;



            Assert::IsFalse  (rig.Send (WM_MBUTTONDOWN, MK_MBUTTON, kPoint));
            Assert::AreEqual (0, rig.window.controlMice, L"by default it does nothing");

            rig.window.SetMiddleButtonUsed (true);

            Assert::IsTrue   (rig.Send (WM_MBUTTONDOWN, MK_MBUTTON, kPoint));
            Assert::IsTrue   (rig.window.lastMouse.kind == DxuiMouseEventKind::Down && rig.window.lastMouse.button == DxuiMouseButton::Middle);

            (void) rig.Send (WM_MOUSEMOVE, MK_MBUTTON, MAKELPARAM (60, 50));
            Assert::IsTrue   (rig.window.lastMouse.kind == DxuiMouseEventKind::Move && rig.window.lastMouse.button == DxuiMouseButton::Middle, L"a drag");

            Assert::IsTrue   (rig.Send (WM_MBUTTONUP, 0, kPoint));
            Assert::IsTrue   (rig.window.lastMouse.kind == DxuiMouseEventKind::Up && rig.window.lastMouse.button == DxuiMouseButton::Middle);
        }


        TEST_METHOD (AnOpenWalkthroughPaintsInTheOverlayPass)
        {
            Rig   rig;
            bool  isDimmed = false;



            Assert::IsFalse (rig.PaintOverlay(), L"no overlay pass while the walkthrough is closed");

            rig.Open();

            Assert::IsTrue (rig.PaintOverlay(), L"an overlay pass once it opens");

            isDimmed = std::ranges::any_of (rig.text.Calls(), [] (const RecordedTextCall & call)
            {
                return call.kind == RecordedTextKind::FillRect && call.argb == s_kDimArgb && call.x == 0.0f && call.y == 0.0f
                    && call.width == (float) s_kWindow.right && call.height == (float) s_kWindow.bottom;
            });

            Assert::IsTrue   (isDimmed, L"the window's bounds are dimmed");
            Assert::AreEqual (1, rig.window.overPaints, L"what the window paints over the card follows it");
        }


        TEST_METHOD (MouseEventsGoToTheCardAndNotTheControls)
        {
            Rig  rig;



            rig.Open();
            (void) rig.PaintOverlay();

            rig.Click (DxuiWalkthroughButton::Next);

            Assert::AreEqual (1, rig.walkthrough.GetStep(), L"a click on Next steps on");
            Assert::AreEqual (0, rig.window.controlMice,     L"no event is passed to the controls");

            rig.walkthrough.Close();
            (void) rig.Send (WM_MOUSEMOVE, 0, MAKELPARAM (5, 5));

            Assert::AreEqual (1, rig.window.controlMice, L"the controls have the mouse once it closes");
        }


        TEST_METHOD (APreviewHandlerKeepsAMouseEventFromTheCard)
        {
            Rig  rig;



            rig.Open();
            (void) rig.PaintOverlay();

            rig.window.isMousePreview = true;
            rig.Click (DxuiWalkthroughButton::Next);

            Assert::AreEqual (0, rig.walkthrough.GetStep(), L"the window took the click");
            Assert::AreEqual (0, rig.window.controlMice,     L"and its controls didn't see it");
        }


        TEST_METHOD (KeysAndCharactersGoToTheCardAheadOfTheFiltersAndControls)
        {
            Rig  rig;
            int  filterKeys = 0;



            rig.window.AddInputFilter (&rig, { nullptr, [&filterKeys] (WPARAM) { filterKeys++; return true; }, nullptr });
            rig.Open();

            Assert::IsTrue (rig.Send (WM_KEYDOWN, VK_RIGHT, 0));
            Assert::AreEqual (1, rig.walkthrough.GetStep(), L"Right steps on");
            Assert::AreEqual (0, filterKeys,                 L"the filter doesn't see the key");
            Assert::AreEqual (0, rig.window.controlKeys,     L"nor do the controls");

            Assert::IsTrue   (rig.Send (WM_CHAR, L'a', 0), L"a character stops at the card");
            Assert::AreEqual (0, rig.window.controlKeys);

            (void) rig.Send (WM_KEYDOWN, VK_ESCAPE, 0);
            Assert::IsFalse (rig.walkthrough.IsOpen(), L"Escape closes it");

            (void) rig.Send (WM_KEYDOWN, VK_RIGHT, 0);
            Assert::AreEqual (1, filterKeys, L"the filter has keys once it closes");

            rig.window.RemoveInputFilter (&rig);
        }


        TEST_METHOD (KeyReleasesAndThePointerStopAtTheCard)
        {
            Rig  rig;



            rig.Open();

            Assert::IsTrue   (rig.Send (WM_KEYUP, VK_MENU, 0),                   L"a release is taken");
            Assert::AreEqual (0, rig.window.keyUps,                              L"and isn't passed to the window");
            Assert::IsTrue   (rig.Send (WM_SETCURSOR, 0, MAKELPARAM (HTCLIENT, 0)), L"the pointer is set to the arrow");

            rig.walkthrough.Close();

            (void) rig.Send (WM_KEYUP, VK_MENU, 0);
            Assert::AreEqual (1, rig.window.keyUps, L"releases are passed to the window once it closes");
        }


        TEST_METHOD (APreviewHandlerKeepsAKeyFromTheCard)
        {
            Rig  rig;



            rig.Open();
            rig.window.isKeyPreview = true;

            Assert::IsTrue   (rig.Send (WM_KEYDOWN, VK_RIGHT, 0), L"the key stops at the window");
            Assert::AreEqual (0, rig.walkthrough.GetStep(), L"and the card doesn't step on");
            Assert::AreEqual (0, rig.window.controlKeys);
        }


        TEST_METHOD (AWalkthroughGoesOverAModalOverlay)
        {
            Rig  rig;



            rig.window.isOverlay = true;
            rig.Open();

            Assert::IsTrue   (rig.PaintOverlay());
            Assert::AreEqual (1, rig.window.overlayPaints, L"the overlay paints");
            Assert::AreEqual (1, rig.window.overPaints,    L"and the walkthrough over it");

            (void) rig.Send (WM_KEYDOWN, VK_RIGHT, 0);
            Assert::AreEqual (1, rig.walkthrough.GetStep(), L"the card has the key");
            Assert::AreEqual (0, rig.window.overlayKeys,    L"the overlay doesn't");

            rig.walkthrough.Close();
            (void) rig.Send (WM_KEYDOWN, VK_RIGHT, 0);
            Assert::AreEqual (1, rig.window.overlayKeys, L"the overlay has keys once it closes");
        }


        TEST_METHOD (APressUnderWayWhenTheCardOpensEndsAtTheControls)
        {
            Rig              rig;
            MockDxuiControl  under;
            LPARAM           point = MAKELPARAM (5, 5);



            under.SetBounds (RECT { 0, 0, 100, 100 });
            rig.window.Adopt (under);
            (void) rig.Send (WM_MOUSEMOVE,   0,          point);
            (void) rig.Send (WM_LBUTTONDOWN, MK_LBUTTON, point);
            Assert::AreEqual (2, rig.window.controlMice);

            rig.Open();

            (void) rig.Send (WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM (50, 5));
            (void) rig.Send (WM_LBUTTONUP, 0,          MAKELPARAM (50, 5));
            Assert::AreEqual (4, rig.window.controlMice, L"the drag and its release go to the controls");
            Assert::AreEqual (0, under.mouseCount,       L"the hover under the drag is left alone");

            (void) rig.Send (WM_MOUSEMOVE, 0, point);
            Assert::AreEqual (4, rig.window.controlMice, L"the card has the next move");
            Assert::IsTrue   (under.mouseCount > 0,      L"which ends the hover under it");

            rig.window.RemoveAdopted (under);
        }


        TEST_METHOD (OpeningTheCardEndsTheHoverUnderThePointer)
        {
            Rig              rig;
            MockDxuiControl  under;



            under.SetBounds (RECT { 0, 0, 100, 100 });
            rig.window.Adopt (under);
            (void) rig.Send (WM_MOUSEMOVE, 0, MAKELPARAM (5, 5));
            Assert::AreEqual (0, under.mouseCount);

            rig.Open();

            Assert::IsTrue (under.mouseCount > 0, L"the control under the pointer is sent the pointer away");

            rig.window.RemoveAdopted (under);
        }


        TEST_METHOD (TheCharacterOfAKeyThatClosesTheCardIsDiscarded)
        {
            Rig  rig;



            rig.Open();

            (void) rig.Send (WM_KEYDOWN, VK_TAB, 0);
            Assert::IsTrue (rig.walkthrough.GetFocusedButton() == DxuiWalkthroughButton::Close);

            (void) rig.Send (WM_KEYDOWN, VK_SPACE, 0);
            Assert::IsFalse (rig.walkthrough.IsOpen(), L"Space on Close closes it");

            Assert::IsTrue   (rig.Send (WM_CHAR, L' ', 0), L"the space is taken");
            Assert::AreEqual (0, rig.window.controlKeys,   L"and doesn't reach the controls");

            (void) rig.Send (WM_KEYDOWN, 'A', 0);
            (void) rig.Send (WM_CHAR,    L'a', 0);
            Assert::AreEqual (2, rig.window.controlKeys, L"the next key and its character do");
        }


        TEST_METHOD (AltF4PassesTheCardAndTheOverlay)
        {
            Rig  rig;



            rig.Open();
            Assert::IsFalse (rig.SendAltKey (VK_F4), L"Alt+F4 is left to Windows, which closes the window");
            Assert::IsTrue  (rig.walkthrough.IsOpen());
            Assert::IsTrue  (rig.SendAltKey ('X'),   L"another Alt key stops at the card");

            rig.walkthrough.Close();
            rig.window.isOverlay = true;

            Assert::IsFalse  (rig.SendAltKey (VK_F4), L"past a modal overlay too");
            Assert::AreEqual (0, rig.window.overlayKeys);
            Assert::AreEqual (0, rig.window.controlKeys, L"and the controls behind either don't have it");
        }
    };
}
