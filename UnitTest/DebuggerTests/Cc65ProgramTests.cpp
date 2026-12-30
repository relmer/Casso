#include "Pch.h"

#include "Debugger/DebugFileReader.h"
#include "Debugger/Handlers/ExecutionHandlers.h"
#include "Debugger/HeatMapSymbols.h"
#include "Debugger/ProfileNames.h"
#include "Debugger/SymbolTable.h"
#include "HandlerTestRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ProgramTests
//
//  A C program built with cc65: stops and steps go by C line, and C names
//  resolve. The debug file is text in memory over this code:
//
//      $0300  demo.c 10    JSR $0320      calls the runtime
//      $0303  demo.c 11    JSR $0330      calls hand-written assembly
//      $0306  demo.c 12    JSR $0340      calls draw
//      $0309  demo.s 99    NOP            no C line
//      $030A  demo.c 13    NOP
//      $0320  addeqsp.s    NOP, RTS       from the library
//      $0330  util.s 5     NOP
//      $0331  util.s 6     RTS
//      $0340  demo.c 20    RTS
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    static constexpr const char * s_kpszDebugFile =
        "version\tmajor=2,minor=0\n"
        "info\tcsym=1,file=4,lib=1,line=16,mod=3,scope=1,seg=1,span=8,sym=2,type=0\n"
        "csym\tid=0,name=\"draw\",scope=0,type=0,sc=static,sym=0\n"
        "file\tid=0,name=\"demo.s\",size=1,mtime=0x0,mod=0\n"
        "file\tid=1,name=\"demo.c\",size=1,mtime=0x0,mod=0\n"
        "file\tid=2,name=\"runtime/addeqsp.s\",size=1,mtime=0x0,mod=1\n"
        "file\tid=3,name=\"util.s\",size=1,mtime=0x0,mod=2\n"
        "lib\tid=0,name=\"apple2.lib\"\n"
        "mod\tid=0,name=\"demo.o\",file=0\n"
        "mod\tid=1,name=\"addeqsp.o\",file=2,lib=0\n"
        "mod\tid=2,name=\"util.o\",file=3\n"
        "seg\tid=0,name=\"CODE\",start=0x000300,size=0x0100,addrsize=absolute,type=ro\n"
        "span\tid=0,seg=0,start=0,size=3\n"
        "span\tid=1,seg=0,start=3,size=3\n"
        "span\tid=2,seg=0,start=6,size=3\n"
        "span\tid=3,seg=0,start=9,size=1\n"
        "span\tid=4,seg=0,start=10,size=1\n"
        "span\tid=5,seg=0,start=32,size=1\n"
        "span\tid=6,seg=0,start=33,size=1\n"
        "span\tid=7,seg=0,start=48,size=1\n"
        "span\tid=8,seg=0,start=49,size=1\n"
        "span\tid=9,seg=0,start=64,size=1\n"
        "line\tid=0,file=0,line=95,span=0\n"
        "line\tid=1,file=1,line=10,type=1,span=0\n"
        "line\tid=2,file=0,line=96,span=1\n"
        "line\tid=3,file=1,line=11,type=1,span=1\n"
        "line\tid=4,file=0,line=97,span=2\n"
        "line\tid=5,file=1,line=12,type=1,span=2\n"
        "line\tid=6,file=0,line=99,span=3\n"
        "line\tid=7,file=0,line=100,span=4\n"
        "line\tid=8,file=1,line=13,type=1,span=4\n"
        "line\tid=9,file=2,line=1,span=5\n"
        "line\tid=10,file=2,line=2,span=6\n"
        "line\tid=11,file=3,line=5,span=7\n"
        "line\tid=12,file=3,line=6,span=8\n"
        "line\tid=13,file=0,line=120,span=9\n"
        "line\tid=14,file=1,line=20,type=1,span=9\n";



    TEST_CLASS (Cc65ProgramTests)
    {
    public:

        using Rig = MachineHandlerRig<ExecutionHandlers>;


        static void Load (Rig & rig, Word pc = 0x0300)
        {
            static constexpr std::pair<Word, Byte>  kCode[] =
            {
                { 0x0300, 0x20 }, { 0x0301, 0x20 }, { 0x0302, 0x03 },
                { 0x0303, 0x20 }, { 0x0304, 0x30 }, { 0x0305, 0x03 },
                { 0x0306, 0x20 }, { 0x0307, 0x40 }, { 0x0308, 0x03 },
                { 0x0309, 0xEA }, { 0x030A, 0xEA }, { 0x030B, 0xEA },
                { 0x0320, 0xEA }, { 0x0321, 0x60 },
                { 0x0330, 0xEA }, { 0x0331, 0x60 },
                { 0x0340, 0x60 },
            };

            DebugFile    file;
            std::string  error;



            AssertSucceeded (DebugFileReader::Read (s_kpszDebugFile, file, error));

            for (const auto & [address, value] : kCode)
            {
                rig.target.TryPoke (address, value);
            }

            rig.Load (0x0300, {}, pc);
            rig.session.GetFiles().SetDebugFile (std::move (file), L"C:\\Work\\demo.dbg");
            rig.session.GetFiles().SetStepUnit (StepUnit::SourceLine);
        }


        static Word Step (Rig & rig, const char * command)
        {
            rig.RunOk (command);
            return rig.LastStop().pc;
        }


        TEST_METHOD (AStopIsReportedAtItsCLine)
        {
            Rig          rig;
            std::string  file;
            int          line = 0;



            Load (rig);

            Assert::IsTrue   (rig.session.GetFiles().TryGetSourceLine (0x0303, file, line));
            Assert::AreEqual (std::string ("demo.c"), file);
            Assert::AreEqual (11, line);

            Assert::IsTrue   (rig.session.GetFiles().TryGetSourceLine (0x0320, file, line), L"runtime code has its assembly line");
            Assert::AreEqual (std::string ("runtime/addeqsp.s"), file);
        }


        TEST_METHOD (AStepIntoPassesTheRuntime)
        {
            Rig  rig;



            Load (rig);

            Assert::AreEqual ((Word) 0x0303, Step (rig, "T"), L"line 11, with the runtime's code run");
        }


        TEST_METHOD (AStepIntoStopsInHandWrittenAssembly)
        {
            Rig  rig;



            Load (rig, 0x0303);

            Assert::AreEqual ((Word) 0x0330, Step (rig, "T"), L"util.s isn't from a library");
            Assert::AreEqual ((Word) 0x0331, Step (rig, "T"), L"and goes a line at a time");
        }


        TEST_METHOD (AStepIntoStopsInACFunctionAndPassesCodeWithNoCLine)
        {
            Rig  rig;



            Load (rig, 0x0306);

            Assert::AreEqual ((Word) 0x0340, Step (rig, "T"), L"draw");
            Assert::AreEqual ((Word) 0x030A, Step (rig, "T"), L"the assembly with no C line at $0309 is passed");
        }


        TEST_METHOD (AStepOverGoesOneCLine)
        {
            Rig  rig;



            Load (rig);

            Assert::AreEqual ((Word) 0x0303, Step (rig, "P"));
            Assert::AreEqual ((Word) 0x0306, Step (rig, "P"));
            Assert::AreEqual ((Word) 0x030A, Step (rig, "P"));
        }


        TEST_METHOD (AStepFromTheRuntimeGoesByItsLines)
        {
            Rig  rig;



            Load (rig, 0x0320);

            Assert::AreEqual ((Word) 0x0321, Step (rig, "T"));
        }


        static SymbolTable MakeSymbols()
        {
            static constexpr Word  kDraw   = 0x0340;
            static constexpr Word  kCount  = 0x0900;
            SymbolTable            symbols;



            symbols.Add         (SymbolTableId::Main, "DRAW", 0xF601);
            symbols.SetEnabled  (SymbolTableId::Main, true);
            symbols.Add         (SymbolTableId::User, "_draw", kDraw, false, 1);
            symbols.Add         (SymbolTableId::User, "_count", kCount, false, 2);
            symbols.Add         (SymbolTableId::User, "_LIMIT", 5, true);
            symbols.SetEnabled  (SymbolTableId::User, true);
            symbols.SetCNames   (SymbolTableId::User, true);
            return symbols;
        }


        TEST_METHOD (ACNameResolvesAheadOfTheRoms)
        {
            SymbolTable    symbols = MakeSymbols();
            SymbolTableId  table   = SymbolTableId::Main;
            Word           address = 0;
            Word           size    = 0;
            SymbolInfo     symbol;



            Assert::IsTrue   (symbols.TryResolve ("draw", address, table));
            Assert::AreEqual ((Word) 0x0340, address);
            Assert::IsTrue   (table == SymbolTableId::User);

            Assert::IsTrue   (symbols.TryResolve ("DRAW", address, table));
            Assert::AreEqual ((Word) 0xF601, address, L"another case is another name");

            Assert::IsTrue   (symbols.TryResolve ("_draw", address, table));
            Assert::AreEqual ((Word) 0x0340, address, L"the label resolves too");

            Assert::IsTrue   (symbols.TryFindSymbol ("draw", symbol));
            Assert::AreEqual (std::string ("draw"), symbol.name, L"so a watch on draw stays on the C function");

            Assert::IsTrue   (symbols.TryGetSize ("count", size));
            Assert::AreEqual ((Word) 2, size);
            Assert::IsFalse  (symbols.TryResolve ("LIMIT", address, table), L"an equate isn't a C name");
        }


        TEST_METHOD (CNamesEndWithTheirProgram)
        {
            SymbolTable    symbols = MakeSymbols();
            SymbolTableId  table   = SymbolTableId::Main;
            Word           address = 0;



            symbols.SetHidden (SymbolTableId::User, true);
            Assert::IsTrue   (symbols.TryResolve ("draw", address, table));
            Assert::AreEqual ((Word) 0xF601, address, L"another program is in memory");

            symbols.SetHidden (SymbolTableId::User, false);
            symbols.Clear     (SymbolTableId::User);
            symbols.Add       (SymbolTableId::User, "_draw", 0x0340);
            Assert::IsTrue   (symbols.TryResolve ("draw", address, table));
            Assert::AreEqual ((Word) 0xF601, address, L"a table filled again has labels only");
        }


        TEST_METHOD (RoutineListsHaveCNames)
        {
            SymbolTable    symbols = MakeSymbols();
            SymbolTableId  table   = SymbolTableId::Main;
            std::string    name;
            ProfileData    profile;



            Assert::IsTrue   (symbols.TryFindRoutineName (0x0340, name));
            Assert::AreEqual (std::string ("draw"), name);

            Assert::IsTrue   (symbols.TryFindNearestRoutineName (0x0342, 0x10, name));
            Assert::AreEqual (std::string ("draw+$2"), name);

            Assert::IsTrue   (symbols.TryFindName (0x0340, name, table));
            Assert::AreEqual (std::string ("_draw"), name, L"the disassembly has the label");

            profile.routines.resize (1);
            profile.routines[0].address = 0x0340;
            profile.routines[0].kind    = RoutineKind::Call;
            ProfileNames::Set (profile, symbols);

            Assert::AreEqual (std::string ("draw"), profile.routines[0].symbol);
            Assert::IsTrue   (profile.routines[0].description.empty(), L"not the ROM's DRAW");
        }


        TEST_METHOD (AHeatMapRangeTakesACName)
        {
            std::shared_ptr<const HeatMapSymbols>  symbols = HeatMapSymbols::Build (MakeSymbols());
            Word                                   address = 0;
            Word                                   size    = 0;



            Assert::IsTrue   (symbols->TryResolveSymbol ("draw", address));
            Assert::AreEqual ((Word) 0x0340, address);
            Assert::IsTrue   (symbols->TryResolveSymbol ("DRAW", address));
            Assert::AreEqual ((Word) 0xF601, address);
            Assert::IsTrue   (symbols->TryGetSize ("count", size));
            Assert::AreEqual ((Word) 2, size);
        }
    };
}
