#include "Pch.h"

#include "Debugger/AppleWinText.h"
#include "Debugger/Pascal/PascalReplyText.h"
#include "PascalListingGuestRig.h"
#include "Ui/Debugger/PascalSampleCode.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebuggingTests
//
//  Apple Pascal's interpreters running the fixture programs. Apple's disks
//  are fetched by scripts/FetchStockDisks.ps1, and a test whose disk is absent
//  fails.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PascalDebuggingTests)
{
public:

    static void CheckProgramIsFound (const PascalSystem & system)
    {
        PascalGuestRig                    guest (system, "loops");
        PascalCodeImage                   image = PascalGuestRig::ReadCode (system, "loops");
        PascalCodeFiles                   files;
        std::vector<DebugMountedDisk>     disks;
        std::vector<PascalLoadedSegment>  segments;
        int                               known = 0;
        int                               os    = 0;



        guest.RunToProgram (image);

        Assert::IsTrue (guest.machine.GetInterpreter().version == system.version, system.GetLabel().c_str());
        Assert::AreEqual (system.disk128K != nullptr, guest.machine.GetInterpreter().is128K);

        PascalSegmentTable::Read (guest.machine, segments);
        guest.rig.target.ReadMountedDisks (disks);
        files.SetDisks (disks);

        for (const PascalLoadedSegment & segment : segments)
        {
            const PascalCodeImage * file = files.FindSegment (segment.code.number, segment.code.hash);

            Logger::WriteMessage (std::format ("{} segment {} at {:04X} from {}\n", system.GetText(), segment.code.number, segment.last,
                                               (file != nullptr) ? file->GetId().file : "?").c_str());
            known += (file != nullptr && file->GetId().file == "SYSTEM.STARTUP") ? 1 : 0;
            os    += (file != nullptr && file->GetId().file == "SYSTEM.PASCAL")  ? 1 : 0;
        }

        Assert::AreEqual (1, known, L"the program's segment is matched to its file");
        Assert::IsTrue   (os > 0, L"the operating system's segments are matched to its file");
    }

    TEST_METHOD (TheRunningProgramIsFoundOnPascal10)     { CheckProgramIsFound (s_kPascalSystems[0]); }
    TEST_METHOD (TheRunningProgramIsFoundOnPascal11)     { CheckProgramIsFound (s_kPascalSystems[1]); }
    TEST_METHOD (TheRunningProgramIsFoundOnPascal12)     { CheckProgramIsFound (s_kPascalSystems[2]); }
    TEST_METHOD (TheRunningProgramIsFoundOnPascal12128K) { CheckProgramIsFound (s_kPascalSystems[3]); }
    TEST_METHOD (TheRunningProgramIsFoundOnPascal13)     { CheckProgramIsFound (s_kPascalSystems[4]); }
    TEST_METHOD (TheRunningProgramIsFoundOnPascal13128K) { CheckProgramIsFound (s_kPascalSystems[5]); }
    TEST_METHOD (TheRunningProgramIsFoundOnApple3Pascal10) { CheckProgramIsFound (s_kPascalSystems[6]); }
    TEST_METHOD (TheRunningProgramIsFoundOnApple3Pascal11) { CheckProgramIsFound (s_kPascalSystems[7]); }
    TEST_METHOD (TheRunningProgramIsFoundOnApple3Pascal12) { CheckProgramIsFound (s_kPascalSystems[8]); }




    //  The frame the program is stopped in.
    static PascalFrameView GetFrame (PascalGuestRig & guest)
    {
        std::shared_ptr<const PascalView>  view = guest.rig.session.GetPascalView();



        Assert::IsTrue (view != nullptr && !view->frames.empty(), L"no procedure is active");
        return view->frames.front();
    }

    static const PCodeLine & FindLine (const std::vector<PCodeLine> & lines, int offset, const wchar_t * what)
    {
        auto  found = std::ranges::find_if (lines, [offset] (const PCodeLine & line) { return !line.isCase && (int) line.offset == offset; });



        Assert::IsTrue (found != lines.end(), std::format (L"{}: no instruction at {}", what, offset).c_str());
        return *found;
    }

    //  The registers of the p-machine against its zero page, and each frame's
    //  link against the mark stack.
    static void CheckAgainstMemory (PascalGuestRig & guest, const wchar_t * what)
    {
        static constexpr std::pair<PascalRegister, Word>  kZeroPage[] = { { PascalRegister::Base, 0x50 }, { PascalRegister::Mp,  0x52 },
                                                                          { PascalRegister::Jtab, 0x54 }, { PascalRegister::Seg, 0x56 },
                                                                          { PascalRegister::Ipc,  0x58 }, { PascalRegister::Np,  0x5A } };
        static constexpr Word                             kDynamicLink = 2;
        std::shared_ptr<const PascalView>                 view         = guest.rig.session.GetPascalView();



        for (const auto & [id, address] : kZeroPage)
        {
            Assert::AreEqual ((int) guest.PeekMain (address), (int) view->registers.Get (id), what);
        }

        for (size_t i = 0; i + 1 < view->frames.size(); i++)
        {
            Assert::AreEqual ((int) guest.PeekMain ((Word) (view->frames[i].frame.mp + kDynamicLink)), (int) view->frames[i + 1].frame.mp, what);
        }
    }

    static void CheckPCodeDebugging (const PascalSystem & system)
    {
        static constexpr int    kLongRun  = 3;
        static constexpr int    kClassify = 4;
        static constexpr int    kSteps    = 60;
        static constexpr int    kMostRuns = 400;
        PascalGuestRig          guest (system, "loops");
        PascalCodeImage         image     = PascalGuestRig::ReadCode (system, "loops");
        std::wstring            label     = system.GetLabel();
        std::vector<PCodeLine>  code;
        std::vector<PCodeLine>  caller;
        PascalData              shown;
        PascalFrameView         frame;
        bool                    isAtCall  = false;



        image.FindSegment (1)->GetCode (kLongRun, code);
        image.FindSegment (1)->GetCode (1,        caller);
        Assert::IsTrue (!code.empty() && !caller.empty());

        guest.RunToProgram (image);

        //  A breakpoint on the first instruction of a procedure.
        guest.rig.RunOk ("BP PASCAL 1.3");
        guest.rig.RunOk ("G");
        Assert::IsTrue (guest.rig.LastStop().reason == StopReason::Breakpoint, label.c_str());
        frame = GetFrame (guest);
        Assert::AreEqual (1,        frame.position.segment,   label.c_str());
        Assert::AreEqual (kLongRun, frame.position.procedure, label.c_str());
        Assert::AreEqual (0,        frame.position.offset,    label.c_str());
        CheckAgainstMemory (guest, label.c_str());

        //  The listing of the procedure against the code file. It ends at the return,
        //  before the jump table.
        Assert::IsTrue (PCodeDisassembler::IsReturn (code.back()), label.c_str());
        shown = std::get<PascalData> (guest.rig.RunOk ("PASCAL PCODE").data);
        Assert::AreEqual (code.size(), shown.code.size(), label.c_str());

        for (size_t i = 0; i < code.size(); i++)
        {
            Assert::AreEqual (code[i].offset,   shown.code[i].offset,   label.c_str());
            Assert::AreEqual (code[i].mnemonic, shown.code[i].mnemonic, label.c_str());
            Assert::IsTrue   (code[i].bytes ==  shown.code[i].bytes,    label.c_str());
        }

        //  Each step ends at the next instruction or at the target of a jump,
        //  so no instruction is passed over by a handler that fetches the next
        //  one itself.
        guest.rig.RunOk ("PASCAL STEP PCODE");

        for (int i = 0; i < kSteps; i++)
        {
            const PCodeLine  & before = FindLine (code, frame.position.offset, label.c_str());
            int                next   = (int) (before.offset + before.bytes.size());



            guest.rig.RunOk ("T");
            Assert::IsTrue   (guest.rig.LastStop().reason == StopReason::PascalStep, label.c_str());
            frame = GetFrame (guest);
            Assert::AreEqual (kLongRun, frame.position.procedure, label.c_str());
            Assert::IsTrue   (frame.position.offset == next || (before.target.has_value() && frame.position.offset == (int) *before.target),
                              std::format (L"{}: from {} to {}", label, before.offset, frame.position.offset).c_str());
        }

        CheckAgainstMemory (guest, label.c_str());

        //  Out, in the program after the call.
        guest.rig.RunOk ("RTS");
        frame = GetFrame (guest);
        Assert::AreEqual (1, frame.position.procedure, label.c_str());
        (void) FindLine (caller, frame.position.offset, label.c_str());

        //  Over a call, then into the next one.
        for (int i = 0; i < kMostRuns && !isAtCall; i++)
        {
            isAtCall = FindLine (caller, frame.position.offset, label.c_str()).mnemonic == "CLP";

            if (!isAtCall)
            {
                guest.rig.RunOk ("P");
                frame = GetFrame (guest);
                Assert::AreEqual (1, frame.position.procedure, label.c_str());
            }
        }

        Assert::IsTrue (isAtCall, L"CLASSIFY is called");
        {
            const PCodeLine  & call = FindLine (caller, frame.position.offset, label.c_str());



            guest.rig.RunOk ("P");
            frame = GetFrame (guest);
            Assert::AreEqual (1, frame.position.procedure, label.c_str());
            Assert::AreEqual ((int) (call.offset + call.bytes.size()), frame.position.offset, label.c_str());
        }

        guest.rig.RunOk ("BP PASCAL 1.4");
        guest.rig.RunOk ("G");
        frame = GetFrame (guest);
        Assert::AreEqual (kClassify, frame.position.procedure, label.c_str());
        Assert::AreEqual (0,         frame.position.offset,    label.c_str());

        //  The program is under the procedure on the call stack.
        {
            std::shared_ptr<const PascalView>  view = guest.rig.session.GetPascalView();



            Assert::IsTrue   (view->frames.size() >= 2);
            Assert::AreEqual (1, view->frames[1].position.segment,   label.c_str());
            Assert::AreEqual (1, view->frames[1].position.procedure, label.c_str());
            Assert::AreEqual (std::string ("CLP"), FindLine (caller, view->frames[1].position.offset, label.c_str()).mnemonic, label.c_str());
            CheckAgainstMemory (guest, label.c_str());
        }

        //  The program ends as it does with no debugger.
        guest.rig.RunOk ("BPC *");
        guest.RunUntilScreenHas ("LOOPS DONE");
    }





    TEST_METHOD (PCodeDebuggingOnPascal10)     { CheckPCodeDebugging (s_kPascalSystems[0]); }
    TEST_METHOD (PCodeDebuggingOnPascal11)     { CheckPCodeDebugging (s_kPascalSystems[1]); }
    TEST_METHOD (PCodeDebuggingOnPascal12)     { CheckPCodeDebugging (s_kPascalSystems[2]); }
    TEST_METHOD (PCodeDebuggingOnPascal12128K) { CheckPCodeDebugging (s_kPascalSystems[3]); }
    TEST_METHOD (PCodeDebuggingOnPascal13)     { CheckPCodeDebugging (s_kPascalSystems[4]); }
    TEST_METHOD (PCodeDebuggingOnPascal13128K) { CheckPCodeDebugging (s_kPascalSystems[5]); }
    TEST_METHOD (PCodeDebuggingOnApple3Pascal10) { CheckPCodeDebugging (s_kPascalSystems[6]); }
    TEST_METHOD (PCodeDebuggingOnApple3Pascal11) { CheckPCodeDebugging (s_kPascalSystems[7]); }
    TEST_METHOD (PCodeDebuggingOnApple3Pascal12) { CheckPCodeDebugging (s_kPascalSystems[8]); }





    //  Apple's filer is stopped in the middle of a command, stepped, and
    //  let go. It goes on to finish that command and accept another.
    TEST_METHOD (AppleFilerRunsOnAfterItIsStepped)
    {
        static constexpr int  kSteps = 200;
        PascalGuestRig        guest (s_kPascalSystems[4]);



        guest.RunUntilScreenHas ("Command:");
        guest.PressKey ('F');
        guest.RunUntilScreenHas ("Filer:");
        guest.PressKey ('V');
        guest.rig.RunOk ("PASCAL STEP PCODE");

        for (int i = 0; i < kSteps; i++)
        {
            guest.rig.RunOk ("T");
            Assert::IsTrue (guest.rig.LastStop().reason == StopReason::PascalStep);
            (void) GetFrame (guest);
        }

        guest.RunUntilScreenHas ("APPLE");
        guest.RunUntilScreenHas ("Filer:");
        guest.PressKey ('Q');
        guest.RunUntilScreenHas ("Command:");
    }

    static void CheckError (const PascalSystem & system, char key, const std::string & message, const char * line, int number, bool hasListing)
    {
        std::unique_ptr<PascalListingGuestRig>  listed   = hasListing ? std::make_unique<PascalListingGuestRig> (system, "errors") : nullptr;
        std::unique_ptr<PascalGuestRig>         bare     = hasListing ? nullptr : std::make_unique<PascalGuestRig> (system, "errors");
        PascalGuestRig                        & guest    = hasListing ? listed->guest : *bare;
        std::wstring                            label    = system.GetLabel() + (hasListing ? L" " : L" decompiled ") + (wchar_t) key;
        std::string                             text;
        std::shared_ptr<const PascalSource>     source;
        PascalStopReport                        report;



        guest.RunUntilScreenHas ("Q(UIT");
        guest.PressKey (key);
        guest.rig.RunOk ("BP PASCAL ERROR");
        guest.rig.RunOk ("G");
        report = guest.rig.LastStop().pascalReport.value_or (PascalStopReport());
        text   = PascalReplyText::DescribeStop (guest.rig.LastStop());

        Assert::AreEqual (number, report.errorNumber.value_or (-1), label.c_str());
        Assert::IsTrue   (text.contains (message), (label + L" " + TextEncoding::NarrowToWide (text)).c_str());
        Assert::IsTrue   (report.line > 0, label.c_str());

        source = PascalSources::FindFile (*guest.rig.session.GetPascalSources(), report.file);
        Assert::IsTrue   (source != nullptr, label.c_str());

        std::istringstream  rows (source->text);

        for (int i = 0; i < report.line; i++)
        {
            std::getline (rows, text);
        }

        Assert::IsTrue (text.contains (line), (label + L" " + TextEncoding::NarrowToWide (text)).c_str());
        Assert::AreEqual (report.line, guest.rig.session.GetPascalView()->frames.front().line, label.c_str());

        //  The system's message appears after the stop, and with no breakpoint.
        guest.rig.RunOk ("BPC *");
        guest.rig.machine.GetRunner().RunCycles (PascalGuestRig::kSliceCycles);
        guest.RunUntil ([&] { return AppleWinText::ToUpper (guest.GetScreen()).contains ("S# "); }, label.c_str());
    }


    TEST_METHOD (An_execution_error_stops_on_its_line)
    {
        for (const PascalSystem & system : s_kPascalSystems)
        {
            for (bool hasListing : { true, false })
            {
                CheckError (system, 'D', "execution error 6: Divide by zero at ",     "100 DIV ",     6,  hasListing);
                CheckError (system, 'R', "execution error 1: Value range error at ",  "] := 1",       1,  hasListing);
                CheckError (system, 'I', "execution error 10: I/O error at ",         "NOSUCH.TEXT",  10, hasListing);
            }
        }
    }


    //  At the end of the types program.
    TEST_METHOD (Expressions_have_the_values_and_types_of_the_program)
    {
        static const std::vector<std::array<const char *, 3>>  kExpressions =
        {
            { "WHOLE + 1",                         "154",             "INTEGER" },
            { "WHOLE * 1000",                      "21928",           "INTEGER" },
            { "WHOLE DIV 10 + WHOLE MOD 10",       "18",              "INTEGER" },
            { "HUGE - 13",                         "123456789000",    "INTEGER[12]" },
            { "RATIO * 2",                         "3.00000",         "REAL" },
            { "SHAPE.WIDTH * SHAPE.HEIGHT",        "1200",            "INTEGER" },
            { "TABLE[1, 3] + SCORES[2]",           "33",              "INTEGER" },
            { "SCORES[SCORES[5] DIV 5]",           "20",              "INTEGER" },
            { "HEAD^.NEXT^.VALUE + 1",             "10",              "INTEGER" },
            { "(WHOLE > 100) AND NOT READY",       "TRUE",            "BOOLEAN" },
            { "TITLE = 'CASSO II'",                "TRUE",            "BOOLEAN" },
            { "WORD8 = 'PASCAL !'",                "TRUE",            "BOOLEAN" },
            { "LETTER IN ['A'..'Z']",              "TRUE",            "BOOLEAN" },
            { "LETTER IN DIGITS",                  "FALSE",           "BOOLEAN" },
            { "PALETTE - [WHITE]",                 "[RED, BLUE]",     "SET OF COLOR" },
            { "SUCC (HUE)",                        "WHITE",           "COLOR" },
            { "ORD (LETTER)",                      "81",              "INTEGER" },
            { "LENGTH (TITLE)",                    "8",               "INTEGER" },
            { "HEAD <> NIL",                       "TRUE",            "BOOLEAN" },
        };



        for (const PascalSystem & system : s_kPascalSystems)
        {
            PascalListingGuestRig  rig (system, "types");



            rig.RunTo (rig.FindLine ("WRITELN ('TYPES DONE')"));

            for (const auto & [text, value, type] : kExpressions)
            {
                CWatchRow     row   = PascalSessionWatches::Evaluate (rig.guest.rig.session, text, 0).front();
                std::wstring  label = system.GetLabel() + L" " + TextEncoding::NarrowToWide (text);



                Assert::AreEqual (std::string (value), row.value,    label.c_str());
                Assert::AreEqual (std::string (type),  row.typeName, label.c_str());
            }

            for (const auto & [text, error] : { std::pair { "SCORES[6]", "The index 6 is outside 1..5." }, { "HEAD^.NEXT^.NEXT^.NEXT^.NEXT^.VALUE", "The pointer is NIL." } })
            {
                CWatchRow  row = PascalSessionWatches::Evaluate (rig.guest.rig.session, text, 0).front();



                Assert::IsTrue (row.isError, system.GetLabel().c_str());
                Assert::IsTrue (row.value.contains (error), (system.GetLabel() + L" " + TextEncoding::NarrowToWide (row.value)).c_str());
            }
        }
    }


    TEST_METHOD (Conditions_and_changes_stop_the_program)
    {
        for (const PascalSystem & system : s_kPascalSystems)
        {
            PascalListingGuestRig  rig    (system, "types");
            std::wstring           label  = system.GetLabel();
            int                    line   = rig.FindLine ("ITEM^.VALUE := I * I");
            std::string            text;



            rig.guest.rig.RunOk (std::format ("BP PASCAL {}:{} IF (I = 3) AND (HEAD^.VALUE = 4)", rig.kFile, line));
            rig.guest.rig.RunOk ("G");
            Assert::AreEqual (std::string ("3"), rig.GetValue ("I"), label.c_str());
            Assert::AreEqual (line, rig.guest.rig.session.GetPascalView()->frames.front().line, label.c_str());
            rig.guest.rig.RunOk ("BPC *");

            //  A condition with no value stops the program once.
            rig.guest.rig.RunOk (std::format ("BP PASCAL {}:{} IF SCORES[I + 2] = 0", rig.kFile, line));
            rig.guest.rig.RunOk ("G");
            text = rig.guest.rig.LastStop().conditionError;
            Assert::IsTrue   (text.contains ("The index 6 is outside 1..5."), (label + TextEncoding::NarrowToWide (text)).c_str());
            Assert::AreEqual (std::string ("4"), rig.GetValue ("I"), label.c_str());
            rig.guest.rig.RunOk ("BPC *");
        }
    }


    TEST_METHOD (A_change_of_a_variable_stops_after_its_line)
    {
        static const std::vector<std::tuple<const char *, const char *, const char *>>  kChanges =
        {
            { "WHOLE := LOW",                      "",                                   "-5"  },
            { "WHOLE := WHOLE + FACT (5)",         "WHOLE changed from -5 to 115",       "115" },
            { "WHOLE := WHOLE + LOCAL",            "WHOLE changed from 115 to 120",      "120" },
        };



        for (const PascalSystem & system : s_kPascalSystems)
        {
            PascalListingGuestRig  rig (system, "types");
            std::wstring           label = system.GetLabel();



            rig.RunTo (rig.FindLine ("HUGE := 123456789012"));
            rig.guest.rig.RunOk ("BP PASCAL CHANGE WHOLE");
            Assert::IsFalse (kChanges.empty());

            for (const auto & [line, report, value] : kChanges)
            {
                std::string  text;



                if (*report != '\0')
                {
                    rig.guest.rig.RunOk ("G");
                    text = PascalReplyText::DescribeStop (rig.guest.rig.LastStop());
                }

                Assert::IsTrue   (text.contains (report), (label + L" " + TextEncoding::NarrowToWide (text)).c_str());
                Assert::AreEqual (std::string (value), rig.GetValue ("WHOLE"), label.c_str());
                Assert::AreEqual (rig.FindLine (line) + 1, rig.guest.rig.session.GetPascalView()->frames.front().line, (label + TextEncoding::NarrowToWide (line)).c_str());
            }
        }
    }






    //  The host time per emulated cycle of a running Pascal program: with no
    //  debug hook, with the session's hook and nothing set, and with a Pascal
    //  breakpoint whose condition is never true; and the time to read the panes'
    //  view at a stop. A shared host varies too much for a bound, so the test
    //  checks only that each ran. The fastest of several runs is logged.
    static std::string ReadListing (const PascalSystem & system, const char * program)
    {
        std::vector<Byte>  bytes = PascalGuestRig::ReadFixture (system, program, ".listing.txt");



        return std::string (bytes.begin(), bytes.end());
    }

    //  The number of the line that is only in loops2, or 0.
    static int FindChangedLine (const std::string & before, const std::string & after)
    {
        std::istringstream  first (before);
        std::istringstream  second (after);
        std::string         a;
        std::string         b;
        int                 number = 0;



        while (number == 0 && std::getline (first, a, '\r') && std::getline (second, b, '\r'))
        {
            number = (a != b) ? std::stoi (b) : 0;
        }

        return number;
    }

    //  The compiler's listing is on the disk with the program. The program is then
    //  another version, first with its listing and then with the last version's.
    static void CheckListingOnDisk (const PascalSystem & system)
    {
        constexpr const char  * kFile = "SYSTEM.LST.TEXT";
        PascalGuestRig          guest (system, "loops");
        std::string             loops   = ReadListing (system, "loops");
        std::string             loops2  = ReadListing (system, "loops2");
        int                     changed = FindChangedLine (loops, loops2);
        int                     line    = 0;
        std::wstring            label   = system.GetLabel();



        Assert::IsTrue (changed > 0, label.c_str());

        guest.ReplaceProgram (system, "loops", loops, kFile);
        guest.RunToProgram (PascalGuestRig::ReadCode (system, "loops"));

        Assert::AreEqual (std::string (kFile), GetFrame (guest).file, label.c_str());
        Assert::AreEqual (std::string ("Using the listing SYSTEM.LST.TEXT from the disk."), guest.rig.session.GetPascalNotice(), label.c_str());
        guest.rig.RunOk (std::format ("BP PASCAL {}:{}", kFile, changed));
        line = guest.rig.session.GetBreakpoints().GetAll().front().pascalSpec->line;
        guest.rig.RunOk ("G");
        Assert::AreEqual (line, GetFrame (guest).line, label.c_str());

        //  Nothing looks at the program between the disk's change and the stop.
        guest.ReplaceProgram (system, "loops2", loops2, kFile);
        guest.rig.RunOk ("G");
        Assert::AreEqual (line, GetFrame (guest).line, label.c_str());
        Assert::AreEqual (std::string (kFile), GetFrame (guest).file, label.c_str());
        Assert::IsTrue   (guest.IsIn (PascalGuestRig::ReadCode (system, "loops2")), label.c_str());
        CheckText (guest, loops2, changed, label);

        guest.ReplaceProgram (system, "loops2", loops, kFile);
        guest.rig.RunOk ("BPC *");
        guest.RunToProgram (PascalGuestRig::ReadCode (system, "loops2"));
        Assert::AreEqual (std::string ("SYSTEM.STARTUP"), GetFrame (guest).file, label.c_str());
        Assert::IsTrue   (guest.rig.session.GetPascalSources()->front()->IsDecompiled(), label.c_str());
        Assert::AreEqual (std::string ("The listing SYSTEM.LST.TEXT is from a different version of SYSTEM.STARTUP. Casso is showing decompiled Pascal."), guest.rig.session.GetPascalNotice(), label.c_str());
    }

    //  The source view's text has the listing's changed line.
    static void CheckText (PascalGuestRig & guest, const std::string & listing, int changed, const std::wstring & label)
    {
        std::shared_ptr<const PascalSource>  source = PascalSources::FindFile (*guest.rig.session.GetPascalSources(), GetFrame (guest).file);
        std::istringstream                   rows (listing);
        std::string                          row;
        std::string                          wanted;
        std::istringstream                   shown;
        std::string                          line;



        Assert::IsNotNull (source.get(), label.c_str());

        while (std::getline (rows, row, '\r'))
        {
            wanted = (std::atoi (row.c_str()) == changed) ? row : wanted;
        }

        shown.str (source->text);

        for (int i = 0; i < changed; i++)
        {
            std::getline (shown, line);
        }

        Assert::IsFalse (line.empty(), label.c_str());
        Assert::IsTrue  (wanted.ends_with (line), label.c_str());
    }

    TEST_METHOD (TheListingOnTheDiskOnPascal10)     { CheckListingOnDisk (s_kPascalSystems[0]); }
    TEST_METHOD (TheListingOnTheDiskOnPascal11)     { CheckListingOnDisk (s_kPascalSystems[1]); }
    TEST_METHOD (TheListingOnTheDiskOnPascal12)     { CheckListingOnDisk (s_kPascalSystems[2]); }
    TEST_METHOD (TheListingOnTheDiskOnPascal12128K) { CheckListingOnDisk (s_kPascalSystems[3]); }
    TEST_METHOD (TheListingOnTheDiskOnPascal13)     { CheckListingOnDisk (s_kPascalSystems[4]); }
    TEST_METHOD (TheListingOnTheDiskOnPascal13128K) { CheckListingOnDisk (s_kPascalSystems[5]); }
    TEST_METHOD (TheListingOnTheDiskOnApple3Pascal10) { CheckListingOnDisk (s_kPascalSystems[6]); }
    TEST_METHOD (TheListingOnTheDiskOnApple3Pascal11) { CheckListingOnDisk (s_kPascalSystems[7]); }
    TEST_METHOD (TheListingOnTheDiskOnApple3Pascal12) { CheckListingOnDisk (s_kPascalSystems[8]); }




    //  LONGRUN's loop is SHORTRUN's with eight times the iterations.
    static void CheckProfile (const PascalSystem & system)
    {
        static constexpr int    kProgram  = 1;
        static constexpr int    kShortRun = 2;
        static constexpr int    kLongRun  = 3;
        static constexpr int    kClassify = 4;
        static constexpr int    kPower    = 5;
        static constexpr double kLeast    = 7.0;
        static constexpr double kMost     = 8.5;
        PascalListingGuestRig   listed (system, "loops");
        std::wstring            label    = system.GetLabel();
        ProfileData             profile;
        std::map<int, size_t>   routines;
        std::vector<size_t>     path;
        double                  ratio    = 0;
        uint64_t                self     = 0;
        int                     nested   = 0;



        listed.RunTo (listed.FindLine ("TOTAL := 0; COUNT"));
        listed.guest.rig.RunOk ("PROFILE ON");
        listed.RunTo (listed.FindLine ("WRITELN ('LOOPS DONE')"));
        profile = std::get<ProfileData> (listed.guest.rig.RunOk ("PROFILE LIST").data);

        Assert::IsTrue (profile.isByProcedure, label.c_str());

        for (size_t i = 0; i < profile.routines.size(); i++)
        {
            const ProfileRoutineEntry  & entry = profile.routines[i];

            self += entry.self;

            if (entry.procedure != nullptr && entry.procedure->segment == 1)
            {
                routines[entry.procedure->procedure] = i;
            }

            Logger::WriteMessage (std::format ("{} {} self {} total {} calls {}\n", system.GetText(), entry.GetName(), entry.self, entry.total, entry.calls).c_str());
        }

        for (int procedure : { kProgram, kShortRun, kLongRun, kClassify, kPower })
        {
            Assert::IsTrue (routines.contains (procedure), std::format (L"{}: procedure {} has no cycles", label, procedure).c_str());
        }

        Assert::AreEqual (profile.cycles, self, label.c_str());
        Assert::AreEqual (std::string ("LONGRUN"), profile.routines[routines[kLongRun]].GetName(), label.c_str());
        Assert::AreEqual ((uint64_t) 1,  profile.routines[routines[kShortRun]].calls, label.c_str());
        Assert::AreEqual ((uint64_t) 1,  profile.routines[routines[kLongRun]].calls,  label.c_str());
        Assert::AreEqual ((uint64_t) 10, profile.routines[routines[kClassify]].calls, label.c_str());

        ratio = (double) profile.routines[routines[kLongRun]].self / (double) profile.routines[routines[kShortRun]].self;
        Assert::IsTrue (ratio >= kLeast && ratio <= kMost, std::format (L"{}: {}", label, ratio).c_str());

        //  Each of them is under the program, which called it.
        for (const ProfileTreeEntry & entry : profile.tree)
        {
            path.resize ((size_t) entry.depth);
            path.push_back (entry.routine);

            if (entry.depth > 0 && (entry.routine == routines[kPower] || entry.routine == routines[kClassify]))
            {
                Assert::AreEqual (routines[kProgram], path[path.size() - 2], label.c_str());
                nested++;
            }
        }

        Assert::AreEqual (2, nested, label.c_str());
    }





    TEST_METHOD (TheProfileOnPascal10)     { CheckProfile (s_kPascalSystems[0]); }
    TEST_METHOD (TheProfileOnPascal11)     { CheckProfile (s_kPascalSystems[1]); }
    TEST_METHOD (TheProfileOnPascal12)     { CheckProfile (s_kPascalSystems[2]); }
    TEST_METHOD (TheProfileOnPascal12128K) { CheckProfile (s_kPascalSystems[3]); }
    TEST_METHOD (TheProfileOnPascal13)     { CheckProfile (s_kPascalSystems[4]); }
    TEST_METHOD (TheProfileOnPascal13128K) { CheckProfile (s_kPascalSystems[5]); }
    TEST_METHOD (TheProfileOnApple3Pascal10) { CheckProfile (s_kPascalSystems[6]); }
    TEST_METHOD (TheProfileOnApple3Pascal11) { CheckProfile (s_kPascalSystems[7]); }
    TEST_METHOD (TheProfileOnApple3Pascal12) { CheckProfile (s_kPascalSystems[8]); }

    TEST_METHOD (LogsTheCostOfAPascalBreakpoint)
    {
        using Clock = std::chrono::steady_clock;

        static constexpr uint64_t      kCycles      = 600'000;
        static constexpr int           kRuns        = 5;
        static constexpr double        kNsPerSecond = 1e9;
        static constexpr double        kUsPerSecond = 1e6;
        static constexpr const char  * kLabels[]    = { "no hook", "nothing set", "a breakpoint set" };
        double                         fastest[]    = { 1e9, 1e9, 1e9 };
        double                         view         = 1e9;



        for (int run = 0; run < kRuns; run++)
        {
            for (size_t i = 0; i < std::size (kLabels); i++)
            {
                PascalGuestRig     guest (s_kPascalSystems[4], "loops");
                RunRequest         request;
                Clock::time_point  start;
                uint64_t           ran = 0;



                guest.RunToProgram (PascalGuestRig::ReadCode (s_kPascalSystems[4], "loops"));
                Assert::IsTrue (guest.rig.session.GetPascalView() != nullptr);
                request.budget = kCycles;

                if (i == 2)
                {
                    guest.rig.RunOk ("BP PASCAL 1.2 IF 0");
                }

                start = Clock::now();

                if (i == 0)
                {
                    ran = guest.rig.machine.GetRunner().RunCycles (kCycles);
                }
                else
                {
                    AssertSucceeded (guest.rig.driver.Start (request), L"Start");
                    ran = guest.rig.LastStop().cycles;
                }

                fastest[i] = std::min (fastest[i], std::chrono::duration<double> (Clock::now() - start).count() * kNsPerSecond / (double) ran);

                start = Clock::now();
                (void) guest.rig.session.GetPascalView();
                view = std::min (view, std::chrono::duration<double> (Clock::now() - start).count() * kUsPerSecond);
            }
        }

        for (size_t i = 0; i < std::size (kLabels); i++)
        {
            Logger::WriteMessage (std::format ("{}: {:.2f} ns per cycle\n", kLabels[i], fastest[i]).c_str());
        }

        Logger::WriteMessage (std::format ("the panes' view: {:.0f} us\n", view).c_str());
    }

    //  The walkthrough's sample is the fixture's program.
    TEST_METHOD (TheWalkthroughsProgramIsTheFixture)
    {
        PascalCodeImage            image   = PascalGuestRig::ReadCode (s_kPascalSystems[4], "tour");
        std::vector<Byte>          listing = PascalGuestRig::ReadFixture (s_kPascalSystems[4], "tour", ".listing.txt");
        std::span<const Byte>      sample  = PascalSampleCode::GetSegment();
        std::string                text    (listing.begin(), listing.end());
        const PascalCodeSegment  * segment = image.FindSegment (1);



        std::erase (text, '\r');

        Assert::IsNotNull (segment);
        Assert::IsTrue    (segment->bytes == std::vector<Byte> (sample.begin(), sample.end()));
        Assert::AreEqual  (text, PascalSampleCode::GetListing());
    }
};
