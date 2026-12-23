#include "Pch.h"

#include "EmuTests/ShellHistoryRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace ShellHistoryTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ShellHistoryTests
    //
    //  The machine's history is the shell's, not the debugger's: recording,
    //  moves and the return to live work with no debugger attached, and the
    //  debugger attached follows the same history.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (ShellHistoryTests)
    {
    public:

        TEST_METHOD (HistoryRecordsWithNoDebuggerAttached)
        {
            ShellRig  rig (false);



            rig.RunFrames (kFrames);

            Assert::IsTrue (rig.shell->GetHistory().IsRecording(), L"history is recorded with no debugger attached");
            Assert::IsTrue (rig.shell->GetHistory().GetReverseHost()->GetController().GetKeyframes().GetArena().GetCount() > 0, L"and takes keyframes");
        }


        TEST_METHOD (AStepBackAndGoLiveWorkWithNoDebuggerAttached)
        {
            ShellRig  rig (false);
            uint64_t  live = 0;



            rig.RunFrames (kFrames);
            live = rig.shell->GetMachine().GetRunner().GetPosition();

            rig.Reverse (ReverseCommand::StepBack);

            Assert::IsTrue (rig.shell->GetHistory().IsBehindLive(), L"a step back moves the machine into history");
            Assert::AreEqual<uint64_t> (live - 1, rig.shell->GetMachine().GetRunner().GetPosition(), L"one instruction back");

            rig.shell->GetHistory().UpdateCaption();
            Assert::IsFalse (rig.shell->GetHistory().GetCaption().empty(), L"the caption notes the replay");

            rig.Reverse (ReverseCommand::GoLive);

            Assert::IsFalse (rig.shell->GetHistory().IsBehindLive(), L"go live returns to the live end");
            Assert::AreEqual<uint64_t> (live, rig.shell->GetMachine().GetRunner().GetPosition(), L"where it was");
        }


        TEST_METHOD (TheDebuggerFollowsTheShellsHistory)
        {
            ShellRig  rig (true);



            rig.RunFrames (kFrames);
            rig.Reverse (ReverseCommand::StepBack);

            Assert::IsTrue (rig.shell->GetHistory().IsBehindLive(), L"the shell's history moved");
            Assert::IsTrue (rig.shell->GetDebugger().GetSliceHooks().isBehindLive, L"and the debugger reads the same position");
        }


        TEST_METHOD (TurningHistoryOffStopsRecordingAndClearsTheCaption)
        {
            ShellRig  rig (false);



            rig.RunFrames (kFrames);
            rig.Reverse (ReverseCommand::StepBack);
            rig.shell->GetHistory().UpdateCaption();

            rig.SetOptions (false);

            Assert::IsFalse (rig.shell->GetHistory().IsRecording(), L"recording stops");
            Assert::IsFalse (rig.shell->GetHistory().IsBehindLive(), L"the machine is live");
            Assert::IsTrue  (rig.shell->GetHistory().GetCaption().empty(), L"the caption note is gone");
        }


        TEST_METHOD (TheHistoryMenuItemsAreEnabledByTheirRules)
        {
            //  Rewind and step back: on, and past the oldest point.
            Assert::IsTrue  (ShellHistory::IsMenuItemEnabled (IDM_HISTORY_REWIND,    true,  false, false, false), L"rewind, live");
            Assert::IsTrue  (ShellHistory::IsMenuItemEnabled (IDM_HISTORY_REWIND,    true,  true,  false, false), L"rewind, behind live");
            Assert::IsFalse (ShellHistory::IsMenuItemEnabled (IDM_HISTORY_REWIND,    true,  true,  true,  false), L"rewind, at the oldest point");
            Assert::IsFalse (ShellHistory::IsMenuItemEnabled (IDM_HISTORY_REWIND,    false, false, false, false), L"rewind, history off");
            Assert::IsTrue  (ShellHistory::IsMenuItemEnabled (IDM_HISTORY_STEP_BACK, true,  false, false, false), L"step back, live");
            Assert::IsFalse (ShellHistory::IsMenuItemEnabled (IDM_HISTORY_STEP_BACK, true,  true,  true,  false), L"step back, at the oldest point");
            Assert::IsFalse (ShellHistory::IsMenuItemEnabled (IDM_HISTORY_STEP_BACK, false, false, false, false), L"step back, history off");

            //  Forward and go live: behind live.
            Assert::IsTrue  (ShellHistory::IsMenuItemEnabled (IDM_HISTORY_FORWARD,   true,  true,  false, false), L"forward, behind live");
            Assert::IsFalse (ShellHistory::IsMenuItemEnabled (IDM_HISTORY_FORWARD,   true,  false, false, false), L"forward, live");
            Assert::IsFalse (ShellHistory::IsMenuItemEnabled (IDM_HISTORY_FORWARD,   false, true,  false, false), L"forward, history off");
            Assert::IsTrue  (ShellHistory::IsMenuItemEnabled (IDM_HISTORY_GO_LIVE,   true,  true,  false, false), L"go live, behind live");
            Assert::IsFalse (ShellHistory::IsMenuItemEnabled (IDM_HISTORY_GO_LIVE,   true,  false, false, false), L"go live, live");

            //  History on: always.
            Assert::IsTrue  (ShellHistory::IsMenuItemEnabled (IDM_HISTORY_TOGGLE,    true,  false, false, false), L"history on, on");
            Assert::IsTrue  (ShellHistory::IsMenuItemEnabled (IDM_HISTORY_TOGGLE,    false, false, false, false), L"history on, off");

            for (WORD id : { IDM_HISTORY_REWIND, IDM_HISTORY_STEP_BACK, IDM_HISTORY_FORWARD, IDM_HISTORY_GO_LIVE, IDM_HISTORY_TOGGLE })
            {
                Assert::IsFalse (ShellHistory::IsMenuItemEnabled (id, true, true, false, true), L"under a modal dialog");
            }
        }


        TEST_METHOD (InputHeldWhilePausedBehindLiveRunsTheReplay)
        {
            ShellRig              rig (false);
            HistoryDivergence  &  divergence = rig.shell->GetDebugger().GetDivergence();



            rig.RunFrames (kFrames);
            rig.Reverse (ReverseCommand::StepBack);
            rig.shell->GetCpuManager().SetPaused (true);

            divergence.HoldInput (HeldInput::MousePress);

            Assert::IsFalse (rig.shell->GetCpuManager().IsPaused(), L"the replay runs, so the guest reads the input");
        }


        TEST_METHOD (ADebuggerEditBehindLiveForksWithNoQuestion)
        {
            ShellRig              rig (false);
            ShellHistory       &  history    = rig.shell->GetHistory();
            HistoryDivergence  &  divergence = rig.shell->GetDebugger().GetDivergence();
            DebugCommand          edit;



            rig.RunFrames (kFrames);
            rig.Reverse (ReverseCommand::StepBack);

            Assert::IsTrue (divergence.GuardEdit (edit), L"the edit is made");
            Assert::IsFalse (history.IsBehindLive(), L"live where it was made");
            Assert::AreEqual<size_t> (1, history.GetReverseHost()->GetController().GetKeyframes().GetArena().GetBranchCount(), L"the future left behind is a branch");
        }


        TEST_METHOD (CancelingTurningHistoryOffKeepsItOn)
        {
            ShellRig        rig (false);
            ShellHistory &  history = rig.shell->GetHistory();
            int             asked   = 0;
            bool            isSaved = false;



            history.SetConfirmTurnOff ([&asked] { asked++; return false; });

            isSaved = history.SaveOptions (false, kBudgetMb);

            Assert::AreEqual (1, asked, L"the confirmation is shown");
            Assert::IsFalse  (isSaved, L"the change is canceled");
            Assert::IsTrue   (history.GetSettings().isRecording, L"and history stays on");
        }


        TEST_METHOD (ConfirmingTurnsHistoryOffAndOnAsksNothing)
        {
            ShellRig        rig (false);
            ShellHistory &  history = rig.shell->GetHistory();
            int             asked   = 0;
            bool            isSaved = false;



            history.SetConfirmTurnOff ([&asked] { asked++; return true; });

            isSaved = history.SaveOptions (false, kBudgetMb);

            Assert::AreEqual (1, asked, L"the confirmation is shown");
            Assert::IsTrue   (isSaved, L"the change is made");
            Assert::IsFalse  (history.GetSettings().isRecording, L"history is off");

            isSaved = history.SaveOptions (true, kBudgetMb);

            Assert::AreEqual (1, asked, L"turning it on shows no confirmation");
            Assert::IsTrue   (isSaved && history.GetSettings().isRecording, L"history is on");
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  RewindLoopTests
    //
    //  The rewind key held: each frame steps the machine back a frame's cycles
    //  in place of running one, paced at the video rate; the first frame after
    //  the release pauses the machine where it is; and a rewind that lands on
    //  the oldest point pauses there.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (RewindLoopTests)
    {
    public:

        TEST_METHOD (EachFrameStepsBackAFramesCycles)
        {
            ShellRig       rig (false);
            ShellHistory & history = rig.shell->GetHistory();
            uint64_t       before  = 0;
            uint64_t       after   = 0;



            rig.RunFrames (kFrames);
            before = rig.shell->GetMachine().GetCpu()->GetHistoryCycles();

            history.StartRewind();

            Assert::IsTrue (history.RunRewindFrame(), L"the frame is a rewind frame");

            after = rig.shell->GetMachine().GetCpu()->GetHistoryCycles();

            Assert::IsTrue (history.IsBehindLive(), L"the machine is behind live");
            Assert::IsTrue (after >= before - kFrameCycles && after < before - kFrameCycles + 8, L"one frame's cycles back, to an instruction boundary");
            Assert::IsTrue (rig.shell->GetCpuManager().IsPaceForced(), L"paced at the video rate");
            Assert::IsFalse (rig.shell->GetCpuManager().IsPaused(), L"and running");
        }


        TEST_METHOD (TheFrameAfterTheReleasePausesWhereTheMachineStands)
        {
            ShellRig       rig (false);
            ShellHistory & history = rig.shell->GetHistory();
            uint64_t       landed  = 0;



            rig.RunFrames (kFrames);

            history.StartRewind();
            Assert::IsTrue (history.RunRewindFrame(), L"a first frame back");
            Assert::IsTrue (history.RunRewindFrame(), L"a second");

            landed = rig.shell->GetMachine().GetRunner().GetPosition();
            history.StopRewind();

            Assert::IsTrue   (history.RunRewindFrame(), L"the frame after the release finishes the rewind");
            Assert::AreEqual (landed, rig.shell->GetMachine().GetRunner().GetPosition(), L"without stepping back again");
            Assert::IsTrue   (rig.shell->GetCpuManager().IsPaused(), L"paused");
            Assert::IsFalse  (rig.shell->GetCpuManager().IsPaceForced(), L"paced as the speed sets again");
            Assert::IsFalse  (history.RunRewindFrame(), L"and the next frame runs as usual");
        }


        TEST_METHOD (ARewindStopsPausedAtTheOldestPoint)
        {
            constexpr int  kMostFrames = 1000;

            ShellRig       rig (false);
            ShellHistory & history = rig.shell->GetHistory();
            uint64_t       oldest  = 0;
            int            frames  = 0;



            rig.RunFrames (kFrames);
            oldest = history.GetReverseHost()->GetController().GetKeyframes().GetArena().GetInfo (0).position;

            history.StartRewind();

            while (frames < kMostFrames && history.RunRewindFrame() && !rig.shell->GetCpuManager().IsPaused())
            {
                frames++;
            }

            Assert::IsTrue   (frames < kMostFrames, L"the rewind ends");
            Assert::IsTrue   (rig.shell->GetCpuManager().IsPaused(), L"paused");
            Assert::AreEqual (oldest, rig.shell->GetMachine().GetRunner().GetPosition(), L"at the oldest point");
            Assert::IsFalse  (history.RunRewindFrame(), L"the key held down rewinds no further");
        }


        TEST_METHOD (APausedMachineRunsWhileRewinding)
        {
            ShellRig       rig (false);
            ShellHistory & history = rig.shell->GetHistory();



            rig.RunFrames (kFrames);
            rig.shell->GetCpuManager().SetPaused (true);

            history.StartRewind();

            Assert::IsFalse (rig.shell->GetCpuManager().IsPaused(), L"the machine runs");
            Assert::IsTrue  (history.RunRewindFrame(), L"and steps back");
        }


        TEST_METHOD (NoRewindWithHistoryOff)
        {
            ShellRig       rig (false);
            ShellHistory & history = rig.shell->GetHistory();



            rig.RunFrames (kFrames);
            rig.SetOptions (false);

            history.StartRewind();

            Assert::IsFalse (history.RunRewindFrame(), L"the frame runs as usual");
            Assert::IsFalse (history.IsBehindLive(), L"live");
        }
    };
}
