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

        //  A tilde in `text` stands for a no-break space, which separates a
        //  register's label from its value.
        static std::string Nb (const std::string & text)
        {
            std::string  result;



            for (char ch : text)
            {
                result += (ch == '~') ? std::string ("\xC2\xA0") : std::string (1, ch);
            }

            return result;
        }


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
            Assert::AreEqual (Nb ("RC0:~~00    RC1:~~00    RC2:~~05    RC3:~~A0    RC4:~~00    RC5:~~00    RC6:~~00    RC7:~~00"), lines[1]);
            Assert::AreEqual (Nb ("RC8:~~00    RC9:~~00    RC10:~00    RC11:~00    RC12:~00    RC13:~00    RC14:~00    RC15:~00"), lines[2]);
            Assert::AreEqual (Nb ("RC24:~00    RC25:~00    RC26:~00    RC27:~00    RC28:~00    RC29:~00    RC30:~00    RC31:~00"), lines[4]);
            Assert::AreEqual (Nb ("RS0:~~0000  RS1:~~A005  RS2:~~0000  RS3:~~0000  RS4:~~0000  RS5:~~0000  RS6:~~0000  RS7:~~0000"), lines[5]);
            Assert::AreEqual (Nb ("RS8:~~0000  RS9:~~0000  RS10:~0000  RS11:~0000  RS12:~0000  RS13:~0000  RS14:~0000  RS15:~0000"), lines[6]);
        }


        TEST_METHOD (LabelAndValueAreJoinedByNoBreakSpaces)
        {
            std::vector<std::string>  lines = Render (CommandMode::AppleWin, MakeData());
            std::string               line  = lines[2];
            size_t                    at    = 0;
            size_t                    run   = 0;



            //  Every ordinary space is in a gap of four, between registers.
            for (at = line.find (' '); at != std::string::npos; at = line.find (' ', at))
            {
                run = line.find_first_not_of (' ', at) - at;

                Assert::AreEqual ((size_t) 4, run, L"an ordinary space outside a gap between registers");
                at += run;
            }
        }


        TEST_METHOD (AppleWinListsOnlyTheRegisterThatWasWritten)
        {
            Assert::AreEqual (std::string ("RC2:05"),   Render (CommandMode::AppleWin, MakeData ("RC2"))[0]);
            Assert::AreEqual ((size_t) 1,               Render (CommandMode::AppleWin, MakeData ("RC2")).size());
            Assert::AreEqual (Nb ("RS1:A005"), Render (CommandMode::AppleWin, MakeData ("RS1"))[0]);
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
            Assert::AreEqual (Nb ("rc0=~~00    rc1=~~00    rc2=~~05    rc3=~~a0    rc4=~~00    rc5=~~00    rc6=~~00    rc7=~~00"), lines[1]);
            Assert::AreEqual (Nb ("rs0=~~0000  rs1=~~a005  rs2=~~0000  rs3=~~0000  rs4=~~0000  rs5=~~0000  rs6=~~0000  rs7=~~0000"), lines[5]);
            Assert::AreEqual (std::string ("rc2=05"), Render (CommandMode::WinDbg, MakeData ("RC2"))[0]);
        }


        TEST_METHOD (MonitorListsThemUnderItsLine)
        {
            std::vector<std::string>  lines = Render (CommandMode::Monitor, MakeData());



            Assert::AreEqual ((size_t) 7, lines.size());
            Assert::AreEqual (Nb ("RC0=~~00    RC1=~~00    RC2=~~05    RC3=~~A0    RC4=~~00    RC5=~~00    RC6=~~00    RC7=~~00"), lines[1]);
        }
    };
}
