#include "Pch.h"

#include "DebuggerTests/ClassicDebuggerLayout.h"

#include "CaptureTests/FakeHostDialogs.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerWindow.h"
#include "Ui/Debugger/Panes/CInfoVisibility.h"
#include "Ui/Debugger/Panes/LocalsPane.h"
#include "Ui/Debugger/Panes/MemoryPane.h"
#include "Ui/Debugger/Panes/MemoryWindows.h"
#include "Ui/Debugger/Panes/SoftRegistersPane.h"
#include "Ui/Debugger/Panes/SoftStackPane.h"
#include "Ui/Debugger/Panes/UndoListPanes.h"

#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace SoftRegistersPaneTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  PaneHost
    //
    //  A host with lists of the actions the window sends, and a field for the pane's view.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class PaneHost : public IDebuggerWindowHost
    {
    public:
        void  RunDebuggerCommand      (const std::string &)                      override {}
        void  PauseDebugger           ()                                         override {}
        void  SetDebuggerCodeLines    (int, int)                                 override {}
        void  SetDebuggerCodeAddress  (std::optional<Word>, int)                 override {}
        void  SetDebuggerCodeTop      (Word, int)                                override {}
        void  SetDebuggerFollowView   (int)                                      override {}
        void  CloseDebuggerCodeView   (int)                                      override {}
        void  SetDebuggerMemoryWindow (int, std::optional<Word>)                 override {}
        void  SetDebuggerTraceTop     (std::optional<uint64_t>)                  override {}
        void  GoToDebuggerMemory      (int, const std::string &)                 override {}
        void  ScrollDebuggerCode      (int, int)                                 override {}
        void  OnDebuggerWindowClosed  ()                                         override {}
        void  SetDebuggerKeyScheme    (const std::string &)                      override {}
        void  SetDebuggerLayout       (const std::string &)                      override {}
        void  SetDebuggerOpenViews    (const std::string &)                      override {}
        void  SetDebuggerPlacement    (const RECT &)                             override {}

        void  RunDebuggerCommandInMode (const std::string & line, CommandMode mode) override { lines.push_back ({ line, mode }); }
        void  RunDebuggerAction        (const DebuggerAction & action)            override { actions.push_back (action); }

        bool  TakeDebuggerUpdate (std::shared_ptr<const DebuggerViewSnapshot> &, std::vector<std::string> &) override { return false; }
        bool  TryGetDebuggerPlacement (RECT &)                                   override { return false; }

        IHostDialogs &  GetHostDialogs()         noexcept override { return dialogs; }
        std::string     GetDebuggerKeyScheme()            override { return {}; }
        std::string     GetDebuggerLayout()               override { return ClassicDebuggerLayout::MakeText(); }
        std::string     GetDebuggerOpenViews()            override { return {}; }

        SourceLookup  FindDebuggerSource         (const DebugSourceFile &, const std::wstring &, const std::string &)                     override { return {}; }
        SourceLookup  MatchDroppedDebuggerSource (const std::vector<DebugSourceFile> &, const std::wstring &, const std::string &, int &) override { return {}; }

        std::vector<DebuggerAction>                       actions;
        std::vector<std::pair<std::string, CommandMode>>  lines;
        FakeHostDialogs                                   dialogs;
        int                                               softRegisterView = -1;

        int   GetDebuggerSoftRegisterView()           override { return softRegisterView; }
        void  SetDebuggerSoftRegisterView (int view)  override { softRegisterView = view; }
    };






    ////////////////////////////////////////////////////////////////////////////////
    //
    //  PaneWindow
    //
    //  The debugger window with its controls built and no HWND.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class PaneWindow : public DebuggerWindow
    {
    public:
        PaneWindow (const CassoTheme & theme, IDebuggerWindowHost & host)
        {
            m_look.SetTheme (&theme);
            m_host  = &host;
        }

        using DebuggerWindow::OnCreate;
        using DebuggerWindow::GetRegistersPane;
        using DebuggerWindow::GetStackPane;
        using DebuggerWindow::GetMemoryGroup;
        using DebuggerWindow::GetPaneContentForTest;
        using DebuggerWindow::FindPaneForTest;
        using DebuggerWindow::SetSnapshotForTest;
        using DebuggerWindow::Layout;
        using DebuggerWindow::TakeSnapshot;
        using DebuggerWindow::OnKey;
        using DebuggerWindow::OnMouse;
        using DebuggerWindow::GetDockSite;
        using DebuggerWindow::FocusPaneForTest;
        using DebuggerWindow::GetFocused;
        using DebuggerWindow::GetCodeList;

        //  The control a Tab or Shift+Tab moves the focus to.
        IDxuiControl *  PressTab (bool isBack)
        {
            DxuiKeyEvent  down = { DxuiKeyEventKind::Down, (WPARAM) VK_TAB, false, isBack, false, false };



            (void) OnKey (down);
            return GetFocused();
        }

        //  Where a control is in the tab order, or -1.
        int  GetTabPosition (const IDxuiControl * control) const
        {
            for (size_t i = 0; i < GetFocusManagerForTest().GetTabOrderCount(); i++)
            {
                if (GetFocusManagerForTest().GetTabOrderAt (i) == control)
                {
                    return (int) i;
                }
            }

            return -1;
        }

        //  A description of the tab order, for a failure message.
        std::wstring  DescribeTabOrder() const
        {
            std::wstring  text;



            for (size_t i = 0; i < GetFocusManagerForTest().GetTabOrderCount(); i++)
            {
                RECT  at = GetFocusManagerForTest().GetTabOrderAt (i)->GetBounds();



                text += std::format (L"{}:{} ({},{}) ", i, TextEncoding::NarrowToWide (typeid (*GetFocusManagerForTest().GetTabOrderAt (i)).name()), at.left, at.top);
            }

            return text;
        }

        SoftRegistersPane * GetSoftRegisters() const { return static_cast<SoftRegistersPane *> (FindPaneForTest (DebuggerLayout::kSoftRegisters)); }
        LocalsPane        * GetLocals()        const { return static_cast<LocalsPane *>        (FindPaneForTest (DebuggerLayout::kLocals)); }
        SoftStackPane     * GetSoftStack()     const { return static_cast<SoftStackPane *>     (FindPaneForTest (DebuggerLayout::kSoftStack)); }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  MakeSnapshot
    //
    //  A snapshot with the soft registers and, when `hasInfo`, C debug info.
    //
    ////////////////////////////////////////////////////////////////////////////////

    static std::shared_ptr<DebuggerViewSnapshot> MakeSnapshot (bool hasInfo, bool isPaused = true, std::shared_ptr<const CDebugInfo> info = nullptr)
    {
        std::shared_ptr<DebuggerViewSnapshot>  snapshot = std::make_shared<DebuggerViewSnapshot>();



        snapshot->isPaused = isPaused;
        snapshot->pc       = 0x0300;
        snapshot->cycles   = 1000;

        for (const char * name : { "A", "X", "Y", "S", "P", "PC", "Cycles", "Trips", "Last branch" })
        {
            snapshot->registers.push_back ({ name, "00" });
        }

        if (hasInfo)
        {
            snapshot->cInfo = info != nullptr ? info : std::make_shared<CDebugInfo>();

            for (int i = 0; i < 32; i++)
            {
                snapshot->softRegisters.push_back ({ std::format ("RC{}", i), std::format ("{:02X}", i) });
            }

            for (int i = 0; i < 16; i++)
            {
                snapshot->softRegisters.push_back ({ std::format ("RS{}", i), std::format ("{:04X}", 0xBF00 + i) });
            }

            snapshot->softStack.push_back ({ "main", false, 0xBF00, "01 02", "x" });
            snapshot->softStack.push_back ({ "main", true,  0xBF08, "03 04", ""  });
            snapshot->softStack.push_back ({ "main", true,  0xBF10, "...",   ""  });
        }

        return snapshot;
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  CInfoVisibilityTests
    //
    //  When a pane for llvm-mos programs is visible.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (CInfoVisibilityTests)
    {
    public:

        TEST_METHOD (HiddenWithoutCDebugInfo)
        {
            CInfoVisibility  visibility;



            Assert::IsFalse (visibility.Apply (*MakeSnapshot (false)));
            Assert::IsFalse (visibility.IsShown());
        }


        TEST_METHOD (ShownWhenAnElfFileLoadsAndHiddenWhenItUnloads)
        {
            CInfoVisibility  visibility;



            Assert::IsTrue  (visibility.Apply (*MakeSnapshot (true)));
            Assert::IsTrue  (visibility.IsShown());

            Assert::IsTrue  (visibility.Apply (*MakeSnapshot (false)));
            Assert::IsFalse (visibility.IsShown());
        }


        TEST_METHOD (ACc65DebugFileHasNoCDebugInfoAndHidesThePane)
        {
            CInfoVisibility                        visibility;
            std::shared_ptr<DebuggerViewSnapshot>  cc65 = MakeSnapshot (false);



            cc65->source.emplace();
            cc65->source->hasCSymbols = true;

            visibility.Apply (*MakeSnapshot (true));
            Assert::IsTrue  (visibility.IsShown());

            Assert::IsTrue  (visibility.Apply (*cc65));
            Assert::IsFalse (visibility.IsShown());
        }


        TEST_METHOD (AClosedPaneStaysClosedWhileTheSameElfFileIsLoaded)
        {
            CInfoVisibility                        visibility;
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = MakeSnapshot (true);



            visibility.Apply (*snapshot);
            visibility.Close();

            Assert::IsFalse (visibility.IsShown());
            Assert::IsFalse (visibility.Apply (*snapshot), L"the next snapshot of the same program");
            Assert::IsFalse (visibility.IsShown());
        }


        TEST_METHOD (AClosedPaneOpensWhenTheNextElfFileLoads)
        {
            CInfoVisibility  visibility;



            visibility.Apply (*MakeSnapshot (true));
            visibility.Close();

            Assert::IsTrue (visibility.Apply (*MakeSnapshot (true)), L"another program's debug info");
            Assert::IsTrue (visibility.IsShown());
        }


        TEST_METHOD (AClosedPaneOpensWhenTheViewMenuOpensItWhileInfoIsLoaded)
        {
            CInfoVisibility  visibility;



            visibility.Apply (*MakeSnapshot (true));
            visibility.Close();
            visibility.Open();

            Assert::IsTrue (visibility.IsShown());
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  SoftRegistersFocusTests
    //
    //  What takes the focus in the Imaginary registers pane, and the order Tab
    //  walks its controls in.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (SoftRegistersFocusTests)
    {
    public:

        static void  PrepareWindow (PaneWindow & window, int dpi = 96, int height = 900)
        {
            DxuiDpiScaler  scaler;



            window.OnCreate();
            scaler.SetDpi ((UINT) dpi);
            window.Layout (RECT { 0, 0, 1400, height }, scaler);
            window.TakeSnapshot (MakeSnapshot (true));
            window.Layout (RECT { 0, 0, 1400, height }, scaler);

            //  The tab order is built when focus first moves.
            window.FocusPaneForTest (DebuggerLayout::kCode);
        }


        static void  Click (PaneWindow & window, const RECT & bounds)
        {
            DxuiMouseEvent  ev;



            ev.button      = DxuiMouseButton::Left;
            ev.positionDip = { (bounds.left + bounds.right) / 2, (bounds.top + bounds.bottom) / 2 };
            ev.kind        = DxuiMouseEventKind::Down;
            (void) window.OnMouse (ev);
            ev.kind        = DxuiMouseEventKind::Up;
            (void) window.OnMouse (ev);
        }


        //  Activating another pane focuses that pane's main control, and the
        //  Imaginary registers' segmented control doesn't take the focus.
        TEST_METHOD (ActivatingAnotherPaneDoesNotFocusTheSegmentedControl)
        {
            CassoTheme   theme;
            PaneHost     host;
            PaneWindow   window (theme, host);



            PrepareWindow (window);

            window.FocusPaneForTest (DebuggerLayout::kSoftRegisters);
            Assert::IsTrue (window.GetFocused() == window.GetSoftRegisters()->GetGrid(), L"the grid is the pane's main control");

            window.FocusPaneForTest (DebuggerLayout::kCode);

            Assert::IsTrue  (window.GetFocused() == window.GetCodeList (0));
            Assert::IsFalse (window.GetSoftRegisters()->GetSegments()->IsFocused());
        }


        //  A press on the segmented control focuses it, and a press elsewhere
        //  takes the focus away again.
        TEST_METHOD (AClickFocusesTheSegmentedControlAndAClickElsewhereLeaves)
        {
            CassoTheme   theme;
            PaneHost     host;
            PaneWindow   window (theme, host);



            PrepareWindow (window);

            Click (window, window.GetSoftRegisters()->GetSegments()->GetBounds());
            Assert::IsTrue (window.GetFocused() == window.GetSoftRegisters()->GetSegments());

            Click (window, window.GetCodeList (0)->GetBounds());
            Assert::IsTrue  (window.GetFocused() == window.GetCodeList (0));
            Assert::IsFalse (window.GetSoftRegisters()->GetSegments()->IsFocused());
        }


        //  Hiding the pane while its segmented control has the focus clears
        //  the focus from both the manager and the control.
        TEST_METHOD (HidingThePaneTakesTheFocusFromTheSegmentedControl)
        {
            CassoTheme      theme;
            PaneHost        host;
            PaneWindow      window (theme, host);
            DxuiDpiScaler   scaler;



            PrepareWindow (window);
            Click (window, window.GetSoftRegisters()->GetSegments()->GetBounds());

            scaler.SetDpi (96);
            window.TakeSnapshot (MakeSnapshot (false));
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            Assert::IsTrue  (window.GetFocused() != window.GetSoftRegisters()->GetSegments());
            Assert::IsFalse (window.GetSoftRegisters()->GetSegments()->IsFocused());
        }


        //  Tab goes from the segmented control to the grid, and Shift+Tab
        //  from the grid back to the segmented control.
        TEST_METHOD (TabAndShiftTabWalkTheSegmentedControlThenTheGrid)
        {
            CassoTheme   theme;
            PaneHost     host;
            PaneWindow   window (theme, host);



            PrepareWindow (window);
            Click (window, window.GetSoftRegisters()->GetSegments()->GetBounds());

            Assert::IsTrue (window.PressTab (false) == window.GetSoftRegisters()->GetGrid(), L"Tab from the segments");
            Assert::IsTrue (window.PressTab (true)  == window.GetSoftRegisters()->GetSegments(), L"Shift+Tab from the grid");
            Assert::IsTrue (window.PressTab (true)  != window.GetSoftRegisters()->GetGrid(), L"and on past the segments");
        }


        //  The segmented control comes just before the grid in the tab order
        //  at every text size and window height, not only where the panes
        //  beside it happen to sort clear of the pair.
        TEST_METHOD (TheSegmentedControlIsJustBeforeTheGridAtEverySizeAndHeight)
        {
            for (int dpi : { 96, 120, 144, 168, 192, 240 })
            {
                for (int height : { 600, 700, 900, 1100 })
                {
                    CassoTheme   theme;
                    PaneHost     host;
                    PaneWindow   window (theme, host);
                    int          seg  = -1;
                    int          grid = -1;



                    PrepareWindow (window, dpi, height);

                    seg  = window.GetTabPosition (window.GetSoftRegisters()->GetSegments());
                    grid = window.GetTabPosition (window.GetSoftRegisters()->GetGrid());

                    Assert::IsTrue (seg >= 0 && grid == seg + 1, std::format (L"{} dpi, {} high: the segments are at {} and the grid at {}", dpi, height, seg, grid).c_str());
                }
            }
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  SoftRegistersPaneTests
    //
    //  The Imaginary registers pane in the debugger window.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (SoftRegistersPaneTests)
    {
    public:

        static void  Fit (PaneWindow & window)
        {
            DxuiDpiScaler  scaler;
            IDxuiControl * content = window.GetPaneContentForTest (DebuggerLayout::kSoftRegisters);

            Assert::IsNotNull (content);
            content->Layout (RECT { 0, 0, 800, 400 }, scaler);
        }


        TEST_METHOD (ThePaneIsAPaneOfTheLayoutAndTheViewMenu)
        {
            CassoTheme     theme;
            PaneHost       host;
            PaneWindow     window (theme, host);
            std::vector<std::wstring>  ids = DebuggerLayout::GetPaneIds();



            window.OnCreate();

            Assert::IsNotNull (window.GetSoftRegisters());
            Assert::IsNotNull (window.GetSoftStack());
            Assert::IsTrue (std::ranges::find (ids, std::wstring (DebuggerLayout::kSoftRegisters)) != ids.end());
            Assert::IsTrue (std::ranges::find (ids, std::wstring (DebuggerLayout::kSoftStack)) != ids.end());
            Assert::IsTrue (DebuggerLayout::MakeDefault().Contains (DebuggerLayout::kSoftRegisters));
            Assert::IsTrue (DebuggerLayout::MakeDefault().Contains (DebuggerLayout::kSoftStack));
        }


        //  The Locals pane follows the C debug info as the soft panes do: it has a
        //  View menu row while the info is loaded, shows when an ELF file loads,
        //  hides without it, and stays closed after a close until the next load.
        TEST_METHOD (TheLocalsPaneFollowsTheCDebugInfoLikeTheSoftPanes)
        {
            CassoTheme     theme;
            PaneHost       host;
            PaneWindow     window (theme, host);
            bool           isShown = true;



            window.OnCreate();

            Assert::IsNotNull (window.GetLocals());
            Assert::IsTrue    (window.GetLocals()->TryGetOpened (isShown));
            Assert::IsFalse   (isShown, L"hidden before any program");
            Assert::IsFalse   (window.GetLocals()->GetViewMenuRank (MakeSnapshot (false).get()).has_value());
            Assert::IsTrue    (window.GetLocals()->GetViewMenuRank (MakeSnapshot (true).get()).has_value());

            window.GetLocals()->Apply (*MakeSnapshot (true));
            (void) window.GetLocals()->TryGetOpened (isShown);
            Assert::IsTrue (isShown);

            Assert::IsTrue (window.GetLocals()->RequestClose());
            (void) window.GetLocals()->TryGetOpened (isShown);
            Assert::IsFalse (isShown);

            window.GetLocals()->Apply (*MakeSnapshot (true));
            (void) window.GetLocals()->TryGetOpened (isShown);
            Assert::IsTrue (isShown, L"the next ELF file");

            window.GetLocals()->Apply (*MakeSnapshot (false));
            (void) window.GetLocals()->TryGetOpened (isShown);
            Assert::IsFalse (isShown, L"no C debug info");
        }


        TEST_METHOD (TheViewMenuHasTheRowOnlyWhileCDebugInfoIsLoaded)
        {
            CassoTheme     theme;
            PaneHost       host;
            PaneWindow     window (theme, host);
            std::shared_ptr<DebuggerViewSnapshot>  withInfo = MakeSnapshot (true);
            std::shared_ptr<DebuggerViewSnapshot>  without  = MakeSnapshot (false);



            window.OnCreate();

            Assert::IsTrue  (window.GetSoftRegisters()->GetViewMenuRank (withInfo.get()).has_value());
            Assert::IsFalse (window.GetSoftRegisters()->GetViewMenuRank (without.get()).has_value());
            Assert::IsTrue  (window.GetSoftStack()->GetViewMenuRank (withInfo.get()).has_value());
            Assert::IsFalse (window.GetSoftStack()->GetViewMenuRank (without.get()).has_value());
        }


        TEST_METHOD (ThePaneShowsWhenAnElfFileLoadsAndHidesWithoutIt)
        {
            CassoTheme     theme;
            PaneHost       host;
            PaneWindow     window (theme, host);
            bool           isShown = true;



            window.OnCreate();

            Assert::IsTrue  (window.GetSoftRegisters()->TryGetOpened (isShown));
            Assert::IsFalse (isShown, L"hidden before any program");

            window.GetSoftRegisters()->Apply (*MakeSnapshot (true));
            Assert::IsTrue (window.GetSoftRegisters()->TryGetOpened (isShown));
            Assert::IsTrue (isShown);

            window.GetSoftRegisters()->Apply (*MakeSnapshot (false));
            Assert::IsTrue  (window.GetSoftRegisters()->TryGetOpened (isShown));
            Assert::IsFalse (isShown, L"hidden when the ELF file unloads or a cc65 file loads");
        }


        TEST_METHOD (AClosedPaneStaysClosedUntilTheNextElfLoad)
        {
            CassoTheme                             theme;
            PaneHost                               host;
            PaneWindow                             window (theme, host);
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = MakeSnapshot (true);
            bool                                   isShown  = false;



            window.OnCreate();
            window.GetSoftRegisters()->Apply (*snapshot);

            Assert::IsFalse (window.GetSoftRegisters()->IsFixed(), L"a pane that closes for real");
            Assert::IsTrue  (window.GetSoftRegisters()->RequestClose());
            window.GetSoftRegisters()->TryGetOpened (isShown);
            Assert::IsFalse (isShown);

            window.GetSoftRegisters()->Apply (*snapshot);
            window.GetSoftRegisters()->TryGetOpened (isShown);
            Assert::IsFalse (isShown, L"the same program's next snapshot");

            window.GetSoftRegisters()->Apply (*MakeSnapshot (true));
            window.GetSoftRegisters()->TryGetOpened (isShown);
            Assert::IsTrue (isShown, L"another ELF file");
        }


        TEST_METHOD (TheViewDefaultsToBothAndTheSavedChoiceIsUsed)
        {
            CassoTheme                     theme;
            PaneHost                       host;
            PaneHost                       saved;
            std::unique_ptr<PaneWindow>    windowOwner = std::make_unique<PaneWindow> (theme, host);    // heap: two windows overflow the frame (C6262)
            std::unique_ptr<PaneWindow>    secondOwner = std::make_unique<PaneWindow> (theme, saved);   // heap: two windows overflow the frame (C6262)
            PaneWindow                   & window      = *windowOwner;
            PaneWindow                   & second      = *secondOwner;



            saved.softRegisterView = 1;

            window.OnCreate();
            second.OnCreate();

            Assert::IsTrue   (SoftRegisterLayout::View::Both == window.GetSoftRegisters()->GetView());
            Assert::AreEqual (2, window.GetSoftRegisters()->GetSegments()->GetSelected());
            Assert::IsTrue   (SoftRegisterLayout::View::Rs == second.GetSoftRegisters()->GetView());
            Assert::AreEqual (1, second.GetSoftRegisters()->GetSegments()->GetSelected());
        }


        TEST_METHOD (TheSegmentsAreRcRsAndBothAndEachChoiceChangesTheGridAndIsSaved)
        {
            CassoTheme          theme;
            PaneHost            host;
            PaneWindow          window (theme, host);
            SoftRegistersPane * pane = nullptr;



            window.OnCreate();
            pane = window.GetSoftRegisters();
            pane->Apply (*MakeSnapshot (true));
            Fit (window);

            Assert::AreEqual ((size_t) 3, pane->GetSegments()->GetSegments().size());
            Assert::AreEqual (std::wstring (L"RC (8-bit)"),  pane->GetSegments()->GetSegments()[0]);
            Assert::AreEqual (std::wstring (L"RS (16-bit)"), pane->GetSegments()->GetSegments()[1]);
            Assert::AreEqual (std::wstring (L"Both"),        pane->GetSegments()->GetSegments()[2]);

            Assert::AreEqual ((size_t) 48, pane->GetGrid()->GetCells().size());

            pane->SetView (0);
            Assert::AreEqual ((size_t) 33, pane->GetGrid()->GetCells().size(), L"the RC registers and RS0");
            Assert::AreEqual (0, host.softRegisterView);

            pane->SetView (1);
            Assert::AreEqual ((size_t) 16, pane->GetGrid()->GetCells().size());
            Assert::AreEqual (1, host.softRegisterView);

            pane->SetView (2);
            Assert::AreEqual ((size_t) 48, pane->GetGrid()->GetCells().size());
            Assert::AreEqual (2, host.softRegisterView);
        }


        TEST_METHOD (TheSegmentedControlChangesTheViewWhenItsSelectionChanges)
        {
            CassoTheme          theme;
            PaneHost            host;
            PaneWindow          window (theme, host);
            SoftRegistersPane * pane = nullptr;



            window.OnCreate();
            pane = window.GetSoftRegisters();
            pane->Apply (*MakeSnapshot (true));

            Assert::IsTrue (pane->GetSegments()->IsFocusable(), L"a Tab stop");

            pane->GetSegments()->SetFocused (true);

            Assert::IsTrue   (pane->GetSegments()->OnKey ((WPARAM) VK_LEFT));
            Assert::AreEqual (1, pane->GetSegments()->GetSelected());
            Assert::IsTrue   (SoftRegisterLayout::View::Rs == pane->GetView());
            Assert::AreEqual ((size_t) 16, pane->GetGrid()->GetCells().size());
        }


        TEST_METHOD (Rs0IsInEveryViewAndLastInTheRcView)
        {
            CassoTheme          theme;
            PaneHost            host;
            PaneWindow          window (theme, host);
            SoftRegistersPane * pane = nullptr;



            window.OnCreate();
            pane = window.GetSoftRegisters();
            pane->Apply (*MakeSnapshot (true));
            Fit (window);

            for (int segment = 0; segment < SoftRegisterLayout::kViewCount; segment++)
            {
                const std::vector<SoftRegisterGrid::Cell>  & cells = pane->GetGrid()->GetCells();

                pane->SetView (segment);

                Assert::IsFalse  (cells.empty(), L"cells in every view");
                Assert::AreEqual (std::wstring (L"RS0  $BF00"), cells[(segment == 1) ? 0 : 32].text);
            }

            pane->SetView (0);
            Assert::AreEqual (std::wstring (L"RS0 (soft stack pointer)"), pane->GetGrid()->GetCells().back().tip, L"in the RC view too");
            Assert::AreEqual ((size_t) 32, pane->GetGrid()->GetCells().size() - 1, L"after the RC registers");
        }


        TEST_METHOD (ACellIsTheNameAndTheValueAndRs0HasATip)
        {
            CassoTheme          theme;
            PaneHost            host;
            PaneWindow          window (theme, host);
            SoftRegistersPane * pane = nullptr;



            window.OnCreate();
            pane = window.GetSoftRegisters();
            pane->Apply (*MakeSnapshot (true));
            Fit (window);

            Assert::AreEqual ((size_t) 48, pane->GetGrid()->GetCells().size());
            Assert::AreEqual (std::wstring (L"RC5  $05"),   pane->GetGrid()->GetCells()[5].text);
            Assert::AreEqual (std::wstring (L"RS0  $BF00"), pane->GetGrid()->GetCells()[32].text);
            Assert::AreEqual (std::wstring (L"RS0 (soft stack pointer)"), pane->GetGrid()->GetCells()[32].tip);
            Assert::IsTrue   (pane->GetGrid()->GetCells()[5].tip.empty());
        }


        TEST_METHOD (AnRcCellEditWritesTheByteAndIsOneUndoStep)
        {
            CassoTheme          theme;
            PaneHost            host;
            PaneWindow          window (theme, host);
            SoftRegistersPane * pane = nullptr;



            window.OnCreate();
            window.SetSnapshotForTest (MakeSnapshot (true));
            pane = window.GetSoftRegisters();
            pane->Apply (*MakeSnapshot (true));
            Fit (window);

            pane->BeginEdit (5);

            Assert::IsTrue (pane->IsEditing());
            pane->GetEditor()->SetText (L"7F");
            pane->EndEdit (true);

            Assert::IsFalse  (pane->IsEditing());
            Assert::AreEqual ((size_t) 1, host.actions.size());
            Assert::AreEqual (std::string ("RC5"), host.actions[0].command.text);
            Assert::AreEqual ((Word) 0x7F, (Word) host.actions[0].command.a1);
            Assert::IsTrue   (pane->GetHistory().CanUndo());
        }


        TEST_METHOD (AnRsCellEditWritesTheWord)
        {
            CassoTheme          theme;
            PaneHost            host;
            PaneWindow          window (theme, host);
            SoftRegistersPane * pane = nullptr;



            window.OnCreate();
            window.SetSnapshotForTest (MakeSnapshot (true));
            pane = window.GetSoftRegisters();
            pane->Apply (*MakeSnapshot (true));
            Fit (window);

            pane->BeginEdit (32);

            Assert::IsTrue (pane->IsEditing());
            pane->GetEditor()->SetText (L"C123");
            pane->EndEdit (true);

            Assert::AreEqual ((size_t) 1, host.actions.size());
            Assert::AreEqual (std::string ("RS0"), host.actions[0].command.text);
            Assert::AreEqual ((Word) 0xC123, (Word) host.actions[0].command.a1);
        }


        TEST_METHOD (ACanceledEditWritesNothing)
        {
            CassoTheme          theme;
            PaneHost            host;
            PaneWindow          window (theme, host);
            SoftRegistersPane * pane = nullptr;



            window.OnCreate();
            window.SetSnapshotForTest (MakeSnapshot (true));
            pane = window.GetSoftRegisters();
            pane->Apply (*MakeSnapshot (true));
            Fit (window);

            pane->BeginEdit (5);
            pane->GetEditor()->SetText (L"7F");

            DxuiKeyEvent  escape;

            escape.vk = VK_ESCAPE;

            Assert::IsTrue  (pane->RouteEditKey (escape, pane->GetEditor()));
            Assert::IsFalse (pane->IsEditing());
            Assert::AreEqual ((size_t) 0, host.actions.size());
        }


        TEST_METHOD (AnEditIsRefusedWhileTheMachineRuns)
        {
            CassoTheme          theme;
            PaneHost            host;
            PaneWindow          window (theme, host);
            SoftRegistersPane * pane = nullptr;



            window.OnCreate();
            pane = window.GetSoftRegisters();
            pane->Apply (*MakeSnapshot (true, false));
            Fit (window);

            pane->BeginEdit (5);

            Assert::IsFalse (pane->IsEditing());
            Assert::AreEqual ((size_t) 0, host.actions.size());
        }


        TEST_METHOD (TheRegistersPaneHasOnlyItsOwnRowsWhileCDebugInfoIsLoaded)
        {
            CassoTheme     theme;
            PaneHost       host;
            PaneWindow     window (theme, host);



            window.OnCreate();
            window.SetSnapshotForTest (MakeSnapshot (true));
            window.GetRegistersPane().Apply (*MakeSnapshot (true));

            Assert::AreEqual (9, window.GetRegistersPane().GetList()->GetRowCount());
        }


        TEST_METHOD (TheStackPaneHasOnlyTheHardwareStackAndItsTwoColumns)
        {
            CassoTheme                             theme;
            PaneHost                               host;
            PaneWindow                             window (theme, host);
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = MakeSnapshot (true);



            snapshot->stack = { { 0x01FF, 0x01 }, { 0x01FE, 0x02 }, { 0x01FD, 0x03 } };

            window.OnCreate();
            window.SetSnapshotForTest (snapshot);
            window.GetStackPane().Apply (*snapshot);

            Assert::AreEqual (3, window.GetStackPane().GetList()->GetRowCount(), L"no soft stack rows");
            Assert::AreEqual ((size_t) 2, window.GetStackPane().GetList()->GetColumnCount());
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  SoftStackPaneTests
    //
    //  The Soft stack pane in the debugger window.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (SoftStackPaneTests)
    {
    public:

        TEST_METHOD (ThePaneShowsWhenAnElfFileLoadsAndHidesWithoutIt)
        {
            CassoTheme     theme;
            PaneHost       host;
            PaneWindow     window (theme, host);
            bool           isShown = true;



            window.OnCreate();

            Assert::IsTrue  (window.GetSoftStack()->TryGetOpened (isShown));
            Assert::IsFalse (isShown);

            window.GetSoftStack()->Apply (*MakeSnapshot (true));
            window.GetSoftStack()->TryGetOpened (isShown);
            Assert::IsTrue (isShown);

            window.GetSoftStack()->Apply (*MakeSnapshot (false));
            window.GetSoftStack()->TryGetOpened (isShown);
            Assert::IsFalse (isShown);
        }


        TEST_METHOD (AClosedPaneStaysClosedUntilTheNextElfLoad)
        {
            CassoTheme                             theme;
            PaneHost                               host;
            PaneWindow                             window (theme, host);
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = MakeSnapshot (true);
            bool                                   isShown  = false;



            window.OnCreate();
            window.GetSoftStack()->Apply (*snapshot);

            Assert::IsFalse (window.GetSoftStack()->IsFixed());
            Assert::IsTrue  (window.GetSoftStack()->RequestClose());

            window.GetSoftStack()->Apply (*snapshot);
            window.GetSoftStack()->TryGetOpened (isShown);
            Assert::IsFalse (isShown);

            window.GetSoftStack()->Apply (*MakeSnapshot (true));
            window.GetSoftStack()->TryGetOpened (isShown);
            Assert::IsTrue (isShown);
        }


        TEST_METHOD (TheRowsAreARowPerRunOfBytesWithTheFunctionFirst)
        {
            CassoTheme     theme;
            PaneHost       host;
            PaneWindow     window (theme, host);



            window.OnCreate();
            window.GetSoftStack()->Apply (*MakeSnapshot (true));

            Assert::AreEqual ((int) 3, window.GetSoftStack()->GetList()->GetRowCount());
            Assert::AreEqual ((size_t) 3, window.GetSoftStack()->GetRowAddresses().size());
            Assert::AreEqual ((Word) 0xBF00, window.GetSoftStack()->GetRowAddresses()[0]);
            Assert::AreEqual ((Word) 0xBF08, window.GetSoftStack()->GetRowAddresses()[1]);
            Assert::AreEqual ((size_t) 4, window.GetSoftStack()->GetList()->GetColumnCount());
        }


        TEST_METHOD (ARowHasTheFunctionTheAddressTheBytesAndTheVariable)
        {
            CSoftStackLine                       line   = { "sumTo", false, 0x8FE0, "01 02", "n" };
            std::vector<DxuiListView::Cell>      cells  = SoftStackPane::GetRowCells (line);



            Assert::AreEqual ((size_t) 4, cells.size());
            Assert::AreEqual (std::wstring (L"sumTo"),    cells[0].text);
            Assert::AreEqual (std::wstring (L"$8FE0"),    cells[1].text);
            Assert::AreEqual (std::wstring (L"01 02"),    cells[2].text);
            Assert::AreEqual (std::wstring (L"n"),        cells[3].text);
            Assert::IsFalse  (cells[0].dim, L"the first row of a frame");
            Assert::IsFalse  (cells[3].dim);
        }


        TEST_METHOD (TheLastColumnIsHeadedLocalAndAnEmptyOneIsNoLocal)
        {
            Assert::AreEqual (std::wstring (L"Local"),      std::wstring (SoftStackPane::kpszLocalHeading));
            Assert::AreEqual (std::wstring (L"(no local)"), std::wstring (SoftStackPane::kpszNoLocal));
        }


        TEST_METHOD (ARepeatedFunctionAndBytesWithNoVariableAreDimmed)
        {
            CSoftStackLine                       line   = { "sumTo", true, 0x8FE8, "03 04", "" };
            std::vector<DxuiListView::Cell>      cells  = SoftStackPane::GetRowCells (line);



            Assert::AreEqual (std::wstring (L"sumTo"),         cells[0].text, L"the name repeats on every row");
            Assert::IsTrue   (cells[0].dim);
            Assert::AreEqual (std::wstring (L"(no local)"),  cells[3].text);
            Assert::IsTrue   (cells[3].dim);
        }


        TEST_METHOD (TheRowThatEndsACutFrameHasNoVariableText)
        {
            CSoftStackLine                       line   = { "sumTo", true, 0x91E0, "...", "" };
            std::vector<DxuiListView::Cell>      cells  = SoftStackPane::GetRowCells (line);



            Assert::AreEqual (std::wstring(), cells[3].text);
        }


        TEST_METHOD (TheLineAboveTheListHasRs0AndItsValue)
        {
            CassoTheme     theme;
            PaneHost       host;
            PaneWindow     window (theme, host);



            window.OnCreate();

            Assert::IsTrue (window.GetSoftStack()->GetPointerLabel()->GetText().empty(), L"nothing before C debug info loads");

            window.GetSoftStack()->Apply (*MakeSnapshot (true));

            Assert::AreEqual (std::wstring (L"RS0 (soft stack pointer): $BF00"), window.GetSoftStack()->GetPointerLabel()->GetText());
        }


        TEST_METHOD (ActivatingARowShowsItsAddressInMemory)
        {
            CassoTheme     theme;
            PaneHost       host;
            PaneWindow     window (theme, host);
            Word           before = 0;



            window.OnCreate();
            window.GetSoftStack()->Apply (*MakeSnapshot (true));

            before = window.GetMemoryGroup().GetActive()->GetModel().GetTopAddress();

            window.GetSoftStack()->ActivateRow (7);
            Assert::AreEqual (before, window.GetMemoryGroup().GetActive()->GetModel().GetTopAddress(), L"a row past the end has no address");

            window.GetSoftStack()->ActivateRow (1);
            Assert::AreEqual ((Word) 0xBF08, window.GetMemoryGroup().GetActive()->GetModel().GetTopAddress());
        }
    };
}
