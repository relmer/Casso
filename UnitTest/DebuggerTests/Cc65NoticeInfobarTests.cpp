#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Debugger/CDebug/Cc65Notice.h"
#include "DebuggerTests/MockCc65NoticePrefs.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/Cc65NoticeInfobar.h"
#include "Ui/Debugger/DebuggerWindow.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65NoticeInfobarTests
//
//  The infobar's decision to show, once per full path unless turned off,
//  against a mock preferences store; and its two buttons' place in the tab
//  order, their activation by key and their clicks, against a bare panel and
//  focus manager; and a click in the debugger window.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  NoticeHost
    //
    //  A host with the preferences in memory.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class NoticeHost : public NullDebuggerWindowHost
    {
    public:
        ICc65NoticePrefs  * GetCc65NoticePrefs() override { return &prefs; }

        MockCc65NoticePrefs  prefs;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  NoticeWindow
    //
    //  The debugger window with its controls built and no HWND.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class NoticeWindow : public DebuggerWindow
    {
    public:
        NoticeWindow (const CassoTheme & theme, IDebuggerWindowHost & host)
        {
            m_look.SetTheme (&theme);
            m_host = &host;

            OnCreate();
        }

        void  Relayout()
        {
            DxuiDpiScaler  scaler;



            scaler.SetDpi (96);
            Layout (RECT { 0, 0, 1400, 900 }, scaler);
        }

        using DebuggerWindow::TakeSnapshot;
        using DebuggerWindow::OnMouse;
        using DebuggerWindow::GetCc65NoticeForTest;
        using DebuggerWindow::OnKey;
        using DebuggerWindow::GetFocused;
        using DebuggerWindow::FocusControl;
        using DebuggerWindow::GetFocusManagerForTest;
        using DebuggerWindow::GetConsolePane;

        //  The infobar's buttons and every pane's controls are in one walk.
        void  PressTab (bool isShift)
        {
            DxuiKeyEvent  ev = {};



            ev.kind  = DxuiKeyEventKind::Down;
            ev.vk    = VK_TAB;
            ev.shift = isShift;
            (void) OnKey (ev);
        }
    };





    TEST_CLASS (Cc65NoticeInfobarTests)
    {
    public:

        static constexpr const wchar_t *  kpszPathA = L"C:\\Work\\a\\prog.dbg";
        static constexpr const wchar_t *  kpszPathB = L"C:\\Work\\b\\other.dbg";


        TEST_METHOD (ShowingTheNoticeAgainTurnsItOnAndForgetsTheShownFiles)
        {
            MockCc65NoticePrefs  prefs;



            prefs.isHidden = true;
            prefs.shownPaths.push_back ("C:\\Work\\a\\prog.dbg");

            Cc65NoticeInfobar::SetNoticeShown (prefs, true);

            Assert::IsFalse (prefs.isHidden);
            Assert::IsTrue  (prefs.shownPaths.empty(), L"a file seen before shows the notice again");
            Assert::IsTrue  (Cc65NoticeInfobar::ShouldShow (prefs, "C:\\Work\\a\\prog.dbg"));
        }


        TEST_METHOD (TurningTheNoticeOffInOptionsHidesItForEveryFile)
        {
            MockCc65NoticePrefs  prefs;



            prefs.shownPaths.push_back ("C:\\Work\\a\\prog.dbg");

            Cc65NoticeInfobar::SetNoticeShown (prefs, false);

            Assert::IsTrue (prefs.isHidden);
            Assert::IsFalse (Cc65NoticeInfobar::ShouldShow (prefs, "C:\\Work\\b\\other.dbg"));
        }


        TEST_METHOD (LeavingTheNoticeShownKeepsTheShownFiles)
        {
            MockCc65NoticePrefs  prefs;



            prefs.shownPaths.push_back ("C:\\Work\\a\\prog.dbg");

            Cc65NoticeInfobar::SetNoticeShown (prefs, true);

            Assert::AreEqual ((size_t) 1, prefs.shownPaths.size(), L"no change to make");
        }


        //  The panel, the infobar in it, and a focus manager over the panel.
        struct Rig
        {
            DxuiPanel            panel;
            MockCc65NoticePrefs  prefs;
            int                  changedCount = 0;
            Cc65NoticeInfobar    bar { panel, [this] { changedCount++; } };
            DxuiFocusManager     focus;
            DxuiDpiScaler        scaler;

            Rig()
            {
                focus.SetRowEpsilonDip (32.0f);
                focus.Attach (&panel);
            }

            int  Place()
            {
                return bar.Place (RECT { 0, 0, 1200, 600 }, scaler);
            }

            void  Retab()
            {
                focus.Rebuild();
            }

            bool  PressKey (WPARAM vk)
            {
                DxuiKeyEvent    ev;
                IDxuiControl  * focused = focus.GetFocusedControl();



                ev.kind = DxuiKeyEventKind::Down;
                ev.vk   = vk;

                Assert::IsNotNull (focused, L"a control has the focus");
                return focused->OnKey (ev);
            }
        };



        TEST_METHOD (ShouldShow_AFirstPathIsDue_ARepeatIsNot)
        {
            MockCc65NoticePrefs  prefs;
            std::string          path = "C:\\Work\\prog.dbg";



            Assert::IsTrue (Cc65NoticeInfobar::ShouldShow (prefs, path));

            prefs.AddCc65NoticeShownPath (path);

            Assert::IsFalse (Cc65NoticeInfobar::ShouldShow (prefs, path), L"the same path is not shown twice");
            Assert::IsTrue  (Cc65NoticeInfobar::ShouldShow (prefs, "C:\\Work\\other.dbg"), L"another path is due");
        }



        TEST_METHOD (ShouldShow_NothingIsDueOnceTheInfobarIsTurnedOff)
        {
            MockCc65NoticePrefs  prefs;



            prefs.isHidden = true;

            Assert::IsFalse (Cc65NoticeInfobar::ShouldShow (prefs, "C:\\Work\\prog.dbg"));
        }



        TEST_METHOD (Apply_ShowsTheInfobarOnceForAPath)
        {
            Rig  rig;



            Assert::IsTrue  (rig.bar.Apply (&rig.prefs, kpszPathA, true), L"a new file with C symbols shows it");
            Assert::IsTrue  (rig.bar.IsShown());
            Assert::AreEqual ((size_t) 1, rig.prefs.shownPaths.size());
            Assert::AreEqual (TextEncoding::WideToUtf8 (kpszPathA), rig.prefs.shownPaths.at (0), L"the full path is recorded");

            Assert::IsTrue  (rig.bar.Apply (&rig.prefs, L"", false), L"unloading takes it down");
            Assert::IsFalse (rig.bar.IsShown());

            Assert::IsFalse (rig.bar.Apply (&rig.prefs, kpszPathA, true), L"the path was shown already");
            Assert::IsFalse (rig.bar.IsShown());
            Assert::AreEqual (1, rig.prefs.addCount, L"the path was recorded once");
        }



        TEST_METHOD (Apply_TheSameFileInTwoFoldersIsTwoPaths)
        {
            Rig  rig;



            rig.bar.Apply (&rig.prefs, kpszPathA, true);
            rig.bar.Apply (&rig.prefs, L"", false);

            Assert::IsTrue (rig.bar.Apply (&rig.prefs, L"C:\\Other\\prog.dbg", true));
            Assert::AreEqual ((size_t) 2, rig.prefs.shownPaths.size());
        }



        TEST_METHOD (Apply_ADebugFileWithoutCSymbolsHasNoInfobar)
        {
            Rig  rig;



            Assert::IsFalse (rig.bar.Apply (&rig.prefs, kpszPathA, false));
            Assert::IsFalse (rig.bar.IsShown());
            Assert::AreEqual ((size_t) 0, rig.prefs.shownPaths.size(), L"no path is recorded for it");
        }



        TEST_METHOD (Apply_AHostWithNoPreferencesHasNoInfobar)
        {
            Rig  rig;



            Assert::IsFalse (rig.bar.Apply (nullptr, kpszPathA, true));
            Assert::IsFalse (rig.bar.IsShown());
        }



        TEST_METHOD (Apply_TheTextHasTheFileNameWithoutFolders)
        {
            Rig  rig;



            rig.bar.Apply (&rig.prefs, kpszPathA, true);

            Assert::AreEqual (TextEncoding::Utf8ToWide (Cc65Notice::GetText ("prog.dbg")), rig.bar.GetBar()->GetText());
        }



        TEST_METHOD (Apply_ANewPathReplacesTheShownText)
        {
            Rig  rig;



            rig.bar.Apply (&rig.prefs, kpszPathA, true);

            Assert::IsFalse (rig.bar.Apply (&rig.prefs, kpszPathB, true), L"visible before and after");
            Assert::IsTrue  (rig.bar.IsShown());
            Assert::AreEqual (TextEncoding::Utf8ToWide (Cc65Notice::GetText ("other.dbg")), rig.bar.GetBar()->GetText());
        }



        TEST_METHOD (DontShowAgain_TurnsTheInfobarOffForEveryFile)
        {
            Rig  rig;



            rig.bar.Apply (&rig.prefs, kpszPathA, true);
            rig.bar.GetHideButton()->Click();

            Assert::IsTrue  (rig.prefs.isHidden);
            Assert::IsFalse (rig.bar.IsShown());
            Assert::AreEqual (1, rig.changedCount, L"the window lays out again");

            rig.bar.Apply (&rig.prefs, L"", false);

            Assert::IsFalse (rig.bar.Apply (&rig.prefs, kpszPathB, true), L"another file's infobar stays off");
            Assert::IsFalse (rig.bar.IsShown());
        }



        TEST_METHOD (Close_TakesTheInfobarDownForThisPathOnly)
        {
            Rig  rig;



            rig.bar.Apply (&rig.prefs, kpszPathA, true);
            rig.bar.GetCloseButton()->Click();

            Assert::IsFalse (rig.prefs.isHidden, L"closing is not Don't show again");
            Assert::IsFalse (rig.bar.IsShown());
            Assert::AreEqual (1, rig.changedCount);

            rig.bar.Apply (&rig.prefs, L"", false);

            Assert::IsFalse (rig.bar.Apply (&rig.prefs, kpszPathA, true), L"the closed file is not shown again");
            Assert::IsTrue  (rig.bar.Apply (&rig.prefs, kpszPathB, true), L"another file is");
        }



        TEST_METHOD (Place_TheInfobarTakesABandAndTheButtonsSitAtItsTrailingEdge)
        {
            Rig   rig;
            RECT  hide  = {};
            RECT  close = {};



            Assert::AreEqual (0, rig.Place(), L"no band while it is down");

            rig.bar.Apply (&rig.prefs, kpszPathA, true);

            Assert::IsTrue (rig.Place() > 0, L"a band while it is up");

            hide  = rig.bar.GetHideButton()->GetBounds();
            close = rig.bar.GetCloseButton()->GetBounds();

            Assert::IsTrue (hide.right <= close.left,     L"Don't show again is before the close button");
            Assert::IsTrue (close.right <= 1200,          L"the close button is inside the window");
            Assert::IsTrue (hide.left >= 0,               L"so is Don't show again");
            Assert::IsTrue (hide.bottom > hide.top,       L"Don't show again has a size");
        }



        TEST_METHOD (Tab_VisitsDontShowAgainThenClose_AndOnlyWhileTheInfobarIsUp)
        {
            Rig  rig;



            rig.Retab();
            Assert::AreEqual ((size_t) 0, rig.focus.GetTabOrderCount(), L"a down infobar has no stops");

            rig.bar.Apply (&rig.prefs, kpszPathA, true);
            rig.Place();
            rig.Retab();

            Assert::AreEqual ((size_t) 2, rig.focus.GetTabOrderCount());
            Assert::AreEqual (static_cast<void *> (rig.bar.GetHideButton()),  static_cast<void *> (rig.focus.GetTabOrderAt (0)));
            Assert::AreEqual (static_cast<void *> (rig.bar.GetCloseButton()), static_cast<void *> (rig.focus.GetTabOrderAt (1)));

            Assert::IsTrue   (rig.focus.HandleKey (DxuiFocusKey::Tab));
            Assert::AreEqual (static_cast<void *> (rig.bar.GetHideButton()), static_cast<void *> (rig.focus.GetFocusedControl()));
            Assert::IsTrue   (rig.focus.HandleKey (DxuiFocusKey::Tab));
            Assert::AreEqual (static_cast<void *> (rig.bar.GetCloseButton()), static_cast<void *> (rig.focus.GetFocusedControl()));
            Assert::IsTrue   (rig.focus.HandleKey (DxuiFocusKey::ShiftTab));
            Assert::AreEqual (static_cast<void *> (rig.bar.GetHideButton()), static_cast<void *> (rig.focus.GetFocusedControl()));

            rig.bar.GetCloseButton()->Click();
            rig.Retab();

            Assert::AreEqual ((size_t) 0, rig.focus.GetTabOrderCount(), L"the stops go with the infobar");
        }



        static void  Click (Cc65NoticeInfobar & bar, POINT at)
        {
            DxuiMouseEvent  ev;



            ev.button      = DxuiMouseButton::Left;
            ev.positionDip = at;

            for (DxuiMouseEventKind kind : { DxuiMouseEventKind::Down, DxuiMouseEventKind::Up })
            {
                ev.kind = kind;
                (void) bar.RouteMouse (ev);
            }
        }


        static POINT  GetCenter (const IDxuiControl * control)
        {
            RECT  bounds = control->GetBounds();



            return POINT { (bounds.left + bounds.right) / 2, (bounds.top + bounds.bottom) / 2 };
        }



        TEST_METHOD (Mouse_AClickOnCloseTakesTheInfobarDownForThisPathOnly)
        {
            Rig  rig;



            rig.bar.Apply (&rig.prefs, kpszPathA, true);
            rig.Place();

            Click (rig.bar, GetCenter (rig.bar.GetCloseButton()));

            Assert::IsFalse  (rig.bar.IsShown());
            Assert::IsFalse  (rig.prefs.isHidden);
            Assert::AreEqual (1, rig.changedCount, L"the window lays out again");
            Assert::AreEqual (1, rig.prefs.addCount, L"the path stays recorded as shown");
        }



        TEST_METHOD (Mouse_AClickOnDontShowAgainTurnsTheInfobarOffForEveryFile)
        {
            Rig  rig;



            rig.bar.Apply (&rig.prefs, kpszPathA, true);
            rig.Place();

            Click (rig.bar, GetCenter (rig.bar.GetHideButton()));

            Assert::IsFalse (rig.bar.IsShown());
            Assert::IsTrue  (rig.prefs.isHidden);
        }



        TEST_METHOD (Mouse_APressOffTheButtonsIsNotTaken)
        {
            Rig             rig;
            DxuiMouseEvent  ev;



            rig.bar.Apply (&rig.prefs, kpszPathA, true);
            rig.Place();

            ev.kind        = DxuiMouseEventKind::Down;
            ev.button      = DxuiMouseButton::Left;
            ev.positionDip = POINT { 5, 5 };

            Assert::IsFalse (rig.bar.RouteMouse (ev));
            Assert::IsTrue  (rig.bar.IsShown());
        }



        TEST_METHOD (Mouse_ADownInfobarTakesNoEvents)
        {
            Rig             rig;
            DxuiMouseEvent  ev;



            ev.kind        = DxuiMouseEventKind::Down;
            ev.button      = DxuiMouseButton::Left;
            ev.positionDip = POINT { 5, 5 };

            Assert::IsFalse (rig.bar.RouteMouse (ev));
        }



        TEST_METHOD (Enter_ActivatesTheFocusedDontShowAgain)
        {
            Rig  rig;



            rig.bar.Apply (&rig.prefs, kpszPathA, true);
            rig.Place();
            rig.Retab();
            rig.focus.HandleKey (DxuiFocusKey::Tab);

            Assert::IsTrue  (rig.PressKey (VK_RETURN));
            Assert::IsTrue  (rig.prefs.isHidden);
            Assert::IsFalse (rig.bar.IsShown());
        }



        TEST_METHOD (Space_ActivatesTheFocusedCloseButton)
        {
            Rig  rig;



            rig.bar.Apply (&rig.prefs, kpszPathA, true);
            rig.Place();
            rig.Retab();
            rig.focus.HandleKey (DxuiFocusKey::Tab);
            rig.focus.HandleKey (DxuiFocusKey::Tab);

            Assert::IsTrue  (rig.PressKey (VK_SPACE));
            Assert::IsFalse (rig.prefs.isHidden);
            Assert::IsFalse (rig.bar.IsShown());
        }

        TEST_METHOD (Window_AClickOnCloseTakesTheInfobarDown)
        {
            CassoTheme                             theme;
            NoticeHost                             host;
            NoticeWindow                           window (theme, host);
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = std::make_shared<DebuggerViewSnapshot>();
            DxuiMouseEvent                         ev;



            snapshot->source.emplace();
            snapshot->source->debugFilePath = kpszPathA;
            snapshot->source->hasCSymbols   = true;

            window.TakeSnapshot (snapshot);
            window.Relayout();

            Assert::IsTrue (window.GetCc65NoticeForTest()->IsShown(), L"the debug file's infobar is up");

            ev.button      = DxuiMouseButton::Left;
            ev.positionDip = GetCenter (window.GetCc65NoticeForTest()->GetCloseButton());

            for (DxuiMouseEventKind kind : { DxuiMouseEventKind::Down, DxuiMouseEventKind::Up })
            {
                ev.kind = kind;
                (void) window.OnMouse (ev);
            }

            Assert::IsFalse (window.GetCc65NoticeForTest()->IsShown(), L"a click on the close button takes it down");
        }


        static void  ShowInfobar (NoticeWindow & window)
        {
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = std::make_shared<DebuggerViewSnapshot>();



            snapshot->source.emplace();
            snapshot->source->debugFilePath = kpszPathA;
            snapshot->source->hasCSymbols   = true;

            window.TakeSnapshot (snapshot);
            window.Relayout();
        }


        //  Tab from the command line reaches the infobar's buttons, Don't
        //  show again then the close button, in the walk with the panes.
        TEST_METHOD (Window_TabReachesTheInfobarButtonsAheadOfThePanes)
        {
            CassoTheme    theme;
            NoticeHost    host;
            NoticeWindow  window (theme, host);
            int           hideAt  = -1;
            int           closeAt = -1;



            ShowInfobar (window);
            Assert::IsTrue (window.GetCc65NoticeForTest()->IsShown());

            for (int press = 0; press < 400 && (hideAt < 0 || closeAt < 0); press++)
            {
                window.PressTab (false);

                if (window.GetFocused() == window.GetCc65NoticeForTest()->GetHideButton())
                {
                    hideAt = press;
                }

                if (window.GetFocused() == window.GetCc65NoticeForTest()->GetCloseButton())
                {
                    closeAt = press;
                }
            }

            Assert::IsTrue (hideAt >= 0,       L"Tab reaches Don't show again");
            Assert::IsTrue (closeAt == hideAt + 1, L"and the close button follows it");

            //  Shift+Tab goes back through them in the same order.
            window.PressTab (true);
            Assert::IsTrue (window.GetFocused() == window.GetCc65NoticeForTest()->GetHideButton());
        }


        //  The window as the app has it while a cc65 file's infobar is up: the
        //  real theme, a paused snapshot and every pane laid out.
        static void  ShowInfobarInFullWindow (NoticeWindow & window)
        {
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = std::make_shared<DebuggerViewSnapshot>();



            snapshot->isPaused = true;
            snapshot->source.emplace();
            snapshot->source->debugFilePath = kpszPathA;
            snapshot->source->hasCSymbols   = true;

            window.TakeSnapshot (snapshot);
            window.Relayout();
        }


        //  The walk from a stop to one of the buttons, in presses.
        static int  CountPressesTo (NoticeWindow & window, IDxuiControl * start, IDxuiControl * target, bool isShift, int limit)
        {
            window.FocusControl (start);

            for (int press = 1; press <= limit; press++)
            {
                window.PressTab (isShift);

                if (window.GetFocused() == target)
                {
                    return press;
                }
            }

            return -1;
        }


        //  From a stop in each pane, Tab and Shift+Tab move the focus to both
        //  buttons in a window with the real theme and every pane laid out,
        //  within three trips around the stops.
        TEST_METHOD (Window_TabAndShiftTabReachBothButtonsFromEveryPane)
        {
            CassoTheme     theme  = CassoTheme::MakeSkeuomorphic();
            NoticeHost     host;
            NoticeWindow   window (theme, host);
            size_t         count  = 0;
            int            limit  = 0;



            ShowInfobarInFullWindow (window);
            count = window.GetFocusManagerForTest().GetTabOrderCount();
            limit = (int) count * 3;

            for (size_t i = 0; i < count; i += 5)
            {
                IDxuiControl  * start = window.GetFocusManagerForTest().GetTabOrderAt (i);

                for (bool isShift : { false, true })
                {
                    for (IDxuiControl * target : { (IDxuiControl *) window.GetCc65NoticeForTest()->GetHideButton(), (IDxuiControl *) window.GetCc65NoticeForTest()->GetCloseButton() })
                    {
                        Assert::IsTrue (CountPressesTo (window, start, target, isShift, limit) > 0,
                                        std::format (L"stop {} with shift {}", i, isShift).c_str());
                    }
                }
            }
        }


        //  In a command line with text that completes nothing, Tab moves the
        //  focus on, so the infobar's buttons are in the walk from it. Text
        //  that completes takes the press.
        TEST_METHOD (Window_TabInTheCommandLineThatCompletesNothingMovesOn)
        {
            CassoTheme       theme  = CassoTheme::MakeSkeuomorphic();
            NoticeHost       host;
            NoticeWindow     window (theme, host);
            DxuiTextInput  * box    = nullptr;



            ShowInfobarInFullWindow (window);
            box = window.GetConsolePane().GetCommandLine().GetBox();

            window.FocusControl (box);
            box->SetText (L"zzzz");
            box->SetSelection (4, 4);
            window.PressTab (false);
            Assert::IsTrue (window.GetFocused() != box, L"nothing completes zzzz, so Tab moves the focus out of the box");
            Assert::AreEqual (std::wstring (L"zzzz"), box->GetText());

            window.FocusControl (box);
            box->SetText (L"bpc");
            box->SetSelection (3, 3);
            window.PressTab (false);
            window.PressTab (false);
            Assert::IsTrue (window.GetFocused() == box, L"bpc completes, so Tab stays in the box");
            Assert::AreEqual (std::wstring (L"bpchange"), box->GetText());
        }

        //  A press on a button gives it the focus, so the keys that follow
        //  the press act on it, not on the pane focused before.
        TEST_METHOD (Window_APressOnAButtonFocusesIt)
        {
            CassoTheme      theme;
            NoticeHost      host;
            NoticeWindow    window (theme, host);
            DxuiMouseEvent  ev;



            ShowInfobar (window);

            ev.button      = DxuiMouseButton::Left;
            ev.kind        = DxuiMouseEventKind::Down;
            ev.positionDip = GetCenter (window.GetCc65NoticeForTest()->GetHideButton());
            (void) window.OnMouse (ev);

            Assert::IsTrue (window.GetFocused() == window.GetCc65NoticeForTest()->GetHideButton());
        }
    };
}
