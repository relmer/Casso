#include "Pch.h"
#include "PascalGuestRig.h"
#include "Debugger/Reverse/ReverseStopTest.h"
#include "EmuTests/ReverseSessionRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLineDebuggingTests
//
//  The loops program debugged by the lines of its listing on Apple Pascal's
//  interpreters. Its lines are the same in every version.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PascalLineDebuggingTests)
{
public:

    static constexpr const char  * kListing = "loops.listing.txt";

    static PascalStopReport GetReport (PascalGuestRig & guest, const std::wstring & label)
    {
        Assert::IsTrue (guest.rig.LastStop().pascalReport.has_value(), label.c_str());
        return *guest.rig.LastStop().pascalReport;
    }

    //  Boots the program with its listing loaded and stops it at its first
    //  line, with the steps set to go by line.
    static void Start (PascalGuestRig & guest, const PascalSystem & system)
    {
        std::vector<Byte>  bytes = PascalGuestRig::ReadFixture (system, "loops", ".listing.txt");



        AssertSucceeded (guest.rig.files.WriteAllText (guest.rig.session.GetHostFiles().ResolvePath (kListing), std::string (bytes.begin(), bytes.end())), L"the listing is not written");
        guest.rig.RunOk (std::string ("PASCAL LISTING ") + kListing);
        guest.rig.RunOk ("PASCAL STEP LINE");
        guest.rig.RunOk (std::string ("BP PASCAL ") + kListing + ":58");
        guest.rig.RunOk ("G");
        guest.rig.RunOk ("BPC *");

        Assert::AreEqual (59, GetReport (guest, system.GetLabel()).line, system.GetLabel().c_str());
    }

    static int Step (PascalGuestRig & guest, const char * command, const std::wstring & label)
    {
        guest.rig.RunOk (command);
        Assert::IsTrue (guest.rig.LastStop().reason == StopReason::PascalStep, label.c_str());
        return GetReport (guest, label).line;
    }

    //  The order the program runs its lines in, from its source.
    static std::vector<int> GetMainLines()
    {
        static constexpr int  kLimit = 10;
        std::vector<int>      lines  = { 59, 60, 61, 62 };



        for (int i = 8; i >= -1; i--)
        {
            lines.insert (lines.end(), { 63, 62 });
        }

        lines.push_back (64);

        for (int i = 1, isDone = 0; !isDone; i++)
        {
            lines.insert (lines.end(), { 66, 67, 68 });
            isDone = i >= kLimit || (1 << i) > 500;
        }

        lines.push_back (69);

        for (int i = 1; i <= 6; i++)
        {
            lines.push_back (70);

            for (int j = 1; j <= kLimit && i * j != 42; j++)
            {
                lines.insert (lines.end(), { 71, 70 });
            }

            lines.push_back (i == 6 ? 71 : 69);
        }

        lines.insert (lines.end(), { 73, 74, 75, 76 });
        return lines;
    }

    static void CheckLines (const PascalSystem & system)
    {
        PascalGuestRig    guest (system, "loops");
        std::vector<int>  expected = GetMainLines();
        std::wstring      label    = system.GetLabel();



        Start (guest, system);

        for (size_t i = 1; i < expected.size(); i++)
        {
            int  line = Step (guest, "P", label);

            Assert::AreEqual (expected[i], line, std::format (L"{}: step {}", label, i).c_str());
        }

        guest.rig.RunOk ("BPC *");
        guest.RunUntilScreenHas ("LOOPS DONE");
    }

    TEST_METHOD (EveryLineInOrderOnPascal10)     { CheckLines (s_kPascalSystems[0]); }
    TEST_METHOD (EveryLineInOrderOnPascal11)     { CheckLines (s_kPascalSystems[1]); }
    TEST_METHOD (EveryLineInOrderOnPascal12)     { CheckLines (s_kPascalSystems[2]); }
    TEST_METHOD (EveryLineInOrderOnPascal12128K) { CheckLines (s_kPascalSystems[3]); }
    TEST_METHOD (EveryLineInOrderOnPascal13)     { CheckLines (s_kPascalSystems[4]); }
    TEST_METHOD (EveryLineInOrderOnPascal13128K) { CheckLines (s_kPascalSystems[5]); }
    TEST_METHOD (EveryLineInOrderOnApple3Pascal10) { CheckLines (s_kPascalSystems[6]); }
    TEST_METHOD (EveryLineInOrderOnApple3Pascal11) { CheckLines (s_kPascalSystems[7]); }
    TEST_METHOD (EveryLineInOrderOnApple3Pascal12) { CheckLines (s_kPascalSystems[8]); }

    static void CheckCalls (const PascalSystem & system)
    {
        PascalGuestRig    guest (system, "loops");
        std::wstring      label = system.GetLabel();
        PascalStopReport  report;



        Start (guest, system);

        //  Into a procedure, through its loop, and back to its caller.
        Assert::AreEqual (60, Step (guest, "T", label), label.c_str());
        Assert::AreEqual (13, Step (guest, "T", label), label.c_str());
        report = GetReport (guest, label);
        Assert::AreEqual (std::string ("SHORTRUN"), report.procedureName, label.c_str());
        Assert::AreEqual (std::string (kListing),   report.file,          label.c_str());
        Assert::AreEqual (14, Step (guest, "T", label), label.c_str());
        Assert::AreEqual (15, Step (guest, "T", label), label.c_str());
        Assert::AreEqual (14, Step (guest, "T", label), label.c_str());
        Assert::AreEqual (61, Step (guest, "RTS", label), label.c_str());

        //  A breakpoint on a comment or a declaration is on the next line with
        //  code, and the caller is at the line of its call.
        guest.rig.RunOk (std::string ("BP PASCAL ") + kListing + ":29");
        guest.rig.RunOk ("G");
        report = GetReport (guest, label);
        Assert::IsTrue   (guest.rig.LastStop().reason == StopReason::Breakpoint, label.c_str());
        Assert::AreEqual (30, report.line, label.c_str());
        Assert::AreEqual (std::string ("CLASSIFY"), report.procedureName, label.c_str());
        {
            std::shared_ptr<const PascalView>  view = guest.rig.session.GetPascalView();

            Assert::IsTrue   (view->frames.size() >= 2, label.c_str());
            Assert::AreEqual (63, view->frames[1].line, label.c_str());
        }

        //  VALUE is 8, which is no arm of the CASE.
        guest.rig.RunOk ("BPC *");
        Assert::AreEqual (31, Step (guest, "P", label), label.c_str());
        Assert::AreEqual (39, Step (guest, "P", label), label.c_str());
        Assert::AreEqual (40, Step (guest, "P", label), label.c_str());
        Assert::AreEqual (43, Step (guest, "P", label), label.c_str());
        Assert::AreEqual (62, Step (guest, "P", label), label.c_str());

        //  The last call's VALUE is -1, so its first line has an
        //  EXIT, which goes on at the procedure's END.
        guest.rig.RunOk (std::string ("BP PASCAL ") + kListing + ":64");
        guest.rig.RunOk (std::string ("BP PASCAL ") + kListing + ":30");

        while (GetReport (guest, label).line != 64)
        {
            Assert::AreNotEqual (0, GetReport (guest, label).line, label.c_str());
            guest.rig.RunOk ("G");

            if (GetReport (guest, label).line == 30 && guest.PeekMain (GetFrame (guest).frame.mp + kFirstWord) == (Word) -1)
            {
                Assert::AreEqual (43, Step (guest, "P", label), label.c_str());
                Assert::AreEqual (62, Step (guest, "P", label), label.c_str());
            }
        }
    }

    static PascalFrameView GetFrame (PascalGuestRig & guest)
    {
        std::shared_ptr<const PascalView>  view = guest.rig.session.GetPascalView();



        Assert::IsTrue (view != nullptr && !view->frames.empty());
        return view->frames.front();
    }

    static constexpr Word  kFirstWord = 12;     // from MP to a frame's first parameter

    TEST_METHOD (CallsByLineOnPascal10)     { CheckCalls (s_kPascalSystems[0]); }
    TEST_METHOD (CallsByLineOnPascal11)     { CheckCalls (s_kPascalSystems[1]); }
    TEST_METHOD (CallsByLineOnPascal12)     { CheckCalls (s_kPascalSystems[2]); }
    TEST_METHOD (CallsByLineOnPascal12128K) { CheckCalls (s_kPascalSystems[3]); }
    TEST_METHOD (CallsByLineOnPascal13)     { CheckCalls (s_kPascalSystems[4]); }
    TEST_METHOD (CallsByLineOnPascal13128K) { CheckCalls (s_kPascalSystems[5]); }
    TEST_METHOD (CallsByLineOnApple3Pascal10) { CheckCalls (s_kPascalSystems[6]); }
    TEST_METHOD (CallsByLineOnApple3Pascal11) { CheckCalls (s_kPascalSystems[7]); }
    TEST_METHOD (CallsByLineOnApple3Pascal12) { CheckCalls (s_kPascalSystems[8]); }

    //  The steps back go through the lines a run forward stopped at, latest
    //  first, and by p-code through the instructions.
    TEST_METHOD (StepsBackGoThroughTheSameLines)
    {
        static constexpr uint64_t  kFramesPerKey = 60;
        PascalGuestRig             guest         (s_kPascalSystems[4], "loops");
        ReverseController          controller    (guest.rig.machine);
        ReverseStopTest            stopTest      (guest.rig.session);
        std::wstring               label         = s_kPascalSystems[4].GetLabel();
        std::vector<int>           lines;
        std::vector<int>           offsets;



        guest.rig.session.SetReverseRequester ([&] (ReverseCommand command, uint64_t)
        {
            ReverseResult  result;

            Assert::IsTrue  (command == ReverseCommand::ReverseContinue, std::format (L"command {}", (int) command).c_str());
            AssertSucceeded (controller.GetSeeker().ReverseContinue (stopTest, result), L"ReverseContinue");
            Assert::IsTrue  (result.outcome == ReverseOutcome::Moved, std::format (L"outcome {} from line {}", (int) result.outcome, GetFrame (guest).line).c_str());
            return true;
        });

        Start (guest, s_kPascalSystems[4]);
        AssertSucceeded (controller.Start (ReverseSessionRig::MakeSettings (kFramesPerKey)), L"Start");
        //  History has positions before the first stop to go back to.
        for (int i = 0; i < 10; i++)
        {
            lines.push_back (Step (guest, "T", label));
        }

        for (size_t i = lines.size() - 1; i > 0; i--)
        {
            guest.rig.RunOk ("T-");
            Assert::AreEqual (lines[i - 1], GetFrame (guest).line, std::format (L"back to stop {}", i - 1).c_str());
        }

        //  Forward again by p-code, and back.
        guest.rig.RunOk ("PASCAL STEP PCODE");

        for (int i = 0; i < 20; i++)
        {
            offsets.push_back (GetFrame (guest).position.offset);
            guest.rig.RunOk ("T");
        }

        for (size_t i = offsets.size(); i > 0; i--)
        {
            guest.rig.RunOk ("T-");
            Assert::AreEqual (offsets[i - 1], GetFrame (guest).position.offset, std::format (L"back to instruction {}", i - 1).c_str());
        }

        Assert::AreEqual (lines.front(), GetFrame (guest).line);
    }

    //  The listing of another version of the program is not used.
    TEST_METHOD (AListingOfAnotherVersionIsNotUsed)
    {
        PascalGuestRig     guest (s_kPascalSystems[4], "loops2");
        std::vector<Byte>  bytes = PascalGuestRig::ReadFixture (s_kPascalSystems[4], "loops", ".listing.txt");



        AssertSucceeded (guest.rig.files.WriteAllText (guest.rig.session.GetHostFiles().ResolvePath (kListing), std::string (bytes.begin(), bytes.end())), L"the listing is not written");
        guest.rig.RunOk (std::string ("PASCAL LISTING ") + kListing);

        Assert::AreEqual (std::string ("This listing is from a different version of SYSTEM.STARTUP. Casso is showing decompiled Pascal."), guest.rig.session.GetPascalNotice());
        Assert::IsTrue   (guest.rig.session.GetPascalSources()->empty());
    }

    //  The host time of a step over a line that calls a short procedure, which
    //  is logged, since a shared host varies too much for a bound.
    TEST_METHOD (LogsTheTimeOfAStepOver)
    {
        using Clock = std::chrono::steady_clock;

        PascalGuestRig     guest (s_kPascalSystems[4], "loops");
        std::wstring       label = s_kPascalSystems[4].GetLabel();
        Clock::time_point  start;



        Start (guest, s_kPascalSystems[4]);
        Assert::AreEqual (60, Step (guest, "P", label));

        start = Clock::now();
        Assert::AreEqual (61, Step (guest, "P", label));
        Logger::WriteMessage (std::format ("a step over SHORTRUN: {:.1f} ms\n", std::chrono::duration<double, std::milli> (Clock::now() - start).count()).c_str());
    }
};
