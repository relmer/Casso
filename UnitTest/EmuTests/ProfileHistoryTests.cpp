#include "Pch.h"

#include "HResultAssert.h"
#include "TestMachine.h"
#include "Core/TextEncoding.h"
#include "Debugger/Reverse/ReverseController.h"
#include "Shell/DebugEventLogs.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace ProfileHistoryTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ProfileRig
    //
    //  An enhanced //e recording history from its start, run long enough for
    //  history to have many stretches; the machine counts as stopped, so the
    //  stretch since the newest keyframe is replayed too.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class ProfileRig
    {
    public:
        static constexpr uint64_t  kRunCycles = 3'000'000;

        TestMachine        machine    { "Apple2eEnhanced" };
        ReverseController  controller { machine };
        DebugEventLogs     logs       { machine };



        ProfileRig()
        {
            HRESULT  hr = S_OK;



            hr = controller.Start (ReverseSettings());
            AssertSucceeded (hr, L"Start");

            logs.Start (&controller);
            logs.GetProfileHistory().SetIsStopped ([] { return true; });

            machine.GetRunner().RunCycles (kRunCycles);

            hr = controller.GetKeyframes().WaitForPending();
            AssertSucceeded (hr, L"WaitForPending");
        }



        ~ProfileRig()
        {
            logs.Stop();
            controller.Stop();
        }



        //  The finished counts of a build from fromCycle, to toCycle or the
        //  machine's position.
        ProfileCountsPtr  BuildFrom (uint64_t fromCycle, std::optional<uint64_t> toCycle = {})
        {
            ProfileCountsPtr  counts;
            std::string       error;
            HRESULT           hr     = S_OK;
            bool              isDone = false;



            hr = logs.GetProfileHistory().Build (fromCycle, error, toCycle);
            AssertSucceeded (hr, TextEncoding::NarrowToWide (error).c_str());

            logs.GetProfileHistory().WaitForWork();

            //  Each call adds blocks up for a few milliseconds.
            while (!isDone && logs.GetProfileHistory().GetProgress().has_value())
            {
                isDone = logs.GetProfileHistory().Pump (counts);
            }

            Assert::IsTrue (isDone, L"the build did not finish");
            return counts;
        }
    };





    TEST_CLASS (ProfileHistoryTests)
    {
    public:

        ////////////////////////////////////////////////////////////////////////////////
        //
        //  AllOfHistoryIsProfiled
        //
        //  A build from the first cycle replays every stretch to the machine's
        //  position: its cycles are the whole run's, within the cycles of the
        //  instruction under way, and it has routines.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (AllOfHistoryIsProfiled)
        {
            ProfileRig        rig;
            ProfileCountsPtr  counts = rig.BuildFrom (0);
            uint64_t          first  = rig.controller.GetKeyframes().GetArena().GetInfo (0).cycle;
            uint64_t          span   = rig.machine.GetCpu()->GetTotalCycles() - first;



            Assert::IsTrue (counts != nullptr);
            Assert::IsTrue (counts->table.GetInstructionCount() > 0, L"no instructions");
            Assert::IsTrue (counts->table.GetTotalCycles() + 8 >= span && counts->table.GetTotalCycles() <= span + 8, std::format (L"{} cycles counted of {}", counts->table.GetTotalCycles(), span).c_str());
            Assert::IsFalse (counts->routines.GetRoutines().empty(), L"no routines");
            Assert::IsFalse (rig.logs.GetProfileHistory().GetProgress().has_value(), L"still building");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  APeriodCountsOnlyItsOwnInstructions
        //
        //  A build of the last stretch of cycles counts only the instructions
        //  that start in it, though the replay starts at an earlier keyframe.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (APeriodCountsOnlyItsOwnInstructions)
        {
            constexpr uint64_t  kPeriod = 500'000;
            ProfileRig          rig;
            uint64_t            now     = rig.machine.GetCpu()->GetTotalCycles();
            ProfileCountsPtr    counts  = rig.BuildFrom (now - kPeriod);



            Assert::IsTrue (counts->table.GetTotalCycles() + 8 >= kPeriod && counts->table.GetTotalCycles() <= kPeriod + 8,
                            std::format (L"{} cycles counted of {}", counts->table.GetTotalCycles(), kPeriod).c_str());
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  ARangeCountsOnlyItsOwnCycles
        //
        //  A build of a range in the middle of history counts only the
        //  instructions that start in it, and a block it cut short is not
        //  cached for a later build of the whole.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (ARangeCountsOnlyItsOwnCycles)
        {
            ProfileRig        rig;
            uint64_t          first  = rig.controller.GetKeyframes().GetArena().GetInfo (0).cycle;
            uint64_t          span   = rig.machine.GetCpu()->GetTotalCycles() - first;
            uint64_t          from   = first + span / 4;
            uint64_t          to     = first + span / 2;
            ProfileCountsPtr  counts;
            ProfileCountsPtr  whole;



            rig.logs.GetProfileHistory().SetBlockPositions (100'000);

            counts = rig.BuildFrom (from, to);
            Assert::IsTrue (counts->historyRange == CycleRange { from, to }, L"the counts have the range asked for");
            Assert::IsTrue (counts->table.GetTotalCycles() + 8 >= to - from && counts->table.GetTotalCycles() <= to - from + 8,
                            std::format (L"{} cycles counted of {}", counts->table.GetTotalCycles(), to - from).c_str());

            whole = rig.BuildFrom (0);
            Assert::IsTrue (whole->table.GetTotalCycles() + 8 >= span && whole->table.GetTotalCycles() <= span + 8,
                            std::format (L"{} cycles counted of {}", whole->table.GetTotalCycles(), span).c_str());

            //  A range shorter than a frame of video has many shorter frames.
            counts = rig.BuildFrom (from, from + 10'000);
            Assert::IsTrue (counts->routines.GetFrameCycles() < RoutineProfile::kCyclesPerFrame);
            Assert::IsTrue (counts->routines.GetFrames().size() > 100, std::to_wstring (counts->routines.GetFrames().size()).c_str());
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  BlocksAddUpAndAreReused
        //
        //  Cut into many blocks, replayed at once, the history's counts add up
        //  to the whole run's, the frames begin at its start, and a second
        //  build replays only the blocks not in the cache, to the same counts.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (BlocksAddUpAndAreReused)
        {
            ProfileRig                          rig;
            std::vector<ProfileHistory::Block>  blocks;
            ProfileCountsPtr                    counts;
            ProfileCountsPtr                    again;
            uint64_t                            first  = rig.controller.GetKeyframes().GetArena().GetInfo (0).cycle;
            uint64_t                            span   = rig.machine.GetCpu()->GetTotalCycles() - first;



            rig.logs.GetProfileHistory().SetBlockPositions (100'000);
            rig.logs.GetProfileHistory().GetBlocks (0, blocks);
            Assert::IsTrue (blocks.size() > 2, std::format (L"{} blocks", blocks.size()).c_str());

            counts = rig.BuildFrom (0);
            Assert::IsTrue (counts->table.GetTotalCycles() + 8 >= span && counts->table.GetTotalCycles() <= span + 8, std::format (L"{} cycles counted of {}", counts->table.GetTotalCycles(), span).c_str());
            Assert::IsTrue (counts->routines.GetFrames().front().index <= first / RoutineProfile::kCyclesPerFrame + 1, L"the frames begin at history's start");

            again = rig.BuildFrom (0);
            Assert::IsTrue   (rig.logs.GetProfileHistory().GetReusedCount() > 0, L"no block was cached");
            Assert::AreEqual (counts->table.GetTotalCycles(),      again->table.GetTotalCycles());
            Assert::AreEqual (counts->table.GetInstructionCount(), again->table.GetInstructionCount());
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  AZoomReplaysOnlyItsEnds
        //
        //  A part of a period already counted is added up from its blocks: at
        //  most the block at each end is replayed, and the one at the far end
        //  only to the first keyframe past it. The two halves together have
        //  the whole's cycles.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (AZoomReplaysOnlyItsEnds)
        {
            ProfileRig                          rig;
            std::vector<ProfileHistory::Block>  blocks;
            ProfileCountsPtr                    whole;
            ProfileCountsPtr                    early;
            ProfileCountsPtr                    late;
            const KeyframeArena               & arena  = rig.controller.GetKeyframes().GetArena();
            uint64_t                            first  = arena.GetInfo (0).cycle;
            uint64_t                            now    = rig.machine.GetCpu()->GetTotalCycles();
            uint64_t                            middle = first + (now - first) * 5 / 9;
            size_t                              next   = 0;
            size_t                              limit  = 0;



            //  The parts of a period this short have shorter frames than the whole's.
            rig.logs.GetProfileHistory().SetBlockPositions (100'000);
            rig.logs.GetProfileHistory().SetFrameCycles    (RoutineProfile::kCyclesPerFrame);

            whole = rig.BuildFrom (0);
            early = rig.BuildFrom (first, middle);

            rig.logs.GetProfileHistory().GetBlocks (first, blocks, middle);
            Assert::IsTrue (blocks.size() > 3, std::format (L"{} blocks", blocks.size()).c_str());
            Assert::IsTrue (rig.logs.GetProfileHistory().GetReusedCount() + 1 >= blocks.size(), L"only the last block was replayed");

            while (next < arena.GetCount() && arena.GetInfo (next).cycle < middle)
            {
                next++;
            }

            Assert::IsTrue   (next < arena.GetCount());
            Assert::AreEqual (arena.GetInfo (next).position, blocks.back().bounds.endPosition, L"to the keyframe past the end");

            late = rig.BuildFrom (middle, now);
            rig.logs.GetProfileHistory().GetBlocks (middle, blocks, now);
            Assert::IsTrue (rig.logs.GetProfileHistory().GetReusedCount() + 2 >= blocks.size(), L"only the blocks at the ends were replayed");

            //  Past its limit the cache drops the oldest blocks, and a build
            //  of the whole has the same counts.
            limit = rig.logs.GetProfileHistory().GetCachedBytes() / 2;
            rig.logs.GetProfileHistory().SetMaxCachedBytes (limit);
            (void) rig.BuildFrom (first, middle);
            late  = rig.BuildFrom (middle, now);
            whole = rig.BuildFrom (0);
            Assert::IsTrue (rig.logs.GetProfileHistory().GetCachedBytes() > 0 && rig.logs.GetProfileHistory().GetCachedBytes() <= limit, L"the cache is within its limit");

            Assert::AreEqual (whole->table.GetInstructionCount(), early->table.GetInstructionCount() + late->table.GetInstructionCount());
            Assert::AreEqual (whole->table.GetTotalCycles(),      early->table.GetTotalCycles()      + late->table.GetTotalCycles());
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  AnEditsBoundaryStartsABound
        //
        //  A memory edit made live takes a boundary keyframe, whose state does
        //  not follow from the one before it, so the bounds are cut there and
        //  a replay starts at it.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (AnEditsBoundaryStartsABound)
        {
            constexpr Word      kEdited     = 0x1F00;
            constexpr uint64_t  kMoreCycles = 500'000;

            ProfileRig                      rig;
            std::vector<DebugEventBounds>   bounds;
            const KeyframeStore           & keyframes = rig.controller.GetKeyframes();
            uint64_t                        boundary  = 0;
            bool                            isCut     = false;
            HRESULT                         hr        = S_OK;



            rig.machine.GetMemoryBus().WriteByte (kEdited, 0x5A);

            hr = rig.controller.GetSeeker().OnMachineChanged();
            AssertSucceeded (hr, L"OnMachineChanged");

            boundary = keyframes.GetArena().GetInfo (keyframes.GetArena().GetCount() - 1).position;
            Assert::IsTrue (keyframes.GetArena().GetInfo (keyframes.GetArena().GetCount() - 1).isBoundary, L"the edit took a boundary keyframe");

            rig.machine.GetRunner().RunCycles (kMoreCycles);

            hr = rig.controller.GetKeyframes().WaitForPending();
            AssertSucceeded (hr, L"WaitForPending");

            rig.logs.GetProfileHistory().GetBounds (0, bounds);

            isCut = std::any_of (bounds.begin(), bounds.end(), [boundary] (const DebugEventBounds & b) { return b.startPosition == boundary; });

            Assert::IsTrue (isCut, L"a bound starts at the boundary keyframe");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  ABuildThatCannotStartIsNotLeftBuilding
        //
        //  A replay its work queue does not take fails the build, and
        //  the profile is not left building, with nothing to finish it.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (ABuildThatCannotStartIsNotLeftBuilding)
        {
            class RefusingQueue : public IWorkQueue
            {
            public:
                HRESULT  Submit (WorkFunction, void *) override { return E_FAIL; }
                void     WaitAll() override {}
            };

            ProfileRig        rig;
            RefusingQueue     queue;
            ProfileCountsPtr  counts;
            std::string       error;
            HRESULT           hr     = S_OK;



            rig.logs.GetProfileHistory().SetWorkQueue (&queue);

            hr = rig.logs.GetProfileHistory().Build (0, error);

            Assert::IsTrue  (FAILED (hr));
            Assert::IsFalse (error.empty());
            Assert::IsFalse (rig.logs.GetProfileHistory().GetProgress().has_value(), L"not left building");
            Assert::IsFalse (rig.logs.GetProfileHistory().Pump (counts));
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  NoHistoryIsAnError
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (NoHistoryIsAnError)
        {
            TestMachine     machine { "Apple2eEnhanced" };
            DebugEventLogs  logs    { machine };
            std::string     error;
            HRESULT         hr      = S_OK;



            hr = logs.GetProfileHistory().Build (0, error);

            Assert::IsTrue  (FAILED (hr));
            Assert::IsFalse (error.empty());
        }
    };
}
