#include "Pch.h"

#include "Debugger/Pascal/PascalReplyText.h"
#include "PascalListingGuestRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSegmentTests
//
//  Programs with segment procedures, a unit, and assembly procedures, on each
//  version of Apple Pascal's interpreter.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PascalSegmentTests)
{
public:

    static constexpr const char  * kUnitFile = "figures.lst";
    static constexpr const char  * kUnits[]  = { "figures" };

    static void LoadUnitListing (PascalListingGuestRig & rig, const PascalSystem & system)
    {
        std::vector<Byte>  bytes = PascalGuestRig::ReadFixture (system, "figures", ".listing.txt");



        AssertSucceeded (rig.guest.rig.files.WriteAllText (rig.guest.rig.session.GetHostFiles().ResolvePath (kUnitFile), std::string (bytes.begin(), bytes.end())), L"the listing is not written");
        rig.guest.rig.RunOk (std::string ("PASCAL LISTING ") + kUnitFile);
    }

    static void CheckPlace (PascalListingGuestRig & rig, const char * file, int line, const std::wstring & label)
    {
        std::shared_ptr<const PascalView>  view = rig.guest.rig.session.GetPascalView();
        PascalFrameView                    frame;



        Assert::IsTrue (view != nullptr && !view->frames.empty(), label.c_str());
        frame = view->frames.front();
        Assert::AreEqual (std::string (file), frame.file, label.c_str());
        Assert::AreEqual (line,               frame.line, label.c_str());
    }


    TEST_METHOD (Breakpoints_apply_when_their_segments_load)
    {
        constexpr int  kPlaceX = 21;       // P.X := NEWX, in the unit



        for (const PascalSystem & system : s_kPascalSystems)
        {
            PascalListingGuestRig  rig (system, "segments", kUnits);
            std::wstring           label  = system.GetLabel();
            int                    setup  = rig.FindLine ("ORIGIN.X := 0");
            int                    report = rig.FindLine ("WRITELN (TITLE");



            LoadUnitListing (rig, system);
            rig.guest.rig.RunOk ("PASCAL STEP LINE");
            rig.guest.rig.RunOk (std::format ("BP PASCAL {}:{}", rig.kFile, setup));
            rig.guest.rig.RunOk (std::format ("BP PASCAL {}:{}", rig.kFile, report));
            rig.guest.rig.RunOk (std::format ("BP PASCAL {}:{}", kUnitFile, kPlaceX));

            rig.guest.rig.RunOk ("G");
            CheckPlace (rig, rig.kFile, setup, label + L" in the segment procedure");
            rig.Check  (system, { { "MOVES", "0" } });

            for (const char * count : { "0", "1", "2" })
            {
                rig.guest.rig.RunOk ("G");
                CheckPlace (rig, kUnitFile, kPlaceX, label + L" in the unit");
                rig.Check  (system, { { "MOVES", count } });
            }

            //  The third call, PLACE (START, 3, 6). LASTMOVE is after the program's
            //  variables.
            rig.Check  (system, { { "NEWX", "3" }, { "NEWY", "6" }, { "LASTMOVE", "6" }, { "ORIGIN.X", "0" } });
            rig.guest.rig.RunOk ("P");
            rig.Check  (system, { { "P.X", "3" }, { "P", "(X: 3, Y: 4)" } });
            CheckPlace (rig, kUnitFile, kPlaceX + 1, label);
            rig.guest.rig.RunOk ("P");
            rig.guest.rig.RunOk ("P");
            rig.Check  (system, { { "MOVES", "3" } });
            rig.guest.rig.RunOk ("P");
            rig.Check  (system, { { "LASTMOVE", "9" } });

            //  Back in the program, whose listing has the interface's variables.
            rig.guest.rig.RunOk ("G");
            CheckPlace (rig, kUnitFile, kPlaceX, label + L" from the program");
            rig.guest.rig.RunOk ("RTS");
            CheckPlace (rig, rig.kFile, rig.FindLine ("FOR ROUND := 1 TO 2 DO"), label + L" after the unit");
            rig.Check  (system, { { "MOVES", "4" }, { "FINISH", "(X: 10, Y: 20)" }, { "START", "(X: 3, Y: 6)" } });

            //  REPORT is loaded at each call.
            for (int i = 0; i < 2; i++)
            {
                rig.guest.rig.RunOk ("G");
                CheckPlace (rig, rig.kFile, report, label + L" in the segment loaded again");
                rig.Check  (system, { { "TITLE", "'MOVES'" }, { "ROUND", i == 0 ? "1" : "2" } });
            }

            rig.guest.rig.RunOk ("BPC *");
            rig.guest.RunUntilScreenHas ("SEGMENTS DONE");
        }
    }


    //  With no listing of the unit, its procedures are decompiled.
    TEST_METHOD (A_step_goes_into_and_over_a_unit_with_and_without_its_listing)
    {
        for (const PascalSystem & system : s_kPascalSystems)
        {
            for (bool hasUnit : { true, false })
            {
                std::unique_ptr<PascalListingGuestRig>  rig   = std::make_unique<PascalListingGuestRig> (system, "segments", hasUnit ? std::span<const char * const> (kUnits) : std::span<const char * const>());
                std::wstring                            label = system.GetLabel() + (hasUnit ? L"" : L" with no listing");
                int                                     call  = rig->FindLine ("PLACE (FINISH, 10, 20)");
                std::string                             text;



                if (hasUnit)
                {
                    LoadUnitListing (*rig, system);
                }

                rig->guest.rig.RunOk ("PASCAL STEP LINE");
                rig->RunTo (call);
                rig->guest.rig.RunOk ("T");

                const PascalFrameView                 frame  = rig->guest.rig.session.GetPascalView()->frames.front();
                std::shared_ptr<const PascalSource>   source = PascalSources::FindFile (*rig->guest.rig.session.GetPascalSources(), frame.file);

                Assert::IsTrue   (source != nullptr, label.c_str());
                Assert::AreEqual (hasUnit ? std::string (kUnitFile) : std::string ("SYSTEM.STARTUP"), frame.file, label.c_str());

                std::istringstream  rows (source->text);

                for (int i = 0; i < frame.line; i++)
                {
                    std::getline (rows, text);
                }

                Assert::IsTrue (text.contains (hasUnit ? "P.X := NEWX" : " := P2;"), (label + TextEncoding::NarrowToWide (text)).c_str());

                rig->guest.rig.RunOk ("RTS");
                CheckPlace (*rig, rig->kFile, call + 1, label + L" after a step out");
            }

            std::unique_ptr<PascalListingGuestRig>  rig  = std::make_unique<PascalListingGuestRig> (system, "segments");
            int                                     call = rig->FindLine ("PLACE (FINISH, 10, 20)");



            rig->guest.rig.RunOk ("PASCAL STEP LINE");
            rig->RunTo (call);
            rig->guest.rig.RunOk ("P");
            CheckPlace (*rig, rig->kFile, call + 1, system.GetLabel() + L" after a step over");

            //  With the unit's listing and without its code file, the program's listing
            //  has the places of the interface's variables, and nothing has the others'.
            LoadUnitListing (*rig, system);
            rig->guest.rig.RunOk (std::format ("BP PASCAL {}:{}", kUnitFile, 29));
            rig->guest.rig.RunOk ("G");
            rig->Check (system, { { "MOVES", "4" }, { "LASTMOVE", "LASTMOVE is a unit's variable, and Casso can't find where the program has it." } });
        }
    }


    //  The two programs have the same segment and procedure numbers.
    TEST_METHOD (A_breakpoint_in_one_program_does_not_stop_another)
    {
        static constexpr const char  * kOthers[] = { "loops2" };



        for (const PascalSystem & system : s_kPascalSystems)
        {
            std::unique_ptr<PascalGuestRig>  guest = std::make_unique<PascalGuestRig> (system, "loops", kOthers);
            PascalCodeImage                  loops = PascalGuestRig::ReadCode (system, "loops");
            PascalCodeImage                  other = PascalGuestRig::ReadCode (system, "loops2");
            std::wstring                     label = system.GetLabel();



            Assert::AreNotEqual (loops.FindSegment (1)->hash, other.FindSegment (1)->hash, label.c_str());
            guest->rig.RunOk (std::format ("BP PASCAL 1.4+0 IN {}", other.FindSegment (1)->hash));
            guest->rig.RunOk (std::format ("BP PASCAL 1.1+0 IN {}", other.FindSegment (1)->hash));
            guest->RunUntilScreenHas ("LOOPS DONE");
            Assert::IsTrue  (guest->rig.sink.stops.empty(), label.c_str());

            //  The same breakpoint of the program that runs stops it.
            std::unique_ptr<PascalGuestRig>  running = std::make_unique<PascalGuestRig> (system, "loops", kOthers);



            running->rig.RunOk (std::format ("BP PASCAL 1.4+0 IN {}", loops.FindSegment (1)->hash));
            running->rig.RunOk ("G");
            Assert::AreEqual (loops.FindSegment (1)->hash, running->rig.LastStop().pascalReport->position.segmentHash, label.c_str());
        }
    }


    TEST_METHOD (A_step_goes_into_an_assembly_procedure_and_back)
    {
        constexpr Byte  kPla = 0x68;       // the first instruction of PEEK and POKE
        constexpr Byte  kRts = 0x60;



        for (const PascalSystem & system : s_kPascalSystems)
        {
            PascalListingGuestRig  rig (system, "asmcall");
            std::wstring           label  = system.GetLabel();
            int                    call   = rig.FindLine ("POKE (768, 65)");
            Word                   pc     = 0;
            Byte                   opcode = 0;
            int                    steps  = 0;
            std::string            text;



            rig.guest.rig.RunOk ("PASCAL STEP LINE");
            rig.RunTo (call);
            rig.guest.rig.RunOk ("T");
            text = PascalReplyText::DescribeStop (rig.guest.rig.LastStop());
            pc   = rig.guest.rig.target.GetRegisters().pc;
            Assert::IsTrue   (rig.guest.rig.target.TryPeek (pc, opcode), label.c_str());
            Assert::AreEqual ((int) kPla, (int) opcode, (label + L" " + TextEncoding::NarrowToWide (text)).c_str());
            Assert::IsTrue   (text.contains ("the start of POKE, a 6502 procedure called at program.lst line"), (label + L" " + TextEncoding::NarrowToWide (text)).c_str());
            CheckPlace       (rig, rig.kFile, call, label + L" at the call");

            //  A step there is by 6502 instruction, and after the procedure's
            //  return it is by line.
            rig.guest.rig.RunOk ("T");
            Assert::AreEqual (pc + 1, (int) rig.guest.rig.target.GetRegisters().pc, label.c_str());

            for (; steps < 100 && opcode != kRts; steps++)
            {
                rig.guest.rig.RunOk ("T");
                Assert::IsTrue (rig.guest.rig.target.TryPeek (rig.guest.rig.target.GetRegisters().pc, opcode), label.c_str());
            }

            rig.guest.rig.RunOk ("T");
            CheckPlace (rig, rig.kFile, call + 1, label + L" after its return");

            //  PEEK, with a step out of it.
            rig.guest.rig.RunOk ("T");
            text = PascalReplyText::DescribeStop (rig.guest.rig.LastStop());
            Assert::IsTrue (text.contains ("the start of PEEK"), (label + L" " + TextEncoding::NarrowToWide (text)).c_str());
            rig.guest.rig.RunOk ("RTS");
            CheckPlace (rig, rig.kFile, call + 2, label + L" after a step out");
            rig.Check  (system, { { "VALUE", "65" } });

            //  A step over passes the call.
            rig.RunTo (rig.FindLine ("POKE (768, VALUE)"));
            rig.guest.rig.RunOk ("P");
            CheckPlace (rig, rig.kFile, rig.FindLine ("COUNT := COUNT + 1"), label + L" after a step over");
        }
    }
};
