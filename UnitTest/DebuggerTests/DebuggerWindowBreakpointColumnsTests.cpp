#include "Pch.h"

#include "CaptureTests/FakeHostDialogs.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerWindow.h"

#include "CppUnitTest.h"
#include "Ui/Debugger/Panes/BreakpointsPane.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerBreakpointColumnsTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ColumnsHost
    //
    //  A host that keeps the open views it was given and offers saved ones.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class ColumnsHost : public IDebuggerWindowHost
    {
    public:
        void  RunDebuggerCommand      (const std::string &)                      override {}
        void  PauseDebugger           ()                                         override {}
        void  SetDebuggerCodeLines    (int, int)                                 override {}
        void  SetDebuggerCodeAddress  (std::optional<Word>, int)                 override {}
        void  SetDebuggerCodeTop      (Word, int)                                override {}
        void  SetDebuggerFollowView   (int)                                      override {}
        void  CloseDebuggerCodeView   (int)                                      override {}
        void  SetDebuggerTraceTop     (std::optional<uint64_t>)                  override {}
        void  GoToDebuggerMemory      (int, const std::string &)                 override {}
        void  ScrollDebuggerCode      (int, int)                                 override {}
        void  OnDebuggerWindowClosed  ()                                         override {}
        void  SetDebuggerKeyScheme    (const std::string &)                      override {}
        void  SetDebuggerLayout       (const std::string &)                      override {}
        void  SetDebuggerPlacement    (const RECT &)                             override {}

        void  SetDebuggerMemoryWindow (int window, std::optional<Word> address) override
        {
            if (!address.has_value())
            {
                closedMemory.push_back (window);
            }
        }

        void  RunDebuggerCommandInMode (const std::string &, CommandMode) override {}

        bool  TakeDebuggerUpdate (std::shared_ptr<const DebuggerViewSnapshot> &, std::vector<std::string> &) override { return false; }
        bool  TryGetDebuggerPlacement (RECT &)                                   override { return false; }

        IHostDialogs &  GetHostDialogs()         noexcept override { return m_dialogs; }
        std::string     GetDebuggerKeyScheme()            override { return {}; }
        std::string     GetDebuggerLayout()               override { return {}; }
        std::string     GetDebuggerOpenViews()            override { return saved; }

        void  SetDebuggerOpenViews (const std::string & text) override { written = text; }

        SourceLookup  FindDebuggerSource         (const DebugSourceFile &, const std::wstring &, const std::string &)                     override { return {}; }
        SourceLookup  MatchDroppedDebuggerSource (const std::vector<DebugSourceFile> &, const std::wstring &, const std::string &, int &) override { return {}; }

        std::vector<int>  closedMemory;
        std::string       saved;
        std::string       written;

    private:
        FakeHostDialogs  m_dialogs;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ColumnsWindow
    //
    //  The debugger window with its controls built and no HWND.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class ColumnsWindow : public DebuggerWindow
    {
    public:
        ColumnsWindow (const CassoTheme & theme, IDebuggerWindowHost & host)
        {
            m_look.SetTheme (&theme);
            m_host  = &host;
        }

        using DebuggerWindow::OnCreate;
        using DebuggerWindow::Layout;
        using DebuggerWindow::ApplyBreakpoints;
        using DebuggerWindow::GetBreakpointsPane;
        using DebuggerWindow::SetSnapshotForTest;
        using DebuggerWindow::KeepOpenViews;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DebuggerWindowBreakpointColumnsTests
    //
    //  The breakpoints pane shows Name, Condition, Hit count and Kind by
    //  default; a column chosen from the pane's menu is kept with the open
    //  views and comes back on reopen, as does a choice saved before Kind was
    //  added; and a heading sorts the rows, each row still acting on its own
    //  breakpoint.
    //
    ////////////////////////////////////////////////////////////////////////////////

    using Column = BreakpointColumns::Column;



    static std::shared_ptr<DebuggerViewSnapshot> MakeSnapshot()
    {
        std::shared_ptr<DebuggerViewSnapshot>  snapshot = std::make_shared<DebuggerViewSnapshot>();
        uint32_t                               hits[]   = { 10, 2, 7 };



        for (int i = 0; i < 3; i++)
        {
            DebuggerViewSnapshot::BreakpointLine  bp;

            bp.id           = i + 1;
            bp.address      = (Word) (0x0300 + i);
            bp.info.id      = bp.id;
            bp.info.address = bp.address;
            bp.info.hits    = hits[i];
            snapshot->breakpoints.push_back (bp);
        }

        return snapshot;
    }



    TEST_CLASS (DebuggerWindowBreakpointColumnsTests)
    {
    public:

        TEST_METHOD (NameConditionHitCountAndKindShowByDefault)
        {
            CassoTheme     theme  = CassoTheme::MakeSkeuomorphic();
            ColumnsHost    host;
            ColumnsWindow  window (theme, host);



            window.OnCreate();

            Assert::AreEqual (BreakpointColumns::kCount, window.GetBreakpointsPane().GetList()->GetColumnCount());
            Assert::IsTrue   (window.GetBreakpointsPane().GetList()->IsColumnVisible ((size_t) Column::Name));
            Assert::IsTrue   (window.GetBreakpointsPane().GetList()->IsColumnVisible ((size_t) Column::Condition));
            Assert::IsTrue   (window.GetBreakpointsPane().GetList()->IsColumnVisible ((size_t) Column::HitCount));
            Assert::IsTrue   (window.GetBreakpointsPane().GetList()->IsColumnVisible ((size_t) Column::Kind));
            Assert::IsTrue   (window.GetBreakpointsPane().GetList()->IsColumnVisible ((size_t) Column::Trigger));
            Assert::IsFalse  (window.GetBreakpointsPane().GetList()->IsColumnVisible ((size_t) Column::Symbol));
            Assert::IsFalse  (window.GetBreakpointsPane().GetList()->IsColumnVisible ((size_t) Column::Data));
        }


        TEST_METHOD (AColumnChosenIsSavedAndNameAlwaysShows)
        {
            CassoTheme     theme  = CassoTheme::MakeSkeuomorphic();
            ColumnsHost    host;
            ColumnsWindow  window (theme, host);



            window.OnCreate();
            window.SetSnapshotForTest (MakeSnapshot());
            window.KeepOpenViews();

            window.GetBreakpointsPane().ToggleColumn (Column::Data);
            window.GetBreakpointsPane().ToggleColumn (Column::Name);

            Assert::IsTrue (window.GetBreakpointsPane().GetList()->IsColumnVisible ((size_t) Column::Data));
            Assert::IsTrue (window.GetBreakpointsPane().GetList()->IsColumnVisible ((size_t) Column::Name), L"Name cannot be hidden");
            Assert::IsTrue (BreakpointColumns::ParseShown (host.written)[(size_t) Column::Data], L"the choice is saved");
        }


        TEST_METHOD (TheSavedColumnsComeBackOnReopen)
        {
            CassoTheme                theme  = CassoTheme::MakeSkeuomorphic();
            ColumnsHost               host;
            ColumnsWindow             window (theme, host);
            BreakpointColumns::Shown  shown  = BreakpointColumns::GetDefaultShown();



            shown[(size_t) Column::Condition] = false;
            shown[(size_t) Column::Address]   = true;
            host.saved                        = "follow=1" + BreakpointColumns::FormatShown (shown);

            window.OnCreate();
            window.SetSnapshotForTest (MakeSnapshot());
            window.KeepOpenViews();

            Assert::IsFalse (window.GetBreakpointsPane().GetList()->IsColumnVisible ((size_t) Column::Condition));
            Assert::IsTrue  (window.GetBreakpointsPane().GetList()->IsColumnVisible ((size_t) Column::Address));
        }


        TEST_METHOD (AChoiceSavedBeforeKindComesBackWithSymbolAndWithoutFilter)
        {
            CassoTheme     theme  = CassoTheme::MakeSkeuomorphic();
            ColumnsHost    host;
            ColumnsWindow  window (theme, host);



            //  Name, Labels, Filter and Data, in the columns' order before Kind.
            host.saved = "follow=1 bpcols=215";

            window.OnCreate();
            window.SetSnapshotForTest (MakeSnapshot());
            window.KeepOpenViews();

            Assert::AreEqual (BreakpointColumns::kCount, window.GetBreakpointsPane().GetList()->GetColumnCount());
            Assert::IsTrue   (window.GetBreakpointsPane().GetList()->IsColumnVisible ((size_t) Column::Symbol),    L"Labels shows as Symbol");
            Assert::IsTrue   (window.GetBreakpointsPane().GetList()->IsColumnVisible ((size_t) Column::Data));
            Assert::IsTrue   (window.GetBreakpointsPane().GetList()->IsColumnVisible ((size_t) Column::Kind),      L"Kind is new");
            Assert::IsTrue   (window.GetBreakpointsPane().GetList()->IsColumnVisible ((size_t) Column::Trigger),   L"so is Trigger");
            Assert::IsFalse  (window.GetBreakpointsPane().GetList()->IsColumnVisible ((size_t) Column::Condition));
            Assert::IsFalse  (window.GetBreakpointsPane().GetList()->IsColumnVisible ((size_t) Column::WhenHit),   L"Filter's choice goes nowhere");
        }


        TEST_METHOD (AHeadingSortsTheRowsAndEachRowKeepsItsBreakpoint)
        {
            CassoTheme     theme  = CassoTheme::MakeSkeuomorphic();
            ColumnsHost    host;
            ColumnsWindow  window (theme, host);



            window.OnCreate();
            window.SetSnapshotForTest (MakeSnapshot());
            window.ApplyBreakpoints();

            Assert::AreEqual (1, window.GetBreakpointsPane().GetBreakpointOfRow (0)->id, L"the engine's order before any sort");

            window.GetBreakpointsPane().Sort (Column::HitCount);
            Assert::AreEqual (2, window.GetBreakpointsPane().GetBreakpointOfRow (0)->id, L"fewest hits first");
            Assert::AreEqual (1, window.GetBreakpointsPane().GetBreakpointOfRow (2)->id);

            window.GetBreakpointsPane().Sort (Column::HitCount);
            Assert::AreEqual (1, window.GetBreakpointsPane().GetBreakpointOfRow (0)->id, L"a second click turns it around");
        }


        //  The selection follows its breakpoint when a snapshot reorders the
        //  rows, so Delete, Go to and Rename act on the breakpoint picked.
        TEST_METHOD (TheSelectionFollowsItsBreakpointWhenTheRowsReorder)
        {
            CassoTheme                             theme    = CassoTheme::MakeSkeuomorphic();
            ColumnsHost                            host;
            ColumnsWindow                          window   (theme, host);
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = MakeSnapshot();
            DxuiListView                         * list     = nullptr;



            window.OnCreate();
            window.SetSnapshotForTest (snapshot);
            window.ApplyBreakpoints();
            window.GetBreakpointsPane().Sort (Column::HitCount);

            list = window.GetBreakpointsPane().GetList();
            list->SetSelectedRow (0);
            Assert::AreEqual (2, window.GetBreakpointsPane().GetBreakpointOfRow (list->GetSelectedRow())->id, L"the fewest hits, selected");

            snapshot                                = MakeSnapshot();
            snapshot->breakpoints[1].info.hits      = 20;
            window.SetSnapshotForTest (snapshot);
            window.ApplyBreakpoints();

            Assert::AreEqual (2, window.GetBreakpointsPane().GetBreakpointOfRow (list->GetSelectedRow())->id, L"still breakpoint 2, now in another row");
        }


        TEST_METHOD (BankIsHiddenOnAMachineWithoutBanks)
        {
            CassoTheme     theme  = CassoTheme::MakeSkeuomorphic();
            ColumnsHost    host;
            ColumnsWindow  window (theme, host);



            window.OnCreate();
            window.SetSnapshotForTest (MakeSnapshot());
            window.ApplyBreakpoints();

            Assert::IsFalse (window.GetBreakpointsPane().GetList()->IsColumnVisible ((size_t) Column::Bank));
            Assert::IsFalse (BreakpointColumns::IsInMenu (Column::Bank), L"the column menu does not offer it");
        }


        TEST_METHOD (BankShowsEachBreakpointsBankOnAnApple3)
        {
            CassoTheme                             theme    = CassoTheme::MakeSkeuomorphic();
            ColumnsHost                            host;
            ColumnsWindow                          window   (theme, host);
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = MakeSnapshot();



            snapshot->hasBanks                      = true;
            snapshot->breakpoints[0].info.address   = 0x3000;
            snapshot->breakpoints[0].info.space     = DebugAddress::MakeBank (2, 0x3000);
            snapshot->breakpoints[1].info.address   = 0x3000;
            snapshot->breakpoints[2].info.address   = 0xA000;
            snapshot->breakpoints[2].info.space     = DebugAddress::MakeSystem (0xA000);

            window.OnCreate();
            window.SetSnapshotForTest (snapshot);
            window.ApplyBreakpoints();

            Assert::IsTrue   (window.GetBreakpointsPane().GetList()->IsColumnVisible ((size_t) Column::Bank));
            Assert::AreEqual (std::string ("BANK2"),     BreakpointColumns::GetCells (*snapshot, snapshot->breakpoints[0])[(size_t) Column::Bank]);
            Assert::AreEqual (std::string ("All banks"), BreakpointColumns::GetCells (*snapshot, snapshot->breakpoints[1])[(size_t) Column::Bank]);
            Assert::AreEqual (std::string ("SYSTEM"),    BreakpointColumns::GetCells (*snapshot, snapshot->breakpoints[2])[(size_t) Column::Bank]);
        }
    };
}
