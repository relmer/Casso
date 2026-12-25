#include "Pch.h"

#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/DebugProgramFiles.h"
#include "Debugger/SymbolTable.h"
#include "MockDebugTarget.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFilesTests
//
//  The check of an ELF debug file's code against memory: at the first check
//  with the PC in the code, a mismatch turns the C info off, marks the file
//  stale, and adds one console line. The ELF's code is three bytes at $2000.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (DebugProgramFilesTests)
    {
    public:

        static constexpr Word  kCodeAddress = 0x2000;
        static constexpr Word  kOutsidePc   = 0xFF69;

        static const std::vector<Byte> & GetCode()
        {
            static const std::vector<Byte>  s_code = { 0xA9, 0x01, 0x60 };



            return s_code;
        }

        //  A debug file with C info and C line 5 over the code.
        static DebugFile MakeElfFile()
        {
            DebugFile  file;



            file.files      = { { .id = 0, .name = "bounce.c" } };
            file.segments   = { { .id = 0, .name = "ELF", .start = 0, .size = 0x10000 } };
            file.spans      = { { .id = 0, .segment = 0, .start = kCodeAddress, .size = 3 } };
            file.lines      = { { .id = 0, .file = 0, .line = 5, .type = DebugLineType::External, .spans = { 0 } } };
            file.cDebugInfo = std::make_shared<CDebugInfo>();
            return file;
        }

        static void LoadElf (DebugProgramFiles & files)
        {
            files.SetDebugFile (MakeElfFile(), L"C:\\prog\\bounce.sys.elf");
            files.SetCodeCheck ({ { kCodeAddress, GetCode() } });
            files.SetDebugFileCheck ({});
        }

        static void WriteCode (MockDebugTarget & target)
        {
            std::ranges::copy (GetCode(), target.memory.begin() + kCodeAddress);
        }



        TEST_METHOD (MatchingCodeKeepsTheCInfo)
        {
            MockDebugTarget    target;
            SymbolTable        symbols;
            DebugProgramFiles  files (target, symbols);



            WriteCode (target);
            target.registers.pc = kCodeAddress;
            LoadElf (files);
            files.CheckProgram();

            Assert::IsNotNull (files.GetCDebugInfo().get());
            Assert::IsFalse   (files.IsDebugFileStale());
            Assert::IsTrue    (files.TakeNotices().empty());
        }


        TEST_METHOD (DifferentCodeTurnsTheCInfoOff)
        {
            MockDebugTarget           target;
            SymbolTable               symbols;
            DebugProgramFiles         files (target, symbols);
            std::vector<std::string>  notices;



            WriteCode (target);
            target.memory[kCodeAddress + 1] = 0x02;
            target.registers.pc             = kCodeAddress;
            LoadElf (files);
            files.CheckProgram();
            notices = files.TakeNotices();

            Assert::IsNull   (files.GetCDebugInfo().get());
            Assert::IsTrue   (files.IsDebugFileStale(), L"the file's lines are hidden");
            Assert::IsFalse  (files.HasSourceLines());
            Assert::AreEqual ((size_t) 1, notices.size());
            Assert::AreEqual (std::string ("The program in memory doesn't match bounce.sys.elf, so its C debug info is off. Load the ELF that was built with this program."),
                              notices[0]);
            Assert::IsTrue   (files.TakeNotices().empty(), L"a notice is taken once");
        }


        //  An ELF loaded while a loader is at its addresses is off at a stop
        //  there, and on again at the first stop after its program is in
        //  memory.
        TEST_METHOD (TheCInfoComesBackOnceTheProgramIsInMemory)
        {
            MockDebugTarget           target;
            SymbolTable               symbols;
            DebugProgramFiles         files (target, symbols);
            std::vector<std::string>  notices;



            target.registers.pc = kCodeAddress;
            LoadElf (files);
            files.CheckProgram();

            Assert::IsNull   (files.GetCDebugInfo().get(), L"another program is there");
            Assert::AreEqual ((size_t) 1, files.TakeNotices().size());

            files.CheckProgram();
            Assert::IsTrue   (files.TakeNotices().empty(), L"the mismatch is reported once");

            WriteCode (target);
            files.CheckProgram();
            notices = files.TakeNotices();

            Assert::IsNotNull (files.GetCDebugInfo().get());
            Assert::IsFalse   (files.IsDebugFileStale());
            Assert::AreEqual  ((size_t) 1, notices.size());
            Assert::AreEqual  (std::string ("The program in memory matches bounce.sys.elf now, so its C debug info is on."), notices[0]);
        }


        TEST_METHOD (AFileLoadedBeforeItsProgramIsCheckedAtTheFirstStopInItsCode)
        {
            MockDebugTarget    target;
            SymbolTable        symbols;
            DebugProgramFiles  files (target, symbols);



            target.registers.pc = kOutsidePc;
            LoadElf (files);
            files.CheckProgram();

            Assert::IsNotNull (files.GetCDebugInfo().get(), L"no stop in the code yet, so no check");
            Assert::IsTrue    (files.TakeNotices().empty());

            WriteCode (target);
            target.registers.pc = kCodeAddress + 1;
            files.CheckProgram();

            Assert::IsNotNull (files.GetCDebugInfo().get());
            Assert::IsFalse   (files.IsDebugFileStale());

            target.memory[kCodeAddress] = 0;
            files.CheckProgram();

            Assert::IsNotNull (files.GetCDebugInfo().get(), L"the code is compared once, at the first stop in it");
        }


        TEST_METHOD (ACc65FileLoadedOverTheElfReplacesIt)
        {
            MockDebugTarget    target;
            SymbolTable        symbols;
            DebugProgramFiles  files (target, symbols);
            DebugFile          cc65;
            std::string        file;
            int                line = 0;



            cc65.files    = { { .id = 0, .name = "bounce.c" } };
            cc65.segments = { { .id = 0, .name = "CODE", .start = kCodeAddress, .size = 3 } };
            cc65.spans    = { { .id = 0, .segment = 0, .start = 0, .size = 3 } };
            cc65.lines    = { { .id = 0, .file = 0, .line = 9, .type = DebugLineType::External, .spans = { 0 } } };

            target.registers.pc = kCodeAddress;
            LoadElf (files);
            files.SetDebugFile (cc65, L"C:\\prog\\bounce.dbg");
            files.SetDebugFileCheck ({});
            files.CheckProgram();

            Assert::IsNull   (files.GetCDebugInfo().get(), L"a cc65 file has no C info");
            Assert::IsTrue   (files.TakeNotices().empty(), L"the ELF's code check went with it");
            Assert::IsTrue   (files.TryGetSourceLine (kCodeAddress, file, line));
            Assert::AreEqual (9, line, L"the later file's line");
        }
    };
}
