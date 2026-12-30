#include "Pch.h"

#include "DebuggerTests/OperandTipWindow.h"
#include "Ui/Debugger/Panes/CommLogController.h"
#include "Ui/Debugger/Panes/CommLogPane.h"
#include "Ui/Debugger/Panes/CommSignalGraph.h"
#include "Ui/Debugger/Panes/EventLogControllers.h"
#include "Ui/Debugger/Panes/IoLogPane.h"
#include "Ui/Debugger/Panes/LogGraphPart.h"
#include "Ui/Debugger/Panes/SharedLogLanes.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  MockLaneSource
    //
    //  A log with one lane, at level 1 over all the cycles it is built for.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class MockLaneSource : public ILogLaneSource
    {
    public:
        MockLaneSource (const char * name, std::wstring title) : name (name), title (std::move (title)) {}

        const char              * GetLaneLogName() const override { return name; }
        std::wstring              GetLaneLogTitle() const override { return title; }
        void                      UseLanes          (const void *, bool isUsed) override { this->isUsed = isUsed; }
        uint64_t                  GetLaneRevision() const override { return revision; }
        std::optional<uint64_t>   GetFirstLaneCycle() const override { return firstCycle; }
        void                      RequestLanes      (uint64_t first) override { requested = first; }

        void  BuildLanes (uint64_t first, uint64_t last, std::vector<CommLane> & outLanes) override
        {
            CommLane  lane;



            lane.name = L"Speaker";
            lane.segments.push_back ({ .first = first, .last = last, .level = 1, .note = L"on" });
            outLanes.push_back (lane);
        }

        const char               * name;
        std::wstring               title;
        bool                       isUsed     = false;
        uint64_t                   revision   = 1;
        std::optional<uint64_t>    firstCycle = 0;
        std::optional<uint64_t>    requested;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  SharedLogLanesTests
    //
    //  The lanes a log's graph has from the other logs.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (SharedLogLanesTests)
    {
    public:

        TEST_METHOD (OnlyAnAddedLogHasLanes)
        {
            MockLaneSource         sound (  "soundlog", L"sound");
            MockLaneSource         video (  "videolog", L"video");
            SharedLogLanes         shared;
            std::vector<CommLane>  lanes (1);



            shared.SetSources ({ &sound, &video });
            shared.AddLanes   (100, 200, lanes);
            Assert::AreEqual  ((size_t) 1, lanes.size(), L"off at first");

            shared.Add       (video, true);
            Assert::IsTrue   (shared.IsChanged());
            shared.AddLanes  (100, 200, lanes);
            Assert::IsFalse  (shared.IsChanged());

            Assert::AreEqual ((size_t) 2, lanes.size());
            Assert::AreEqual (std::wstring (L"Speaker (video)"), lanes[1].name);
            Assert::AreEqual (std::wstring (L"Speaker"), lanes[1].label);
            Assert::IsTrue   (video.requested == std::optional<uint64_t> (100));
            Assert::IsFalse  (sound.requested.has_value());

            sound.revision++;
            Assert::IsFalse (shared.IsChanged(), L"not in the graph");
            video.revision++;
            Assert::IsTrue  (shared.IsChanged());
        }


        TEST_METHOD (TheCyclesBeforeTheLogsOldestRowAreMarked)
        {
            MockLaneSource         sound ("soundlog", L"sound");
            SharedLogLanes         shared;
            std::vector<CommLane>  lanes;



            shared.SetSources ({ &sound });
            shared.Add        (sound, true);

            sound.firstCycle = 150;
            shared.AddLanes  (100, 200, lanes);
            Assert::AreEqual ((size_t) 2, lanes[0].segments.size());
            Assert::AreEqual (std::wstring (L"not loaded"), lanes[0].segments[0].note);
            Assert::AreEqual ((uint64_t) 150, lanes[0].segments[0].last);
            Assert::AreEqual ((uint64_t) 150, lanes[0].segments[1].first);

            lanes.clear();
            sound.firstCycle.reset();
            shared.AddLanes  (100, 200, lanes);
            Assert::AreEqual ((size_t) 1, lanes[0].segments.size(), L"no rows yet");
            Assert::AreEqual ((uint64_t) 200, lanes[0].segments[0].last);
        }


        TEST_METHOD (AnAddedLogIsInUseWhileTheGraphIsShown)
        {
            MockLaneSource  sound ("soundlog", L"sound");
            MockLaneSource  video ("videolog", L"video");
            SharedLogLanes  shared;



            shared.SetSources ({ &sound, &video });
            shared.Add        (sound, true);
            shared.SetInUse   (true);
            Assert::IsTrue    (sound.isUsed);
            Assert::IsFalse   (video.isUsed);

            shared.SetInUse   (false);
            Assert::IsFalse   (sound.isUsed);
        }


        TEST_METHOD (TheOptionsHaveTheAddedLogs)
        {
            MockLaneSource  sound ("soundlog", L"sound");
            MockLaneSource  video ("videolog", L"video");
            SharedLogLanes  shared;
            SharedLogLanes  read;



            Assert::AreEqual (std::string(), shared.GetOptionsText());

            shared.Add       (video, true);
            shared.Add       (sound, true);
            Assert::AreEqual (std::string (";addedLanes=soundlog,videolog"), shared.GetOptionsText());

            read.SetOptionsText ("graph=1;addedLanes=videolog;laneHeight=18");
            Assert::IsTrue      (read.IsAdded (video));
            Assert::IsFalse     (read.IsAdded (sound));
        }


        TEST_METHOD (TheSerialGraphHasTheSoundLogsLanes)
        {
            CassoTheme              theme  = CassoTheme::MakeSkeuomorphic();
            NullDebuggerWindowHost  host;
            OperandResultTipTests::TipWindow  window (theme, host);
            DxuiDpiScaler           scaler;
            CommLogController     * serial = nullptr;
            IoLogController       * sound  = nullptr;
            DebugLogDeltas          deltas;
            IoLogDelta              delta;
            IoLogRow                row;
            int                     height = 0;
            std::string             saved;
            auto                    frame  = [&] (const DebugLogDeltas & sent)
            {
                serial->ApplyLogDeltas (sent, true);
                sound->ApplyLogDeltas  (sent, true);
                serial->ApplyLogDeltas ({}, true);
            };



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout   (RECT { 0, 0, 1400, 900 }, scaler);
            window.ShowPane (DebuggerLayout::kSerialLog);
            window.Layout   (RECT { 0, 0, 1400, 900 }, scaler);

            serial = dynamic_cast<CommLogController *> (window.FindPaneForTest (DebuggerLayout::kSerialLog));
            sound  = dynamic_cast<IoLogController *>   (window.FindPaneForTest (DebuggerLayout::kSoundLog));

            for (uint64_t cycle : { 1000, 9000 })
            {
                row.position    = cycle;
                row.cycle       = cycle;
                row.event       = { .cycle = cycle, .kind = IoEventKind::SerialSent, .chip = 2, .value = 0x41 };
                delta.newer.push_back (row);
            }

            deltas.GetIo (DebugLogKind::Serial).push_back (delta);
            frame (deltas);
            height = serial->GetGraph().GetHeightDip();
            Assert::IsFalse (sound->GetModel().IsShown(), L"its pane is closed");

            serial->AddLog (*sound, true);
            deltas = {};
            delta  = {};
            row.event = { .cycle = 5000, .kind = IoEventKind::Speaker };
            row.position = row.cycle = 5000;
            delta.newer.push_back (row);
            deltas.GetIo (DebugLogKind::Sound).push_back (delta);
            frame (deltas);

            Assert::IsTrue (sound->GetModel().IsShown(), L"the serial log's graph has its lanes");
            Assert::IsTrue (serial->GetGraph().GetHeightDip() > height);
            Assert::IsTrue (serial->GetGraph().GetLaneName (CommGraph::kSerialLaneCount).ends_with (L"(sound)"));
        }
    };
}
