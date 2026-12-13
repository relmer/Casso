#include "Pch.h"

#include "Debugger/AppleWinFormatter.h"
#include "Debugger/MonitorFormatter.h"
#include "Debugger/SoftRegisterText.h"
#include "Debugger/WinDbgFormatter.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterTextTests
//
//  The imaginary registers in the text of a register reply, in each dialect.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (SoftRegisterTextTests)
    {
    public:

        static RegistersData MakeData (const std::string & only = std::string())
        {
            RegistersData  data;



            data.registers      = { 0x0300, 0x41, 0x02, 0x03, 0xF9, 0x24 };
            data.only           = only;
            data.softRegisters  = CSoftRegisters::Bytes {};
            (*data.softRegisters)[2] = 0x05;
            (*data.softRegisters)[3] = 0xA0;
            return data;
        }


        static std::vector<std::string> Render (CommandMode mode, const RegistersData & data)
        {
            Reply  reply;



            reply.command = "R";
            reply.verb    = DebugVerb::ShowRegisters;
            reply.mode    = mode;
            reply.data    = data;

            switch (mode)
            {
            case CommandMode::WinDbg:   WinDbgFormatter::Format (reply);   break;
            case CommandMode::Monitor:  MonitorFormatter::Format (reply);  break;
            default:                    AppleWinFormatter::Format (reply); break;
            }

            return reply.text;
        }


        TEST_METHOD (AppleWinListsEveryRcAndRsRegister)
        {
            std::vector<std::string>  lines = Render (CommandMode::AppleWin, MakeData());



            Assert::AreEqual ((size_t) 7, lines.size(), L"the CPU line, four RC lines and two RS lines");
            Assert::IsTrue   (lines[0].starts_with ("A:41"));
            Assert::AreEqual (std::string ("RC0-RC7:   00 00 05 A0 00 00 00 00"), lines[1]);
            Assert::AreEqual (std::string ("RC24-RC31: 00 00 00 00 00 00 00 00"), lines[4]);
            Assert::AreEqual (std::string ("RS0-RS7:   0000 A005 0000 0000 0000 0000 0000 0000"), lines[5]);
            Assert::AreEqual (std::string ("RS8-RS15:  0000 0000 0000 0000 0000 0000 0000 0000"), lines[6]);
        }


        TEST_METHOD (AppleWinListsOnlyTheRegisterThatWasWritten)
        {
            Assert::AreEqual (std::string ("RC2:05"),   Render (CommandMode::AppleWin, MakeData ("RC2"))[0]);
            Assert::AreEqual ((size_t) 1,               Render (CommandMode::AppleWin, MakeData ("RC2")).size());
            Assert::AreEqual (std::string ("RS1:A005"), Render (CommandMode::AppleWin, MakeData ("RS1"))[0]);
        }


        TEST_METHOD (WithoutCDebugInfoOnlyTheCpuRegistersAreListed)
        {
            RegistersData  data = MakeData();



            data.softRegisters.reset();

            Assert::AreEqual ((size_t) 1, Render (CommandMode::AppleWin, data).size());
            Assert::AreEqual ((size_t) 1, Render (CommandMode::WinDbg, data).size());
            Assert::AreEqual ((size_t) 1, Render (CommandMode::Monitor, data).size());
        }


        TEST_METHOD (WinDbgUsesLowerCaseAndEquals)
        {
            std::vector<std::string>  lines = Render (CommandMode::WinDbg, MakeData());



            Assert::AreEqual ((size_t) 7, lines.size());
            Assert::AreEqual (std::string ("rc0-rc7=   00 00 05 a0 00 00 00 00"), lines[1]);
            Assert::AreEqual (std::string ("rc2=05"), Render (CommandMode::WinDbg, MakeData ("RC2"))[0]);
        }


        TEST_METHOD (MonitorListsThemUnderItsLine)
        {
            std::vector<std::string>  lines = Render (CommandMode::Monitor, MakeData());



            Assert::AreEqual ((size_t) 7, lines.size());
            Assert::AreEqual (std::string ("RC0-RC7=   00 00 05 A0 00 00 00 00"), lines[1]);
        }
    };
}
