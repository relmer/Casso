#include "Pch.h"

#include "CaptureTests/FakeHostDialogs.h"
#include "Core/UnicodeSymbols.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerWindow.h"
#include "Ui/Debugger/Panes/DisassemblyViews.h"
#include "Ui/Debugger/Panes/LocalsPane.h"

#include "CppUnitTest.h"
#include "Ui/Debugger/Panes/WatchesPane.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WatchesPaneCRowsTests
//
//  The C rows of the Locals pane (the frame's parameters and locals) and of
//  the Watches pane (a C watch's rows below the watch): the triangle and
//  indent of each row that expands, from snapshots built in the test.
//
////////////////////////////////////////////////////////////////////////////////

namespace WatchesPaneCRowsTests
{
    class CRowsHost : public IDebuggerWindowHost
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

        void  RunDebuggerCommandInMode (const std::string &, CommandMode) override {}
        void  RunDebuggerAction       (const DebuggerAction &)            override {}

        bool  TakeDebuggerUpdate (std::shared_ptr<const DebuggerViewSnapshot> &, std::vector<std::string> &) override { return false; }
        bool  TryGetDebuggerPlacement (RECT &)                                   override { return false; }

        IHostDialogs &  GetHostDialogs()         noexcept override { return m_dialogs; }
        std::string     GetDebuggerKeyScheme()            override { return {}; }
        std::string     GetDebuggerLayout()               override { return {}; }
        std::string     GetDebuggerOpenViews()            override { return {}; }

        SourceLookup  FindDebuggerSource         (const DebugSourceFile &, const std::wstring &, const std::string &)                     override { return {}; }
        SourceLookup  MatchDroppedDebuggerSource (const std::vector<DebugSourceFile> &, const std::wstring &, const std::string &, int &) override { return {}; }

    private:
        FakeHostDialogs  m_dialogs;
    };





    class CRowsWindow : public DebuggerWindow
    {
    public:
        CRowsWindow (const CassoTheme & theme, IDebuggerWindowHost & host)
        {
            m_look.SetTheme (&theme);
            m_host = &host;
        }

        using DebuggerWindow::OnCreate;
        using DebuggerWindow::Layout;
        using DebuggerWindow::GetWatchesPane;
        using DebuggerWindow::FindPaneForTest;
        using DebuggerWindow::TakeSnapshot;
        using DebuggerWindow::FocusPaneForTest;
        using DebuggerWindow::ClosePane;
        using DebuggerWindow::SyncCodeOnScreen;
        using DebuggerWindow::GetCodeGroup;

        //  The Autos pane is the front tab by default, so the pane under test
        //  comes forward.
        void  ShowPane (const wchar_t * pszPane)
        {
            FocusPaneForTest (pszPane);
        }
    };





    TEST_CLASS (WatchesPaneCRowsTests)
    {
    public:

        static constexpr int  kPaneWidth      = 1100;
        static constexpr int  kPaneHeight     = 2000;
        static constexpr int  kIdCell         = 1;
        static constexpr int  kNameCell       = 2;
        static constexpr int  kValueCell      = 3;
        static constexpr int  kTypeCell       = 4;
        static constexpr int  kAutosNameCell  = kNameCell - 1;    // the Autos and Locals panes have no ID column
        static constexpr int  kAutosValueCell = kValueCell - 1;


        static CWatchRow MakeRow (const char * name, const char * typeName, const char * value, int depth, bool isExpandable)
        {
            CWatchRow  row;



            row.path         = name;
            row.name         = name;
            row.typeName     = typeName;
            row.value        = value;
            row.depth        = depth;
            row.isExpandable = isExpandable;
            return row;
        }


        //  The window over a snapshot, laid out at 96 dpi.
        struct Rig
        {
            CassoTheme                             theme    = CassoTheme::MakeSkeuomorphic();
            CRowsHost                              host;
            CRowsWindow                            window   { theme, host };
            DxuiDpiScaler                          scaler;
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = std::make_shared<DebuggerViewSnapshot>();
            bool                                   isLocals = false;
            int                                    dpi      = 96;

            explicit Rig (bool locals = false) : isLocals (locals)
            {
            }

            //  The Locals pane or the Watches pane, by what the rig is for.
            WatchesPane &  GetPane()
            {
                return isLocals ? *static_cast<WatchesPane *> (window.FindPaneForTest (DebuggerLayout::kLocals)) : window.GetWatchesPane();
            }

            void  Apply()
            {
                scaler.SetDpi (dpi);

                //  The Locals pane is shown while C debug info is loaded.
                if (isLocals)
                {
                    snapshot->cInfo = std::make_shared<CDebugInfo>();
                }

                window.OnCreate();
                window.Layout (RECT { 0, 0, kPaneWidth, kPaneHeight }, scaler);
                window.TakeSnapshot (snapshot);

                window.ShowPane (isLocals ? DebuggerLayout::kLocals : DebuggerLayout::kWatches);
                window.Layout (RECT { 0, 0, kPaneWidth, kPaneHeight }, scaler);
            }

            //  A Watches pane's list column as the rig's pane has it: the
            //  Locals pane has no ID column.
            int  ToList (int column) const
            {
                return isLocals ? column - 1 : column;
            }

            DxuiEditableGrid *  GetGrid()
            {
                return static_cast<DxuiEditableGrid *> (GetPane().GetList());
            }

            std::wstring  GetText (int row, int column)
            {
                return GetGrid()->GetCellsOfRow (row)[(size_t) ToList (column)].text;
            }

            //  A row's name cell as its text, its depth and its expander, so
            //  a row compares by what is drawn: `b@0 closed`, `count@0 leaf`.
            std::wstring  GetName (int row)
            {
                const DxuiListView::Cell  & cell  = GetGrid()->GetCellsOfRow (row)[(size_t) ToList (kNameCell)];
                const wchar_t             * state = cell.twisty == DxuiListView::Cell::Twisty::Expanded  ? L"open"
                                                  : cell.twisty == DxuiListView::Cell::Twisty::Collapsed ? L"closed"
                                                  :                                                        L"leaf";



                return std::format (L"{}@{} {}", cell.text, cell.treeDepth, state);
            }

            //  A double-click on a row's ID cell, or the Locals pane's Type
            //  cell, which has nothing to edit, so the row is activated rather
            //  than edited. The columns have the widths a paint sets.
            void  DoubleClick (int row)
            {
                RECT                 cell  = {};
                DxuiMouseEvent       click;
                DxuiEditableGrid   * grid  = GetGrid();



                SetColumnWidths();

                Assert::IsTrue (grid->GetCellTextRectPx (row, isLocals ? ToList (kTypeCell) : kIdCell, cell), L"the row's cell is in view");

                click.button      = DxuiMouseButton::Left;
                click.positionDip = { grid->GetBounds().left + (cell.left + cell.right) / 2, grid->GetBounds().top + (cell.top + cell.bottom) / 2 };

                for (int press = 0; press < 2; press++)
                {
                    click.kind = DxuiMouseEventKind::Down;
                    (void) grid->OnMouse (click);
                    click.kind = DxuiMouseEventKind::Up;
                    (void) grid->OnMouse (click);
                }
            }

            //  The columns have the widths a paint sets, so cells have rectangles.
            void  SetColumnWidths()
            {
                std::vector<DxuiEditableGrid::GridColumn>  columns = { { { L"ID",    60,  false, DxuiTextHAlign::Left }, false, false },
                                                                       { { L"Watch", 200, false, DxuiTextHAlign::Left }, true,  true  },
                                                                       { { L"Value", 120, false, DxuiTextHAlign::Left }, true,  false },
                                                                       { { L"Type",  100, true,  DxuiTextHAlign::Left }, false, false } };



                if (isLocals)
                {
                    columns.erase (columns.begin());
                }

                GetGrid()->SetGridColumns (std::move (columns));
            }

            //  Where a row's name text starts, in the list's pixels.
            int  GetNameLeft (int row)
            {
                RECT  cell = {};



                SetColumnWidths();
                Assert::IsTrue (GetGrid()->GetCellTextRectPx (row, ToList (kNameCell), cell), std::format (L"row {} of {}: the name cell is in view", row, GetGrid()->GetRowCount()).c_str());
                return (int) cell.left;
            }

            //  A left-button press at `x` in the list's pixels on a row;
            //  returns whether it opened or closed the row.
            bool  Press (int row, int x)
            {
                RECT            cell  = {};
                DxuiMouseEvent  press;
                std::wstring    name  = GetName (row);



                SetColumnWidths();
                Assert::IsTrue (GetGrid()->GetCellTextRectPx (row, ToList (kNameCell), cell), L"the row's name cell is in view");

                press.kind        = DxuiMouseEventKind::Down;
                press.button      = DxuiMouseButton::Left;
                press.positionDip = { GetGrid()->GetBounds().left + x, GetGrid()->GetBounds().top + (cell.top + cell.bottom) / 2 };
                (void) GetGrid()->AsControl().OnMouse (press);

                return GetName (row) != name;
            }

            //  A press of an arrow key with the row selected; returns whether
            //  it opened or closed the row, or selected another.
            bool  PressArrow (int row, WPARAM vk)
            {
                DxuiKeyEvent       key;
                DxuiEditableGrid * grid = GetGrid();
                std::wstring       name = GetName (row);



                grid->SetSelectedRow (row);
                key.kind = DxuiKeyEventKind::Down;
                key.vk   = vk;
                (void) grid->OnKey (key);

                return GetName (row) != name || grid->GetSelectedRow() != row;
            }

            //  The list row whose Watch cell has the text, or -1.
            int  FindRow (const std::wstring & name)
            {
                for (int row = 0; row < GetGrid()->GetDataRowCount(); row++)
                {
                    if (GetName (row) == name)
                    {
                        return row;
                    }
                }

                return -1;
            }
        };

        static std::wstring  GetClosed (const wchar_t * name, int depth = 0)
        {
            return std::format (L"{}@{} closed", name, depth);
        }


        static std::wstring  GetOpen (const wchar_t * name, int depth = 0)
        {
            return std::format (L"{}@{} open", name, depth);
        }


        static std::wstring  GetLeaf (const wchar_t * name, int depth = 0)
        {
            return std::format (L"{}@{} leaf", name, depth);
        }


        //  A frame's locals are the Locals pane's rows, a value that expands
        //  is closed with its members out of sight, and a scalar has a blank
        //  where the triangle would be.
        TEST_METHOD (LocalsAreTheLocalsPanesRowsAndExpandableOnesStartClosed)
        {
            Rig  rig (true);



            rig.snapshot->cLocals = { MakeRow ("b",     "ball *", "$0FF0", 0, true),
                                      MakeRow ("x",     "uint8_t", "5",    1, false),
                                      MakeRow ("y",     "uint8_t", "3",    1, false),
                                      MakeRow ("count", "uint8_t", "7",    0, false) };
            rig.Apply();

            Assert::AreEqual (2, rig.GetGrid()->GetRowCount(), L"b and count, with no heading and no add row");
            Assert::AreEqual (GetClosed (L"b"),     rig.GetName (0));
            Assert::AreEqual (GetLeaf   (L"count"), rig.GetName (1), L"the members of b are hidden");
            Assert::AreEqual (std::wstring (L"$0FF0"),  rig.GetText (0, kValueCell));
            Assert::AreEqual (std::wstring (L"ball *"), rig.GetText (0, kTypeCell));
            Assert::AreEqual (std::wstring (L"7"),      rig.GetText (1, kValueCell));
        }


        //  The Auto rows are the Autos pane's: the Watches pane has none of them.
        TEST_METHOD (AutoRowsAreInTheAutosPaneAndNotInTheWatchesPane)
        {
            Rig                                  rig;
            DebuggerViewSnapshot::AutoWatchLine  line;
            WatchesPane                        * autos = nullptr;



            line.key   = "R:A";
            line.label = "A";
            line.value = "42";

            rig.snapshot->autoWatches = { line };
            rig.Apply();

            autos = static_cast<WatchesPane *> (rig.window.FindPaneForTest (DebuggerLayout::kAutos));

            Assert::AreEqual (1, static_cast<DxuiEditableGrid *> (autos->GetList())->GetRowCount(), L"A, with no heading and no add row");
            Assert::AreEqual (std::wstring (L"A"),  static_cast<DxuiEditableGrid *> (autos->GetList())->GetCellsOfRow (0)[(size_t) kAutosNameCell].text);
            Assert::AreEqual (std::wstring (L"42"), static_cast<DxuiEditableGrid *> (autos->GetList())->GetCellsOfRow (0)[(size_t) kAutosValueCell].text);
            Assert::AreEqual (1, rig.GetGrid()->GetRowCount(), L"the Watches pane has only its add row");
        }


        //  A C stop's Auto rows are expressions with their members under them:
        //  a pointer starts closed, and a pointer whose member the previous
        //  statement assigned is red, not italic.
        TEST_METHOD (CAutoRowsStartClosedAndTheAssignedOneIsRed)
        {
            Rig                                      rig;
            DebuggerViewSnapshot::CAutoWatch         base;
            DebuggerViewSnapshot::CAutoWatch         plain;
            DebuggerViewSnapshot::AutoWatchLine      line;
            WatchesPane                            * autos = nullptr;
            DxuiEditableGrid                       * grid  = nullptr;



            base.key   = "p";
            base.rows  = { MakeRow ("p", "point *", "$0FF0", 0, true), MakeRow ("x", "uint8_t", "5", 1, false) };
            base.isPrevious    = true;
            base.assignedPaths = { "p", "x" };
            plain.key  = "count";
            plain.rows = { MakeRow ("count", "unsigned int", "7", 0, false) };

            line.key   = "R:A";
            line.label = "A";
            rig.snapshot->autoWatches    = { line };
            rig.snapshot->isAtSourceLine = true;
            rig.snapshot->cAutoWatches   = { base, plain };
            rig.Apply();

            autos = static_cast<WatchesPane *> (rig.window.FindPaneForTest (DebuggerLayout::kAutos));
            grid  = static_cast<DxuiEditableGrid *> (autos->GetList());

            Assert::AreEqual (2, grid->GetRowCount(), L"p closed with its member hidden, and count");
            Assert::AreEqual (std::wstring (L"p"),    grid->GetCellsOfRow (0)[(size_t) kAutosNameCell].text);
            Assert::IsTrue   (grid->GetCellsOfRow (0)[(size_t) kAutosNameCell].twisty == DxuiListView::Cell::Twisty::Collapsed, L"p starts closed");
            Assert::AreEqual (std::wstring (L"count"), grid->GetCellsOfRow (1)[(size_t) kAutosNameCell].text);
            Assert::AreNotEqual (grid->GetCellsOfRow (1)[(size_t) kAutosValueCell].argb, grid->GetCellsOfRow (0)[(size_t) kAutosValueCell].argb, L"p is red");
            Assert::IsTrue      (grid->GetCellsOfRow (0)[(size_t) kAutosNameCell].weight != DxuiFontWeight::Italic, L"no italics");
        }


        //  With Show source code on, a disassembly view has the C lines among the
        //  instructions, so the pane lists both; with it off, the instruction's only.
        TEST_METHOD (ADisassemblyWithItsSourceListsBothKindsOfAutoRows)
        {
            Rig                                  rig;
            DebuggerViewSnapshot::AutoWatchLine  line;
            DebuggerViewSnapshot::CAutoWatch     watch;
            auto                                 getNames = [&rig]
            {
                DxuiEditableGrid  * grid = static_cast<DxuiEditableGrid *> (static_cast<WatchesPane *> (rig.window.FindPaneForTest (DebuggerLayout::kAutos))->GetList());
                std::wstring        names;



                for (int row = 0; row < grid->GetRowCount(); row++)
                {
                    names += grid->GetCellsOfRow (row)[(size_t) kAutosNameCell].text + L" ";
                }

                return names;
            };



            line.key   = "R:A";
            line.label = "A";
            watch.key  = "count";
            watch.rows = { MakeRow ("count", "unsigned int", "7", 0, false) };

            rig.snapshot->source.emplace();
            rig.snapshot->autoWatches    = { line };
            rig.snapshot->isAtSourceLine = true;
            rig.snapshot->cAutoWatches   = { watch };
            rig.Apply();
            rig.window.ClosePane        (DebuggerLayout::GetSourcePaneId (0));
            rig.window.FocusPaneForTest (DebuggerLayout::GetCodePaneId (0));

            if (!rig.window.GetCodeGroup().IsSourceShown())
            {
                rig.window.GetCodeGroup().ToggleOption (DisassemblyOptions::Option::Source);
            }

            rig.window.Layout (RECT { 0, 0, kPaneWidth, kPaneHeight }, rig.scaler);
            rig.window.SyncCodeOnScreen();
            Assert::AreEqual (std::wstring (L"count A "), getNames());

            rig.window.GetCodeGroup().ToggleOption (DisassemblyOptions::Option::Source);
            rig.window.SyncCodeOnScreen();
            Assert::AreEqual (std::wstring (L"A "), getNames());
        }


        //  The Watches pane has no locals: a frame's locals are in the Locals pane.
        TEST_METHOD (TheWatchesPaneHasNoLocals)
        {
            Rig  rig;



            rig.snapshot->cLocals = { MakeRow ("count", "uint8_t", "7", 0, false) };
            rig.Apply();

            Assert::AreEqual (1, rig.GetGrid()->GetRowCount(), L"only the add row");
        }


        //  The list's columns as their titles, the hidden gripper's included.
        static std::wstring  GetTitles (const DxuiListView & list)
        {
            std::wstring  titles;



            for (size_t c = 0; c < list.GetColumnCount(); c++)
            {
                titles += (list.IsColumnVisible (c) ? L"" : L"-") + list.GetColumnAt (c).title + L"|";
            }

            return titles;
        }


        //  Only the Watches pane has the ID and Keep for columns. The Autos and
        //  Locals panes list Name, Value and Type, and the row gripper is hidden in every pane.
        //  The Watches pane's Bank column is hidden on a machine without banks.
        TEST_METHOD (OnlyTheWatchesPaneHasTheIdColumn)
        {
            Rig            rig;
            WatchesPane  * autos  = nullptr;
            WatchesPane  * locals = nullptr;



            rig.Apply();

            autos  = static_cast<WatchesPane *> (rig.window.FindPaneForTest (DebuggerLayout::kAutos));
            locals = static_cast<WatchesPane *> (rig.window.FindPaneForTest (DebuggerLayout::kLocals));

            Assert::IsNotNull (autos);
            Assert::IsNotNull (locals);
            Assert::AreEqual  (std::wstring (L"-|ID|Watch|Value|Type|Keep for|-Bank|"), GetTitles (*rig.GetGrid()));
            Assert::AreEqual  (std::wstring (L"-|Name|Value|Type|"),     GetTitles (*autos->GetList()));
            Assert::AreEqual  (std::wstring (L"-|Name|Value|Type|"),     GetTitles (*locals->GetList()));
        }


        //  A frame with no locals has no rows, and the Locals pane has no add row.
        TEST_METHOD (NoLocalsHaveNoRows)
        {
            Rig  rig (true);



            rig.Apply();

            Assert::AreEqual (0, rig.GetGrid()->GetRowCount());
        }


        //  Activating a row that expands opens it: its members are listed under
        //  it, indented a level, and activating it again closes it.
        TEST_METHOD (ActivatingAnExpandableRowOpensAndClosesIt)
        {
            Rig  rig (true);
            int  row = 0;



            rig.snapshot->cLocals = { MakeRow ("b",     "ball *", "$0FF0", 0, true),
                                      MakeRow ("x",     "uint8_t", "5",    1, false),
                                      MakeRow ("count", "uint8_t", "7",    0, false) };
            rig.Apply();

            row = rig.FindRow (GetClosed (L"b"));
            Assert::IsTrue (row >= 0, L"b is listed closed");

            rig.DoubleClick (row);

            Assert::AreEqual (GetOpen (L"b"), rig.GetName (row), L"b is open");
            Assert::AreEqual (GetLeaf (L"x", 1), rig.GetName (row + 1), L"its member, one level in");
            Assert::AreEqual (GetLeaf (L"count"), rig.GetName (row + 2));

            rig.DoubleClick (row);

            Assert::AreEqual (GetClosed (L"b"), rig.GetName (row), L"b is closed again");
            Assert::AreEqual (GetLeaf (L"count"), rig.GetName (row + 1), L"the member is hidden");
        }


        //  The Right arrow opens a closed row that expands, and the Left arrow
        //  closes an open one.
        TEST_METHOD (RightOpensAndLeftClosesAnExpandableRow)
        {
            Rig  rig (true);
            int  row = 0;



            rig.snapshot->cLocals = { MakeRow ("b",     "ball *", "$0FF0", 0, true),
                                      MakeRow ("x",     "uint8_t", "5",    1, false),
                                      MakeRow ("count", "uint8_t", "7",    0, false) };
            rig.Apply();

            row = rig.FindRow (GetClosed (L"b"));
            Assert::IsTrue (row >= 0, L"b is listed closed");

            Assert::IsFalse (rig.PressArrow (row, VK_LEFT), L"Left on a closed top-level row has nothing to do");
            Assert::IsTrue  (rig.PressArrow (row, VK_RIGHT));
            Assert::AreEqual (GetOpen (L"b"), rig.GetName (row), L"b is open");
            Assert::AreEqual (GetLeaf (L"x", 1), rig.GetName (row + 1), L"its member is listed");

            Assert::IsTrue (rig.PressArrow (row, VK_LEFT));
            Assert::AreEqual (GetClosed (L"b"), rig.GetName (row), L"b is closed");
            Assert::AreEqual (GetLeaf (L"count"), rig.GetName (row + 1), L"the member is hidden");
        }


        //  The Right arrow on a row that doesn't expand does nothing, and on
        //  one that is open it selects the first member; the Left arrow on a
        //  member selects its parent.
        TEST_METHOD (LeftOnAMemberSelectsItsParent)
        {
            Rig  rig (true);
            int  row = 0;



            rig.snapshot->cLocals = { MakeRow ("b",     "ball *", "$0FF0", 0, true),
                                      MakeRow ("x",     "uint8_t", "5",    1, false),
                                      MakeRow ("count", "uint8_t", "7",    0, false) };
            rig.Apply();

            row = rig.FindRow (GetClosed (L"b"));
            Assert::IsTrue (rig.PressArrow (row, VK_RIGHT));

            Assert::IsFalse (rig.PressArrow (row + 1, VK_RIGHT), L"x is a scalar");
            Assert::IsTrue  (rig.PressArrow (row, VK_RIGHT),     L"b is open already");
            Assert::AreEqual (row + 1, rig.GetGrid()->GetSelectedRow(), L"so its member is selected");

            Assert::IsTrue (rig.PressArrow (row + 1, VK_LEFT));
            Assert::AreEqual (row, rig.GetGrid()->GetSelectedRow(), L"the parent is selected");
            Assert::AreEqual (GetOpen (L"b"), rig.GetName (row), L"and stays open");
        }


        //  A manual C watch opens and closes with the arrow keys too.
        TEST_METHOD (ArrowsOpenAndCloseACWatch)
        {
            Rig                               rig;
            DebuggerViewSnapshot::WatchLine   watch;
            int                               row = 0;



            watch.id         = 4;
            watch.expression = "pos";
            watch.value      = "{...}";
            watch.enabled    = true;
            watch.cRows      = { MakeRow ("pos", "point", "{...}", 0, true),
                                 MakeRow ("x",   "uint8_t", "10",  1, false) };
            rig.snapshot->watches = { watch };
            rig.Apply();

            row = rig.FindRow (GetClosed (L"pos"));
            Assert::IsTrue (rig.PressArrow (row, VK_RIGHT));
            Assert::AreEqual (3, rig.GetGrid()->GetRowCount(), L"the watch, its member, and the add row");

            Assert::IsTrue (rig.PressArrow (row, VK_LEFT));
            Assert::AreEqual (2, rig.GetGrid()->GetRowCount(), L"the watch and the add row");
        }


        //  A row whose value could not be read has why as its value, in the
        //  error color.
        TEST_METHOD (AnErrorRowsValueIsInTheErrorColor)
        {
            Rig       rig (true);
            CWatchRow bad = MakeRow ("pos", "point", "optimized out", 0, false);



            bad.isError = true;
            rig.snapshot->cLocals = { bad, MakeRow ("count", "uint8_t", "7", 0, false) };
            rig.Apply();

            Assert::AreEqual (std::wstring (L"optimized out"), rig.GetText (0, kValueCell));
            Assert::AreEqual (rig.theme.ErrorForeground(), rig.GetGrid()->GetCellsOfRow (0)[(size_t) rig.ToList (kValueCell)].argb);
            Assert::AreNotEqual (rig.theme.ErrorForeground(), rig.GetGrid()->GetCellsOfRow (1)[(size_t) rig.ToList (kValueCell)].argb, L"a value is not");
        }


        //  A value not live here is a short dimmed placeholder, in no error
        //  color, with where it is live in its tip.
        TEST_METHOD (AValueNotLiveHereIsDimmedWithWhereItIsLiveInItsTip)
        {
            Rig       rig (true);
            CWatchRow gone = MakeRow ("whole", "uint8_t", "<not live here>", 0, false);



            gone.isError   = true;
            gone.isMissing = true;
            gone.detail    = "in RC23 from $21D5 to $21E9";
            rig.snapshot->cLocals = { gone };
            rig.Apply();

            Assert::AreEqual    (std::wstring (L"<not live here>"), rig.GetText (0, kValueCell));
            Assert::IsTrue      (rig.GetGrid()->GetCellsOfRow (0)[(size_t) rig.ToList (kValueCell)].dim);
            Assert::AreNotEqual (rig.theme.ErrorForeground(), rig.GetGrid()->GetCellsOfRow (0)[(size_t) rig.ToList (kValueCell)].argb);
            Assert::AreEqual    (std::wstring (L"Not live here. It is in RC23 from $21D5 to $21E9."), rig.GetGrid()->GetCellsOfRow (0)[(size_t) rig.ToList (kValueCell)].tip);
        }


        //  A C watch is one row with its ID, the first C row's name
        //  and type, and the value as text; what is under a value that
        //  expands is listed after it only when it is open.
        TEST_METHOD (ACWatchIsOneRowWithItsMembersUnderItOnceOpen)
        {
            Rig                               rig;
            DebuggerViewSnapshot::WatchLine   watch;
            int                               row = 0;



            watch.id         = 4;
            watch.expression = "pos";
            watch.value      = "{...}";
            watch.enabled    = true;
            watch.cRows      = { MakeRow ("pos", "point", "{...}", 0, true),
                                 MakeRow ("x",   "uint8_t", "10",  1, false),
                                 MakeRow ("y",   "uint8_t", "11",  1, false) };
            rig.snapshot->watches = { watch };
            rig.Apply();

            row = rig.FindRow (GetClosed (L"pos"));
            Assert::IsTrue   (row >= 0, L"the watch's name has a triangle");
            Assert::AreEqual (std::wstring (L"4"),     rig.GetText (row, kIdCell));
            Assert::AreEqual (std::wstring (L"point"), rig.GetText (row, kTypeCell), L"the C type");
            Assert::AreEqual (2, rig.GetGrid()->GetRowCount(), L"the watch and the add row");

            rig.DoubleClick (row);

            Assert::AreEqual (GetOpen (L"pos"), rig.GetName (row));
            Assert::AreEqual (4, rig.GetGrid()->GetRowCount(), L"the members join the watch");
            Assert::AreEqual (GetLeaf (L"x", 1), rig.GetName (row + 1));
            Assert::AreEqual (std::wstring (L"11"), rig.GetText (row + 2, kValueCell));
        }


        //  A C watch that is a scalar has no triangle and no rows under it.
        TEST_METHOD (AScalarCWatchHasNoMembers)
        {
            Rig                               rig;
            DebuggerViewSnapshot::WatchLine   watch;



            watch.id         = 0;
            watch.expression = "bounces";
            watch.value      = "7";
            watch.enabled    = true;
            watch.cRows      = { MakeRow ("bounces", "unsigned int", "7", 0, false) };
            rig.snapshot->watches = { watch };
            rig.Apply();

            Assert::AreEqual (2, rig.GetGrid()->GetRowCount(), L"the watch and the add row");
            Assert::AreEqual (GetLeaf (L"bounces", -1), rig.GetName (0), L"a list with nothing to expand has no slot");
            Assert::AreEqual (std::wstring (L"unsigned int"), rig.GetText (0, kTypeCell));
        }

        //  Name cells at one depth start at the same x whether the local
        //  expands or not. A member is one step in, and the expander is in the
        //  step before the name.
        TEST_METHOD (NamesAtOneDepthLineUpAndMembersAreOneStepIn)
        {
            Rig  rig (true);
            int  step = 0;



            rig.snapshot->cLocals = { MakeRow ("b",     "ball *",  "$0FF0", 0, true),
                                      MakeRow ("x",     "uint8_t", "5",     1, false),
                                      MakeRow ("count", "uint8_t", "7",     0, false) };
            rig.Apply();

            step = rig.GetGrid()->GetTreeStepPx();

            Assert::AreEqual (rig.GetNameLeft (0), rig.GetNameLeft (1), L"the local that expands and the one that does not");

            rig.Press (0, rig.GetNameLeft (0) - step / 2);

            Assert::AreEqual (rig.GetNameLeft (0) + step, rig.GetNameLeft (1), L"the member is one step in");
        }


        //  A single press in the slot before the name opens and closes the row,
        //  and the slot is at least a row's height wide; a press on the name
        //  does not.
        TEST_METHOD (APressOnTheExpanderTogglesTheRow)
        {
            Rig   rig (true);
            int   row  = 0;
            int   left = 0;
            RECT  cell = {};



            rig.snapshot->cLocals = { MakeRow ("b",     "ball *",  "$0FF0", 0, true),
                                      MakeRow ("x",     "uint8_t", "5",     1, false) };
            rig.Apply();

            row  = rig.FindRow (GetClosed (L"b"));
            left = rig.GetNameLeft (row);
            (void) rig.GetGrid()->GetCellTextRectPx (row, rig.ToList (kNameCell), cell);

            Assert::IsFalse  (rig.Press (row, left + 1), L"a press on the name");
            Assert::AreEqual (GetClosed (L"b"), rig.GetName (row));

            Assert::IsTrue   (rig.Press (row, left - (int) (cell.bottom - cell.top)), L"the far edge of a row-height slot");
            Assert::AreEqual (GetOpen (L"b"), rig.GetName (row));

            Assert::IsTrue   (rig.Press (row, left - 1));
            Assert::AreEqual (GetClosed (L"b"), rig.GetName (row));
        }


        //  A scalar has no expander to press.
        TEST_METHOD (APressBeforeAScalarsNameDoesNothing)
        {
            Rig  rig (true);



            rig.snapshot->cLocals = { MakeRow ("count", "uint8_t", "7", 0, false) };
            rig.Apply();

            Assert::IsFalse (rig.Press (0, rig.GetNameLeft (0) - 1));
        }


        //  A list with no row that expands has no slot for an expander: the
        //  names start at the column's left edge, as in any other list.
        TEST_METHOD (AListWithNothingToExpandHasNoSlotBeforeItsNames)
        {
            std::unique_ptr<Rig>                   localsOwner = std::make_unique<Rig> (true);   // heap: two rigs overflow the frame (C6262)
            std::unique_ptr<Rig>                   rigOwner    = std::make_unique<Rig>();       // heap: two rigs overflow the frame (C6262)
            Rig                                  & locals      = *localsOwner;
            Rig                                  & rig         = *rigOwner;
            DebuggerViewSnapshot::AutoWatchLine    line;
            WatchesPane                          * autos       = nullptr;



            locals.snapshot->cLocals = { MakeRow ("count", "uint8_t", "7", 0, false),
                                         MakeRow ("n",     "uint8_t", "2", 0, false) };
            locals.Apply();

            Assert::IsTrue (locals.GetGrid()->GetCellsOfRow (0)[(size_t) locals.ToList (kNameCell)].treeDepth < 0, L"Locals with only scalars");
            Assert::IsTrue (locals.GetGrid()->GetCellsOfRow (1)[(size_t) locals.ToList (kNameCell)].treeDepth < 0);

            line.key   = "R:A";
            line.label = "A";
            line.value = "42";

            rig.snapshot->autoWatches = { line };
            rig.Apply();

            autos = static_cast<WatchesPane *> (rig.window.FindPaneForTest (DebuggerLayout::kAutos));

            Assert::IsTrue (static_cast<DxuiEditableGrid *> (autos->GetList())->GetCellsOfRow (0)[(size_t) kAutosNameCell].treeDepth < 0, L"Autos with only registers");
        }


        //  The arrow is the first thing of an expandable row, and a row beside
        //  it that does not expand starts its name at the same x, so the names
        //  at one depth line up.
        TEST_METHOD (ALocalThatExpandsAndOneBesideItLineUpAtTheNameColumnsEdge)
        {
            Rig  rig (true);



            rig.snapshot->cLocals = { MakeRow ("count", "uint8_t", "7",     0, false),
                                      MakeRow ("b",     "ball *",  "$0FF0", 0, true) };
            rig.Apply();

            Assert::AreEqual (0, rig.GetGrid()->GetCellsOfRow (0)[(size_t) rig.ToList (kNameCell)].treeDepth, L"the scalar has the slot, so it lines up");
            Assert::AreEqual (0, rig.GetGrid()->GetCellsOfRow (1)[(size_t) rig.ToList (kNameCell)].treeDepth, L"the arrow is at the first depth");
            Assert::AreEqual (rig.GetNameLeft (0), rig.GetNameLeft (1));
        }


        //  The click target is at least a row high at 200 percent too.
        TEST_METHOD (TheExpanderTargetIsARowHighAtAHigherDpi)
        {
            Rig   rig (true);
            int   row  = 0;
            int   left = 0;
            RECT  cell = {};



            rig.dpi               = 192;
            rig.snapshot->cLocals = { MakeRow ("b", "ball *", "$0FF0", 0, true) };
            rig.Apply();

            row  = rig.FindRow (GetClosed (L"b"));
            left = rig.GetNameLeft (row);
            (void) rig.GetGrid()->GetCellTextRectPx (row, rig.ToList (kNameCell), cell);

            Assert::IsTrue (rig.Press (row, left - (int) (cell.bottom - cell.top)), L"the far edge of a row-high target");
            Assert::AreEqual (GetOpen (L"b"), rig.GetName (row));
        }
    };
}
