#include "Pch.h"

#include "Shell/MachineGamePortSink.h"

#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleGamePort.h"
#include "Machines/Apple2/Common/AppleMouse.h"
#include "Machines/Apple2/Common/SiriusJoyport.h"
#include "Machines/Apple3/Apple3AnalogInputs.h"
#include "Machines/Apple3/Apple3TimeBase.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineGamePortSinkTests
//
//  The sink decides where each game-port line lands on each machine, so the
//  tests read the answer back through the addresses the guest reads, on real
//  devices: $C061-$C063 for the buttons and the $C070 one-shot for the axes.
//
//  PB2 is the interesting line. The ][+ has it on the game port. On the //e
//  it is the Shift line, which rests at +5V, the level a button connects it
//  to, so a PB2 press changes nothing there. On the //c it is the mouse
//  button, which neither PB2 nor Shift may click.
//
////////////////////////////////////////////////////////////////////////////////

namespace ControllerTests
{
    TEST_CLASS (MachineGamePortSinkTests)
    {
    public:

        static constexpr Word      kPb0Address       = 0xC061;
        static constexpr Word      kPb1Address       = 0xC062;
        static constexpr Word      kPb2Address       = 0xC063;
        static constexpr Word      kPaddleStrobe     = 0xC070;
        static constexpr Word      kPaddle0Address   = 0xC064;
        static constexpr Byte      kButtonBit        = 0x80;
        static constexpr uint64_t  kCyclesPerUnit    = 11;


        static GamePortState MakeState (Byte x, Byte y, bool pb0, bool pb1, bool pb2)
        {
            GamePortState  state;

            state.paddle[0] = x;
            state.paddle[1] = y;
            state.buttons.set (0, pb0);
            state.buttons.set (1, pb1);
            state.buttons.set (2, pb2);
            return state;
        }


        // True when the device's paddle one-shot for `axis` is still holding
        // at `probeCycle` after a strobe at cycle 0 -- that is, the staged
        // position is greater than probeCycle / 11.
        template <typename TDevice>
        static bool IsPaddleHolding (TDevice & device, uint64_t & cycles, int axis, uint64_t probeCycle)
        {
            cycles = 0;
            device.Read (kPaddleStrobe);
            cycles = probeCycle;
            return (device.Read (static_cast<Word> (kPaddle0Address + axis)) & kButtonBit) != 0;
        }


        TEST_METHOD (Apple2Plus_WritesPaddlesAndAllThreeButtons)
        {
            std::shared_mutex    lifetime;
            AppleGamePort        port;
            uint64_t             cycles  = 0;
            GamePortTargets      targets;
            bool                 applied = false;

            port.Reset();
            port.SetCpuCycleSource (&cycles);
            targets.gamePort = &port;

            MachineGamePortSink  sink (lifetime, [&targets] { return targets; });

            applied = sink.TryApply (MakeState (100, 20, true, true, true), nullptr);

            Assert::IsTrue (applied, L"an unlocked machine must accept the write");
            Assert::IsTrue  (IsPaddleHolding (port, cycles, 0, 100 * kCyclesPerUnit - 1), L"PDL0 must hold just under 100");
            Assert::IsFalse (IsPaddleHolding (port, cycles, 0, 100 * kCyclesPerUnit + 1), L"PDL0 must expire just over 100");
            Assert::IsFalse (IsPaddleHolding (port, cycles, 1, 20 * kCyclesPerUnit + 1),  L"PDL1 must expire just over 20");
            Assert::AreEqual (kButtonBit, static_cast<Byte> (port.Read (kPb0Address) & kButtonBit), L"PB0 must read pressed");
            Assert::AreEqual (kButtonBit, static_cast<Byte> (port.Read (kPb1Address) & kButtonBit), L"PB1 must read pressed");
            Assert::AreEqual (kButtonBit, static_cast<Byte> (port.Read (kPb2Address) & kButtonBit), L"PB2 must read pressed on the ][+");
        }


        //  Joystick 1 is port A and joystick 2 port B. PB0 and PB1 are port A's
        //  switches 0 and 1 ($C061, $C063), PB2 port B's switch 0 ($C062).
        TEST_METHOD (Apple3_WritesBothPortsAxesAndSwitches)
        {
            std::shared_mutex    lifetime;
            Apple3TimeBase       timeBase;
            Apple3AnalogInputs   analog (timeBase);
            GamePortTargets      targets;
            GamePortState        state = MakeState (10, 20, true, false, true);

            state.paddle[2] = 30;
            state.paddle[3] = 40;
            state.buttons.set (3);
            targets.apple3  = &analog;

            MachineGamePortSink  sink (lifetime, [&targets] { return targets; });

            Assert::IsTrue (sink.TryApply (state, nullptr));
            Assert::AreEqual<int> (10, analog.GetAxis (0), L"port A X");
            Assert::AreEqual<int> (30, analog.GetAxis (1), L"port B X");
            Assert::AreEqual<int> (20, analog.GetAxis (2), L"port A Y");
            Assert::AreEqual<int> (40, analog.GetAxis (3), L"port B Y");
            Assert::IsTrue  (analog.IsButtonPressed (0xC061), L"PB0 is port A switch 0");
            Assert::IsFalse (analog.IsButtonPressed (0xC063), L"PB1 is port A switch 1");
            Assert::IsTrue  (analog.IsButtonPressed (0xC062), L"PB2 is port B switch 0");
            Assert::IsTrue  (analog.IsButtonPressed (0xC060), L"PB3 is port B switch 1");
        }

        //  The players swapped between the ports: player 2's paddles 2 and 3
        //  and PB2 on port A, player 1's paddles 0 and 1, PB0 and PB1 on
        //  port B.
        TEST_METHOD (Apple3_WritesEachPortFromThePlayerPluggedIntoIt)
        {
            std::shared_mutex    lifetime;
            Apple3TimeBase       timeBase;
            Apple3AnalogInputs   analog (timeBase);
            GamePortTargets      targets;
            GamePortState        state = MakeState (10, 20, false, true, true);

            state.paddle[2]       = 30;
            state.paddle[3]       = 40;
            targets.apple3        = &analog;
            targets.apple3Players = { 1, 0 };

            MachineGamePortSink  sink (lifetime, [&targets] { return targets; });

            Assert::IsTrue (sink.TryApply (state, nullptr));
            Assert::AreEqual<int> (30, analog.GetAxis (0), L"port A X");
            Assert::AreEqual<int> (10, analog.GetAxis (1), L"port B X");
            Assert::AreEqual<int> (40, analog.GetAxis (2), L"port A Y");
            Assert::AreEqual<int> (20, analog.GetAxis (3), L"port B Y");
            Assert::IsTrue  (analog.IsButtonPressed (0xC061), L"PB2 is port A switch 0");
            Assert::IsFalse (analog.IsButtonPressed (0xC063), L"player 2 has one button");
            Assert::IsFalse (analog.IsButtonPressed (0xC062), L"PB0 is port B switch 0");
            Assert::IsTrue  (analog.IsButtonPressed (0xC060), L"PB1 is port B switch 1");
        }


        TEST_METHOD (Apple3_AnEmptyPortStaysAtRest)
        {
            std::shared_mutex    lifetime;
            Apple3TimeBase       timeBase;
            Apple3AnalogInputs   analog (timeBase);
            GamePortTargets      targets;

            targets.apple3        = &analog;
            targets.apple3Players = { std::nullopt, 0 };

            MachineGamePortSink  sink (lifetime, [&targets] { return targets; });

            Assert::IsTrue (sink.TryApply (MakeState (10, 20, true, false, false), nullptr));
            Assert::AreEqual<int> (Apple3AnalogInputs::kCentered, analog.GetAxis (0), L"port A X");
            Assert::AreEqual<int> (10, analog.GetAxis (1), L"port B X");
            Assert::IsFalse (analog.IsButtonPressed (0xC061));
            Assert::IsTrue  (analog.IsButtonPressed (0xC062));
        }


        TEST_METHOD (Apple2Plus_ShiftDoesNotPressPb2)
        {
            std::shared_mutex    lifetime;
            AppleGamePort        port;
            GamePortTargets      targets;
            GamePortState        state = MakeState (127, 127, false, false, false);

            port.Reset();
            targets.gamePort  = &port;
            state.isShiftDown = true;

            MachineGamePortSink  sink (lifetime, [&targets] { return targets; });

            sink.TryApply (state, nullptr);

            Assert::AreEqual (static_cast<Byte> (0), static_cast<Byte> (port.Read (kPb2Address) & kButtonBit),
                L"the ][+ keyboard has no Shift line on the game port");
        }


        TEST_METHOD (Apple2e_WritesPaddlesAndAppleKeys)
        {
            std::shared_mutex      lifetime;
            Apple2eSoftSwitchBank  bank (nullptr);
            Apple2eKeyboard        keyboard (nullptr);
            uint64_t               cycles = 0;
            GamePortTargets        targets;

            bank.SetCpuCycleSource (&cycles);
            targets.iieSwitches = &bank;
            targets.iieKeyboard = &keyboard;

            MachineGamePortSink  sink (lifetime, [&targets] { return targets; });

            sink.TryApply (MakeState (200, 127, true, false, false), nullptr);

            Assert::IsTrue  (IsPaddleHolding (bank, cycles, 0, 200 * kCyclesPerUnit - 1), L"PDL0 must hold just under 200");
            Assert::IsFalse (IsPaddleHolding (bank, cycles, 0, 200 * kCyclesPerUnit + 1), L"PDL0 must expire just over 200");
            Assert::IsTrue  (keyboard.IsOpenApplePressed(),    L"PB0 is Open-Apple on the //e");
            Assert::IsFalse (keyboard.IsClosedApplePressed(),  L"PB1 must stay released");
        }


        TEST_METHOD (Apple2e_ShiftReadsZeroWhenPressed)
        {
            std::shared_mutex  lifetime;
            Apple2eKeyboard    keyboard (nullptr);
            GamePortTargets    targets;
            GamePortState      up       = MakeState (127, 127, false, false, false);
            GamePortState      down     = up;

            targets.iieKeyboard = &keyboard;
            down.isShiftDown    = true;

            MachineGamePortSink  sink (lifetime, [&targets] { return targets; });

            sink.TryApply (up, nullptr);
            Assert::AreEqual (kButtonBit, static_cast<Byte> (keyboard.Read (kPb2Address) & kButtonBit), L"Shift up");

            sink.TryApply (down, &up);
            Assert::AreEqual (static_cast<Byte> (0), static_cast<Byte> (keyboard.Read (kPb2Address) & kButtonBit), L"Shift down");

            sink.TryApply (up, &down);
            Assert::AreEqual (kButtonBit, static_cast<Byte> (keyboard.Read (kPb2Address) & kButtonBit), L"Shift up again");
        }


        TEST_METHOD (Apple2e_AControllersPb2ChangesNothing)
        {
            std::shared_mutex  lifetime;
            Apple2eKeyboard    keyboard (nullptr);
            GamePortTargets    targets;
            GamePortState      released = MakeState (127, 127, false, false, false);
            GamePortState      pressed  = MakeState (127, 127, false, false, true);

            targets.iieKeyboard = &keyboard;

            MachineGamePortSink  sink (lifetime, [&targets] { return targets; });

            sink.TryApply (pressed, nullptr);
            Assert::AreEqual (kButtonBit, static_cast<Byte> (keyboard.Read (kPb2Address) & kButtonBit),
                L"a pressed button connects the line to the +5V it rests at");

            // With Shift down, neither edge of the button may release it.
            released.isShiftDown = true;
            pressed.isShiftDown  = true;

            sink.TryApply (released, nullptr);
            sink.TryApply (pressed, &released);
            Assert::AreEqual (static_cast<Byte> (0), static_cast<Byte> (keyboard.Read (kPb2Address) & kButtonBit), L"PB2 pressed with Shift down");

            sink.TryApply (released, &pressed);
            Assert::AreEqual (static_cast<Byte> (0), static_cast<Byte> (keyboard.Read (kPb2Address) & kButtonBit), L"PB2 released with Shift down");
        }


        TEST_METHOD (Apple2c_LeavesTheMouseLineAlone)
        {
            std::shared_mutex      lifetime;
            Apple2eSoftSwitchBank  bank (nullptr);
            Apple2eKeyboard        keyboard (nullptr);
            AppleMouse             mouse;
            GamePortTargets        targets;
            GamePortState          state  = MakeState (127, 127, false, true, true);

            keyboard.SetMouse (&mouse);
            targets.iieSwitches = &bank;
            targets.iieKeyboard = &keyboard;

            MachineGamePortSink  sink (lifetime, [&targets] { return targets; });

            state.isShiftDown = true;
            sink.TryApply (state, nullptr);

            Assert::IsTrue   (keyboard.IsClosedApplePressed(), L"PB1 is Solid-Apple on the //c");
            Assert::IsFalse  (keyboard.IsShiftPressed(),       L"Shift must not be written where $C063 is the mouse button");
            Assert::AreEqual (kButtonBit, static_cast<Byte> (keyboard.Read (kPb2Address) & kButtonBit), L"the mouse button must read released");
        }


        TEST_METHOD (Apple2e_WritesAllFourPaddles)
        {
            std::shared_mutex      lifetime;
            Apple2eSoftSwitchBank  bank (nullptr);
            uint64_t               cycles = 0;
            GamePortTargets        targets;
            GamePortState          state  = MakeState (127, 127, false, false, false);

            bank.SetCpuCycleSource (&cycles);
            targets.iieSwitches = &bank;

            MachineGamePortSink  sink (lifetime, [&targets] { return targets; });

            state.paddle[2] = 10;
            state.paddle[3] = 200;
            sink.TryApply (state, nullptr);

            Assert::IsFalse (IsPaddleHolding (bank, cycles, 2, 10 * kCyclesPerUnit + 1),  L"PDL2 must expire just over 10");
            Assert::IsTrue  (IsPaddleHolding (bank, cycles, 3, 200 * kCyclesPerUnit - 1), L"PDL3 must hold just under 200");
        }


        TEST_METHOD (Apple2c_WritesOnlyItsTwoPaddles)
        {
            std::shared_mutex      lifetime;
            Apple2eSoftSwitchBank  bank (nullptr);
            uint64_t               cycles = 0;
            GamePortTargets        targets;
            GamePortState          state  = MakeState (10, 10, false, false, false);

            bank.SetCpuCycleSource (&cycles);
            bank.SetPaddle (2, 200);
            targets.iieSwitches = &bank;
            targets.axisCount   = 2;

            MachineGamePortSink  sink (lifetime, [&targets] { return targets; });

            state.paddle[2] = 0;
            sink.TryApply (state, nullptr);

            Assert::IsFalse (IsPaddleHolding (bank, cycles, 0, 10 * kCyclesPerUnit + 1), L"PDL0 is written on the //c");
            Assert::IsTrue  (IsPaddleHolding (bank, cycles, 2, 200 * kCyclesPerUnit - 1),
                L"PDL2 is the mouse's line on the //c, so a value held for it must not be written");
        }


        TEST_METHOD (IncrementalWrite_TouchesOnlyChangedLines)
        {
            std::shared_mutex    lifetime;
            AppleGamePort        port;
            GamePortTargets      targets;
            GamePortState        last = MakeState (127, 127, false, false, false);

            port.Reset();
            port.SetButton (1, true);   // set behind the sink's back
            targets.gamePort = &port;

            MachineGamePortSink  sink (lifetime, [&targets] { return targets; });

            sink.TryApply (MakeState (127, 127, true, false, false), &last);

            Assert::AreEqual (kButtonBit, static_cast<Byte> (port.Read (kPb0Address) & kButtonBit), L"the changed line must be written");
            Assert::AreEqual (kButtonBit, static_cast<Byte> (port.Read (kPb1Address) & kButtonBit),
                L"an unchanged line must not be rewritten from the target state");
        }


        TEST_METHOD (NoGamePort_AcceptsAndWritesNothing)
        {
            std::shared_mutex    lifetime;
            int                  lookups = 0;
            bool                 applied = false;

            MachineGamePortSink  sink (lifetime, [&lookups] { lookups++; return GamePortTargets(); });

            applied = sink.TryApply (MakeState (0, 255, true, true, true), nullptr);

            Assert::IsTrue   (applied, L"a machine with no game port must accept the state, not leave it pending forever");
            Assert::AreEqual (1, lookups, L"the devices must be looked up under the lock");
        }


        TEST_METHOD (RebuildHoldingTheMachine_RefusesTheWrite)
        {
            std::shared_mutex    lifetime;
            std::atomic<bool>    isLocked  {false};
            std::atomic<bool>    isRelease {false};
            int                  lookups   = 0;
            bool                 applied   = true;

            MachineGamePortSink  sink (lifetime, [&lookups] { lookups++; return GamePortTargets(); });

            std::thread  rebuild ([&]
            {
                std::unique_lock<std::shared_mutex>  exclusive (lifetime);

                isLocked = true;

                while (!isRelease)
                {
                    std::this_thread::yield();
                }
            });

            while (!isLocked)
            {
                std::this_thread::yield();
            }

            applied   = sink.TryApply (MakeState (0, 0, true, false, false), nullptr);
            isRelease = true;
            rebuild.join();

            Assert::IsFalse  (applied, L"a write during a rebuild must be refused so the mixer keeps it pending");
            Assert::AreEqual (0, lookups, L"no device may be touched while the rebuild holds the machine");
        }


        TEST_METHOD (Joyport_JacksReachTheJoyportOnlyWhenChanged)
        {
            std::shared_mutex    lifetime;
            SiriusJoyport        joyport;
            GamePortTargets      targets;
            GamePortState        first;
            GamePortState        second;
            Byte                 value = 0;

            targets.joyport = &joyport;
            joyport.SetAttached (true);

            MachineGamePortSink  sink (lifetime, [&targets] { return targets; });

            first.jacks.jack[JoyportJacks::kLeftJack].set (static_cast<size_t> (JoystickSwitch::Fire));
            sink.TryApply (first, nullptr);

            Assert::IsTrue   (joyport.TryReadButton (0, value));
            Assert::AreEqual<Byte> (0x00, value, L"the left jack's fire reached the Joyport");

            //  Only the right jack changes; the left jack is not rewritten, so
            //  a value planted behind the sink's back survives.
            joyport.SetJackSwitches (JoyportJacks::kLeftJack, JoystickSwitches());
            second = first;
            second.jacks.jack[JoyportJacks::kRightJack].set (static_cast<size_t> (JoystickSwitch::Fire));
            sink.TryApply (second, &first);

            Assert::IsTrue   (joyport.TryReadButton (0, value));
            Assert::AreEqual<Byte> (0x80, value, L"an unchanged jack is not written again");
        }


        TEST_METHOD (Joyport_NoneOnTheMachineIsNotAFailure)
        {
            std::shared_mutex    lifetime;
            GamePortTargets      targets;
            GamePortState        state;
            bool                 applied = false;

            MachineGamePortSink  sink (lifetime, [&targets] { return targets; });

            state.jacks.jack[JoyportJacks::kRightJack].set (static_cast<size_t> (JoystickSwitch::Up));
            applied = sink.TryApply (state, nullptr);

            Assert::IsTrue (applied, L"a //c has no Joyport, and the write still succeeds");
        }
    };
}
