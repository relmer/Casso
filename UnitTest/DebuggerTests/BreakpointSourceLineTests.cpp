#include "Pch.h"

#include "Debugger/DebugFile.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/LineTable.h"
#include "HandlerTestRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointSourceLineTests
//
//  A breakpoint on a C source line. The line starts a statement at $20FA and
//  at $2101, with code in between at $20FD that is not a statement start; line
//  77 has no code and line 78 starts at $2105.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (BreakpointSourceLineTests)
    {
    public:

        static DebugFile MakeFile()
        {
            DebugFile  file;



            file.files    = { { .id = 0, .name = "calls.c" } };
            file.segments = { { .id = 0, .name = "ELF", .start = 0, .size = 0x10000 } };
            file.spans    = { { .id = 0, .segment = 0, .start = 0x2101, .size = 2 },
                              { .id = 1, .segment = 0, .start = 0x20FA, .size = 3 },
                              { .id = 2, .segment = 0, .start = 0x20FD, .size = 4 },
                              { .id = 3, .segment = 0, .start = 0x2105, .size = 4 } };
            file.lines    = { { .id = 0, .file = 0, .line = 76, .type = DebugLineType::External, .spans = { 0, 1 }, .isStatement = true },
                              { .id = 1, .file = 0, .line = 76, .type = DebugLineType::External, .spans = { 2 }, .isStatement = false },
                              { .id = 2, .file = 0, .line = 78, .type = DebugLineType::External, .spans = { 3 }, .isStatement = true } };
            return file;
        }



        TEST_METHOD (StatementRangesLeaveOutCodeThatStartsNoStatement)
        {
            LineTable                            table;
            std::vector<std::pair<Word, Word>>   ranges;



            table.Build (MakeFile());
            ranges = table.GetStatementRanges (0, 76);

            Assert::AreEqual ((size_t) 3, table.GetRanges (0, 76).size());
            Assert::AreEqual ((size_t) 2, ranges.size());
            Assert::AreEqual ((Word) 0x20FA, ranges[0].first, L"in address order");
            Assert::AreEqual ((Word) 0x2101, ranges[1].first);
        }


        //  lsa file:line lists the lines around one, cut at the file's ends.
        TEST_METHOD (LsaListsTheSourceAroundALine)
        {
            MachineHandlerRig<BreakpointHandlers>  rig;
            std::vector<std::string>               source;
            std::vector<std::string>               lines;



            for (int i = 1; i <= 12; i++)
            {
                source.push_back (std::format ("text {}", i));
            }

            (void) rig.session.ExecuteLine ("MODE WINDBG", CommandMode::AppleWin);
            (void) rig.RunFails ("lsa calls.c:3", "no debug file");

            rig.session.GetFiles().SetDebugFile (MakeFile(), L"C:\\Work\\calls.sys.elf");
            (void) rig.RunFails ("lsa calls.c:3", "no source text");

            rig.session.GetFiles().SetSourceTexts ({ { 0, source } });
            (void) rig.RunFails ("lsa other.c:3",  "no such file");
            (void) rig.RunFails ("lsa calls.c:13", "invalid line");

            lines = rig.RunOk ("lsa calls.c:3").text;
            Assert::AreEqual ((size_t) 8, lines.size());
            Assert::AreEqual (std::string (" 1: text 1"), lines.at (0));
            Assert::AreEqual (std::string (">3: text 3"), lines.at (2));
            Assert::AreEqual (std::string (" 8: text 8"), lines.at (7));

            lines = rig.RunOk ("lsa `calls.c:11`").text;
            Assert::AreEqual (std::string ("  6: text 6"),   lines.at (0));
            Assert::AreEqual (std::string (">11: text 11"),  lines.at (5));
            Assert::AreEqual (std::string (" 12: text 12"),  lines.back());
        }


        //  lsa alone lists the lines around the PC's, as lsa file:line does.
        //  SRC reports the PC's line and how steps go, with no list.
        TEST_METHOD (LsaAloneListsTheSourceAroundThePc)
        {
            MachineHandlerRig<BreakpointHandlers>  rig;
            std::vector<std::string>               source;
            std::vector<std::string>               around;
            std::vector<std::string>               lines;



            for (int i = 1; i <= 90; i++)
            {
                source.push_back (std::format ("text {}", i));
            }

            (void) rig.session.ExecuteLine ("MODE WINDBG", CommandMode::AppleWin);
            rig.Load (0x2105, { 0xEA }, 0x2105);
            (void) rig.RunFails ("lsa", "no debug file");

            rig.session.GetFiles().SetDebugFile (MakeFile(), L"C:\\Work\\calls.sys.elf");
            (void) rig.RunFails ("lsa", "no source text");

            rig.session.GetFiles().SetSourceTexts ({ { 0, source } });
            around = rig.RunOk ("lsa calls.c:78").text;
            lines  = rig.RunOk ("lsa").text;

            Assert::AreEqual ((size_t) 11, lines.size());
            Assert::AreEqual (std::string (" 73: text 73"), lines.front());
            Assert::AreEqual (std::string (">78: text 78"), lines.at (5));
            Assert::IsTrue   (around == lines, L"the list lsa calls.c:78 has");

            lines = rig.RunOk ("!src").text;
            Assert::AreEqual (std::string ("$2105 is calls.c line 78."), lines.at (0));

            rig.Load (0x0300, { 0xEA }, 0x0300);
            (void) rig.RunFails ("lsa", "no source line");
        }


        TEST_METHOD (ALineWithTwoStatementsIsOneBreakpointWithBothAddresses)
        {
            MachineHandlerRig<BreakpointHandlers>  rig;
            std::vector<std::string>               lines;



            rig.session.GetFiles().SetDebugFile (MakeFile(), L"C:\\Work\\calls.sys.elf");

            lines = rig.RunOk ("BP calls.c:76").text;

            Assert::AreEqual ((size_t) 1, lines.size());
            Assert::AreEqual (std::string ("Breakpoint #0 at $20FA, $2101, calls.c line 76."), lines.at (0), L"ascending, with the code that starts no statement left out");
            Assert::AreEqual ((size_t) 1, rig.session.GetBreakpoints().GetAll().size());
            Assert::AreEqual ((size_t) 1, rig.session.GetBreakpoints().GetAll()[0].moreAddresses.size());
        }


        TEST_METHOD (ASecondBreakpointOnTheSameLineIsAnError)
        {
            MachineHandlerRig<BreakpointHandlers>  rig;
            Reply                                  reply;



            rig.session.GetFiles().SetDebugFile (MakeFile(), L"C:\\Work\\calls.sys.elf");
            (void) rig.RunOk ("BP calls.c:76");

            reply = rig.RunFails ("BP calls.c:76", "breakpoint already set");

            Assert::IsTrue (reply.text.at (1).ends_with ("Skipped duplicate breakpoint: #0 at $20FA, $2101, calls.c line 76."), TextEncoding::NarrowToWide (reply.text.at (1)).c_str());
            Assert::AreEqual ((size_t) 1, rig.session.GetBreakpoints().GetAll().size());
        }


        TEST_METHOD (AnAddressAlreadySetIsLeftOutOfTheLineBreakpoint)
        {
            MachineHandlerRig<BreakpointHandlers>  rig;
            Reply                                  reply;



            rig.session.GetFiles().SetDebugFile (MakeFile(), L"C:\\Work\\calls.sys.elf");
            (void) rig.RunOk ("BP 20FA");

            reply = rig.RunOk ("BP calls.c:76");

            Assert::AreEqual ((size_t) 2, reply.text.size());
            Assert::AreEqual (std::string ("Breakpoint #1 at $2101, calls.c line 76."), reply.text.at (0));
            Assert::AreEqual (std::string ("$20FA is already set by breakpoint #0."), reply.text.at (1));
            Assert::AreEqual ((size_t) 2, rig.session.GetBreakpoints().GetAll().size());
            Assert::AreEqual ((size_t) 0, rig.session.GetBreakpoints().GetAll()[1].moreAddresses.size());
        }


        TEST_METHOD (ADifferentConditionIsNotADuplicate)
        {
            MachineHandlerRig<BreakpointHandlers>  rig;



            rig.session.GetFiles().SetDebugFile (MakeFile(), L"C:\\Work\\calls.sys.elf");
            (void) rig.RunOk ("BP calls.c:76");
            (void) rig.RunOk ("BP calls.c:76 IF A == 1");

            Assert::AreEqual ((size_t) 2, rig.session.GetBreakpoints().GetAll().size());
        }


        TEST_METHOD (TheReplyEchoesTheCondition)
        {
            MachineHandlerRig<BreakpointHandlers>  rig;
            std::vector<std::string>               lines;



            rig.session.GetFiles().SetDebugFile (MakeFile(), L"C:\\Work\\calls.sys.elf");

            lines = rig.RunOk ("BP calls.c:76 IF A == 1").text;

            Assert::AreEqual ((size_t) 1, lines.size());
            Assert::IsTrue   (lines.at (0).ends_with (" calls.c line 76 if A == 1."), TextEncoding::NarrowToWide (lines.at (0)).c_str());
        }


        TEST_METHOD (EditingToALineWithNoCodeSaysWhereTheBreakpointWent)
        {
            MachineHandlerRig<BreakpointHandlers>  rig;
            Reply                                  reply;



            rig.session.GetFiles().SetDebugFile (MakeFile(), L"C:\\Work\\calls.sys.elf");
            (void) rig.RunOk ("BP calls.c:76");

            reply = rig.RunOk ("BPEDIT 0 BP calls.c:77");

            Assert::AreEqual ((size_t) 1, rig.session.GetBreakpoints().GetAll().size());
            Assert::AreEqual ((Word) 0x2105, rig.session.GetBreakpoints().GetAll()[0].first);
            Assert::IsTrue   (reply.hasNotice);
            Assert::AreEqual (std::string ("Line 77 has no code, so the breakpoint was set on line 78."), reply.text.front());
        }


        TEST_METHOD (EditingToALineWithCodeHasNoNotice)
        {
            MachineHandlerRig<BreakpointHandlers>  rig;
            Reply                                  reply;



            rig.session.GetFiles().SetDebugFile (MakeFile(), L"C:\\Work\\calls.sys.elf");
            (void) rig.RunOk ("BP calls.c:78");

            reply = rig.RunOk ("BPEDIT 0 BP calls.c:76");

            Assert::IsFalse  (reply.hasNotice);
            Assert::AreEqual ((size_t) 1, rig.session.GetBreakpoints().GetAll()[0].moreAddresses.size(), L"the edit keeps both of line 76's addresses");
        }


        //  With lineCount lines read from the source file, 78 is its last line with
        //  code; with 0, the file could not be read.
        static void LoadWithSource (MachineHandlerRig<BreakpointHandlers> & rig, size_t lineCount)
        {
            rig.session.GetFiles().SetDebugFile (MakeFile(), L"C:\\Work\\calls.sys.elf");

            if (lineCount > 0)
            {
                rig.session.GetFiles().SetSourceTexts ({ { 0, std::vector<std::string> (lineCount) } });
            }
        }


        TEST_METHOD (ALineBeyondTheEndOfTheFileIsNotAValidLine)
        {
            MachineHandlerRig<BreakpointHandlers>  rig;
            Reply                                  reply;



            LoadWithSource (rig, 150);
            reply = rig.RunFails ("BP calls.c:200", "invalid line");

            Assert::AreEqual (std::string ("Line 200 is not a valid line in calls.c."), reply.error.detail);
            Assert::AreEqual ((size_t) 0, rig.session.GetBreakpoints().GetAll().size());
        }


        TEST_METHOD (ALineInTheFileAfterTheLastCodeIsPastTheLastGeneratedCode)
        {
            MachineHandlerRig<BreakpointHandlers>  rig;
            Reply                                  reply;



            LoadWithSource (rig, 150);
            reply = rig.RunFails ("BP calls.c:140", "no code");

            Assert::AreEqual (std::string ("Line 140 is past the last generated code in calls.c."), reply.error.detail);
        }


        TEST_METHOD (AFileThatCouldNotBeReadReportsAnyLineAfterTheCodeAsPastIt)
        {
            MachineHandlerRig<BreakpointHandlers>  rig;
            Reply                                  reply;



            LoadWithSource (rig, 0);
            reply = rig.RunFails ("BP calls.c:200", "no code");

            Assert::AreEqual (std::string ("Line 200 is past the last generated code in calls.c."), reply.error.detail);
        }


        TEST_METHOD (EditingToALineBeyondTheEndOfTheFileIsNotAValidLine)
        {
            MachineHandlerRig<BreakpointHandlers>  rig;
            Reply                                  reply;



            LoadWithSource (rig, 150);
            (void) rig.RunOk ("BP calls.c:76");
            reply = rig.RunFails ("BPEDIT 0 BP calls.c:200", "invalid line");

            Assert::AreEqual (std::string ("Line 200 is not a valid line in calls.c."), reply.error.detail);
        }


        TEST_METHOD (ALineAtTheEndOfTheFileWithNoCodeAfterItIsPastTheLastGeneratedCode)
        {
            MachineHandlerRig<BreakpointHandlers>  rig;
            Reply                                  reply;



            LoadWithSource (rig, 150);
            reply = rig.RunFails ("BP calls.c:150", "no code");

            Assert::AreEqual (std::string ("Line 150 is past the last generated code in calls.c."), reply.error.detail);
        }


        TEST_METHOD (BpWithSeveralAddressesIsOneBreakpointAtEach)
        {
            MachineHandlerRig<BreakpointHandlers>  rig;
            Breakpoint                             entry;



            rig.RunOk ("BP 0308 0300 0310");

            Assert::AreEqual ((size_t) 1, rig.session.GetBreakpoints().GetAll().size());

            entry = rig.session.GetBreakpoints().GetAll()[0];

            Assert::AreEqual ((Word) 0x0300, entry.first, L"the lowest");
            Assert::AreEqual ((size_t) 2, entry.moreAddresses.size());
            Assert::IsTrue   (rig.session.ShouldStopBefore (0x0308));
            Assert::IsTrue   (rig.session.ShouldStopBefore (0x0310));
            Assert::IsFalse  (rig.session.ShouldStopBefore (0x0304));
        }


        TEST_METHOD (SavingALineBreakpointWritesEveryAddressAndReplayingRestoresThem)
        {
            MachineHandlerRig<BreakpointHandlers>  rig;
            std::string                            script;
            Breakpoint                             entry;



            rig.session.GetFiles().SetDebugFile (MakeFile(), L"C:\\Work\\calls.sys.elf");
            (void) rig.RunOk ("BP calls.c:76");

            script = BreakpointHandlers::MakeScript (rig.session);

            Assert::IsTrue (script.find ("BP 20FA 2101\n") != std::string::npos, TextEncoding::NarrowToWide (script).c_str());

            (void) rig.RunOk ("BPC *");
            (void) rig.RunOk ("BP 20FA 2101");

            Assert::AreEqual ((size_t) 1, rig.session.GetBreakpoints().GetAll().size());

            entry = rig.session.GetBreakpoints().GetAll()[0];

            Assert::AreEqual ((Word) 0x20FA, entry.first);
            Assert::AreEqual ((size_t) 1, entry.moreAddresses.size());
            Assert::AreEqual ((Word) 0x2101, entry.moreAddresses[0]);
        }


        TEST_METHOD (ARangeCannotHaveMoreAddressesAfterIt)
        {
            MachineHandlerRig<BreakpointHandlers>  rig;



            Assert::IsTrue (rig.Run ("BP 0300:0310 0320").status != CommandStatus::Ok);
        }
    };
}
