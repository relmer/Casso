#include "Pch.h"

#include "ControllerRig.h"
#include "Core/TextEncoding.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Ui/Debugger/DebuggerViewState.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace BreakpointImportDialectTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ImportRig
    //
    //  Import from the breakpoints pane, run on a real session with no window.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class ImportRig : public ControllerRig
    {
    public:
        std::vector<std::string>  Import (const std::string & script)
        {
            files.WriteAllText (L"C:\\Work\\import.txt", script);
            return ImportFile ("C:\\Work\\import.txt");
        }

        std::vector<std::string>  ImportFile (const std::string & path)
        {
            BreakpointStep  step;

            step.kind = BreakpointStep::Kind::Import;
            step.path = path;
            return view.GetCommands().ExecuteBreakpointStep (controller.GetSession(), step);
        }

        std::vector<BreakpointInfo>  List()
        {
            BreakpointListData  list;

            BreakpointHandlers::ListAll (controller.GetSession(), list);
            return list.breakpoints;
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DialectTests
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DialectTests)
    {
    public:

        TEST_METHOD (WinDbgBreakpointsImportWithTheirStates)
        {
            ImportRig                    rig;
            std::vector<BreakpointInfo>  list;
            std::vector<std::string>     lines;



            lines = rig.Import ("bp 300\nba w1 400\nbd 1\n");
            list  = rig.List();

            Assert::AreEqual ((size_t) 2, list.size());
            Assert::AreEqual ((Word) 0x0300, list[0].address);
            Assert::IsTrue   (list[0].enabled);
            Assert::AreEqual ((Word) 0x0400, list[1].address);
            Assert::IsTrue   (list[1].access == WatchAccess::Write);
            Assert::IsFalse  (list[1].enabled, L"bd 1 disables the script's second breakpoint");
            Assert::IsTrue   (lines.back().find ("skipped") == std::string::npos);
        }


        TEST_METHOD (BpsavesClearAllLineIsNotCountedAsSkipped)
        {
            ImportRig                 rig;
            std::vector<std::string>  lines;



            lines = rig.Import ("BPC *\nbp 300\n");

            Assert::AreEqual ((size_t) 1, rig.List().size());
            Assert::IsTrue   (lines.back().find ("skipped") == std::string::npos);
        }



        //  A breakpoint the same as one already set is not added again, and
        //  the script's line that disables it is passed over, not skipped.
        TEST_METHOD (ImportingTheSameFileTwiceAddsNoCopies)
        {
            ImportRig                 rig;
            std::vector<std::string>  lines;



            rig.Import ("BPC *\nbp 300\nbp 310\nbpd 1\n");
            rig.Import ("bp 320\n");
            lines = rig.Import ("BPC *\nbp 300\nbp 310\nbpd 1\n");

            Assert::AreEqual ((size_t) 3, rig.List().size(), L"no copies");
            Assert::IsTrue   (rig.List()[1].enabled == false, L"the breakpoint the first load disabled");
            Assert::IsTrue   (lines.back().find ("skipped") == std::string::npos, TextEncoding::NarrowToWide (lines.back()).c_str());
        }



        TEST_METHOD (GSSquaredDataBreakpointIsNotReadAsAppleWinDisable)
        {
            ImportRig                    rig;
            std::vector<BreakpointInfo>  list;



            rig.Import ("bp 300\nbpd 400 r\n");
            list = rig.List();

            Assert::AreEqual ((size_t) 2, list.size(), L"bpd 400 r is GSSquared's read breakpoint");
            Assert::AreEqual ((Word) 0x0400, list[1].address);
            Assert::IsTrue   (list[1].access == WatchAccess::Read);
            Assert::IsTrue   (list[0].enabled);
        }


        TEST_METHOD (AModeLineSetsTheDialectOfTheLinesAfterIt)
        {
            ImportRig                    rig;
            std::vector<BreakpointInfo>  list;
            std::vector<std::string>     lines;



            lines = rig.Import ("MODE WINDBG\nbp 300\nbd 0\n");
            list  = rig.List();

            Assert::AreEqual ((size_t) 1, list.size());
            Assert::IsFalse  (list[0].enabled);
            Assert::IsTrue   (lines.back().find ("skipped") == std::string::npos, L"the MODE line is read, not skipped");
            Assert::IsTrue   (rig.controller.GetSession().GetMode() == CommandMode::AppleWin, L"the import leaves the console's dialect alone");
        }


        //  A script's numbers are its definition lines, so a line that adds
        //  nothing, as a breakpoint already set does, moves no later number
        //  onto another breakpoint.
        TEST_METHOD (ALineThatAddsNothingMovesNoLaterNumber)
        {
            ImportRig                    rig;
            std::vector<BreakpointInfo>  list;



            rig.Run ("BP 300");
            rig.Import ("BPC *\nBP 0300\nBP 0400\nBP 0500\nBPD 1\n");
            list = rig.List();

            Assert::AreEqual ((size_t) 3, list.size());
            Assert::AreEqual ((Word) 0x0400, list[1].address);
            Assert::IsFalse  (list[1].enabled, L"BPD 1 is the script's BP 0400");
            Assert::IsTrue   (list[2].enabled, L"and not BP 0500");
        }

        //  A number in an imported line too large for an int is no
        //  breakpoint's, rather than an exception.
        TEST_METHOD (AnOversizedNumberIsSkipped)
        {
            ImportRig                    rig;
            std::vector<BreakpointInfo>  list;



            rig.Import ("BP 300\nBPCHANGE 99999999999999999999 d\n");
            list = rig.List();

            Assert::AreEqual ((size_t) 1, list.size());
            Assert::IsTrue   (list[0].enabled, L"no breakpoint was changed");
        }



        //  The stops BPSAVE writes as a setting are turned on as BPLOAD turns
        //  them on, and are not counted as skipped.
        TEST_METHOD (SavedStopSettingsAreApplied)
        {
            ImportRig                 rig;
            DebugSession            & session = rig.controller.GetSession();
            std::vector<std::string>  lines;



            for (const char * line : { "BP 0300", "BRKUNINIT ON", "BRKUNSTABLE ON", "BPSAVE C:\\Work\\stops.txt", "BPC *", "BRKUNINIT OFF", "BRKUNSTABLE OFF" })
            {
                Assert::IsTrue (rig.Run (line).status == CommandStatus::Ok, TextEncoding::NarrowToWide (line).c_str());
            }

            Assert::IsFalse (session.GetStops().HasUnwrittenBreak());
            Assert::IsFalse (session.GetStops().HasUnstableBreak());

            lines = rig.ImportFile ("C:\\Work\\stops.txt");

            Assert::IsTrue   (session.GetStops().HasUnwrittenBreak());
            Assert::IsTrue   (session.GetStops().HasUnstableBreak());
            Assert::AreEqual ((size_t) 1, rig.List().size());
            Assert::IsTrue   (lines.back().find ("skipped") == std::string::npos, TextEncoding::NarrowToWide (lines.back()).c_str());
        }



        //  WinDbg's form of the line has a ! before it. The settings take no
        //  number, so BPD 1 is the script's second breakpoint.
        TEST_METHOD (AStopSettingTakesNoBreakpointNumber)
        {
            ImportRig                    rig;
            std::vector<BreakpointInfo>  list;



            rig.Import ("BP 0300\n!brkuninit on\nBP 0310\nBPD 1\n");
            list = rig.List();

            Assert::IsTrue   (rig.controller.GetSession().GetStops().HasUnwrittenBreak());
            Assert::AreEqual ((size_t) 2, list.size());
            Assert::IsTrue   (list[0].enabled);
            Assert::IsFalse  (list[1].enabled);
        }



        //  An import only adds stops, so OFF is a skipped line, as is the
        //  command with no setting.
        TEST_METHOD (AStopSettingTurnedOffIsSkipped)
        {
            ImportRig                 rig;
            std::vector<std::string>  lines;



            rig.Run ("BRKUNINIT ON");
            lines = rig.Import ("BP 0300\nBRKUNINIT OFF\nBRKUNINIT\n");

            Assert::IsTrue (rig.controller.GetSession().GetStops().HasUnwrittenBreak());
            Assert::IsTrue (lines.back().find ("skipped 2 lines ") != std::string::npos, TextEncoding::NarrowToWide (lines.back()).c_str());
        }
    };
}
