#include "Pch.h"

#include "Audio/DriveAudioMixer.h"
#include "Core/MachineConfig.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Common/AppleSoftSwitchBank.h"
#include "Machines/Apple2/Common/MockingboardCard.h"
#include "TestMachine.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;


//  Long enough for a machine to clear its ROM's power-on self test and reach
//  the point where it is running its monitor, and short enough to stay well
//  inside a unit test's budget: roughly a tenth of a second of guest time.
static constexpr uint32_t  s_kBootCycles = 100000;

//  Everything from $C000 up is ROM or I/O on every Apple II. A machine that
//  survived its self test is executing there; one that fell into RAM is not.
static constexpr Word  s_kRomSpaceStart = 0xC000;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineBootTests
//
//  A machine made by the production builder, and run. MachineBuildTests has the
//  checks of a machine that is built and not run.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MachineBootTests)
{
public:

    TEST_METHOD (ABuiltMachineBootsItsRom)
    {
        TestMachine  machine ("Apple2e");
        uint64_t     spent = 0;

        machine.PowerCycle();
        spent = machine.GetRunner().RunCycles (s_kBootCycles);

        Assert::IsTrue (spent >= s_kBootCycles, L"the cycles asked for were spent");

        //  The one assertion here that depends on the wiring being RIGHT
        //  rather than merely present.
        Assert::IsTrue (machine.GetCpu()->GetPC() >= s_kRomSpaceStart,
            std::format (L"a booted //e runs from ROM; PC was ${:04X}",
                         machine.GetCpu()->GetPC()).c_str());
    }


    TEST_METHOD (TheSoftSwitchesComeUpInTextMode)
    {
        TestMachine  machine ("Apple2e");

        machine.PowerCycle();
        machine.GetRunner().RunCycles (s_kBootCycles);

        //  The reset routine puts the display back to 40-column text. These
        //  read the live bank rather than the latched mirror, which only the
        //  frame loop writes.
        Assert::IsFalse (machine.GetRefs().softSwitches->IsGraphicsMode(),
            L"a machine that has just reset shows text, not graphics");
        Assert::IsFalse (machine.GetRefs().iieSoftSwitches->Is80ColMode(),
            L"and 40 columns of it");
    }


    TEST_METHOD (EveryShippedMachineBuildsAndBoots)
    {
        //  All five, through the production builder, from the shipped JSON,
        //  with the ROMs scripts/FetchRoms.ps1 -Fixtures provides. A machine
        //  whose config asks for a device the builder cannot make, or whose
        //  ROM is not where the config says, fails here rather than on
        //  someone's desk.
        //
        //  The ][ and ][+ had never been booted by a test before this: the
        //  headless harness composed a Prng and a mock host for them and no
        //  machine at all.
        for (const char * id : { "Apple2", "Apple2Plus", "Apple2e",
                                 "Apple2eEnhanced", "Apple2c" })
        {
            TestMachine   machine (id);
            std::wstring  name (id, id + strlen (id));

            Assert::IsNotNull (machine.GetCpu(),
                std::format (L"{} must build a CPU", name).c_str());
            Assert::IsNotNull (machine.GetRefs().keyboard,
                std::format (L"{} must build a keyboard", name).c_str());
            Assert::IsNotNull (machine.GetRefs().speaker,
                std::format (L"{} must build a speaker", name).c_str());

            machine.PowerCycle();
            machine.GetRunner().RunCycles (s_kBootCycles);

            Assert::IsTrue (machine.GetCpu()->GetPC() >= s_kRomSpaceStart,
                std::format (L"{} must boot into ROM; PC was ${:04X}",
                             name, machine.GetCpu()->GetPC()).c_str());
        }
    }


    //  A Mockingboard C in slot 4 and an A in slot 5. Each one's registers are
    //  at its slot's page, its timer runs with the CPU and interrupts it, and
    //  its sound goes to the mixer.
    TEST_METHOD (TwoMockingboards_BothWork)
    {
        static constexpr Byte  kTimerLatch = 0x55;
        static constexpr Word  kProgram    = 0x0300;
        static constexpr Byte  kLoop[]     = { 0x78, 0x4C, 0x01, 0x03 };     // SEI, then a jump to itself

        for (const char * id : { "Apple2Plus", "Apple2eEnhanced" })
        {
            DriveAudioMixer  mixer;
            std::wstring     where = TextEncoding::NarrowToWide (id);
            TestMachine      machine (id, TestMachine::Slots::Empty, [&] (MachineConfig & config, MachineBuildServices & services)
            {
                SlotConfig  card;

                for (const char * device : { "mockingboard-c", "mockingboard" })
                {
                    card.slot   = config.slots.empty() ? 4 : 5;
                    card.device = device;
                    config.slots.push_back (card);
                }

                services.mockingboardAudioMixer = &mixer;
            });
            MemoryBus  & bus = machine.GetMemoryBus();



            Assert::AreEqual ((size_t) 2, machine.GetRefs().mockingboards.size(), where.c_str());
            Assert::AreEqual ((size_t) 5, mixer.GetRegisteredSourceCount(), (where + L": two PSGs a card and one voice").c_str());

            for (size_t i = 0; i < std::size (kLoop); i++)
            {
                bus.WriteByte ((Word) (kProgram + i), kLoop[i]);
            }

            machine.GetCpu()->SetPC (kProgram);

            for (int slot : { 4, 5 })
            {
                Word  base = (Word) (0xC000 + slot * 0x100);

                bus.WriteByte ((Word) (base + Via6522::kRegT1LL), (Byte) (kTimerLatch + slot));
                bus.WriteByte ((Word) (base + Via6522::kRegIer), (Byte) (Via6522::kIerSetClear | Via6522::kIrqTimer1));
                bus.WriteByte ((Word) (base + Via6522::kRegT1CH), 0);
                Assert::AreEqual ((Byte) (kTimerLatch + slot), bus.ReadByte ((Word) (base + Via6522::kRegT1LL)), where.c_str());
                Assert::IsFalse  (machine.GetInterruptController().IsAnyAsserted(), where.c_str());

                machine.GetRunner().RunCycles (0x100);
                Assert::IsTrue   (machine.GetInterruptController().IsAnyAsserted(), where.c_str());

                bus.ReadByte ((Word) (base + Via6522::kRegT1CL));
                Assert::IsFalse  (machine.GetInterruptController().IsAnyAsserted(), where.c_str());
            }
        }
    }
};
