#include "Pch.h"

#include "DebuggerTests/ClassicDebuggerLayout.h"

#include "CaptureTests/FakeHostDialogs.h"
#include "Debugger/Source/SourcePathList.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerWindow.h"

#include "CppUnitTest.h"
#include "Ui/Debugger/HeatMapBarCommands.h"
#include "Ui/Debugger/Panes/HeatMapPane.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace HeatMapPaneWindowTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  HeatMapHost
    //
    //  A host that keeps every change to the heat map's recording it is told.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class HeatMapHost : public IDebuggerWindowHost
    {
    public:
        void  RunDebuggerCommand      (const std::string &)                      override {}
        void  PauseDebugger           ()                                         override {}
        void  SetDebuggerCodeLines    (int, int)                                 override {}
        void  SetDebuggerCodeAddress  (std::optional<Word>, int)                 override {}
        void  SetDebuggerCodeTop      (Word, int)                                override {}
        void  SetDebuggerFollowView   (int)                                      override {}
        void  CloseDebuggerCodeView   (int)                                      override {}
        void  SetDebuggerMemoryWindow (int window, std::optional<Word> address) override { memoryMoves.emplace_back (window, address); }
        void  SetDebuggerTraceTop     (std::optional<uint64_t>)                  override {}
        void  GoToDebuggerMemory      (int, const std::string &)                 override {}
        void  ScrollDebuggerCode      (int, int)                                 override {}
        void  OnDebuggerWindowClosed  ()                                         override {}
        void  SetDebuggerKeyScheme    (const std::string &)                      override {}
        void  SetDebuggerLayout       (const std::string &)                      override {}
        void  SetDebuggerOpenViews    (const std::string &)                      override {}
        void  SetDebuggerPlacement    (const RECT &)                             override {}

        void  SetDebuggerHeatMapShown (bool shown) override { recording.push_back (shown); }

        std::string  GetDebuggerHeatMapOptions()                           override { return heatMapOptions; }
        void         SetDebuggerHeatMapOptions (const HeatMapOptions & options) override { heatMapOptions = options.ToText(); optionsSent.push_back (heatMapOptions); }
        void         ResetDebuggerHeatMap      ()                          override { resets++; }

        void  RunDebuggerCommandInMode (const std::string &, CommandMode) override {}

        bool  TakeDebuggerUpdate (std::shared_ptr<const DebuggerViewSnapshot> &, std::vector<std::string> &) override { return false; }
        bool  TryGetDebuggerPlacement (RECT &)                                   override { return false; }

        IHostDialogs &  GetHostDialogs()         noexcept override { return m_dialogs; }
        std::string     GetDebuggerKeyScheme()            override { return {}; }
        std::string     GetDebuggerLayout()               override { return layout; }
        std::string     GetDebuggerOpenViews()            override { return {}; }

        SourceLookup  FindDebuggerSource         (const DebugSourceFile &, const std::wstring &, const std::string &)                     override { return {}; }
        SourceLookup  MatchDroppedDebuggerSource (const std::vector<DebugSourceFile> &, const std::wstring &, const std::string &, int &) override { return {}; }

        std::vector<bool>                                  recording;
        std::vector<std::pair<int, std::optional<Word>>>   memoryMoves;
        std::vector<std::string>                           optionsSent;
        std::string                                        heatMapOptions;
        std::string                                        layout;
        int                                                resets         = 0;

    private:
        FakeHostDialogs  m_dialogs;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  HeatMapWindow
    //
    //  The debugger window with its controls built and no HWND.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class HeatMapWindow : public DebuggerWindow
    {
    public:
        HeatMapWindow (const CassoTheme & theme, IDebuggerWindowHost & host)
        {
            m_look.SetTheme (&theme);
            m_host  = &host;
        }

        using DebuggerWindow::OnCreate;
        using DebuggerWindow::Layout;
        using DebuggerWindow::ClosePane;
        using DebuggerWindow::ShowPane;
        using DebuggerWindow::IsPaneShown;
        using DebuggerWindow::GetViewMenuPanes;
        using DebuggerWindow::SyncHeatMapRecording;
        using DebuggerWindow::IsHeatMapRecording;
        using DebuggerWindow::GetHeatMapPane;
        using DebuggerWindow::GetTooltip;
        using DebuggerWindow::GetFocused;
        using DebuggerWindow::GetPaneOfFocus;
        using DebuggerWindow::GetTextZoom;
        using DebuggerWindow::GetTextZooms;
        using DebuggerWindow::OnMouse;
        using DebuggerWindow::OnKey;
        using DebuggerWindow::FocusControl;
        using DebuggerWindow::GetDockSite;
        using DebuggerWindow::GetFloatingPanes;
        using DebuggerWindow::GetPaneContentForTest;
        using DebuggerWindow::FindPaneForTest;
        using DebuggerWindow::TakeSnapshot;

        //  A floating window with none of the system's behind it.
        HRESULT CreateFloatWindow (DxuiDockedWindow & window, const DxuiWindow::CreateParams & params) override
        {
            return window.CreateHeadless (params);
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  HeatMapPaneWindowTests
    //
    //  The default layout holds the heat map open, as a tab behind the first
    //  memory window, and the host records for it only while it is open and
    //  in front. A layout saved before that keeps it closed. Its options are
    //  kept by the host and sent on as the window opens, and a click on a
    //  cell shows the address in memory.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (HeatMapPaneWindowTests)
    {
        static constexpr int64_t  kPastDelayMs = 60000;   // past any tip's delay

    public:

        static void Build (HeatMapWindow & window)
        {
            DxuiDpiScaler  scaler;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
        }

        static void Relayout (HeatMapWindow & window)
        {
            DxuiDpiScaler  scaler;



            scaler.SetDpi (96);
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            window.SyncHeatMapRecording();
        }

        static DxuiMouseEvent MakePress (DxuiMouseEventKind kind, POINT point)
        {
            DxuiMouseEvent  ev;



            ev.kind        = kind;
            ev.button      = DxuiMouseButton::Left;
            ev.positionDip = point;
            return ev;
        }

        //  A click on an entry of the heat map's bar, as the mouse makes it.
        static void ClickBarEntry (HeatMapWindow & window, int id)
        {
            RECT   entry = {};
            POINT  at    = {};



            Assert::IsTrue (window.GetHeatMapPane().GetBar()->TryGetEntryRect (id, entry) || window.GetHeatMapPane().GetViewBar()->TryGetEntryRect (id, entry),
                            L"the entry is on the bar or on the strip in the row of views");

            at = { (entry.left + entry.right) / 2, (entry.top + entry.bottom) / 2 };

            (void) window.OnMouse (MakePress (DxuiMouseEventKind::Move, at));
            (void) window.OnMouse (MakePress (DxuiMouseEventKind::Down, at));
            (void) window.OnMouse (MakePress (DxuiMouseEventKind::Up,   at));
        }

        static void BuildShown (HeatMapWindow & window)
        {
            Build (window);
            window.ShowPane (DebuggerLayout::kHeatMap);
            Relayout (window);
        }



        TEST_METHOD (TheDefaultLayoutHasTheHeatMapWithItsRanges)
        {
            DxuiPaneLayout             layout = DebuggerLayout::Restore (L"");
            std::vector<std::wstring>  group;



            Assert::IsTrue   (layout.Contains (DebuggerLayout::kHeatMap));
            group = layout.GetGroup (DebuggerLayout::kHeatMap);
            Assert::AreEqual ((size_t) 2, group.size(), L"the heat map and its ranges");
            Assert::IsTrue   (std::ranges::find (group, std::wstring (DebuggerLayout::kHeatRanges)) != group.end());

            group = layout.GetGroup (DebuggerLayout::kConsole);
            Assert::IsTrue (std::ranges::find (group, std::wstring (DebuggerLayout::kHeatMap)) == group.end(), L"no longer beside the console");
        }



        //  In the layout before 2026-12-15 the heat map is a tab behind Memory 1.
        TEST_METHOD (BehindMemoryThePaneRecordsNothingUntilInFront)
        {
            CassoTheme                 theme  = CassoTheme::MakeSkeuomorphic();
            HeatMapHost                host;
            HeatMapWindow              window (theme, host);
            std::vector<std::wstring>  panes;



            host.layout         = ClassicDebuggerLayout::MakeText();
            host.heatMapOptions = "fade=10 view=all";
            Build (window);
            window.SyncHeatMapRecording();
            panes = window.GetViewMenuPanes();

            Assert::IsTrue  (window.IsPaneShown (DebuggerLayout::kHeatMap), L"open");
            Assert::IsTrue  (host.recording.empty(), L"behind Memory 1 it records nothing");
            Assert::IsTrue  (std::ranges::find (panes, std::wstring (DebuggerLayout::kHeatMap)) != panes.end(), L"the View menu lists it");

            window.ShowPane (DebuggerLayout::kHeatMap);
            Relayout (window);

            Assert::AreEqual ((size_t) 1, host.recording.size());
            Assert::IsTrue   (host.recording.back(), L"in front, it records");
        }



        TEST_METHOD (ALayoutSavedBeforeKeepsTheHeatMapClosed)
        {
            CassoTheme     theme  = CassoTheme::MakeSkeuomorphic();
            HeatMapHost    host;
            HeatMapWindow  window (theme, host);



            host.layout = SourcePathList::WideToUtf8 (DebuggerLayout::MakeDefault().ToText());
            Build (window);

            Assert::IsFalse (window.IsPaneShown (DebuggerLayout::kHeatMap), L"a saved layout with no heat map options predates it");

            window.ShowPane (DebuggerLayout::kHeatMap);
            Assert::IsTrue  (window.IsPaneShown (DebuggerLayout::kHeatMap), L"the View menu still opens it");
        }



        TEST_METHOD (ALayoutSavedSinceShowsTheHeatMap)
        {
            CassoTheme     theme  = CassoTheme::MakeSkeuomorphic();
            HeatMapHost    host;
            HeatMapWindow  window (theme, host);



            host.layout         = SourcePathList::WideToUtf8 (DebuggerLayout::MakeDefault().ToText());
            host.heatMapOptions = "fade=10 view=all";
            Build (window);

            Assert::IsTrue (window.IsPaneShown (DebuggerLayout::kHeatMap));
        }



        TEST_METHOD (ClosingThePaneStopsTheRecording)
        {
            CassoTheme     theme  = CassoTheme::MakeSkeuomorphic();
            HeatMapHost    host;
            HeatMapWindow  window (theme, host);



            Build (window);
            window.ShowPane (DebuggerLayout::kHeatMap);
            Relayout (window);
            window.ClosePane (DebuggerLayout::kHeatMap);
            Relayout (window);

            Assert::IsFalse  (window.IsPaneShown (DebuggerLayout::kHeatMap));
            Assert::AreEqual ((size_t) 2, host.recording.size());
            Assert::IsFalse  (host.recording.back(), L"closed, it stops");
        }



        TEST_METHOD (APaneBehindAnotherTabDoesNotRecord)
        {
            CassoTheme     theme  = CassoTheme::MakeSkeuomorphic();
            HeatMapHost    host;
            HeatMapWindow  window (theme, host);



            host.layout         = ClassicDebuggerLayout::MakeText();
            host.heatMapOptions = "fade=10 view=all";
            Build (window);
            window.ShowPane (DebuggerLayout::kHeatMap);
            Relayout (window);
            window.ShowPane (DebuggerLayout::GetMemoryPaneId (1));
            Relayout (window);

            Assert::IsTrue  (window.IsPaneShown (DebuggerLayout::kHeatMap), L"still open, behind Memory 1");
            Assert::IsFalse (window.IsHeatMapRecording());
        }



        TEST_METHOD (TheOptionsKeptAreSentOnAsTheWindowOpensAndEachChangeIsKept)
        {
            CassoTheme      theme  = CassoTheme::MakeSkeuomorphic();
            HeatMapHost     host;
            HeatMapWindow   window (theme, host);



            host.heatMapOptions = "fade=30 view=code cumulative";
            Build (window);

            Assert::IsTrue   (window.GetHeatMapPane().GetView()->GetOptions().cumulative);
            Assert::AreEqual (30, window.GetHeatMapPane().GetView()->GetOptions().fadeSeconds);
            Assert::AreEqual ((size_t) 1, host.optionsSent.size(), L"sent once as the window opens");
            Assert::AreEqual (std::string ("fade=30 view=code cumulative"), host.optionsSent.back());

            window.ShowPane (DebuggerLayout::kHeatMap);
            Relayout (window);

            window.GetHeatMapPane().GetFadeCommands()[4]->dispatch();
            Assert::AreEqual (std::string ("fade=30 view=code"), host.heatMapOptions, L"Fading for 30 s, kept");
        }



        //  Which accesses the map shows is a drop-down in its row of views,
        //  reading the view in force, with Blend beside it.
        TEST_METHOD (TheViewIsADropDownInTheRowOfViews)
        {
            CassoTheme      theme  = CassoTheme::MakeSkeuomorphic();
            HeatMapHost     host;
            HeatMapWindow   window (theme, host);
            RECT            view   = {};
            RECT            blend  = {};



            Build (window);
            window.ShowPane (DebuggerLayout::kHeatMap);
            Relayout (window);

            Assert::IsTrue   (window.GetHeatMapPane().GetViewBar()->TryGetEntryRect (HeatMapBarCommands::kView,  view),  L"in the row of views");
            Assert::IsTrue   (window.GetHeatMapPane().GetViewBar()->TryGetEntryRect (HeatMapBarCommands::kBlend, blend), L"with Blend");
            Assert::IsTrue   (blend.left >= view.right, L"Blend beside it");
            Assert::AreEqual (std::wstring (L"All"), window.GetHeatMapPane().GetBarLabel (HeatMapBarCommands::kView));
            Assert::AreEqual ((size_t) HeatMapView::kModeCount, window.GetHeatMapPane().GetViewCommands().size(), L"a row for each view");

            window.GetHeatMapPane().GetViewCommands()[1]->dispatch();

            Assert::AreEqual ((int) HeatMapView::Mode::Code, (int) window.GetHeatMapPane().GetView()->GetMode());
            Assert::AreEqual (std::wstring (L"Code"), window.GetHeatMapPane().GetBarLabel (HeatMapBarCommands::kView));
            Assert::IsTrue   (host.heatMapOptions.find ("view=code") != std::string::npos, L"kept");
        }



        TEST_METHOD (AClickOnACellShowsItsAddressInMemoryAndBringsMemoryForward)
        {
            CassoTheme      theme  = CassoTheme::MakeSkeuomorphic();
            HeatMapHost     host;
            HeatMapWindow   window (theme, host);
            HeatMapView   * view   = nullptr;
            RECT            cell   = {};
            POINT           at     = {};
            Word            target = 0;



            host.layout         = ClassicDebuggerLayout::MakeText();
            host.heatMapOptions = "fade=10 view=all";
            Build (window);
            window.ShowPane (DebuggerLayout::kHeatMap);
            Relayout (window);

            //  On a memory row's start, which is where the window reports it is.
            view   = window.GetHeatMapPane().GetView();
            target = (Word) (view->GetColumns() * 2 + 0x10);
            cell   = view->GetCellRect (target);
            at     = { cell.left + 1, cell.top + 1 };

            host.memoryMoves.clear();
            window.OnMouse (MakePress (DxuiMouseEventKind::Down, at));
            window.OnMouse (MakePress (DxuiMouseEventKind::Up,   at));
            Relayout (window);

            Assert::IsFalse  (host.memoryMoves.empty(), L"a memory window was moved");
            Assert::AreEqual (1, host.memoryMoves.back().first);
            Assert::AreEqual (target, host.memoryMoves.back().second.value_or (0));
            Assert::IsFalse  (view->IsVisible(), L"Memory 1 came forward over the heat map it shares a group with");
        }



        //  How the map counts is one drop-down: fading at each fade time,
        //  then cumulative. The entry reads the choice in force.
        TEST_METHOD (HowTheMapCountsIsOneDropDownAndAChoiceIsKept)
        {
            CassoTheme                       theme  = CassoTheme::MakeSkeuomorphic();
            HeatMapHost                      host;
            HeatMapWindow                    window (theme, host);
            HeatMapBarCommands               commands ({});
            std::vector<DxuiToolbar::Entry>  entries  = commands.BuildEntries (false);
            std::vector<std::wstring>        labels;
            std::wstring                     checked;



            BuildShown (window);

            Assert::IsTrue (std::ranges::any_of (entries, [] (const DxuiToolbar::Entry & entry)
            {
                return entry.command->id == HeatMapBarCommands::kMode && entry.kind == DxuiToolbar::Kind::DropDown;
            }), L"how the map counts is a drop-down");

            for (const std::shared_ptr<DxuiCommand> & row : window.GetHeatMapPane().GetFadeCommands())
            {
                labels.push_back (row->label);

                if (row->IsChecked())
                {
                    checked = row->label;
                }
            }

            Assert::IsTrue   ((std::vector<std::wstring> { L"Fade (2 s)", L"Fade (5 s)", L"Fade (10 s)", L"Fade (20 s)", L"Fade (30 s)", L"Fade (60 s)", L"Cumulative" }) == labels,
                              L"the six times, in order, then cumulative");
            Assert::AreEqual (std::wstring (L"Fade (10 s)"), checked, L"the choice in force is checked");
            Assert::AreEqual (std::wstring (L"Fade (10 s)"), window.GetHeatMapPane().GetBarLabel (HeatMapBarCommands::kMode));

            window.GetHeatMapPane().GetFadeCommands()[4]->dispatch();

            Assert::AreEqual (30, window.GetHeatMapPane().GetView()->GetOptions().fadeSeconds);
            Assert::AreEqual (std::string ("fade=30 view=all"), host.heatMapOptions, L"kept");
            Assert::AreEqual (std::wstring (L"Fade (30 s)"), window.GetHeatMapPane().GetBarLabel (HeatMapBarCommands::kMode));
            Assert::IsTrue   (window.GetHeatMapPane().GetFadeCommands()[4]->IsChecked(), L"the rows are built again with the new check");
        }



        //  Reset counts is on the bar only while the map counts totals, as
        //  there is nothing to reset while it fades.
        TEST_METHOD (ResetCountsIsOnTheBarOnlyWhileCumulative)
        {
            CassoTheme     theme  = CassoTheme::MakeSkeuomorphic();
            HeatMapHost    host;
            HeatMapWindow  window (theme, host);
            RECT           entry  = {};



            BuildShown (window);

            Assert::IsFalse  (window.GetHeatMapPane().GetBar()->TryGetEntryRect (HeatMapBarCommands::kResetCounts, entry), L"nothing to reset while fading");

            window.GetHeatMapPane().GetFadeCommands().back()->dispatch();
            Relayout (window);

            Assert::IsTrue   (window.GetHeatMapPane().GetView()->GetOptions().cumulative);
            Assert::AreEqual (std::wstring (L"Cumulative"), window.GetHeatMapPane().GetBarLabel (HeatMapBarCommands::kMode));
            Assert::IsTrue   (window.GetHeatMapPane().GetBar()->TryGetEntryRect (HeatMapBarCommands::kResetCounts, entry), L"Reset counts is on the bar");

            ClickBarEntry (window, HeatMapBarCommands::kResetCounts);
            Assert::AreEqual (1, host.resets);
        }



        //  A project that counts totals brings Reset counts onto the bar when
        //  the debugger switches to it.
        TEST_METHOD (AProjectSwitchToCumulativeShowsResetCounts)
        {
            CassoTheme      theme   = CassoTheme::MakeSkeuomorphic();
            HeatMapHost     host;
            HeatMapWindow   window  (theme, host);
            HeatMapOptions  options;
            RECT            entry   = {};



            BuildShown (window);
            Assert::IsFalse (window.GetHeatMapPane().GetBar()->TryGetEntryRect (HeatMapBarCommands::kResetCounts, entry), L"fading at first");

            options.cumulative  = true;
            host.heatMapOptions = options.ToText();

            window.GetHeatMapPane().OnProjectSwitched();
            Relayout (window);

            Assert::IsTrue (window.GetHeatMapPane().GetView()->GetOptions().cumulative);
            Assert::IsTrue (window.GetHeatMapPane().GetBar()->TryGetEntryRect (HeatMapBarCommands::kResetCounts, entry), L"Reset counts is on the bar");
        }



        TEST_METHOD (BlendOnTheBarTurnsOnAndOffAndIsKept)
        {
            CassoTheme     theme  = CassoTheme::MakeSkeuomorphic();
            HeatMapHost    host;
            HeatMapWindow  window (theme, host);
            DxuiDpiScaler  scaler;



            BuildShown (window);
            Assert::IsFalse (window.GetHeatMapPane().IsBarChecked (HeatMapBarCommands::kBlend), L"off by default");

            //  Wide enough for the bar to hold Blend rather than its "..." menu.
            scaler.SetDpi (96);
            window.Layout (RECT { 0, 0, 3000, 900 }, scaler);

            ClickBarEntry (window, HeatMapBarCommands::kBlend);
            Assert::IsTrue   (window.GetHeatMapPane().GetView()->GetOptions().blend, L"on");
            Assert::IsTrue   (window.GetHeatMapPane().IsBarChecked (HeatMapBarCommands::kBlend), L"checked");
            Assert::AreEqual (std::string ("fade=10 view=all blend"), host.heatMapOptions, L"kept");

            ClickBarEntry (window, HeatMapBarCommands::kBlend);
            Assert::IsFalse  (window.GetHeatMapPane().GetView()->GetOptions().blend);
        }



        //  A click at a point, as the mouse makes it.
        static void ClickAt (HeatMapWindow & window, POINT at)
        {
            (void) window.OnMouse (MakePress (DxuiMouseEventKind::Move, at));
            (void) window.OnMouse (MakePress (DxuiMouseEventKind::Down, at));
            (void) window.OnMouse (MakePress (DxuiMouseEventKind::Up,   at));
        }

        static POINT GetCenter (const RECT & rect)
        {
            return { (rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2 };
        }


        //  The zoom is a widget in the map's bottom-right corner, not buttons
        //  on the bar: it shows the zoom as a percentage, its tip says how
        //  Ctrl+wheel zooms, and a click opens a slider from the smallest cell
        //  to the largest with a Reset.
        TEST_METHOD (TheZoomWidgetZoomsTheMap)
        {
            CassoTheme     theme       = CassoTheme::MakeSkeuomorphic();
            HeatMapHost    host;
            HeatMapWindow  window (theme, host);
            HeatMapView  * view        = nullptr;
            RECT           button      = {};
            RECT           track       = {};
            RECT           moved       = {};
            RECT           anchor      = {};
            DxuiDpiScaler  scaler;
            std::wstring   text;



            BuildShown (window);

            //  Tall enough for the pane to hold the slider above the button.
            scaler.SetDpi (96);
            window.Layout (RECT { 0, 0, 1400, 3000 }, scaler);

            view   = window.GetHeatMapPane().GetView();
            button = view->GetZoomWidget().GetButtonRect();

            Assert::IsTrue   (button.right > button.left, L"the widget is placed");
            Assert::AreEqual (view->GetBounds().right  - HeatMapZoomWidget::kMarginDip - (view->HasVerticalScroll()   ? HeatMapGrid::kScrollbarDip : 0), button.right,
                              L"its margin in from the pane's right, inside a scrollbar that shows");
            Assert::AreEqual (view->GetBounds().bottom - HeatMapZoomWidget::kMarginDip, button.bottom, L"and its bottom");
            Assert::AreEqual (100, HeatMapZoomWidget::GetPercent (view->GetCellPx(), view->GetStartCellPx()), L"the starting zoom is 100%");

            Assert::IsTrue   (view->TryGetZoomTipAt (GetCenter (button), anchor, text));
            Assert::IsTrue   (text.find (L"Ctrl+wheel") != std::wstring::npos, text.c_str());

            (void) window.OnMouse (MakePress (DxuiMouseEventKind::Move, GetCenter (button)));
            Assert::IsTrue   (window.GetTooltip().WantsTick(), L"the pointer resting on the zoom asks for no tip");
            Assert::IsFalse  (view->GetHover().has_value(), L"a cell under the zoom is framed");

            Assert::IsTrue   (view->GetZoomWidget().IsOpen(), L"the pointer on the zoom opens the slider");

            track = view->GetZoomWidget().GetTrackRect();
            ClickAt (window, POINT { track.right - 1, GetCenter (track).y });
            Assert::AreEqual ((int) HeatMapGrid::kMaxCellPx, view->GetCellPx(), L"the right end is the largest cell");

            moved = view->GetZoomWidget().GetTrackRect();
            Assert::IsTrue   (EqualRect (&track, &moved) != FALSE, L"the slider stays put as the zoom changes the map");

            ClickAt (window, POINT { track.left, GetCenter (track).y });
            Assert::AreEqual (1, view->GetCellPx(), L"the left end is the smallest");

            ClickAt (window, GetCenter (view->GetZoomWidget().GetResetRect()));
            Assert::AreEqual (view->GetStartCellPx(), view->GetCellPx(), L"Reset fits the map again");

            ClickAt (window, GetCenter (button));
            Assert::IsFalse  (view->GetZoomWidget().IsOpen(), L"a click on the zoom closes it");

            (void) window.OnMouse (MakePress (DxuiMouseEventKind::Move, GetCenter (button)));
            Assert::IsFalse  (view->GetZoomWidget().IsOpen(), L"and the pointer resting there doesn't open it again");

            ClickAt (window, GetCenter (button));
            Assert::IsTrue   (view->GetZoomWidget().IsOpen(), L"a click opens it");
        }



        static DxuiMouseEvent MakeCtrlWheel (POINT point, float notches)
        {
            DxuiMouseEvent  wheel;



            wheel.kind        = DxuiMouseEventKind::Wheel;
            wheel.ctrl        = true;
            wheel.wheelDelta  = notches;
            wheel.positionDip = point;
            return wheel;
        }


        //  Ctrl+wheel anywhere in the pane zooms the map: over a cell about
        //  the pointer, and over the bar or the empty area under a map
        //  zoomed out about the map's middle. Over another pane it sizes that
        //  pane's text.
        TEST_METHOD (CtrlWheelAnywhereInThePaneZoomsTheMapAndElsewhereTheText)
        {
            CassoTheme      theme   = CassoTheme::MakeSkeuomorphic();
            HeatMapHost     host;
            HeatMapWindow   window  (theme, host);
            HeatMapView   * view    = nullptr;
            DxuiDpiScaler   scaler;
            float           zoom    = 0.0f;
            RECT            cell    = {};
            RECT            bounds  = {};
            RECT            map     = {};
            RECT            console = {};
            POINT           at      = {};
            Word            target  = 0;
            int             before  = 0;



            BuildShown (window);
            view   = window.GetHeatMapPane().GetView();
            target = (Word) (view->GetColumns() * 2 + 3);
            cell   = view->GetCellRect (target);
            zoom   = window.GetTextZoom();
            before = view->GetCellPx();
            at     = { cell.left + 1, cell.top + 1 };

            Assert::IsTrue   (window.OnMouse (MakeCtrlWheel (at, 1.0f)));
            Assert::IsTrue   (view->GetCellPx() > before, L"the map zoomed");
            Assert::AreEqual (zoom, window.GetTextZoom(), L"and the text did not");
            Assert::IsTrue   (view->GetCellRect (target).top <= at.y && at.y <= view->GetCellRect (target).bottom, L"about the pointer");

            before = view->GetCellPx();
            Assert::IsTrue   (window.OnMouse (MakeCtrlWheel (GetCenter (window.GetHeatMapPane().GetBar()->GetBounds()), 1.0f)));
            Assert::IsTrue   (view->GetCellPx() > before, L"over the bar, the map zoomed");
            Assert::AreEqual (zoom, window.GetTextZoom(), L"over the bar, the text did not");

            //  Tall enough for the smallest map to end above the pane's bottom.
            scaler.SetDpi (96);
            window.Layout (RECT { 0, 0, 1400, 3000 }, scaler);
            view->ZoomTo (1);

            bounds = view->GetBounds();
            map    = view->GetMapRect();
            at     = { (map.left + map.right) / 2, (map.bottom + bounds.bottom) / 2 };

            Assert::IsTrue   (map.bottom < bounds.bottom, L"the smallest map ends above the pane's bottom");
            Assert::IsFalse  (view->IsOverMap (at), L"the point is under the map");

            Assert::IsTrue   (window.OnMouse (MakeCtrlWheel (at, 1.0f)));
            Assert::AreEqual (2, view->GetCellPx(), L"under the map, the map zoomed");
            Assert::AreEqual (zoom, window.GetTextZoom(), L"under the map, the text did not");

            console = window.GetPaneContentForTest (DebuggerLayout::kConsole)->GetBounds();
            Assert::IsTrue   (window.OnMouse (MakeCtrlWheel (GetCenter (console), 1.0f)));
            Assert::IsTrue   (window.GetTextZooms().GetPaneZoom (DebuggerLayout::kConsole) > 1.0f, L"over the console, Ctrl+wheel sizes the console's text");
            Assert::AreEqual (zoom, window.GetTextZoom(), L"and not every pane's");
            Assert::AreEqual (2, view->GetCellPx(), L"and the map stays at its zoom");
        }



        //  Enter in the address box moves the map to an address at the largest
        //  zoom, centered and outlined: a hex address at once, and a symbol once
        //  the CPU thread has evaluated it. An address that can't be evaluated
        //  doesn't move the map.
        TEST_METHOD (TheAddressBoxShowsAnAddressAtTheLargestZoom)
        {
            CassoTheme      theme    = CassoTheme::MakeSkeuomorphic();
            HeatMapHost     host;
            HeatMapWindow   window   (theme, host);
            HeatMapView   * view     = nullptr;
            RECT            cell     = {};
            RECT            map      = {};
            auto            symbol   = std::make_shared<DebuggerViewSnapshot>();
            auto            bad      = std::make_shared<DebuggerViewSnapshot>();



            BuildShown (window);
            view = window.GetHeatMapPane().GetView();

            window.GetHeatMapPane().GetAddressBox()->SetText (L"$2000");
            Assert::IsTrue (window.GetHeatMapPane().SubmitTextBox (window.GetHeatMapPane().GetAddressBox()));

            cell = view->GetCellRect (0x2000);
            map  = view->GetMapRect();

            Assert::AreEqual (HeatMapGrid::kMaxCellPx, view->GetCellPx(), L"the largest zoom");
            Assert::IsTrue   (view->GetShownAddress() == std::optional<Word> (0x2000), L"$2000 is outlined");
            Assert::IsTrue   (std::abs ((cell.top + cell.bottom) / 2 - (map.top + map.bottom) / 2) <= HeatMapGrid::kMaxCellPx, L"and centered");

            symbol->goTo = DebuggerViewSnapshot::GoTo { DebuggerViewState::kHeatMapGoTo, Word (0x0300), "start", "", 1 };
            window.TakeSnapshot (symbol);
            Assert::IsTrue (view->GetShownAddress() == std::optional<Word> (0x0300), L"a symbol the CPU thread resolved");

            bad->goTo = DebuggerViewSnapshot::GoTo { DebuggerViewState::kHeatMapGoTo, std::nullopt, "nosuch", "No symbol NOSUCH.", 2 };
            window.TakeSnapshot (bad);
            Assert::IsTrue (view->GetShownAddress() == std::optional<Word> (0x0300), L"a bad expression doesn't move the map");
        }



        //  Ctrl+Plus and Ctrl+Minus zoom the map while it has the focus, as
        //  Ctrl+wheel over it does, and Ctrl+0 fits it again. With the focus
        //  in another pane they size that pane's text.
        TEST_METHOD (CtrlPlusAndMinusZoomTheMapWhileItHasTheFocus)
        {
            CassoTheme      theme  = CassoTheme::MakeSkeuomorphic();
            HeatMapHost     host;
            HeatMapWindow   window (theme, host);
            HeatMapView   * view   = nullptr;
            DxuiKeyEvent    plus   = { DxuiKeyEventKind::Down, VK_OEM_PLUS,  false, false, true, false };
            DxuiKeyEvent    minus  = { DxuiKeyEventKind::Down, VK_OEM_MINUS, false, false, true, false };
            DxuiKeyEvent    zero   = { DxuiKeyEventKind::Down, '0',          false, false, true, false };
            float           zoom   = 0.0f;
            int             start  = 0;
            int             zoomed = 0;



            BuildShown (window);
            view  = window.GetHeatMapPane().GetView();
            zoom  = window.GetTextZoom();
            start = view->GetCellPx();

            window.FocusControl (view);

            Assert::IsTrue   (window.OnKey (plus));
            Assert::IsTrue   (window.OnKey (plus));
            Assert::IsTrue   (view->GetCellPx() > start, L"Ctrl+Plus zoomed the map in");
            Assert::AreEqual (zoom, window.GetTextZoom(), L"and not the text");

            zoomed = view->GetCellPx();
            Assert::IsTrue   (window.OnKey (minus));
            Assert::IsTrue   (view->GetCellPx() < zoomed, L"Ctrl+Minus zoomed it out");
            Assert::AreEqual (zoom, window.GetTextZoom(), L"and not the text");

            Assert::IsTrue   (window.OnKey (zero));
            Assert::AreEqual (view->GetStartCellPx(), view->GetCellPx(), L"Ctrl+0 fits the map again");

            window.FocusControl (window.FindPaneForTest (DebuggerLayout::kRegisters)->GetLists().front());

            Assert::IsTrue   (window.OnKey (plus));
            Assert::IsTrue   (window.GetTextZooms().GetPaneZoom (DebuggerLayout::kRegisters) > 1.0f, L"with the focus on the registers, Ctrl+Plus sizes the registers' text");
            Assert::AreEqual (zoom, window.GetTextZoom(), L"and not every pane's");
            Assert::AreEqual (view->GetStartCellPx(), view->GetCellPx(), L"and the map stays at its zoom");
        }



        //  The heat map floated into a separate window and laid out there;
        //  returns the floating window.
        static DxuiDockedWindow * FloatHeatMap (HeatMapWindow & window)
        {
            DxuiDockedWindow  * floating = nullptr;



            Assert::IsTrue (window.GetDockSite()->EditPaneLayout().Float (DebuggerLayout::kHeatMap, L"", RECT { 0, 0, 700, 600 }), L"the heat map is in the layout");

            window.GetFloatingPanes().MarkSyncNeeded();
            window.GetFloatingPanes().Sync();

            floating = window.GetFloatingPanes().Find (DebuggerLayout::kHeatMap);
            Assert::IsNotNull (floating, L"the heat map floats in a window");

            (void) floating->Deliver (WM_SIZE, SIZE_RESTORED, MAKELPARAM (700, 600));
            Assert::IsTrue (window.GetHeatMapPane().GetView()->GetBounds().bottom > window.GetHeatMapPane().GetView()->GetBounds().top,
                            L"the map is laid out in its window");
            return floating;
        }



        //  Ctrl+wheel over a floating heat map's bar zooms the map, as it does
        //  docked.
        TEST_METHOD (CtrlWheelOverAFloatingHeatMapsBarZoomsTheMap)
        {
            CassoTheme      theme  = CassoTheme::MakeSkeuomorphic();
            HeatMapHost     host;
            HeatMapWindow   window (theme, host);
            HeatMapView   * view   = nullptr;
            float           zoom   = 0.0f;
            int             before = 0;



            BuildShown (window);
            (void) FloatHeatMap (window);

            view   = window.GetHeatMapPane().GetView();
            zoom   = window.GetTextZoom();
            before = view->GetCellPx();

            Assert::IsTrue   (window.GetFloatingPanes().RouteMouse (DebuggerLayout::kHeatMap, MakeCtrlWheel (GetCenter (window.GetHeatMapPane().GetBar()->GetBounds()), 1.0f)));
            Assert::IsTrue   (view->GetCellPx() > before, L"over the floating bar, the map zoomed");
            Assert::AreEqual (zoom, window.GetTextZoom(), L"and the text did not");
        }



        //  A floating map's cell tip is drawn in the floating window's
        //  tooltip, as the docked map's is in the debugger window's.
        TEST_METHOD (AFloatingMapsCellTipIsDrawnInItsWindow)
        {
            CassoTheme             theme  = CassoTheme::MakeSkeuomorphic();
            HeatMapHost            host;
            HeatMapWindow          window (theme, host);
            HeatMapView          * view   = nullptr;
            const DxuiTooltip    * tip    = nullptr;
            RECT                   cell   = {};
            DxuiMouseEvent         move;
            HeatAccessHover        hover;
            Word                   target = 0;



            BuildShown (window);
            (void) FloatHeatMap (window);

            view   = window.GetHeatMapPane().GetView();
            target = (Word) (view->GetColumns() * 2 + 3);
            cell   = view->GetCellRect (target);

            hover.address = target;
            view->SetHoverAccess (std::make_shared<const HeatAccessHover> (hover));

            move.kind        = DxuiMouseEventKind::Move;
            move.positionDip = { cell.left + 1, cell.top + 1 };
            (void) window.GetFloatingPanes().RouteMouse (DebuggerLayout::kHeatMap, move);
            (void) window.GetFloatingPanes().RouteMouse (DebuggerLayout::kHeatMap, move);

            tip = window.GetFloatingPanes().FindTip (DebuggerLayout::kHeatMap);
            Assert::IsNotNull (tip, L"the floating window has a tooltip");
            const_cast<DxuiTooltip *> (tip)->Tick ((int64_t) GetTickCount64() + kPastDelayMs);
            Assert::IsTrue    (tip->IsVisible(), L"the cell's tip is up in the floating window");
            Assert::AreEqual  (view->GetTipText (target), tip->GetText());
            Assert::IsFalse   (window.GetTooltip().IsVisible(), L"and not in the debugger window");
        }



        //  A floating map's tip is up in the floating window once the delay
        //  passes, and its last writer and reader lines are filled in once a
        //  snapshot contains them.
        TEST_METHOD (AFloatingMapsTipIsFilledInOnceItsWriterAndReaderArrive)
        {
            CassoTheme                               theme    = CassoTheme::MakeSkeuomorphic();
            HeatMapHost                              host;
            HeatMapWindow                            window   (theme, host);
            HeatMapView                            * view     = nullptr;
            const DxuiTooltip                      * tip      = nullptr;
            RECT                                     cell     = {};
            DxuiMouseEvent                           move;
            HeatAccessHover                          hover;
            std::unique_ptr<DebuggerViewSnapshot>    heap     = std::make_unique<DebuggerViewSnapshot>();
            DebuggerViewSnapshot                   & snapshot = *heap;
            Word                                     target   = 0;



            BuildShown (window);
            (void) FloatHeatMap (window);

            view   = window.GetHeatMapPane().GetView();
            target = (Word) (view->GetColumns() * 2 + 3);
            cell   = view->GetCellRect (target);

            move.kind        = DxuiMouseEventKind::Move;
            move.positionDip = { cell.left + 1, cell.top + 1 };
            (void) window.GetFloatingPanes().RouteMouse (DebuggerLayout::kHeatMap, move);

            tip = window.GetFloatingPanes().FindTip (DebuggerLayout::kHeatMap);
            Assert::IsNotNull (tip, L"the floating window has a tooltip");
            const_cast<DxuiTooltip *> (tip)->Tick ((int64_t) GetTickCount64() + kPastDelayMs);
            Assert::IsTrue    (tip->IsVisible(), L"up before its writer and reader are in");
            Assert::IsTrue    (tip->GetText().contains (s_kchEllipsis), L"with ellipses in their place");

            hover.address           = target;
            snapshot.heatMap.hover  = std::make_shared<const HeatAccessHover> (hover);
            snapshot.heatMap.banks  = window.GetHeatMapPane().GetBanks();
            window.GetHeatMapPane().Apply (snapshot);

            Assert::IsTrue    (tip->IsVisible(), L"the tip is up in the floating window once they are");
            Assert::AreEqual  (view->GetTipText (target), tip->GetText());
            Assert::IsFalse   (tip->GetText().contains (s_kchEllipsis), L"filled in");
        }



        //  The machine doesn't read its map while the pane is closed. Coloring
        //  all the cells for each snapshot was a third of the window's time.
        TEST_METHOD (WhileThePaneIsClosedTheCellsAreNotColoredAgain)
        {
            static constexpr Word                    kHot   = 0x0300;
            CassoTheme                               theme  = CassoTheme::MakeSkeuomorphic();
            HeatMapHost                              host;
            HeatMapWindow                            window (theme, host);
            HeatMapView                            * view   = nullptr;
            std::unique_ptr<DebuggerViewSnapshot>    read   = std::make_unique<DebuggerViewSnapshot>();
            std::unique_ptr<DebuggerViewSnapshot>    unread = std::make_unique<DebuggerViewSnapshot>();
            uint32_t                                 hot    = 0;
            uint32_t                                 cold   = 0;
            uint64_t                                 builds = 0;



            BuildShown (window);

            read->heatMap.serial = 5;
            read->heatMap.execute.assign ((size_t) HeatMapCells::kAddressCount, 0);
            read->heatMap.execute[kHot] = 0xFF;

            view = window.GetHeatMapPane().GetView();
            window.GetHeatMapPane().Apply (*read);
            hot = view->GetCellColor (kHot);

            window.GetHeatMapPane().Apply (*unread);
            cold   = view->GetCellColor (kHot);
            builds = view->GetBuildCount();
            Assert::AreNotEqual (hot, cold, L"cleared");

            window.GetHeatMapPane().Apply (*unread);
            window.GetHeatMapPane().Apply (*unread);
            Assert::AreEqual (builds, view->GetBuildCount());

            window.GetHeatMapPane().Apply (*read);
            Assert::AreEqual (hot, view->GetCellColor (kHot), L"the last reading again, with the pane open");
        }



        //  Tab goes through the pane in reading order: the toolbars' rows top
        //  to bottom, the address box after the buttons to its left, then the
        //  map, then the title bar.
        TEST_METHOD (TabGoesThroughThePaneInReadingOrder)
        {
            CassoTheme                   theme  = CassoTheme::MakeSkeuomorphic();
            HeatMapHost                  host;
            HeatMapWindow                window (theme, host);
            HeatMapView                * view   = nullptr;
            DxuiKeyEvent                 tab    = { DxuiKeyEventKind::Down, VK_TAB, false, false, false, false };
            DxuiKeyEvent                 back   = { DxuiKeyEventKind::Down, VK_TAB, false, true,  false, false };
            std::vector<IDxuiControl *>  before;



            BuildShown (window);
            view = window.GetHeatMapPane().GetView();
            window.FocusControl (view);

            for (int i = 0; i < 20; i++)
            {
                (void) window.OnKey (back);

                if (window.GetPaneOfFocus() != DebuggerLayout::kHeatMap)
                {
                    break;
                }

                before.insert (before.begin(), window.GetFocused());
            }

            std::erase (before, static_cast<IDxuiControl *> (view));
            Assert::IsTrue  (before.size() >= 3, L"the bars come before the map");
            Assert::IsNotNull (dynamic_cast<DxuiToolbar *> (before.front()), L"first, the top bar's buttons");
            Assert::IsNotNull (dynamic_cast<DxuiToolbar *> (before.back()),  L"last before the map, the second row's bar");

            for (size_t i = 0; i < before.size(); i++)
            {
                Assert::IsTrue (i == 0 || before[i]->GetBounds().top + 4 >= before[i - 1]->GetBounds().top, L"top to bottom");
                Assert::IsTrue (i == 0 || before[i]->GetBounds().top > before[i - 1]->GetBounds().bottom || before[i]->GetBounds().left >= before[i - 1]->GetBounds().left, L"left to right in a row");
            }

            window.FocusControl (view);
            (void) window.OnKey (tab);
            Assert::IsNotNull (dynamic_cast<DxuiTabGroup *> (window.GetFocused()), L"after the map, the title bar");
        }



        //  With the keyboard on the map, the framed cell's tip opens after the
        //  hover delay, against the cell.
        TEST_METHOD (TheCellFramedByTheKeysShowsItsTipAfterTheDelay)
        {
            constexpr int64_t   kPastDwellMs = 60000;
            CassoTheme          theme        = CassoTheme::MakeSkeuomorphic();
            HeatMapHost         host;
            HeatMapWindow       window (theme, host);
            DxuiTooltip       & tooltip      = const_cast<DxuiTooltip &> (window.GetTooltip());   // the window has only a const accessor
            HeatMapView       * view         = nullptr;
            DxuiKeyEvent        right        = { DxuiKeyEventKind::Down, VK_RIGHT, false, false, false, false };



            BuildShown (window);
            view = window.GetHeatMapPane().GetView();
            window.FocusControl (view);

            window.SetFocusCueVisible (true);   // as the key router does for a key that moves the focus
            (void) window.OnKey (right);
            Assert::IsTrue   (view->GetHover().has_value(), L"the key frames a cell");

            tooltip.Tick ((int64_t) GetTickCount64() + kPastDwellMs);
            Assert::IsTrue   (window.GetTooltip().IsVisible(), L"up once the delay passes");
            Assert::IsTrue   (window.GetTooltip().GetText().starts_with (std::format (L"${:04X}", *view->GetHover())), window.GetTooltip().GetText().c_str());
        }



        //  The tip is up once the delay passes, before the machine has looked
        //  up what last wrote and read the cell; those lines are filled in
        //  when they arrive.
        TEST_METHOD (OverTheMapTheTipShowsOnceTheDelayPasses)
        {
            CassoTheme       theme  = CassoTheme::MakeSkeuomorphic();
            HeatMapHost      host;
            HeatMapWindow    window (theme, host);
            HeatMapView    * view   = nullptr;
            RECT             cell   = {};
            DxuiMouseEvent   move;
            HeatAccessHover  hover;
            Word             target = 0;



            BuildShown (window);
            view   = window.GetHeatMapPane().GetView();
            target = (Word) (view->GetColumns() * 2 + 3);
            cell   = view->GetCellRect (target);

            move.kind        = DxuiMouseEventKind::Move;
            move.positionDip = { cell.left + 1, cell.top + 1 };
            (void) window.OnMouse (move);

            const_cast<DxuiTooltip &> (window.GetTooltip()).Tick ((int64_t) GetTickCount64() + kPastDelayMs);
            Assert::IsTrue  (window.GetTooltip().IsVisible(), L"up before its writer and reader are in");
            Assert::IsTrue  (window.GetTooltip().GetText().contains (s_kchEllipsis), L"with ellipses in their place");
            Assert::IsTrue  (view->GetHover().has_value(), L"and the cell is framed");

            hover.address = target;
            view->SetHoverAccess (std::make_shared<const HeatAccessHover> (hover));
            (void) window.OnMouse (move);

            Assert::IsTrue   (window.GetTooltip().IsVisible(), L"up once they are");
            Assert::IsFalse  (window.GetTooltip().GetText().contains (s_kchEllipsis), L"filled in");
            Assert::AreEqual (view->GetTipText (target), window.GetTooltip().GetText());
            Assert::IsTrue   (window.GetTooltip().GetText().starts_with (std::format (L"${:04X}  untouched\n", target)), L"the whole tip");
        }



        //  A pane slid out from an edge lies over the heat map, and over it
        //  the tip is the slid pane's, not the cell's under it.
        TEST_METHOD (NoCellTipShowsOverAPaneSlidOutOverTheMap)
        {
            CassoTheme                      theme  = CassoTheme::MakeSkeuomorphic();
            HeatMapHost                     host;
            std::unique_ptr<HeatMapWindow>  window;
            HeatMapView                   * view   = nullptr;
            RECT                            slid   = {};
            RECT                            cell   = {};
            DxuiMouseEvent                  move;
            HeatAccessHover                 hover;
            bool                            found  = false;
            Word                            target = 0;



            //  The console slid out from each edge in turn, in a window of its
            //  own each time, until it lies over a whole cell of the map.
            for (DxuiDockSide side : { DxuiDockSide::Left, DxuiDockSide::Right, DxuiDockSide::Bottom, DxuiDockSide::Top })
            {
                if (found)
                {
                    break;
                }

                window = std::make_unique<HeatMapWindow> (theme, host);
                BuildShown (*window);

                Assert::IsTrue (window->GetDockSite()->EditPaneLayout().AutoHide (DebuggerLayout::kConsole, side));
                window->GetDockSite()->Relayout();
                Relayout (*window);
                window->GetDockSite()->SlideOut (DebuggerLayout::kConsole);

                view = window->GetHeatMapPane().GetView();
                slid = window->GetDockSite()->GetSlidRect();

                for (int address = 0; address < 0x10000 && !found; address += 0x11)
                {
                    RECT  both = {};

                    cell  = view->GetCellRect ((Word) address);
                    found = IntersectRect (&both, &cell, &slid) != FALSE && EqualRect (&both, &cell) != FALSE;

                    if (found)
                    {
                        target = (Word) address;
                    }
                }
            }

            if (!found || view == nullptr)
            {
                Assert::Fail (L"a cell of the map lies under the slid-out console");
                return;
            }

            hover.address = target;
            view->SetHoverAccess (std::make_shared<const HeatAccessHover> (hover));

            move.kind        = DxuiMouseEventKind::Move;
            move.positionDip = { (cell.left + cell.right) / 2, (cell.top + cell.bottom) / 2 };
            (void) window->OnMouse (move);
            (void) window->OnMouse (move);

            Assert::IsFalse (window->GetTooltip().IsVisible() && window->GetTooltip().GetText() == view->GetTipText (target),
                             L"the cell's tip is drawn over the slid-out console");
        }
    };
}
