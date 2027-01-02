#include "Pch.h"

#include "CaptureTests/FakeHostDialogs.h"
#include "Ui/Debugger/SymbolActions.h"
#include "Ui/Debugger/WatchActions.h"
#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"
#include "Devices/Acia6551.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/DebuggerWindow.h"
#include "Debugger/RoutineProfile.h"
#include "Ui/Debugger/Panes/FlameGraphView.h"
#include "Ui/Debugger/Panes/ProfileTimeline.h"
#include "../Dxui/MockDxuiPainter.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "../Dxui/MockDxuiTheme.h"
#include "Ui/Debugger/Panes/ToolPanes.h"
#include "Ui/Debugger/Panes/BreakpointsPane.h"
#include "Ui/Debugger/Panes/ProfilerPane.h"
#include "Ui/Debugger/Panes/CommGraph.h"
#include "Ui/Debugger/Panes/CommLogController.h"
#include "Ui/Debugger/Panes/DeviceLogController.h"
#include "Ui/Debugger/Panes/DeviceLogPane.h"
#include "Devices/BlockDevice/BlockDeviceEvent.h"
#include "Devices/Network/W5100Registers.h"
#include "Ui/Debugger/Panes/CommLogPane.h"
#include "Ui/Debugger/Panes/CommSignalGraph.h"
#include "Ui/Debugger/Panes/DevicePanelController.h"
#include "Ui/Debugger/Panes/DiskHeadView.h"
#include "Ui/Debugger/Panes/MemoryMapBar.h"
#include "Ui/Debugger/Panes/MeterBar.h"
#include "Ui/Debugger/Panes/SoundBoardView.h"
#include "Ui/Debugger/Panes/EventLogControllers.h"
#include "Ui/Debugger/Panes/InputLogPane.h"
#include "Ui/Debugger/Panes/IoLogPane.h"
#include "Ui/Debugger/Panes/LogGraphPart.h"

#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerToolPanesTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  QuietDebuggerHost
    //
    //  A host that adds the echo of every action the window runs to commands.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class QuietDebuggerHost : public IDebuggerWindowHost
    {
    public:
        void  RunDebuggerCommand      (const std::string & line)                 override { commands.push_back (line); }
        void  PauseDebugger           ()                                         override {}
        void  SetDebuggerCodeLines    (int, int)                                 override {}
        void  SetDebuggerCodeAddress  (std::optional<Word>, int)                 override {}
        void  SetDebuggerCodeTop      (Word, int)                                override {}
        void  SetDebuggerFollowView   (int)                                      override {}
        void  CloseDebuggerCodeView   (int)                                      override {}
        void  SetDebuggerMemoryWindow (int, std::optional<Word>)                 override {}
        void  SetDebuggerTraceTop     (std::optional<uint64_t>)                  override {}
        void  GoToDebuggerMemory      (int, const std::string & text)            override { goTos.push_back (text); }
        void  ScrollDebuggerCode      (int, int)                                 override {}
        void  OnDebuggerWindowClosed  ()                                         override {}
        void  SetDebuggerKeyScheme    (const std::string &)                      override {}
        void  SetDebuggerLayout       (const std::string &)                      override {}
        void  SetDebuggerOpenViews    (const std::string &)                      override {}
        void  SetDebuggerPlacement    (const RECT &)                             override {}

        void  RunDebuggerCommandInMode (const std::string &, CommandMode) override {}
        void  RunDebuggerAction       (const DebuggerAction & action)   override { commands.push_back (action.echo); actions.push_back (action); }

        bool  TakeDebuggerUpdate (std::shared_ptr<const DebuggerViewSnapshot> &, std::vector<std::string> &) override { return false; }
        bool  TryGetDebuggerPlacement (RECT &)                                   override { return false; }

        IHostDialogs &  GetHostDialogs()         noexcept override { return m_dialogs; }
        std::string     GetDebuggerKeyScheme()            override { return {}; }
        std::string     GetDebuggerLayout()               override { return {}; }
        std::string     GetDebuggerOpenViews()            override { return {}; }

        SourceLookup  FindDebuggerSource         (const DebugSourceFile &, const std::wstring &, const std::string &)                     override { return {}; }
        SourceLookup  MatchDroppedDebuggerSource (const std::vector<DebugSourceFile> &, const std::wstring &, const std::string &, int &) override { return {}; }

        std::vector<std::string>     goTos;
        std::vector<std::string>     commands;
        std::vector<DebuggerAction>  actions;

        FakeHostDialogs &  GetFakeDialogs() { return m_dialogs; }

    private:
        FakeHostDialogs  m_dialogs;
    };






    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ToolWindow
    //
    //  The debugger window with its controls built and no HWND; a text dialog
    //  returns what the test put in `typed`.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class ToolWindow : public DebuggerWindow
    {
    public:
        ToolWindow (const CassoTheme & theme, IDebuggerWindowHost & host)
        {
            m_look.SetTheme (&theme);
            m_host  = &host;
        }

        using DebuggerWindow::OnCreate;
        using DebuggerWindow::Layout;
        using DebuggerWindow::TakeSnapshot;
        using DebuggerWindow::OnMappedCommand;
        using DebuggerWindow::IsPaneShown;
        using DebuggerWindow::GetProfilerPane;
        using DebuggerWindow::GetPanePartsForTest;
        using DebuggerWindow::ShowPane;
        using DebuggerWindow::OnMouse;
        using DebuggerWindow::OnKey;
        using DebuggerWindow::FocusControl;
        using DebuggerWindow::GetFocused;
        using DebuggerWindow::GetTextZoom;
        using DebuggerWindow::FindPaneForTest;
        using DebuggerWindow::GetPaneContentForTest;
        using DebuggerWindow::GetDockSite;

        //  The name typed in a text dialog, Add symbol's among them.
        std::optional<std::wstring> RunTextDialog (const std::wstring &, const std::wstring &, const std::wstring &, TextDialog::CheckFn check) override
        {
            std::wstring  error;



            return check (typed, error) ? std::optional<std::wstring> (typed) : std::nullopt;
        }

        std::wstring  typed;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ToolPanesTests
    //
    //  The Symbols, Bookmarks, Profiler and data ranges panes, the bookmark
    //  keys and the Step filters pane (FR-182 to FR-184, FR-189, FR-193).
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (ToolPanesTests)
    {
    public:

        static std::shared_ptr<DebuggerViewSnapshot::SymbolsState> MakeSymbols()
        {
            auto  symbols = std::make_shared<DebuggerViewSnapshot::SymbolsState>();



            symbols->tables  = { { "main", 1, true, SymbolTableId::Main }, { "user", 2, false, SymbolTableId::User } };
            symbols->symbols = { { "COUT", 0xFDED, SymbolTableId::Main }, { "LOOP", 0x0300, SymbolTableId::User }, { "WIDTH", 0x0028, SymbolTableId::User, true } };
            return symbols;
        }



        //  The user's tables are in one pane and the machine's in the other,
        //  each a heading over its symbols.
        TEST_METHOD (EachTableIsAHeadingOverItsSymbols)
        {
            auto                                          symbols = MakeSymbols();
            SymbolsPane::Contents                         user    = SymbolsPane::GetContents (*symbols, SymbolsPane::Kind::User);
            SymbolsPane::Contents                         machine = SymbolsPane::GetContents (*symbols, SymbolsPane::Kind::Machine);
            std::vector<std::vector<DxuiListView::Cell>>  cells   = SymbolsPane::GetCells (user.rows);
            std::vector<DxuiListView::Group>              groups  = SymbolsPane::GetGroups (*symbols, user.tables, {});



            Assert::AreEqual ((size_t) 2, user.rows.size(), L"the user table's symbols");
            Assert::AreEqual ((size_t) 1, machine.rows.size(), L"main's symbol");
            Assert::AreEqual (std::string ("main"), machine.tables[0].name);
            Assert::AreEqual ((size_t) 1, groups.size());
            Assert::AreEqual (std::wstring (L"user (2)"), groups[0].label);
            Assert::IsTrue   (groups[0].check == DxuiListView::Cell::Check::Off, L"user is off");
            Assert::AreEqual (std::wstring (L"$0300"), cells[0][1].text);
            Assert::AreEqual (std::wstring (L"0028 (constant)"), cells[1][1].text, L"a constant is not an address");
        }


        //  A table's symbols are in name order, ignoring case, or in address
        //  order, either way reversed on request; each table is sorted under
        //  its own heading.
        TEST_METHOD (EachTablesSymbolsSortByNameOrAddress)
        {
            auto                           symbols = std::make_shared<DebuggerViewSnapshot::SymbolsState> (*MakeSymbols());
            SymbolsPane::Contents          contents;
            auto                           names   = [&contents] ()
            {
                std::vector<std::string>  each;



                for (const SymbolsPane::Row & row : contents.rows)
                {
                    each.push_back (row.name);
                }

                return each;
            };



            symbols->symbols.push_back ({ "draw", 0x6000, SymbolTableId::User });

            contents = SymbolsPane::GetContents (*symbols, SymbolsPane::Kind::User);
            Assert::IsTrue (names() == std::vector<std::string> { "draw", "LOOP", "WIDTH" }, L"by name, ignoring case");

            contents = SymbolsPane::GetContents (*symbols, SymbolsPane::Kind::User, SymbolsPane::Sort::Address);
            Assert::IsTrue (names() == std::vector<std::string> { "WIDTH", "LOOP", "draw" }, L"by address");

            contents = SymbolsPane::GetContents (*symbols, SymbolsPane::Kind::User, SymbolsPane::Sort::Name, true);
            Assert::IsTrue (names() == std::vector<std::string> { "WIDTH", "LOOP", "draw" }, L"by name, reversed");
            Assert::IsTrue (contents.rows[0].isConstant, L"a constant is marked on its row");
        }


        //  A heading starts closed; a table loaded from a file has the file's
        //  name, and its key is the table's, so a new count doesn't close it.
        TEST_METHOD (AHeadingStartsClosedAndHasItsFilesName)
        {
            auto                                          symbols = std::make_shared<DebuggerViewSnapshot::SymbolsState> (*MakeSymbols());
            std::vector<DxuiListView::Group>              groups;



            symbols->tables[1].origins = { "demo.dbg" };
            groups = SymbolsPane::GetGroups (*symbols, SymbolsPane::GetContents (*symbols, SymbolsPane::Kind::User).tables, {});

            Assert::IsTrue   (groups[0].collapsed);
            Assert::AreEqual (std::wstring (L"demo.dbg (2)"), groups[0].label);
            Assert::AreEqual (std::wstring (L"user"), groups[0].key);
            Assert::AreEqual (std::wstring (L"In the user table"), groups[0].tip);
        }



        //  AppleWin's spare tables are listed once something is in one; the
        //  User table always is.
        TEST_METHOD (AnEmptySpareTableIsNotListed)
        {
            auto                           symbols = std::make_shared<DebuggerViewSnapshot::SymbolsState> (*MakeSymbols());
            SymbolsPane::Contents          contents;



            symbols->tables.push_back ({ "user2", 0, true, SymbolTableId::User2 });
            symbols->tables.push_back ({ "src",   0, true, SymbolTableId::Src   });
            symbols->tables.push_back ({ "src2",  3, true, SymbolTableId::Src2  });

            contents = SymbolsPane::GetContents (*symbols, SymbolsPane::Kind::User);

            Assert::AreEqual ((size_t) 2, contents.tables.size(), L"user, and src2, which has symbols");
            Assert::AreEqual (std::string ("user"), contents.tables[0].name);
            Assert::AreEqual (std::string ("src2"), contents.tables[1].name);
        }



        TEST_METHOD (TheNextBookmarkGoesRoundFromTheLast)
        {
            std::vector<DebuggerViewSnapshot::WatchLine>  bookmarks = { { 0, 0x0400, "", true }, { 1, 0x0300, "", true } };



            Assert::AreEqual ((Word) 0x0400, BookmarksPane::GetNext (bookmarks, 0x0300, false).value_or (0));
            Assert::AreEqual ((Word) 0x0300, BookmarksPane::GetNext (bookmarks, 0x0400, false).value_or (0), L"round to the first");
            Assert::AreEqual ((Word) 0x0400, BookmarksPane::GetNext (bookmarks, 0x0300, true).value_or (0),  L"round to the last");
            Assert::IsFalse  (BookmarksPane::GetNext ({}, 0x0300, false).has_value());
        }



        //  A heading sorts by its column, backward on the second click, and
        //  rows that compare equal stay in the order given.
        TEST_METHOD (BookmarksAndDataRangesSortByAColumn)
        {
            std::vector<DebuggerViewSnapshot::WatchLine>  bookmarks = { { 2, 0x0400, "", true }, { 0, 0x0300, "", true }, { 1, 0x0400, "", true } };
            std::vector<DataBlockEntry>                   blocks    = { { "table", 0x0900, 0x090F, DataBlockKind::Words }, { "Hello", 0x0800, 0x0805, DataBlockKind::Text },
                                                                        { "ZERO",  0x0A00, 0x0A01, DataBlockKind::Bytes } };
            std::vector<DebuggerViewSnapshot::WatchLine>  sorted;
            std::vector<DataBlockEntry>                   sortedBlocks;



            sorted = BookmarksPane::GetSorted (bookmarks, nullptr, -1, false);
            Assert::AreEqual (2, sorted[0].id, L"as given for no column");

            sorted = BookmarksPane::GetSorted (bookmarks, nullptr, 0, false);
            Assert::AreEqual (0, sorted[0].id);
            Assert::AreEqual (2, sorted[2].id);

            sorted = BookmarksPane::GetSorted (bookmarks, nullptr, 1, false);
            Assert::AreEqual (0, sorted[0].id, L"$0300 first");
            Assert::AreEqual (2, sorted[1].id, L"equal addresses in the order given");
            Assert::AreEqual (1, sorted[2].id);

            sorted = BookmarksPane::GetSorted (bookmarks, nullptr, 1, true);
            Assert::AreEqual (2, sorted[0].id);
            Assert::AreEqual (0, sorted[2].id, L"$0300 last");

            sortedBlocks = DataBlocksPane::GetSorted (blocks, 0, false);
            Assert::AreEqual (std::string ("Hello"), sortedBlocks[0].name, L"case is ignored");
            Assert::AreEqual (std::string ("ZERO"),  sortedBlocks[2].name);

            sortedBlocks = DataBlocksPane::GetSorted (blocks, 1, true);
            Assert::AreEqual ((Word) 0x0A00, sortedBlocks[0].first);

            sortedBlocks = DataBlocksPane::GetSorted (blocks, 2, false);
            Assert::AreEqual (std::string ("ZERO"),  sortedBlocks[0].name, L"Bytes, Text, Words");
            Assert::AreEqual (std::string ("table"), sortedBlocks[2].name);
        }



        //  A hidden value is in the heading's menu after its rows are gone,
        //  and the heading has the funnel until the filter is cleared.
        TEST_METHOD (AHeadingFilterHidesAValueAndListsItInTheMenu)
        {
            CassoTheme                 theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost          host;
            ToolWindow                 window (theme, host);
            ListValueFilters           filters (window.GetPanePartsForTest());
            std::vector<std::wstring>  values;



            values = ListValueFilters::MergeValues ({ L"words", L"Bytes" }, { L"Text", L"Bytes" });
            Assert::AreEqual ((size_t) 3, values.size(), L"each value once");
            Assert::AreEqual (std::wstring (L"Bytes"), values[0]);
            Assert::AreEqual (std::wstring (L"Text"),  values[1]);
            Assert::AreEqual (std::wstring (L"words"), values[2], L"in order ignoring case");

            Assert::AreEqual (std::wstring (L"(Blank)"), ListValueFilters::GetLabel (L""));
            Assert::AreEqual (std::wstring (L"Text"),    ListValueFilters::GetLabel (L"Text"));

            filters.SetValues (2, { L"Bytes", L"Text" });
            Assert::IsTrue  (filters.IsShown (2, L"Text"));
            Assert::IsFalse (filters.IsAnyFiltered());

            filters.Toggle (2, L"Text");
            Assert::IsFalse (filters.IsShown (2, L"Text"));
            Assert::IsTrue  (filters.IsShown (2, L"Bytes"));
            Assert::IsTrue  (filters.IsFiltered (2));
            Assert::IsFalse (filters.IsFiltered (1));

            filters.SetValues (2, { L"Bytes" });
            Assert::AreEqual ((size_t) 2, filters.GetMenuValues (2).size(), L"the hidden value is listed with no row left");

            filters.Toggle (2, L"Text");
            Assert::IsFalse (filters.IsFiltered (2), L"checked again");

            filters.Toggle (2, L"Bytes");
            filters.Clear  (2);
            Assert::IsTrue (filters.IsShown (2, L"Bytes"));
        }



        //  Several bookmarks selected go with one Delete, the higher number
        //  first so no clear moves the other's number.
        TEST_METHOD (DeleteRemovesEverySelectedBookmark)
        {
            CassoTheme                        theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost                 host;
            ToolWindow                        window   (theme, host);
            auto                              snapshot = std::make_shared<DebuggerViewSnapshot>();
            BookmarksPane                   * pane     = nullptr;
            DebuggerViewSnapshot::WatchLine   first;
            DebuggerViewSnapshot::WatchLine   second;
            DxuiKeyEvent                      remove   = { DxuiKeyEventKind::Down, VK_DELETE, false, false, false, false };



            first.id            = 1;
            first.address       = 0x0300;
            second.id           = 2;
            second.address      = 0x0400;
            snapshot->bookmarks = { first, second };

            window.OnCreate();

            pane = dynamic_cast<BookmarksPane *> (window.FindPaneForTest (DebuggerLayout::kBookmarks));
            Assert::IsNotNull (pane);

            window.TakeSnapshot (snapshot);
            pane->Apply (*snapshot);

            Assert::IsTrue (pane->GetList()->IsMultiSelect(), L"the bookmarks take a selection of several rows");

            pane->GetList()->SetSelectedRows ({ 0, 1 }, 0);
            host.commands.clear();

            Assert::IsTrue   (pane->RouteEditKey (remove, pane->GetList()), L"Delete is taken");
            Assert::AreEqual ((size_t) 2, host.commands.size());
            Assert::AreEqual (WatchActions::GetClearBookmark (2, CommandMode::AppleWin).echo, host.commands[0], L"the higher number first");
            Assert::AreEqual (WatchActions::GetClearBookmark (1, CommandMode::AppleWin).echo, host.commands[1]);
        }


        TEST_METHOD (BankColumnsShowOnlyOnAMachineWithBanks)
        {
            static constexpr size_t  kSymbolsBank   = 2;
            static constexpr size_t  kBookmarksBank = 4;
            CassoTheme               theme          = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost        host;
            ToolWindow               window         (theme, host);
            auto                     appleII        = std::make_shared<DebuggerViewSnapshot>();
            auto                     apple3         = std::make_shared<DebuggerViewSnapshot>();
            BookmarksPane          * bookmarks      = nullptr;
            SymbolsPane            * symbols        = nullptr;



            apple3->hasBanks = true;

            window.OnCreate();

            bookmarks = dynamic_cast<BookmarksPane *> (window.FindPaneForTest (DebuggerLayout::kBookmarks));
            symbols   = dynamic_cast<SymbolsPane *>   (window.FindPaneForTest (DebuggerLayout::kSymbols));
            Assert::IsNotNull (bookmarks);
            Assert::IsNotNull (symbols);

            window.TakeSnapshot (appleII);
            bookmarks->Apply (*appleII);
            symbols->Apply   (*appleII);
            Assert::IsFalse (bookmarks->GetList()->IsColumnVisible (kBookmarksBank), L"an Apple II's bookmarks look as before");
            Assert::IsFalse (symbols->GetList()->IsColumnVisible   (kSymbolsBank));

            window.TakeSnapshot (apple3);
            bookmarks->Apply (*apple3);
            symbols->Apply   (*apple3);
            Assert::IsTrue  (bookmarks->GetList()->IsColumnVisible (kBookmarksBank));
            Assert::IsTrue  (symbols->GetList()->IsColumnVisible   (kSymbolsBank));
        }


        TEST_METHOD (BankCellsListEachSpace)
        {
            DebuggerViewSnapshot::WatchLine               bookmark;
            SymbolsPane::Row                              symbol;
            std::vector<std::vector<DxuiListView::Cell>>  cells;



            bookmark.address = 0x3000;
            bookmark.space   = DebugAddress::MakeBank (2, 0x3000);
            cells            = BookmarksPane::GetCells ({ bookmark }, nullptr);
            Assert::AreEqual (std::wstring (L"BANK2"), cells[0][4].text);

            cells = DataBlocksPane::GetCells ({ { "TABLE", 0x0800, 0x080F, DataBlockKind::Words } });
            Assert::IsTrue   (cells[0][4].text.empty(), L"outside the switched region");

            symbol.name    = "ENTRY";
            symbol.address = 0x4000;
            cells          = SymbolsPane::GetCells ({ symbol });
            Assert::AreEqual (std::wstring (L"All banks"), cells[0][2].text, L"no bank in the switched region");
        }


        TEST_METHOD (DataRangesLeaveOutAHiddenKind)
        {
            CassoTheme         theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost  host;
            ToolWindow         window   (theme, host);
            auto               snapshot = std::make_shared<DebuggerViewSnapshot>();
            DataBlocksPane   * pane     = nullptr;



            snapshot->symbols    = MakeSymbols();
            snapshot->dataBlocks = { { "TABLE", 0x0900, 0x090F, DataBlockKind::Words }, { "HELLO", 0x0800, 0x0805, DataBlockKind::Text } };

            window.OnCreate();

            pane = dynamic_cast<DataBlocksPane *> (window.FindPaneForTest (DebuggerLayout::kDataBlocks));
            Assert::IsNotNull (pane);

            window.TakeSnapshot (snapshot);
            pane->Apply (*snapshot);
            Assert::AreEqual (2, pane->GetList()->GetRowCount());
            Assert::IsFalse  (pane->GetList()->IsColumnFiltered (2));

            pane->GetFilters().Toggle (2, L"Words");
            pane->GetFilters().ShowState();
            pane->Apply (*snapshot);

            Assert::AreEqual (1, pane->GetList()->GetRowCount());
            Assert::AreEqual (std::string ("HELLO"), pane->GetBlock (0)->name);
            Assert::IsTrue   (pane->GetList()->IsColumnFiltered (2), L"the Kind heading has the funnel");
            Assert::AreEqual ((size_t) 2, pane->GetFilters().GetMenuValues (2).size(), L"Words is in the menu to check again");

            pane->GetFilters().Toggle (2, L"Text");
            pane->Apply (*snapshot);

            Assert::AreEqual (1, pane->GetList()->GetRowCount(), L"one line for no match");
            Assert::IsFalse  (pane->GetBlock (0).has_value());
        }



        TEST_METHOD (BreakpointsLeaveOutAHiddenKind)
        {
            CassoTheme                              theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost                       host;
            ToolWindow                              window   (theme, host);
            auto                                    snapshot = std::make_shared<DebuggerViewSnapshot>();
            DebuggerViewSnapshot::BreakpointLine    bp;
            BreakpointsPane                       * pane     = nullptr;
            size_t                                  kind     = (size_t) BreakpointColumns::Column::Kind;
            std::vector<std::wstring>               kinds;



            bp.id      = 1;
            bp.address = 0x0300;

            snapshot->symbols     = MakeSymbols();
            snapshot->breakpoints = { bp };

            window.OnCreate();

            pane = dynamic_cast<BreakpointsPane *> (window.FindPaneForTest (DebuggerLayout::kBreakpoints));
            Assert::IsNotNull (pane);

            window.TakeSnapshot (snapshot);
            pane->Apply (*snapshot);
            Assert::AreEqual (1, pane->GetList()->GetRowCount());

            kinds = pane->GetFilters().GetMenuValues (kind);
            Assert::AreEqual ((size_t) 1, kinds.size());

            pane->GetFilters().Toggle (kind, kinds[0]);
            pane->GetFilters().ShowState();
            pane->Apply (*snapshot);

            Assert::AreEqual (0, pane->GetList()->GetRowCount());
            Assert::IsTrue   (pane->GetList()->IsColumnFiltered (kind));

            pane->GetFilters().Clear (kind);
            pane->GetFilters().ShowState();
            pane->Apply (*snapshot);

            Assert::AreEqual (1, pane->GetList()->GetRowCount());
            Assert::IsFalse  (pane->GetList()->IsColumnFiltered (kind));
        }



        TEST_METHOD (TheProfilerAndTheDataRangesListTheirRows)
        {
            ProfileData                                   profile;
            std::vector<std::vector<DxuiListView::Cell>>  cells;



            cells = ProfileRows::GetCells (std::nullopt, ProfileRows::View::Opcodes, false);
            Assert::AreEqual ((size_t) 1, cells.size());
            Assert::IsTrue   (cells[0][0].text.starts_with (L"Choose a period"), L"how to build one");
            Assert::IsTrue   (ProfileRows::GetCells (std::nullopt, ProfileRows::View::Opcodes, true)[0][0].text.starts_with (L"Pause"), L"pause to read it, while on");

            profile.isOn         = true;
            profile.instructions = 10;
            profile.cycles       = 2040968;
            profile.opcodes      = { { "LDA", "#", 4, 8 }, { "RTS", "[No Operand]", 1, 6 } };
            profile.addresses    = { { 0x0300, "LOOP", 20 } };

            //  The totals are a line of their own, with the span the cycles
            //  cover, and an opcode with no operand has a blank mode.
            cells = ProfileRows::GetCells (profile, ProfileRows::View::Opcodes, true);
            Assert::AreEqual ((size_t) 2, cells.size());
            Assert::AreEqual (std::wstring (L"LDA"), cells[0][0].text);
            Assert::AreEqual (std::wstring(), cells[1][1].text);
            Assert::AreEqual (std::wstring (L"$0300"), ProfileRows::GetCells (profile, ProfileRows::View::Addresses, true)[0][0].text);
            Assert::IsTrue   (ProfileRows::GetTotalsText (profile).starts_with (L"Ran for 2.0 s: 10 instructions"), ProfileRows::GetTotalsText (profile).c_str());
            Assert::AreEqual (std::wstring (L"14.3 ms"), ProfileRows::FormatTime (0.01427));
            Assert::AreEqual (std::wstring (L"0.10 ms"), ProfileRows::FormatTime (0.0001));
            Assert::AreEqual (std::wstring (L"250 ms"),  ProfileRows::FormatTime (0.25));
            Assert::AreEqual (std::wstring(), ProfileRows::GetTotalsText (std::nullopt));

            cells = DataBlocksPane::GetCells ({ { "TABLE", 0x0800, 0x080F, DataBlockKind::Words } });
            Assert::AreEqual (std::wstring (L"$0800-$080F"), cells[0][1].text);
            Assert::AreEqual (std::wstring (L"Words"), cells[0][2].text);
        }


        //  Rename marks a range again under its new name, with the directive
        //  that makes a range of the same kind and as many items to a line.
        TEST_METHOD (ADataRangesRenameMarksItAgainAsTheSameKind)
        {
            DebuggerAction  action = SymbolActions::GetMarkData ("DW4", 0x0800, 0x080F, CommandMode::AppleWin, "TABLE");



            Assert::AreEqual (std::string ("DW4"), DataBlocksPane::GetDirective ({ "T", 0x0800, 0x080F, DataBlockKind::Words, 4 }));
            Assert::AreEqual (std::string ("DB8"), DataBlocksPane::GetDirective ({ "T", 0x0800, 0x080F, DataBlockKind::Bytes, 8 }));
            Assert::AreEqual (std::string ("ASC"), DataBlocksPane::GetDirective ({ "T", 0x0800, 0x080F, DataBlockKind::Text, 40 }));

            Assert::AreEqual (std::string ("DW4 TABLE 0800:080F"), action.echo);
            Assert::AreEqual (std::string ("TABLE"), action.command.text);
            Assert::IsTrue   (action.command.verb == DebugVerb::DefineWords);
        }



        //  The pane lists the filters, a routine by its name and a range by
        //  its range. Add step filter... adds a range as typed and a name only
        //  when it is a symbol; Delete removes the rows chosen.
        TEST_METHOD (TheStepFiltersPaneListsAddsAndDeletesFilters)
        {
            CassoTheme         theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost  host;
            ToolWindow         window   (theme, host);
            DxuiDpiScaler      scaler;
            auto               snapshot = std::make_shared<DebuggerViewSnapshot>();
            auto               symbols  = MakeSymbols();
            StepFiltersPane  * pane     = nullptr;
            PaneMenuItems      items;



            symbols->symbols.push_back ({ "FADD", 0xE7BE, SymbolTableId::Main });
            snapshot->symbols     = symbols;
            snapshot->stepFilters = { { "", 0xF800, 0xF8FF }, { "LOOP", 0x0300, 0x0300 } };

            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            window.TakeSnapshot (snapshot);

            pane = dynamic_cast<StepFiltersPane *> (window.FindPaneForTest (DebuggerLayout::kStepFilters));
            Assert::IsNotNull (pane);
            Assert::AreEqual  (std::wstring (L"$F800-$F8FF"), pane->GetList()->GetCellsOfRow (0)[0].text, L"a range by its range");
            Assert::AreEqual  (std::wstring (L"LOOP"),        pane->GetList()->GetCellsOfRow (1)[0].text, L"a routine by its name");

            for (const wchar_t * typed : { L"FC00.FCFF", L"COUT", L"NOSUCH", L"FADD", L"$FADD" })
            {
                window.typed = typed;
                pane->AddFilter();
            }

            (void) pane->AddMenuItems (pane->GetList(), 0, items);

            for (const auto & [label, run] : items)
            {
                if (label == L"Delete")
                {
                    run();
                }
            }

            Assert::AreEqual ((Word) 0xE7BE, host.actions.at (2).command.a1, L"FADD is the symbol");
            Assert::AreEqual ((Word) 0xFADD, host.actions.at (3).command.a1, L"$FADD is the number");
            Assert::IsTrue (host.commands == std::vector<std::string> { "SKIP FC00.FCFF", "SKIP COUT", "SKIP FADD", "SKIP FADD", "SKIP -F800.F8FF" }, L"NOSUCH is no symbol");
        }



        //  A choice in the Show profile drop-down runs PROFILE HISTORY for its
        //  period; the drop-down reads the period, and the progress bar is up while
        //  the snapshot has the build under way. The view drop-down's label
        //  follows the view.
        //  Open on a stopped machine with history, the pane builds the chosen
        //  period's profile at a stop, with no period chosen again. A step, or
        //  steps that add up to less than a frame, don't build it again.
        TEST_METHOD (TheOpenPaneBuildsTheProfileAtEachStop)
        {
            CassoTheme         theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost  host;
            ToolWindow         window   (theme, host);
            DxuiDpiScaler      scaler;
            auto               snapshot = std::make_shared<DebuggerViewSnapshot>();



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            (void) window.GetDockSite()->EditPaneLayout().DockBack (DebuggerLayout::kProfiler);
            window.ShowPane (DebuggerLayout::kProfiler);
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            snapshot->isPaused           = true;
            snapshot->history.hasHistory = true;
            snapshot->history.cycle      = 100;
            window.TakeSnapshot (snapshot);
            Assert::IsTrue (host.commands == std::vector<std::string> { "PROFILE HISTORY 5" }, L"the default period, the last 5 seconds, built at the stop");

            window.TakeSnapshot (snapshot);
            Assert::AreEqual ((size_t) 1, host.commands.size(), L"once for the stop");

            snapshot                = std::make_shared<DebuggerViewSnapshot> (*snapshot);
            snapshot->history.cycle = 200;
            window.TakeSnapshot (snapshot);
            Assert::AreEqual ((size_t) 1, host.commands.size(), L"not again after a step");

            snapshot                = std::make_shared<DebuggerViewSnapshot> (*snapshot);
            snapshot->history.cycle = 100 + ProfilerPane::kRebuildCycles;
            window.TakeSnapshot (snapshot);
            Assert::AreEqual ((size_t) 2, host.commands.size(), L"and again after a frame's run");

            snapshot                = std::make_shared<DebuggerViewSnapshot> (*snapshot);
            snapshot->history.cycle = 100;
            window.TakeSnapshot (snapshot);
            Assert::AreEqual ((size_t) 3, host.commands.size(), L"and after a frame's step back");

            window.GetProfilerPane().ShowCycles (1000, 5000);
            Assert::AreEqual (std::string ("PROFILE HISTORY CYCLES 1000 5000"), host.commands.back());

            snapshot                = std::make_shared<DebuggerViewSnapshot> (*snapshot);
            snapshot->history.cycle = 100 + 3 * ProfilerPane::kRebuildCycles;
            window.TakeSnapshot (snapshot);
            Assert::AreEqual ((size_t) 4, host.commands.size(), L"a stop doesn't replace the profile of a log's region");
        }



        TEST_METHOD (TheProfilerPeriodDefaultsToFiveSecondsAndReadsTheSetting)
        {
            Assert::AreEqual ((size_t) 0, ProfilerPane::GetPeriodIndex (""),    L"no setting is the last 5 seconds");
            Assert::AreEqual ((size_t) 0, ProfilerPane::GetPeriodIndex ("7"),   L"an unknown setting is the last 5 seconds");
            Assert::AreEqual ("HISTORY 5", ProfilerPane::GetPeriods()[0].words);
            Assert::AreEqual ((size_t) 2, ProfilerPane::GetPeriodIndex ("60"));
            Assert::AreEqual ("HISTORY ALL", ProfilerPane::GetPeriods()[ProfilerPane::GetPeriodIndex ("ALL")].words);
        }



        TEST_METHOD (ShowProfileBuildsTheProfileOfAPeriodFromHistory)
        {
            CassoTheme                    theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost             host;
            ToolWindow                    window   (theme, host);
            DxuiDpiScaler                 scaler;
            auto                          snapshot = std::make_shared<DebuggerViewSnapshot>();
            std::shared_ptr<DxuiCommand>  period;
            std::shared_ptr<DxuiCommand>  view;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            window.TakeSnapshot (snapshot);

            for (const std::shared_ptr<DxuiCommand> & command : window.GetProfilerPane().GetCommands())
            {
                if (command->label == L"Last 5 s")  { period = command; }
                if (command->label == L"Routines")  { view   = command; }
                Assert::AreNotEqual (std::wstring (L"Profile"), command->label, L"a Profile switch");
            }

            Assert::IsNotNull (period.get());
            Assert::IsNotNull (view.get(), L"the pane opens on Routines");
            Assert::IsTrue    (window.GetProfilerPane().GetView() == ProfileRows::View::Routines);

            window.GetProfilerPane().ShowPeriod (1);
            Assert::IsTrue   (host.commands == std::vector<std::string> { "PROFILE HISTORY 10" });
            Assert::AreEqual (std::wstring (L"Last 10 s"), period->labelText());

            snapshot                  = std::make_shared<DebuggerViewSnapshot>();
            snapshot->profileProgress = 0.5;
            window.TakeSnapshot (snapshot);
            Assert::IsTrue (window.GetProfilerPane().IsBuilding(), L"no progress bar while it builds");

            snapshot = std::make_shared<DebuggerViewSnapshot>();
            window.TakeSnapshot (snapshot);
            Assert::IsFalse (window.GetProfilerPane().IsBuilding(), L"the progress bar outlasted the build");

            window.GetProfilerPane().SetView (ProfileRows::View::Tree);
            Assert::AreEqual (std::wstring (L"Call tree"), view->labelText());
        }


        //  The wheel over the timeline zooms it, and once the wheel stops the
        //  view's profile is built from history. A drag selects the cycles it
        //  crosses, which the lists are then of, and a double-click zooms to
        //  them. Back and forward move through the zooms with no
        //  build, and a profile already taken is passed over.
        TEST_METHOD (TheProfilerZoomsWithinAProfileFromHistory)
        {
            constexpr int64_t   kFrame   = (int64_t) RoutineProfile::kCyclesPerFrame;
            CassoTheme          theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            ToolWindow          window   (theme, host);
            DxuiDpiScaler       scaler;
            auto                snapshot = std::make_shared<DebuggerViewSnapshot>();
            auto                built    = std::make_shared<BuiltProfile>();
            IDxuiControl      * timeline = nullptr;
            DxuiMouseEvent      ev;
            DxuiKeyEvent        left     = { DxuiKeyEventKind::Down, VK_LEFT, false, false, false, false };
            DxuiKeyEvent        escape   = { DxuiKeyEventKind::Down, VK_ESCAPE, false, false, false, false };
            RECT                bounds   = {};
            std::string         command;
            uint64_t            from     = 0;
            uint64_t            to       = 0;
            ProfileZoom::Range  dragged;
            ProfileZoom::Range  panned;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            (void) window.GetDockSite()->EditPaneLayout().DockBack (DebuggerLayout::kProfiler);
            window.ShowPane (DebuggerLayout::kProfiler);
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            ProfilerPane & pane = window.GetProfilerPane();

            for (IDxuiControl * control : pane.GetControls())
            {
                if (control != nullptr && control->GetAccessibleName() == L"Profile timeline")
                {
                    timeline = control;
                }
            }

            Assert::IsNotNull (timeline);
            bounds = timeline->GetBounds();

            //  The period's profile, from history.
            snapshot->isPaused                   = true;
            snapshot->history.hasHistory         = true;
            snapshot->history.cycle              = 600 * kFrame;
            snapshot->profile                    = ProfileData();
            snapshot->profile->historyRange      = CycleRange (0, 600 * kFrame);
            snapshot->profile->historyBuild      = 1;
            window.TakeSnapshot (snapshot);
            host.commands.clear();

            ev.kind        = DxuiMouseEventKind::Wheel;
            ev.positionDip = POINT { (bounds.left + bounds.right) / 2, (bounds.top + bounds.bottom) / 2 };
            ev.wheelDelta  = 1.0f;
            Assert::IsTrue  (pane.RouteEarlyMouse (ev), L"the wheel over the timeline, not the text size");
            Assert::IsTrue  (pane.GetNavigator().GetZoom().GetState().view.has_value(), L"zoomed in");
            Assert::IsTrue  (host.commands.empty(), L"no build while the wheel turns");
            Assert::IsFalse (pane.Tick ((int64_t) GetTickCount64() + 1000));

            Assert::AreEqual ((size_t) 1, host.commands.size(), L"the view's profile, once the wheel stopped");
            command = host.commands[0];
            Assert::IsTrue (sscanf_s (command.c_str(), "PROFILE HISTORY CYCLES %llu %llu", &from, &to) == 2, TextEncoding::NarrowToWide (command).c_str());
            Assert::IsTrue (CycleRange (from, to) == CycleRange (pane.GetNavigator().GetZoom().GetState().view->first, pane.GetNavigator().GetZoom().GetState().view->second));

            snapshot                        = std::make_shared<DebuggerViewSnapshot> (*snapshot);
            snapshot->profile->historyRange = CycleRange (from, to);
            snapshot->profile->historyBuild = 2;
            window.TakeSnapshot (snapshot);
            Assert::IsTrue (pane.GetNavigator().GetLists().byOpcode->historyRange == CycleRange (from, to), L"the zoomed view's profile is the list's");

            //  A drag selects the cycles it crosses, and the timeline stays
            //  where it is.
            ev             = DxuiMouseEvent();
            ev.kind        = DxuiMouseEventKind::Down;
            ev.button      = DxuiMouseButton::Left;
            ev.positionDip = POINT { bounds.left + 20, bounds.top + 2 };
            Assert::IsTrue (pane.RouteContentMouse (ev));
            ev.kind          = DxuiMouseEventKind::Move;
            ev.positionDip.x = bounds.left + 120;
            Assert::IsTrue (pane.RouteContentMouse (ev));
            Assert::AreEqual ((size_t) 1, host.commands.size(), L"no build until the button comes up");
            ev.kind = DxuiMouseEventKind::Up;
            Assert::IsTrue (pane.RouteContentMouse (ev));

            dragged = pane.GetNavigator().GetRegion().value();
            Assert::IsTrue (dragged.first > (int64_t) from && dragged.second < (int64_t) to, L"the region is what the drag crossed");
            Assert::IsTrue (pane.GetNavigator().GetZoom().GetState().view == ProfileZoom::Range ((int64_t) from, (int64_t) to), L"the timeline didn't zoom");
            Assert::AreEqual ((size_t) 2, host.commands.size(), L"its profile is built");

            //  A zoom to the region during that build doesn't start it over.
            snapshot                  = std::make_shared<DebuggerViewSnapshot> (*snapshot);
            snapshot->profileProgress = 0.7;
            window.TakeSnapshot (snapshot);
            Assert::IsTrue   (pane.GetNavigator().ZoomToRegion());
            Assert::IsTrue   (pane.GetNavigator().GoBack());
            Assert::AreEqual ((size_t) 2, host.commands.size(), L"one build of the region");

            //  The next snapshots are a running machine's, with the profile
            //  built from history in place of the paused machine's.
            snapshot                         = std::make_shared<DebuggerViewSnapshot> (*snapshot);
            built->byOpcode                  = snapshot->profile;
            built->byOpcode->historyRange    = CycleRange (dragged.first, dragged.second);
            built->byOpcode->historyBuild    = 3;
            built->byAddress                 = built->byOpcode;
            snapshot->builtProfile           = built;
            snapshot->isPaused               = false;
            snapshot->profileProgress.reset();
            snapshot->profile.reset();
            snapshot->profileByAddress.reset();
            window.TakeSnapshot (snapshot);
            Assert::IsTrue (pane.GetNavigator().GetLists().byOpcode->historyRange == built->byOpcode->historyRange, L"the drag's profile is the list's while the machine runs");
            Assert::AreEqual ((size_t) 2, host.commands.size(), L"and nothing else is built");

            //  A double-click in the region zooms to it, with the profile that
            //  is built already. The region stays, and Escape clears it.
            ev.positionDip.x = bounds.left + 70;

            for (int press = 0; press < 2; press++)
            {
                ev.kind = DxuiMouseEventKind::Down;
                Assert::IsTrue (pane.RouteContentMouse (ev));
                ev.kind = DxuiMouseEventKind::Up;
                (void) pane.RouteContentMouse (ev);
            }

            Assert::IsTrue   (pane.GetNavigator().GetZoom().GetState().view == dragged, L"the timeline is zoomed to the region");
            Assert::IsTrue   (pane.GetNavigator().GetRegion() == dragged);
            window.FocusControl (timeline);
            Assert::IsTrue   (window.OnKey (escape));
            Assert::IsFalse  (pane.GetNavigator().GetRegion().has_value(), L"Escape clears the region");
            Assert::AreEqual ((size_t) 2, host.commands.size(), L"with no build");

            //  A move back or forward doesn't start a build.
            Assert::IsTrue (pane.GetNavigator().GoBack());
            Assert::IsTrue (pane.GetNavigator().GetLists().byOpcode->historyRange == CycleRange (from, to), L"the view's profile, as it was built");
            Assert::IsTrue (pane.GetNavigator().GoBack());
            Assert::IsTrue (pane.GetNavigator().GetLists().byOpcode->historyRange == CycleRange (0, 600 * kFrame), L"the whole profile");
            Assert::IsTrue (pane.GetNavigator().GoForward() && pane.GetNavigator().GoForward());
            Assert::IsTrue (pane.GetNavigator().GetZoom().GetState().view == dragged);
            Assert::AreEqual ((size_t) 2, host.commands.size(), L"no build to move back and forward");

            //  A middle-button drag pans the zoomed timeline, one state for
            //  all of it.
            ev.kind          = DxuiMouseEventKind::Down;
            ev.button        = DxuiMouseButton::Middle;
            ev.positionDip.x = bounds.left + 20;
            Assert::IsTrue (window.OnMouse (ev));
            ev.kind          = DxuiMouseEventKind::Move;
            ev.positionDip.x = bounds.left + 60;
            Assert::IsTrue (window.OnMouse (ev));
            ev.positionDip.x = bounds.left + 80;
            Assert::IsTrue (window.OnMouse (ev));
            ev.kind          = DxuiMouseEventKind::Up;
            Assert::IsTrue (window.OnMouse (ev));

            panned = *pane.GetNavigator().GetZoom().GetState().view;
            Assert::IsTrue   (panned.first < dragged.first, L"the timeline moved right with the pointer");
            Assert::AreEqual (dragged.second - dragged.first, panned.second - panned.first);
            Assert::IsTrue   (window.GetFocused() == timeline, L"the press on the timeline focused it");
            Assert::IsTrue   (window.OnKey (left));
            Assert::IsTrue   (pane.GetNavigator().GetZoom().GetState().view == panned, L"Left moves the cursor");
            Assert::IsTrue   (pane.GetNavigator().GoBack());
            Assert::IsTrue   (pane.GetNavigator().GetZoom().GetState().view == dragged, L"the drag's pan is one step back");

            //  The build in the next snapshot, already taken, is passed over.
            snapshot = std::make_shared<DebuggerViewSnapshot> (*snapshot);
            window.TakeSnapshot (snapshot);
            Assert::IsTrue (pane.GetNavigator().GetZoom().CanGoBack(), L"the stack is the same after the same build again");

            //  A click outside a region clears it, and one inside doesn't.
            ev.button = DxuiMouseButton::Left;

            for (int x : { 200, 100 })
            {
                ev.kind          = DxuiMouseEventKind::Down;
                ev.positionDip.x = bounds.left + 50;
                (void) pane.RouteContentMouse (ev);
                ev.kind          = DxuiMouseEventKind::Move;
                ev.positionDip.x = bounds.left + 150;
                (void) pane.RouteContentMouse (ev);
                ev.kind          = DxuiMouseEventKind::Up;
                (void) pane.RouteContentMouse (ev);
                Assert::IsTrue (pane.GetNavigator().GetRegion().has_value());

                ev.kind          = DxuiMouseEventKind::Down;
                ev.positionDip.x = bounds.left + x;
                (void) pane.RouteContentMouse (ev);
                ev.kind          = DxuiMouseEventKind::Up;
                (void) pane.RouteContentMouse (ev);
                Assert::AreEqual (x == 100, pane.GetNavigator().GetRegion().has_value());
            }
        }


        //  Shift+Right on the timeline selects a region from the cursor, whose
        //  profile is built once the key rests; the lists' routines have the
        //  colors they have on the timeline. The timeline's profile and the
        //  region's are built one after the other.
        TEST_METHOD (TheProfilersRegionIsSelectedFromTheKeyboard)
        {
            constexpr int64_t                 kFrame   = (int64_t) RoutineProfile::kCyclesPerFrame;
            constexpr int64_t                 kSettled = 1000;
            CassoTheme                        theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost                 host;
            ToolWindow                        window   (theme, host);
            DxuiDpiScaler                     scaler;
            auto                              snapshot = std::make_shared<DebuggerViewSnapshot>();
            ProfileTimeline                 * timeline = nullptr;
            DxuiKeyEvent                      right    = { DxuiKeyEventKind::Down, VK_RIGHT, false, true, false, false };
            DxuiKeyEvent                      enter    = { DxuiKeyEventKind::Down, VK_RETURN, false, false, false, false };
            std::optional<ProfileZoom::Range> region;
            int                               i        = 0;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            (void) window.GetDockSite()->EditPaneLayout().DockBack (DebuggerLayout::kProfiler);
            window.ShowPane (DebuggerLayout::kProfiler);
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            ProfilerPane & pane = window.GetProfilerPane();

            for (IDxuiControl * control : pane.GetControls())
            {
                timeline = (timeline != nullptr) ? timeline : dynamic_cast<ProfileTimeline *> (control);
            }

            Assert::IsNotNull (timeline);

            snapshot->isPaused              = true;
            snapshot->history.hasHistory    = true;
            snapshot->history.cycle         = 600 * kFrame;
            snapshot->profile               = MakeRoutineProfile();
            snapshot->profile->historyRange = CycleRange (0, 600 * kFrame);
            snapshot->profile->frames       = { { 0, { { 2, 1000 }, { 0, 3000 } }, 30, 600 } };
            snapshot->profile->historyBuild = 1;
            window.TakeSnapshot (snapshot);
            host.commands.clear();

            window.FocusControl (timeline);

            for (i = 0; i < 10; i++)
            {
                Assert::IsTrue (window.OnKey (right));
            }

            region = pane.GetNavigator().GetRegion();
            Assert::IsTrue   (region == ProfileZoom::Range (300 * kFrame, 360 * kFrame), L"ten steps of a hundredth, from the middle");
            Assert::IsTrue   (host.commands.empty(), L"no build while the key is down");
            Assert::IsFalse  (pane.Tick ((int64_t) GetTickCount64() + kSettled));
            Assert::AreEqual ((size_t) 1, host.commands.size());
            Assert::AreEqual (std::format ("PROFILE HISTORY CYCLES {} {}", region->first, region->second), host.commands[0]);

            //  In the region FILL is the hottest, and it is in the color of the
            //  timeline's second routine.
            snapshot                        = std::make_shared<DebuggerViewSnapshot> (*snapshot);
            snapshot->profile->historyRange = CycleRange (region->first, region->second);
            snapshot->profile->historyBuild = 2;
            snapshot->profile->routines     = { { 0x6100, RoutineKind::Call, "FILL", 70, 70, 2 }, { 0, RoutineKind::Top, "", 30, 100, 0 } };
            snapshot->profile->tree         = { { 1, 0, 30, 100, 0 }, { 0, 1, 70, 70, 2 } };
            snapshot->profile->frames.clear();
            window.TakeSnapshot (snapshot);

            const std::vector<ProfileRoutineEntry>  & routines = pane.GetNavigator().GetLists().byOpcode->routines;

            Assert::AreEqual ((size_t) 2, routines.size(), L"the lists are of the region");
            Assert::AreEqual ((size_t) 1, routines[0].colorIndex.value(), L"FILL in the region");
            Assert::AreEqual ((size_t) 2, routines[1].colorIndex.value(), L"Top level in the region");

            //  The zoom's profile is the region's, which is built already.
            Assert::IsTrue   (window.OnKey (enter));
            Assert::IsTrue   (pane.GetNavigator().GetZoom().GetState().view == region, L"Enter zooms to it");
            Assert::AreEqual ((size_t) 1, host.commands.size());
            Assert::AreEqual ((size_t) 1, pane.GetNavigator().GetLists().byOpcode->routines[0].colorIndex.value(), L"in the same color zoomed in");

            //  Back at the whole period, with the region the lists are of.
            Assert::IsTrue   (pane.GetNavigator().GoBack());
            Assert::IsTrue   (pane.GetNavigator().GetRegion() == region);
            Assert::AreEqual ((size_t) 2, pane.GetNavigator().GetLists().byOpcode->routines.size());
            Assert::AreEqual ((size_t) 1, host.commands.size());

            Assert::IsTrue   (pane.GetNavigator().ClearRegion());
            Assert::AreEqual ((size_t) 4, pane.GetNavigator().GetLists().byOpcode->routines.size(), L"the lists are of the timeline's cycles again");
        }


        //  A routine that is hot only in a zoomed view has the next color, and
        //  the ones already in color have the same as before the zoom.
        TEST_METHOD (ARoutinesColorIsTheSameInEveryView)
        {
            ProfileColors                     colors;
            std::vector<ProfileRoutineEntry>  whole;
            std::vector<ProfileRoutineEntry>  zoomed;



            for (Word i = 0; i < 12; i++)
            {
                whole.push_back ({ (Word) (0x1000 + i), RoutineKind::Call, "", 100u - i, 100u - i, 1 });
            }

            zoomed = { whole[10], whole[3] };
            colors.Add   (whole);
            colors.Apply (whole);
            Assert::IsTrue   (whole[7].isColored);
            Assert::IsFalse  (whole[10].isColored);

            colors.Add   (zoomed);
            colors.Apply (zoomed);
            colors.Apply (whole);
            Assert::AreEqual ((size_t) 3, *ProfileTimeline::GetColorIndex (zoomed[1], 1));
            Assert::AreEqual ((size_t) 10, *ProfileTimeline::GetColorIndex (zoomed[0], 0));
            Assert::IsTrue   (whole[10].isColored, L"in color in the whole period too, from then on");
            Assert::IsFalse  (ProfileTimeline::GetColorIndex (whole[11], 11).has_value());
        }


        //  Ctrl+wheel over the flame graph zooms the graph, with no build and
        //  the timeline as it was, and is a step for back and forward.
        TEST_METHOD (CtrlWheelOverTheFlameGraphZoomsTheGraph)
        {
            constexpr int64_t     kFrame   = (int64_t) RoutineProfile::kCyclesPerFrame;
            CassoTheme            theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost     host;
            ToolWindow            window   (theme, host);
            DxuiDpiScaler         scaler;
            auto                  snapshot = std::make_shared<DebuggerViewSnapshot>();
            FlameGraphView      * graph    = nullptr;
            DxuiMouseEvent        wheel;
            DxuiMouseEvent        drag;
            FlameGraphView::View  zoomed;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            (void) window.GetDockSite()->EditPaneLayout().DockBack (DebuggerLayout::kProfiler);
            window.ShowPane (DebuggerLayout::kProfiler);

            ProfilerPane & pane = window.GetProfilerPane();

            pane.SetView (ProfileRows::View::Flame);
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            snapshot->isPaused              = true;
            snapshot->history.hasHistory    = true;
            snapshot->history.cycle         = 600 * kFrame;
            snapshot->profile               = MakeRoutineProfile();
            snapshot->profile->historyRange = CycleRange (0, 600 * kFrame);
            snapshot->profile->historyBuild = 1;
            window.TakeSnapshot (snapshot);
            host.commands.clear();

            for (IDxuiControl * control : pane.GetControls())
            {
                graph = (graph != nullptr) ? graph : dynamic_cast<FlameGraphView *> (control);
            }

            Assert::IsNotNull (graph);

            wheel.kind        = DxuiMouseEventKind::Wheel;
            wheel.ctrl        = true;
            wheel.wheelDelta  = 2.0f;
            wheel.positionDip = POINT { graph->GetBounds().left + 100, graph->GetBounds().top + 5 };

            Assert::IsTrue  (window.OnMouse (wheel));
            zoomed = graph->GetView();
            Assert::IsTrue  (zoomed != FlameGraphView::kWholeView, L"the graph zoomed in");
            Assert::IsFalse (pane.GetNavigator().GetZoom().GetState().view.has_value(), L"and the timeline did not");
            Assert::IsTrue  (host.commands.empty(), L"with no build");

            Assert::IsTrue  (pane.GetNavigator().GoBack());
            Assert::IsTrue  (graph->GetView() == FlameGraphView::kWholeView);
            Assert::IsTrue  (pane.GetNavigator().GoForward());
            Assert::IsTrue  (graph->GetView() == zoomed);

            //  A drag pans the zoomed graph, to its edge at most, and doesn't
            //  select a bar.
            drag.kind        = DxuiMouseEventKind::Down;
            drag.button      = DxuiMouseButton::Left;
            drag.positionDip = wheel.positionDip;
            Assert::IsTrue  (window.OnMouse (drag));
            drag.kind          = DxuiMouseEventKind::Move;
            drag.positionDip.x -= 60;
            Assert::IsTrue  (window.OnMouse (drag));
            drag.kind = DxuiMouseEventKind::Up;
            Assert::IsTrue  (window.OnMouse (drag));
            Assert::IsTrue  (graph->GetView().first > zoomed.first, L"the drag panned it");
            Assert::IsFalse (graph->GetSelected().has_value(), L"and selected nothing");
            Assert::IsTrue  (pane.GetNavigator().GoBack());
            Assert::IsTrue  (graph->GetView() == zoomed);

            //  The press focused the graph, so the zoom keys are its.
            Assert::IsTrue  (pane.ResetContentZoom(), L"Ctrl+0");
            Assert::IsTrue  (graph->GetView() == FlameGraphView::kWholeView);
            Assert::IsTrue  (pane.ZoomContent (2.0f, std::nullopt), L"Ctrl+Plus");
            Assert::IsTrue  (graph->GetView().first > 0.0 && graph->GetView().second < 1.0, L"around the middle");
            Assert::IsFalse (pane.GetNavigator().GetZoom().GetState().view.has_value());

            zoomed = graph->GetView();
            Assert::IsTrue  (pane.GetNavigator().PanFlame (1.0f), L"Shift+Right");
            Assert::IsTrue  (graph->GetView().first > zoomed.first);

            window.FocusControl (pane.GetLists().front());
            zoomed = graph->GetView();
            Assert::IsTrue  (pane.ZoomContent (1.0f, std::nullopt), L"Ctrl+Plus with the focus elsewhere in the pane");
            Assert::IsTrue  (graph->GetView() == zoomed);
            Assert::IsTrue  (pane.GetNavigator().GetZoom().GetState().view.has_value(), L"zooms the timeline");
        }


        //  After a period is chosen, the profile on screen is dimmed until that
        //  period's arrives, and a build of the period before it, ending
        //  late, isn't displayed under the new label.
        TEST_METHOD (AChosenPeriodsProfileReplacesOnlyByItsBuild)
        {
            constexpr uint64_t  kCycle   = 100'000'000;
            CassoTheme          theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            ToolWindow          window   (theme, host);
            DxuiDpiScaler       scaler;
            auto                snapshot = std::make_shared<DebuggerViewSnapshot>();
            auto                take     = [&] (double seconds, uint64_t build, std::optional<double> progress)
            {
                snapshot                        = std::make_shared<DebuggerViewSnapshot> (*snapshot);
                snapshot->profile->historyRange = CycleRange (kCycle - (uint64_t) (seconds * HistoryStatus::kCyclesPerSecond), kCycle);
                snapshot->profile->historyBuild = build;
                snapshot->profileProgress       = progress;
                window.TakeSnapshot (snapshot);
            };



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            (void) window.GetDockSite()->EditPaneLayout().DockBack (DebuggerLayout::kProfiler);
            window.ShowPane (DebuggerLayout::kProfiler);
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            ProfilerPane & pane = window.GetProfilerPane();

            snapshot->isPaused           = true;
            snapshot->history.hasHistory = true;
            snapshot->history.cycle      = kCycle;
            snapshot->profile            = MakeRoutineProfile();
            take (5.0, 1, std::nullopt);
            Assert::IsFalse (pane.IsPeriodDue());

            pane.ChoosePeriod (2);
            Assert::IsTrue  (pane.IsPeriodDue(), L"the 5 second profile is dimmed");

            take (10.0, 2, 0.5);
            Assert::IsTrue  (pane.IsPeriodDue(), L"a build of another period");
            Assert::IsTrue  (pane.GetNavigator().GetLists().byOpcode->historyBuild == 1, L"isn't displayed");

            take (60.0, 3, std::nullopt);
            Assert::IsFalse (pane.IsPeriodDue());
            Assert::IsTrue  (pane.GetNavigator().GetLists().byOpcode->historyBuild == 3);
        }


        //  Symbols loaded after a profile was taken appear in it.
        TEST_METHOD (SymbolsLoadedLaterLabelTheProfile)
        {
            CassoTheme         theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost  host;
            ToolWindow         window   (theme, host);
            DxuiDpiScaler      scaler;
            auto               symbols  = std::make_shared<SymbolTable>();
            auto               state    = std::make_shared<DebuggerViewSnapshot::SymbolsState>();
            auto               snapshot = std::make_shared<DebuggerViewSnapshot>();



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            (void) window.GetDockSite()->EditPaneLayout().DockBack (DebuggerLayout::kProfiler);
            window.ShowPane (DebuggerLayout::kProfiler);

            ProfilerPane & pane = window.GetProfilerPane();

            snapshot->isPaused              = true;
            snapshot->profile               = MakeRoutineProfile();
            snapshot->profile->historyRange = CycleRange (0, 1'000'000);
            snapshot->profile->historyBuild = 1;
            snapshot->profile->topAddresses = { { 0x0305, "", 100 } };
            window.TakeSnapshot (snapshot);

            size_t  index   = pane.GetNavigator().GetLists().byOpcode->routines.size() - 1;
            Word    address = pane.GetNavigator().GetLists().byOpcode->routines[index].address;

            symbols->Add (SymbolTableId::Main, "MYCODE", address);
            symbols->Add (SymbolTableId::User, "MYLOOP", 0x0300);

            snapshot          = std::make_shared<DebuggerViewSnapshot> (*snapshot);
            state->lookup     = symbols;
            snapshot->symbols = state;
            window.TakeSnapshot (snapshot);

            Assert::AreEqual (std::string ("MYCODE"),    pane.GetNavigator().GetLists().byOpcode->routines[index].symbol);
            Assert::AreEqual (std::string ("MYLOOP+$5"), pane.GetNavigator().GetLists().byOpcode->topAddresses[0].symbol);
        }


        //  A row with no color in the timeline starts its text where the rows
        //  beside it with one do, so the call tree's indents are by depth.
        TEST_METHOD (EveryCallTreeRowHasRoomForASwatch)
        {
            for (ProfileRows::View view : { ProfileRows::View::Tree, ProfileRows::View::Routines })
            {
                for (const std::vector<DxuiListView::Cell> & row : ProfileRows::GetCells (MakeRoutineProfile(), view, false, nullptr))
                {
                    Assert::IsTrue (row[0].hasSwatchSpace, row[0].text.c_str());
                }
            }
        }


        //  Ctrl+wheel anywhere in the profiler zooms its timeline rather than
        //  the panes' text, not only over the timeline, and Ctrl+Plus and
        //  Ctrl+0 zoom it while the pane has the focus.
        TEST_METHOD (CtrlWheelAnywhereInTheProfilerZoomsItsTimeline)
        {
            constexpr int64_t   kFrame   = (int64_t) RoutineProfile::kCyclesPerFrame;
            CassoTheme          theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            ToolWindow          window   (theme, host);
            DxuiDpiScaler       scaler;
            auto                snapshot = std::make_shared<DebuggerViewSnapshot>();
            DxuiListView      * list     = nullptr;
            DxuiMouseEvent      wheel;
            DxuiKeyEvent        plus     = { DxuiKeyEventKind::Down, VK_OEM_PLUS, false, false, true, false };
            DxuiKeyEvent        zero     = { DxuiKeyEventKind::Down, '0',         false, false, true, false };
            RECT                bounds   = {};
            float               zoom     = 0.0f;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            (void) window.GetDockSite()->EditPaneLayout().DockBack (DebuggerLayout::kProfiler);
            window.ShowPane (DebuggerLayout::kProfiler);
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            ProfilerPane & pane = window.GetProfilerPane();

            snapshot->isPaused              = true;
            snapshot->history.hasHistory    = true;
            snapshot->history.cycle         = 600 * kFrame;
            snapshot->profile               = ProfileData();
            snapshot->profile->historyRange = CycleRange (0, 600 * kFrame);
            snapshot->profile->historyBuild = 1;
            window.TakeSnapshot (snapshot);

            list   = pane.GetLists().front();
            bounds = list->GetBounds();
            zoom   = window.GetTextZoom();

            Assert::IsTrue  (list->IsVisible() && bounds.bottom > bounds.top, L"the routines are listed under the timeline");

            wheel.kind        = DxuiMouseEventKind::Wheel;
            wheel.ctrl        = true;
            wheel.wheelDelta  = 1.0f;
            wheel.positionDip = POINT { (bounds.left + bounds.right) / 2, (bounds.top + bounds.bottom) / 2 };

            Assert::IsTrue   (window.OnMouse (wheel));
            Assert::IsTrue   (pane.GetNavigator().GetZoom().GetState().view.has_value(), L"over the list, the timeline zoomed in");
            Assert::AreEqual (zoom, window.GetTextZoom(), L"and the text did not");

            window.FocusControl (list);
            Assert::IsTrue   (window.OnKey (zero));
            Assert::IsFalse  (pane.GetNavigator().GetZoom().GetState().view.has_value(), L"Ctrl+0 zooms back out to the whole profile");

            Assert::IsTrue   (window.OnKey (plus));
            Assert::IsTrue   (pane.GetNavigator().GetZoom().GetState().view.has_value(), L"Ctrl+Plus zoomed the timeline in");
            Assert::AreEqual (zoom, window.GetTextZoom(), L"and not the text");
        }


        //  Ctrl+wheel anywhere in the serial log zooms its graph, as its Zoom
        //  in and Zoom out do, rather than sizing the panes' text.
        TEST_METHOD (CtrlWheelAnywhereInTheSerialLogZoomsItsGraph)
        {
            CassoTheme           theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost    host;
            ToolWindow           window (theme, host);
            DxuiDpiScaler        scaler;
            CommLogController  * serial = nullptr;
            DxuiMouseEvent       wheel;
            RECT                 bounds = {};
            float                zoom   = 0.0f;
            uint64_t             whole  = 0;
            DebugLogDeltas       deltas;
            IoLogDelta           delta;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            window.ShowPane (DebuggerLayout::kSerialLog);
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            serial = dynamic_cast<CommLogController *> (window.FindPaneForTest (DebuggerLayout::kSerialLog));
            Assert::IsNotNull (serial, L"the window has a serial log");

            bounds = serial->GetLists().front()->GetBounds();
            zoom   = window.GetTextZoom();

            Assert::IsTrue (serial->GetLists().front()->IsVisible() && bounds.bottom > bounds.top, L"the serial log is open and laid out");

            for (uint64_t cycle : { 1'000, 1'000'000 })
            {
                IoLogRow  row;

                row.position    = cycle;
                row.cycle       = cycle;
                row.event.cycle = cycle;
                row.event.kind  = IoEventKind::SerialSent;
                delta.newer.push_back (row);
            }

            deltas.GetIo (DebugLogKind::Serial).push_back (delta);
            serial->ApplyLogDeltas (deltas, true);
            whole = serial->GetSpan();

            wheel.kind        = DxuiMouseEventKind::Wheel;
            wheel.ctrl        = true;
            wheel.wheelDelta  = 1.0f;
            wheel.positionDip = POINT { (bounds.left + bounds.right) / 2, (bounds.top + bounds.bottom) / 2 };

            Assert::IsTrue   (window.OnMouse (wheel));
            Assert::AreEqual ((double) whole / 2.0, (double) serial->GetSpan(), 1.0, L"over the list, the graph zoomed in");
            Assert::AreEqual (zoom, window.GetTextZoom(), L"and the text did not");

            wheel.wheelDelta = -1.0f;
            Assert::IsTrue   (window.OnMouse (wheel));
            Assert::AreEqual (whole, serial->GetSpan(), L"and back out");
        }


        //  In the default layout each log opens tall enough for its headings
        //  and several rows, and the panes under it keep a few of theirs.
        static void AssertLogHasRoom (const wchar_t * log)
        {
            static constexpr int  s_kRows = 5;

            CassoTheme           theme  = CassoTheme::MakeSkeuomorphic();
            DxuiDpiScaler        scaler;
            QuietDebuggerHost    host;
            ToolWindow           window (theme, host);
            DxuiListView       * list   = nullptr;
            RECT                 bounds = {};
            RECT                 under  = {};



            scaler.SetDpi (96);

            window.OnCreate();
            window.Layout   (RECT { 0, 0, 1400, 900 }, scaler);
            window.ShowPane (log);
            window.Layout   (RECT { 0, 0, 1400, 900 }, scaler);

            list   = window.FindPaneForTest (log)->GetLists().front();
            bounds = list->GetBounds();
            under  = window.FindPaneForTest (DebuggerLayout::kBreakpoints)->GetContent()->GetBounds();

            Assert::IsTrue (list->IsVisible(), log);
            Assert::IsTrue (bounds.bottom - bounds.top >= list->GetHeaderHeightPx() + s_kRows * list->GetRowHeightDip(), log);
            Assert::IsTrue (under.bottom - under.top >= 2 * list->GetRowHeightDip(), std::format (L"the pane under the {}", log).c_str());
        }


        TEST_METHOD (TheDiskLogOpensTallEnoughForSeveralRows)   { AssertLogHasRoom (DebuggerLayout::kDiskLog); }
        TEST_METHOD (TheInputLogOpensTallEnoughForSeveralRows)  { AssertLogHasRoom (DebuggerLayout::kInputLog); }
        TEST_METHOD (TheVideoLogOpensTallEnoughForSeveralRows)  { AssertLogHasRoom (DebuggerLayout::kVideoLog); }
        TEST_METHOD (TheSerialLogOpensTallEnoughForSeveralRows) { AssertLogHasRoom (DebuggerLayout::kSerialLog); }
        TEST_METHOD (TheDeviceLogOpensTallEnoughForSeveralRows) { AssertLogHasRoom (DebuggerLayout::kDeviceLog); }


        //  The view drop-down lists the views most used first.
        TEST_METHOD (TheProfilerViewsAreListedMostUsedFirst)
        {
            std::vector<std::wstring>  labels;
            int                        view   = 0;



            for (view = 0; view < ProfileRows::kViewCount; view++)
            {
                labels.push_back (ProfileRows::GetViewLabel ((ProfileRows::View) view));
            }

            Assert::IsTrue (labels == std::vector<std::wstring> { L"Routines", L"Call tree", L"Flame graph", L"Addresses", L"Opcodes" });
        }



        //  A profile of Top level calling DRAW, which calls PLOT twice as hot
        //  as FILL.
        static ProfileData MakeRoutineProfile()
        {
            ProfileData  profile;



            profile.isOn         = true;
            profile.instructions = 50;
            profile.cycles       = 100;
            profile.routines     = { { 0x6000, RoutineKind::Call, "PLOT", 40, 40, 8 }, { 0x6100, RoutineKind::Call, "FILL", 20, 20, 2 },
                                     { 0, RoutineKind::Top, "", 30, 100, 0 }, { 0x6200, RoutineKind::Call, "DRAW", 10, 70, 1 } };
            profile.tree         = { { 2, 0, 30, 100, 0 }, { 3, 1, 10, 70, 1 }, { 0, 2, 40, 40, 8 }, { 1, 2, 20, 20, 2 } };
            profile.frames       = { { 9, { { 2, 1000 }, { 0, 3000 } }, 30 } };
            return profile;
        }



        TEST_METHOD (TheRoutinesAndTheTreeListEachRoutineAndGoToIt)
        {
            ProfileData                                   profile = MakeRoutineProfile();
            std::vector<std::vector<DxuiListView::Cell>>  cells;



            cells = ProfileRows::GetCells (profile, ProfileRows::View::Routines, true);
            Assert::AreEqual ((size_t) 4, cells.size());
            Assert::AreEqual (std::wstring (L"PLOT"),  cells[0][0].text);
            Assert::AreEqual (std::wstring (L"40.0%"), cells[0][2].text);
            Assert::AreEqual (std::wstring (L"5"),     cells[0][6].text, L"40 cycles over 8 calls");
            Assert::AreEqual (std::wstring (L"-"),     cells[2][6].text, L"Top level is never called");
            Assert::AreEqual (FlameGraphView::GetRoutineColor (0), cells[0][0].swatch, L"PLOT's swatch is its timeline color");
            Assert::AreEqual (FlameGraphView::GetRoutineColor (2), cells[2][0].swatch, L"and Top level's");

            cells = ProfileRows::GetCells (profile, ProfileRows::View::Tree, true);
            Assert::AreEqual (std::wstring (L"Top level"),  cells[0][0].text);
            Assert::AreEqual (std::wstring (L"    PLOT"),   cells[2][0].text, L"two levels in");
            Assert::AreEqual (std::wstring (L"70.0%"),      cells[1][3].text);
            Assert::AreEqual (FlameGraphView::GetRoutineColor (2), cells[0][0].swatch, L"each node in its routine's color");
            Assert::AreEqual (FlameGraphView::GetRoutineColor (0), cells[2][0].swatch);

            Assert::AreEqual ((Word) 0x6000, ProfileRows::GetRowAddress (profile, ProfileRows::View::Routines, 0).value_or (DebugAddress()).GetAddress());
            Assert::AreEqual ((Word) 0x6200, ProfileRows::GetRowAddress (profile, ProfileRows::View::Tree, 1).value_or (DebugAddress()).GetAddress());
            Assert::IsFalse  (ProfileRows::GetRowAddress (profile, ProfileRows::View::Tree, 0).has_value(), L"Top level has no code to go to");
            Assert::IsFalse  (ProfileRows::GetRowAddress (profile, ProfileRows::View::Routines, 9).has_value(), L"past the last row");
        }



        //  Each bar is as wide as its total's share of its caller's; zoomed,
        //  the routine spans the width under its callers.
        //  Each view opens sorted the way it is most read: the routines by
        //  self, the call tree by total, most first; any column sorts both
        //  ways, by number or by name.
        TEST_METHOD (TheProfilerListSortsByAnyColumn)
        {
            using View = ProfileRows::View;

            ProfileData  profile = MakeRoutineProfile();
            auto         sort    = ProfileRows::GetDefaultSort (View::Routines);



            Assert::AreEqual (1, sort.column, L"Self");
            Assert::IsTrue   (sort.descending);
            Assert::AreEqual (2, ProfileRows::GetDefaultSort (View::Tree).column, L"the call tree by Total");
            Assert::IsTrue   (ProfileRows::GetOrder (profile, View::Routines, 3, true)  == std::vector<size_t> { 2, 3, 0, 1 }, L"Top level, DRAW, PLOT, FILL");
            Assert::IsTrue   (ProfileRows::GetOrder (profile, View::Routines, 1, true)  == std::vector<size_t> { 0, 2, 1, 3 }, L"by self");
            Assert::IsTrue   (ProfileRows::GetOrder (profile, View::Routines, 1, false) == std::vector<size_t> { 3, 1, 2, 0 }, L"by self, least first");
            Assert::IsTrue   (ProfileRows::GetOrder (profile, View::Routines, 0, false) == std::vector<size_t> { 3, 1, 0, 2 }, L"by name, ignoring case");

            Assert::AreEqual (3, ProfileRows::GetDefaultSort (View::Opcodes).column,   L"Cycles");
            Assert::AreEqual (2, ProfileRows::GetDefaultSort (View::Addresses).column, L"Cycles");
        }


        //  The call tree sorts each routine's callees among themselves, so
        //  every routine stays under its caller.
        TEST_METHOD (TheCallTreeSortsCalleesUnderTheirCaller)
        {
            using View = ProfileRows::View;

            ProfileData  profile = MakeRoutineProfile();



            Assert::IsTrue (ProfileRows::GetOrder (profile, View::Tree, 2, true)  == std::vector<size_t> { 0, 1, 2, 3 }, L"by total: PLOT before FILL");
            Assert::IsTrue (ProfileRows::GetOrder (profile, View::Tree, 1, false) == std::vector<size_t> { 0, 1, 3, 2 }, L"by self, least first: FILL before PLOT, both under DRAW");
        }


        //  A routine's row has Add symbol here..., which adds a symbol at the
        //  routine's address; Top level has no address, so its row doesn't
        //  have the item.
        TEST_METHOD (AProfilerRowsMenuAddsASymbolAtItsRoutine)
        {
            CassoTheme                     theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost              host;
            ToolWindow                     window   (theme, host);
            DxuiDpiScaler                  scaler;
            auto                           snapshot = std::make_shared<DebuggerViewSnapshot>();
            PaneMenuItems                  top;
            PaneMenuItems                  plot;
            const std::function<void()>  * add      = nullptr;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            snapshot->profile = MakeRoutineProfile();
            window.TakeSnapshot (snapshot);

            //  Sorted by self: PLOT, then Top level.
            window.GetProfilerPane().AddMenuItems (window.GetProfilerPane().GetList(), 1, top);
            window.GetProfilerPane().AddMenuItems (window.GetProfilerPane().GetList(), 0, plot);

            for (const auto & [label, run] : plot)
            {
                add = (label == L"Add symbol here...") ? &run : add;
            }

            Assert::IsTrue    (std::ranges::none_of (top, [] (const auto & item) { return item.first == L"Add symbol here..."; }), L"Top level has no address");
            Assert::IsNotNull (add, L"PLOT's row has it");

            window.typed = L"DRAWLINE";
            (*add)();

            Assert::IsFalse (host.commands.empty());
            Assert::AreEqual (std::string ("SYM DRAWLINE = 6000"), host.commands.back());
        }


        //  A click on a bar selects its routine and moves the disassembly to
        //  it; a double-click zooms to it.
        TEST_METHOD (AClickOnAFlameBarSelectsItsRoutineAndADoubleClickZooms)
        {
            FlameGraphView                  flame;
            DxuiDpiScaler                   scaler;
            DxuiMouseEvent                  click;
            std::optional<Word>             activated;
            std::optional<size_t>           selected;
            std::optional<size_t>           zoomed;
            const FlameGraphView::Bar     * plot     = nullptr;



            scaler.SetDpi (96);
            flame.SetData       (MakeRoutineProfile());
            flame.Layout        (RECT { 0, 0, 1000, 200 }, scaler);
            flame.SetOnActivate ([&] (const DebugAddress & at) { activated = at.GetAddress(); });
            flame.SetOnSelect   ([&] (size_t routine)  { selected  = routine; });
            flame.SetOnZoom     ([&] (size_t node)     { zoomed    = node; });

            for (const FlameGraphView::Bar & bar : flame.GetBars())
            {
                plot = (bar.node == 2) ? &bar : plot;
            }

            Assert::IsNotNull (plot, L"PLOT's bar");

            click.kind        = DxuiMouseEventKind::Up;
            click.button      = DxuiMouseButton::Left;
            click.positionDip = POINT { (LONG) (plot->x + plot->width / 2.0f), (LONG) (plot->row * FlameGraphView::kRowDip + FlameGraphView::kRowDip / 2) };

            Assert::IsTrue   (flame.OnMouse (click));
            Assert::AreEqual ((size_t) 2,      flame.GetSelected().value_or (99), L"PLOT's node is selected");
            Assert::AreEqual ((size_t) 0,      selected.value_or (99),            L"PLOT is routine 0");
            Assert::AreEqual ((Word) 0x6000,   activated.value_or (0),            L"the disassembly goes to PLOT");
            Assert::AreEqual ((size_t) 0,      flame.GetZoom(),                   L"a click does not zoom");
            Assert::IsFalse  (zoomed.has_value());

            Assert::IsTrue   (flame.OnMouse (click), L"the second click of a double-click");
            Assert::AreEqual ((size_t) 2,      flame.GetZoom(),       L"a double-click zooms to PLOT");
            Assert::AreEqual ((size_t) 2,      zoomed.value_or (99));
        }


        TEST_METHOD (TheFlameGraphLaysOutEachRoutineUnderItsCaller)
        {
            ProfileData                         profile = MakeRoutineProfile();
            std::vector<FlameGraphView::Bar>    bars    = FlameGraphView::LayoutBars (profile.tree, 0, 0.0f, 1000.0f);
            auto                                find    = [] (const std::vector<FlameGraphView::Bar> & all, size_t node)
            {
                return *std::ranges::find_if (all, [node] (const FlameGraphView::Bar & bar) { return bar.node == node; });
            };



            Assert::AreEqual ((size_t) 4, bars.size());
            Assert::AreEqual (700.0f, find (bars, 1).width, 0.01f, L"DRAW: 70 of 100");
            Assert::AreEqual (1,      find (bars, 1).row);
            Assert::AreEqual (400.0f, find (bars, 2).width, 0.01f, L"PLOT: 40 of 100");
            Assert::AreEqual (400.0f, find (bars, 3).x,     0.01f, L"FILL after PLOT");

            bars = FlameGraphView::LayoutBars (profile.tree, 1, 0.0f, 1000.0f);
            Assert::AreEqual (1000.0f, find (bars, 0).width, 0.01f, L"Top level above, full width");
            Assert::AreEqual (1000.0f, find (bars, 1).width, 0.01f, L"DRAW zoomed");
            Assert::AreEqual (571.43f, find (bars, 2).width, 0.01f, L"PLOT: 40 of DRAW's 70");
            Assert::AreEqual (2,       find (bars, 2).row);
        }



        //  The wheel's zoom widens the bars around the pointer: a bar too
        //  narrow to draw gets a width, one out of view is left out, and one
        //  partly in view is cut to it.
        TEST_METHOD (TheFlameGraphsViewWidensNarrowBars)
        {
            ProfileData                       profile;
            std::vector<FlameGraphView::Bar>  bars;
            FlameGraphView                    view;
            FlameGraphView::View              zoomed;
            DxuiDpiScaler                     scaler;
            auto                              find = [&bars] (size_t node) { return std::ranges::find_if (bars, [node] (const FlameGraphView::Bar & bar) { return bar.node == node; }); };



            profile.routines = { { 0, RoutineKind::Top }, { 0x0400, RoutineKind::Call }, { 0x0500, RoutineKind::Call } };
            profile.tree     = { { 0, 0, 100, 1'000'000, 0 }, { 1, 1, 0, 999'900, 1 }, { 2, 1, 0, 100, 1 } };

            bars = FlameGraphView::LayoutBars (profile.tree, 0, 0.0f, 1000.0f);
            Assert::IsTrue   (find (2) == bars.end(), L"a tenth of a pixel wide");

            bars = FlameGraphView::LayoutBars (profile.tree, 0, 0.0f, 1000.0f, { 0.999, 1.0 });
            Assert::IsTrue   (find (2) != bars.end());
            Assert::AreEqual (100.0f,  find (2)->width, 0.1f, L"a thousand times as wide");
            Assert::AreEqual (900.0f,  find (1)->width, 0.1f, L"cut to the view");
            Assert::AreEqual (0.0f,    find (1)->x,     0.1f);
            Assert::AreEqual (1000.0f, find (0)->width, 0.1f);

            bars = FlameGraphView::LayoutBars (profile.tree, 0, 0.0f, 1000.0f, { 0.0, 0.5 });
            Assert::IsTrue   (find (2) == bars.end(), L"out of view");

            scaler.SetDpi (96);
            view.Layout  (RECT { 0, 0, 1000, 200 }, scaler);
            view.SetData (profile);

            zoomed = view.ZoomAround (250, 0.5);
            Assert::AreEqual (0.125, zoomed.first,  1e-9, L"the place under the pointer stays under it");
            Assert::AreEqual (0.625, zoomed.second, 1e-9);

            view.SetView (zoomed);
            Assert::AreEqual (0.175, view.Pan (0.1).first, 1e-9);
            Assert::AreEqual (0.5,   view.Pan (9.0).first, 1e-9, L"no further than the edge");
            Assert::IsTrue   (view.ZoomAround (250, 100.0) == FlameGraphView::kWholeView);
        }



        //  A new profile's tree has another node order: the zoom stays on the
        //  routine it was on, under the same callers, wherever its node is
        //  now, and goes back to Top level when the routine is gone.
        TEST_METHOD (TheZoomFollowsItsRoutineIntoANewProfile)
        {
            ProfileData     profile  = MakeRoutineProfile();
            ProfileData     reordered;
            FlameGraphView  view;



            view.SetData (profile);
            view.SetZoom (2);

            reordered = profile;
            std::swap (reordered.tree[2], reordered.tree[3]);
            view.SetData (reordered);

            Assert::AreEqual ((size_t) 3, view.GetZoom(), L"the same routine, now node 3");

            reordered.tree.resize (2);
            view.SetData (reordered);

            Assert::AreEqual ((size_t) 0, view.GetZoom(), L"gone, so Top level");
        }



        //  The timeline spans a range of cycles: by default the frames', the
        //  newest at the right, at least RoutineProfile::kFrameCount frames
        //  wide; zoomed into a range, each frame in it is wider.
        TEST_METHOD (TheTimelineSpansARangeOfCycles)
        {
            constexpr int64_t     kFrame   = (int64_t) RoutineProfile::kCyclesPerFrame;
            ProfileTimeline       timeline;
            ProfileData           profile;
            ProfileFrameEntry     frame;
            DxuiDpiScaler         scaler;



            frame.shares = { { 0, 1000 } };
            frame.index  = 1000;
            profile.frames.push_back (frame);
            frame.index  = 1001;
            profile.frames.push_back (frame);

            scaler.SetDpi (96);
            timeline.SetData (profile);
            timeline.Layout  (RECT { 0, 0, 600, 40 }, scaler);

            Assert::AreEqual (1002 * kFrame,                                         timeline.GetView().second, L"the newest frame's end at the right");
            Assert::AreEqual ((1002 - (int64_t) RoutineProfile::kFrameCount) * kFrame, timeline.GetView().first,  L"a frame's slot wide each");
            Assert::AreEqual ((size_t) 1, timeline.FindFrameAt (POINT { 599, 20 }).value_or (99), L"the newest at the right edge");
            Assert::IsFalse  (timeline.FindFrameAt (POINT { 10, 20 }).has_value(), L"nothing before the first frame");

            timeline.SetView (1001 * kFrame, 1002 * kFrame);
            Assert::AreEqual ((size_t) 1, timeline.FindFrameAt (POINT { 10,  20 }).value_or (99), L"zoomed in, the second frame fills the timeline");
            Assert::AreEqual ((size_t) 1, timeline.FindFrameAt (POINT { 590, 20 }).value_or (99));
            Assert::AreEqual (1001 * kFrame + kFrame / 2, timeline.GetCycleAt (300), L"the middle is the middle of the frame");

            timeline.ResetView();
            Assert::AreEqual (1002 * kFrame, timeline.GetView().second);

            profile.historyRange = CycleRange { 0, 1 };
            timeline.SetData (profile);
            Assert::IsTrue   (timeline.GetView() == timeline.GetDataSpan(), L"a period of history fills it");
        }


        //  Zoomed in to frames of a few cycles, one short by part of an
        //  instruction is as tall as the others.
        TEST_METHOD (AFrameShortByPartOfAnInstructionIsFullHeight)
        {
            ProfileTimeline       timeline;
            ProfileData           profile;
            ProfileFrameEntry     frame;
            MockDxuiPainter       painter;
            MockDxuiTextRenderer  text;
            MockDxuiTheme         theme;
            DxuiDpiScaler         scaler;
            std::vector<float>    heights;



            profile.frameCycles = 17;

            for (uint64_t cycles : { 17, 15, 6 })
            {
                frame.shares = { { 0, cycles } };
                profile.frames.push_back (frame);
                frame.index++;
            }

            scaler.SetDpi (96);
            timeline.SetData (profile);
            timeline.SetView (0, 3 * 17);
            timeline.Layout  (RECT { 0, 0, 300, 40 }, scaler);
            timeline.Paint   (painter, text, theme);

            for (const RecordedPaintCall & call : painter.Calls())
            {
                if (call.argb == FlameGraphView::GetRoutineColor (0))
                {
                    heights.push_back (call.height);
                }
            }

            Assert::AreEqual ((size_t) 3, heights.size());
            Assert::AreEqual (40.0f, heights[0]);
            Assert::AreEqual (40.0f, heights[1], L"the instruction before it ran two cycles into it");
            Assert::IsTrue   (heights[2] < 20.0f, L"a frame with less counted in it is shorter");
        }


        //  With the pointer over the timeline, a line is drawn down it at the
        //  pointer, as the history timeline draws one; with the pointer
        //  gone, none is.
        TEST_METHOD (ALineIsDrawnAtThePointerOverTheTimeline)
        {
            ProfileTimeline       timeline;
            ProfileData           profile   = MakeRoutineProfile();
            MockDxuiPainter       painter;
            MockDxuiTextRenderer  text;
            MockDxuiTheme         theme;
            DxuiDpiScaler         scaler;
            auto                  findLine  = [&]
            {
                std::optional<float>  x;

                for (const RecordedPaintCall & call : painter.Calls())
                {
                    x = (call.argb == theme.PlayheadHoverLine()) ? std::optional<float> (call.x) : x;
                }

                return x;
            };



            scaler.SetDpi (96);
            timeline.SetData (profile);
            timeline.Layout  (RECT { 0, 0, 600, 40 }, scaler);

            Assert::IsTrue  (timeline.SetPointer (250), L"the line appears");
            timeline.Paint  (painter, text, theme);
            Assert::AreEqual (250.0f, findLine().value_or (-1.0f), L"at the pointer");

            Assert::IsFalse (timeline.SetPointer (250), L"nothing changed");
            Assert::IsTrue  (timeline.SetPointer (std::nullopt), L"the line goes");

            painter.Reset();
            timeline.Paint  (painter, text, theme);
            Assert::IsFalse (findLine().has_value());
        }


        //  The clicked bar is drawn in marching dashes, light and dark so one
        //  of them reads on any bar, and the clicked routine's other bars in a
        //  ring of the focus accent; the dashes march with time.
        TEST_METHOD (TheClickedBarMarchesAndItsRoutinesOtherBarsAreOutlined)
        {
            ProfileData                  profile  = MakeRoutineProfile();
            FlameGraphView               flame;
            DxuiDpiScaler                scaler;
            DxuiMouseEvent               click;
            MockDxuiPainter              painter;
            MockDxuiTextRenderer         text;
            MockDxuiTheme                theme;
            const FlameGraphView::Bar  * first    = nullptr;
            const FlameGraphView::Bar  * second   = nullptr;
            int                          light    = 0;
            int                          dark     = 0;
            int                          outlined = 0;



            //  PLOT is called from DRAW and from FILL.
            profile.tree = { { 2, 0, 30, 100, 0 }, { 3, 1, 10, 50, 1 }, { 0, 2, 40, 40, 4 }, { 1, 1, 10, 20, 2 }, { 0, 2, 10, 10, 4 } };

            scaler.SetDpi (96);
            flame.SetData (profile);
            flame.Layout  (RECT { 0, 0, 1000, 200 }, scaler);

            for (const FlameGraphView::Bar & bar : flame.GetBars())
            {
                first  = (bar.node == 2) ? &bar : first;
                second = (bar.node == 4) ? &bar : second;
            }

            Assert::IsNotNull (first);
            Assert::IsNotNull (second);

            click.kind        = DxuiMouseEventKind::Up;
            click.button      = DxuiMouseButton::Left;
            click.positionDip = POINT { (LONG) (first->x + first->width / 2.0f), (LONG) (first->row * FlameGraphView::kRowDip + FlameGraphView::kRowDip / 2) };

            Assert::IsTrue (flame.OnMouse (click));
            Assert::IsTrue (flame.Animate (1000), L"the dashes march while a bar is clicked");

            flame.Paint (painter, text, theme);

            for (const RecordedPaintCall & call : painter.Calls())
            {
                light    += (call.kind == RecordedPaintKind::DrawLine && call.argb == DxuiMarquee::kLightArgb) ? 1 : 0;
                dark     += (call.kind == RecordedPaintKind::DrawLine && call.argb == DxuiMarquee::kDarkArgb)  ? 1 : 0;
                outlined += (call.kind == RecordedPaintKind::OutlineRect && std::abs (call.x - second->x) < 6.0f) ? 1 : 0;
            }

            Assert::IsTrue   (light > 0 && dark > 0, L"dashes in both colors");
            Assert::AreEqual (2, outlined, L"PLOT's other bar has a ring and a line inside it");
            Assert::IsTrue   (std::ranges::any_of (painter.Calls(), [] (const RecordedPaintCall & call) { return call.kind == RecordedPaintKind::OutlineRect && call.argb == FlameGraphView::kOtherRingArgb; }),
                              L"the ring is white");
            Assert::AreNotEqual (DxuiMarquee::GetPhasePx (4.0f, 0), DxuiMarquee::GetPhasePx (4.0f, DxuiMarquee::kStepMs), L"a step later the dashes have moved");
        }


        //  A routine's tip starts with its name, its address and its symbol's
        //  description, on a flame bar, a list row and a timeline line alike.
        TEST_METHOD (ARoutinesTipHasItsAddressAndDescription)
        {
            ProfileRoutineEntry  named;
            ProfileRoutineEntry  bare;
            ProfileRoutineEntry  top;



            named.kind        = RoutineKind::Call;
            named.address     = 0xDB5C;
            named.symbol      = "OUTDO";
            named.description = "BASIC: print the character in A";
            bare.kind         = RoutineKind::Call;
            bare.address      = 0x0300;

            Assert::AreEqual (std::string ("OUTDO at $DB5C\nBASIC: print the character in A"), named.GetTipHead());
            Assert::AreEqual (std::string ("$0300"), bare.GetTipHead(), L"an address alone is the name");
            Assert::AreEqual (std::string ("Top level"), top.GetTipHead());
            Assert::AreEqual (std::string ("OUTDO ($DB5C, BASIC: print the character in A)"), ProfileTimeline::GetTimelineName (named));
            Assert::AreEqual (std::string ("$0300"), ProfileTimeline::GetTimelineName (bare));
        }


        //  A selected range is framed in the theme's text color, unlike every
        //  routine color, and the bars on either side of it are dimmed.
        TEST_METHOD (TheSelectionIsFramedInTheTextColorAndTheRestDimmed)
        {
            constexpr int64_t     kFrame   = (int64_t) RoutineProfile::kCyclesPerFrame;
            ProfileTimeline       timeline;
            ProfileData           profile  = MakeRoutineProfile();
            MockDxuiPainter       painter;
            MockDxuiTextRenderer  text;
            MockDxuiTheme         theme;
            DxuiDpiScaler         scaler;
            float                 from     = 0.0f;
            int                   edges    = 0;
            int                   dimmed   = 0;



            scaler.SetDpi (96);
            timeline.SetData (profile);
            timeline.Layout  (RECT { 0, 0, 600, 40 }, scaler);
            timeline.SetView (0, 10 * kFrame);
            timeline.SetSelection (ProfileTimeline::Range { 4 * kFrame, 6 * kFrame });
            timeline.Paint   (painter, text, theme);

            from = 240.0f;

            for (const RecordedPaintCall & call : painter.Calls())
            {
                edges  += (call.argb == theme.Foreground() && std::abs (call.x - from) < 0.5f) ? 1 : 0;
                dimmed += ((call.argb & 0x00FFFFFF) == (theme.Background() & 0x00FFFFFF) && call.argb != theme.Background()) ? 1 : 0;
            }

            for (size_t i = 0; i < ProfileColors::kHottest; i++)
            {
                Assert::AreNotEqual (theme.Foreground(), FlameGraphView::GetRoutineColor (i));
            }

            Assert::IsTrue   (edges >= 3, L"the left edge, top and bottom start at the selection");
            Assert::AreEqual (2, dimmed, L"a scrim on each side");
        }


        //  A bar that covers several frames, once the frames are joined into
        //  wider bars, is as tall as its cycles are a share of those frames'.
        TEST_METHOD (ABarOfSeveralFramesIsScaledByThem)
        {
            static constexpr uint64_t  kFrames = 4;

            ProfileTimeline       timeline;
            ProfileData           profile;
            ProfileFrameEntry     frame;
            MockDxuiPainter       painter;
            MockDxuiTextRenderer  text;
            MockDxuiTheme         theme;
            DxuiDpiScaler         scaler;
            float                 tall     = -1.0f;



            frame.count  = kFrames;
            frame.shares = { { 0, 2 * RoutineProfile::kCyclesPerFrame } };
            profile.frames.push_back (frame);

            scaler.SetDpi (96);
            timeline.SetData (profile);
            timeline.Layout  (RECT { 0, 0, 600, 100 }, scaler);
            timeline.Paint   (painter, text, theme);

            for (const RecordedPaintCall & call : painter.Calls())
            {
                tall = (call.argb == FlameGraphView::GetRoutineColor (0)) ? call.height : tall;
            }

            Assert::AreEqual (50.0f, tall, 0.5f, L"two frames' cycles in a bar of four frames");
        }



        TEST_METHOD (AFramesTipListsItsRoutinesByCycles)
        {
            ProfileData            profile  = MakeRoutineProfile();
            std::vector<uint32_t>  swatches;
            std::wstring           tip      = ProfileTimeline::GetFrameTip (profile.frames[0], profile.frameCycles, profile.routines, 0xFF808080, swatches);
            std::wstring  head    = std::format (L"Frame 9: {} cycles\nPLOT ($6000): {} cycles (74.4%)\nTop level: {} cycles", DebuggerStatusText::FormatCount (4030),
                                                 DebuggerStatusText::FormatCount (3000), DebuggerStatusText::FormatCount (1000));



            //  The counts have the locale's thousands separators.
            Assert::IsTrue (tip.starts_with (head), tip.c_str());
            Assert::IsTrue (tip.ends_with   (L"Other routines: 30 cycles"), tip.c_str());

            //  A frame shorter than one of video has its cycles in place of a
            //  number.
            Assert::IsTrue (ProfileTimeline::GetFrameTip (profile.frames[0], 16, profile.routines, 0xFF808080, swatches).starts_with (L"Cycles 144 to 159: "));

            //  A swatch in the bar's color before each routine, none before
            //  the frame's line.
            Assert::IsTrue (swatches == std::vector<uint32_t> { 0, FlameGraphView::GetRoutineColor (0), FlameGraphView::GetRoutineColor (2), 0xFF808080 });
        }



        TEST_METHOD (TheBookmarkKeyAddsAtTheCursorAndTheToolPanesStartClosed)
        {
            CassoTheme         theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost  host;
            ToolWindow         window   (theme, host);
            DxuiDpiScaler      scaler;
            auto               snapshot = std::make_shared<DebuggerViewSnapshot>();



            snapshot->pc = 0x0300;

            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            window.TakeSnapshot (snapshot);

            (void) window.OnMappedCommand ((int) DebuggerKeySchemes::Action::ToggleBookmark);
            Assert::IsTrue (host.commands == std::vector<std::string> { "BMA 0300" }, L"no line selected, so the PC's");

            for (const std::wstring & pane : DebuggerLayout::GetToolPaneIds())
            {
                Assert::IsTrue  (DebuggerLayout::MakeDefault().Contains (pane), pane.c_str());
                Assert::IsFalse (window.IsPaneShown (pane), pane.c_str());
            }
        }



        //  The labels of a pane's row menu, none for a list not the pane's.
        static std::vector<std::wstring> GetMenuLabels (IDebuggerPane & pane, DxuiListView * list, int row)
        {
            PaneMenuItems              items;
            std::vector<std::wstring>  labels;



            if (!pane.AddMenuItems (list, row, items))
            {
                return { L"none" };
            }

            for (const auto & [label, chosen] : items)
            {
                labels.push_back (label);
            }

            return labels;
        }



        //  The input log's columns of a few values filter by the values
        //  checked, the Source column among them, and its address by a
        //  comparison; the meaning by the text in it. Checking a
        //  value filters the column until the filter is cleared.
        TEST_METHOD (TheInputLogsColumnsFilterByValueOrComparison)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost   host;
            ToolWindow          window (theme, host);
            InputLogController  log    (window.GetPanePartsForTest());
            IEventLogFilter                            * model    = nullptr;
            std::vector<std::shared_ptr<DxuiCommand>>    commands;



            window.OnCreate();
            log.CreateControls();
            log.Configure();
            model = &log.GetModel();

            Assert::IsTrue (model->GetFilterKind (InputLogPane::kSource)  == IEventLogFilter::Kind::Values);
            Assert::IsTrue (model->GetFilterKind (InputLogPane::kAddress) == IEventLogFilter::Kind::Compare);
            Assert::IsTrue (model->GetFilterKind (InputLogPane::kCycle)   == IEventLogFilter::Kind::Compare);
            Assert::IsTrue (model->GetFilterKind (InputLogPane::kMeaning) == IEventLogFilter::Kind::Text);

            model->ToggleValue (InputLogPane::kSource, L"Guest keyboard");
            Assert::IsTrue  (model->IsFiltered (InputLogPane::kSource));
            Assert::IsTrue  (model->IsValueChecked (InputLogPane::kSource, L"Guest keyboard"));

            model->ClearFilter (InputLogPane::kSource);
            Assert::IsFalse (model->IsFiltered (InputLogPane::kSource));

            //  The menu on the headings has the same filter.
            Assert::IsFalse (log.GetColumnFilterItems (log.GetModel().GetList(), InputLogPane::kMeaning, commands).empty());
            Assert::AreEqual (std::wstring (L"Contains..."), commands[0]->label);
        }


        //  A number in a comparison is typed as the column shows it: a count
        //  with its commas, an address in hex, and the time of day.
        TEST_METHOD (AComparisonsNumberIsTypedAsTheColumnShowsIt)
        {
            Assert::AreEqual ((uint64_t) 1234567,  InputLogPane::ParseCount (L"1,234,567").value_or (0));
            Assert::AreEqual ((uint64_t) 0xC000,   InputLogPane::ParseCount (L"$C000").value_or (0));
            Assert::IsFalse  (InputLogPane::ParseCount (L"abc").has_value());
            Assert::AreEqual ((uint64_t) 1234567,  InputLogPane::ParseCount (L"1.234.567").value_or (0),          L"German grouping");
            Assert::AreEqual ((uint64_t) 1234567,  InputLogPane::ParseCount (L"1\u202F234\u202F567").value_or (0), L"French grouping");
            Assert::AreEqual ((uint64_t) 1023,     InputLogPane::ParseCount (L"+1,023").value_or (0),             L"a Since cell");
            Assert::AreEqual ((uint64_t) (22 * 3600000 + 42 * 60000), InputLogPane::ParseTimeOfDay (L"10:42 p. m.", L"a. m.", L"p. m.").value_or (0), L"a locale's own marker");

            Assert::AreEqual ((uint64_t) (22 * 3600000 + 42 * 60000 + 7 * 1000 + 123), InputLogPane::ParseTimeOfDay (L"10:42:07.123 PM").value_or (0));
            Assert::AreEqual ((uint64_t) (22 * 3600000 + 42 * 60000),                  InputLogPane::ParseTimeOfDay (L"22:42").value_or (0));
            Assert::AreEqual ((uint64_t) 7000,                                         InputLogPane::ParseTimeOfDay (L"12:00:07 AM").value_or (1));
        }

        //  FR-198: the sound log's Clear and Save run SOUNDLOG, so the pane
        //  and the console agree on what the log holds; its Source column
        //  filters by the sources.
        TEST_METHOD (TheIoLogsClearAndSaveRunTheLogCommand)
        {
            CassoTheme                                 theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost                          host;
            ToolWindow                                 window (theme, host);
            IoLogController                            sound  (window.GetPanePartsForTest(), DebugLogKind::Sound);
            IoLogController                            video  (window.GetPanePartsForTest(), DebugLogKind::Video);
            std::vector<std::shared_ptr<DxuiCommand>>  commands;



            window.OnCreate();

            for (IoLogController * log : { &sound, &video })
            {
                log->CreateControls();
                log->Configure();
            }

            sound.Clear();
            Assert::IsFalse  (host.commands.empty(), L"Clear runs a command");
            Assert::AreEqual (std::string ("SOUNDLOG CLEAR"), host.commands.back());

            host.GetFakeDialogs().path = L"C:\\Logs\\Sound log.txt";
            sound.Save();
            Assert::AreEqual (std::string ("SOUNDLOG SAVE \"C:\\Logs\\Sound log.txt\""), host.commands.back(), L"the file chosen, quoted");
            Assert::AreEqual (std::wstring (L"SoundLog.txt"), host.GetFakeDialogs().lastSpec.defaultFileName);

            video.Clear();
            Assert::AreEqual (std::string ("VIDEOLOG CLEAR"), host.commands.back());

            Assert::IsTrue   (static_cast<IEventLogFilter &> (sound.GetModel()).GetFilterKind (IoLogPane::kSource) == IEventLogFilter::Kind::Values, L"the sources are the Source column's values");
        }


        //  The serial log's list has rows for the bytes sent and received,
        //  not for the settings and line rows, which are the graph's. The
        //  graph has a lane for each line, and a lane turned off makes it a
        //  lane shorter.
        TEST_METHOD (TheSerialLogListsBytesAndGraphsTheirBits)
        {
            CassoTheme         theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost  host;
            ToolWindow         window   (theme, host);
            CommLogController  serial   (window.GetPanePartsForTest(), DebugLogKind::Serial);
            DebugLogDeltas     deltas;
            IoLogDelta         delta;
            int                height   = 0;
            auto               row      = [] (IoEventKind kind, uint64_t cycle, Byte value)
            {
                IoLogRow  each;

                each.cycle         = cycle;
                each.event.kind    = kind;
                each.event.cycle   = cycle;
                each.event.value   = value;
                each.event.control = 0x1E;
                each.event.command = 0x0B;
                each.event.lines   = IoEventLog::kLineDtr;
                each.event.chip    = Acia6551::kCommPortBuiltIn | 1;
                return each;
            };



            window.OnCreate();
            serial.CreateControls();
            serial.Configure();

            delta.newer = { row (IoEventKind::SerialSettings, 900, 0), row (IoEventKind::SerialSent, 1'000, 'A'), row (IoEventKind::SerialReceived, 9'000, 'B') };
            deltas.GetIo (DebugLogKind::Serial).push_back (delta);
            serial.ApplyLogDeltas (deltas, false);

            Assert::AreEqual ((ptrdiff_t) 2, std::ranges::count_if (serial.GetModel().GetView(), [] (int index) { return index >= 0; }), L"the two bytes, not the settings");
            Assert::IsTrue   (serial.GetModel().GetText (false).find (L"Sent") != std::wstring::npos);
            Assert::IsTrue   (serial.GetModel().GetText (false).find (L"\tA\r\n") != std::wstring::npos, L"the byte as text");
            Assert::IsTrue   (serial.GetModel().GetText (false).find (L"Port 1") != std::wstring::npos, L"the //c's first port");

            height = serial.GetGraph().GetHeightDip();
            Assert::AreEqual (8 * CommSignalGraph::kLaneDip + CommSignalGraph::kAxisDip, height, L"a lane for each of the eight lines");

            serial.ShowLane (CommGraph::kIrq, false);
            Assert::AreEqual (height - CommSignalGraph::kLaneDip, serial.GetGraph().GetHeightDip(), L"one lane fewer");
            Assert::IsTrue   (serial.GetModel().GetOptionsText().starts_with ("lanes=11111110"), L"and the choice is in the options");
        }


        //  The line at the pointer is drawn while the pointer is over the
        //  lanes, and goes when it moves off them or leaves the window.
        TEST_METHOD (TheSerialGraphsLineFollowsThePointer)
        {
            CassoTheme            theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost     host;
            ToolWindow            window   (theme, host);
            CommLogController     serial   (window.GetPanePartsForTest(), DebugLogKind::Serial);
            DxuiDpiScaler         scaler;
            MockDxuiPainter       painter;
            MockDxuiTextRenderer  text;
            DxuiMouseEvent        over;
            DxuiMouseEvent        leave;
            auto                  hasLine  = [&]
            {
                painter.Reset();
                serial.GetGraph().Paint (painter, text, theme);

                return std::ranges::any_of (painter.Calls(), [&] (const RecordedPaintCall & call) { return call.argb == theme.PlayheadHoverLine() && call.x == (float) over.positionDip.x; });
            };



            window.OnCreate();
            serial.CreateControls();
            serial.Configure();
            scaler.SetDpi (96);
            serial.GetGraph().Layout (RECT { 0, 0, CommSignalGraph::kLabelDip + 1000, serial.GetGraph().GetHeightDip() }, scaler);

            over.kind        = DxuiMouseEventKind::Move;
            over.positionDip = POINT { CommSignalGraph::kLabelDip + 100, 5 };
            leave.kind       = DxuiMouseEventKind::Leave;

            Assert::IsFalse (hasLine());
            Assert::IsFalse (serial.RouteContentMouse (over), L"the move goes on to the tip");
            Assert::IsTrue  (hasLine());

            (void) serial.RouteContentMouse (leave);
            Assert::IsFalse (hasLine(), L"the pointer left the window");
        }


        //  A connection opening or closing is a row, with the far end's
        //  address as its text, and a byte received with errors lists them.
        TEST_METHOD (TheSerialLogListsConnectionsAndReceiveErrors)
        {
            CassoTheme                                theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost                         host;
            ToolWindow                                window   (theme, host);
            CommLogController                         serial   (window.GetPanePartsForTest(), DebugLogKind::Serial);
            DebugLogDeltas                            deltas;
            IoLogDelta                                delta;
            IoLogRow                                  opened;
            IoLogRow                                  received;
            std::string                               peer     = "bbs.example.org:23";
            std::wstring                              text;



            opened.cycle        = 100;
            opened.event.kind   = IoEventKind::SerialConnection;
            opened.event.value  = 1;
            opened.data         = std::make_shared<const std::vector<Byte>> (peer.begin(), peer.end());

            received.cycle       = 200;
            received.event.kind  = IoEventKind::SerialReceived;
            received.event.value = 'C';
            received.event.reg   = 0x02;

            window.OnCreate();
            serial.CreateControls();
            serial.Configure();

            delta.newer = { opened, received };
            deltas.GetIo (DebugLogKind::Serial).push_back (delta);
            serial.ApplyLogDeltas (deltas, false);

            text = serial.GetModel().GetText (false);
            Assert::AreEqual ((ptrdiff_t) 2, std::ranges::count_if (serial.GetModel().GetView(), [] (int index) { return index >= 0; }));
            Assert::IsTrue   (text.find (L"Connected") != std::wstring::npos);
            Assert::IsTrue   (text.find (L"bbs.example.org:23") != std::wstring::npos, L"the far end's address");
            Assert::IsTrue   (text.find (L"Received, framing error") != std::wstring::npos);
        }


        //  A line of text is one row, which grows as its bytes arrive, with
        //  its length and its text without the high bit.
        TEST_METHOD (TheSerialLogListsALineAsOneRow)
        {
            CassoTheme         theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost  host;
            ToolWindow         window (theme, host);
            CommLogController  serial (window.GetPanePartsForTest(), DebugLogKind::Serial);
            uint64_t           cycle  = 0;
            size_t             builds = 0;
            std::wstring       text;
            auto               add    = [&] (IoEventKind kind, std::initializer_list<Byte> bytes)
            {
                DebugLogDeltas  deltas;
                IoLogDelta      delta;

                for (Byte value : bytes)
                {
                    IoLogRow  row;

                    cycle          += 1'000;
                    row.position    = cycle;
                    row.cycle       = cycle;
                    row.event.kind  = kind;
                    row.event.cycle = cycle;
                    row.event.value = value;
                    row.event.chip  = 2;
                    delta.newer.push_back (row);
                }

                deltas.GetIo (DebugLogKind::Serial).push_back (delta);
                serial.ApplyLogDeltas (deltas, false);
            };



            window.OnCreate();
            serial.CreateControls();
            serial.Configure();

            add (IoEventKind::SerialSent, { 0xC1 });
            text = serial.GetModel().GetText (false);
            Assert::IsTrue (text.find (L"Slot 2\tSent\t1\tA\r\n") != std::wstring::npos, text.c_str());
            builds = serial.GetModel().GetBuildCount();

            add (IoEventKind::SerialSent, { 0xD4, 0x8D });
            text = serial.GetModel().GetText (false);
            Assert::IsTrue (text.find (L"Slot 2\tTo modem\t3\tAT.\r\n") != std::wstring::npos, text.c_str());
            Assert::AreEqual (builds, serial.GetModel().GetBuildCount(), L"the list was extended, not built again");

            add (IoEventKind::SerialOverrun, { 'O', 'K' });
            text = serial.GetModel().GetText (false);
            Assert::IsTrue (text.find (L"Slot 2\tFrom modem, dropped (overrun)\t2\tOK\r\n") != std::wstring::npos, text.c_str());
            Assert::AreEqual ((ptrdiff_t) 2, std::ranges::count_if (serial.GetModel().GetView(), [] (int index) { return index >= 0; }));

            serial.GetModel().SortBy (CommLogPane::kCycle);
            add (IoEventKind::SerialOverrun, { '!' });
            text = serial.GetModel().GetText (false);
            Assert::IsTrue (text.find (L"Slot 2\tDropped (overrun)\t3\tOK!\r\n") != std::wstring::npos, L"a sorted list too");
            Assert::AreEqual ((ptrdiff_t) 2, std::ranges::count_if (serial.GetModel().GetView(), [] (int index) { return index >= 0; }));
        }


        //  Behind live, a row has the bytes from before the position.
        TEST_METHOD (BehindLiveASerialRowEndsAtThePosition)
        {
            CassoTheme                             theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost                      host;
            ToolWindow                             window   (theme, host);
            CommLogController                      serial   (window.GetPanePartsForTest(), DebugLogKind::Serial);
            DebugLogDeltas                         deltas;
            IoLogDelta                             delta;
            std::unique_ptr<DebuggerViewSnapshot>  snapshot = std::make_unique<DebuggerViewSnapshot>();
            std::wstring                           text;



            window.OnCreate();
            serial.CreateControls();
            serial.Configure();

            for (Byte value : { 'A', 'B', 'C' })
            {
                IoLogRow  row;

                row.position    = 100 * (delta.newer.size() + 1);
                row.cycle       = 1'000 * (delta.newer.size() + 1);
                row.event.kind  = IoEventKind::SerialSent;
                row.event.value = value;
                delta.newer.push_back (row);
            }

            deltas.GetIo (DebugLogKind::Serial).push_back (delta);
            serial.ApplyLogDeltas (deltas, false);
            Assert::IsTrue (serial.GetModel().GetText (false).find (L"\tABC\r\n") != std::wstring::npos);

            snapshot->history.isBehindLive = true;
            snapshot->history.position     = 300;
            serial.Apply (*snapshot);
            serial.ApplyLogDeltas ({}, false);

            text = serial.GetModel().GetText (false);
            Assert::IsTrue (text.find (L"Sent\t2\tAB\r\n") != std::wstring::npos, text.c_str());
        }


        //  A connection closing and a receive error are values the Direction
        //  column can be filtered by, apart from one opening and a good byte.
        TEST_METHOD (TheSerialLogFiltersByEachDirection)
        {
            CassoTheme                 theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost          host;
            ToolWindow                 window (theme, host);
            CommLogController          serial (window.GetPanePartsForTest(), DebugLogKind::Serial);
            DebugLogDeltas             deltas;
            IoLogDelta                 delta;
            std::vector<std::wstring>  values;
            auto                       add    = [&delta] (IoEventKind kind, Byte value, Byte errors)
            {
                IoLogRow  row;

                row.cycle       = 1'000 * (delta.newer.size() + 1);
                row.event.kind  = kind;
                row.event.value = value;
                row.event.reg   = errors;
                delta.newer.push_back (row);
            };



            window.OnCreate();
            serial.CreateControls();
            serial.Configure();

            add (IoEventKind::SerialConnection, 1,   0);
            add (IoEventKind::SerialReceived,   'A', 0);
            add (IoEventKind::SerialReceived,   'B', Acia6551::kRxErrorFraming);
            add (IoEventKind::SerialReceived,   0x0D, Acia6551::kRxErrorFraming);
            add (IoEventKind::SerialOverrun,    'C', 0);
            add (IoEventKind::SerialOverrun,    0x0D, 0);
            add (IoEventKind::SerialReceived,   'D', 0);
            add (IoEventKind::SerialOverrun,    'E', 0);
            add (IoEventKind::SerialConnection, 0,   0);
            deltas.GetIo (DebugLogKind::Serial).push_back (delta);
            serial.ApplyLogDeltas (deltas, false);

            values = static_cast<IEventLogFilter &> (serial.GetModel()).GetFilterValues (CommLogPane::kDirection);

            Assert::IsTrue (values == std::vector<std::wstring> { L"Connected", L"Disconnected", L"Dropped (overrun)", L"Received", L"Received, framing error", L"Received, some dropped (overrun)" });
        }


        //  Taken back in history, the graph ends at the last row before the
        //  machine's position, not at the newest row the log has.
        TEST_METHOD (BehindLiveTheGraphEndsAtThePosition)
        {
            CassoTheme                               theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost                        host;
            ToolWindow                               window   (theme, host);
            CommLogController                        serial   (window.GetPanePartsForTest(), DebugLogKind::Serial);
            DebugLogDeltas                           deltas;
            IoLogDelta                               delta;
            std::unique_ptr<DebuggerViewSnapshot>    heap     = std::make_unique<DebuggerViewSnapshot>();
            DebuggerViewSnapshot                   & snapshot = *heap;
            auto                                     row      = [] (uint64_t position, uint64_t cycle, Byte value)
            {
                IoLogRow  each;

                each.position      = position;
                each.cycle         = cycle;
                each.event.kind    = IoEventKind::SerialSent;
                each.event.cycle   = cycle;
                each.event.value   = value;
                each.event.control = 0x1E;
                each.event.command = 0x0B;
                return each;
            };



            window.OnCreate();
            serial.CreateControls();
            serial.Configure();

            delta.newer = { row (10, 1'000, 'A'), row (500, 50'000, 'B'), row (900, 90'000, 'C') };
            deltas.GetIo (DebugLogKind::Serial).push_back (delta);
            serial.ApplyLogDeltas (deltas, false);

            Assert::IsTrue (serial.GetGraph().GetLast() > 90'000, L"live, the graph ends just after the newest row");

            snapshot.history.isBehindLive = true;
            snapshot.history.position     = 600;
            serial.Apply (snapshot);
            serial.ApplyLogDeltas ({}, false);

            Assert::IsTrue (serial.GetGraph().GetLast() > 50'000,  L"just after the last row before the position");
            Assert::IsTrue (serial.GetGraph().GetLast() < 60'000,  L"and not at the newest row");
        }


        //  A lane hidden from its right-click menu or the bar's Lanes menu goes
        //  out of the graph and its height, and stays hidden in the options.
        TEST_METHOD (ALogsGraphHidesLanes)
        {
            CassoTheme             theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost      host;
            ToolWindow             window (theme, host);
            DxuiDpiScaler          scaler;
            IoLogController      * log    = nullptr;
            LogGraphPart         * graph  = nullptr;
            DebugLogDeltas         deltas;
            IoLogDelta             delta;
            IoLogRow               row;
            PaneMenuItems          items;
            RECT                   bounds = {};
            POINT                  second = {};
            int                    height = 0;
            std::string            saved;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout   (RECT { 0, 0, 1400, 900 }, scaler);
            window.ShowPane (DebuggerLayout::kVideoLog);
            window.Layout   (RECT { 0, 0, 1400, 900 }, scaler);

            log   = dynamic_cast<IoLogController *> (window.FindPaneForTest (DebuggerLayout::kVideoLog));
            graph = log->GetLaneGraph();

            row.position    = 10;
            row.cycle       = 1'000;
            row.event.cycle = 1'000;
            row.event.kind  = IoEventKind::VideoMode;
            delta.newer.push_back (row);
            deltas.GetIo (DebugLogKind::Video).push_back (delta);
            log->ApplyLogDeltas (deltas, true);

            bounds = graph->GetGraph().GetBounds();
            height = graph->GetGraph().GetHeightDip();
            second = { bounds.left + 5, bounds.top + CommSignalGraph::kLaneDip + 2 };

            Assert::AreEqual (std::wstring (L"MIXED"), graph->GetLaneNames()[1]);
            Assert::IsTrue   (graph->GetGraph().GetLaneAt (second) == std::optional<size_t> (1));

            log->AddContentMenuItems (second, items);
            Assert::AreEqual ((size_t) 1, items.size());
            Assert::AreEqual (std::wstring (L"Hide MIXED"), items.front().first);

            items.front().second();
            window.Layout    (RECT { 0, 0, 1400, 900 }, scaler);
            Assert::AreEqual (height - CommSignalGraph::kLaneDip, graph->GetGraph().GetHeightDip());

            second.y = graph->GetGraph().GetBounds().top + CommSignalGraph::kLaneDip + 2;
            Assert::IsTrue   (graph->GetGraph().GetLaneAt (second) == std::optional<size_t> (2), L"PAGE2 is in its place");

            graph->ShowLane (L"Aux text", false);
            saved = graph->GetOptionsText();
            Assert::IsTrue (saved.ends_with (";hiddenLanes=Aux text,MIXED"));

            items.clear();
            log->AddContentMenuItems (second, items);
            Assert::AreEqual (std::wstring (L"Show all lanes"), items.back().first);
            items.back().second();
            Assert::AreEqual (height, graph->GetGraph().GetHeightDip());

            graph->SetOptionsText (saved);
            Assert::IsFalse (graph->IsLaneShown (L"MIXED"));
            Assert::IsFalse (graph->IsLaneShown (L"Aux text"));
            Assert::IsTrue  (graph->IsLaneShown (L"TEXT"));
        }


        //  A device panel's graphics take the focus on a press, so the zoom
        //  keys size the panel's text as Ctrl+wheel does over them.
        TEST_METHOD (APanelsGraphicsTakeTheFocus)
        {
            CassoTheme             theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost      host;
            ToolWindow             window (theme, host);
            DevicePanelController  panel  (window.GetPanePartsForTest(), "mmu", L"MMU");



            window.OnCreate();
            panel.CreateControls();

            for (IDxuiControl * control : panel.GetControls())
            {
                if (dynamic_cast<MemoryMapBar *> (control) != nullptr || dynamic_cast<DiskHeadView *> (control) != nullptr ||
                    dynamic_cast<MeterBar *> (control) != nullptr     || dynamic_cast<SoundBoardView *> (control) != nullptr)
                {
                    Assert::IsTrue (control->IsFocusable(), control->GetAccessibleName().c_str());
                }
            }
        }


        //  A press on a device panel's graphic, on its empty space as much as
        //  on a control, focuses it, and so does the panel's main control.
        TEST_METHOD (APressOnADevicePanelsGraphicFocusesIt)
        {
            CassoTheme                        theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost                 host;
            ToolWindow                        window   (theme, host);
            DxuiDpiScaler                     scaler;
            DiagnosticsSoundBoard             board;
            std::vector<DiagnosticsSnapshot>  panels   (2);
            auto                              snapshot = std::make_shared<DebuggerViewSnapshot>();
            DxuiMouseEvent                    press;



            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            board.halves.resize (1);
            panels[0].id     = "mockingboard";
            panels[0].visual = board;
            panels[1].id     = "mmu";
            panels[1].visual = DiagnosticsMemoryMap {};

            press.kind   = DxuiMouseEventKind::Down;
            press.button = DxuiMouseButton::Left;

            for (const DiagnosticsSnapshot & panel : panels)
            {
                std::wstring   pane    = DebuggerLayout::GetDiagnosticsPaneId (panel.id);
                IDxuiControl * graphic = nullptr;
                IDxuiControl * box     = window.FindPaneForTest (DebuggerLayout::kConsole)->GetMainControl();

                snapshot->diagnostics.assign (1, panel);
                snapshot->panels      = { { panel.id, "Panel", true } };
                window.TakeSnapshot (snapshot);
                window.ShowPane     (pane);
                window.Layout       (RECT { 0, 0, 1400, 900 }, scaler);

                for (IDxuiControl * control : window.FindPaneForTest (pane)->GetControls())
                {
                    bool  isGraphic = dynamic_cast<SoundBoardView *> (control) != nullptr || dynamic_cast<MemoryMapBar *> (control) != nullptr;

                    graphic = (isGraphic && control->IsVisible()) ? control : graphic;
                }

                Assert::IsNotNull (graphic, pane.c_str());

                window.FocusControl (box);
                Assert::IsTrue (window.GetFocused() == box);

                press.positionDip = { graphic->GetBounds().left + 2, graphic->GetBounds().bottom - 2 };
                Assert::IsTrue (window.OnMouse (press), pane.c_str());
                Assert::IsTrue (window.GetFocused() == graphic, pane.c_str());
            }
        }


        //  The serial ports' and the Uthernet II's panels open their logs.
        TEST_METHOD (TheSerialAndNetworkPanelsOpenTheirLogs)
        {
            CassoTheme         theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost  host;
            ToolWindow         window   (theme, host);
            PaneMenuItems      items;



            for (const char * id : { "serial-card", "serial-port-1" })
            {
                DevicePanelController  panel (window.GetPanePartsForTest(), id, L"Serial");

                items.clear();
                panel.AddContentMenuItems ({}, items);

                Assert::AreEqual ((size_t) 1, items.size());
                Assert::AreEqual (std::wstring (L"Open serial log"), items[0].first);
            }

            {
                DevicePanelController  panel (window.GetPanePartsForTest(), "uthernet", L"Uthernet II");

                items.clear();
                panel.AddContentMenuItems ({}, items);

                Assert::AreEqual ((size_t) 1, items.size());
                Assert::AreEqual (std::wstring (L"Open network log"), items[0].first);
            }
        }


        //  The network log lists each send and receive with its length, and a
        //  lane for each socket.
        TEST_METHOD (TheNetworkLogListsSendsAndReceives)
        {
            CassoTheme         theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost  host;
            ToolWindow         window   (theme, host);
            CommLogController  network  (window.GetPanePartsForTest(), DebugLogKind::Network);
            DebugLogDeltas     deltas;
            IoLogDelta         delta;
            IoLogRow           sent;



            window.OnCreate();
            network.CreateControls();
            network.Configure();

            sent.cycle         = 1'000;
            sent.event.kind    = IoEventKind::SocketSent;
            sent.event.cycle   = 1'000;
            sent.event.chip    = 1;
            sent.event.length  = 3;
            sent.data          = std::make_shared<const std::vector<Byte>> (std::vector<Byte> { 'G', 'E', 'T' });

            delta.newer = { sent };
            deltas.GetIo (DebugLogKind::Network).push_back (delta);
            network.ApplyLogDeltas (deltas, false);

            Assert::IsTrue   (network.GetModel().GetText (false).find (L"Socket 1\tSent\t3\tGET\r\n") != std::wstring::npos, network.GetModel().GetText (false).c_str());
            Assert::AreEqual (4 * CommSignalGraph::kLaneDip + CommSignalGraph::kAxisDip, network.GetGraph().GetHeightDip(), L"a lane for each socket");
        }


        //  Every other network entry has its kind and text, and none is a mark
        //  on the graph.
        TEST_METHOD (TheNetworkLogListsRegistersCommandsAndStates)
        {
            CassoTheme         theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost  host;
            ToolWindow         window   (theme, host);
            CommLogController  network  (window.GetPanePartsForTest(), DebugLogKind::Network);
            DebugLogDeltas     deltas;
            IoLogDelta         delta;
            IoLogRow           write;
            IoLogRow           connect;
            IoLogRow           state;
            std::wstring       text;



            window.OnCreate();
            network.CreateControls();
            network.Configure();

            write.cycle       = 1'000;
            write.event.kind  = IoEventKind::NetworkRegister;
            write.event.cycle = 1'000;
            write.event.chip  = IoEventLog::kNoSocket;
            write.event.block = W5100Registers::kGar;
            write.event.value = 0xC0;

            connect.cycle        = 2'000;
            connect.event.kind   = IoEventKind::NetworkCommand;
            connect.event.cycle  = 2'000;
            connect.event.value  = W5100Registers::kCmdConnect;
            connect.event.block  = 0xC0A8010A;
            connect.event.length = 80;

            state.cycle       = 3'000;
            state.event.kind  = IoEventKind::SocketState;
            state.event.cycle = 3'000;
            state.event.value = W5100Registers::kSockEstablished;

            delta.newer = { write, connect, state };
            deltas.GetIo (DebugLogKind::Network).push_back (delta);
            network.ApplyLogDeltas (deltas, false);

            text = network.GetModel().GetText (false);

            Assert::IsTrue (text.find (L"Chip\tRegister\t\tGAR0 = $C0")               != std::wstring::npos, text.c_str());
            Assert::IsTrue (text.find (L"Socket 0\tCommand\t\tConnect to 192.168.1.10:80") != std::wstring::npos, text.c_str());
            Assert::IsTrue (text.find (L"Socket 0\tState\t\tTCP, connected")            != std::wstring::npos, text.c_str());
        }


        //  Each of the logs of devices has a pane, with a row's slot, source
        //  and text, and its columns in its options.
        TEST_METHOD (ADeviceLogListsItsEntries)
        {
            CassoTheme           theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost    host;
            ToolWindow           window   (theme, host);
            DiskLogController    drives   (window.GetPanePartsForTest());
            DeviceLogController  dos      (window.GetPanePartsForTest(), DebugLogKind::Dos);
            DebugLogDeltas       deltas;
            IoLogDelta           delta;
            DiskLogDelta         blocks;
            DiskLogRow           read;
            IoLogRow             open;
            std::string          path     = "/HELP";



            window.OnCreate();

            for (EventLogController * log : std::initializer_list<EventLogController *> { &drives, &dos })
            {
                log->CreateControls();
                log->Configure();
            }

            read.cycle         = 1'000;
            read.event.type    = Disk2EventType::BlockDrive;
            read.event.cycle   = 1'000;
            read.event.slot    = 7;
            read.event.payload.block = { 2, 1, 6, BlockDeviceKind::Scsi, BlockDeviceOp::Read, 0 };

            open.cycle         = 2'000;
            open.event.kind    = IoEventKind::ProDosCall;
            open.event.cycle   = 2'000;
            open.event.address = 0x0800;
            open.event.command = 0xC8;
            open.data          = std::make_shared<const std::vector<Byte>> (path.begin(), path.end());

            blocks.newer = { read };
            deltas.disk.push_back (blocks);
            delta.newer = { open };
            deltas.GetIo (DebugLogKind::Dos).push_back (delta);

            drives.ApplyLogDeltas (deltas, false);
            dos.ApplyLogDeltas    (deltas, false);

            Assert::IsTrue (drives.GetModel().GetText (false).find (L"Info\tBlock read\t7\tSCSI ID 6\tBlock 2") != std::wstring::npos, drives.GetModel().GetText (false).c_str());
            Assert::IsTrue (dos.GetModel().GetText (false).find (L"$0800\tProDOS\t\tOPEN /HELP")      != std::wstring::npos, dos.GetModel().GetText (false).c_str());
            Assert::IsTrue (drives.GetModel().GetOptionsText().contains ("columnLayout="));
            Assert::AreEqual (std::wstring (L"Disk log"), drives.GetTitle());
            Assert::AreEqual (std::wstring (DebuggerLayout::kDosLog), dos.GetId());
        }


        //  A symbol's row has Go to and Remove over its table's commands; a
        //  table's heading has only the table's; another pane's list has none.
        TEST_METHOD (TheSymbolsRowMenuActsOnTheSymbolAndItsTable)
        {
            CassoTheme                               theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost                        host;
            ToolWindow                               window   (theme, host);
            SymbolsPane                              symbols  (window.GetPanePartsForTest(), SymbolsPane::Kind::Machine);
            BookmarksPane                            other    (window.GetPanePartsForTest());
            std::unique_ptr<DebuggerViewSnapshot>    heap     = std::make_unique<DebuggerViewSnapshot>();
            DebuggerViewSnapshot                   & snapshot = *heap;
            PaneMenuItems                            items;



            window.OnCreate();
            symbols.CreateControls();
            other.CreateControls();
            symbols.Configure();

            snapshot.symbols = MakeSymbols();
            symbols.Apply (snapshot);

            Assert::IsTrue (symbols.GetList()->IsGroupCollapsed (0), L"a heading starts closed");
            symbols.GetList()->SelectGroup (0);

            Assert::IsTrue (GetMenuLabels (symbols, symbols.GetList(), 0) == std::vector<std::wstring> { L"Go to", L"Remove", L"Clear table", L"Save table...", L"Copy" });
            Assert::IsTrue (GetMenuLabels (symbols, symbols.GetList(), -1) == std::vector<std::wstring> { L"Clear table", L"Save table...", L"Copy" });
            Assert::IsTrue (GetMenuLabels (symbols, other.GetList(), 0)   == std::vector<std::wstring> { L"none" });

            (void) symbols.AddMenuItems (symbols.GetList(), 0, items);
            items[1].second();

            Assert::AreEqual ((size_t) 1, host.commands.size());
            Assert::IsTrue   (host.commands[0].find ("COUT") != std::string::npos, TextEncoding::NarrowToWide (host.commands[0]).c_str());
        }


        //  A user table loaded from a file unloads it, which clears the
        //  table.
        TEST_METHOD (AUserTableLoadedFromAFileUnloadsIt)
        {
            CassoTheme                               theme    = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost                        host;
            ToolWindow                               window   (theme, host);
            SymbolsPane                              symbols  (window.GetPanePartsForTest(), SymbolsPane::Kind::User);
            std::unique_ptr<DebuggerViewSnapshot>    heap     = std::make_unique<DebuggerViewSnapshot>();
            DebuggerViewSnapshot                   & snapshot = *heap;
            PaneMenuItems                            items;
            auto                                     state    = std::make_shared<DebuggerViewSnapshot::SymbolsState> (*MakeSymbols());



            window.OnCreate();
            symbols.CreateControls();
            symbols.Configure();

            state->tables[1].origins = { "demo.dbg" };
            snapshot.symbols         = state;
            symbols.Apply (snapshot);

            symbols.GetList()->SelectGroup (0);
            Assert::IsTrue (GetMenuLabels (symbols, symbols.GetList(), -1) == std::vector<std::wstring> { L"Unload demo.dbg", L"Save table...", L"Copy" });

            (void) symbols.AddMenuItems (symbols.GetList(), -1, items);
            items[0].second();

            Assert::AreEqual ((size_t) 1, host.commands.size());
            Assert::IsTrue   (host.commands[0].find ("CLEAR") != std::string::npos, TextEncoding::NarrowToWide (host.commands[0]).c_str());
        }
    };
}
