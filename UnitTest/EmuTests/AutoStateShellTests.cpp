#include "Pch.h"

#include "EmuTests/FixtureRomSource.h"
#include "EmuTests/TestMachine.h"
#include "Shell/EmulatorShell.h"
#include "Shell/HeadlessMachineFactory.h"
#include "Shell/MachineBuilder.h"
#include "Ui/Dialogs/DialogDefinition.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStateShellTests
//
//  The shell's automatic state save. Its folder is a path under a file, so
//  every write fails and nothing is written anywhere.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AutoStateShellTests)
{
public:

    //  A save that fails at exit is reported through the exit report, since
    //  a notice posted to the window being destroyed never appears; a save
    //  that fails on a switch is not.
    TEST_METHOD (AFailedSaveAtExitIsReportedThroughTheExitReport)
    {
        std::unique_ptr<EmulatorShell>   shell            = std::make_unique<EmulatorShell>();
        MachineBuildServices             services;
        MachineBuilder                   builder          (shell->GetMachine(), services);
        FixtureRomSource                 source;
        std::string                      error;
        std::vector<std::wstring>        reports;
        wchar_t                          module[MAX_PATH] = {};
        DWORD                            length           = 0;
        HRESULT                          hr               = S_OK;



        hr = HeadlessMachineFactory::Build (shell->GetMachine(), builder, source, "Apple2e", TestMachine::Slots::Empty, TestMachine::kSeed, error);
        AssertSucceeded (hr, L"the shell's machine builds");

        //  The test host's executable is a file, so a folder under it cannot
        //  be written.
        length = GetModuleFileNameW (nullptr, module, MAX_PATH);
        Assert::IsTrue (length > 0, L"the test host's path");

        shell->SetStateFolder (std::filesystem::path (module) / L"States");
        shell->SetExitReport  ([&reports] (const std::wstring & text) { reports.push_back (text); });

        shell->SaveAutoState (false);
        Assert::IsTrue (reports.empty(), L"a failure on a switch is posted as a notice");

        shell->SaveAutoState (true);
        Assert::AreEqual ((size_t) 1, reports.size(), L"a failure at exit is reported once");
        Assert::IsTrue   (reports[0].find (L"saved") != std::wstring::npos, L"as a save that failed");
    }


    //  The warning before the machine is turned off: memory is lost, Turn
    //  off is the default, Cancel is the window's close, and there is no
    //  choice to hide the warning next time.
    TEST_METHOD (TheTurnOffWarningSaysMemoryIsLost)
    {
        DialogDefinition  def = EmulatorShell::MakeTurnOffDialog (L"Apple //e");
        std::wstring      body;



        for (const DialogTextRun & run : def.body)
        {
            body += run.text;
        }

        Assert::AreEqual (std::wstring (L"Turn off the Apple //e?"), def.title);
        Assert::AreEqual ((size_t) 1, def.body.size(), L"one line");
        Assert::AreEqual (std::wstring (L"The Apple //e's saved history will be discarded."), body);

        Assert::AreEqual ((size_t) 2, def.buttons.size());
        Assert::AreEqual (std::wstring (L"Turn off"), def.buttons[0].label);
        Assert::AreEqual (EmulatorShell::kTurnOff, def.buttons[0].resultCode);
        Assert::IsTrue   (def.buttons[0].isDefault);
        Assert::AreEqual (std::wstring (L"Cancel"), def.buttons[1].label);
        Assert::IsTrue   (def.buttons[1].isCancel);
        Assert::IsFalse  (def.closeBoxResult.has_value(), L"closing is the same as Cancel");
    }
};
