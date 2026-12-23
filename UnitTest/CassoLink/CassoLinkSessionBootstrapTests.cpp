#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CassoLink/LinkProgram.h"
#include "VirtualTimeRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSessionBootstrapTests
//
//  The session's bootstrap on each emulated Apple II with a serial port, on
//  one virtual clock (VirtualTimeRig): IN#2 is typed at the ROM's BASIC
//  prompt, and Ctrl-A 14B after it on a //c, and the session types the loader
//  over the line, sends the shim and the program, and reports the Apple's
//  model from the program's Ready. No disk is booted, so BASIC's input has no
//  DOS in it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkSessionBootstrapTests)
{
public:

    static void  RunBootstrap (const char * machineId, const wchar_t * model)
    {
        VirtualTimeRig::Options  options;



        options.machineId = machineId;
        options.start     = VirtualTimeRig::Start::Typed;

        VirtualTimeRig  rig (std::move (options));
        std::wstring    state = TextEncoding::NarrowToWide (std::format ("{:08X} {}{}{}", (uint32_t) rig.bootstrap->result, rig.bootstrap->message, rig.GetScreen(), rig.Describe (0)));

        Assert::IsTrue (rig.isReady, state.c_str());
        Assert::IsTrue (SUCCEEDED (rig.bootstrap->result), state.c_str());
        Assert::AreEqual (std::wstring (model), rig.session->GetModelName(), L"the model");
        Assert::AreEqual<int> (LinkProgram::kProgramVersion, rig.session->GetClient().programVersion, L"the program's version");
    }



    TEST_METHOD (TheSessionsBootstrap_FindsAnApple2)         { RunBootstrap ("Apple2",          L"Apple ]["); }
    TEST_METHOD (TheSessionsBootstrap_FindsAnApple2Plus)     { RunBootstrap ("Apple2Plus",      L"Apple ][+"); }
    TEST_METHOD (TheSessionsBootstrap_FindsAnApple2e)        { RunBootstrap ("Apple2e",         L"Apple //e"); }
    TEST_METHOD (TheSessionsBootstrap_FindsAnApple2eEnhanced) { RunBootstrap ("Apple2eEnhanced", L"Apple //e enhanced"); }
    TEST_METHOD (TheSessionsBootstrap_FindsAnApple2c)        { RunBootstrap ("Apple2c",         L"Apple //c (ROM 4)"); }
    TEST_METHOD (TheSessionsBootstrap_FindsAnApple2cPlus)    { RunBootstrap ("Apple2cPlus",     L"Apple //c Plus"); }
};
