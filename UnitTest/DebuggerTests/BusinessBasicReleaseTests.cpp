#include "Pch.h"

#include "Debugger/Basic/BasicStopMonitor.h"
#include "Debugger/Basic/BusinessBasicProgram.h"
#include "Debugger/Basic/BusinessBasicRelease.h"
#include "Debugger/BreakpointTable.h"
#include "Debugger/DebugHook.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicReleaseTests
//
//  How a release of Business BASIC is recognized, and the words each one
//  has. The memory is a made-up one with the bytes of the two routines and
//  zeros elsewhere. The scenario suite runs each release's interpreter.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (BusinessBasicReleaseTests)
    {
    public:

        using Version = BusinessBasicRelease::Version;
        using Memory  = std::vector<Byte>;

        static constexpr size_t  kViewBytes   = 0x10000;
        static constexpr Word    kFirstBanked = 0x2000;


        static void PutLoop (Memory & memory, const BusinessBasicRelease & release)
        {
            std::ranges::copy (BusinessBasicRelease::GetLoopSignature(), memory.begin() + release.GetLoopAddress());
        }


        static void PutError (Memory & memory, const BusinessBasicRelease & release)
        {
            std::ranges::copy (BusinessBasicRelease::GetErrorSignature(), memory.begin() + release.GetErrorSaveAddress());
        }


        static BusinessBasicRelease::PeekView MakePeek (const Memory & memory)
        {
            return [&memory] (Word address) { return memory[address]; };
        }


        static std::string GetWord (Version version, Byte token, bool isEscape)
        {
            const char  * word = BusinessBasicRelease::Get (version).GetKeyword (token, isEscape);



            return (word != nullptr) ? word : "";
        }


        TEST_METHOD (EachRelease_IsFoundByItsTwoRoutines)
        {
            for (const BusinessBasicRelease & release : BusinessBasicRelease::GetAll())
            {
                Memory  memory (kViewBytes);



                Assert::IsNull (BusinessBasicRelease::Find (MakePeek (memory)), L"no interpreter");
                PutLoop (memory, release);
                Assert::IsNull (BusinessBasicRelease::Find (MakePeek (memory)), L"the statement loop alone");
                PutError (memory, release);
                Assert::IsTrue (BusinessBasicRelease::Find (MakePeek (memory)) == &release);
                Assert::IsTrue (&BusinessBasicRelease::Get (release.GetVersion()) == &release);
            }
        }


        //  SOS runs with the interpreter's bank switched out, which is the
        //  highest one the machine has.
        TEST_METHOD (EachRelease_IsFoundInTheHighestBank)
        {
            constexpr Byte  kHighest = 2;

            for (const BusinessBasicRelease & release : BusinessBasicRelease::GetAll())
            {
                Memory  empty   (kViewBytes);
                Memory  banked  (kViewBytes);
                auto    peek    = [&empty, &banked] (Byte bank, Word address, Byte & value)
                {
                    value = (bank == kHighest) ? banked[address + kFirstBanked] : empty[address];
                    return bank <= kHighest;
                };



                Assert::IsNull (BusinessBasicProgram::FindRelease (MakePeek (empty), peek));
                PutLoop  (banked, release);
                PutError (banked, release);
                Assert::IsTrue (BusinessBasicProgram::FindRelease (MakePeek (empty), peek) == &release);
            }
        }


        //  A breakpoint can be added before the interpreter is loaded, so the
        //  pages of every release are marked.
        TEST_METHOD (BasicBreakpoints_MarkEveryReleasesPages)
        {
            int                     nextId  = 0;
            BreakpointTable         table   (nextId);
            BasicStopMonitor        monitor (table);
            DebugHookFilter::Table  pages   = {};



            table.AddBasicLine (10);
            monitor.MarkPages (pages);

            for (const BusinessBasicRelease & release : BusinessBasicRelease::GetAll())
            {
                Assert::IsTrue (pages[release.GetStatementAddress()  >> 8]);
                Assert::IsTrue (pages[release.GetProgramEndAddress() >> 8]);
            }

            table.AddBasicError();
            monitor.MarkPages (pages);

            for (const BusinessBasicRelease & release : BusinessBasicRelease::GetAll())
            {
                Assert::IsTrue (pages[release.GetErrorAddress() >> 8]);
            }
        }


        TEST_METHOD (AWord_HasItsTokenFromTheReleaseThatAddedIt)
        {
            constexpr Byte  kEnd      = 0x80;
            constexpr Byte  kBye      = 0x8D;
            constexpr Byte  kOutRec   = 0xA4;
            constexpr Byte  kIndent   = 0xA5;
            constexpr Byte  kPrefix   = 0xA6;
            constexpr Byte  kButton   = 0xAE;
            constexpr Byte  kNew      = 0xE0;

            for (Version version : { Version::Basic10, Version::Basic11, Version::Basic12, Version::Basic123, Version::Basic13 })
            {
                Assert::AreEqual (std::string ("END"),  GetWord (version, kEnd, false));
                Assert::AreEqual (std::string ("TAB("), GetWord (version, kEnd, true));
                Assert::AreEqual (std::string ("NEW"),  GetWord (version, kNew, false));
                Assert::AreEqual (std::string(),        GetWord (version, kNew + 1, false));
                Assert::AreEqual (std::string(),        GetWord (version, 'A', false));

                Assert::AreEqual (std::string (version >= Version::Basic11 ? "OUTREC"      : ""), GetWord (version, kOutRec, false));
                Assert::AreEqual (std::string (version >= Version::Basic11 ? "INDENT"      : ""), GetWord (version, kIndent, false));
                Assert::AreEqual (std::string (version >= Version::Basic11 ? "BUTTON("     : ""), GetWord (version, kButton, true));
                Assert::AreEqual (std::string (version >= Version::Basic12 ? "BYE"         : ""), GetWord (version, kBye,    false));
                Assert::AreEqual (std::string (version >= Version::Basic13 ? "PROGPREFIX$" : ""), GetWord (version, kPrefix, false));
            }
        }
    };
}
