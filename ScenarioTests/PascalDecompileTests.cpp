#include "Pch.h"
#include "PascalGuestRig.h"
#include "Debugger/AppleWinFormatter.h"
#include "Debugger/Pascal/PascalDecompiler.h"
#include "TestHelpers.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDecompileTests
//
//  Pascal made from p-code: the fixtures' against the text that compiles to the
//  same p-code again, and Apple's programs and Wizardry's for how much of them
//  decompiles.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PascalDecompileTests)
{
public:

    static constexpr const char  * kPrograms[]    = { "asmcall", "builtins", "errors", "figures", "forms", "layouts", "loops", "loops2", "segments", "tour", "types" };
    static constexpr const char  * kVersions[]    = { "1.0", "1.1", "1.2", "1.3", "Apple3-1.0", "Apple3-1.1", "Apple3-1.2" };
    static constexpr const char  * kSystemDisks[] =
    {
        "apple-pascal-1.0-apple0.dsk", "apple-pascal-1.0-apple1.dsk", "apple-pascal-1.0-apple2.dsk", "apple-pascal-1.0-apple3.dsk",
        "apple-pascal-1.1-apple0.dsk", "apple-pascal-1.1-apple1.dsk", "apple-pascal-1.1-apple2.dsk", "apple-pascal-1.1-apple3.dsk",
        "apple-pascal-1.2-apple0.dsk", "apple-pascal-1.2-apple1.dsk", "apple-pascal-1.2-apple2.dsk", "apple-pascal-1.2-apple3.dsk",
        "apple-pascal-1.3.dsk",        "apple-pascal-1.3-apple0.dsk", "apple-pascal-1.3-apple2.dsk", "apple-pascal-1.3-apple3.dsk",
    };
    static constexpr const char  * kWizardryBootDisks[] = { "wizardry1-boot.dsk", "wizardry2-boot.dsk", "wizardry3-boot.dsk" };
    static constexpr const char  * kWizardryDisks[]     = { "wizardry1-boot.dsk", "wizardry1-scenario.dsk", "wizardry2-boot.dsk", "wizardry2-scenario.dsk", "wizardry3-boot.dsk", "wizardry3-scenario.dsk" };
    static constexpr const char  * kReasons[]           =
    {
        "its p-code was changed after it was compiled",
        "its p-code is damaged or encrypted",
        "it was built with another compiler",
        "it has an instruction pattern Casso doesn't recognize",
    };

    static std::string ReadText (const std::string & path)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  bytes;
        std::string        text;



        AssertSucceeded (fixtures.OpenFixture (path, bytes), TextEncoding::NarrowToWide (path).c_str());
        text.assign (bytes.begin(), bytes.end());
        std::erase (text, '\r');

        return text;
    }

    static std::string Join (const PascalDecompiledText & text)
    {
        std::string  joined;



        for (const std::string & line : text.lines)
        {
            joined += line + "\n";
        }

        return joined;
    }

    TEST_METHOD (EveryFixture_DecompilesToTheTextThatCompilesToItsPCode)
    {
        TestCpu  cpu;
        int      checked = 0;



        for (const char * version : kVersions)
        {
            for (const char * program : kPrograms)
            {
                PascalSystem          system = { version, nullptr, nullptr, PascalVersion::Unknown };
                std::string           label  = std::format ("{} {}", version, program);
                std::string           wanted = ReadText (std::format ("Debugger/Pascal/{}/{}.expected.pas", version, program));
                PascalDecompiledText  text;

                PascalDecompiler::Decompile (PascalGuestRig::ReadCode (system, program), cpu.GetInstructionSet(), text);

                Assert::AreEqual (wanted, Join (text), TextEncoding::NarrowToWide (label).c_str());
                Assert::IsTrue   (text.inexact.empty(), TextEncoding::NarrowToWide (label).c_str());

                for (const DecompiledProcedure & procedure : text.procedures)
                {
                    Assert::AreEqual (std::string(), procedure.failure, TextEncoding::NarrowToWide (label).c_str());
                }

                checked++;
            }
        }

        Assert::AreEqual ((int) (std::size (kVersions) * std::size (kPrograms)), checked);
    }

    //  A label of the most characters a line can take for every procedure and
    //  variable: the text has the labels, and each procedure and range is on
    //  the lines it had.
    TEST_METHOD (Labels_LeaveEveryLineWhereItWas)
    {
        static constexpr const char  * kIdentifier = "A_LABEL_THAT_IS_LONGER_THAN_MOST_ARE";

        TestCpu  cpu;
        int      labeled = 0;



        for (const char * program : kPrograms)
        {
            PascalCodeImage         image = PascalGuestRig::ReadCode (s_kPascalSystems[1], program);
            PascalDecompiledText    text;
            PascalDecompiledText    changed;
            std::vector<UserLabel>  labels;

            PascalDecompiler::Decompile (image, cpu.GetInstructionSet(), text);

            for (const PascalScope & scope : text.declarations.scopes)
            {
                UserLabel  label = { .segment = scope.segment, .procedure = scope.procedure, .identifier = std::format ("P{}{}{}", scope.segment, scope.procedure, kIdentifier) };

                if (scope.procedure > 1)
                {
                    labels.push_back (label);
                }

                for (const PascalVariable & variable : scope.variables)
                {
                    label.kind       = UserLabel::Kind::Variable;
                    label.offset     = variable.offset;
                    label.identifier = std::format ("V{}{}", variable.offset, kIdentifier);
                    labels.push_back (label);
                }
            }

            PascalDecompiler::Decompile (image, cpu.GetInstructionSet(), changed, labels);

            Assert::IsTrue (changed.lines != text.lines, TextEncoding::NarrowToWide (program).c_str());
            Assert::IsTrue (Join (changed).contains (kIdentifier), TextEncoding::NarrowToWide (program).c_str());
            Assert::AreEqual (text.lines.size(),      changed.lines.size(),      TextEncoding::NarrowToWide (program).c_str());
            Assert::AreEqual (text.ranges.size(),     changed.ranges.size(),     TextEncoding::NarrowToWide (program).c_str());
            Assert::AreEqual (text.procedures.size(), changed.procedures.size(), TextEncoding::NarrowToWide (program).c_str());

            for (size_t i = 0; i < text.ranges.size(); i++)
            {
                Assert::AreEqual (text.ranges[i].line,         changed.ranges[i].line,         TextEncoding::NarrowToWide (program).c_str());
                Assert::AreEqual (text.ranges[i].first.offset, changed.ranges[i].first.offset, TextEncoding::NarrowToWide (program).c_str());
                Assert::AreEqual (text.ranges[i].end,          changed.ranges[i].end,          TextEncoding::NarrowToWide (program).c_str());
            }

            for (size_t i = 0; i < text.procedures.size(); i++)
            {
                Assert::AreEqual (text.procedures[i].first, changed.procedures[i].first, TextEncoding::NarrowToWide (program).c_str());
                Assert::AreEqual (text.procedures[i].last,  changed.procedures[i].last,  TextEncoding::NarrowToWide (program).c_str());
            }

            labeled += (int) labels.size();
        }

        Assert::IsTrue (labeled > 0);
    }

    //  A list without its comments.
    static std::string ReadList (const std::string & path)
    {
        std::istringstream  text (ReadText (path));
        std::string         list;



        for (std::string line; std::getline (text, line); )
        {
            list += line.starts_with ('#') ? std::string() : line + "\n";
        }

        return list;
    }

    //  Decompiles every code file on the disks, and compares the procedures that
    //  come out as p-code with the checked-in list of them. Returns the seconds
    //  the longest file took.
    static double CheckDisks (std::span<const char * const> names, const char * listPath)
    {
        TestCpu      cpu;
        std::string  failures;
        std::string  slowest;
        double       longest    = 0;
        int          files      = 0;
        int          procedures = 0;



        for (const char * name : names)
        {
            PascalCodeFiles   code;
            DebugMountedDisk  disk;

            disk.sectors = GuestSession::RequireFetchedDisk (name);
            code.SetDisks ({ disk });

            for (const PascalCodeImage & file : code.GetFiles())
            {
                PascalDecompiledText                   text;
                std::chrono::steady_clock::time_point  start = std::chrono::steady_clock::now();

                PascalDecompiler::Decompile (file, cpu.GetInstructionSet(), text);

                std::chrono::duration<double>  seconds = std::chrono::steady_clock::now() - start;

                files++;
                procedures += (int) text.procedures.size();
                slowest     = (seconds.count() > longest) ? std::string (name) + " " + file.GetId().file : slowest;
                longest     = (std::max) (longest, seconds.count());

                for (const DecompiledProcedure & procedure : text.procedures)
                {
                    if (procedure.failure.empty())
                    {
                        continue;
                    }

                    Assert::IsTrue (std::ranges::contains (kReasons, procedure.failure), TextEncoding::NarrowToWide (procedure.failure).c_str());
                    failures += std::format ("{} {} {}.{}: {}\n", name, file.GetId().file, procedure.segment, procedure.procedure, procedure.failure);
                }
            }
        }

        Logger::WriteMessage (std::format ("{} files, {} procedures; the longest took {:.3f} s: {}\n{}", files, procedures, longest, slowest, failures).c_str());

        Assert::IsTrue   (files > 0);
        Assert::IsTrue   (procedures > files);
        Assert::AreEqual (ReadList (listPath), failures);

        return longest;
    }

    TEST_METHOD (ApplesPrograms_DecompileExceptForTheListedProcedures)
    {
        CheckDisks (kSystemDisks, "Debugger/Pascal/system.pcode.txt");
    }

    //  Debug code isn't optimized, and takes over ten times as long.
    TEST_METHOD (WizardryDecompilesInUnderTwoSeconds)
    {
#ifdef _DEBUG
        static constexpr double  kLimit  = 6.0;
#else
        static constexpr double  kLimit  = 2.0;
#endif
        double                   longest = CheckDisks (kWizardryDisks, "Debugger/Pascal/wizardry.pcode.txt");



        Assert::IsTrue (longest < kLimit, std::format (L"{:.3f} s", longest).c_str());
    }

    TEST_METHOD (WizardrysInterpreterIsFound)
    {
        for (const char * name : kWizardryBootDisks)
        {
            PascalSystem    system = { "", name, nullptr, PascalVersion::Unknown };
            PascalGuestRig  guest (system);
            std::wstring    label = TextEncoding::NarrowToWide (name);

            guest.RunUntil ([&]
            {
                PascalRegisters  registers;

                return guest.machine.Update (true) && guest.machine.TryGetRegisters (registers);
            }, label.c_str());

            Assert::IsTrue (guest.machine.GetInterpreter().build == PascalBuild::RunTime, label.c_str());
        }
    }

    //  The text of the line the program is at.
    static std::string GetLine (PascalGuestRig & guest, const std::string & label)
    {
        std::shared_ptr<const PascalSourceList>  sources = guest.rig.session.GetPascalSources();
        std::istringstream                       text;
        std::string                              line;



        Assert::IsTrue   (guest.rig.LastStop().pascalReport.has_value(), TextEncoding::NarrowToWide (label).c_str());
        Assert::AreEqual (std::string ("SYSTEM.STARTUP"), guest.rig.LastStop().pascalReport->file, TextEncoding::NarrowToWide (label).c_str());

        for (const std::shared_ptr<const PascalSource> & source : *sources)
        {
            if (source->file == "SYSTEM.STARTUP")
            {
                text.str (source->text);
            }
        }

        for (int i = 0; i < guest.rig.LastStop().pascalReport->line; i++)
        {
            std::getline (text, line);
        }

        return line.substr (line.find_first_not_of (' '));
    }

    static std::string Step (PascalGuestRig & guest, const char * command, const std::string & label)
    {
        guest.rig.RunOk (command);
        Assert::IsTrue (guest.rig.LastStop().reason == StopReason::PascalStep, TextEncoding::NarrowToWide (label).c_str());
        return GetLine (guest, label);
    }

    //  The order the program runs its lines in, from its source.
    static std::vector<std::string> GetMainLines()
    {
        static constexpr int      kLimit = 10;
        std::vector<std::string>  lines  = { "G4 := 0;", "G3 := 0;", "G7 := FALSE;", "PROC2 (10);", "PROC3 (10);", "FOR G6 := 8 DOWNTO -1 DO" };



        for (int i = 8; i >= -1; i--)
        {
            lines.insert (lines.end(), { "PROC4 (G6);", "FOR G6 := 8 DOWNTO -1 DO" });
        }

        lines.push_back ("G6 := 0;");

        for (int i = 1, isDone = 0; !isDone; i++)
        {
            lines.insert (lines.end(), { "G6 := G6 + 1;", "G7 := (G6 >= 10) OR (FUNC5 (2, G6) > 500)", "UNTIL G7;" });
            isDone = i >= kLimit || (1 << i) > 500;
        }

        lines.push_back ("FOR G6 := 1 TO 10 DO");

        for (int i = 1; i <= 6; i++)
        {
            lines.push_back ("FOR G5 := 1 TO 10 DO");

            for (int j = 1; j <= kLimit && i * j != 42; j++)
            {
                lines.insert (lines.end(), { "IF G6 * G5 = 42 THEN", "FOR G5 := 1 TO 10 DO" });
            }

            lines.push_back ((i == 6) ? "IF G6 * G5 = 42 THEN" : "FOR G6 := 1 TO 10 DO");
        }

        lines.insert (lines.end(), { "GOTO 1;", "WRITELN ('I=', G6, ' J=', G5);", "WRITELN ('TOTAL=', G4, ' COUNT=', G3);", "WRITELN ('LOOPS DONE')" });
        return lines;
    }

    static void CheckLines (const PascalSystem & system)
    {
        PascalGuestRig            guest (system, "loops");
        std::vector<std::string>  expected = GetMainLines();
        std::string               label    = system.GetText();



        guest.rig.RunOk ("PASCAL STEP LINE");
        guest.rig.RunOk ("BP PASCAL LOOPS.1");
        guest.rig.RunOk ("G");
        guest.rig.RunOk ("BPC *");

        while (GetLine (guest, label) != expected.front())
        {
            Step (guest, "P", label);
        }

        for (size_t i = 1; i < expected.size(); i++)
        {
            Assert::AreEqual (expected[i], Step (guest, "P", label), TextEncoding::NarrowToWide (std::format ("{}: step {}", label, i)).c_str());
        }

        guest.RunUntilScreenHas ("LOOPS DONE");
    }

    TEST_METHOD (DecompiledLinesInOrderOnPascal10)     { CheckLines (s_kPascalSystems[0]); }
    TEST_METHOD (DecompiledLinesInOrderOnPascal11)     { CheckLines (s_kPascalSystems[1]); }
    TEST_METHOD (DecompiledLinesInOrderOnPascal12)     { CheckLines (s_kPascalSystems[2]); }
    TEST_METHOD (DecompiledLinesInOrderOnPascal12128K) { CheckLines (s_kPascalSystems[3]); }
    TEST_METHOD (DecompiledLinesInOrderOnPascal13)     { CheckLines (s_kPascalSystems[4]); }
    TEST_METHOD (DecompiledLinesInOrderOnPascal13128K) { CheckLines (s_kPascalSystems[5]); }
    TEST_METHOD (DecompiledLinesInOrderOnApple3Pascal10) { CheckLines (s_kPascalSystems[6]); }
    TEST_METHOD (DecompiledLinesInOrderOnApple3Pascal11) { CheckLines (s_kPascalSystems[7]); }
    TEST_METHOD (DecompiledLinesInOrderOnApple3Pascal12) { CheckLines (s_kPascalSystems[8]); }

    static std::string GetReply (PascalGuestRig & guest, const std::string & command)
    {
        Reply        reply = guest.rig.RunOk (command);
        std::string  text;



        AppleWinFormatter::Format (reply);

        for (const std::string & line : reply.text)
        {
            text += line + "\n";
        }

        return text;
    }

    //  A breakpoint on a line, a step into a call and out of it, and variables,
    //  with no listing.
    TEST_METHOD (AProgramWithNoListingIsDebuggedByItsDecompiledLines)
    {
        PascalGuestRig                     guest (s_kPascalSystems[4], "loops");
        std::string                        label = s_kPascalSystems[4].GetText();
        std::shared_ptr<const PascalView>  view;
        int                                line  = 0;
        std::string                        reply;



        reply = GetReply (guest, "PASCAL DECOMPILE SYSTEM.STARTUP");

        std::istringstream  rows (reply);

        for (std::string row; std::getline (rows, row) && line == 0; )
        {
            line = row.ends_with ("  PROC2 (10);") ? std::stoi (row.substr (1)) : 0;
        }

        Assert::IsTrue (line > 0, TextEncoding::NarrowToWide (reply).c_str());

        guest.rig.RunOk ("PASCAL STEP LINE");
        guest.rig.RunOk (std::format ("BP PASCAL SYSTEM.STARTUP:{}", line));
        guest.rig.RunOk ("G");
        Assert::AreEqual (line, guest.rig.LastStop().pascalReport->line);
        Assert::AreEqual (std::string ("PROC2 (10);"), GetLine (guest, label));

        Assert::AreEqual (std::string ("L2 := 0;"),                           Step (guest, "T", label));
        Assert::AreEqual (std::string ("FOR L3 := 1 TO P1 DO"),               Step (guest, "T", label));
        Assert::AreEqual (std::string ("L2 := L2 + L3 * 3 - L3 DIV 2;"),      Step (guest, "T", label));

        view = guest.rig.session.GetPascalView();
        Assert::AreEqual (std::string ("PROC2"), view->frames[0].procedureName);
        Assert::AreEqual (std::string ("SYSTEM.STARTUP"), view->frames[1].file);
        Assert::AreEqual (line, view->frames[1].line);

        reply = GetReply (guest, "PASCAL VARIABLES");
        Assert::IsTrue (reply.contains ("P1") && reply.contains ("L2") && reply.contains ("L3"), TextEncoding::NarrowToWide (reply).c_str());

        Assert::AreEqual (std::string ("PROC3 (10);"), Step (guest, "RTS", label));
    }
};
