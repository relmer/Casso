#include "Pch.h"

#include "HandlerTestRig.h"
#include "Debugger/DebugSessionView.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Ui/Debugger/AutoWatchBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CAutoWatchTests
//
//  The Auto rows of a stop in a C function with line info: the parameters and
//  locals the current source line mentions, then those the previous
//  statement changed. The function is `count` with the locals `i` and `sum`,
//  and its source line 7 is `sum += i;`.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (CAutoWatchTests)
    {
    public:

        static constexpr int       kFile = 0;
        static constexpr uint32_t  kLine = 7;
        static constexpr Word      kPc   = 0x0300;


        struct Rig
        {
            HandlerRig<BreakpointHandlers>  handlers;
            AutoWatchBuilder                builder;
            DebuggerViewSnapshot            snapshot;

            Rig()
            {
                handlers.session.GetFiles().SetSourceTexts ({ { kFile, { "int count (void)", "{", "", "", "", "", "    sum += i;", "}" } } });
            }

            //  A stop at the cycle: the frame at line `line`, and each local's value.
            void  Stop (uint64_t cycle, uint32_t line, int function, const std::vector<std::pair<const char *, const char *>> & locals)
            {
                CFrame  frame;



                handlers.target.cycleCount = cycle;
                snapshot                   = DebuggerViewSnapshot();
                snapshot.pc                = kPc;
                frame.pc                   = kPc;
                frame.file                 = kFile;
                frame.line                 = line;
                frame.function             = function;
                snapshot.cFrames           = { frame };

                for (const auto & [name, value] : locals)
                {
                    CWatchRow  row;

                    row.name  = name;
                    row.path  = name;
                    row.value = value;
                    snapshot.cLocals.push_back (row);
                }

                snapshot.autoWatches = { { "R:A", "A", "00" } };
                builder.BuildCAutoWatches (handlers.session, snapshot);
            }

            std::string  GetText()
            {
                std::string  text;



                for (const DebuggerViewSnapshot::AutoWatchLine & line : snapshot.autoWatches)
                {
                    text += std::format ("{}{}={} ", line.isPrevious ? "*" : "", line.label, line.value);
                }

                return text;
            }
        };


        //  The identifiers of a line leave out what is not a variable.
        TEST_METHOD (TheIdentifiersOfALineAreItsNamesAndNotMembersLiteralsOrComments)
        {
            std::set<std::string>  names = AutoWatchBuilder::GetIdentifiers ("sum += p->x + q.y + arr[i] + f (\"str\", 'c') /* gone */ + 0x1F; // end");



            Assert::IsTrue  (names.contains ("sum"));
            Assert::IsTrue  (names.contains ("p"));
            Assert::IsTrue  (names.contains ("q"));
            Assert::IsTrue  (names.contains ("arr"));
            Assert::IsTrue  (names.contains ("i"));
            Assert::IsFalse (names.contains ("x"),    L"a member after ->");
            Assert::IsFalse (names.contains ("y"),    L"a member after .");
            Assert::IsFalse (names.contains ("str"),  L"a string");
            Assert::IsFalse (names.contains ("gone"), L"a comment");
            Assert::IsFalse (names.contains ("end"),  L"a comment");
            Assert::IsFalse (names.contains ("x1F"),  L"a number");
        }


        //  The locals the line mentions are listed, in the locals' order, and
        //  replace the assembly rows.
        TEST_METHOD (AutoListsTheLocalsTheLineMentions)
        {
            Rig  rig;



            rig.Stop (100, kLine, 3, { { "i", "2" }, { "sum", "1" }, { "other", "9" } });

            Assert::AreEqual (std::string ("i=2 sum=1 "), rig.GetText());
        }


        //  A local the previous statement changed is listed after, marked
        //  previous, though the line does not mention it; one that did not
        //  change is not.
        TEST_METHOD (AutoAlsoListsTheLocalsThePreviousStatementChanged)
        {
            Rig  rig;



            rig.Stop (100, kLine, 3, { { "i", "2" }, { "sum", "1" }, { "other", "9" }, { "same", "4" } });
            rig.Stop (110, kLine, 3, { { "i", "2" }, { "sum", "3" }, { "other", "8" }, { "same", "4" } });

            Assert::AreEqual (std::string ("i=2 sum=3 *other=8 "), rig.GetText());
        }


        //  A rebuild at the same stop does not make the comparison to itself.
        TEST_METHOD (ARebuildAtTheSameStopKeepsThePreviousStopsValues)
        {
            Rig  rig;



            rig.Stop (100, kLine, 3, { { "i", "2" }, { "other", "9" } });
            rig.Stop (110, kLine, 3, { { "i", "2" }, { "other", "8" } });
            rig.Stop (110, kLine, 3, { { "i", "2" }, { "other", "8" } });

            Assert::AreEqual (std::string ("i=2 *other=8 "), rig.GetText());
        }


        //  Values from another function are not compared.
        TEST_METHOD (APreviousStopInAnotherFunctionIsNotCompared)
        {
            Rig  rig;



            rig.Stop (100, kLine, 3, { { "i", "2" }, { "other", "9" } });
            rig.Stop (110, kLine, 4, { { "i", "2" }, { "other", "8" } });

            Assert::AreEqual (std::string ("i=2 "), rig.GetText());
        }


        //  A stop outside a C function with line info keeps the assembly rows.
        TEST_METHOD (AStopOutsideCCodeKeepsTheAssemblyRows)
        {
            Rig  rig;



            rig.Stop (100, kLine, 3, { { "i", "2" } });
            rig.snapshot.cFrames.clear();
            rig.snapshot.autoWatches = { { "R:A", "A", "00" } };
            rig.builder.BuildCAutoWatches (rig.handlers.session, rig.snapshot);

            Assert::AreEqual (std::string ("A=00 "), rig.GetText());

            rig.Stop (110, 0, 3, { { "i", "2" } });
            Assert::AreEqual (std::string ("A=00 "), rig.GetText(), L"a frame with no line");
        }


        //  The window builds its panes from a copy of the session's tables, so
        //  the source text its Auto rows read has to be in the copy.
        TEST_METHOD (TheSourceTextIsInTheViewTheWindowBuildsFrom)
        {
            HandlerRig<BreakpointHandlers>   live;
            HandlerRig<BreakpointHandlers>   viewed;
            DebugSessionView                 view;
            std::string                      text;



            live.session.GetFiles().SetDebugFile (DebugFile(), L"C:\\Work\\prog.elf");
            live.session.GetFiles().SetSourceTexts ({ { kFile, { "int count (void)", "{" } } });
            live.session.TakeView (view);
            viewed.session.InstallView (view);

            Assert::IsTrue   (viewed.session.GetFiles().TryGetSourceText (kFile, 2, text));
            Assert::AreEqual (std::string ("{"), text);
        }
    };
}
