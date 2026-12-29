#include "Pch.h"

#include "Debugger/CDebug/Cc65Notice.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65NoticeTests
//
//  The notice's wording is approved text, so each test compares the whole
//  string.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (Cc65NoticeTests)
    {
    public:

        TEST_METHOD (TextIsTheApprovedWording)
        {
            std::string  approved = "bounce.dbg is a cc65 debug file. cc65 debug files have no types "
                                    "and no reliable locations for local variables. Source lines, breakpoints, "
                                    "stepping, and the names of functions and globals work. For full C debugging, build with llvm-mos.";



            Assert::AreEqual (approved, Cc65Notice::GetText ("bounce.dbg"));
        }



        TEST_METHOD (TextStartsWithTheFileName)
        {
            std::string  text = Cc65Notice::GetText ("my game.dbg");



            Assert::IsTrue (text.starts_with ("my game.dbg is a cc65 debug file. "));
        }
    };
}
