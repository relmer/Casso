#include "Pch.h"

#include "DebuggerTests/HandlerTestRig.h"
#include "Debugger/Handlers/SymbolHandlers.h"
#include "Debugger/Project/DebugProject.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BankSourceBindingTests
//
//  A debug file loaded with a bank, as in SYMUSER LOAD prog.dbg,BANK2:0,
//  has source lines in the switched region only while that bank is mapped
//  there. One loaded with no bank has them in every bank. A saved project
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
                "scope\tid=0,name=\"\",mod=0\n");
        }

        static bool HasLine (Rig & rig, Word address)
        {
            std::string  file;
            int          line = 0;



            return rig.session.GetFiles().TryGetSourceLine (address, file, line);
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

            project.CaptureEngine (rig.session);

            Assert::IsTrue   (DebugProject::TryParse (project.ToJson (L"C:\\Work"), L"C:\\Work", read, error), TextEncoding::NarrowToWide (error).c_str());
            Assert::AreEqual ((size_t) 1, read.symbolFiles.size());
            Assert::IsTrue   (read.symbolFiles.front().bank == DebugAddress::MakeBank (kBank, 0));
        }



        TEST_METHOD (Project_WithNoBank_LoadsTheDebugFileInTheCurrentView)
        {
            Rig           rig;
            DebugProject  project;
            DebugProject  read;
            std::string   error;



            Prepare (rig);
            rig.RunOk ("SYMUSER LOAD prog.dbg");

            project.CaptureEngine (rig.session);

            Assert::IsTrue   (project.ToJson (L"C:\\Work").find ("\"bank\"") == std::string::npos, L"no bank is written");
            Assert::IsTrue   (DebugProject::TryParse (project.ToJson (L"C:\\Work"), L"C:\\Work", read, error));
            Assert::IsTrue   (read.symbolFiles.front().bank.IsCurrentView());
        }
    };
}
