#include "Pch.h"

#include "DebuggerTests/HandlerTestRig.h"
#include "Debugger/CapturedDebugTarget.h"
#include "Debugger/Handlers/DataDirectiveHandlers.h"
#include "Debugger/Handlers/ExecutionHandlers.h"
#include "Debugger/Handlers/SymbolHandlers.h"
#include "Debugger/Project/DebugProject.h"
#include "Debugger/RunStopHook.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BankSourceBindingTests
//
//  A debug file loaded with a bank, as in SYMUSER LOAD prog.dbg,BANK2:0,
//  has source lines in the switched region only while that bank is mapped
//  there, and its labels there are in that bank. A step by source line ends
//  only at a line in that bank. One loaded with no bank has them in every
//  bank. A saved project
//  stores the bank, and a project with no bank loads the file in the current
//  view.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (BankSourceBindingTests)
    {
    public:

        using Rig = HandlerRig<SymbolHandlers>;

        static constexpr Word  kStart = 0x3000;
        static constexpr Word  kLine2 = 0x3002;
        static constexpr Byte  kBank  = 2;
        static constexpr Byte  kOther = 1;

        //  A two-line program at $3000, and a 128K Apple ///'s spaces.
        static void Prepare (Rig & rig)
        {
            rig.target.spaces = { { "BANK0",  0x2000, 0x9FFF }, { "BANK1", 0x2000, 0x9FFF }, { "BANK2", 0x2000, 0x9FFF },
                                  { "SYSTEM", 0x0000, 0x1FFF }, { "SYSTEM", 0xA000, 0xFFFF }, { "ROM",  0xF000, 0xFFFF } };

            rig.files.WriteAllText (L"C:\\Work\\prog.dbg",
                "version\tmajor=2,minor=0\n"
                "file\tid=0,name=\"prog.a65\",size=0,mtime=0,mod=0\n"
                "mod\tid=0,name=\"prog\",file=0\n"
                "seg\tid=0,name=\"CODE\",start=0x3000,size=3,addrsize=absolute,type=rw\n"
                "span\tid=0,seg=0,start=0,size=2\n"
                "span\tid=1,seg=0,start=2,size=1\n"
                "line\tid=0,file=0,line=1,span=0\n"
                "line\tid=1,file=0,line=2,span=1\n"
                "scope\tid=0,name=\"\",mod=0\n"
                "sym\tid=0,name=\"START\",addrsize=absolute,scope=0,val=0x3000,seg=0,type=lab\n"
                "sym\tid=1,name=\"SCREEN\",addrsize=absolute,scope=0,val=0x4000,type=equ\n"
                "sym\tid=2,name=\"HIGH\",addrsize=absolute,scope=0,val=0xB000,seg=0,type=lab\n");
        }

        static bool HasLine (Rig & rig, Word address)
        {
            std::string  file;
            int          line = 0;



            return rig.session.GetFiles().TryGetSourceLine (address, file, line);
        }


        static bool HasName (const SymbolTable & symbols, Word address)
        {
            std::string    name;
            SymbolTableId  table = SymbolTableId::Main;



            return symbols.TryFindName (address, name, table);
        }


        static DebugAddress GetSpaceOf (Rig & rig, const std::string & name)
        {
            DebugAddress  space;



            Assert::IsTrue (rig.session.GetSymbols().TryGetSpace (name, space), TextEncoding::NarrowToWide (name).c_str());
            return space;
        }



        TEST_METHOD (DebugFileInABank_HasLinesOnlyInThatBank)
        {
            Rig  rig;



            Prepare (rig);
            rig.RunOk ("SYMUSER LOAD prog.dbg,BANK2:0");

            rig.target.mappedBank = kBank;
            Assert::IsTrue  (HasLine (rig, kStart), L"bank 2 is mapped");

            rig.target.mappedBank = kOther;
            Assert::IsFalse (HasLine (rig, kStart), L"bank 1 is mapped");
        }



        TEST_METHOD (DebugFileWithNoBank_HasLinesInEveryBank)
        {
            Rig  rig;



            Prepare (rig);
            rig.RunOk ("SYMUSER LOAD prog.dbg");

            for (Byte bank : { kOther, kBank })
            {
                rig.target.mappedBank = bank;
                Assert::IsTrue (HasLine (rig, kStart));
            }
        }



        TEST_METHOD (SourceStep_EndsOnlyAtALineInTheDebugFilesBank)
        {
            Rig                rig;
            ExecutionHandlers  execution;
            TestMachine        machine ("Apple2e");
            DebugMemoryView    view    (machine);
            RunStopHook        hook    (machine, view);



            Prepare (rig);
            machine.PowerCycle();
            rig.session.AddHandler (&execution);
            rig.session.GetFiles().SetStepUnit (StepUnit::SourceLine);
            rig.RunOk ("SYMUSER LOAD prog.dbg,BANK2:0");

            rig.target.mappedBank   = kBank;
            rig.target.registers.pc = kStart;
            rig.RunOk ("T");
            Assert::IsFalse (rig.target.runs.empty());
            Assert::IsTrue  (rig.target.runs.back().lineTable != nullptr, L"the step is by source line");

            machine.GetCpu()->SetPC (kStart);
            hook.Begin (rig.target.runs.back());

            rig.target.mappedBank = kOther;
            Assert::IsFalse (hook.ShouldStopBefore (kLine2), L"line 2's address, in bank 1");

            rig.target.mappedBank = kBank;
            Assert::IsTrue  (hook.ShouldStopBefore (kLine2), L"line 2, in bank 2");
        }



        TEST_METHOD (SourceStep_WithNoBank_HasNoBankCheck)
        {
            Rig                rig;
            ExecutionHandlers  execution;



            Prepare (rig);
            rig.session.AddHandler (&execution);
            rig.session.GetFiles().SetStepUnit (StepUnit::SourceLine);
            rig.RunOk ("SYMUSER LOAD prog.dbg");
            rig.RunOk ("T");

            Assert::IsFalse (rig.target.runs.empty());
            Assert::IsTrue  (rig.target.runs.back().lineTable != nullptr);
            Assert::IsFalse ((bool) rig.target.runs.back().isInLineBank);
        }



        TEST_METHOD (Labels_AreInTheDebugFilesBank)
        {
            Rig         rig;
            SymbolInfo  symbol;



            Prepare (rig);
            rig.RunOk ("SYMUSER LOAD prog.dbg,BANK2:100");

            Assert::IsTrue (GetSpaceOf (rig, "START") == DebugAddress::MakeBank (kBank, 0x3100));
            Assert::IsTrue (GetSpaceOf (rig, "SCREEN").IsCurrentView(), L"an equate is a value");
            Assert::IsTrue (GetSpaceOf (rig, "HIGH").IsCurrentView(),   L"outside the banked region");
            Assert::IsTrue (rig.session.GetSymbols().TryFindSymbol ("START", symbol));
            Assert::IsTrue (symbol.space == DebugAddress::MakeBank (kBank, 0x3100));

            rig.target.mappedBank = kBank;
            Assert::IsTrue  (HasName (rig.session.GetSymbols(), 0x3100), L"bank 2 is mapped");

            rig.target.mappedBank = kOther;
            Assert::IsFalse (HasName (rig.session.GetSymbols(), 0x3100), L"bank 1 is mapped");
            Assert::IsTrue  (HasName (rig.session.GetSymbols(), 0xB100), L"outside the banked region");
        }



        TEST_METHOD (Labels_WithNoBank_AreInTheCurrentView)
        {
            Rig  rig;



            Prepare (rig);
            rig.RunOk ("SYMUSER LOAD prog.dbg");

            rig.target.mappedBank = kOther;
            Assert::IsTrue (GetSpaceOf (rig, "START").IsCurrentView());
            Assert::IsTrue (HasName (rig.session.GetSymbols(), kStart));
        }



        //  The panes are built from a copy of the session over a capture of the
        //  machine: the copy has the bank, and the capture has what was mapped.
        TEST_METHOD (ThePanesCopy_ChecksTheBankOfTheCapture)
        {
            Rig                  rig;
            CapturedDebugTarget  captured;
            DebugSession         copy    { captured, rig.sink, RunState::Paused };
            DebugSessionView     view;
            std::string          file;
            int                  line    = 0;



            Prepare (rig);
            rig.RunOk ("SYMUSER LOAD prog.dbg,BANK2:0");

            for (Byte bank : { kOther, kBank })
            {
                auto  capture = std::make_shared<DebugViewCapture>();

                rig.target.mappedBank = bank;
                DebugViewCapture::Take (rig.target, CallRecord(), 0, 0, *capture);
                rig.session.TakeView (view);

                //  What is mapped after the capture has no effect on the copy.
                rig.target.mappedBank = (bank == kBank) ? kOther : kBank;
                captured.SetCapture (capture);
                copy.InstallView (view);

                Assert::AreEqual (bank == kBank, copy.GetFiles().TryGetSourceLine (kStart, file, line), L"the source line");
                Assert::AreEqual (bank == kBank, HasName (copy.GetSymbols(), kStart), L"the label");
            }
        }



        TEST_METHOD (DebugFileInABankTheMachineLacks_IsAnIllegalAddress)
        {
            Rig  rig;



            Prepare (rig);

            rig.RunFails ("SYMUSER LOAD prog.dbg,BANK5:0", "illegal address");
            Assert::IsFalse (rig.session.GetFiles().HasDebugFile());
        }



        TEST_METHOD (Project_KeepsTheBankOfADebugFile)
        {
            Rig           rig;
            DebugProject  project;
            DebugProject  read;
            std::string   error;



            Prepare (rig);
            rig.RunOk ("SYMUSER LOAD prog.dbg,BANK2:0");

            project.CaptureItems (rig.session);

            Assert::IsTrue   (DebugProject::TryParse (project.ToJson (L"C:\\Work"), L"C:\\Work", read, error), TextEncoding::NarrowToWide (error).c_str());
            Assert::AreEqual ((size_t) 1, read.symbolFiles.size());
            Assert::IsTrue   (read.symbolFiles.front().bank == DebugAddress::MakeBank (kBank, 0));
        }



        TEST_METHOD (Project_KeepsTheBanksOfSymbolsAndDataBlocks)
        {
            Rig                       rig;
            Rig                       loaded;
            DataDirectiveHandlers     data;
            DataDirectiveHandlers     loadedData;
            DebugProject              project;
            std::vector<std::string>  failures;



            Prepare (rig);
            Prepare (loaded);
            rig.session.AddHandler    (&data);
            loaded.session.AddHandler (&loadedData);

            rig.RunOk ("SYMUSER PRINT = BANK2:3000");
            rig.RunOk ("DB TABLE = BANK1:4000:4007");

            project.CaptureItems (rig.session);
            project.ApplyItems   (loaded.session, failures);

            Assert::IsTrue   (GetSpaceOf (loaded, "PRINT") == DebugAddress::MakeBank (kBank, 0x3000));
            Assert::AreEqual ((size_t) 1, loaded.session.GetDataBlocks().GetAll().size());
            Assert::IsTrue   (loaded.session.GetDataBlocks().GetAll().front().space.IsSameSpace (DebugAddress::MakeBank (kOther, 0x4000)));
        }



        TEST_METHOD (Project_WithNoBank_LoadsTheDebugFileInTheCurrentView)
        {
            Rig           rig;
            DebugProject  project;
            DebugProject  read;
            std::string   error;



            Prepare (rig);
            rig.RunOk ("SYMUSER LOAD prog.dbg");

            project.CaptureItems (rig.session);

            Assert::IsTrue   (project.ToJson (L"C:\\Work").find ("\"bank\"") == std::string::npos, L"no bank is written");
            Assert::IsTrue   (DebugProject::TryParse (project.ToJson (L"C:\\Work"), L"C:\\Work", read, error));
            Assert::IsTrue   (read.symbolFiles.front().bank.IsCurrentView());
        }
    };
}
