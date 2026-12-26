#include "Pch.h"

#include "Ui/Chrome/EmulatorCommands.h"
#include "resource.h"


using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerOpenKeyTests
//
//  The Debug menu's Debugger... row has F7 beside it, the key in the emulator
//  window's accelerator table.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DebuggerOpenKeyTests)
{
public:

    TEST_METHOD (DebuggerRowShowsF7)
    {
        EmulatorCommands                    commands;
        std::shared_ptr<const DxuiCommand>  cmd = commands.Find (IDM_VIEW_DEBUGGER);



        Assert::IsNotNull (cmd.get());
        Assert::AreEqual (std::wstring (L"F7"), cmd->accelerator);
    }
};
