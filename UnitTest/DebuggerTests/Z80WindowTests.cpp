#include "Pch.h"

#include "DebuggerTests/ClassicDebuggerLayout.h"

#include "CaptureTests/FakeHostDialogs.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/BreakpointColumns.h"
#include "Ui/Debugger/DebuggerCommands.h"
#include "Ui/Debugger/DebuggerKeySchemes.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Debugger/HeatMapSymbols.h"
#include "Ui/Debugger/DebuggerWindow.h"
#include "Ui/Debugger/HeatMapBarCommands.h"
#include "Ui/Debugger/Panes/BreakpointsPane.h"
#include "Ui/Debugger/Panes/CodeEditCommands.h"
#include "Ui/Debugger/Panes/DisassemblyViews.h"
#include "Ui/Debugger/Panes/HeatMapPane.h"
#include "Ui/Debugger/Panes/ToolPanes.h"
#include "Ui/Debugger/Panes/WatchesPane.h"
#include "TestHelpers.h"

#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Z80WindowTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  CpuWindowHost
    //
    //  A host with every action the window ran, and the last code address and open
    //  views it sent.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class CpuWindowHost : public IDebuggerWindowHost
    {
    public:
        void  RunDebuggerCommand      (const std::string & line)                 override { commands.push_back (line); }
        void  PauseDebugger           ()                                         override {}
        void  SetDebuggerCodeLines    (int, int)                                 override {}
        void  SetDebuggerCodeAddress  (std::optional<Word> address, int)         override { codeAddress = address; }
        void  SetDebuggerCodeTop      (Word, int)                                override {}
        void  SetDebuggerFollowView   (int)                                      override {}
        void  CloseDebuggerCodeView   (int)                                      override {}
        void  SetDebuggerMemoryWindow (int, std::optional<Word> address)         override { memoryAddress = address; }
        void  SetDebuggerTraceTop     (std::optional<uint64_t>)                  override {}
        void  GoToDebuggerMemory      (int window, const std::string & text)     override { goTos.push_back (text); goToWindow = window; }
        void  ScrollDebuggerCode      (int lines, int)                           override { scrolls.push_back (lines); }
        void  OnDebuggerWindowClosed  ()                                         override {}
        void  SetDebuggerKeyScheme    (const std::string &)                      override {}
        void  SetDebuggerLayout       (const std::string &)                      override {}
        void  SetDebuggerOpenViews    (const std::string & text)                 override { openViews = text; }
        void  SetDebuggerPlacement    (const RECT &)                             override {}

        void  RunDebuggerCommandInMode (const std::string &, CommandMode) override {}
        void  RunDebuggerAction       (const DebuggerAction & action)   override { commands.push_back (action.echo); actions.push_back (action); }

        bool  IsDebuggerSkipNoticeShown()          override { return isNoticeOn; }
        void  SetDebuggerSkipNoticeShown (bool on) override { isNoticeOn = on; }

        std::vector<int>  scrolls;
        bool              isNoticeOn = false;

        bool  TakeDebuggerUpdate (std::shared_ptr<const DebuggerViewSnapshot> &, std::vector<std::string> &) override { return false; }
        bool  TryGetDebuggerPlacement (RECT &)                                   override { return false; }

        IHostDialogs &  GetHostDialogs()         noexcept override { return m_dialogs; }
        std::string     GetDebuggerKeyScheme()            override { return {}; }
        std::string     GetDebuggerLayout()               override { return ClassicDebuggerLayout::MakeText(); }
        std::string     GetDebuggerOpenViews()            override { return {}; }

        SourceLookup  FindDebuggerSource         (const DebugSourceFile &, const std::wstring &, const std::string &)                     override { return {}; }
        SourceLookup  MatchDroppedDebuggerSource (const std::vector<DebugSourceFile> &, const std::wstring &, const std::string &, int &) override { return {}; }

        std::vector<std::string>     goTos;
        std::vector<std::string>     commands;
        std::vector<DebuggerAction>  actions;
        std::optional<Word>          codeAddress;
        std::optional<Word>          memoryAddress;
        int                          goToWindow = 0;
        std::string                  openViews;

    private:
        FakeHostDialogs  m_dialogs;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  CpuWindow
    //
    //  The debugger window with its controls built and no HWND.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class CpuWindow : public DebuggerWindow
    {
    public:
        CpuWindow (const CassoTheme & theme, IDebuggerWindowHost & host)
        {
            m_look.SetTheme (&theme);
            m_host  = &host;
        }

        using DebuggerWindow::OnCreate;
        using DebuggerWindow::Layout;
        using DebuggerWindow::TakeSnapshot;
        using DebuggerWindow::GetMenuBarItems;
        using DebuggerWindow::GetStatusBar;
        using DebuggerWindow::kStatusProcessor;
        using DebuggerWindow::UpdateStatusBar;
        using DebuggerWindow::MakeProcessorMenu;
        using DebuggerWindow::GetBreakpointsPane;
        using DebuggerWindow::GetWatchesPane;
        using DebuggerWindow::GetCodeGroup;
        using DebuggerWindow::GetHeatMapPane;
        using DebuggerWindow::ShowPane;
        using DebuggerWindow::OnMouse;
        using DebuggerWindow::SyncHeatMapRecording;
        using DebuggerWindow::GetCodeList;
        using DebuggerWindow::GetDockSite;
        using DebuggerWindow::GetPanePartsForTest;
        using DebuggerWindow::OnMappedCommand;
        using DebuggerWindow::SetWindowMenus;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  WindowRig
    //
    ////////////////////////////////////////////////////////////////////////////////

    struct WindowRig
    {
        CassoTheme     theme = CassoTheme::MakeSkeuomorphic();
        CpuWindowHost  host;
        CpuWindow      window;
        DxuiDpiScaler  scaler;



        WindowRig() :
            window (theme, host)
        {
            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
        }

        std::wstring GetTitle (const std::wstring & pane) { return window.GetDockSite()->GetTitle (pane); }

        const DxuiStatusBar::Field & GetProcessorField() const { return window.GetStatusBar()->GetField (CpuWindow::kStatusProcessor); }

        const DxuiCommand * GetMenuRow (const std::wstring & menu, const std::wstring & label)
        {
            for (const DxuiMenuBarItem & item : window.GetMenuBarItems())
            {
                for (const DxuiPopupMenuItem & row : item.submenu)
                {
                    if (item.label == menu && row.command != nullptr && row.command->label == label)
                    {
                        return row.command.get();
                    }
                }
            }

            return nullptr;
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Z80WindowTests
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Z80WindowTests)
    {
    public:

        using Bank   = HeatMapOptions::Bank;
        using Items  = std::vector<std::pair<std::wstring, std::function<void()>>>;
        using Column = BreakpointColumns::Column;



        //  Two Z80 lines at $0100, with a breakpoint at the same address for
        //  each processor.
        static std::shared_ptr<DebuggerViewSnapshot> MakeSnapshot (DebugProcessor processor, bool hasZ80 = true)
        {
            auto                                  snapshot = std::make_shared<DebuggerViewSnapshot>();
            DebuggerViewSnapshot::CodeLine        first;
            DebuggerViewSnapshot::CodeLine        second;
            DebuggerViewSnapshot::BreakpointLine  bp;



            first.address       = 0x0100;
            first.bytes         = "3E 5A";
            first.instruction   = "LD A,$5A";
            first.isCurrent     = true;
            second.address      = 0x0102;
            second.bytes        = "C9";
            second.instruction  = "RET";
            first.isZ80         = processor == DebugProcessor::Z80;
            second.isZ80        = first.isZ80;

            snapshot->pc            = 0x0100;
            snapshot->isPaused      = true;
            snapshot->hasZ80        = hasZ80;
            snapshot->processor     = processor;
            snapshot->nextProcessor = processor;
            snapshot->name6502      = "65C02";
            snapshot->codeOpen[0]   = true;
            snapshot->codeViews[0]  = { first, second };
            snapshot->code          = snapshot->codeViews[0];

            for (DebugProcessor each : { DebugProcessor::M6502, DebugProcessor::Z80 })
            {
                bp.id             = (int) snapshot->breakpoints.size() + 1;
                bp.address        = 0x0200;
                bp.info.id        = bp.id;
                bp.info.address   = bp.address;
                bp.info.processor = each;

                if (hasZ80 || each == DebugProcessor::M6502)
                {
                    snapshot->breakpoints.push_back (bp);
                }
            }

            return snapshot;
        }

        static std::wstring JoinLabels (const Items & items)
        {
            std::wstring  joined;



            for (const auto & [label, action] : items)
            {
                joined += label + L"|";
            }

            return joined;
        }

        static void Run (const Items & items, const std::wstring & label)
        {
            auto  found = std::ranges::find_if (items, [&label] (const auto & item) { return item.first == label; });



            Assert::IsTrue (found != items.end(), (label + L" is not in " + JoinLabels (items)).c_str());
            found->second();
        }

        static bool Has (const Items & items, const std::wstring & label)
        {
            return std::ranges::any_of (items, [&label] (const auto & item) { return item.first == label; });
        }



        TEST_METHOD (TheTitlesHaveTheProcessorOnlyWithAZ80)
        {
            WindowRig  rig;



            rig.window.TakeSnapshot (MakeSnapshot (DebugProcessor::M6502, false));
            Assert::AreEqual (std::wstring (L"Disassembly 1"), rig.GetTitle (DebuggerLayout::kCode));
            Assert::AreEqual (std::wstring (L"Registers"),   rig.GetTitle (DebuggerLayout::kRegisters));

            rig.window.TakeSnapshot (MakeSnapshot (DebugProcessor::Z80));
            Assert::AreEqual (std::wstring (L"Disassembly - Z80"), rig.GetTitle (DebuggerLayout::kCode));
            Assert::AreEqual (std::wstring (L"Registers - Z80"),   rig.GetTitle (DebuggerLayout::kRegisters));
            Assert::AreEqual (std::wstring (L"Stack - Z80"),       rig.GetTitle (DebuggerLayout::kStack));
            Assert::AreEqual (std::wstring (L"Call stack - Z80"),  rig.GetTitle (DebuggerLayout::kCallStack));
            Assert::AreEqual (std::wstring (L"Breakpoints"),       rig.GetTitle (DebuggerLayout::kBreakpoints), L"it lists both");
            Assert::AreEqual (std::wstring (L"Memory 1"),          rig.GetTitle (DebuggerLayout::GetMemoryPaneId (1)), L"the Apple's addresses");

            rig.window.TakeSnapshot (MakeSnapshot (DebugProcessor::M6502));
            Assert::AreEqual (std::wstring (L"Registers - 65C02"), rig.GetTitle (DebuggerLayout::kRegisters));

            rig.window.TakeSnapshot (MakeSnapshot (DebugProcessor::M6502, false));
            Assert::AreEqual (std::wstring (L"Registers"), rig.GetTitle (DebuggerLayout::kRegisters), L"the card was removed");
        }


        TEST_METHOD (TheStatusBarHasTheCurrentProcessorOnlyWithAZ80)
        {
            WindowRig  rig;



            rig.window.TakeSnapshot (MakeSnapshot (DebugProcessor::M6502, false));
            rig.window.UpdateStatusBar();
            Assert::AreEqual (std::wstring(), rig.GetProcessorField().text);
            Assert::AreEqual (0, rig.GetProcessorField().widthDip);

            rig.window.TakeSnapshot (MakeSnapshot (DebugProcessor::Z80));
            rig.window.UpdateStatusBar();
            Assert::AreEqual (std::wstring (L"Z80"), rig.GetProcessorField().text);
            Assert::IsTrue   (rig.GetProcessorField().widthDip > 0);

            rig.window.TakeSnapshot (MakeSnapshot (DebugProcessor::M6502));
            rig.window.UpdateStatusBar();
            Assert::AreEqual (std::wstring (L"65C02"), rig.GetProcessorField().text);

            rig.window.TakeSnapshot (MakeSnapshot (DebugProcessor::M6502, false));
            rig.window.UpdateStatusBar();
            Assert::AreEqual (0, rig.GetProcessorField().widthDip);
        }


        TEST_METHOD (TheStatusBarsMenuMakesAProcessorCurrent)
        {
            WindowRig                       rig;
            std::vector<DxuiPopupMenuItem>  menu;



            rig.window.TakeSnapshot (MakeSnapshot (DebugProcessor::Z80, false));
            Assert::IsTrue (rig.window.MakeProcessorMenu().empty());

            rig.window.TakeSnapshot (MakeSnapshot (DebugProcessor::Z80));
            menu = rig.window.MakeProcessorMenu();
            Assert::AreEqual ((size_t) 2, menu.size());
            Assert::AreEqual (std::wstring (L"65C02"), menu[0].command->label);
            Assert::AreEqual (std::wstring (L"Z80"),   menu[1].command->label);
            Assert::IsFalse  (menu[0].command->IsChecked());
            Assert::IsTrue   (menu[1].command->IsChecked());

            menu[0].command->dispatch();
            Assert::AreEqual (std::string ("CPU 6502"), rig.host.commands.back());
            menu[1].command->dispatch();
            Assert::AreEqual (std::string ("CPU Z80"),  rig.host.commands.back());
        }


        TEST_METHOD (TheProcessorOnTheStatusBarHasATip)
        {
            WindowRig  rig;
            DxuiTip    tip;
            RECT       rect     = {};
            auto       snapshot = MakeSnapshot (DebugProcessor::Z80);



            rig.window.TakeSnapshot (snapshot);
            rig.window.UpdateStatusBar();
            rect = rig.window.GetStatusBar()->GetFieldRect (CpuWindow::kStatusProcessor);
            Assert::IsTrue   (rect.right > rect.left);
            Assert::IsTrue   (rig.window.GetStatusBar()->TryGetTip (POINT { (rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2 }, tip));
            Assert::AreEqual (DebuggerStatusText::GetProcessorTip (*snapshot), tip.text);
        }


        TEST_METHOD (TheMenuRowAndTheKeyMakeTheOtherProcessorCurrent)
        {
            WindowRig            rig;
            const DxuiCommand  * row = nullptr;



            rig.window.TakeSnapshot (MakeSnapshot (DebugProcessor::M6502, false));
            rig.window.SetWindowMenus();
            Assert::IsNull (rig.GetMenuRow (L"&Debug", L"Switch to Z80"));
            (void) rig.window.OnMappedCommand ((int) DebuggerKeySchemes::Action::SwitchProcessor);
            Assert::IsTrue (rig.host.commands.empty(), L"the key does nothing with no Z80");

            rig.window.TakeSnapshot (MakeSnapshot (DebugProcessor::M6502));
            rig.window.SetWindowMenus();
            row = rig.GetMenuRow (L"&Debug", L"Switch to Z80");
            Assert::IsNotNull (row);
            Assert::IsTrue    (row->IsEnabled());
            Assert::AreEqual  (std::wstring (L"Ctrl+Alt+Z"), row->accelerator);
            row->dispatch();
            Assert::AreEqual  (std::string ("CPU Z80"), rig.host.commands.back());

            rig.window.TakeSnapshot (MakeSnapshot (DebugProcessor::Z80));
            rig.window.SetWindowMenus();
            Assert::IsNotNull (rig.GetMenuRow (L"&Debug", L"Switch to 65C02"));
            Assert::IsTrue    (rig.window.OnMappedCommand ((int) DebuggerKeySchemes::Action::SwitchProcessor));
            Assert::AreEqual  (std::string ("CPU 6502"), rig.host.commands.back());
        }


        TEST_METHOD (TheKeyIsInEveryScheme)
        {
            for (DebuggerKeyScheme scheme : { DebuggerKeyScheme::VisualStudio, DebuggerKeyScheme::AppleWin, DebuggerKeyScheme::GSSquared })
            {
                Assert::AreEqual (std::wstring (L"Ctrl+Alt+Z"), DebuggerKeySchemes::GetMap (scheme).GetChordText ((int) DebuggerKeySchemes::Action::SwitchProcessor));
            }
        }


        TEST_METHOD (TheTipHasTheProcessorThatRunsNextWhereItIsTheOther)
        {
            auto                snapshot = MakeSnapshot (DebugProcessor::M6502);
            const std::wstring  choose   = L"Choose the processor to debug";



            Assert::AreEqual (choose, DebuggerStatusText::GetProcessorTip (*snapshot));
            snapshot->nextProcessor = DebugProcessor::Z80;
            Assert::AreEqual (choose + L"\nThe Z80 runs next", DebuggerStatusText::GetProcessorTip (*snapshot));
            snapshot->isPaused = false;
            Assert::AreEqual (choose, DebuggerStatusText::GetProcessorTip (*snapshot), L"nothing is next while the machine runs");
        }


        TEST_METHOD (TheBreakpointsPaneHasACpuColumnOnlyWithAZ80)
        {
            WindowRig       rig;
            DxuiListView  * list = rig.window.GetBreakpointsPane().GetList();
            auto            find = [&] (const std::wstring & text)
            {
                for (int row = 0; row < list->GetRowCount(); row++)
                {
                    for (const DxuiListView::Cell & cell : list->GetCellsOfRow (row))
                    {
                        if (cell.text == text)
                        {
                            return true;
                        }
                    }
                }

                return false;
            };



            rig.window.TakeSnapshot (MakeSnapshot (DebugProcessor::M6502, false));
            Assert::IsFalse (list->IsColumnVisible ((size_t) Column::Cpu));

            rig.window.TakeSnapshot (MakeSnapshot (DebugProcessor::M6502));
            Assert::IsTrue (list->IsColumnVisible ((size_t) Column::Cpu));
            Assert::IsTrue (find (L"65C02"));
            Assert::IsTrue (find (L"Z80"));
            Assert::IsTrue (find (L"Z80:$0200"), L"the Z80's address has the prefix");
            Assert::IsTrue (find (L"$0200"));
        }


        //  In a list saved before the column was added, the column is visible.
        TEST_METHOD (TheCpuColumnIsShownFromAnOlderChoice)
        {
            BreakpointColumns::Shown  shown = BreakpointColumns::GetDefaultShown();
            std::string               text;



            Assert::IsTrue (shown[(size_t) Column::Cpu]);
            Assert::IsTrue (BreakpointColumns::ParseShown ("follow=1 bpcols4=3")[(size_t) Column::Cpu]);

            shown[(size_t) Column::Cpu] = false;
            text                        = BreakpointColumns::FormatShown (shown);
            Assert::IsFalse (BreakpointColumns::ParseShown (text)[(size_t) Column::Cpu], L"a choice made since is kept");
        }


        TEST_METHOD (GoToDisassemblyMakesTheBreakpointsProcessorCurrent)
        {
            WindowRig  rig;
            Items      items;



            rig.window.TakeSnapshot (MakeSnapshot (DebugProcessor::M6502));
            Assert::IsTrue (rig.window.GetBreakpointsPane().AddMenuItems (rig.window.GetBreakpointsPane().GetList(), 0, items));
            Run (items, L"Go to disassembly");
            Assert::IsTrue   (rig.host.commands.empty(), L"it is current already");
            Assert::AreEqual ((Word) 0x0200, rig.host.codeAddress.value_or (0));

            items.clear();
            rig.host.codeAddress.reset();
            Assert::IsTrue (rig.window.GetBreakpointsPane().AddMenuItems (rig.window.GetBreakpointsPane().GetList(), 1, items));
            Run (items, L"Go to disassembly");
            Assert::IsFalse  (rig.host.commands.empty(), L"the Z80 is not current");
            Assert::AreEqual (std::string ("CPU Z80"), rig.host.commands.back());
            Assert::AreEqual ((Word) 0x0200, rig.host.codeAddress.value_or (0));
        }


        TEST_METHOD (AZ80LinesMenuHasOnlyWhatWorksOnZ80Code)
        {
            WindowRig              rig;
            Items                  items;
            DisassemblyViewPane  * view = nullptr;



            rig.window.TakeSnapshot (MakeSnapshot (DebugProcessor::Z80));
            view = &rig.window.GetCodeGroup().GetView (0);
            Assert::IsTrue  (view->AddMenuItems (view->GetList(), 0, items));
            Assert::IsFalse (Has (items, L"Edit instruction..."));
            Assert::IsFalse (Has (items, L"Start stopwatch here"));
            Assert::IsTrue  (Has (items, L"Add symbol here..."));

            Run (items, L"Set breakpoint");
            Assert::IsTrue   (rig.host.actions.back().processor == DebugProcessor::Z80);
            Assert::AreEqual (std::string ("BP 0100"), rig.host.commands.back());

            Run (items, L"Add bookmark");
            Assert::IsTrue   (rig.host.actions.back().processor == DebugProcessor::Z80);
            Assert::AreEqual (std::string ("BMA 0100"), rig.host.commands.back());

            Run (items, L"Replace with NOPs");
            Assert::IsTrue   (rig.host.actions.back().processor == DebugProcessor::Z80);
            Assert::AreEqual (std::string ("MEB 0100 00 00"), rig.host.commands.back(), L"a Z80 NOP is 00");
            Assert::IsTrue   (rig.host.actions.back().required == std::vector<Byte> ({ 0x3E, 0x5A }));

            items.clear();
            (void) view->AddMenuItems (view->GetList(), 0, items);
            Assert::IsTrue (std::ranges::any_of (items, [] (const auto & item) { return item.first.starts_with (L"Undo ") && item.first.find (L"Z80:$0100") != std::wstring::npos; }));
        }


        //  A bookmark is for one processor's address, and the keys go among
        //  those of the current one.
        TEST_METHOD (ABookmarkIsForOneProcessor)
        {
            WindowRig                        rig;
            auto                             snapshot = MakeSnapshot (DebugProcessor::Z80);
            DebuggerViewSnapshot::WatchLine  bookmark;
            Items                            items;
            DisassemblyViewPane            * view     = nullptr;



            bookmark.id         = 0;
            bookmark.address    = 0x0100;
            snapshot->bookmarks = { bookmark };
            rig.window.TakeSnapshot (snapshot);
            view = &rig.window.GetCodeGroup().GetView (0);
            (void) view->AddMenuItems (view->GetList(), 0, items);
            Assert::IsTrue   (Has (items, L"Add bookmark"), L"the bookmark at $0100 is the 6502's");

            (void) rig.window.OnMappedCommand ((int) DebuggerKeySchemes::Action::ToggleBookmark);
            Assert::AreEqual (std::string ("BMA 0100"), rig.host.commands.back());
            Assert::IsTrue   (rig.host.actions.back().processor == DebugProcessor::Z80);

            snapshot            = std::make_shared<DebuggerViewSnapshot> (*snapshot);
            bookmark.id         = 1;
            bookmark.processor  = DebugProcessor::Z80;
            snapshot->bookmarks.push_back (bookmark);
            rig.window.TakeSnapshot (snapshot);
            (void) rig.window.OnMappedCommand ((int) DebuggerKeySchemes::Action::ToggleBookmark);
            Assert::AreEqual (std::string ("BMC 1"), rig.host.commands.back());

            Assert::AreEqual ((Word) 0x0100, BookmarksPane::GetNext (snapshot->bookmarks, 0x0000, false, DebugProcessor::Z80).value_or (0));
            Assert::IsFalse  (BookmarksPane::GetNext ({ snapshot->bookmarks[0] }, 0x0000, false, DebugProcessor::Z80).has_value());
        }


        TEST_METHOD (TheSymbolsPaneHasACpuColumnOnlyWithAZ80)
        {
            constexpr int  kCpuColumn = 3;
            WindowRig      rig;
            auto           snapshot   = MakeSnapshot (DebugProcessor::M6502, false);
            auto           ours       = std::make_shared<DebuggerViewSnapshot::SymbolsState>();
            auto           z80        = std::make_shared<DebuggerViewSnapshot::SymbolsState>();
            SymbolsPane           pane (rig.window.GetPanePartsForTest(), SymbolsPane::Kind::User);
            Items                 items;



            ours->tables          = { { "user", 1, true, SymbolTableId::User } };
            ours->symbols         = { { "LOOP", 0x0300, SymbolTableId::User } };
            z80->tables           = { { "user", 1, true, SymbolTableId::User, { "prog.sym" }, DebugProcessor::Z80 } };
            z80->symbols          = { { "NEXT", 0x0106, SymbolTableId::User } };
            snapshot->symbols     = ours;
            snapshot->symbolFiles = { { SymbolTableId::User, L"C:\\Work\\prog.sym", ProjectLevel::Disk, DebugProcessor::Z80 } };
            pane.CreateControls();
            pane.Configure();
            rig.window.TakeSnapshot (snapshot);
            pane.Apply (*snapshot);
            Assert::IsFalse (pane.GetList()->IsColumnVisible (kCpuColumn));
            Assert::AreEqual (1, pane.GetList()->GetRowCount());

            snapshot             = std::make_shared<DebuggerViewSnapshot> (*snapshot);
            snapshot->hasZ80     = true;
            snapshot->symbolsZ80 = z80;
            rig.window.TakeSnapshot (snapshot);
            pane.Apply (*snapshot);
            Assert::IsTrue  (pane.GetList()->IsColumnVisible (kCpuColumn));
            Assert::AreEqual (2, pane.GetList()->GetRowCount());
            Assert::AreEqual (std::wstring (L"Z80"), pane.GetList()->GetCellsOfRow (1)[kCpuColumn].text);

            Assert::IsTrue   (pane.AddMenuItems (pane.GetList(), 1, items));
            Run (items, L"Remove");
            Assert::AreEqual (std::string ("SYMUSER ! NEXT"), rig.host.commands.back());
            Assert::IsTrue   (rig.host.actions.back().processor == DebugProcessor::Z80);

            Run (items, L"Unload prog.sym");
            Assert::AreEqual (std::string ("SYMUSER CLEAR"), rig.host.commands.back());
            Assert::IsTrue   (rig.host.actions.back().processor == DebugProcessor::Z80);

            items.clear();
            (void) pane.AddMenuItems (pane.GetList(), 0, items);
            Run (items, L"Clear table");
            Assert::IsTrue   (rig.host.actions.back().processor == DebugProcessor::M6502);
        }


        TEST_METHOD (ABookmarkHasItsProcessorsSymbol)
        {
            DebuggerViewSnapshot             snapshot;
            DebuggerViewSnapshot::WatchLine  bookmark;
            auto                             ours = std::make_shared<DebuggerViewSnapshot::SymbolsState>();
            auto                             z80  = std::make_shared<DebuggerViewSnapshot::SymbolsState>();



            ours->symbols       = { { "MINE",  0x0100, SymbolTableId::User } };
            z80->symbols        = { { "START", 0x0100, SymbolTableId::User } };
            snapshot.symbols    = ours;
            snapshot.symbolsZ80 = z80;
            bookmark.address    = 0x0100;
            Assert::AreEqual (std::string ("MINE"),  BookmarksPane::GetSymbolName (&snapshot, bookmark));

            bookmark.processor  = DebugProcessor::Z80;
            Assert::AreEqual (std::string ("START"), BookmarksPane::GetSymbolName (&snapshot, bookmark));
        }


        TEST_METHOD (AZ80WatchHasThePrefix)
        {
            WindowRig                           rig;
            auto                                snapshot = MakeSnapshot (DebugProcessor::M6502);
            DebuggerViewSnapshot::MemoryWindow  memory;
            DebuggerViewSnapshot::WatchLine     watch;
            Items                               items;
            DxuiListView                      * list     = rig.window.GetWatchesPane().GetList();



            watch.address     = 0x2004;
            watch.memory      = 0x3004;
            watch.value       = "BEEF";
            watch.processor   = DebugProcessor::Z80;
            snapshot->watches = { watch };
            watch.id          = 1;
            watch.expression  = "HL";
            watch.isRegister  = true;
            watch.memory.reset();
            snapshot->watches.push_back (watch);
            memory.id = 1;
            snapshot->memoryWindows.push_back (memory);
            rig.window.TakeSnapshot (snapshot);

            Assert::AreEqual (std::wstring (L"Z80:$2004"), list->GetCellsOfRow (0)[2].text);
            Assert::AreEqual (std::wstring (L"Z80:HL"),    list->GetCellsOfRow (1)[2].text);

            (void) rig.window.GetWatchesPane().AddMenuItems (list, 0, items);
            Assert::IsTrue  (std::ranges::any_of (items, [] (const auto & item) { return item.first.find (L"$3004") != std::wstring::npos; }), L"the Apple's address of the byte");
            Assert::IsFalse (std::ranges::any_of (items, [] (const auto & item) { return item.first.find (L"$2004") != std::wstring::npos; }));
        }



        //  An instruction goes to the Z80's disassembly. Data goes to the memory
        //  pane at the address the 6502 has it at, or, for a Premium SoftCard
        //  IIe, whose memory that pane doesn't have, to the disassembly.
        TEST_METHOD (AClickInTheZ80BankIsForTheZ80)
        {
            for (bool isPremium : { false, true })
            {
                WindowRig                              rig;
                std::shared_ptr<DebuggerViewSnapshot>  snapshot = MakeSnapshot (DebugProcessor::M6502);
                std::shared_ptr<HeatMapSymbols>        symbols  = std::make_shared<HeatMapSymbols>();
                HeatMapView                          * view     = nullptr;



                symbols->Add ("BDOS", 0x0005);
                rig.window.ShowPane (DebuggerLayout::kHeatMap);
                rig.window.Layout (RECT { 0, 0, 1400, 900 }, rig.scaler);

                for (DebuggerViewSnapshot::BreakpointLine & line : snapshot->breakpoints)
                {
                    line.info.address = (Word) (line.info.processor == DebugProcessor::Z80 ? 0x0200 : 0x0300);
                }

                snapshot->heatMap.bank         = Bank::Z80;
                snapshot->heatMap.banks        = { Bank::Cpu, Bank::Z80 };
                snapshot->heatMap.isPremiumZ80 = isPremium;
                snapshot->heatMap.execute.assign      (0x10000, 0);
                snapshot->heatMap.read.assign         (0x10000, 0);
                snapshot->heatMap.write.assign        (0x10000, 0);
                snapshot->heatMap.opcodes.assign      (0x10000, 0);
                snapshot->heatMap.instructions.assign (0x10000, 0);
                snapshot->heatMap.instructions[0x0100] = 1;
                snapshot->heatMapSymbolsZ80            = symbols;

                rig.window.TakeSnapshot (snapshot);
                view = rig.window.GetHeatMapPane().GetView();

                Assert::IsTrue   (view->GetTipText (0x0005).find (L"\nSymbol BDOS") != std::wstring::npos);
                Assert::AreEqual ((size_t) 1, view->GetOutlineColors (0x0200).size(), L"the Z80's breakpoint");
                Assert::IsTrue   (view->GetOutlineColors (0x0300).empty(), L"the 6502's breakpoint");
                Assert::IsTrue   (rig.window.GetHeatMapPane().IsBarEnabled (HeatMapBarCommands::kBank), L"the CPU's addresses and the Z80's are a choice");

                rig.window.GetHeatMapPane().GoToByte (0x0100);
                Assert::AreEqual (0x0100, (int) rig.host.codeAddress.value_or (0));
                Assert::IsFalse  (rig.host.memoryAddress.has_value());

                rig.host.codeAddress.reset();
                rig.window.GetHeatMapPane().GoToByte (0x2000);
                Assert::AreEqual (isPremium ? 0x2000 : 0, (int) rig.host.codeAddress.value_or (0));
                Assert::AreEqual (isPremium ? 0 : 0x3000, (int) rig.host.memoryAddress.value_or (0));
            }
        }
    };
}
