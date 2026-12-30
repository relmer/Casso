#include "Pch.h"

#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/BreakpointDialog.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerWindow.h"
#include "Ui/Debugger/IDebuggerWindowHost.h"
#include "Ui/Debugger/Panes/BreakpointsPane.h"
#include "Ui/Debugger/Panes/ToolPanes.h"
#include "Ui/Debugger/Panes/WatchesPane.h"
#include "Ui/Debugger/ProjectLevelText.h"

#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace ProjectLevelUiTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  LevelHost
    //
    //  A host that adds the echo of every action the window runs to echoes.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class LevelHost : public NullDebuggerWindowHost
    {
    public:
        void  RunDebuggerAction     (const DebuggerAction & action) override
        {
            echoes.push_back (action.echo);

            //  A breakpoints pane's step has its commands inside it.
            for (const DebuggerAction & each : action.breakpointStep.has_value() ? action.breakpointStep->actions : std::vector<DebuggerAction>())
            {
                echoes.push_back (each.echo);
            }
        }

        bool  DoesDebuggerFileExist (const std::wstring & path)     override { return path == L"C:\\Projects\\machine.cassoproj"; }

        std::vector<std::string>  echoes;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  LevelWindow
    //
    //  The debugger window with its controls built and no HWND.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class LevelWindow : public DebuggerWindow
    {
    public:
        LevelWindow (const CassoTheme & theme, IDebuggerWindowHost & host)
        {
            m_look.SetTheme (&theme);
            m_host  = &host;
        }

        using DebuggerWindow::GetMenuBarItems;
        using DebuggerWindow::GetStatusBar;
        using DebuggerWindow::GetPanePartsForTest;
        using DebuggerWindow::TakeSnapshot;
        using DebuggerWindow::kStatusCursor;
        using DebuggerWindow::kStatusProject;
        using DebuggerWindow::kStatusReplay;

        void  Build()
        {
            DxuiDpiScaler  scaler;



            scaler.SetDpi (96);
            OnCreate();
            Layout (RECT { 0, 0, 1400, 900 }, scaler);
        }

        template <typename Pane>
        Pane &  GetPane (const wchar_t * id)
        {
            Pane  * pane = dynamic_cast<Pane *> (FindPaneForTest (id));



            Assert::IsNotNull (pane, id);
            return *pane;
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ProjectLevelUiTests
    //
    //  The debug project's levels in the debugger window: the Keep for columns,
    //  the Keep for menus, the breakpoint dialog's list, the status bar's item
    //  and the levels' menu.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (ProjectLevelUiTests)
    {
    public:

        static ProjectData MakeProjects()
        {
            ProjectData  projects;



            projects.levels   = { { ProjectLevel::Machine, "machine", "a2e", "Apple //e", "C:\\Projects\\machine.cassoproj", true, 0 },
                                  { ProjectLevel::Disk,    "disk",    "d",   "demo.dsk",  "C:\\Projects\\demo.cassoproj",    true, 3 },
                                  { ProjectLevel::Program, "program", "p",   "HELLO",     "C:\\Projects\\hello.cassoproj",   true, 1 } };
            projects.newItems = ProjectLevel::Program;
            return projects;
        }


        static std::shared_ptr<DebuggerViewSnapshot> MakeSnapshot()
        {
            auto  snapshot = std::make_shared<DebuggerViewSnapshot>();



            snapshot->projects = std::make_shared<ProjectData> (MakeProjects());
            return snapshot;
        }


        static DebuggerViewSnapshot::WatchLine MakeLine (int id, ProjectLevel level)
        {
            DebuggerViewSnapshot::WatchLine  line;



            line.id         = id;
            line.address    = (Word) (0x0300 + id);
            line.expression = "X";
            line.isRegister = true;
            line.value      = "00";
            line.level      = level;
            return line;
        }


        //  Runs a Keep for row of a pane's menu, checked or not, and returns
        //  whether the row was checked; fails with no such row.
        static bool RunKeepFor (IDebuggerPane & pane, DxuiListView * list, int row, const std::wstring & level)
        {
            PaneMenuItems  items;
            std::wstring   plain   = PaneMenu::MakeInSubmenu (L"Keep for", level);
            std::wstring   checked = PaneMenu::MakeInSubmenu (L"Keep for", PaneMenu::MakeChecked (level));



            (void) pane.AddMenuItems (list, row, items);

            for (const auto & [label, run] : items)
            {
                if (label == plain || label == checked)
                {
                    run();
                    return label == checked;
                }
            }

            Assert::Fail ((L"no Keep for row " + level).c_str());
        }


        static bool HasKeepFor (IDebuggerPane & pane, DxuiListView * list, int row)
        {
            PaneMenuItems  items;



            (void) pane.AddMenuItems (list, row, items);
            return std::ranges::any_of (items, [] (const auto & item) { return item.first.starts_with (L"Keep for"); });
        }


        static const DxuiPopupMenuItem & GetRow (const std::vector<DxuiPopupMenuItem> & rows, const std::wstring & label)
        {
            for (const DxuiPopupMenuItem & row : rows)
            {
                if (row.command != nullptr && row.command->label == label)
                {
                    return row;
                }
            }

            Assert::Fail ((L"no row " + label).c_str());
        }


        TEST_METHOD (TheTextListsTheLevels)
        {
            ProjectData  projects = MakeProjects();



            Assert::AreEqual (std::wstring (L"Apple //e \u203A demo.dsk \u203A HELLO"), ProjectLevelText::GetChain (projects));
            Assert::AreEqual (std::wstring(), ProjectLevelText::GetChain (ProjectData()));
            Assert::AreEqual (std::wstring (L"Machine: Apple //e (no items)"), ProjectLevelText::GetMenuLabel (projects.levels[0]));
            Assert::AreEqual (std::wstring (L"Disk: demo.dsk (3 items)"),      ProjectLevelText::GetMenuLabel (projects.levels[1]));
            Assert::AreEqual (std::wstring (L"Program: HELLO (1 item)"),       ProjectLevelText::GetMenuLabel (projects.levels[2]));
            Assert::AreEqual (std::wstring (L"Delete the 3 items kept for \"demo.dsk\"? You can't undo this."), ProjectLevelText::GetClearQuestion (projects.levels[1]));
            Assert::AreEqual (std::wstring (L"Delete the item kept for \"HELLO\"? You can't undo this."),       ProjectLevelText::GetClearQuestion (projects.levels[2]));
            Assert::IsTrue   (ProjectLevelText::GetTip (projects).find (L"New items are kept for this program") != std::wstring::npos);
        }


        //  Every selected bookmark moves, and the level they are at is checked.
        TEST_METHOD (BookmarksShowTheirLevelAndMoveTogether)
        {
            CassoTheme   theme    = CassoTheme::MakeSkeuomorphic();
            LevelHost    host;
            LevelWindow  window   (theme, host);
            auto         snapshot = MakeSnapshot();



            snapshot->bookmarks = { MakeLine (1, ProjectLevel::Disk), MakeLine (2, ProjectLevel::Machine) };
            window.Build();
            window.TakeSnapshot (snapshot);

            BookmarksPane  & pane = window.GetPane<BookmarksPane> (DebuggerLayout::kBookmarks);

            Assert::AreEqual (std::wstring (L"Disk"),    pane.GetList()->GetCellsOfRow (0)[3].text);
            Assert::AreEqual (std::wstring (L"Machine"), pane.GetList()->GetCellsOfRow (1)[3].text);
            Assert::IsTrue   (RunKeepFor (pane, pane.GetList(), 0, L"This disk"), L"the bookmark's level is checked");

            pane.GetList()->SetSelectedRows ({ 0, 1 }, 0);
            host.echoes.clear();

            Assert::IsFalse  (RunKeepFor (pane, pane.GetList(), 0, L"This program"));
            Assert::AreEqual (std::string ("PROJECT KEEP program BM 1 2"), host.echoes.at (0));
            Assert::AreEqual (2, BookmarksPane::GetSorted (snapshot->bookmarks, nullptr, 3, false)[0].id, L"the machine's first");
        }


        TEST_METHOD (OneLevelHasNoKeepFor)
        {
            CassoTheme   theme    = CassoTheme::MakeSkeuomorphic();
            LevelHost    host;
            LevelWindow  window   (theme, host);
            auto         snapshot = MakeSnapshot();
            auto         projects = std::make_shared<ProjectData> (MakeProjects());



            projects->levels.resize (1);
            snapshot->projects  = projects;
            snapshot->bookmarks = { MakeLine (1, ProjectLevel::Machine) };
            window.Build();
            window.TakeSnapshot (snapshot);

            BookmarksPane  & pane = window.GetPane<BookmarksPane> (DebuggerLayout::kBookmarks);

            Assert::IsFalse (HasKeepFor (pane, pane.GetList(), 0));
        }


        TEST_METHOD (StepFiltersAndDataRangesMoveByAddress)
        {
            CassoTheme   theme    = CassoTheme::MakeSkeuomorphic();
            LevelHost    host;
            LevelWindow  window   (theme, host);
            auto         snapshot = MakeSnapshot();



            snapshot->stepFilters = { { "", 0xF800, 0xF8FF }, { "LOOP", 0x0300, 0x0300 } };
            snapshot->dataBlocks  = { { "table", 0x0900, 0x090F, DataBlockKind::Words } };
            snapshot->stepFilters[0].level = ProjectLevel::Disk;
            snapshot->dataBlocks[0].level  = ProjectLevel::Program;
            window.Build();
            window.TakeSnapshot (snapshot);

            StepFiltersPane  & filters = window.GetPane<StepFiltersPane> (DebuggerLayout::kStepFilters);
            DataBlocksPane   & blocks  = window.GetPane<DataBlocksPane>  (DebuggerLayout::kDataBlocks);

            Assert::AreEqual (std::wstring (L"Disk"),    filters.GetList()->GetCellsOfRow (0)[2].text);
            Assert::AreEqual (std::wstring (L"Program"), blocks.GetList()->GetCellsOfRow  (0)[3].text);

            (void) RunKeepFor (filters, filters.GetList(), 0, L"This machine");
            (void) RunKeepFor (blocks,  blocks.GetList(),  0, L"This disk");

            Assert::AreEqual (std::string ("PROJECT KEEP machine SKIP F800.F8FF"), host.echoes.at (0));
            Assert::AreEqual (std::string ("PROJECT KEEP disk DATA 0900"),         host.echoes.at (1));
            Assert::AreEqual ((Word) 0x0300, StepFiltersPane::GetSorted (snapshot->stepFilters, 2, false)[0].first, L"the machine's first");
            Assert::AreEqual ((Word) 0xF800, StepFiltersPane::GetSorted (snapshot->stepFilters, 1, true)[0].first,  L"by address, reversed");
        }


        TEST_METHOD (ASymbolFilesHeadingShowsItsLevelAndMoves)
        {
            CassoTheme   theme    = CassoTheme::MakeSkeuomorphic();
            LevelHost    host;
            LevelWindow  window   (theme, host);
            auto         snapshot = MakeSnapshot();
            auto         symbols  = std::make_shared<DebuggerViewSnapshot::SymbolsState>();



            symbols->tables      = { { "user", 1, true, SymbolTableId::User } };
            symbols->symbols     = { { "LOOP", 0x0300, SymbolTableId::User } };
            symbols->tables[0].origins = { "demo.dbg" };
            snapshot->symbols          = symbols;
            snapshot->symbolFiles      = { { SymbolTableId::User, L"C:\\Work\\demo.dbg", ProjectLevel::Disk } };
            window.Build();
            window.TakeSnapshot (snapshot);

            std::vector<DxuiListView::Group>  groups = SymbolsPane::GetGroups (*symbols, SymbolsPane::GetContents (*symbols, SymbolsPane::Kind::User).tables, snapshot->symbolFiles);
            SymbolsPane                       pane   (window.GetPanePartsForTest(), SymbolsPane::Kind::User);

            pane.CreateControls();
            pane.Configure();
            pane.Apply (*snapshot);
            pane.GetList()->SelectGroup (0);

            Assert::AreEqual (std::wstring (L"demo.dbg (1), kept for this disk"), groups.at (0).label);
            Assert::IsTrue   (groups[0].tip.starts_with (L"C:\\Work\\demo.dbg"), L"the file's path");
            Assert::IsTrue   (RunKeepFor (pane, pane.GetList(), -1, L"This disk"));

            host.echoes.clear();
            (void) RunKeepFor (pane, pane.GetList(), -1, L"This program");
            Assert::AreEqual (std::string ("PROJECT KEEP program SYM USER"), host.echoes.at (0));
        }


        //  The undo returns each one to the level it had.
        TEST_METHOD (WatchesAndPointersMoveInOneUndoableStep)
        {
            constexpr size_t  kKeepFor = 5;   // the gripper's column is 0
            CassoTheme        theme    = CassoTheme::MakeSkeuomorphic();
            LevelHost         host;
            LevelWindow       window   (theme, host);
            auto              snapshot = MakeSnapshot();



            snapshot->watches          = { MakeLine (1, ProjectLevel::Disk), MakeLine (2, ProjectLevel::Machine) };
            snapshot->zeroPagePointers = { MakeLine (5, ProjectLevel::Disk) };
            window.Build();
            window.TakeSnapshot (snapshot);

            WatchesPane       & pane = window.GetPane<WatchesPane> (DebuggerLayout::kWatches);
            DxuiEditableGrid  * grid = static_cast<DxuiEditableGrid *> (pane.GetList());
            std::vector<int>    rows;

            for (int row = 0; row < grid->GetDataRowCount(); row++)
            {
                const std::vector<DxuiListView::Cell>  & cells = grid->GetCellsOfRow (row);

                if (cells.size() > kKeepFor && (cells[kKeepFor].text == L"Disk" || cells[kKeepFor].text == L"Machine"))
                {
                    rows.push_back (row);
                }
            }

            Assert::AreEqual ((size_t) 3, rows.size(), L"the Keep for column has each one's level");

            pane.GetList()->SetSelectedRows (rows, rows[0]);
            (void) RunKeepFor (pane, pane.GetList(), rows[0], L"This program");

            std::vector<std::string>  moves = { "PROJECT KEEP program W 2", "PROJECT KEEP program W 1", "PROJECT KEEP program ZP 5" };
            std::vector<std::string>  backs = { "PROJECT KEEP machine W 2", "PROJECT KEEP disk W 1",    "PROJECT KEEP disk ZP 5" };

            Assert::IsTrue (host.echoes == moves);
            Assert::IsTrue (pane.CanUndo (false));

            host.echoes.clear();
            pane.Undo (false);
            Assert::IsTrue (host.echoes == backs, L"each to the level it had");

            host.echoes.clear();
            pane.Undo (true);
            Assert::IsTrue (host.echoes == moves, L"and moved again");
        }


        TEST_METHOD (ABreakpointShowsItsLevelAndMoves)
        {
            CassoTheme                            theme    = CassoTheme::MakeSkeuomorphic();
            LevelHost                             host;
            LevelWindow                           window   (theme, host);
            auto                                  snapshot = MakeSnapshot();
            DebuggerViewSnapshot::BreakpointLine  line;



            line.id               = 4;
            line.info.address     = 0x0300;
            line.info.level       = ProjectLevel::Disk;
            snapshot->breakpoints = { line };
            window.Build();
            window.TakeSnapshot (snapshot);

            BreakpointsPane                      & pane  = window.GetPane<BreakpointsPane> (DebuggerLayout::kBreakpoints);
            std::vector<DxuiListView::Cell>        cells = pane.GetList()->GetCellsOfRow (0);

            Assert::AreEqual (std::wstring (L"Disk"), cells[(size_t) BreakpointColumns::Column::KeptFor].text);

            pane.GetList()->SetSelectedRow (0);
            Assert::IsFalse  (RunKeepFor (pane, pane.GetList(), 0, L"This machine"));
            Assert::AreEqual (std::string ("PROJECT KEEP machine BP 4"), host.echoes.back());
        }


        TEST_METHOD (TheDialogsListStartsWithAutomaticForANewBreakpoint)
        {
            using Type = BreakpointDialog::Type;

            std::vector<ProjectLevel>  levels = { ProjectLevel::Machine, ProjectLevel::Disk };



            Assert::AreEqual ((size_t) 3, BreakpointDialog::GetLevelChoices (levels, Type::Execute, true).size());
            Assert::IsFalse  (BreakpointDialog::GetLevelChoices (levels, Type::Execute, true)[0].has_value(), L"Automatic");
            Assert::AreEqual ((size_t) 2, BreakpointDialog::GetLevelChoices (levels, Type::Execute, false).size(), L"an existing one has a level");
            Assert::IsTrue   (BreakpointDialog::GetLevelChoices (levels, Type::Beam, true).empty(), L"a stop with no id can't be moved");
            Assert::IsTrue   (BreakpointDialog::GetLevelChoices ({ ProjectLevel::Machine }, Type::Execute, true).empty(), L"one level is no choice");
        }


        TEST_METHOD (ALevelChosenInTheDialogMovesTheBreakpoint)
        {
            BreakpointDialog::Result     result = { BreakpointDefinition::MakeExecute ("0300"), "", false, ProjectLevel::Disk };
            BreakpointInfo               original;
            std::vector<DebuggerAction>  actions;



            actions = BreakpointsPane::GetDialogActions (result, std::nullopt, original, 7, CommandMode::AppleWin);
            Assert::AreEqual (std::string ("PROJECT KEEP disk BP 7"), actions.back().echo, L"on the id it takes");

            original.level = ProjectLevel::Disk;
            actions        = BreakpointsPane::GetDialogActions (result, 3, original, 9, CommandMode::AppleWin);
            Assert::AreEqual ((size_t) 1, actions.size(), L"the level it has is no change");

            original.level = ProjectLevel::Machine;
            actions        = BreakpointsPane::GetDialogActions (result, 3, original, 9, CommandMode::AppleWin);
            Assert::AreEqual (std::string ("PROJECT KEEP disk BP 3"), actions.back().echo);
        }


        TEST_METHOD (TheStatusBarAndTheFileMenuHaveTheLevels)
        {
            CassoTheme   theme    = CassoTheme::MakeSkeuomorphic();
            LevelHost    host;
            LevelWindow  window   (theme, host);
            auto         snapshot = MakeSnapshot();



            window.Build();
            Assert::AreEqual (std::wstring(), window.GetStatusBar()->GetField (window.kStatusProject).text, L"no levels yet");
            Assert::AreEqual (0, window.GetStatusBar()->GetField (window.kStatusProject).widthDip);

            window.TakeSnapshot (snapshot);

            RECT                                    field = window.GetStatusBar()->GetFieldRect (window.kStatusProject);
            const std::vector<DxuiPopupMenuItem>  & file  = window.GetMenuBarItems().at (0).submenu;
            DxuiTip                                 tip;

            Assert::AreEqual (ProjectLevelText::GetChain (MakeProjects()), window.GetStatusBar()->GetField (window.kStatusProject).text);
            Assert::IsTrue   (field.right > field.left, L"the item has room");
            Assert::IsTrue   (field.right <= window.GetStatusBar()->GetFieldRect (window.kStatusCursor).left, L"left of the cursor's place");
            Assert::IsTrue   (window.GetStatusBar()->GetFieldRect (window.kStatusReplay).right > window.GetStatusBar()->GetFieldRect (window.kStatusReplay).left, L"the message has room too");
            Assert::IsTrue   (window.GetStatusBar()->TryGetTip ({ field.left + 2, (field.top + field.bottom) / 2 }, tip));
            Assert::AreEqual (ProjectLevelText::GetTip (MakeProjects()), tip.text);
            Assert::AreEqual ((size_t) 5, GetRow (file, L"Debug projects").children.size(), L"three levels, a line and Keep new items for");
        }


        TEST_METHOD (TheLevelsMenuRunsItsCommands)
        {
            CassoTheme   theme    = CassoTheme::MakeSkeuomorphic();
            LevelHost    host;
            LevelWindow  window   (theme, host);
            auto         snapshot = MakeSnapshot();



            window.Build();
            window.TakeSnapshot (snapshot);

            const std::vector<DxuiPopupMenuItem>  & file    = window.GetMenuBarItems().at (0).submenu;
            const std::vector<DxuiPopupMenuItem>  & rows    = GetRow (file, L"Debug projects").children;
            const std::vector<DxuiPopupMenuItem>  & machine = GetRow (rows, L"Machine: Apple //e (no items)").children;
            const std::vector<DxuiPopupMenuItem>  & disk    = GetRow (rows, L"Disk: demo.dsk (3 items)").children;
            const std::vector<DxuiPopupMenuItem>  & choices = GetRow (rows, L"Keep new items for").children;

            Assert::IsTrue  (GetRow (machine, L"Show in folder").command->isEnabled(),       L"the machine's file is there");
            Assert::IsFalse (GetRow (disk,    L"Show in folder").command->isEnabled(),       L"the disk's isn't saved yet");
            Assert::IsFalse (GetRow (machine, L"Delete all items...").command->isEnabled(),  L"the machine has none");
            Assert::IsTrue  (GetRow (disk,    L"Delete all items...").command->isEnabled());
            Assert::IsTrue  (GetRow (choices, L"This program").command->isChecked(),         L"where new items are kept now");
            Assert::IsFalse (GetRow (choices, L"This disk").command->isChecked());

            GetRow (choices, L"This disk").command->dispatch();
            Assert::AreEqual (std::string ("PROJECT NEW disk"), host.echoes.at (0));
        }
    };
}
