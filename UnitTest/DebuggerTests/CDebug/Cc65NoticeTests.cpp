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
                                    "and no reliable locations for local variables, so C values aren't shown. "
                                    "You can step and set breakpoints by source line, and use functions and globals by name. "
                                    "For full C debugging, build with llvm-mos.";



            Assert::AreEqual (approved, Cc65Notice::GetText ("bounce.dbg"));
        }



        TEST_METHOD (TextStartsWithTheFileName)
        {
            std::string  text = Cc65Notice::GetText ("my game.dbg");



            Assert::IsTrue (text.starts_with ("my game.dbg is a cc65 debug file. "));
        }
    };
}
