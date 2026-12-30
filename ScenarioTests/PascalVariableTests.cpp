#include "Pch.h"

#include "Debugger/Handlers/WatchHandlers.h"
#include "Debugger/Pascal/PascalSessionWatches.h"
#include "PascalGuestRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalVariableTests
//
//  The variables of programs that run on each version of Apple Pascal, by the
//  compiler's listing. The tests compare them with what the programs assign.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PascalVariableTests)
{
public:

    using Values = std::vector<std::pair<const char *, const char *>>;

    struct ListingRig
    {
        static constexpr const char  * kFile = "program.lst";

        PascalGuestRig            guest;
        WatchHandlers             watches;
        std::vector<std::string>  lines;

        ListingRig (const PascalSystem & system, const char * program) : guest (system, program)
        {
            std::vector<Byte>  bytes = PascalGuestRig::ReadFixture (system, program, ".listing.txt");
            std::string        text (bytes.begin(), bytes.end());
            size_t             first = 0;
            size_t             end   = text.find ('\r');



            guest.rig.session.AddHandler (&watches);
            AssertSucceeded (guest.rig.files.WriteAllText (guest.rig.session.GetHostFiles().ResolvePath (kFile), text), L"the listing is not written");
            guest.rig.RunOk (std::string ("PASCAL LISTING ") + kFile);

            while (end != std::string::npos)
            {
                lines.push_back (text.substr (first, end - first));
                first = end + 1;
                end   = text.find ('\r', first);
            }
        }

        //  The listing's number of the line that has the text, or of one after it.
        int FindLine (const char * text, int after = 0) const
        {
            auto  found = std::ranges::find_if (lines, [text] (const std::string & line) { return line.contains (text); });



            Assert::IsTrue (found != lines.end(), TextEncoding::NarrowToWide (text).c_str());
            return std::stoi (*(found + after));
        }

        void RunTo (int line)
        {
            guest.rig.RunOk (std::format ("BP PASCAL {}:{}", kFile, line));
            guest.rig.RunOk ("G");
            guest.rig.RunOk ("BPC *");
            Assert::AreEqual (line, guest.rig.session.GetPascalView()->frames.front().line, TextEncoding::NarrowToWide (guest.GetScreen()).c_str());
        }

        std::string GetValue (const char * variable, size_t frame = 0)
        {
            return PascalSessionWatches::Evaluate (guest.rig.session, variable, frame).front().value;
        }

        void Check (const PascalSystem & system, const Values & values, size_t frame = 0)
        {
            Assert::IsFalse (values.empty());

            for (const auto & [variable, value] : values)
            {
                std::wstring  label = system.GetLabel() + L" " + TextEncoding::NarrowToWide (variable);



                Assert::AreEqual (std::string (value), GetValue (variable, frame), label.c_str());
            }
        }

        std::string GetText (const char * command)
        {
            std::string  text;



            for (const std::string & line : guest.rig.RunOk (command).text)
            {
                text += line + "\n";
            }

            return text;
        }
    };

    //  The structured types' values are their parts', so the parts are here.
    TEST_METHOD (Variables_of_every_type_have_the_values_the_program_gave_them)
    {
        static const Values  kTypes =
        {
            { "WHOLE", "153" }, { "HUGE", "123456789013" }, { "RATIO", "1.50000" }, { "READY", "FALSE" }, { "LETTER", "'Q'" },
            { "TITLE", "'CASSO II'" }, { "HUE", "BLUE" }, { "NIBBLE", "9" }, { "PALETTE", "[RED, BLUE, WHITE]" }, { "DIGITS", "['0'..'9']" },
            { "SCORES", "(50, 20, 30, 40, 10)" }, { "TABLE", "((1, 2, 3, 4), (11, 12, 13, 14), (21, 22, 23, 24))" }, { "TABLE[1,3]", "13" },
            { "WORD8", "'PASCAL !'" }, { "BITS[8]", "FALSE" }, { "BITS[15]", "TRUE" },
            { "SHAPE.TITLE", "'BOX'" }, { "SHAPE.WHAT", "OBLONG" }, { "SHAPE.WIDTH", "30" }, { "SHAPE.HEIGHT", "40" },
            { "TODAY", "(MONTH: 12, DAY: 30, YEAR: 82)" }, { "HEAD^.VALUE", "16" }, { "HEAD^.NEXT^.VALUE", "9" }, { "HEAD^.NEXT^.NEXT^.VALUE", "4" },
            { "NOTES", "closed" }, { "PRINTED", "closed" },
        };



        for (const PascalSystem & system : s_kPascalSystems)
        {
            ListingRig  rig (system, "types");



            rig.RunTo (rig.FindLine ("WRITELN ('TYPES DONE')"));
            rig.Check (system, kTypes);
        }
    }

    TEST_METHOD (Packed_records_and_the_other_layouts_are_read)
    {
        static const Values  kLayouts =
        {
            { "ONE", "1" }, { "TWO", "2" }, { "THREE", "3" }, { "LAST", "22" },
            { "MIX.A", "5" }, { "MIX.B", "2" }, { "MIX.C", "-1234" }, { "MIX.D", "200" }, { "MIX.E", "9" }, { "MIX.F", "TRUE" }, { "MIX.G", "5.00000E-1" },
            { "MIX.H", "'H'" }, { "MIX.I", "-2" }, { "MIX.J", "1" }, { "MIX.K", "'KAY'" }, { "MIX.L", "4000" }, { "MIX.M", "21" }, { "MIX.N", "[TUE, FRI]" },
            { "MIX.O", "(1, 2, 3)" }, { "MIX.P", "(A: 6, B: 1)" }, { "MIX.Q", "4" }, { "MIX.R", "3" }, { "MIX.S", "THU" },
            { "VAR1.A", "3" }, { "VAR1.TAG", "TRUE" }, { "VAR1.B", "5" }, { "VAR1.C", "'V'" },
            { "VAR2.A", "1" }, { "VAR2.TAG", "FALSE" }, { "VAR2.D", "4321" }, { "VAR2.E", "6" },
            { "BARE.A", "11" }, { "BARE.B", "12" }, { "BARE.C", "13" }, { "PAIRS[TUE]", "(LEFT: 21, RIGHT: 22, NAMES: ('NEXT', 'LOCAL'))" },
            { "PACK3", "(1, 2, 3, 4, 5, 6, 7, 0, 1, 2, 3, 4)" }, { "PACK12", "(0, 1000, 2000, 3000)" },
            { "PACKSET", "([TUE], [TUE], [TUE], [TUE], [MON, FRI], [TUE], [TUE])" }, { "PACKREC", "((A: 1, B: 0), (A: 2, B: 1), (A: 3, B: 2))" },
            { "PACKGRID[1,19]", "TRUE" }, { "PACKGRID[2,9]", "FALSE" }, { "PACKGRID[2,10]", "TRUE" }, { "PACKGRID[3,17]", "TRUE" }, { "PACKGRID[3,18]", "FALSE" },
            { "WIDESET", "[1, 50, 98..100]" }, { "CHARS", "['A'..'C', 'Z']" },
            { "LONG1", "7" }, { "LONG4", "-1234" }, { "LONG5", "12345" }, { "LONG9", "-987654321" }, { "LONG36", "123456789012345678901234567890123456" },
            { "TAG1.A", "5" }, { "TAG1.T", "2" }, { "TAG1.C", "3.50000" }, { "TAG2", "(A: 4, B: 3, T: 1, C: 2, D: TRUE, E: -7)" },
            { "EDGE.A", "12345" }, { "EDGE.B", "TRUE" }, { "EDGE.C", "[4, 6]" }, { "EDGE.D", "'Q'" }, { "EDGE.E^", "1970" }, { "EDGE.F", "TRUE" },
            { "CODES", "(A: 'Y', B: 'Z', C: TRUE, D: 99, E: TRUE, F: 'F')" }, { "CAPITALS", "('C', 'A', 'P', 'S')" },
            { "SEVENS[1]", "77" }, { "SEVENS[2]", "78" }, { "BYTES[0]", "200" }, { "BYTES[1]", "201" }, { "BYTES[4]", "204" },
            { "BYCHAR['C']", "303" }, { "BYFLAG[TRUE]", "'T'" }, { "RAW", "closed" }, { "KEYS", "closed" }, { "PEOPLE", "closed" },
        };
        constexpr int        kReals   = 20;



        for (const PascalSystem & system : s_kPascalSystems)
        {
            ListingRig   rig (system, "layouts");
            std::string  screen;



            rig.RunTo (rig.FindLine ("WRITELN ('LAYOUTS DONE')"));
            rig.Check (system, kLayouts);
            screen = rig.guest.GetScreen();

            //  A real is as WRITELN has it, which puts a blank before one that
            //  isn't negative.
            for (int i = 0; i < kReals; i++)
            {
                std::string   value = rig.GetValue (std::format ("REALS[{}]", i).c_str());
                std::string   shown = std::format ("{}={}{}.", i, value.starts_with ('-') ? "" : " ", value);
                std::wstring  label = system.GetLabel() + L" " + TextEncoding::NarrowToWide (shown + "\n" + screen);



                Assert::IsTrue (screen.contains (shown), label.c_str());
            }
        }
    }

    //  At a procedure's first line, its copies of the arguments aren't made.
    TEST_METHOD (Structured_parameters_are_read_before_and_after_their_copies)
    {
        static const Values  kBefore =
        {
            { "S1", "'FIRST'" }, { "S2", "'NEXT'" }, { "M", "(A: 2, B: 1)" }, { "V1", "'ONE'" }, { "V2", "'TWO'" }, { "N", "40" }, { "X", "2.50000" },
            { "L", "12345" }, { "D", "[MON, WED]" }, { "C", "'C'" }, { "P", "(LEFT: 21, RIGHT: 22, NAMES: ('ONE', 'TWO'))" }, { "B", "TRUE" }, { "W", "(1, 2, 3)" },
        };
        static const Values  kAfter =
        {
            { "S1", "'XIRST'" }, { "S2", "'NEXT'" }, { "M", "(A: 2, B: 2)" }, { "V1", "'NEXT'" }, { "V2", "'LOCAL'" }, { "N", "41" }, { "X", "2.50000" },
            { "L", "12346" }, { "D", "[MON, WED]" }, { "P.LEFT", "21" }, { "P.RIGHT", "77" }, { "W", "(1, 6, 3)" },
            { "K1", "101" }, { "K2", "102" }, { "T", "'LOCAL'" }, { "H", "7" },
        };



        for (const PascalSystem & system : s_kPascalSystems)
        {
            ListingRig  rig (system, "layouts");



            rig.RunTo (rig.FindLine ("K1 := 101"));
            rig.Check (system, kBefore);
            rig.RunTo (rig.FindLine ("K2 := 102"));
            rig.Check (system, kBefore);
            rig.RunTo (rig.FindLine ("X := X * 2.0"));
            rig.Check (system, kAfter);
        }
    }

    TEST_METHOD (Each_call_of_a_recursive_procedure_has_its_variables)
    {
        static const std::vector<Values>  kFrames =
        {
            { { "STEP", "0" }, { "LOCAL", "22" }, { "LEVEL", "44" }, { "TAG", "'OUTER'" }, { "DEPTH", "3" }, { "WHOLE", "153" } },
            { { "STEP", "1" }, { "LOCAL", "11" } },
            { { "STEP", "2" }, { "LOCAL", "5"  } },
            { { "DEPTH", "3" }, { "LEVEL", "44" }, { "TAG", "'OUTER'" } },
            { { "WHOLE", "153" }, { "HUE", "BLUE" } },
        };



        for (const PascalSystem & system : s_kPascalSystems)
        {
            ListingRig                         rig (system, "types");
            std::shared_ptr<const PascalView>  view;
            std::wstring                       label = system.GetLabel();
            int                                line  = rig.FindLine ("IF STEP > 0 THEN INNER");



            for (int i = 0; i < 3; i++)
            {
                rig.RunTo (line);
            }

            view = rig.guest.rig.session.GetPascalView();
            Assert::IsTrue   (view->frames.size() > kFrames.size(),       label.c_str());
            Assert::AreEqual (std::string ("TYPES"),                      view->frames[4].procedureName, label.c_str());
            Assert::AreEqual (rig.FindLine ("INNER (2)"),                 view->frames[3].line, label.c_str());
            Assert::AreEqual (rig.FindLine ("OUTER (3)"),                 view->frames[4].line, label.c_str());

            for (size_t i = 0; i < kFrames.size(); i++)
            {
                rig.Check (system, kFrames[i], i);
            }

            Assert::IsTrue (PascalSessionWatches::Evaluate (rig.guest.rig.session, "LOCAL", 4).front().isError, label.c_str());
        }
    }

    //  A and B are SCORES[1] and SCORES[5].
    TEST_METHOD (An_edit_of_a_VAR_parameter_changes_the_callers_variable)
    {
        for (const PascalSystem & system : s_kPascalSystems)
        {
            ListingRig  rig (system, "types");



            rig.RunTo (rig.FindLine ("B := T"));
            rig.Check (system, { { "A", "50" }, { "B", "50" }, { "T", "10" } });
            rig.guest.rig.RunOk ("PASCAL SET A 77");
            rig.guest.rig.RunOk ("PASCAL SET T := -8");
            rig.guest.rig.RunOk ("PASCAL SET WORD8[0] 'R'");
            rig.guest.rig.RunOk ("PASCAL SET SHAPE.TITLE := 'TWO WORDS'");
            rig.RunTo (rig.FindLine ("WRITELN ('TYPES DONE')"));
            rig.Check (system, { { "SCORES", "(77, 20, 30, 40, -8)" }, { "WORD8", "'RASCAL !'" }, { "SHAPE.TITLE", "'TWO WORDS'" } });
            Assert::IsTrue (rig.guest.GetScreen().contains ("TWO WORDS 1200"), TextEncoding::NarrowToWide (rig.guest.GetScreen()).c_str());
        }
    }
};
