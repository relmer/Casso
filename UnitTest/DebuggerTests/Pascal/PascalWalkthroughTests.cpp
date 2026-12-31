#include "Pch.h"

#include "Debugger/Pascal/PascalTips.h"
#include "Debugger/Pascal/PascalView.h"
#include "Debugger/Pascal/PascalViewBuilder.h"
#include "DebuggerTests/Pascal/PascalPaneRig.h"
#include "Ui/Debugger/DebuggerWalkthroughs.h"
#include "Ui/Debugger/IDebuggerWalkthroughPrefs.h"
#include "Ui/Debugger/WalkthroughSamples.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWalkthroughTests
//
//  The Pascal walkthrough: its cards, the sample program under them, and the stop
//  that opens it.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalWalkthroughTests)
    {
    public:

        struct Prefs : IDebuggerWalkthroughPrefs
        {
            bool  AreWalkthroughsOff    () override                        { return false; }
            bool  IsAutoWalkthroughs    () override                        { return true; }
            void  SetAutoWalkthroughs   (bool) override                    { }
            bool  IsWalkthroughSeen     (const std::string & key) override { return seen.contains (key); }
            void  MarkWalkthroughSeen   (const std::string & key) override { seen.insert (key); }
            void  ClearWalkthroughsSeen() override                        { seen.clear(); }

            std::set<std::string>  seen = { "general" };
        };

        struct TourHost : PascalPaneHost
        {
            IDebuggerWalkthroughPrefs * GetWalkthroughPrefs() override { return &prefs; }

            Prefs  prefs;
        };

        struct TourWindow : PascalPaneWindow
        {
            TourHost  tourHost;

            TourWindow()
            {
                m_host = &tourHost;
                OnCreate();
            }

            using DebuggerWindow::GetPaneContentForTest;
            using DebuggerWindow::GetWalkthroughAreaForTest;
            using DebuggerWindow::GetWalkthroughsForTest;

            const DebuggerViewSnapshot  & GetLatestForTest() const { return *m_latest.Get(); }
        };

        static std::shared_ptr<DebuggerViewSnapshot> MakePlain()
        {
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = std::make_shared<DebuggerViewSnapshot>();



            snapshot->isPaused = true;
            return snapshot;
        }

        static std::string GetValue (const std::vector<CWatchRow> & rows, const std::string & name)
        {
            auto  found = std::ranges::find (rows, name, &CWatchRow::name);



            Assert::IsTrue (found != rows.end(), TextEncoding::NarrowToWide (name).c_str());
            return found->value;
        }

        TEST_METHOD (The_cards_visit_each_Pascal_pane)
        {
            std::span<const DebuggerWalkthroughTopics::Step>  steps = DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::PascalDebugging).steps;



            Assert::AreEqual (std::string ("pascal"), std::string (DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::PascalDebugging).key));

            for (DebuggerArea area : { DebuggerArea::Source, DebuggerArea::CallStack, DebuggerArea::Locals, DebuggerArea::PCode, DebuggerArea::PascalRegisters, DebuggerArea::PascalStack })
            {
                Assert::IsTrue  (std::ranges::any_of (steps, [area] (const DebuggerWalkthroughTopics::Step & step) { return step.area == area; }));
                Assert::IsFalse (DebuggerWalkthroughTopics::GetPaneId (area).empty());
                Assert::IsTrue  (DebuggerWalkthroughTopics::GetSample (DebuggerTopic::PascalDebugging, area) == DebuggerSample::Pascal);
            }
        }

        TEST_METHOD (The_sample_is_a_program_stopped_two_calls_down)
        {
            WalkthroughSamples                           samples;
            std::shared_ptr<const DebuggerViewSnapshot>  snapshot = samples.Apply (MakePlain(), DebuggerSample::Pascal);
            const PascalView                           * view     = snapshot->pascalView.get();



            Assert::IsNotNull (view);
            Assert::AreEqual  ((size_t) 3, view->frames.size());
            Assert::AreEqual  (std::string ("ADDSCORE"),  view->frames[0].procedureName);
            Assert::AreEqual  (std::string ("PLAYROUND"), view->frames[1].procedureName);
            Assert::AreEqual  (std::string ("TOUR"),      view->frames[2].procedureName);
            Assert::AreEqual  (14, view->frames[0].line);
            Assert::AreEqual  (21, view->frames[1].line);
            Assert::AreEqual  (37, view->frames[2].line);
            Assert::IsTrue    (PascalViewBuilder::HasProgram (*view), L"a program");
            Assert::IsTrue    (view->isAtFetch, L"at the fetch");

            //  POINTS, the score, and where the score is.
            Assert::AreEqual  ((size_t) 3, view->stack.size());
            Assert::AreEqual  (60, (int) view->stack[0].value);
            Assert::AreEqual  (33, (int) view->stack[1].value);

            Assert::AreEqual  (std::string ("60"),        GetValue (snapshot->cLocals, "POINTS"));
            Assert::AreEqual  (std::string ("6"),         GetValue (snapshot->cLocals, "BONUS"));
            Assert::AreEqual  (std::string ("'NIKLAUS'"), GetValue (snapshot->cLocals, "NAME"));
            Assert::AreEqual  (std::string ("33"),        GetValue (snapshot->cLocals, "SCORE"));

            Assert::IsTrue    (snapshot->source->FindText (snapshot->source->fileId)->contains ("WHO.SCORE := WHO.SCORE + POINTS + BONUS"));
            Assert::AreEqual  (14, snapshot->source->line);
            Assert::IsNotNull (snapshot->pascalTips.get());
            Assert::IsFalse   (snapshot->pascalTips->IsEmpty(), L"tips");
        }

        TEST_METHOD (The_sample_is_only_for_a_machine_with_no_Pascal_program_stopped)
        {
            PascalSessionRig                       rig;
            std::unique_ptr<PascalPaneWindow>      window  = std::make_unique<PascalPaneWindow>();
            std::shared_ptr<DebuggerViewSnapshot>  plain   = MakePlain();
            std::shared_ptr<DebuggerViewSnapshot>  stopped = window->MakeSnapshot (rig.session);
            WalkthroughSamples                     samples;



            Assert::IsTrue  (WalkthroughSamples::IsNeeded (*plain,   DebuggerSample::Pascal));
            Assert::IsFalse (WalkthroughSamples::IsNeeded (*stopped, DebuggerSample::Pascal));
            Assert::IsTrue  (samples.Apply (stopped, DebuggerSample::Pascal) == stopped);

            (void) samples.Apply (plain, DebuggerSample::Pascal);
            Assert::IsNull  (plain->pascalView.get(), L"the machine's snapshot is as it was");
        }

        TEST_METHOD (Each_card_has_its_pane_open_with_rows)
        {
            std::unique_ptr<TourWindow>  window = std::make_unique<TourWindow>();



            window->Show (MakePlain());
            window->GetWalkthroughsForTest().Start (DebuggerTopic::PascalDebugging);
            Assert::IsNotNull (window->GetLatestForTest().pascalView.get());

            for (const DebuggerWalkthroughTopics::Step & step : DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::PascalDebugging).steps)
            {
                std::wstring          pane    = DebuggerWalkthroughTopics::GetPaneId (step.area);
                const IDxuiControl  * content = pane.empty() ? nullptr : window->GetPaneContentForTest (pane);
                RECT                  area    = window->GetWalkthroughAreaForTest (step.area);

                Assert::IsTrue  (pane.empty() || (content != nullptr && content->IsVisible()), step.title);
                Assert::IsFalse (IsRectEmpty (&area), step.title);

                Assert::IsTrue   (window->GetPCode()->GetMarkedRow() >= 0, step.title);
                Assert::IsTrue   (window->GetRegisters()->GetRows().size() >= (size_t) PascalRegister::Count_, step.title);
                Assert::AreEqual ((size_t) 3, window->GetStack()->GetRows().size(), step.title);
                Assert::IsTrue   (window->GetLocals()->GetLists().front()->GetRowCount() > 0, step.title);

                //  The last card's Next closes the walkthrough.
                window->GetWalkthroughsForTest().GetWalkthrough().Next();
            }

            Assert::IsFalse (window->GetWalkthroughsForTest().IsOpen());
            Assert::IsNull (window->GetLatestForTest().pascalView.get(), L"the machine's data is back");
        }

        TEST_METHOD (The_first_stop_in_a_program_opens_the_walkthrough_once)
        {
            PascalSessionRig             rig;
            std::unique_ptr<TourWindow>  window = std::make_unique<TourWindow>();



            window->Show (MakePlain());
            Assert::IsFalse (window->GetWalkthroughsForTest().IsOpen(), L"no Pascal program is stopped");

            window->Show (window->MakeSnapshot (rig.session));
            Assert::IsTrue  (window->GetWalkthroughsForTest().IsOpen());
            Assert::IsTrue  (window->GetWalkthroughsForTest().GetTopic() == DebuggerTopic::PascalDebugging);
            Assert::AreEqual ((size_t) 1, window->GetLatestForTest().pascalView->frames.size(), L"it is about the program that is stopped");

            window->GetWalkthroughsForTest().GetWalkthrough().Close();
            window->Show (window->MakeSnapshot (rig.session));
            Assert::IsFalse (window->GetWalkthroughsForTest().IsOpen(), L"the user has seen it");
        }
    };
}
