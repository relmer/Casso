#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Ui/Debugger/BreakpointDefinitionCheck.h"

#include "CppUnitTest.h"
#include "Ui/Debugger/DebuggerActions.h"
#include "Ui/Debugger/BreakpointActions.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointDefinitionCheckTests
//
//  The breakpoint dialog's check before it closes: a definition that parses
//  and is in range passes, and a bad one returns a reason.
//
////////////////////////////////////////////////////////////////////////////////

namespace BreakpointDefinitionCheckTests
{
    static DebuggerViewSnapshot MakeSnapshot()
    {
        DebuggerViewSnapshot                                   snapshot;
        DebuggerViewSnapshot::BreakpointLine                   bp;
        std::shared_ptr<DebuggerViewSnapshot::SymbolsState>    symbols = std::make_shared<DebuggerViewSnapshot::SymbolsState>();



        bp.id                = 2;
        bp.address           = 0xC283;
        bp.info.id           = 2;
        bp.info.kind         = BreakpointKind::Address;
        bp.info.address      = 0xC283;
        bp.info.last         = 0xC283;
        snapshot.breakpoints = { bp };

        symbols->symbols.push_back ({ "COUT", 0xFDED });
        snapshot.symbols = symbols;
        return snapshot;
    }



    //  A program with the global `bounces` and the global pointer `b` to a
    //  struct with the members x and y.
    static std::shared_ptr<const CDebugInfo> MakeCInfo()
    {
        std::shared_ptr<CDebugInfo>  info     = std::make_shared<CDebugInfo>();
        CType                        uintType = { .kind = CType::Kind::Base, .name = "unsigned int", .byteSize = 2, .encoding = CBaseEncoding::Unsigned };
        CType                        ballType = { .kind = CType::Kind::Struct, .name = "ball", .byteSize = 4 };
        CType                        ptrType  = { .kind = CType::Kind::Pointer, .byteSize = 2 };
        CVariable                    bounces  = { .name = "bounces", .type = 0, .unit = 0, .scope = CVariableScope::Global };
        CVariable                    b        = { .name = "b",       .type = 2, .unit = 0, .scope = CVariableScope::Global };



        ballType.members = { { "x", 0, 0 }, { "y", 0, 2 } };
        ptrType.target   = 1;
        info->types      = { uintType, ballType, ptrType };
        info->files      = { "bounce.c" };
        info->units.push_back ({ .name = "bounce.c", .file = 0 });
        info->variables  = { bounces, b };
        return info;
    }



    TEST_CLASS (BreakpointDefinitionCheckTests)
    {
    public:
        using Type = BreakpointDefinition::Type;

        //  Good definitions of each kind pass, with symbols, flags and the
        //  memory breakpoint's ACCESS and VALUE in their conditions.
        TEST_METHOD (GoodDefinitionsPass)
        {
            DebuggerViewSnapshot  snapshot = MakeSnapshot();



            for (const BreakpointDefinition & definition : std::vector<BreakpointDefinition>
                 {
                     { Type::Execute,       false, false, "COUT" },
                     { Type::Execute,       false, false, "C283", "", "A == 1" },
                     { Type::ReadWrite,     false, false, "300:3FF", "", "ACCESS == 300" },
                     { Type::Value,         false, false, "300:30F", "41", "VALUE == 41" },
                     { Type::Brk,           false, false, "", "", "P.C" },
                     { Type::BasicLine,     false, false, "100" },
                     { Type::BasicVariable, false, false, "D(3,4)" },
                     { Type::VideoLine,     false, false, "64:6B" },
                     { Type::Beam,          false, false, "64", "1A" },
                     { Type::Beam,          false, false, "VBL" },
                     { Type::Condition,     false, false, "", "", "*FB == 0" },
                 })
            {
                Assert::AreEqual (std::string(), BreakpointDefinitionCheck::GetError (definition, snapshot, std::nullopt),
                                  TextEncoding::NarrowToWide (BreakpointActions::GetBreakpointEcho (definition)).c_str());
            }
        }



        TEST_METHOD (ANumberPastThirtyTwoBitsIsNotACondition)
        {
            DebuggerViewSnapshot  snapshot = MakeSnapshot();



            Assert::AreEqual (std::string(), BreakpointDefinitionCheck::GetConditionError ("A < $10", snapshot));
            Assert::IsFalse (BreakpointDefinitionCheck::GetConditionError ("A < 88888888888888888888", snapshot).empty());
        }



        //  A source line breakpoint's file is one of the debug file's.
        TEST_METHOD (ASourceLineNeedsAFileOfTheDebugFile)
        {
            DebuggerViewSnapshot  snapshot   = MakeSnapshot();
            BreakpointDefinition  definition;



            snapshot.source.emplace();
            snapshot.source->debugFilePath = L"C:\\build\\calls.sys.elf";
            snapshot.source->files = { { .id = 0, .name = "calls.c" } };
            definition.type        = Type::SourceLine;
            definition.address     = "78";
            definition.file        = "calls.c";

            Assert::AreEqual (std::string(), BreakpointDefinitionCheck::GetError (definition, snapshot, std::nullopt));

            definition.file = "bounce.c";

            Assert::AreEqual (std::string ("bounce.c has no debug info in calls.sys.elf."), BreakpointDefinitionCheck::GetError (definition, snapshot, std::nullopt));
        }



        //  The same execution breakpoint twice is the first one's number,
        //  except for the breakpoint being edited.
        TEST_METHOD (ADuplicateIsAnError)
        {
            DebuggerViewSnapshot  snapshot = MakeSnapshot();



            Assert::AreEqual (std::string ("Breakpoint #2 is already set at $C283."), BreakpointDefinitionCheck::GetError (BreakpointDefinition::MakeExecute ("C283"), snapshot, std::nullopt));
            Assert::AreEqual (std::string(), BreakpointDefinitionCheck::GetError (BreakpointDefinition::MakeExecute ("C283"), snapshot, 2));
        }



        //  A bad condition, a line out of range, a scanline past the frame
        //  and a disk breakpoint with no Disk II each have a reason.
        TEST_METHOD (BadDefinitionsHaveAReason)
        {
            DebuggerViewSnapshot  snapshot = MakeSnapshot();



            BreakpointDefinition  disk = { Type::Disk, false, false, "", "", "", 0, 0, "11 0" };

            for (const BreakpointDefinition & definition : std::vector<BreakpointDefinition>
                 {
                     { Type::Execute,       false, false, "300", "", "NOSUCH == 1" },
                     { Type::Execute,       false, false, "300", "", "A ==" },
                     { Type::BasicLine,     false, false, "64000" },
                     { Type::BasicLine,     false, false, "ABC" },
                     { Type::BasicVariable, false, false, "2X" },
                     { Type::VideoLine,     false, false, "106" },
                     { Type::Beam,          false, false, "10", "41" },
                     disk,
                     { Type::Value,         false, false, "300", "100" },
                     { Type::Execute },
                 })
            {
                Assert::AreNotEqual (std::string(), BreakpointDefinitionCheck::GetError (definition, snapshot, std::nullopt),
                                     TextEncoding::NarrowToWide (BreakpointActions::GetBreakpointEcho (definition)).c_str());
            }

            snapshot.diskSlots = { 6 };
            disk.condition     = "DISK.QTRACK == 0";
            Assert::AreEqual (std::string(), BreakpointDefinitionCheck::GetError (disk, snapshot, std::nullopt));

            disk.slot = 5;
            Assert::AreEqual (std::string ("Slot 5 has no Disk II controller."), BreakpointDefinitionCheck::GetError (disk, snapshot, std::nullopt));

            snapshot.diskSlots = { 6, 5 };
            Assert::AreEqual (std::string(), BreakpointDefinitionCheck::GetError (disk, snapshot, std::nullopt));
        }



        //  While C debug info is loaded, a condition that reads a C variable
        //  passes, with C's number forms and operators.
        TEST_METHOD (ACConditionPassesWhileCDebugInfoIsLoaded)
        {
            DebuggerViewSnapshot  snapshot = MakeSnapshot();



            snapshot.cInfo = MakeCInfo();

            for (const char * condition : { "bounces > 10", "bounces == 0x0A", "b->y == 23 && b->x > 0", "bounces > 10 && A == 1", "(bounces & 1) == 0" })
            {
                Assert::AreEqual (std::string(), BreakpointDefinitionCheck::GetError ({ Type::Execute, false, false, "C283", "", condition }, snapshot, std::nullopt),
                                  TextEncoding::NarrowToWide (condition).c_str());
            }
        }


        //  A name in a location or a condition is looked up in the symbols of the
        //  breakpoint's processor.
        TEST_METHOD (NamesAreTheBreakpointsProcessors)
        {
            DebuggerViewSnapshot                                 snapshot = MakeSnapshot();
            std::shared_ptr<DebuggerViewSnapshot::SymbolsState>  z80      = std::make_shared<DebuggerViewSnapshot::SymbolsState>();
            BreakpointDefinition                                 ours     = { Type::Execute, false, false, "COUT", "", "A == COUT" };
            BreakpointDefinition                                 theirs   = { Type::Execute, false, false, "CONOUT", "", "HL == CONOUT" };



            z80->symbols.push_back ({ "CONOUT", 0xDA0C });
            snapshot.hasZ80     = true;
            snapshot.symbolsZ80 = z80;
            Assert::AreEqual    (std::string(), BreakpointDefinitionCheck::GetError (ours,   snapshot, std::nullopt));
            Assert::AreNotEqual (std::string(), BreakpointDefinitionCheck::GetError (theirs, snapshot, std::nullopt));

            snapshot.processor  = DebugProcessor::Z80;
            Assert::AreNotEqual (std::string(), BreakpointDefinitionCheck::GetError (ours,   snapshot, std::nullopt));
            Assert::AreEqual    (std::string(), BreakpointDefinitionCheck::GetError (theirs, snapshot, std::nullopt));
        }


        //  A C name is no symbol without C debug info, and a condition the C
        //  parser can't read has a reason.
        TEST_METHOD (ACConditionIsRejectedWithoutDebugInfoOrWhenMalformed)
        {
            DebuggerViewSnapshot  snapshot = MakeSnapshot();
            std::string           error;



            Assert::AreNotEqual (std::string(), BreakpointDefinitionCheck::GetError ({ Type::Execute, false, false, "C283", "", "bounces > 10" }, snapshot, std::nullopt),
                                 L"no C info is loaded");

            snapshot.cInfo = MakeCInfo();
            error = BreakpointDefinitionCheck::GetError ({ Type::Execute, false, false, "C283", "", "bounces > step(1)" }, snapshot, std::nullopt);
            Assert::AreNotEqual (std::string(), error, L"a call is not supported");
            Assert::AreNotEqual (std::string(), BreakpointDefinitionCheck::GetError ({ Type::Execute, false, false, "C283", "", "bounces = 3" }, snapshot, std::nullopt),
                                 L"an assignment is not supported");
        }
    };
}
