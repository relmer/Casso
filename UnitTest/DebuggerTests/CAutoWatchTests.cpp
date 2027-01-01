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
//  The Auto rows of a stop in a C function with line info: the variables and
//  members the current source line reads or writes, then what the statement
//  above it assigned. The function is `count` with the locals `i`, `sum` and
//  `other`.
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

            //  The source lines of the file, from line 1.
            explicit Rig (const std::vector<std::string> & lines)
            {
                handlers.session.GetFiles().SetSourceTexts ({ { kFile, lines } });
            }

            //  A stop at the line, with each local's value, and the rows under
            //  the last local.
            void  Stop (uint32_t line, const std::vector<std::pair<const char *, const char *>> & locals, Word pc = kPc,
                        const std::vector<CWatchRow> & children = {})
            {
                CFrame  frame;



                snapshot         = DebuggerViewSnapshot();
                snapshot.pc      = pc;
                frame.pc         = pc;
                frame.file       = kFile;
                frame.line       = line;
                frame.function   = 3;
                snapshot.cFrames = { frame };

                for (const auto & [name, value] : locals)
                {
                    CWatchRow  row;

                    row.name  = name;
                    row.path  = name;
                    row.value = value;
                    snapshot.cLocals.push_back (row);
                }

                snapshot.cLocals.insert (snapshot.cLocals.end(), children.begin(), children.end());
                snapshot.autoWatches = { { "R:A", "A", "00" } };
                builder.BuildCAutoWatches (handlers.session, snapshot);
            }

            std::string  GetText()
            {
                std::string  text;



                for (const DebuggerViewSnapshot::CAutoWatch & watch : snapshot.cAutoWatches)
                {
                    text += std::format ("{}{}={} ", watch.isPrevious ? "*" : "", watch.key, watch.rows[0].value);
                }

                return text;
            }
        };


        static std::string  GetReferenceText (const std::string & text)
        {
            std::string  out;



            for (const AutoWatchBuilder::Reference & reference : AutoWatchBuilder::GetReferences (text))
            {
                out += reference.text + "|";
            }

            return out;
        }


        static std::string  GetAssignedText (const std::string & text)
        {
            std::string  out;



            for (const AutoWatchBuilder::Reference & reference : AutoWatchBuilder::GetAssigned (text))
            {
                out += reference.text + "|";
            }

            return out;
        }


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


        //  A member expression is one reference, a subscript's variables follow
        //  the reference it is in, a called name is no reference, and literals,
        //  numbers and comments are passed over.
        TEST_METHOD (TheReferencesOfALineAreVariablesAndMemberExpressions)
        {
            Assert::AreEqual (std::string ("p->x|q.y|"),                GetReferenceText ("p->x = q.y;"));
            Assert::AreEqual (std::string ("return|a[2]|"),            GetReferenceText ("return a[2];"));
            Assert::AreEqual (std::string ("a[i]|i|x|b|"),             GetReferenceText ("a[i] = f (x, \"s t\") + b; // c d"));
            Assert::AreEqual (std::string ("p|x|"),                    GetReferenceText ("p->f (x);"), L"a member that is called is no reference, and its variable is one");
            Assert::AreEqual (std::string ("uint8_t|nx|p->x|dx|"),     GetReferenceText ("uint8_t nx = p->x + dx;"));
            Assert::AreEqual (std::string ("n|"),                      GetReferenceText ("n + 0x1F /* m */;"));
            Assert::AreEqual (std::string ("s.a[1].b|"),               GetReferenceText ("s.a[1].b;"));
        }


        //  What a line assigns is left of `=` or of a compound assignment, and
        //  an operand of ++ or --; a comparison, a string and a comment assign
        //  nothing.
        TEST_METHOD (TheAssignedReferencesAreTheTargetsOfAssignmentsAndIncrements)
        {
            Assert::AreEqual (std::string ("p->x|"),     GetAssignedText ("p->x = nx;"));
            Assert::AreEqual (std::string ("ny|"),       GetAssignedText ("uint8_t ny = p->y + dy;"));
            Assert::AreEqual (std::string ("sum|"),      GetAssignedText ("sum += i;"));
            Assert::AreEqual (std::string ("x|"),        GetAssignedText ("x <<= 2;"));
            Assert::AreEqual (std::string ("x|"),        GetAssignedText ("x = y * z;"));
            Assert::AreEqual (std::string ("a[i]|"),     GetAssignedText ("a[i] = 1;"));
            Assert::AreEqual (std::string ("*p|"),       GetAssignedText ("*p = 3;"), L"a dereference is part of the target");
            Assert::AreEqual (std::string ("count|"),    GetAssignedText ("++count;"));
            Assert::AreEqual (std::string ("count|"),    GetAssignedText ("count++;"));
            Assert::AreEqual (std::string ("i|"),        GetAssignedText ("--i;"));
            Assert::AreEqual (std::string ("i|"),        GetAssignedText ("i--;"));
            Assert::AreEqual (std::string ("i|i|"),      GetAssignedText ("for (i = 0; i < 3; i++)"));
            Assert::AreEqual (std::string ("p->y|"),     GetAssignedText ("p->y = ny; // x = 3"));
            Assert::AreEqual (std::string ("s|"),        GetAssignedText ("s = \"a = b\";"));
            Assert::AreEqual (std::string ("x|"),        GetAssignedText ("f (x = 3);"));
            Assert::AreEqual (std::string(),             GetAssignedText ("if (a == b && c <= d && e != f && g >= h)"));
        }


        //  The variables the line reads or writes are listed, in the order the
        //  line has them, and replace the assembly rows.
        TEST_METHOD (AutoListsTheVariablesTheLineMentionsInLineOrder)
        {
            Rig  rig;



            rig.Stop (kLine, { { "i", "2" }, { "sum", "1" }, { "other", "9" } });

            Assert::AreEqual (std::string ("sum=1 i=2 "), rig.GetText());
        }


        //  A variable the statement above the line assigned is listed after
        //  the line's, marked previous, though the line does not mention it.
        TEST_METHOD (AutoAlsoListsWhatThePreviousStatementAssigned)
        {
            Rig  rig ({ "int count (void)", "{", "    other = i;", "    sum += i;", "}" });



            rig.Stop (4, { { "i", "2" }, { "sum", "1" }, { "other", "9" } });

            Assert::AreEqual (std::string ("sum=1 i=2 *other=9 "), rig.GetText());
        }


        //  What the statement above only read is not listed, and neither is an
        //  assignment to a name that is no variable of the frame.
        TEST_METHOD (AutoLeavesOutWhatThePreviousStatementOnlyRead)
        {
            Rig  rig ({ "int count (void)", "{", "    x = other;", "    sum += i;", "}" });



            rig.Stop (4, { { "i", "2" }, { "sum", "1" }, { "other", "9" } });

            Assert::AreEqual (std::string ("sum=1 i=2 "), rig.GetText());
        }


        //  A variable on both lines is listed once, as the line's.
        TEST_METHOD (AVariableOnBothLinesIsListedOnceUnmarked)
        {
            Rig  rig ({ "int count (void)", "{", "    i = 5;", "    sum += i;", "}" });



            rig.Stop (4, { { "i", "2" }, { "sum", "1" } });

            Assert::AreEqual (std::string ("sum=1 i=2 "), rig.GetText());
        }


        //  The statement above is the nearest line with code: blank lines,
        //  comments and an indented brace are passed over.
        TEST_METHOD (ThePreviousStatementSkipsBlankCommentAndBraceLines)
        {
            Rig  rig ({ "int count (void)", "{", "    other = 4;", "", "    // note", "    }", "    sum += i;", "}" });



            rig.Stop (7, { { "i", "2" }, { "sum", "1" }, { "other", "9" } });

            Assert::AreEqual (std::string ("sum=1 i=2 *other=9 "), rig.GetText());
        }


        //  A brace in the first column is the edge of the function, so the
        //  statements of the function above are not the previous statement.
        TEST_METHOD (ThePreviousStatementStopsAtTheFunctionEdge)
        {
            Rig  rig ({ "int f (void)", "{", "    other = 4;", "}", "", "int g (void)", "{", "    sum += i;" });



            rig.Stop (8, { { "i", "2" }, { "sum", "1" }, { "other", "9" } });

            Assert::AreEqual (std::string ("sum=1 i=2 "), rig.GetText());
        }


        //  Stepping from the body of the inner loop of calls.c back to its
        //  header: the statement that ran is the body, which assigns gGrid,
        //  so `r` on the line above the header is not marked.
        TEST_METHOD (AStepBackToALoopHeaderMarksWhatTheBodyAssigned)
        {
            Rig  rig ({ "void main (void)",
                        "{",
                        "        for (uint8_t r = 0; r < 3; ++r)",
                        "        {",
                        "            for (uint8_t col = 0; col < 4; ++col)",
                        "            {",
                        "                gGrid[r][col] = op (r, col);",
                        "            }",
                        "        }",
                        "}" });



            rig.Stop (7, { { "r", "0" }, { "col", "0" } }, 0x0310);
            rig.Stop (5, { { "r", "0" }, { "col", "0" } }, 0x0320);

            Assert::AreEqual (std::string ("col=0 "), rig.GetText());

            rig.Stop (5, { { "r", "0" }, { "col", "1" } }, 0x0320);
            Assert::AreEqual (std::string ("col=1 "), rig.GetText(), L"the same stop again");
        }


        //  A member the statement above assigned lists the variable it is in,
        //  marked, with no row for the member itself.
        TEST_METHOD (AnAssignedMemberListsItsVariable)
        {
            Rig  rig ({ "int count (void)", "{", "    p->x = 4;", "    sum += i;", "}" });



            rig.Stop (4, { { "i", "2" }, { "sum", "1" }, { "p", "$0FF0" } });

            Assert::AreEqual (std::string ("sum=1 i=2 *p=$0FF0 "), rig.GetText());
        }


        //  The rows on the path to an assigned element are the ones marked,
        //  and their siblings are not.
        TEST_METHOD (TheRowsDownToTheAssignedElementAreMarked)
        {
            Rig  rig ({ "int count (void)", "{", "    a[i][j] = 4;", "    sum += i;", "}" });



            std::vector<CWatchRow>  children = { { .path = "a[0]",    .name = "[0]", .depth = 1 },
                                                 { .path = "a[0][0]", .name = "[0]", .depth = 2 },
                                                 { .path = "a[0][1]", .name = "[1]", .depth = 2 },
                                                 { .path = "a[1]",    .name = "[1]", .depth = 1 } };



            rig.Stop (3, { { "i", "0" }, { "j", "1" }, { "sum", "1" }, { "a", "{...}" } }, 0x0310, children);
            rig.Stop (4, { { "i", "0" }, { "j", "1" }, { "sum", "1" }, { "a", "{...}" } }, 0x0320, children);

            Assert::AreEqual (std::string ("sum=1 i=0 *a={...} "), rig.GetText());
            Assert::IsTrue   ((std::set<std::string> { "a", "a[0]", "a[0][1]" }) == rig.snapshot.cAutoWatches.back().assignedPaths);
        }


        //  A subscript that is not a number is replaced by its value, and one
        //  whose value is not known or not an integer is left as it is.
        TEST_METHOD (ASubscriptIsReplacedByItsValue)
        {
            AutoWatchBuilder::IndexFn  getIndex = [] (const std::string & expression, std::string & value)
            {
                value = expression == "r"   ? "0"
                      : expression == "col" ? "1"
                      : expression == "ch"  ? "65 'A'"
                      : expression == "p"   ? "$0FF0"
                      :                       "";
                return !value.empty();
            };



            Assert::AreEqual (std::string ("gGrid[0][1]"), AutoWatchBuilder::ResolveSubscripts ("gGrid[r][col]", getIndex));
            Assert::AreEqual (std::string ("a[2].b[65]"),  AutoWatchBuilder::ResolveSubscripts ("a[2].b[ch]",    getIndex));
            Assert::AreEqual (std::string ("a[p]"),        AutoWatchBuilder::ResolveSubscripts ("a[p]",          getIndex), L"not an integer");
            Assert::AreEqual (std::string ("a[n]"),        AutoWatchBuilder::ResolveSubscripts ("a[n]",          getIndex), L"not known");
            Assert::AreEqual (std::string ("a[r + 1]"),    AutoWatchBuilder::ResolveSubscripts ("a[r + 1]",      getIndex));
        }


        //  The element the statement above assigned is the one its subscripts
        //  selected when it ran, though they have moved on since.
        TEST_METHOD (TheAssignedElementIsTheOneTheStatementWrote)
        {
            Rig  rig ({ "int count (void)", "{", "    a[i] = 4;", "    i++;", "}" });



            rig.Stop (3, { { "i", "0" }, { "a", "{4, 0}" } }, 0x0310);
            rig.Stop (4, { { "i", "1" }, { "a", "{4, 0}" } }, 0x0320);

            Assert::AreEqual ((size_t) 1,           rig.builder.GetPreviousAssigned().size());
            Assert::AreEqual (std::string ("a[0]"), rig.builder.GetPreviousAssigned()[0].text, L"i was 0 when the statement ran");
        }


        //  A stop outside a C function with line info has no C rows, and one in
        //  a function has the instruction's too.
        TEST_METHOD (AStopOutsideCCodeHasNoCRows)
        {
            Rig  rig;



            rig.Stop (kLine, { { "i", "2" } });
            Assert::IsTrue   (rig.snapshot.isAtSourceLine);
            Assert::AreEqual (std::string ("R:A"), rig.snapshot.autoWatches.front().key);

            rig.snapshot.isAtSourceLine = false;
            rig.snapshot.cFrames.clear();
            rig.snapshot.cAutoWatches.clear();
            rig.builder.BuildCAutoWatches (rig.handlers.session, rig.snapshot);

            Assert::IsFalse  (rig.snapshot.isAtSourceLine);
            Assert::AreEqual (std::string(), rig.GetText());

            rig.Stop (0, { { "i", "2" } });
            Assert::IsFalse  (rig.snapshot.isAtSourceLine, L"a frame with no line");
            Assert::AreEqual (std::string(), rig.GetText());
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
