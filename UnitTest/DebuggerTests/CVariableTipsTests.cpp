#include "Pch.h"

#include "Debugger/CDebug/CDebugInfo.h"
#include "Ui/Debugger/CVariableTips.h"
#include "Ui/Debugger/SourceLineText.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CVariableTipsTests
//
//  The tip over a variable in a source line. The program has main at lines
//  100-120 with the local p, and sumTo at lines 50-60 with the local total.
//  The call stack, innermost first, is sumTo then main.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (CVariableTipsTests)
    {
    public:

        static constexpr int  kFile = 2;


        static DebuggerViewSnapshot MakeSnapshot (bool hasSumToFrame = true)
        {
            DebuggerViewSnapshot         snapshot;
            std::shared_ptr<CDebugInfo>  info     = std::make_shared<CDebugInfo>();
            auto                         lines    = std::make_shared<std::map<std::pair<int, int>, Word>>();
            CFrame                       sumTo;
            CFrame                       main;



            info->functions = { { .name = "main",  .ranges = { { 0x2100, 0x2200 } } },
                                { .name = "sumTo", .ranges = { { 0x2000, 0x2100 } } } };
            info->variables = { { .name = "p",     .scope = CVariableScope::Local },
                                { .name = "total", .scope = CVariableScope::Local },
                                { .name = "bounces", .scope = CVariableScope::Global } };

            (*lines)[{ kFile, 50 }]  = 0x2000;
            (*lines)[{ kFile, 52 }]  = 0x2010;
            (*lines)[{ kFile, 100 }] = 0x2100;
            (*lines)[{ kFile, 115 }] = 0x21DC;

            snapshot.source.emplace();
            snapshot.source->lineAddresses = lines;
            snapshot.cInfo                 = info;

            sumTo.function = 1;
            main.function  = 0;

            if (hasSumToFrame)
            {
                snapshot.cFrames    = { sumTo, main };
                snapshot.cFrameTips = { { { "total", "int total = 3" } }, { { "p", "struct point p = $0300\n    x = 1" } } };
            }
            else
            {
                snapshot.cFrames    = { main };
                snapshot.cFrameTips = { { { "p", "struct point p = $0300\n    x = 1" } } };
            }

            snapshot.cTips = { { "bounces", "unsigned int bounces = 7" } };
            return snapshot;
        }


        TEST_METHOD (ALocalOfAnOuterFrameHasATipWhileTheInnerFrameIsSelected)
        {
            DebuggerViewSnapshot  snapshot = MakeSnapshot();



            Assert::AreEqual (std::string ("struct point p = $0300\n    x = 1"), CVariableTips::GetTip (snapshot, kFile, 115, "p"));
        }


        //  A source row of a disassembly view has the line's text in a cell, with
        //  the line number before it.
        TEST_METHOD (ASourceRowsCellHasTheTipOfTheWordUnderTheCharacter)
        {
            DebuggerViewSnapshot  snapshot = MakeSnapshot();
            std::wstring          cell     = L"  115  move (p, 3);";
            int                   atP      = (int) cell.find (L"p,");
            int                   atMove   = (int) cell.find (L"move");



            Assert::AreEqual (std::string ("struct point p = $0300\n    x = 1"), CVariableTips::GetCellTip (snapshot, kFile, 115, cell, atP));
            Assert::AreEqual (std::string(), CVariableTips::GetCellTip (snapshot, kFile, 115, cell, atMove), L"a function's name is no variable");
            Assert::AreEqual (std::string(), CVariableTips::GetCellTip (snapshot, kFile, 115, cell, 2),      L"the line number");
        }


        //  A member has the tip of its path, over the member's name.
        TEST_METHOD (AMemberHasTheTipOfItsPath)
        {
            DebuggerViewSnapshot  snapshot = MakeSnapshot();
            std::wstring          cell     = L"  115  p->x = p.y + 1;";
            int                   atX      = (int) cell.find (L"x =");
            int                   atY      = (int) cell.find (L"y +");



            snapshot.cFrameTips[1]["p->x"] = "uint8_t p->x = 1";
            snapshot.cFrameTips[1]["p.y"]  = "uint8_t p.y = 2";

            Assert::AreEqual (std::string ("uint8_t p->x = 1"), CVariableTips::GetCellTip (snapshot, kFile, 115, cell, atX));
            Assert::AreEqual (std::string ("uint8_t p.y = 2"),  CVariableTips::GetCellTip (snapshot, kFile, 115, cell, atY));
        }


        //  The expression is the identifier and what members it follows.
        TEST_METHOD (TheExpressionAtACharacterIsTheChainOfMembers)
        {
            std::wstring  line = L"a[2].x = p->next->x + foo().y + 1.5;";



            Assert::AreEqual (std::wstring (L"a[2].x"),      SourceLineText::GetCExpressionAt (line, (int) line.find (L"x =")));
            Assert::AreEqual (std::wstring (L"a"),           SourceLineText::GetCExpressionAt (line, 0));
            Assert::AreEqual (std::wstring (L"p->next->x"),  SourceLineText::GetCExpressionAt (line, (int) line.find (L"x +")));
            Assert::AreEqual (std::wstring (L"p->next"),     SourceLineText::GetCExpressionAt (line, (int) line.find (L"next")));
            Assert::AreEqual (std::wstring(),                SourceLineText::GetCExpressionAt (line, (int) line.find (L"y +")), L"after a call");
            Assert::AreEqual (std::wstring(),                SourceLineText::GetCExpressionAt (line, (int) line.find (L"5;")),  L"a number");
            Assert::AreEqual (std::wstring(),                SourceLineText::GetCExpressionAt (L"x = 1; // p->x", 12), L"a comment");
            Assert::AreEqual (std::wstring (L"p"),           SourceLineText::GetCExpressionAt (L"p->x", 1), L"just past the identifier");
        }


        TEST_METHOD (ASourceRowsCellHasNoTipWithNoCInfo)
        {
            DebuggerViewSnapshot  snapshot = MakeSnapshot();
            std::wstring          cell     = L"  115  move (p, 3);";



            snapshot.cInfo.reset();

            Assert::AreEqual (std::string(), CVariableTips::GetCellTip (snapshot, kFile, 115, cell, (int) cell.find (L"p,")));
        }


        TEST_METHOD (TheSelectedFrameIsReadWhenItContainsTheLine)
        {
            DebuggerViewSnapshot  snapshot = MakeSnapshot();



            snapshot.cFrame = 1;

            Assert::AreEqual (std::string ("struct point p = $0300\n    x = 1"), CVariableTips::GetTip (snapshot, kFile, 115, "p"));
            Assert::AreEqual (std::string ("int total = 3"),                    CVariableTips::GetTip (snapshot, kFile, 52, "total"));
        }


        TEST_METHOD (ALocalWithNoFrameHasNoTip)
        {
            DebuggerViewSnapshot  snapshot = MakeSnapshot (false);



            Assert::AreEqual (std::string(), CVariableTips::GetTip (snapshot, kFile, 52, "total"));
        }


        TEST_METHOD (AGlobalHasATipOnAnyLine)
        {
            DebuggerViewSnapshot  snapshot = MakeSnapshot();



            Assert::AreEqual (std::string ("unsigned int bounces = 7"), CVariableTips::GetTip (snapshot, kFile, 52, "bounces"));
        }


        TEST_METHOD (AWordThatIsNoVariableHasNoTip)
        {
            DebuggerViewSnapshot  snapshot = MakeSnapshot();



            Assert::AreEqual (std::string(), CVariableTips::GetTip (snapshot, kFile, 115, "move"));
        }


        TEST_METHOD (ALineWithoutCodeBelongsToTheNextLineWithCode)
        {
            DebuggerViewSnapshot  snapshot = MakeSnapshot();



            Assert::AreEqual (1, CVariableTips::FindFunctionOfLine (snapshot, kFile, 51));
            Assert::AreEqual (0, CVariableTips::FindFunctionOfLine (snapshot, kFile, 110));
            Assert::AreEqual (-1, CVariableTips::FindFunctionOfLine (snapshot, kFile, 130));
        }
    };
}
