#include "Pch.h"

#include "CaptureTests/FakeHostDialogs.h"
#include "EhmTestHelper.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerWindow.h"

#include "CppUnitTest.h"
#include "Ui/Debugger/DebuggerCommands.h"
#include "Ui/Debugger/Panes/DisassemblyViews.h"
#include "Ui/Debugger/Panes/MemoryWindows.h"
#include "Ui/Debugger/Panes/WatchesPane.h"
#include "../Dxui/MockDxuiPainter.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "../Dxui/MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  QuietDebuggerHost
    //
    //  A host that keeps nothing and answers every question with nothing.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class QuietDebuggerHost : public IDebuggerWindowHost
    {
    public:
        void  RunDebuggerCommand      (const std::string & line)                 override { commands.push_back (line); }
        void  PauseDebugger           ()                                         override {}
        void  SetDebuggerCodeLines    (int lines, int)                           override { codeCalls.push_back (std::format ("lines {}", lines)); }
        void  SetDebuggerCodeAddress  (std::optional<Word> address, int)         override { codeCalls.push_back (std::format ("code {:04X}", address.value_or (0))); }
        void  SetDebuggerCodeTop      (Word, int)                                override {}
        void  SetDebuggerFollowView   (int)                                      override {}
        void  CloseDebuggerCodeView   (int)                                      override {}
        void  SetDebuggerMemoryWindow (int, std::optional<Word>)                 override {}
        void  SetDebuggerTraceTop     (std::optional<uint64_t>)                  override {}
        void  GoToDebuggerMemory      (int, const std::string & text)            override { goTos.push_back (text); }
        void  ScrollDebuggerCode      (int, int)                                 override {}
        void  OnDebuggerWindowClosed  ()                                         override {}
        void  SetDebuggerKeyScheme    (const std::string &)                      override {}
        void  SetDebuggerLayout       (const std::string & text)                 override { layouts.push_back (text); }
        void  SetDebuggerOpenViews    (const std::string &)                      override {}
        void  SetDebuggerPlacement    (const RECT &)                             override {}

        void  RunDebuggerCommandInMode (const std::string &, CommandMode) override {}
        void  RunDebuggerAction       (const DebuggerAction & action)   override { commands.push_back (action.echo); }

        bool  TakeDebuggerUpdate (std::shared_ptr<const DebuggerViewSnapshot> &, std::vector<std::string> &) override { return false; }
        bool  TryGetDebuggerPlacement (RECT &)                                   override { return false; }

        IHostDialogs &  GetHostDialogs()         noexcept override { return m_dialogs; }
        std::string     GetDebuggerKeyScheme()            override { return {}; }
        std::string     GetDebuggerLayout()               override { return {}; }
        std::string     GetDebuggerOpenViews()            override { return {}; }

        SourceLookup  FindDebuggerSource         (const DebugSourceFile &, const std::wstring &, const std::string &)                     override { return {}; }
        SourceLookup  MatchDroppedDebuggerSource (const std::vector<DebugSourceFile> &, const std::wstring &, const std::string &, int &) override { return {}; }

        std::vector<std::string>  goTos;
        std::vector<std::string>  commands;
        std::vector<std::string>  layouts;
        std::vector<std::string>  codeCalls;   // the line counts and addresses sent to the code views, in order

    private:
        FakeHostDialogs  m_dialogs;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TextSizeWindow
    //
    //  The debugger window with its controls built and no HWND: OnCreate makes
    //  every pane's control, docked or not, and a text-size change is applied
    //  as the keys apply it.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class TextSizeWindow : public DebuggerWindow
    {
    public:
        TextSizeWindow (const CassoTheme & theme, IDebuggerWindowHost & host)
        {
            m_look.SetTheme (&theme);
            m_host  = &host;
        }

        using DebuggerWindow::OnCreate;
        using DebuggerWindow::OnWindowClose;
        using DebuggerWindow::OnAppMessage;
        using DebuggerWindow::GetFloatingPanes;
        using DebuggerWindow::GetDockSite;
        using DebuggerWindow::s_kFrameMessage;
        using DebuggerWindow::Layout;
        using DebuggerWindow::OnKey;
        using DebuggerWindow::ApplyTextZoom;
        using DebuggerWindow::StepTextZoom;
        using DebuggerWindow::GetTextZoom;
        using DebuggerWindow::GetTextZooms;
        using DebuggerWindow::OnMouse;
        using DebuggerWindow::FindPaneForTest;
        using DebuggerWindow::FocusPaneForTest;
        using DebuggerWindow::GetMemoryGroup;
        using DebuggerWindow::GetConsolePane;
        using DebuggerWindow::FocusControl;
        using DebuggerWindow::ApplyCodeSnapshot;
        using DebuggerWindow::GetCodeList;
        using DebuggerWindow::OnMappedCommand;
        using DebuggerWindow::GetKeyRouter;
        using DebuggerWindow::ApplyKeyScheme;
        using DebuggerWindow::AppendConsole;
        using DebuggerWindow::GetFindWidgets;
        using DebuggerWindow::GetWatchesPane;
        using DebuggerWindow::GetFocused;
        using DebuggerWindow::GetMenuCommands;
        using DebuggerWindow::TakeSnapshot;
        using DebuggerWindow::GetPaneOfControl;
        using DebuggerWindow::GetPaneOfFocus;
        using DebuggerWindow::IsPaneShown;
        using DebuggerWindow::GetCodeGroup;
        using DebuggerWindow::ShowPane;
        using DebuggerWindow::OnWindowFocusChanged;

        //  A key as the window's message handling delivers it: to the window
        //  first, then to the key scheme if nothing took it.
        bool  Press (WPARAM vk, bool ctrl = false, bool shift = false)
        {
            DxuiKeyEvent  ev = { DxuiKeyEventKind::Down, vk, false, shift, ctrl, false };

            return OnKey (ev) || GetKeyRouter().RouteMappedKey (ev);
        }

        bool  PressCtrlAlt (WPARAM vk)
        {
            DxuiKeyEvent  ev = { DxuiKeyEventKind::Down, vk, false, false, true, true };

            return OnKey (ev) || GetKeyRouter().RouteMappedKey (ev);
        }

        void  Type (const std::wstring & text)
        {
            for (wchar_t ch : text)
            {
                DxuiKeyEvent  down  = { DxuiKeyEventKind::Down, (WPARAM) (ch == L' ' ? VK_SPACE : towupper (ch)), false, false, false, false };
                DxuiKeyEvent  typed = { DxuiKeyEventKind::Char, (WPARAM) ch, false, false, false, false };

                (void) (OnKey (down) || GetKeyRouter().RouteMappedKey (down));
                (void) OnKey (typed);
            }
        }

        //  A column that fits its text has its width once a paint measures
        //  it, so the list is painted before a cell is edited.
        void  PaintWatches()
        {
            MockDxuiPainter       painter;
            MockDxuiTextRenderer  text;
            MockDxuiTheme         theme;



            GetWatchesPane().GetList()->Paint (painter, text, theme);
        }

        //  The Autos pane, which lists what the instruction touches.
        WatchesPane & GetAutosPane()
        {
            return *static_cast<WatchesPane *> (FindPaneForTest (DebuggerLayout::kAutos));
        }

        void  PaintAutos()
        {
            MockDxuiPainter       painter;
            MockDxuiTextRenderer  text;
            MockDxuiTheme         theme;



            GetAutosPane().GetList()->Paint (painter, text, theme);
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DebuggerWindowTextSizeTests
    //
    //  Ctrl+Plus, Ctrl+Minus and Ctrl+0 size the text of every content pane and
    //  nothing else. The controls are found by walking the window's children
    //  rather than through the list the size change itself uses, so a pane that
    //  list leaves out is caught. A floating pane is not floated here -- its
    //  window needs an HWND -- but it is the same control in another host, and
    //  the walk reaches it all the same.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DebuggerWindowTextSizeTests)
    {
    public:

        TEST_METHOD (ATextSizeChangeReachesEveryContentPaneAndNothingElse)
        {
            static constexpr float  kZoom    = 1.5f;
            CassoTheme              theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost       host;
            TextSizeWindow          window   (theme, host);
            DxuiDpiScaler           scaler;
            DxuiToolbar           * bar      = nullptr;
            RECT                    barRect  = {};
            RECT                    barAfter = {};
            int                     lists    = 0;
            std::vector<float>      before;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);

            for (size_t i = 0; i < window.GetChildCount(); i++)
            {
                IDxuiControl  * child = window.GetChild (i);

                if (auto * list = dynamic_cast<DxuiListView *> (child))
                {
                    before.push_back (list->GetFontSizeDip());
                }
                else if (auto * toolbar = dynamic_cast<DxuiToolbar *> (child); toolbar != nullptr && bar == nullptr)
                {
                    bar     = toolbar;
                    barRect = toolbar->GetBounds();
                }
            }

            Assert::IsNotNull (bar, L"the command bar is one of the window's controls");

            window.ApplyTextZoom (kZoom);

            for (size_t i = 0; i < window.GetChildCount(); i++)
            {
                IDxuiControl  * child = window.GetChild (i);

                if (auto * list = dynamic_cast<DxuiListView *> (child))
                {
                    Assert::AreEqual (before[(size_t) lists] * kZoom, list->GetFontSizeDip(), 0.01f,
                                      std::format (L"list {} of the window's lists grew", lists).c_str());
                    lists++;
                }
                else if (auto * hex = dynamic_cast<DxuiHexView *> (child))
                {
                    Assert::AreEqual (kZoom, hex->GetZoom(), 0.001f, L"every memory window, open or not");
                }
                else if (auto * text = dynamic_cast<DxuiTextView *> (child))
                {
                    Assert::AreEqual (kZoom, text->GetZoom(), 0.001f, L"the source and the console");
                }
            }

            barAfter = bar->GetBounds();

            Assert::IsTrue (lists > 10,                                L"the code views, the panes and the device panels are all lists");
            Assert::IsTrue (EqualRect (&barRect, &barAfter) != FALSE, L"the command bar keeps its size");
        }





        TEST_METHOD (StepsBackFromALimitLandOnTheUsualSizes)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);
            DxuiDpiScaler       scaler;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);

            for (int i = 0; i < 40; i++) { window.StepTextZoom (+1); }
            for (int i = 0; i < 20; i++) { window.StepTextZoom (-1); }

            Assert::AreEqual (1.0f, window.GetTextZoom(), 0.001f, L"up past the largest size and back down");

            for (int i = 0; i < 20; i++) { window.StepTextZoom (-1); }
            for (int i = 0; i < 5;  i++) { window.StepTextZoom (+1); }

            Assert::AreEqual (1.0f, window.GetTextZoom(), 0.001f, L"down past the smallest size and back up");
        }





        TEST_METHOD (EachStepIsTenPercentagePointsFromHalfToThreeTimes)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);
            DxuiDpiScaler       scaler;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);

            window.StepTextZoom (+1);
            Assert::AreEqual (1.1f, window.GetTextZoom(), 0.001f, L"one step up");

            window.StepTextZoom (+1);
            Assert::AreEqual (1.2f, window.GetTextZoom(), 0.001f, L"two steps up add, not multiply");

            for (int i = 0; i < 40; i++) { window.StepTextZoom (+1); }

            Assert::AreEqual (3.0f, window.GetTextZoom(), 0.001f, L"the largest size");

            for (int i = 0; i < 40; i++) { window.StepTextZoom (-1); }

            Assert::AreEqual (0.5f, window.GetTextZoom(), 0.001f, L"the smallest size");

            window.StepTextZoom (+1);
            Assert::AreEqual (0.6f, window.GetTextZoom(), 0.001f, L"one step up from the smallest");
        }





        TEST_METHOD (CtrlPlusMinusAndZeroStepAndReset)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);
            DxuiDpiScaler       scaler;
            DxuiKeyEvent        plus   = { DxuiKeyEventKind::Down, VK_OEM_PLUS,  false, false, true, false };
            DxuiKeyEvent        minus  = { DxuiKeyEventKind::Down, VK_OEM_MINUS, false, false, true, false };
            DxuiKeyEvent        zero   = { DxuiKeyEventKind::Down, '0',          false, false, true, false };



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);
            window.FocusControl (window.GetConsolePane().GetCommandLine().GetBox());

            Assert::IsTrue (window.OnKey (plus));
            Assert::IsTrue (window.OnKey (plus));
            Assert::IsTrue (window.OnKey (plus));
            Assert::AreEqual (1.3f, window.GetTextZooms().GetPaneZoom (DebuggerLayout::kConsole), 0.001f, L"three steps up with Ctrl+Plus");

            Assert::IsTrue (window.OnKey (minus));
            Assert::AreEqual (1.2f, window.GetTextZooms().GetPaneZoom (DebuggerLayout::kConsole), 0.001f, L"one back with Ctrl+Minus");
            Assert::AreEqual (1.0f, window.GetTextZoom(), 0.001f, L"the status bar's size is the window's, not the focused pane's");

            Assert::IsTrue (window.OnKey (zero));
            Assert::AreEqual (1.0f, window.GetTextZooms().GetPaneZoom (DebuggerLayout::kConsole), 0.001f, L"Ctrl+0 back to the usual size");
        }



        //  Every list, memory window and text view in the window by its text
        //  size, so a test can find what one zoom changed.
        static std::map<IDxuiControl *, float> GetTextSizes (TextSizeWindow & window)
        {
            std::map<IDxuiControl *, float>  sizes;



            for (size_t i = 0; i < window.GetChildCount(); i++)
            {
                IDxuiControl  * child = window.GetChild (i);

                if (auto * list = dynamic_cast<DxuiListView *> (child))
                {
                    sizes[child] = list->GetFontSizeDip();
                }
                else if (auto * hex = dynamic_cast<DxuiHexView *> (child))
                {
                    sizes[child] = hex->GetZoom();
                }
                else if (auto * text = dynamic_cast<DxuiTextView *> (child))
                {
                    sizes[child] = text->GetZoom();
                }
            }

            return sizes;
        }



        //  Ctrl+wheel over a pane with no zoom apart from its text, and
        //  Ctrl+Plus with the focus in it, size that pane's text and no other
        //  pane's; the status bar's size stays where it was, and Ctrl+0 puts
        //  the pane back.
        static void  CheckZoomsOnlyThePane (TextSizeWindow & window, const std::wstring & pane, IDxuiControl * over)
        {
            IDebuggerPane                    * found  = window.FindPaneForTest (pane);
            std::set<IDxuiControl *>           own;
            std::map<IDxuiControl *, float>    before;
            std::map<IDxuiControl *, float>    after;
            DxuiMouseEvent                     wheel;
            DxuiKeyEvent                       plus   = { DxuiKeyEventKind::Down, VK_OEM_PLUS, false, false, true, false };
            DxuiKeyEvent                       zero   = { DxuiKeyEventKind::Down, '0',         false, false, true, false };
            RECT                               bounds = over->GetBounds();
            int                                grown  = 0;



            Assert::IsNotNull (found, pane.c_str());
            Logger::WriteMessage (std::format (L"active={} shown={} b={},{},{},{}", window.GetDockSite()->GetPaneLayout().ToText(), over->IsVisible(), bounds.left, bounds.top, bounds.right, bounds.bottom).c_str());
            Assert::IsTrue    (over->IsVisible() && bounds.right > bounds.left && bounds.bottom > bounds.top, L"the pane is on screen");

            for (IDxuiControl * control : found->GetControls())
            {
                own.insert (control);
            }

            for (DxuiListView * list : found->GetLists())
            {
                own.insert (list);
            }

            before = GetTextSizes (window);

            wheel.kind        = DxuiMouseEventKind::Wheel;
            wheel.ctrl        = true;
            wheel.wheelDelta  = 1.0f;
            wheel.positionDip = { (bounds.left + bounds.right) / 2, (bounds.top + bounds.bottom) / 2 };

            Assert::IsTrue (window.OnMouse (wheel));

            after = GetTextSizes (window);

            for (const auto & [control, size] : before)
            {
                if (own.contains (control))
                {
                    Assert::IsTrue (after[control] > size, std::format (L"{}: the pane's text grew", pane).c_str());
                    grown++;
                }
                else
                {
                    Assert::AreEqual (size, after[control], 0.001f, std::format (L"{}: another pane's text is the same size", pane).c_str());
                }
            }

            Assert::IsTrue   (grown > 0, std::format (L"{}: the pane has text that zooms", pane).c_str());
            Assert::AreEqual (1.0f, window.GetTextZoom(), 0.001f, L"the status bar's size did not change");
            Assert::AreEqual (1.1f, window.GetTextZooms().GetPaneZoom (pane), 0.001f, L"one step up");

            window.FocusControl (over);
            Assert::IsTrue   (window.OnKey (plus));
            Assert::AreEqual (1.2f, window.GetTextZooms().GetPaneZoom (pane), 0.001f, L"Ctrl+Plus with the focus in the pane");

            Assert::IsTrue   (window.OnKey (zero));
            Assert::AreEqual (1.0f, window.GetTextZooms().GetPaneZoom (pane), 0.001f, L"Ctrl+0 puts the pane back");

            after = GetTextSizes (window);

            for (const auto & [control, size] : before)
            {
                Assert::AreEqual (size, after[control], 0.001f, std::format (L"{}: every pane at its first size again", pane).c_str());
            }
        }



        //  A pane brought to the front of its group, as the default layout
        //  can have it behind another tab.
        static void ShowPane (TextSizeWindow & window, const std::wstring & pane)
        {
            DxuiPaneLayout  layout = window.GetDockSite()->GetPaneLayout();

            (void) layout.Activate (pane);
            window.GetDockSite()->SetPaneLayout (layout);
        }



        TEST_METHOD (CtrlWheelOverTheDisassemblyZoomsOnlyTheDisassembly)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);
            DxuiDpiScaler       scaler;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);
            ShowPane (window, DebuggerLayout::GetCodePaneId (0));
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);

            CheckZoomsOnlyThePane (window, DebuggerLayout::GetCodePaneId (0), window.GetCodeList (0));
        }



        TEST_METHOD (CtrlWheelOverTheRegistersZoomsOnlyTheRegisters)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);
            DxuiDpiScaler       scaler;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);
            ShowPane (window, DebuggerLayout::kRegisters);
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);

            CheckZoomsOnlyThePane (window, DebuggerLayout::kRegisters, window.FindPaneForTest (DebuggerLayout::kRegisters)->GetLists().front());
        }



        TEST_METHOD (CtrlWheelOverAMemoryWindowZoomsOnlyThatWindow)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);
            DxuiDpiScaler       scaler;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);

            CheckZoomsOnlyThePane (window, DebuggerLayout::GetMemoryPaneId (1), window.GetMemoryGroup().GetWindow (1)->GetView());
        }



        //  Ctrl+wheel off every pane, over the command bar, zooms nothing.
        TEST_METHOD (CtrlWheelOffThePanesZoomsNothing)
        {
            CassoTheme                        theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost                 host;
            TextSizeWindow                    window (theme, host);
            DxuiDpiScaler                     scaler;
            DxuiToolbar                     * bar    = nullptr;
            DxuiMouseEvent                    wheel;
            std::map<IDxuiControl *, float>   before;
            RECT                              bounds = {};



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);

            for (size_t i = 0; i < window.GetChildCount() && bar == nullptr; i++)
            {
                bar = dynamic_cast<DxuiToolbar *> (window.GetChild (i));
            }

            Assert::IsNotNull (bar, L"the command bar");

            bounds            = bar->GetBounds();
            before            = GetTextSizes (window);
            wheel.kind        = DxuiMouseEventKind::Wheel;
            wheel.ctrl        = true;
            wheel.wheelDelta  = 1.0f;
            wheel.positionDip = { bounds.left + 2, (bounds.top + bounds.bottom) / 2 };

            (void) window.OnMouse (wheel);

            Assert::AreEqual (1.0f, window.GetTextZoom(), 0.001f, L"the status bar's size did not change");
            Assert::IsTrue   (before == GetTextSizes (window), L"no pane's text changed size");
        }





        TEST_METHOD (GoToSendsRegisterAForResolutionAndIgnoresABlankBox)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);



            window.OnCreate();

            window.GetMemoryGroup().GetBox()->SetText (L"  ");
            window.GetMemoryGroup().SubmitBox();

            Assert::AreEqual ((size_t) 0, host.goTos.size(), L"a blank box goes nowhere");

            window.GetMemoryGroup().GetBox()->SetText (L"a");
            window.GetMemoryGroup().SubmitBox();

            Assert::AreEqual ((size_t) 1, host.goTos.size(), L"A is the register, resolved against the machine");
            Assert::AreEqual (std::string ("a"), host.goTos[0]);
        }





        static std::shared_ptr<const DebuggerViewSnapshot> MakeCodeSnapshot (Word first)
        {
            auto  snapshot = std::make_shared<DebuggerViewSnapshot>();



            for (Word i = 0; i < 10; i++)
            {
                DebuggerViewSnapshot::CodeLine  line;



                line.address = (Word) (first + i);
                snapshot->codeViews[0].push_back (line);
            }

            return snapshot;
        }





        TEST_METHOD (TheSelectedCodeRowFollowsItsAddressAcrossNewRows)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);



            window.OnCreate();
            window.ApplyCodeSnapshot (MakeCodeSnapshot (0x0300), 0);
            window.GetCodeList (0)->ClickRow (5, false, false);

            window.ApplyCodeSnapshot (MakeCodeSnapshot (0x0302), 0);
            Assert::AreEqual (3, window.GetCodeList (0)->GetSelectedRow(), L"$0305 moved up two rows");

            window.ApplyCodeSnapshot (MakeCodeSnapshot (0x0400), 0);
            Assert::AreEqual (-1, window.GetCodeList (0)->GetSelectedRow(), L"$0305 is off the pane");
        }
    };




    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DebuggerWindowFindTests
    //
    //  Find in the console, driven by the keys as the window receives them: the
    //  window first, then the key scheme. Typing a search goes to the find box
    //  and never to the scheme, even in one that steps on Space or a letter.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DebuggerWindowFindTests)
    {
    public:

        static void  Build (TextSizeWindow & window, DebuggerKeyScheme scheme)
        {
            DxuiDpiScaler  scaler;

            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);
            window.ApplyKeyScheme (scheme);
            window.AppendConsole ({ "LDA #$00", "STA $C030", "sta $0300", "ORA #$01" });
        }


        TEST_METHOD (CtrlFOpensTheBarAndTypingStaysInIt)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);



            Build (window, DebuggerKeyScheme::AppleWin);

            Assert::IsFalse  (window.GetFindWidgets().IsOpen());
            Assert::IsTrue   (window.Press ('F', true), L"Ctrl+F");
            Assert::IsTrue   (window.GetFindWidgets().IsOpen());
            Assert::IsTrue   (window.GetFindWidgets().GetBox()->IsFocused(), L"the keys go to the find box");

            window.Type (L"sta ");

            Assert::AreEqual (std::wstring (L"sta "), window.GetFindWidgets().GetBox()->GetText());
            Assert::AreEqual ((size_t) 0, host.commands.size(), L"AppleWin steps on Space, but not from the find box");

            Assert::AreEqual (std::wstring (L"STA "), window.GetConsolePane().GetOutput().GetView()->GetSelectionText(), L"found as typed; case does not matter by default");
            Assert::IsTrue   (window.Press (VK_RETURN), L"Enter finds");
            Assert::AreEqual ((size_t) 0, host.commands.size(), L"and Enter runs nothing");
        }


        TEST_METHOD (F3AndShiftF3StepThroughTheMatchesAndGoRound)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);



            Build (window, DebuggerKeyScheme::VisualStudio);

            window.Press ('F', true);
            window.Type  (L"sta");

            Assert::AreEqual (std::wstring (L"STA"), window.GetConsolePane().GetOutput().GetView()->GetSelectionText(), L"typing finds the first");

            Assert::IsTrue   (window.Press (VK_F3), L"F3 from the find box");
            Assert::AreEqual (std::wstring (L"sta"), window.GetConsolePane().GetOutput().GetView()->GetSelectionText(), L"the next one, on the last line");
            Assert::AreEqual (std::wstring (L"2 of 2"), window.GetFindWidgets().GetStatus());

            Assert::IsTrue   (window.Press (VK_F3));
            Assert::AreEqual (std::wstring (L"STA"), window.GetConsolePane().GetOutput().GetView()->GetSelectionText(), L"round to the first again");
            Assert::AreEqual (std::wstring (L"1 of 2"), window.GetFindWidgets().GetStatus());

            Assert::IsTrue   (window.Press (VK_F3, false, true), L"Shift+F3");
            Assert::AreEqual (std::wstring (L"sta"), window.GetConsolePane().GetOutput().GetView()->GetSelectionText(), L"back round to the last");
            Assert::AreEqual (std::wstring (L"2 of 2"), window.GetFindWidgets().GetStatus());
        }


        TEST_METHOD (MatchCaseSkipsTheOtherCase)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);



            Build (window, DebuggerKeyScheme::GSSquared);

            window.Press ('F', true);
            window.Type  (L"sta");
            window.GetFindWidgets().SetOptions (true, false, false);

            Assert::IsTrue   (window.Press (VK_RETURN));
            Assert::AreEqual (std::wstring (L"sta"), window.GetConsolePane().GetOutput().GetView()->GetSelectionText(), L"only the lowercase line");

            Assert::IsTrue   (window.Press (VK_RETURN));
            Assert::AreEqual (std::wstring (L"1 of 1"), window.GetFindWidgets().GetStatus(), L"the only match, found again by going round");

            window.GetFindWidgets().GetBox()->SetText (L"");
            window.Type  (L"ora");

            Assert::AreEqual (std::wstring (L"ora"), window.GetFindWidgets().GetBox()->GetText());
            Assert::IsTrue   (window.Press (VK_RETURN));
            Assert::AreEqual (std::wstring (L"No results"), window.GetFindWidgets().GetStatus(), L"only ORA, in capitals");
            Assert::AreEqual ((size_t) 0, host.commands.size(), L"GSSquared steps on O and R, but not from the find box");
        }


        TEST_METHOD (MatchWholeWordSkipsPartOfALongerWord)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);



            Build (window, DebuggerKeyScheme::VisualStudio);

            window.Press ('F', true);
            window.Type  (L"c03");

            Assert::IsTrue   (window.Press (VK_RETURN));
            Assert::AreEqual (std::wstring (L"C03"), window.GetConsolePane().GetOutput().GetView()->GetSelectionText(), L"part of C030, while whole words are off");

            Assert::IsTrue   (window.GetFindWidgets().GetWordButton()->IsVisible(), L"the whole-word toggle shows with the bar");
            window.GetFindWidgets().SetOptions (false, true, false);

            Assert::IsTrue   (window.Press (VK_RETURN));
            Assert::AreEqual (std::wstring (L"No results"), window.GetFindWidgets().GetStatus(), L"C030 goes on past C03");

            window.Type  (L"0");

            Assert::IsTrue   (window.Press (VK_RETURN));
            Assert::AreEqual (std::wstring (L"C030"), window.GetConsolePane().GetOutput().GetView()->GetSelectionText(), L"the whole word, between $ and the line's end");
        }


        TEST_METHOD (NoMatchSaysSoAndEscapeCloses)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);



            Build (window, DebuggerKeyScheme::VisualStudio);

            window.OnMappedCommand (DebuggerCommands::kFind);
            Assert::IsTrue   (window.GetFindWidgets().IsOpen(), L"the command bar's Find opens the bar as Ctrl+F does");

            window.Type  (L"jmp");

            Assert::IsTrue   (window.Press (VK_RETURN));
            Assert::AreEqual (std::wstring (L"No results"), window.GetFindWidgets().GetStatus());
            Assert::IsFalse  (window.GetConsolePane().GetOutput().GetView()->HasSelection());

            Assert::IsTrue   (window.Press (VK_ESCAPE));
            Assert::IsFalse  (window.GetFindWidgets().IsOpen());
            Assert::IsFalse  (window.GetFindWidgets().GetBox()->IsVisible(), L"the bar is hidden");
            Assert::IsFalse  (window.GetFindWidgets().GetBox()->IsFocused(), L"and the keys go back to the command line");
        }


        TEST_METHOD (F3WithNothingToFindOpensTheBar)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);



            Build (window, DebuggerKeyScheme::AppleWin);

            Assert::IsTrue   (window.Press (VK_F3));
            Assert::IsTrue   (window.GetFindWidgets().IsOpen());
            Assert::IsTrue   (window.GetFindWidgets().GetBox()->IsFocused());
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DebuggerWindowBoxKeyTests
    //
    //  A key a text box keeps goes to the box and never to the key scheme,
    //  even when the box does nothing with the key-down itself.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DebuggerWindowBoxKeyTests)
    {
    public:

        TEST_METHOD (SpaceInANonEmptyCommandLineTypesAndDoesNotStep)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);



            DebuggerWindowFindTests::Build (window, DebuggerKeyScheme::AppleWin);
            window.FocusControl (window.GetConsolePane().GetCommandLine().GetBox());

            window.Type (L"a b");

            Assert::AreEqual (std::wstring (L"a b"), window.GetConsolePane().GetCommandLine().GetBox()->GetText());
            Assert::AreEqual ((size_t) 0, host.commands.size(), L"AppleWin steps on Space only from an empty line");
        }


        TEST_METHOD (GSSquaredLettersTypedIntoABoxDoNotStep)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);



            DebuggerWindowFindTests::Build (window, DebuggerKeyScheme::GSSquared);
            window.FocusControl (window.GetMemoryGroup().GetBox());

            window.Type (L"or");

            Assert::AreEqual (std::wstring (L"or"), window.GetMemoryGroup().GetBox()->GetText());
            Assert::AreEqual ((size_t) 0, host.commands.size(), L"o and r step only outside a box");
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DebuggerPaneKeyTests
    //
    //  A pane's key opens the pane and focuses it, and a chord's second key
    //  does so even from the command line.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DebuggerPaneKeyTests)
    {
    public:

        TEST_METHOD (APanesKeyFocusesIt)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);



            DebuggerWindowFindTests::Build (window, DebuggerKeyScheme::VisualStudio);
            window.FocusControl (window.GetConsolePane().GetCommandLine().GetBox());

            Assert::IsTrue   (window.PressCtrlAlt ('B'), L"Ctrl+Alt+B");
            Assert::AreEqual (std::wstring (DebuggerLayout::kBreakpoints), window.GetPaneOfFocus());

            Assert::IsTrue   (window.Press (VK_OEM_3, true), L"Ctrl+`");
            Assert::AreEqual (std::wstring (DebuggerLayout::kConsole), window.GetPaneOfFocus());
        }



        TEST_METHOD (AChordsSecondKeyOpensItsPaneFromTheCommandLine)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);
            DxuiKeyEvent        typed  = { DxuiKeyEventKind::Char, (WPARAM) L'd', false, false, false, false };



            DebuggerWindowFindTests::Build (window, DebuggerKeyScheme::AppleWin);
            window.FocusControl (window.GetConsolePane().GetCommandLine().GetBox());

            Assert::IsTrue   (window.PressCtrlAlt ('L'), L"Ctrl+Alt+L");
            Assert::IsTrue   (window.Press ('D'), L"then D");
            (void) window.OnKey (typed);

            Assert::IsTrue   (window.IsPaneShown (DebuggerLayout::kDiskLog), L"the Disk II log");
            Assert::IsTrue   (window.GetConsolePane().GetCommandLine().GetBox()->GetText().empty(), L"and the D typed nothing");
        }
    };




    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DebuggerWindowKeyTests
    //
    //  Keys that move focus, walk the command history and edit a watch, sent
    //  as the window's message handling sends them.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DebuggerWindowKeyTests)
    {
    public:

        static void  Build (TextSizeWindow & window)
        {
            DxuiDpiScaler  scaler;

            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);
        }


        static void  CollectShown (IDxuiControl * control, std::set<IDxuiControl *> & out)
        {
            if (control == nullptr || !control->IsVisible() || !control->IsEnabled())
            {
                return;
            }

            if (control->IsFocusable() && control->GetTabIndex() != IDxuiControl::kTabIndexExcluded)
            {
                out.insert (control);
            }

            for (size_t i = 0; i < control->GetChildCount(); i++)
            {
                CollectShown (control->GetChild (i), out);
            }
        }


        TEST_METHOD (TabReachesEveryShownControlAndNoHiddenOne)
        {
            CassoTheme                theme   = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost         host;
            TextSizeWindow            window  (theme, host);
            std::set<IDxuiControl *>  shown;
            std::set<IDxuiControl *>  reached;



            Build (window);

            for (size_t i = 0; i < window.GetChildCount(); i++)
            {
                DxuiDockSite  * site = dynamic_cast<DxuiDockSite *> (window.GetChild (i));

                CollectShown (window.GetChild (i), shown);

                //  A docked group's tabs and title bar buttons are stops,
                //  though the site paints the groups rather than keeping
                //  them as children.
                for (size_t g = 0; site != nullptr && g < site->GetGroupCount(); g++)
                {
                    if (site->GetGroup (g)->IsVisible() && site->GetGroup (g)->GetActiveContent() != nullptr)
                    {
                        shown.insert (site->GetGroup (g));
                    }
                }
            }

            //  A group or a toolbar is several stops in a row.
            for (size_t i = 0; i < shown.size() * 8; i++)
            {
                window.Press (VK_TAB);
                reached.insert (window.GetFocused());
            }

            Assert::IsTrue (shown.size() > 3, L"the window shows several controls Tab can reach");

            for (IDxuiControl * control : reached)
            {
                Assert::IsTrue (shown.contains (control), L"Tab never lands on a hidden control");
            }

            Assert::AreEqual (shown.size(), reached.size(), L"Tab reaches every shown control");
        }


        TEST_METHOD (DownAfterEditingARecalledLineKeepsTheEdit)
        {
            CassoTheme          theme   = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window  (theme, host);
            DxuiTextInput     * box     = nullptr;



            Build (window);

            box = dynamic_cast<DxuiTextInput *> (window.GetFocused());
            Assert::IsNotNull (box, L"the command line has the keys");

            window.Type  (L"R");
            window.Press (VK_RETURN);
            window.Type  (L"T");
            window.Press (VK_RETURN);

            window.Press (VK_UP);
            Assert::AreEqual (std::wstring (L"T"), box->GetText());

            window.Type  (L"X");
            window.Press (VK_DOWN);
            Assert::AreEqual (std::wstring (L"TX"), box->GetText(), L"Down keeps an edited line");

            window.Press (VK_UP);
            Assert::AreEqual (std::wstring (L"T"), box->GetText(), L"Up walks back from the most recent line");

            window.Press (VK_DOWN);
            Assert::AreEqual (std::wstring (L"TX"), box->GetText(), L"and the edit comes back at the end of the walk");
        }


        TEST_METHOD (AnAutomaticWatchEditGoesToTheWatchItBeganOn)
        {
            CassoTheme                              theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost                       host;
            TextSizeWindow                          window (theme, host);
            auto                                    before = std::make_shared<DebuggerViewSnapshot>();
            auto                                    after  = std::make_shared<DebuggerViewSnapshot>();
            DebuggerViewSnapshot::AutoWatchLine     reg;
            DebuggerViewSnapshot::AutoWatchLine     mem;



            reg.key   = "R:A";
            reg.label = "A";
            reg.value = "00";
            mem.key   = "M:0010";
            mem.label = "$0010";
            mem.value = "00";

            before->autoWatches = { reg, mem };
            after->autoWatches  = { mem, reg };

            Build (window);
            window.TakeSnapshot (before);
            window.FocusPaneForTest (DebuggerLayout::kAutos);
            window.PaintAutos();

            //  Row 0 is register A.
            window.GetAutosPane().BeginEdit (0, 1);
            window.TakeSnapshot (after);
            window.Type (L"42");
            window.GetAutosPane().EndEdit (true);

            Assert::AreEqual ((size_t) 1, host.commands.size(), L"one line runs");
            Assert::AreEqual (std::string ("R A 42"), host.commands.front(), L"the value goes to A, where the edit began");
        }
    };




    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DebuggerWindowFocusTests
    //
    //  Where the keys go: to the control the window's focus is on, and to no
    //  control that is hidden or belongs to another window.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DebuggerWindowFocusTests)
    {
    public:

        static void  Build (TextSizeWindow & window)
        {
            DxuiDpiScaler  scaler;

            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);
            window.ApplyKeyScheme (DebuggerKeyScheme::VisualStudio);
        }


        static std::shared_ptr<const DebuggerViewSnapshot> MakeSnapshot (const std::string & machine, bool memoryOpen)
        {
            auto  snapshot = std::make_shared<DebuggerViewSnapshot>();

            snapshot->machine  = machine;
            snapshot->isPaused = true;
            snapshot->watches  = { { 1, 0x0300, "12" } };

            if (memoryOpen)
            {
                DebuggerViewSnapshot::MemoryWindow  window;

                window.id = 1;
                snapshot->memoryWindows.push_back (window);
            }

            return snapshot;
        }


        static void  EditWatch (TextSizeWindow & window)
        {
            window.FocusPaneForTest (DebuggerLayout::kWatches);
            window.PaintWatches();
            window.FocusControl (window.GetWatchesPane().GetList());
            window.GetWatchesPane().GetList()->ClickRow (0, false, false);
            window.Press (VK_F2);
            window.Type  (L"34");
            window.Press (VK_RETURN);
        }


        //  Going to an address in a disassembly view behind another tab
        //  brings the view forward and sends its line count before the
        //  address, which is centered for that count. Sent a frame later,
        //  the count came after the address had been placed for the
        //  default count, near the top of a tall view.
        TEST_METHOD (GoingToCodeBehindATabSendsTheViewsLinesFirst)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);
            DxuiPaneLayout      layout;
            DxuiDpiScaler       scaler;



            //  The console in front from the start, so the disassembly has
            //  never been measured.
            scaler.SetDpi (96);
            window.OnCreate();
            layout = window.GetDockSite()->GetPaneLayout();
            (void) layout.TabWith (DebuggerLayout::kConsole, DebuggerLayout::kCode);
            Assert::IsTrue (layout.GetGroup (DebuggerLayout::kCode) == layout.GetGroup (DebuggerLayout::kConsole), L"the console is a tab of the disassembly's group");
            (void) layout.Activate (DebuggerLayout::kConsole);
            window.GetDockSite()->SetPaneLayout (layout);
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);

            host.codeCalls.clear();
            window.GetCodeGroup().ShowCode (0x0800);

            Assert::IsTrue   (host.codeCalls.size() >= 2, L"a line count and the address");
            Assert::IsTrue   (host.codeCalls.front().starts_with ("lines "), L"the count first");
            Assert::AreEqual (std::string ("code 0800"), host.codeCalls.back());
        }


        TEST_METHOD (WatchUndoIsDroppedWithTheMachine)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);
            size_t              sent   = 0;



            Build (window);
            window.TakeSnapshot (MakeSnapshot ("Apple2e", true));

            EditWatch (window);
            Assert::AreEqual ((size_t) 1, host.commands.size(), L"the edit writes the watch");

            window.TakeSnapshot (MakeSnapshot ("Apple2e", true));
            window.FocusControl (window.GetWatchesPane().GetList());
            Assert::IsTrue   (window.Press ('Z', true));
            Assert::AreEqual ((size_t) 2, host.commands.size(), L"on the same machine Ctrl+Z puts it back");

            EditWatch (window);
            sent = host.commands.size();

            window.TakeSnapshot (MakeSnapshot ("Apple2Plus", true));
            window.FocusControl (window.GetWatchesPane().GetList());
            window.Press ('Z', true);
            Assert::AreEqual (sent, host.commands.size(), L"another machine's value is not written into this one");
        }


        //  The pane with the focus is saved as the focus moves to it, not
        //  only when the debugger's window closes, so it is saved when Casso
        //  is closed from the emulator's window too.
        TEST_METHOD (TheFocusedPaneIsSavedAsTheFocusMoves)
        {
            class FocusHost : public QuietDebuggerHost
            {
            public:
                void  SetDebuggerFocusedPane (const std::string & pane) override { saved = pane; }

                std::string  saved;
            };

            CassoTheme       theme  = CassoTheme::MakeSkeuomorphic();
            FocusHost        host;
            TextSizeWindow   window (theme, host);



            Build (window);
            window.FocusControl (window.GetWatchesPane().GetList());
            window.OnWindowFocusChanged (true);
            Assert::AreEqual (std::string ("watches"), host.saved);

            window.FocusControl (window.GetConsolePane().GetCommandLine().GetBox());
            window.OnWindowFocusChanged (true);
            Assert::AreEqual (std::string ("console"), host.saved);
        }


        //  A tool pane open when the window last closed is on screen again
        //  once the first snapshot has restored the open views.
        TEST_METHOD (AToolPaneOpenAtTheLastCloseIsOnScreenAgain)
        {
            class OpenViewsHost : public QuietDebuggerHost
            {
            public:
                std::string  GetDebuggerOpenViews() override { return "open=symbols"; }
            };

            CassoTheme       theme  = CassoTheme::MakeSkeuomorphic();
            OpenViewsHost    host;
            TextSizeWindow   window (theme, host);
            IDxuiControl   * content = nullptr;



            Build (window);
            window.TakeSnapshot (std::make_shared<DebuggerViewSnapshot>());

            content = window.GetDockSite()->GetPaneContent (DebuggerLayout::kSymbols);
            Assert::IsTrue    (window.IsPaneShown (DebuggerLayout::kSymbols), L"open");
            Assert::IsNotNull (content);
            Assert::IsTrue    (content->IsVisible(), L"and on screen");
        }


        //  Showing a pane from the View menu or its key brings it to the
        //  front of its group, and the focus moves to it.
        TEST_METHOD (ShowingAPaneFocusesIt)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);



            Build (window);
            window.FocusControl (window.GetConsolePane().GetCommandLine().GetBox());
            Assert::AreEqual (std::wstring (DebuggerLayout::kConsole), window.GetPaneOfFocus());

            window.ShowPane (DebuggerLayout::kWatches);
            Assert::AreEqual (std::wstring (DebuggerLayout::kWatches), window.GetPaneOfFocus(), L"the pane has the focus");
        }


        TEST_METHOD (CtrlASelectsAllOfAFocusedTextView)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);



            Build (window);
            window.AppendConsole ({ "LDA #$00", "STA $C030" });
            window.FocusControl  (window.GetConsolePane().GetOutput().GetView());

            Assert::IsTrue   (window.OnKey (DxuiKeyEvent { DxuiKeyEventKind::Down, 'A', false, false, true, false }), L"Ctrl+A");
            Assert::IsTrue   (window.GetConsolePane().GetOutput().GetView()->HasSelection(), L"the whole text is selected, as its Edit menu does");
        }


        TEST_METHOD (TypingGoesOnlyToTheFocusedBox)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);



            Build (window);
            window.TakeSnapshot (MakeSnapshot ("Apple2e", true));

            //  The Go to box is focused in a floating window, as SetFocusedControl
            //  leaves it, and a click then focuses a list in the main window.
            window.FocusControl (window.GetWatchesPane().GetList());
            window.GetMemoryGroup().GetBox()->OnFocusChanged (true);

            window.Type (L"12");

            Assert::AreEqual (std::wstring(), window.GetMemoryGroup().GetBox()->GetText(), L"the keys go to the focused list, not the box");
        }


        TEST_METHOD (AHiddenMemoryBarGivesUpTheFocus)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);
            DxuiDpiScaler       scaler;



            Build (window);
            window.TakeSnapshot (MakeSnapshot ("Apple2e", true));
            scaler.SetDpi (96);
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);

            window.FocusControl (window.GetMemoryGroup().GetBox());
            Assert::IsTrue   (window.GetMemoryGroup().GetBox()->IsVisible(), L"the Address box shows in the memory window's bar");

            window.TakeSnapshot (MakeSnapshot ("Apple2e", false));
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);

            Assert::IsFalse  (window.GetMemoryGroup().GetBox()->IsVisible(), L"no memory window, no bar");
            Assert::IsTrue   (window.GetFocused() == window.GetConsolePane().GetCommandLine().GetBox(), L"the keys go back to the command line");

            window.Type (L"12");
            Assert::AreEqual (std::wstring(), window.GetMemoryGroup().GetBox()->GetText(), L"and nothing is typed into the hidden box");
        }


        //  A disassembly view is docked as a frame over its lines, so the
        //  focused list is not itself what the dock site places.
        TEST_METHOD (AFocusedListInsideAFrameMarksItsPane)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);



            Build (window);
            window.FocusControl (window.GetCodeList (0));

            Assert::AreEqual (DebuggerLayout::GetCodePaneId (0), window.GetPaneOfFocus(), L"the disassembly pane has the focus border");
        }
    };




    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DebuggerWindowStateTests
    //
    //  What the window keeps across a scheme change, a closed view and a
    //  floated pane.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DebuggerWindowStateTests)
    {
    public:

        TEST_METHOD (TheKeysDropDownChecksTheSchemeInForceFromTheStart)
        {
            CassoTheme          theme   = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window  (theme, host);
            std::wstring        appleWin = DebuggerKeySchemes::GetMap (DebuggerKeyScheme::AppleWin).GetName();
            std::wstring        vs       = DebuggerKeySchemes::GetMap (DebuggerKeyScheme::VisualStudio).GetName();
            std::optional<bool> appleWinChecked;
            std::optional<bool> vsChecked;



            //  As Create does: the controls first, then the saved scheme.
            window.OnCreate();
            window.ApplyKeyScheme (DebuggerKeyScheme::AppleWin);

            //  The Keys rows come after the dialect rows, which share the
            //  AppleWin and GSSquared labels, so the last row of each wins.
            for (const std::shared_ptr<DxuiCommand> & command : window.GetMenuCommands())
            {
                if (command->label == appleWin)
                {
                    appleWinChecked = command->IsChecked();
                }
                else if (command->label == vs)
                {
                    vsChecked = command->IsChecked();
                }
            }

            Assert::IsTrue  (appleWinChecked.has_value() && vsChecked.has_value());
            Assert::IsTrue  (appleWinChecked.value_or (false), L"the saved scheme is the checked one");
            Assert::IsFalse (vsChecked.value_or (true),        L"the default is not checked when another is in force");
        }


        TEST_METHOD (F9AfterASecondViewClosesActsOnTheFirstView)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);
            DxuiDpiScaler       scaler;
            auto                both   = std::make_shared<DebuggerViewSnapshot>();
            auto                first  = std::make_shared<DebuggerViewSnapshot>();



            both->pc = 0x0500;

            for (Word i = 0; i < 10; i++)
            {
                DebuggerViewSnapshot::CodeLine  line;

                line.address = (Word) (0x0300 + i);
                both->codeViews[0].push_back (line);

                line.address = (Word) (0x0400 + i);
                both->codeViews[1].push_back (line);
            }

            both->codeOpen[0] = true;
            both->codeOpen[1] = true;

            *first             = *both;
            first->codeOpen[1] = false;
            first->codeViews[1].clear();

            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);
            window.ApplyKeyScheme (DebuggerKeyScheme::VisualStudio);

            window.TakeSnapshot (both);
            window.GetCodeList (0)->ClickRow (3, false, false);
            window.GetCodeList (1)->ClickRow (2, false, false);

            window.TakeSnapshot (first);
            host.commands.clear();

            Assert::IsTrue   (window.Press (VK_F9));
            Assert::AreEqual ((size_t) 1, host.commands.size());
            Assert::IsTrue   (host.commands[0].find ("0303") != std::string::npos, L"the first view's selected row, not the PC");
        }


        TEST_METHOD (TheWatchEditorGoesWithTheWatchPane)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);



            window.OnCreate();

            //  A floated pane takes its controls with it; the editor is the
            //  watch grid's own, so it goes with the grid.
            Assert::AreEqual (std::wstring (DebuggerLayout::kWatches), window.GetPaneOfControl (window.GetWatchesPane().GetList()));
        }


        //  Closing the window saves the layout, the floating windows' places
        //  in it, before the floating windows are hidden.
        TEST_METHOD (ClosingTheWindowSavesTheLayout)
        {
            CassoTheme         theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost  host;
            TextSizeWindow     window (theme, host);
            DxuiDpiScaler      scaler;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);
            host.layouts.clear();

            window.OnWindowClose();

            Assert::IsFalse (host.layouts.empty(), L"the layout is saved as the window closes");
        }


        //  The message the window posts itself runs the floating panes'
        //  Sync, from whatever message loop is running. Here the floating
        //  window cannot be created, since the test's window has no
        //  instance, so the pane docks back: proof that Sync ran.
        TEST_METHOD (TheFrameMessageRunsTheFloatingPanesSync)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);
            DxuiDpiScaler       scaler;
            DxuiMessageResult   result = DxuiMessageResult::NotHandled;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);

            (void) window.GetDockSite()->EditPaneLayout().Float (DebuggerLayout::kWatches, L"", RECT { 0, 0, 300, 200 });
            window.GetFloatingPanes().MarkSyncNeeded();

            {
                UnitTestHelpers::ExpectedEhmAssert  expect;



                result = window.OnAppMessage (TextSizeWindow::s_kFrameMessage, 0, 0);
            }

            Assert::IsTrue  (result == DxuiMessageResult::Handled, L"the window handles its message");
            Assert::IsFalse (window.GetDockSite()->GetPaneLayout().IsFloating (DebuggerLayout::kWatches), L"Sync ran");
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DebuggerWindowPaneBoundsTests
    //
    //  A pane's controls stay inside the pane: each paints inside a clip of
    //  the pane's bounds, and a bar button with no room goes into the bar's
    //  overflow menu rather than past the pane's edge.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DebuggerWindowPaneBoundsTests)
    {
    public:

        TEST_METHOD (MemoryBarEntriesWithNoRoomMoveToTheOverflowMenu)
        {
            static constexpr LONG  kWidths[] = { 560, 660, 760, 900, 1100, 1400, 1800 };

            CassoTheme          theme       = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window      (theme, host);
            DxuiDpiScaler       scaler;
            bool                overflowed  = false;



            DebuggerWindowFocusTests::Build (window);
            window.TakeSnapshot (DebuggerWindowFocusTests::MakeSnapshot ("Apple2e", true));
            scaler.SetDpi (96);

            for (LONG width : kWidths)
            {
                DxuiToolbar  * strip  = window.GetMemoryGroup().GetBar();
                RECT           bar    = {};
                RECT           entry  = {};
                bool           hidden = false;
                bool           more   = false;

                window.Layout (RECT { 0, 0, width, 840 }, scaler);

                Assert::IsTrue (window.TryGetChildClip (window.GetMemoryGroup().GetBox(), bar), L"the memory bar's controls are clipped to the bar");

                for (int i = 0; i < strip->GetEntryCount(); i++)
                {
                    int  id = strip->GetEntryCommandId (i);

                    if (id == DxuiToolbar::kSeeMoreId)
                    {
                        more = strip->IsEntryShown (i);
                    }
                    else if (!strip->IsEntryShown (i))
                    {
                        hidden = true;
                    }
                    else if (strip->TryGetEntryRect (id, entry))
                    {
                        Assert::IsTrue (entry.right <= bar.right, std::format (L"a shown entry stays inside the pane at width {}", width).c_str());
                    }
                }

                Assert::AreEqual (hidden, more, L"the overflow button shows only with something in it");
                overflowed = overflowed || hidden;
            }

            Assert::IsTrue (overflowed, L"some width leaves too little room for every entry");
        }

        TEST_METHOD (APaneControlPaintsInsideItsPane)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);
            RECT                clip   = {};
            RECT                list   = {};



            DebuggerWindowFocusTests::Build (window);

            Assert::IsTrue (window.TryGetChildClip (window.GetCodeList (0), clip), L"the disassembly list has a clip");

            list = window.GetCodeList (0)->GetBounds();

            Assert::IsTrue (clip.left <= list.left && clip.top <= list.top && list.right <= clip.right && list.bottom <= clip.bottom,
                            L"the clip is its pane, which holds the list");
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DebuggerWindowConsoleScrollTests
    //
    //  The console follows its output while at the bottom, stays where the
    //  user scrolled it, and follows again once scrolled back to the bottom.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DebuggerWindowConsoleScrollTests)
    {
    public:

        static std::vector<std::string>  MakeLines (int count)
        {
            std::vector<std::string>  lines;

            for (int i = 0; i < count; i++)
            {
                lines.push_back (std::format ("line {}", i));
            }

            return lines;
        }


        static bool  IsAtBottom (DxuiTextView * view)
        {
            return view->GetTopLine() + view->GetLineCap() >= view->GetLineCount();
        }


        TEST_METHOD (OutputKeepsAScrolledConsoleWhereItWas)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            TextSizeWindow      window (theme, host);
            DxuiDpiScaler       scaler;
            DxuiTextView      * view   = nullptr;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);
            view = window.GetConsolePane().GetOutput().GetView();
            view->SetCellSize (8, 16);
            view->Layout (RECT { 0, 0, 400, 300 }, scaler);
            window.AppendConsole (MakeLines (200));

            Assert::IsTrue   (IsAtBottom (view), L"follows the output");
            Assert::IsTrue   (view->GetTopLine() > 10, L"the output overflows the view");

            view->SetTopLine (10);
            window.AppendConsole ({ "SRC OFF" });
            Assert::AreEqual (10, view->GetTopLine(), L"stays where scrolled");

            view->SetTopLine (view->GetLineCount());
            window.AppendConsole ({ "more" });
            Assert::IsTrue   (IsAtBottom (view), L"follows again from the bottom");
        }
    };
}
