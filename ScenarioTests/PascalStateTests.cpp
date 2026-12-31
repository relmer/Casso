#include "Pch.h"

#include "Core/StateReader.h"
#include "Debugger/Reverse/ReverseStopTest.h"
#include "EmuTests/ReverseSessionRig.h"
#include "PascalListingGuestRig.h"
#include "Ui/Debugger/DebuggerViewState.h"
#include "Ui/Debugger/PascalSourcePlaces.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStateTests
//
//  The panes of a stopped Pascal program after the machine goes to
//  another state: one that was saved, or one in its history.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PascalStateTests)
{
public:

    //  The Pascal panes' contents as text.
    static std::string GetPanes (PascalListingGuestRig & listed, DebuggerViewState & state)
    {
        DebuggerViewSnapshot  snapshot = state.Build (listed.guest.rig.session);
        std::string           text;



        Assert::IsNotNull (snapshot.pascalView.get());
        Assert::IsFalse   (snapshot.cLocals.empty(), L"Locals has no rows");

        text = std::format ("line {} ipc {:06X} mp {:04X}\n", snapshot.source->line, snapshot.pascalView->registers.ipc, snapshot.pascalView->registers.mp);

        for (const PascalFrameView & frame : snapshot.pascalView->frames)
        {
            text += std::format ("frame {} {} line {} offset {}\n", frame.segmentName, frame.procedureName, frame.line, frame.position.offset);
        }

        for (const PascalStackWord & word : snapshot.pascalView->stack)
        {
            text += std::format ("stack {:04X}\n", word.value);
        }

        for (const CWatchRow & row : snapshot.cLocals)
        {
            text += std::format ("{} = {}\n", row.name, row.value);
        }

        for (const DebuggerViewSnapshot::BreakpointLine & breakpoint : snapshot.breakpoints)
        {
            text += std::format ("breakpoint {} {}\n", breakpoint.id, breakpoint.enabled);
        }

        for (const auto & [file, line, id] : snapshot.source->breakpointLines)
        {
            text += std::format ("breakpoint {} line {}\n", id, line);
        }

        return text;
    }

    static void CheckSavedState (const PascalSystem & system)
    {
        PascalListingGuestRig               listed  (system, "loops");
        std::unique_ptr<DebuggerViewState>  state   = std::make_unique<DebuggerViewState>();
        std::wstring                        label   = system.GetLabel();
        MachineHost                       & machine = listed.guest.rig.machine;
        std::string                         panes;
        std::vector<Byte>                   saved;
        int                                 next    = 0;



        listed.RunTo (listed.FindLine ("RESULT := RESULT * BASE"));
        saved = ReverseSessionRig::Save (machine);

        listed.guest.rig.RunOk (std::format ("BP PASCAL {}:{}", PascalListingGuestRig::kFile, listed.FindLine ("POWER := RESULT")));
        listed.guest.rig.RunOk ("PASCAL STEP LINE");
        Assert::IsTrue (saved == ReverseSessionRig::Save (machine), (label + L": a breakpoint is in the state").c_str());

        panes = GetPanes (listed, *state);
        listed.guest.rig.RunOk ("T");
        next = listed.guest.rig.LastStop().pascalReport->line;

        for (int i = 0; i < 5; i++)
        {
            listed.guest.rig.RunOk ("T");
        }

        Assert::AreNotEqual (panes, GetPanes (listed, *state), label.c_str());

        {
            StateReader  reader (saved);

            AssertSucceeded (machine.GetStateStream().LoadState (reader), label.c_str());
        }

        Assert::AreEqual (panes, GetPanes (listed, *state), label.c_str());

        listed.guest.rig.RunOk ("T");
        Assert::AreEqual (next, listed.guest.rig.LastStop().pascalReport->line, label.c_str());
    }

    TEST_METHOD (ASavedStateHasTheSamePascalPanes)         { CheckSavedState (s_kPascalSystems[4]); }
    TEST_METHOD (ASavedStateHasTheSamePascalPanesOn128K)   { CheckSavedState (s_kPascalSystems[5]); }
    TEST_METHOD (ASavedStateHasTheSamePascalPanesOnApple3) { CheckSavedState (s_kPascalSystems[8]); }

    //  Each step back has the panes the step forward from there had.
    TEST_METHOD (EachPointInHistoryHasItsPascalPanes)
    {
        static constexpr uint64_t           kFramesPerKey = 60;
        static constexpr int                kSteps        = 8;
        PascalListingGuestRig               listed        (s_kPascalSystems[4], "loops");
        ReverseController                   controller    (listed.guest.rig.machine);
        ReverseStopTest                     stopTest      (listed.guest.rig.session);
        std::unique_ptr<DebuggerViewState>  state         = std::make_unique<DebuggerViewState>();
        std::vector<std::string>            panes;



        listed.guest.rig.session.SetReverseRequester ([&] (ReverseCommand, uint64_t)
        {
            ReverseResult  result;

            AssertSucceeded (controller.GetSeeker().ReverseContinue (stopTest, result), L"ReverseContinue");
            return true;
        });

        listed.RunTo (listed.FindLine ("RESULT := 1"));
        listed.guest.rig.RunOk ("PASCAL STEP LINE");
        AssertSucceeded (controller.Start (ReverseSessionRig::MakeSettings (kFramesPerKey)), L"Start");

        for (int i = 0; i < kSteps; i++)
        {
            listed.guest.rig.RunOk ("T");
            panes.push_back (GetPanes (listed, *state));
        }

        for (int i = kSteps - 1; i > 0; i--)
        {
            listed.guest.rig.RunOk ("T-");
            Assert::AreEqual (panes[(size_t) i - 1], GetPanes (listed, *state), std::format (L"back to stop {}", i - 1).c_str());
        }
    }

    //  A bookmark at a line's p-code is at that line, in memory that a bank
    //  switch can hide.
    static void CheckBookmark (const PascalSystem & system)
    {
        PascalListingGuestRig                  listed   (system, "loops");
        std::unique_ptr<DebuggerViewState>     state    = std::make_unique<DebuggerViewState>();
        std::wstring                           label    = system.GetLabel();
        int                                    line     = listed.FindLine ("RESULT := RESULT * BASE");
        DebuggerViewSnapshot                   snapshot;
        std::optional<DebugAddress>            address;
        std::vector<PascalSourcePlaces::Line>  lines;



        listed.RunTo (listed.FindLine ("RESULT := 1"));
        snapshot = state->Build (listed.guest.rig.session);
        address  = PascalSourcePlaces::FindAddress (snapshot, snapshot.source->files.front().id, line);

        Assert::IsTrue   (address.has_value(), label.c_str());
        Assert::AreEqual (system.IsApple3(), !address->IsCurrentView(), label.c_str());

        listed.guest.rig.RunOk (address->GetWord().empty() ? std::format ("BMA {:04X}", address->GetAddress())
                                                           : std::format ("BMA {}:{:04X}", address->GetWord(), address->GetAddress()));
        snapshot = state->Build (listed.guest.rig.session);
        Assert::AreEqual ((size_t) 1, snapshot.bookmarks.size(), label.c_str());

        lines = PascalSourcePlaces::FindLinesAt (snapshot, DebugAddress::MakeInSpace (snapshot.bookmarks.front().space, snapshot.bookmarks.front().address));
        Assert::IsFalse  (lines.empty(), label.c_str());
        Assert::AreEqual (line, lines.front().line, label.c_str());
    }

    TEST_METHOD (ABookmarkIsAtItsPascalLine)         { CheckBookmark (s_kPascalSystems[4]); }
    TEST_METHOD (ABookmarkIsAtItsPascalLineOnApple3) { CheckBookmark (s_kPascalSystems[8]); }
};
