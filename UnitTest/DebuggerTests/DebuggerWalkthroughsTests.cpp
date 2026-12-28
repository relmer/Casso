#include "Pch.h"

#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/RoutineProfile.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerWindow.h"
#include "Ui/Debugger/Panes/BasicPanes.h"
#include "Ui/Debugger/Panes/DisassemblyViewPane.h"
#include "Ui/Debugger/Panes/DisassemblyViews.h"
#include "Ui/Debugger/Panes/HeatMapGrid.h"
#include "Ui/Debugger/Panes/HeatMapPane.h"
#include "Ui/Debugger/Panes/HeatMapView.h"
#include "Ui/Debugger/Panes/HeatRangesPane.h"
#include "Ui/Debugger/Panes/ProfilerPane.h"
#include "Ui/Debugger/DebuggerWalkthroughs.h"
#include "Ui/Debugger/IDebuggerWalkthroughPrefs.h"
#include "Ui/Debugger/WalkthroughSamples.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughsTests
//
//  When the debugger's walkthroughs open by themselves, what each button
//  does to the prefs, and the steps and panes of each topic, against a mock
//  host and prefs (FR-429 to FR-438).
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    class MockWalkthroughPrefs : public IDebuggerWalkthroughPrefs
    {
    public:
        bool  AreWalkthroughsOff    () override                          { return isOff; }
        bool  IsAutoWalkthroughs    () override                          { return isAuto; }
        void  SetAutoWalkthroughs   (bool auto_) override                { isAuto = auto_; }
        bool  IsWalkthroughSeen     (const std::string & key) override   { return seen.contains (key); }
        void  MarkWalkthroughSeen   (const std::string & key) override   { seen.insert (key); }
        void  ClearWalkthroughsSeen() override                           { seen.clear(); }

        bool                   isOff  = false;
        bool                   isAuto = true;
        std::set<std::string>  seen;
    };


    class MockWalkthroughHost : public IDebuggerWalkthroughHost
    {
    public:
        RECT  GetWalkthroughAreaRect (DebuggerArea area) override  { return shown.contains (area) ? RECT { 10, 10, 100, 100 } : RECT {}; }
        bool  NeedsWalkthroughSample (DebuggerSample) override     { return needsSample; }
        bool  HasWalkthroughBanks    () override                   { return hasBanks; }
        void  SetWalkthroughSample   (DebuggerSample value) override { sample = value; }
        void  BringWalkthroughArea   (DebuggerArea area) override  { brought.push_back (area); }
        void  RestoreWalkthroughTabs() override                    { restores++; }
        void  RunWalkthroughDemo     (DebuggerDemo demo) override  { demos.push_back (demo); }
        void  EndWalkthroughDemo     () override                   { ends++; }
        bool  CanOpenWalkthrough     () override                   { return canOpen; }
        void  RepaintWalkthrough     () override                   {}

        std::shared_ptr<const DxuiIconImage>  GetWalkthroughIcon() override { return nullptr; }

        std::set<DebuggerArea>     shown;
        DebuggerSample             sample      = DebuggerSample::None;
        bool                       needsSample = false;
        bool                       hasBanks    = true;
        std::vector<DebuggerArea>  brought;
        std::vector<DebuggerDemo>  demos;
        int                        restores    = 0;
        int                        ends        = 0;
        bool                       canOpen     = true;
    };


    static const std::string  s_kGeneral = DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::General).key;
    static const std::string  s_kHeatMap = DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::HeatMap).key;





    TEST_CLASS (DebuggerWalkthroughsTests)
    {
    public:
        TEST_METHOD (TheFirstWindowOpensTheGeneralWalkthroughAfterTheWelcomeCard)
        {
            MockWalkthroughHost   host;
            MockWalkthroughPrefs  prefs;
            DebuggerWalkthroughs  walkthroughs (host, &prefs);



            walkthroughs.OnWindowShown();

            Assert::IsTrue  (walkthroughs.IsOpen());
            Assert::IsTrue  (walkthroughs.GetTopic() == DebuggerTopic::General);
            Assert::AreEqual (0, walkthroughs.GetWalkthrough().GetStep());
            Assert::IsTrue  (walkthroughs.GetWalkthrough().HasLater());
            Assert::AreEqual ((int) DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::General).steps.size() + 1, walkthroughs.GetWalkthrough().GetCount());
        }


        TEST_METHOD (ASeenGeneralWalkthroughDoesNotOpenAgain)
        {
            MockWalkthroughHost   host;
            MockWalkthroughPrefs  prefs;
            DebuggerWalkthroughs  walkthroughs (host, &prefs);



            prefs.seen.insert (s_kGeneral);
            walkthroughs.OnWindowShown();

            Assert::IsFalse (walkthroughs.IsOpen());
        }


        TEST_METHOD (NoThanksMarksTheGeneralSeenAndTurnsTopicsOff)
        {
            MockWalkthroughHost   host;
            MockWalkthroughPrefs  prefs;
            DebuggerWalkthroughs  walkthroughs (host, &prefs);



            walkthroughs.OnWindowShown();
            walkthroughs.GetWalkthrough().Close();

            Assert::IsFalse (walkthroughs.IsOpen());
            Assert::IsTrue  (prefs.seen.contains (s_kGeneral));
            Assert::IsFalse (prefs.isAuto);
        }


        TEST_METHOD (ClosingTheTourAfterTheWelcomeCardLeavesTopicsOn)
        {
            MockWalkthroughHost   host;
            MockWalkthroughPrefs  prefs;
            DebuggerWalkthroughs  walkthroughs (host, &prefs);



            walkthroughs.OnWindowShown();
            walkthroughs.GetWalkthrough().Next();
            walkthroughs.GetWalkthrough().Close();

            Assert::IsTrue (prefs.seen.contains (s_kGeneral));
            Assert::IsTrue (prefs.isAuto);
            Assert::AreEqual (1, host.restores);
        }


        TEST_METHOD (ShowLaterLeavesTheTopicUnseenAndClosedInThisWindow)
        {
            MockWalkthroughHost   host;
            MockWalkthroughPrefs  prefs;
            DebuggerWalkthroughs  walkthroughs (host, &prefs);



            walkthroughs.OnWindowShown();
            walkthroughs.GetWalkthrough().Later();
            walkthroughs.OnWindowShown();

            Assert::IsFalse (walkthroughs.IsOpen());
            Assert::IsFalse (prefs.seen.contains (s_kGeneral));
            Assert::IsTrue  (prefs.isAuto);
        }


        TEST_METHOD (ShowLaterOnTheGeneralLetsATopicOpen)
        {
            MockWalkthroughHost   host;
            MockWalkthroughPrefs  prefs;
            DebuggerWalkthroughs  walkthroughs (host, &prefs);



            walkthroughs.OnWindowShown();
            walkthroughs.GetWalkthrough().Later();
            walkthroughs.NoteReached (DebuggerTopic::HeatMap);

            Assert::IsTrue (walkthroughs.IsOpen());
            Assert::IsTrue (walkthroughs.GetTopic() == DebuggerTopic::HeatMap);
        }


        //  A pane a walkthrough brings up is no reason to open its topic
        //  once the walkthrough closes.
        TEST_METHOD (ATopicReachedDuringAWalkthroughDoesNotOpenAfterIt)
        {
            MockWalkthroughHost   host;
            MockWalkthroughPrefs  prefs;
            DebuggerWalkthroughs  walkthroughs (host, &prefs);



            walkthroughs.OnWindowShown();
            walkthroughs.NoteReached (DebuggerTopic::HeatMap);

            Assert::IsTrue  (walkthroughs.GetTopic() == DebuggerTopic::General);
            Assert::IsFalse (walkthroughs.IsQueued (DebuggerTopic::HeatMap));

            walkthroughs.GetWalkthrough().Next();
            walkthroughs.GetWalkthrough().Close();

            Assert::IsFalse (walkthroughs.IsOpen());
        }


        TEST_METHOD (ATopicReachedWhileTheMachineRunsDoesNotOpenAtThePause)
        {
            MockWalkthroughHost   host;
            MockWalkthroughPrefs  prefs;
            DebuggerWalkthroughs  walkthroughs (host, &prefs);



            prefs.seen.insert (s_kGeneral);
            host.canOpen = false;
            walkthroughs.NoteReached (DebuggerTopic::HeatMap);

            Assert::IsFalse (walkthroughs.IsQueued (DebuggerTopic::HeatMap));

            host.canOpen = true;
            walkthroughs.OpenQueued();

            Assert::IsFalse (walkthroughs.IsOpen());
        }


        TEST_METHOD (AWalkthroughChosenWhileTheMachineRunsOpensAtThePause)
        {
            MockWalkthroughHost   host;
            MockWalkthroughPrefs  prefs;
            DebuggerWalkthroughs  walkthroughs (host, &prefs);



            prefs.seen.insert (s_kGeneral);
            host.canOpen = false;
            walkthroughs.Request (DebuggerTopic::Profiler);

            Assert::IsFalse (walkthroughs.IsOpen());

            host.canOpen = true;
            walkthroughs.OpenQueued();

            Assert::IsTrue (walkthroughs.IsOpen());
            Assert::IsTrue (walkthroughs.GetTopic() == DebuggerTopic::Profiler);
        }


        TEST_METHOD (ASeenTopicDoesNotOpenAgain)
        {
            MockWalkthroughHost   host;
            MockWalkthroughPrefs  prefs;
            DebuggerWalkthroughs  walkthroughs (host, &prefs);



            prefs.seen.insert (s_kGeneral);
            walkthroughs.NoteReached (DebuggerTopic::HeatMap);
            walkthroughs.GetWalkthrough().Close();
            walkthroughs.NoteReached (DebuggerTopic::HeatMap);

            Assert::IsTrue  (prefs.seen.contains (s_kHeatMap));
            Assert::IsFalse (walkthroughs.IsOpen());
        }


        TEST_METHOD (TopicsDoNotOpenWithWalkthroughsTurnedOff)
        {
            MockWalkthroughHost   host;
            MockWalkthroughPrefs  prefs;
            DebuggerWalkthroughs  walkthroughs (host, &prefs);



            prefs.seen.insert (s_kGeneral);
            prefs.isAuto = false;
            walkthroughs.NoteReached (DebuggerTopic::HeatMap);

            Assert::IsFalse (walkthroughs.IsOpen());
        }


        TEST_METHOD (OptedOutOpensNothingByItselfAndTheHelpMenuOpensATopic)
        {
            MockWalkthroughHost   host;
            MockWalkthroughPrefs  prefs;
            DebuggerWalkthroughs  walkthroughs (host, &prefs);



            prefs.isOff = true;
            walkthroughs.OnWindowShown();
            walkthroughs.NoteReached (DebuggerTopic::HeatMap);

            Assert::IsFalse (walkthroughs.IsOpen());
            Assert::IsFalse (walkthroughs.IsQueued (DebuggerTopic::HeatMap));
            Assert::IsTrue  (prefs.seen.empty());

            walkthroughs.Request (DebuggerTopic::HeatMap);

            Assert::IsTrue (walkthroughs.IsOpen());
        }


        TEST_METHOD (NothingOpensByItselfWithoutPrefs)
        {
            MockWalkthroughHost   host;
            DebuggerWalkthroughs  walkthroughs (host, nullptr);



            walkthroughs.OnWindowShown();

            Assert::IsFalse (walkthroughs.IsOpen());
        }


        TEST_METHOD (TheHelpMenuOpensATopicAtItsFirstStepWithNoWelcomeCard)
        {
            MockWalkthroughHost   host;
            MockWalkthroughPrefs  prefs;
            DebuggerWalkthroughs  walkthroughs (host, &prefs);



            prefs.seen.insert (s_kGeneral);
            prefs.isAuto = false;
            walkthroughs.Start (DebuggerTopic::General);

            Assert::IsTrue   (walkthroughs.IsOpen());
            Assert::AreEqual ((int) DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::General).steps.size(), walkthroughs.GetWalkthrough().GetCount());
            Assert::IsTrue   (host.brought.size() == 1 && host.brought[0] == DebuggerArea::CommandBar);
        }


        TEST_METHOD (EachStepBringsItsPaneToTheFront)
        {
            MockWalkthroughHost   host;
            MockWalkthroughPrefs  prefs;
            DebuggerWalkthroughs  walkthroughs (host, &prefs);



            walkthroughs.Start (DebuggerTopic::General);

            while (!walkthroughs.GetWalkthrough().IsLastStep())
            {
                walkthroughs.GetWalkthrough().Next();
            }

            Assert::IsTrue (std::ranges::find (host.brought, DebuggerArea::Memory) != host.brought.end());
            Assert::IsTrue (std::ranges::find (host.brought, DebuggerArea::CallStack) != host.brought.end());
        }


        //  The Ranges card, which comes next, runs the right demonstration.
        TEST_METHOD (AMachineWithNoBankedMemoryHasNoBankCard)
        {
            for (DebuggerTopic topic : { DebuggerTopic::General, DebuggerTopic::HeatMap })
            {
                MockWalkthroughHost   host;
                MockWalkthroughPrefs  prefs;
                DebuggerWalkthroughs  walkthroughs (host, &prefs);

                host.hasBanks = false;
                walkthroughs.Start (topic);

                Assert::AreEqual (DebuggerWalkthroughTopics::GetTopic (topic).steps.size() - 1, (size_t) walkthroughs.GetWalkthrough().GetCount());

                while (!walkthroughs.GetWalkthrough().IsLastStep())
                {
                    walkthroughs.GetWalkthrough().Next();
                    Assert::IsTrue (host.brought.back() != DebuggerArea::HeatMapBank);

                    if (host.brought.back() == DebuggerArea::HeatMapRangeSet)
                    {
                        Assert::IsTrue (host.demos.back() == DebuggerDemo::RangeSet);
                    }
                }
            }
        }


        TEST_METHOD (TheHeatMapTopicShowsSectionsBanksAndRangesBeforeItZooms)
        {
            std::span<const DebuggerWalkthroughTopics::Step>  steps    = DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::HeatMap).steps;
            DebuggerArea                                      areas[]  =
            {
                DebuggerArea::HeatMap, DebuggerArea::HeatMapSection, DebuggerArea::HeatMapBank, DebuggerArea::HeatMapRangeSet,
                DebuggerArea::HeatMap, DebuggerArea::HeatMap, DebuggerArea::HeatMapByte,
            };
            DebuggerDemo                                      demos[]  =
            {
                DebuggerDemo::None, DebuggerDemo::None, DebuggerDemo::None, DebuggerDemo::RangeSet,
                DebuggerDemo::ZoomHalf, DebuggerDemo::ZoomFull, DebuggerDemo::ByteMenu,
            };



            Assert::AreEqual (std::size (areas), steps.size());
            Assert::IsTrue   (std::wstring (steps[0].body).find (L"64 KB address space") != std::wstring::npos);

            for (size_t i = 0; i < steps.size(); i++)
            {
                Assert::IsTrue (steps[i].area == areas[i]);
                Assert::IsTrue (steps[i].demo == demos[i]);
            }
        }


        TEST_METHOD (TheHeatMapTopicZoomsHalfwayThenAllTheWayAndPutsTheMapBack)
        {
            MockWalkthroughHost   host;
            MockWalkthroughPrefs  prefs;
            DebuggerWalkthroughs  walkthroughs (host, &prefs);



            walkthroughs.Start (DebuggerTopic::HeatMap);

            Assert::IsTrue (host.demos.empty(), L"the first card has no demonstration");

            for (int i = 0; i < 5; i++)
            {
                walkthroughs.GetWalkthrough().Next();
            }

            Assert::AreEqual ((size_t) 3, host.demos.size());
            Assert::IsTrue   (host.demos[0] == DebuggerDemo::RangeSet);
            Assert::IsTrue   (host.demos[1] == DebuggerDemo::ZoomHalf);
            Assert::IsTrue   (host.demos[2] == DebuggerDemo::ZoomFull);

            walkthroughs.GetWalkthrough().Back();

            Assert::IsTrue (host.demos.back() == DebuggerDemo::ZoomHalf, L"Back zooms out to the first stop");

            host.ends = 0;
            walkthroughs.GetWalkthrough().Close();

            Assert::IsTrue (host.ends > 0, L"closing puts the map back");
        }


        TEST_METHOD (TheGeneralTourDemonstratesTheZoomAfterTheHeatMap)
        {
            std::span<const DebuggerWalkthroughTopics::Step>  steps = DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::General).steps;
            auto                                              half  = std::ranges::find (steps, DebuggerDemo::ZoomHalf, &DebuggerWalkthroughTopics::Step::demo);



            Assert::IsTrue (half != steps.end());
            Assert::IsTrue (half > steps.begin() && (half - 1)->area == DebuggerArea::HeatMapRangeSet);
            Assert::IsTrue ((half + 1)->demo == DebuggerDemo::ZoomFull);
        }


        TEST_METHOD (TheGeneralTourShowsEveryHeatMapCard)
        {
            std::span<const DebuggerWalkthroughTopics::Step>  general = DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::General).steps;
            std::span<const DebuggerWalkthroughTopics::Step>  heatMap = DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::HeatMap).steps;



            for (const DebuggerWalkthroughTopics::Step & step : heatMap)
            {
                auto  found = std::ranges::find_if (general, [&] (const DebuggerWalkthroughTopics::Step & each) { return std::wstring_view (each.title) == step.title && std::wstring_view (each.body) == step.body; });

                Assert::IsTrue (found != general.end(), step.title);
                Assert::IsTrue (found->topic == DebuggerTopic::HeatMap);
            }
        }


        TEST_METHOD (FinishingTheGeneralTourMarksTheHeatMapTopicSeen)
        {
            MockWalkthroughHost   host;
            MockWalkthroughPrefs  prefs;
            DebuggerWalkthroughs  walkthroughs (host, &prefs);



            walkthroughs.Start (DebuggerTopic::General);

            while (!walkthroughs.GetWalkthrough().IsLastStep())
            {
                walkthroughs.GetWalkthrough().Next();
            }

            walkthroughs.GetWalkthrough().Close();

            Assert::IsTrue (prefs.seen.contains (s_kGeneral));
            Assert::IsTrue (prefs.seen.contains (s_kHeatMap), L"every heat map card is in the general tour");
        }


        TEST_METHOD (ShowLaterOnTheGeneralTourLeavesTheHeatMapTopicUnseen)
        {
            MockWalkthroughHost   host;
            MockWalkthroughPrefs  prefs;
            DebuggerWalkthroughs  walkthroughs (host, &prefs);



            walkthroughs.Start (DebuggerTopic::General);

            while (!walkthroughs.GetWalkthrough().IsLastStep())
            {
                walkthroughs.GetWalkthrough().Next();
            }

            walkthroughs.GetWalkthrough().Later();

            Assert::IsFalse (prefs.seen.contains (s_kHeatMap));
        }


        TEST_METHOD (ResetTopicsKeepsTheGeneralSeen)
        {
            MockWalkthroughHost   host;
            MockWalkthroughPrefs  prefs;
            DebuggerWalkthroughs  walkthroughs (host, &prefs);



            prefs.seen = { s_kGeneral, s_kHeatMap };
            walkthroughs.ResetTopics();

            Assert::IsTrue  (prefs.seen.contains (s_kGeneral));
            Assert::IsFalse (prefs.seen.contains (s_kHeatMap));
        }


        TEST_METHOD (ClosingTheWindowMarksAnOpenTopicSeen)
        {
            MockWalkthroughHost   host;
            MockWalkthroughPrefs  prefs;
            DebuggerWalkthroughs  walkthroughs (host, &prefs);



            walkthroughs.OnWindowShown();
            walkthroughs.OnWindowClosing();

            Assert::IsTrue (prefs.seen.contains (s_kGeneral));
        }


        TEST_METHOD (TheGeneralStepsFollowTheWindowInOrder)
        {
            std::span<const DebuggerWalkthroughTopics::Step>  steps    = DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::General).steps;
            DebuggerArea                                      expected[] =
            {
                DebuggerArea::CommandBar, DebuggerArea::Timeline,  DebuggerArea::ReverseCommands, DebuggerArea::ReverseRun, DebuggerArea::Timeline,
                DebuggerArea::HistoryStatus, DebuggerArea::Disassembly, DebuggerArea::DisassemblyTips,
                DebuggerArea::DisassemblyArrows,
                DebuggerArea::FileMenu,   DebuggerArea::Console,   DebuggerArea::Trace,       DebuggerArea::Registers,
                DebuggerArea::Breakpoints, DebuggerArea::Watches,  DebuggerArea::Memory,      DebuggerArea::CallStack,
                DebuggerArea::None,       DebuggerArea::ProjectMenu,
                DebuggerArea::HeatMap,    DebuggerArea::HeatMapSection, DebuggerArea::HeatMapBank, DebuggerArea::HeatMapRangeSet,
                DebuggerArea::HeatMap,    DebuggerArea::HeatMap,   DebuggerArea::HeatMapByte,
                DebuggerArea::Profiler,   DebuggerArea::DevicePanelsMenu, DebuggerArea::LogsMenu, DebuggerArea::HelpMenu,
            };



            Assert::AreEqual (std::size (expected), steps.size());

            for (size_t i = 0; i < std::size (expected); i++)
            {
                Assert::IsTrue (steps[i].area == expected[i]);
            }
        }


        //  Only the branch arrows card has a picture, since the PC is seldom
        //  on a branch to outline.
        TEST_METHOD (OnlyTheBranchArrowsCardHasAPicture)
        {
            std::span<const DebuggerWalkthroughTopics::Step>  topic = DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::General).steps;
            std::vector<DxuiWalkthroughStep>                  steps = DebuggerWalkthroughTopics::BuildSteps (DebuggerTopic::General);



            Assert::AreEqual (topic.size(), steps.size());

            for (size_t i = 0; i < steps.size(); i++)
            {
                bool  isArrows = topic[i].area == DebuggerArea::DisassemblyArrows;

                Assert::AreEqual (isArrows, static_cast<bool> (steps[i].paintPicture), topic[i].title);
                Assert::AreEqual (isArrows, steps[i].pictureHeightDip > 0.0f,          topic[i].title);
            }
        }


        TEST_METHOD (TheMenuCardsOpenTheirMenusAndTheProfilerCardOpensTheProfiler)
        {
            for (const DebuggerWalkthroughTopics::Step & step : DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::General).steps)
            {
                bool  isMenu = step.area == DebuggerArea::FileMenu || step.area == DebuggerArea::ProjectMenu || step.area == DebuggerArea::LogsMenu ||
                               step.area == DebuggerArea::DevicePanelsMenu || step.area == DebuggerArea::HelpMenu;

                Assert::AreEqual (isMenu, step.demo == DebuggerDemo::OpenMenu, step.title);

                if (step.area == DebuggerArea::Profiler)
                {
                    Assert::IsTrue (step.demo == DebuggerDemo::OpenProfiler);
                }
            }
        }


        TEST_METHOD (TheProfilerTopicWalksThroughThePane)
        {
            std::span<const DebuggerWalkthroughTopics::Step>  steps   = DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::Profiler).steps;
            DebuggerArea                                      areas[] =
            {
                DebuggerArea::Profiler, DebuggerArea::ProfilerPeriod, DebuggerArea::ProfilerTimeline, DebuggerArea::ProfilerView, DebuggerArea::Profiler,
            };



            Assert::AreEqual (std::size (areas), steps.size());

            for (size_t i = 0; i < steps.size(); i++)
            {
                Assert::IsTrue (steps[i].area == areas[i]);
                Assert::IsTrue (steps[i].demo == ((i + 1 == steps.size()) ? DebuggerDemo::FlameGraph : DebuggerDemo::OpenProfiler), L"the profiler stays open");
            }
        }


        TEST_METHOD (FinishingTheGeneralTourMarksTheTopicsItCoveredSeen)
        {
            MockWalkthroughHost   host;
            MockWalkthroughPrefs  prefs;
            DebuggerWalkthroughs  walkthroughs (host, &prefs);



            walkthroughs.Start (DebuggerTopic::General);

            while (!walkthroughs.GetWalkthrough().IsLastStep())
            {
                walkthroughs.GetWalkthrough().Next();
            }

            walkthroughs.GetWalkthrough().Close();

            for (DebuggerTopic topic : { DebuggerTopic::GoingBack, DebuggerTopic::HeatMap, DebuggerTopic::Logs })
            {
                Assert::IsTrue (prefs.seen.contains (DebuggerWalkthroughTopics::GetTopic (topic).key));
            }

            //  Each of these topics is a full tour, which one card of the
            //  general tour only introduces.
            for (DebuggerTopic topic : { DebuggerTopic::Profiler, DebuggerTopic::SourceDebugging, DebuggerTopic::CDebugging, DebuggerTopic::BasicProgram })
            {
                Assert::IsFalse (prefs.seen.contains (DebuggerWalkthroughTopics::GetTopic (topic).key));
            }
        }


        TEST_METHOD (TheAssemblyCAndBasicToursWalkThroughTheirPanes)
        {
            std::span<const DebuggerWalkthroughTopics::Step>  assembly = DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::SourceDebugging).steps;
            std::span<const DebuggerWalkthroughTopics::Step>  c        = DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::CDebugging).steps;
            std::span<const DebuggerWalkthroughTopics::Step>  basic    = DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::BasicProgram).steps;
            auto                                              hasArea  = [] (std::span<const DebuggerWalkthroughTopics::Step> steps, DebuggerArea area)
            {
                return std::ranges::any_of (steps, [area] (const DebuggerWalkthroughTopics::Step & step) { return step.area == area; });
            };



            Assert::IsTrue (assembly.front().area == DebuggerArea::FileMenu && assembly.front().demo == DebuggerDemo::OpenMenu, L"loading the symbols first");

            for (DebuggerArea area : { DebuggerArea::Source, DebuggerArea::StepBy, DebuggerArea::SourceLine, DebuggerArea::SourceHeat, DebuggerArea::Disassembly })
            {
                Assert::IsTrue (hasArea (assembly, area));
            }

            for (DebuggerArea area : { DebuggerArea::Source, DebuggerArea::Locals, DebuggerArea::Autos, DebuggerArea::Watches, DebuggerArea::SoftStack, DebuggerArea::SoftRegisters })
            {
                Assert::IsTrue (hasArea (c, area));
            }

            for (DebuggerArea area : { DebuggerArea::BasicProgram, DebuggerArea::StepCommands, DebuggerArea::Breakpoints, DebuggerArea::Autos, DebuggerArea::Watches, DebuggerArea::BasicVariables, DebuggerArea::CallStack })
            {
                Assert::IsTrue (hasArea (basic, area));
            }

            Assert::AreEqual (std::wstring (DebuggerLayout::kLocals),        DebuggerWalkthroughTopics::GetPaneId (DebuggerArea::Locals));
            Assert::AreEqual (std::wstring (DebuggerLayout::kAutos),         DebuggerWalkthroughTopics::GetPaneId (DebuggerArea::Autos));
            Assert::AreEqual (std::wstring (DebuggerLayout::kSoftRegisters), DebuggerWalkthroughTopics::GetPaneId (DebuggerArea::SoftRegisters));
            Assert::AreEqual (std::wstring (DebuggerLayout::kSoftStack),     DebuggerWalkthroughTopics::GetPaneId (DebuggerArea::SoftStack));
        }


        TEST_METHOD (EveryTopicHasAKeyALabelAndSteps)
        {
            std::set<std::string>  keys;



            for (const DebuggerWalkthroughTopics::Topic & topic : DebuggerWalkthroughTopics::GetTopics())
            {
                Assert::IsTrue (keys.insert (topic.key).second);
                Assert::IsTrue (wcslen (topic.menuLabel) > 0);
                Assert::IsFalse (topic.steps.empty());
            }

            Assert::AreEqual ((size_t) DebuggerTopic::Count, keys.size());
        }


        TEST_METHOD (TheWelcomeCardOffersTheTourAndNoThanks)
        {
            DxuiWalkthroughStep  intro = DebuggerWalkthroughTopics::BuildIntro();



            Assert::IsTrue   (intro.isIntro);
            Assert::AreEqual (std::wstring (L"Take the tour"), intro.nextLabel);
            Assert::AreEqual (std::wstring (L"No thanks"),     intro.closeLabel);
            Assert::IsTrue   (intro.body.find (L"Help > Walkthroughs") != std::wstring::npos);
        }


        TEST_METHOD (EachPaneAreaIsALayoutPane)
        {
            Assert::AreEqual (std::wstring (DebuggerLayout::kCode),         DebuggerWalkthroughTopics::GetPaneId (DebuggerArea::Disassembly));
            Assert::AreEqual (DebuggerLayout::GetMemoryPaneId (1),          DebuggerWalkthroughTopics::GetPaneId (DebuggerArea::Memory));
            Assert::AreEqual (std::wstring (DebuggerLayout::kHeatMap),      DebuggerWalkthroughTopics::GetPaneId (DebuggerArea::HeatMap));
            Assert::IsTrue   (DebuggerWalkthroughTopics::GetPaneId (DebuggerArea::CommandBar).empty());
            Assert::IsTrue   (DebuggerWalkthroughTopics::GetPaneId (DebuggerArea::None).empty());
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TourHost / TourWindow
    //
    //  The debugger window with its controls built, no HWND, and walkthrough
    //  prefs in memory.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class TourHost : public NullDebuggerWindowHost
    {
    public:
        IDebuggerWalkthroughPrefs * GetWalkthroughPrefs() override { return &prefs; }
        void                        PauseDebugger      () override { pauses++; }

        MockWalkthroughPrefs  prefs;
        int                   pauses = 0;
    };


    class TourWindow : public DebuggerWindow
    {
    public:
        TourWindow (const CassoTheme & theme, IDebuggerWindowHost & host)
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
        using DebuggerWindow::OnKey;
        using DebuggerWindow::ShowPane;
        using DebuggerWindow::GetMenuBarItems;
        using DebuggerWindow::GetWalkthroughsForTest;
        using DebuggerWindow::GetWalkthroughAreaForTest;
        using DebuggerWindow::GetCodeGroup;
        using DebuggerWindow::GetHeatMapPane;
        using DebuggerWindow::GetHeatRangesPane;
        using DebuggerWindow::GetMenuBar;

        const DebuggerViewSnapshot  & GetLatestForTest() const { return *m_latest.Get(); }

        using DebuggerWindow::GetPaneContentForTest;

        bool            IsPaneShownForTest      (const std::wstring & pane) { return IsPaneShown (pane); }
        ProfilerPane  & GetProfilerPaneForTest  ()                          { return GetProfilerPane(); }

        bool  TickDemo (int64_t now) { return TickWalkthroughDemoForTest (now); }

        std::set<std::wstring>  GetFrontPanesForTest() const
        {
            std::set<std::wstring>  fronts;



            for (const std::wstring & pane : DebuggerLayout::GetPaneIds())
            {
                const IDxuiControl  * content = GetPaneContentForTest (pane);

                if (content != nullptr && content->IsVisible())
                {
                    fronts.insert (pane);
                }
            }

            return fronts;
        }
    };


    static std::shared_ptr<DebuggerViewSnapshot> MakeSnapshot (bool isPaused)
    {
        std::shared_ptr<DebuggerViewSnapshot>  snapshot = std::make_shared<DebuggerViewSnapshot>();



        snapshot->isPaused        = isPaused;
        snapshot->hasBankedMemory = true;

        return snapshot;
    }





    TEST_CLASS (DebuggerWindowWalkthroughsTests)
    {
    public:
        TEST_METHOD (TheHelpMenuListsEveryWalkthrough)
        {
            CassoTheme                                   theme;
            TourHost                                     host;
            TourWindow                                   window (theme, host);
            const std::vector<DxuiMenuBarItem>         & items = window.GetMenuBarItems();



            Assert::AreEqual (std::wstring (L"&Help"), items.back().label);
            Assert::AreEqual ((size_t) 1, items.back().submenu.size());
            Assert::AreEqual (std::wstring (L"Walkthroughs"), items.back().submenu[0].command->GetLabelText());
            Assert::AreEqual ((size_t) DebuggerTopic::Count + 1, items.back().submenu[0].children.size(), L"the topics and a separator");
            Assert::AreEqual (std::wstring (L"Intro to the debugger"), items.back().submenu[0].children[0].command->GetLabelText());
            Assert::IsTrue   (items.back().submenu[0].children[1].kind == DxuiPopupMenuItem::Kind::Separator, L"the intro is set off from the topics");

            window.Relayout();
            window.TakeSnapshot (MakeSnapshot (true));
            window.GetWalkthroughsForTest().GetWalkthrough().Close();
            items.back().submenu[0].children[(size_t) DebuggerTopic::HeatMap + 1].command->dispatch();

            Assert::IsTrue (window.GetWalkthroughsForTest().IsOpen());
            Assert::IsTrue (window.GetWalkthroughsForTest().GetTopic() == DebuggerTopic::HeatMap);
        }


        TEST_METHOD (AWalkthroughChosenWhileRunningPausesTheMachineAndOpensAtThePause)
        {
            CassoTheme                                   theme;
            TourHost                                     host;
            TourWindow                                   window (theme, host);
            const std::vector<DxuiMenuBarItem>         & items = window.GetMenuBarItems();



            host.prefs.seen.insert (s_kGeneral);
            window.Relayout();
            window.TakeSnapshot (MakeSnapshot (false));
            items.back().submenu[0].children[(size_t) DebuggerTopic::Profiler + 1].command->dispatch();

            Assert::AreEqual (1,  host.pauses);
            Assert::IsFalse  (window.GetWalkthroughsForTest().IsOpen(), L"no card over a running machine");

            window.TakeSnapshot (MakeSnapshot (true));

            Assert::IsTrue (window.GetWalkthroughsForTest().IsOpen());
            Assert::IsTrue (window.GetWalkthroughsForTest().GetTopic() == DebuggerTopic::Profiler);
        }


        TEST_METHOD (TheFirstPauseOpensTheTourOverTheWindow)
        {
            CassoTheme  theme;
            TourHost    host;
            TourWindow  window (theme, host);



            window.Relayout();
            window.TakeSnapshot (MakeSnapshot (true));

            Assert::IsTrue (window.GetWalkthroughsForTest().IsOpen());
            Assert::IsTrue (window.IsWalkthroughOpen(), L"the window paints the walkthrough and routes the input to it");

            window.GetWalkthroughsForTest().GetWalkthrough().Close();

            Assert::IsFalse (window.GetWalkthroughsForTest().IsOpen());
            Assert::IsTrue  (host.prefs.seen.contains (s_kGeneral));

            window.TakeSnapshot (MakeSnapshot (true));

            Assert::IsFalse (window.GetWalkthroughsForTest().IsOpen(), L"the tour doesn't open twice");
        }


        //  The tour brings background tabs to the front on its way (FR-432).
        TEST_METHOD (ClosingTheTourPutsTheFrontTabsBack)
        {
            CassoTheme              theme;
            TourHost                host;
            TourWindow              window (theme, host);
            std::set<std::wstring>  fronts;
            bool                    wasMoved = false;



            for (bool isLater : { false, true })
            {
                window.Relayout();
                window.TakeSnapshot (MakeSnapshot (true));
                window.GetWalkthroughsForTest().Request (DebuggerTopic::General);
                fronts = window.GetFrontPanesForTest();

                while (!window.GetWalkthroughsForTest().GetWalkthrough().IsLastStep())
                {
                    window.GetWalkthroughsForTest().GetWalkthrough().Next();
                    wasMoved = wasMoved || window.GetFrontPanesForTest() != fronts;
                }

                Assert::IsTrue (wasMoved, L"a step brought a background tab to the front");

                if (isLater)
                {
                    window.GetWalkthroughsForTest().GetWalkthrough().Later();
                }
                else
                {
                    window.GetWalkthroughsForTest().GetWalkthrough().Next();
                }

                Assert::IsFalse (window.GetWalkthroughsForTest().IsOpen());
                Assert::IsTrue  (window.GetFrontPanesForTest() == fronts, L"the tabs in front before it opened are in front again");
            }
        }


        TEST_METHOD (TheTourWaitsUntilTheMachineIsPaused)
        {
            CassoTheme  theme;
            TourHost    host;
            TourWindow  window (theme, host);



            window.Relayout();
            window.TakeSnapshot (MakeSnapshot (false));
            window.TakeSnapshot (MakeSnapshot (false));

            Assert::IsFalse (window.GetWalkthroughsForTest().IsOpen(), L"no card over a running machine");

            window.TakeSnapshot (MakeSnapshot (true));

            Assert::IsTrue (window.GetWalkthroughsForTest().IsOpen());
            Assert::IsTrue (window.GetWalkthroughsForTest().GetTopic() == DebuggerTopic::General);
        }


        TEST_METHOD (ATopicReachedWhileRunningDoesNotOpenAtThePause)
        {
            CassoTheme  theme;
            TourHost    host;
            TourWindow  window (theme, host);



            host.prefs.seen.insert (s_kGeneral);
            window.Relayout();
            window.TakeSnapshot (MakeSnapshot (false));
            window.ShowPane (DebuggerLayout::kHeatMap);

            Assert::IsFalse (window.GetWalkthroughsForTest().IsOpen());

            window.TakeSnapshot (MakeSnapshot (true));

            Assert::IsFalse (window.GetWalkthroughsForTest().IsOpen(), L"a pause doesn't open a walkthrough by itself");
        }


        TEST_METHOD (OpeningTheHeatMapOpensItsTopic)
        {
            CassoTheme  theme;
            TourHost    host;
            TourWindow  window (theme, host);



            host.prefs.seen.insert (s_kGeneral);
            window.Relayout();
            window.TakeSnapshot (MakeSnapshot (true));
            window.ShowPane (DebuggerLayout::kHeatMap);

            Assert::IsTrue (window.GetWalkthroughsForTest().IsOpen());
            Assert::IsTrue (window.GetWalkthroughsForTest().GetTopic() == DebuggerTopic::HeatMap);
        }


        //  The heat map is open in the default layout, so opening it never
        //  happens; a click in it opens its topic instead.
        TEST_METHOD (ClickingInAPaneOpenFromTheStartOpensItsTopic)
        {
            CassoTheme      theme;
            TourHost        host;
            TourWindow      window (theme, host);
            RECT            map    = {};
            DxuiMouseEvent  ev;



            host.prefs.seen.insert (s_kGeneral);
            window.Relayout();
            window.TakeSnapshot (MakeSnapshot (true));

            Assert::IsFalse (window.GetWalkthroughsForTest().IsOpen(), L"a pane open from the start opens nothing");

            map            = window.GetHeatMapPane().GetView()->GetMapRect();
            ev.kind        = DxuiMouseEventKind::Down;
            ev.button      = DxuiMouseButton::Left;
            ev.positionDip = POINT { (map.left + map.right) / 2, (map.top + map.bottom) / 2 };

            window.OnMouse (ev);

            ev.kind = DxuiMouseEventKind::Up;
            window.OnMouse (ev);

            Assert::IsTrue (window.GetWalkthroughsForTest().IsOpen(), L"a click in it does");
            Assert::IsTrue (window.GetWalkthroughsForTest().GetTopic() == DebuggerTopic::HeatMap);
        }


        TEST_METHOD (TheZoomDemoEndsAtTheCodeZoomAndClosingFitsTheMapAgain)
        {
            CassoTheme   theme;
            TourHost     host;
            TourWindow   window (theme, host);
            int          fitted = 0;



            host.prefs.seen.insert (s_kGeneral);
            window.Relayout();
            window.TakeSnapshot (MakeSnapshot (true));
            fitted = window.GetHeatMapPane().GetView()->GetCellPx();

            window.GetWalkthroughsForTest().Start (DebuggerTopic::HeatMap);

            for (int i = 0; i < 5; i++)
            {
                window.GetWalkthroughsForTest().GetWalkthrough().Next();
            }

            Assert::IsTrue  (window.TickDemo (1000));
            Assert::IsTrue  (window.TickDemo (1000 + 5000));
            Assert::IsFalse (window.TickDemo (1000 + 5100), L"the zoom has finished");
            Assert::AreEqual (window.GetHeatMapPane().GetView()->GetCodeZoomPx(), window.GetHeatMapPane().GetView()->GetCellPx(),
                              L"the largest zoom with no room for a data byte's bits, about the PC of a cold map");

            window.GetWalkthroughsForTest().GetWalkthrough().Close();

            Assert::AreEqual (fitted, window.GetHeatMapPane().GetView()->GetCellPx());
        }


        TEST_METHOD (TheByteCardZoomsToTheCodeThenStopsTicking)
        {
            CassoTheme   theme;
            TourHost     host;
            TourWindow   window (theme, host);



            host.prefs.seen.insert (s_kGeneral);
            window.Relayout();
            window.TakeSnapshot (MakeSnapshot (true));
            window.GetWalkthroughsForTest().Start (DebuggerTopic::HeatMap);

            for (int i = 0; i < 6; i++)
            {
                window.GetWalkthroughsForTest().GetWalkthrough().Next();
            }

            Assert::IsTrue   (window.TickDemo (1000));
            Assert::IsTrue   (window.TickDemo (1000 + 5000), L"the tip waits for the byte's last reader and writer");
            Assert::IsTrue   (window.TickDemo (1000 + 5000 + 1000), L"and is shown once the wait is over");
            Assert::IsFalse  (window.TickDemo (1000 + 5000 + 1100));
            Assert::AreEqual (window.GetHeatMapPane().GetView()->GetCodeZoomPx(), window.GetHeatMapPane().GetView()->GetCellPx());
        }


        TEST_METHOD (TheRangesCardShowsASetAndTheNextCardPutsAllMemoryBack)
        {
            CassoTheme   theme;
            TourHost     host;
            TourWindow   window (theme, host);



            host.prefs.seen.insert (s_kGeneral);
            window.Relayout();
            window.TakeSnapshot (MakeSnapshot (true));

            Assert::IsTrue (window.GetHeatRangesPane().GetSets().shown.empty());

            window.GetWalkthroughsForTest().Start (DebuggerTopic::HeatMap);

            for (int i = 0; i < 3; i++)
            {
                window.GetWalkthroughsForTest().GetWalkthrough().Next();
            }

            Assert::IsFalse (window.GetHeatRangesPane().GetSets().shown.empty(), L"the ranges card shows a set");

            window.GetWalkthroughsForTest().GetWalkthrough().Next();

            Assert::IsTrue (window.GetHeatRangesPane().GetSets().shown.empty(), L"all memory again on the zoom card");
        }


        TEST_METHOD (TheMenuCardOpensItsMenuAndTheNextCardClosesIt)
        {
            CassoTheme   theme;
            TourHost     host;
            TourWindow   window (theme, host);
            size_t       logs   = 0;
            RECT         area   = {};



            window.Relayout();
            window.TakeSnapshot (MakeSnapshot (true));
            window.GetWalkthroughsForTest().Start (DebuggerTopic::General);

            for (const DebuggerWalkthroughTopics::Step & step : DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::General).steps)
            {
                if (step.area == DebuggerArea::DevicePanelsMenu)
                {
                    break;
                }

                logs++;
            }

            for (size_t i = 0; i < logs; i++)
            {
                window.GetWalkthroughsForTest().GetWalkthrough().Next();
            }

            Assert::IsTrue (window.GetMenuBar()->IsOpen(), L"View is open");

            area = window.GetWalkthroughAreaForTest (DebuggerArea::DevicePanelsMenu);
            Assert::IsTrue (area.bottom > window.GetMenuBar()->GetMenuRect (3).bottom, L"the outline takes in the open menu");

            window.GetWalkthroughsForTest().GetWalkthrough().Back();

            Assert::IsFalse (window.GetMenuBar()->IsOpen());
        }


        TEST_METHOD (TheFileCardsHighlightTheRowsTheyDescribe)
        {
            CassoTheme                                    theme;
            TourHost                                      host;
            TourWindow                                    window (theme, host);
            std::map<DebuggerArea, std::wstring>          rows;



            window.Relayout();
            window.TakeSnapshot (MakeSnapshot (true));
            window.GetWalkthroughsForTest().Start (DebuggerTopic::General);

            for (const DebuggerWalkthroughTopics::Step & step : DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::General).steps)
            {
                rows[step.area] = window.GetMenuBar()->GetHighlightLabel();
                window.GetWalkthroughsForTest().GetWalkthrough().Next();
            }

            Assert::AreEqual (std::wstring (L"Open symbol or debug file..."), rows[DebuggerArea::FileMenu]);
            Assert::AreEqual (std::wstring (L"Save project as..."),           rows[DebuggerArea::ProjectMenu]);
        }


        TEST_METHOD (TheLastCardOpensHelpAndItsWalkthroughsSubmenu)
        {
            CassoTheme   theme;
            TourHost     host;
            TourWindow   window (theme, host);
            RECT         area    = {};
            RECT         rows    = {};
            RECT         submenu = {};



            window.Relayout();
            window.TakeSnapshot (MakeSnapshot (true));
            window.GetWalkthroughsForTest().Start (DebuggerTopic::General);

            while (!window.GetWalkthroughsForTest().GetWalkthrough().IsLastStep())
            {
                window.GetWalkthroughsForTest().GetWalkthrough().Next();
            }

            submenu = window.GetMenuBar()->GetSubmenuRect();

            Assert::IsTrue  (window.GetMenuBar()->IsOpen(), L"Help is open");
            Assert::IsFalse (IsRectEmpty (&submenu), L"Walkthroughs is open beside it");

            area = window.GetWalkthroughAreaForTest (DebuggerArea::HelpMenu);
            rows = window.GetMenuBar()->GetDropdownRect();
            Assert::IsTrue (area.right > rows.right, L"the outline takes in the submenu");
        }


        TEST_METHOD (TheProfilerCardOpensTheProfilerAndClosesItAfter)
        {
            CassoTheme   theme;
            TourHost     host;
            TourWindow   window (theme, host);
            size_t       profiler = 0;



            window.Relayout();
            window.TakeSnapshot (MakeSnapshot (true));

            Assert::IsFalse (window.IsPaneShownForTest (DebuggerLayout::kProfiler));

            window.GetWalkthroughsForTest().Start (DebuggerTopic::General);

            for (const DebuggerWalkthroughTopics::Step & step : DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::General).steps)
            {
                if (step.area == DebuggerArea::Profiler)
                {
                    break;
                }

                profiler++;
            }

            for (size_t i = 0; i < profiler; i++)
            {
                window.GetWalkthroughsForTest().GetWalkthrough().Next();
            }

            Assert::IsTrue (window.IsPaneShownForTest (DebuggerLayout::kProfiler));

            window.GetWalkthroughsForTest().GetWalkthrough().Next();

            Assert::IsFalse (window.IsPaneShownForTest (DebuggerLayout::kProfiler), L"closed again, as it was");
        }


        TEST_METHOD (TheFlameGraphCardShowsTheFlameGraphAndPutsTheViewBack)
        {
            CassoTheme   theme;
            TourHost     host;
            TourWindow   window (theme, host);



            window.Relayout();
            window.TakeSnapshot (MakeSnapshot (true));
            window.GetWalkthroughsForTest().Start (DebuggerTopic::Profiler);

            Assert::IsTrue (window.IsPaneShownForTest (DebuggerLayout::kProfiler));

            while (!window.GetWalkthroughsForTest().GetWalkthrough().IsLastStep())
            {
                window.GetWalkthroughsForTest().GetWalkthrough().Next();
                Assert::IsTrue (window.IsPaneShownForTest (DebuggerLayout::kProfiler), L"open on every card");
            }

            Assert::IsTrue (window.GetProfilerPaneForTest().GetView() == ProfileRows::View::Flame);

            window.GetWalkthroughsForTest().GetWalkthrough().Close();

            Assert::IsTrue  (window.GetProfilerPaneForTest().GetView() == ProfileRows::View::Routines);
            Assert::IsFalse (window.IsPaneShownForTest (DebuggerLayout::kProfiler));
        }


        TEST_METHOD (TheProfilerCardsHaveASampleProfileAndTheMachinesComesBack)
        {
            CassoTheme                             theme;
            TourHost                               host;
            TourWindow                             window   (theme, host);
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = MakeSnapshot (true);



            window.Relayout();
            window.TakeSnapshot (snapshot);
            window.GetWalkthroughsForTest().Start (DebuggerTopic::Profiler);

            Assert::IsTrue   (window.GetLatestForTest().isSampleProfile);
            Assert::IsTrue   (window.GetProfilerPaneForTest().GetNavigator().GetLists().byOpcode.has_value(), L"the pane has it");
            Assert::IsFalse  (snapshot->profile.has_value(), L"the machine's snapshot is as it was");

            window.TakeSnapshot (MakeSnapshot (true));
            Assert::IsTrue   (window.GetLatestForTest().isSampleProfile, L"in each new snapshot too");

            window.GetWalkthroughsForTest().GetWalkthrough().Close();

            Assert::IsFalse  (window.GetLatestForTest().isSampleProfile);
            Assert::IsFalse  (window.GetProfilerPaneForTest().GetNavigator().GetLists().byOpcode.has_value(), L"no sample is left in the pane");
        }


        TEST_METHOD (TheCCardsOpenTheCPanesOverASampleAndCloseThemAfter)
        {
            CassoTheme  theme;
            TourHost    host;
            TourWindow  window (theme, host);



            window.Relayout();
            window.TakeSnapshot (MakeSnapshot (true));

            Assert::IsFalse (window.IsPaneShownForTest (DebuggerLayout::kLocals));
            Assert::IsFalse (window.IsPaneShownForTest (DebuggerLayout::kSource));

            window.GetWalkthroughsForTest().Start (DebuggerTopic::CDebugging);

            for (const DebuggerWalkthroughTopics::Step & step : DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::CDebugging).steps)
            {
                std::wstring          pane    = DebuggerWalkthroughTopics::GetPaneId (step.area);
                const IDxuiControl  * content = window.GetPaneContentForTest (pane);

                Assert::IsTrue (window.IsPaneShownForTest (pane), step.title);
                Assert::IsTrue (content != nullptr && content->IsVisible(), step.title);

                window.GetWalkthroughsForTest().GetWalkthrough().Next();
            }

            window.GetWalkthroughsForTest().GetWalkthrough().Close();

            for (const wchar_t * pane : { DebuggerLayout::kLocals, DebuggerLayout::kSoftStack, DebuggerLayout::kSoftRegisters, DebuggerLayout::kSource })
            {
                Assert::IsFalse (window.IsPaneShownForTest (pane), pane);
            }
        }


        TEST_METHOD (TheBasicCardsOpenTheProgramOverASampleAndCloseItAfter)
        {
            CassoTheme  theme;
            TourHost    host;
            TourWindow  window (theme, host);



            window.Relayout();
            window.TakeSnapshot (MakeSnapshot (true));
            Assert::IsFalse (window.IsPaneShownForTest (DebuggerLayout::kBasicProgram), L"closed at first");

            window.GetWalkthroughsForTest().Start (DebuggerTopic::BasicProgram);

            Assert::IsTrue  (window.IsPaneShownForTest (DebuggerLayout::kBasicProgram), L"the pane is open");
            Assert::IsTrue  (BasicWatches::IsStoppedInProgram (window.GetLatestForTest().basic), L"with the sample");
            Assert::IsTrue  (window.GetLatestForTest().pc >= 0xD000, L"in a statement, so Autos has its variables");

            for (const DebuggerWalkthroughTopics::Step & step : DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::BasicProgram).steps)
            {
                std::wstring  pane = DebuggerWalkthroughTopics::GetPaneId (step.area);

                Assert::IsTrue (pane.empty() || window.GetPaneContentForTest (pane)->IsVisible(), step.title);

                window.GetWalkthroughsForTest().GetWalkthrough().Next();
            }

            window.GetWalkthroughsForTest().GetWalkthrough().Close();
            Assert::IsFalse (window.IsPaneShownForTest (DebuggerLayout::kBasicVariables), L"closed again");


            Assert::IsFalse (window.IsPaneShownForTest (DebuggerLayout::kBasicProgram), L"closed again");
            Assert::IsFalse (window.GetLatestForTest().basic.has_value(), L"with no sample left");
        }


        //  Only the first card over the sample has the note, and only while the
        //  machine has no program for it.
        TEST_METHOD (ACardNotesTheSampleProgramOnlyWhileOneIsUsed)
        {
            static constexpr DebuggerTopic  kTopics[] = { DebuggerTopic::SourceDebugging, DebuggerTopic::CDebugging, DebuggerTopic::BasicProgram };
            static const std::wstring       s_kNote   = L"\n\n(sample program shown)";



            for (DebuggerTopic topic : kTopics)
            {
                for (bool needsSample : { true, false })
                {
                    MockWalkthroughHost   host;
                    MockWalkthroughPrefs  prefs;
                    DebuggerWalkthroughs  walkthroughs (host, &prefs);
                    int                   notes        = 0;

                    host.needsSample = needsSample;
                    walkthroughs.Start (topic);

                    for (const DxuiWalkthroughStep & step : walkthroughs.GetWalkthrough().GetSteps())
                    {
                        notes += step.body.ends_with (s_kNote) ? 1 : 0;
                    }

                    Assert::AreEqual (needsSample ? 1 : 0, notes);
                }
            }
        }


        TEST_METHOD (AProgramOfTheUsersIsNotReplacedByASample)
        {
            DebuggerViewSnapshot  snapshot;



            Assert::IsTrue  (WalkthroughSamples::IsNeeded (snapshot, DebuggerSample::Basic));
            Assert::IsTrue  (WalkthroughSamples::IsNeeded (snapshot, DebuggerSample::C));
            Assert::IsTrue  (WalkthroughSamples::IsNeeded (snapshot, DebuggerSample::Assembly));
            Assert::IsFalse (WalkthroughSamples::IsNeeded (snapshot, DebuggerSample::None));

            snapshot.basic  = WalkthroughSamples::MakeBasic();
            snapshot.cInfo  = std::make_shared<const CDebugInfo>();
            snapshot.source = DebuggerViewSnapshot::SourceState();
            snapshot.cFrames.resize      (1);
            snapshot.source->files.resize (1);

            Assert::IsFalse (WalkthroughSamples::IsNeeded (snapshot, DebuggerSample::Basic));
            Assert::IsFalse (WalkthroughSamples::IsNeeded (snapshot, DebuggerSample::C));
            Assert::IsFalse (WalkthroughSamples::IsNeeded (snapshot, DebuggerSample::Assembly));
        }


        //  The sample adds up as a real profile does: each frame to a frame's
        //  cycles, each node to its self cycles and its callees', and the
        //  routines to the whole.
        TEST_METHOD (TheSampleProfileAddsUp)
        {
            ProfileData  profile = WalkthroughSamples::MakeProfile();
            uint64_t     selves  = 0;



            for (const ProfileRoutineEntry & routine : profile.routines)
            {
                selves += routine.self;
            }

            Assert::AreEqual (profile.cycles, selves);
            Assert::AreEqual (profile.cycles, profile.tree.front().total);

            for (size_t i = 0; i < profile.tree.size(); i++)
            {
                uint64_t  sum = profile.tree[i].self;

                for (size_t under = i + 1; under < profile.tree.size() && profile.tree[under].depth > profile.tree[i].depth; under++)
                {
                    sum += (profile.tree[under].depth == profile.tree[i].depth + 1) ? profile.tree[under].total : 0;
                }

                Assert::AreEqual (profile.tree[i].total, sum);
            }

            for (const ProfileFrameEntry & frame : profile.frames)
            {
                uint64_t  sum = frame.other;

                for (const auto & share : frame.shares)
                {
                    Assert::IsTrue (share.first < profile.routines.size());
                    sum += share.second;
                }

                Assert::IsTrue (sum <= RoutineProfile::kCyclesPerFrame && sum + 32 >= RoutineProfile::kCyclesPerFrame);
            }
        }


        TEST_METHOD (TheBasicSampleIsStoppedAtOneOfItsLines)
        {
            DebuggerViewSnapshot::BasicState  basic = WalkthroughSamples::MakeBasic();



            Assert::IsTrue   (basic.hasProgram);
            Assert::AreEqual ((size_t) 16, basic.lines.size());
            Assert::IsTrue   (std::ranges::any_of (basic.lines, [&basic] (const BasicLine & line) { return line.number == basic.line; }));
        }


        TEST_METHOD (TheHeatMapCardsPointAtPartsOfTheHeatMap)
        {
            CassoTheme  theme;
            TourHost    host;
            TourWindow  window (theme, host);
            RECT        group = {};



            window.Relayout();
            window.TakeSnapshot (MakeSnapshot (true));
            group = window.GetWalkthroughAreaForTest (DebuggerArea::HeatMap);

            for (DebuggerArea area : { DebuggerArea::HeatMapSection, DebuggerArea::HeatMapBank, DebuggerArea::HeatMapRangeSet, DebuggerArea::HeatMapByte })
            {
                RECT  part = window.GetWalkthroughAreaForTest (area);
                RECT  both = {};

                Assert::IsFalse (IsRectEmpty (&part));
                Assert::IsTrue  (IntersectRect (&both, &part, &group) != FALSE);
            }
        }


        TEST_METHOD (ADockedPaneHasAnAreaAndTheNoneAreaHasNone)
        {
            CassoTheme  theme;
            TourHost    host;
            TourWindow  window (theme, host);
            RECT        code  = {};
            RECT        tips  = {};
            RECT        arrow = {};
            RECT        none  = {};



            window.Relayout();

            code  = window.GetWalkthroughAreaForTest (DebuggerArea::Disassembly);
            tips  = window.GetWalkthroughAreaForTest (DebuggerArea::DisassemblyTips);
            arrow = window.GetWalkthroughAreaForTest (DebuggerArea::DisassemblyArrows);
            none  = window.GetWalkthroughAreaForTest (DebuggerArea::None);

            Assert::IsFalse (IsRectEmpty (&code));
            Assert::IsFalse (IsRectEmpty (&tips));
            Assert::IsTrue  (IsRectEmpty (&arrow), L"no branch at the PC, so only the picture");
            Assert::IsTrue  (IsRectEmpty (&none));
        }


        //  With "Show source code" off, source lines are above the sample's
        //  code on the last card, and the option is off after it.
        TEST_METHOD (TheAssemblyCardsOutlineTheirPartsAndShowSourceInTheDisassembly)
        {
            CassoTheme          theme;
            TourHost            host;
            TourWindow          window  (theme, host);
            DisassemblyOptions  options;
            RECT                source  = {};
            RECT                line    = {};
            RECT                heat    = {};
            RECT                step    = {};
            RECT                both    = {};
            auto                hasRows = [&window]
            {
                const std::vector<DisassemblyOptions::Row>  rows = window.GetCodeGroup().GetView (0).GetRows();

                return std::ranges::any_of (rows, [] (const DisassemblyOptions::Row & row) { return row.codeLine < 0; });
            };



            options.Set (DisassemblyOptions::Option::Source, false);
            window.GetCodeGroup().SetOptions (options);
            window.Relayout();
            window.TakeSnapshot (MakeSnapshot (true));
            window.GetWalkthroughsForTest().Start (DebuggerTopic::SourceDebugging);
            window.GetWalkthroughsForTest().GetWalkthrough().Next();
            window.Relayout();

            source = window.GetWalkthroughAreaForTest (DebuggerArea::Source);
            line   = window.GetWalkthroughAreaForTest (DebuggerArea::SourceLine);
            heat   = window.GetWalkthroughAreaForTest (DebuggerArea::SourceHeat);
            step   = window.GetWalkthroughAreaForTest (DebuggerArea::StepBy);

            Assert::IsFalse (IsRectEmpty (&heat));
            Assert::IsTrue  (heat.bottom - heat.top < (source.bottom - source.top) / 4, L"one button");
            Assert::IsTrue  (IntersectRect (&both, &heat, &source), L"on the source tab's toolbar");
            Assert::IsTrue  (IntersectRect (&both, &line, &source), L"on the source tab");
            Assert::IsFalse (IsRectEmpty (&step));
            Assert::IsTrue  (step.top >= source.bottom, L"on the status bar");
            Assert::IsFalse (hasRows(), L"not before the last card");

            while (!window.GetWalkthroughsForTest().GetWalkthrough().IsLastStep())
            {
                window.GetWalkthroughsForTest().GetWalkthrough().Next();
            }

            Assert::IsTrue  (hasRows(), L"source lines in the disassembly");
            Assert::IsFalse (window.GetCodeGroup().GetOptions().IsOn (DisassemblyOptions::Option::Source), L"the option isn't changed");

            window.GetWalkthroughsForTest().GetWalkthrough().Close();

            Assert::IsFalse (hasRows(), L"none after the walkthrough");
        }


        //  Each line of the sample's code has its source line, one is at the
        //  PC, and its bytes run on from the line before.
        TEST_METHOD (TheAssemblySamplesCodeMatchesItsSource)
        {
            WalkthroughSamples                         samples;
            WalkthroughSamples::Snapshot               sample  = samples.Apply (MakeSnapshot (true), DebuggerSample::Assembly);
            const DebuggerViewSnapshot::SourceState  & source  = *sample->source;
            int                                        current = 0;
            size_t                                     next    = 0x0300;



            Assert::IsFalse (sample->codeViews[0].empty());

            for (const DebuggerViewSnapshot::CodeLine & line : sample->codeViews[0])
            {
                Assert::AreEqual (next, (size_t) line.address);
                Assert::IsTrue   (line.sourceLine > 0);
                Assert::IsTrue   (source.lineRanges->contains ({ line.sourceFileId, line.sourceLine }));

                next    += (line.bytes.size() + 1) / 3;
                current += line.isCurrent ? 1 : 0;
            }

            Assert::AreEqual (1, current);
            Assert::IsTrue   (sample->heatColumns != nullptr && sample->heatColumns->execute[0x0305] > sample->heatColumns->execute[0x0300], L"the loop is hotter");
        }


        TEST_METHOD (TheWaybackCardsOutlineTheReverseButtonsAndTheHistoryField)
        {
            CassoTheme  theme;
            TourHost    host;
            TourWindow  window (theme, host);
            RECT        bar      = {};
            RECT        reverse  = {};
            RECT        run      = {};
            RECT        steps    = {};
            RECT        status   = {};
            RECT        both     = {};



            window.Relayout();
            window.TakeSnapshot (MakeSnapshot (true));

            bar     = window.GetWalkthroughAreaForTest (DebuggerArea::CommandBar);
            reverse = window.GetWalkthroughAreaForTest (DebuggerArea::ReverseCommands);
            run     = window.GetWalkthroughAreaForTest (DebuggerArea::ReverseRun);
            steps   = window.GetWalkthroughAreaForTest (DebuggerArea::StepCommands);
            status  = window.GetWalkthroughAreaForTest (DebuggerArea::HistoryStatus);

            Assert::IsFalse (IsRectEmpty (&run));
            Assert::IsFalse (IsRectEmpty (&steps));
            Assert::IsTrue  (steps.left > bar.left && steps.right < run.left, L"the forward step buttons are before the reverse ones");
            Assert::IsTrue  (IntersectRect (&both, &run, &reverse) && EqualRect (&both, &run), L"the run button is one of the reverse buttons");
            Assert::IsTrue  (reverse.right - reverse.left > run.right - run.left, L"with the step buttons beside it");
            Assert::IsTrue  (reverse.right - reverse.left < bar.right - bar.left,  L"and without the forward ones");
            Assert::IsFalse (IsRectEmpty (&status));
            Assert::IsTrue  (status.top > bar.bottom, L"on the status bar");
        }
    };
}
