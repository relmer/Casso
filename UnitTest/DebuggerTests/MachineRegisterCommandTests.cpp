#include "Pch.h"

#include "Debugger/Handlers/MonitorHandlers.h"
#include "Debugger/Handlers/RegisterHandlers.h"
#include "HandlerTestRig.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRegisterCommandTests
//
//  The machine's registers outside the CPU, as the Apple ///'s E, B and Z,
//  in the register commands of each mode: listed after the 6502's, set by
//  name, and an error on a machine without them.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (MachineRegisterCommandTests)
    {
    public:

        using RegisterRig = HandlerRig<RegisterHandlers>;
        using MonitorRig  = HandlerRig<MonitorHandlers>;

        static constexpr Byte  kEnvironment = 0x77;
        static constexpr Byte  kBank        = 0x01;
        static constexpr Byte  kZeroPage    = 0x1A;


        static void ListApple3Registers (MockDebugTarget & target)
        {
            target.machineRegisters = { { "E", kEnvironment, "" }, { "B", kBank, "" }, { "Z", kZeroPage, "" } };
        }

        template <typename Rig>
        static Reply Run (Rig & rig, const std::string & line, CommandMode mode)
        {
            Reply  reply = rig.session.ExecuteLine (line, mode);



            rig.session.FormatReply (reply, mode);
            return reply;
        }

        static std::string JoinText (const Reply & reply)
        {
            std::string  text;



            for (const std::string & line : reply.text)
            {
                text += line + "\n";
            }

            return text;
        }

        static void AssertContains (const Reply & reply, const std::string & part)
        {
            std::string   text  = JoinText (reply);
            std::wstring  where = TextEncoding::NarrowToWide (text);



            Assert::IsTrue (text.find (part) != std::string::npos, where.c_str());
        }

        static Byte GetValue (const MockDebugTarget & target, const std::string & name)
        {
            for (const DebugMachineRegister & reg : target.machineRegisters)
            {
                if (reg.name == name)
                {
                    return reg.value;
                }
            }

            Assert::Fail (L"no such register");
            return 0;
        }



        TEST_METHOD (Casso_ListsMachineRegistersAfterPc)
        {
            RegisterRig  rig;



            ListApple3Registers (rig.target);
            AssertContains (Run (rig, "R", CommandMode::AppleWin), "PC:0300 E:77 B:01 Z:1A  ");
        }


        TEST_METHOD (Casso_SetsEachMachineRegister)
        {
            RegisterRig  rig;



            ListApple3Registers (rig.target);

            AssertContains (Run (rig, "R E F3", CommandMode::AppleWin), "E:F3");
            Run (rig, "R B=2", CommandMode::AppleWin);
            Run (rig, "r z 18", CommandMode::AppleWin);

            Assert::AreEqual ((int) 0xF3, (int) GetValue (rig.target, "E"));
            Assert::AreEqual ((int) 0x02, (int) GetValue (rig.target, "B"));
            Assert::AreEqual ((int) 0x18, (int) GetValue (rig.target, "Z"));
        }


        TEST_METHOD (Casso_MachineRegisterTakesAByte)
        {
            RegisterRig  rig;
            Reply        reply;



            ListApple3Registers (rig.target);
            reply = Run (rig, "R B 100", CommandMode::AppleWin);

            Assert::AreEqual ((int) CommandStatus::Error, (int) reply.status);
            Assert::AreEqual (std::string ("value out of range"), reply.error.label);
            Assert::AreEqual ((int) kBank, (int) GetValue (rig.target, "B"));
        }


        TEST_METHOD (Casso_AppleIIHasNoMachineRegisters)
        {
            RegisterRig  rig;
            Reply        reply;



            reply = Run (rig, "R E 1", CommandMode::AppleWin);

            Assert::AreEqual ((int) CommandStatus::Error, (int) reply.status);
            Assert::AreEqual (std::string ("invalid arguments"), reply.error.label);
            Assert::AreEqual (std::string ("E is not a register. The registers are A, X, Y, P, S, and PC."), reply.error.detail);
            Assert::IsTrue   (JoinText (Run (rig, "R", CommandMode::AppleWin)).find ("E:") == std::string::npos, L"the Apple II line has no E");
        }



        TEST_METHOD (WinDbg_ListsShowsAndSetsMachineRegisters)
        {
            RegisterRig  rig;



            ListApple3Registers (rig.target);

            AssertContains (Run (rig, "r", CommandMode::WinDbg),   "pc=0300 e=77 b=01 z=1a ");
            AssertContains (Run (rig, "r e", CommandMode::WinDbg), "e=77");
            AssertContains (Run (rig, "r z=18", CommandMode::WinDbg), "z=18");

            Assert::AreEqual ((int) 0x18, (int) GetValue (rig.target, "Z"));
        }


        TEST_METHOD (WinDbg_AppleIIHasNoE)
        {
            RegisterRig  rig;
            Reply        reply;



            reply = Run (rig, "r e", CommandMode::WinDbg);

            Assert::AreEqual ((int) CommandStatus::Error, (int) reply.status);
        }


        TEST_METHOD (GSSquared_SetsAMachineRegister)
        {
            RegisterRig  rig;



            ListApple3Registers (rig.target);

            AssertContains (Run (rig, "r b 2", CommandMode::GSSquared), "B:02");
            Assert::AreEqual ((int) 0x02, (int) GetValue (rig.target, "B"));
        }


        TEST_METHOD (Monitor_ShowsAndEditsMachineRegisters)
        {
            MonitorRig  rig;



            ListApple3Registers (rig.target);

            AssertContains (Run (rig, "\x05", CommandMode::Monitor), "S=FF E=77 B=01 Z=1A");
            AssertContains (Run (rig, ": 01 02 03 04 05 F7 02", CommandMode::Monitor), "E=F7 B=02 Z=1A");

            Assert::AreEqual ((int) 0xF7,      (int) GetValue (rig.target, "E"));
            Assert::AreEqual ((int) 0x02,      (int) GetValue (rig.target, "B"));
            Assert::AreEqual ((int) kZeroPage, (int) GetValue (rig.target, "Z"));
        }


        TEST_METHOD (Monitor_AppleIILineHasNoMachineRegisters)
        {
            MonitorRig   rig;
            std::string  text;



            text = JoinText (Run (rig, "\x05", CommandMode::Monitor));

            Assert::IsTrue (text.find ("S=FF") != std::string::npos, TextEncoding::NarrowToWide (text).c_str());
            Assert::IsTrue (text.find ("E=")   == std::string::npos, TextEncoding::NarrowToWide (text).c_str());
        }
    };
}
