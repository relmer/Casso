#include "Pch.h"

#include "Debugger/DiagnosticsSnapshot.h"
#include "Debugger/IDiagnosticsProvider.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/Oki6242.h"
#include "HResultAssert.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Z80MachineRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Z80DiagnosticsTests
    //
    //  The panels of the SoftCard, the Z-RAM, and the Premium SoftCard IIe.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Z80DiagnosticsTests)
    {
    public:

        using Card = Z80MachineRig::Card;



        static const IDiagnosticsProvider & Find (const MachineHost & machine, const std::string & id)
        {
            const IDiagnosticsProvider  * provider = IDiagnosticsProvider::Find (machine.GetClockPanel().GetProviders(), id);



            Assert::IsNotNull (provider, TextEncoding::NarrowToWide (id).c_str());
            return *provider;
        }



        static std::string Get (const MachineHost & machine, const std::string & id, const std::string & group, const std::string & label)
        {
            DiagnosticsSnapshot  snapshot;



            Find (machine, id).GetDiagnostics (snapshot);

            for (const DiagnosticsGroup & each : snapshot.groups)
            {
                for (const DiagnosticsRow & row : each.rows)
                {
                    if (each.title == group && row.label == label)
                    {
                        return row.value;
                    }
                }
            }

            return "no row";
        }



        static size_t CountGroups (const MachineHost & machine, const std::string & id)
        {
            DiagnosticsSnapshot  snapshot;



            Find (machine, id).GetDiagnostics (snapshot);
            return snapshot.groups.size();
        }



        static std::string GetIoText (const MachineHost & machine, const std::string & id, Word address)
        {
            std::vector<DiagnosticsIoRegister>  registers;
            std::string                         text;



            Find (machine, id).AddIoRegisters (registers);

            for (const DiagnosticsIoRegister & each : registers)
            {
                text = each.address == address ? each.description : text;
            }

            return text;
        }



        static std::function<void (MachineConfig &)> WithBoard (ZRam::Model model)
        {
            return [model] (MachineConfig & config)
            {
                config.zramModel = (int) model;
                config.zramKB    = 512;
            };
        }



        static void Step (Z80MachineRig & rig, int count)
        {
            for (int i = 0; i < count; i++)
            {
                (void) rig.machine.GetRunner().StepOne();
            }
        }



        TEST_METHOD (EachCardHasAPanel)
        {
            struct { Card card; const char * id; const char * title; }  cases[] =
            {
                { Card::SoftCard, "softcard",         "Z-80 SoftCard"        },
                { Card::ZRam,     "z-ram",            "Z-RAM"                },
                { Card::Premium,  "premium-softcard", "Premium SoftCard IIe" },
            };



            for (const auto & each : cases)
            {
                Z80MachineRig  rig  (each.card);
                auto           pane = std::ranges::find_if (DebuggerLayout::GetDiagnosticsPanels(), [&each] (const DebuggerLayout::DiagnosticsPanel & panel) { return panel.id == std::string (each.id); });



                Assert::AreEqual (std::string (each.title), Find (rig.machine, each.id).GetDiagnosticsTitle());
                Assert::IsTrue   (pane != DebuggerLayout::GetDiagnosticsPanels().end(), L"the window has a pane for it");
                Assert::AreEqual (TextEncoding::NarrowToWide (each.title), std::wstring (pane->title));
                Assert::AreEqual (DebuggerLayout::GetDevicePanelOrder ("mmu"), DebuggerLayout::GetDevicePanelOrder (each.id));

                for (const auto & other : cases)
                {
                    bool  isListed = IDiagnosticsProvider::Find (rig.machine.GetClockPanel().GetProviders(), other.id) != nullptr;

                    Assert::AreEqual (other.card == each.card, isListed, L"a machine has a panel only for its card");
                }
            }
        }



        TEST_METHOD (TheSoftCardPanelHasTheProcessorAndItsTurns)
        {
            Z80MachineRig  rig (Card::SoftCard);



            Assert::AreEqual (std::string ("6502"),        Get (rig.machine, "softcard", "Processors", "Running"));
            Assert::AreEqual (std::string ("$C400-$C4FF"), Get (rig.machine, "softcard", "Processors", "Control page"));
            Assert::AreEqual (std::string ("0"),           Get (rig.machine, "softcard", "Processors", "Switches to Z80"));

            rig.Start();
            Step (rig, 3);

            Assert::AreEqual (std::string ("Z80"),         Get (rig.machine, "softcard", "Processors", "Running"));
            Assert::AreEqual (std::string ("off"),         Get (rig.machine, "softcard", "Processors", "Halted"));
            Assert::AreEqual (std::string ("1"),           Get (rig.machine, "softcard", "Processors", "Switches to Z80"));
            Assert::AreEqual (std::string ("3"),           Get (rig.machine, "softcard", "Processors", "Instructions"));

            //  A write to the page by the Z80 ends its turn, which isn't a new one.
            rig.machine.GetMemoryBus().WriteByte (0xC400, 0);
            Assert::AreEqual (std::string ("6502"),        Get (rig.machine, "softcard", "Processors", "Running"));
            Assert::AreEqual (std::string ("1"),           Get (rig.machine, "softcard", "Processors", "Switches to Z80"));

            rig.machine.GetMemoryBus().WriteByte (0xC400, 0);
            Assert::AreEqual (std::string ("2"),           Get (rig.machine, "softcard", "Processors", "Switches to Z80"));

            rig.machine.SoftReset();
            Assert::AreEqual (std::string ("0"),           Get (rig.machine, "softcard", "Processors", "Switches to Z80"));
            Assert::AreEqual (std::string ("0"),           Get (rig.machine, "softcard", "Processors", "Instructions"));
        }



        TEST_METHOD (AnEnhancedIIePanelHasThe65C02)
        {
            TestMachine  softCard ("Apple2eEnhanced", TestMachine::Slots::Empty, Z80MachineRig::With (Card::SoftCard));
            TestMachine  premium  ("Apple2eEnhanced", TestMachine::Slots::Empty, Z80MachineRig::With (Card::Premium));



            Assert::AreEqual (std::string ("65C02"), Get (softCard, "softcard", "Processors", "Running"));

            premium.GetMemoryBus().WriteByte (PremiumSoftCard::kRegisterAddress, PremiumSoftCard::kRun | PremiumSoftCard::kNotReset);
            premium.GetPremiumSoftCard()->WriteMemory (0x0000, 0x3E);           // LD A,80H
            premium.GetPremiumSoftCard()->WriteMemory (0x0001, 0x80);
            premium.GetPremiumSoftCard()->WriteMemory (0x0002, 0xED);           // LD I,A
            premium.GetPremiumSoftCard()->WriteMemory (0x0003, 0x47);
            premium.GetPremiumSoftCard()->Step();
            premium.GetPremiumSoftCard()->Step();

            Assert::AreEqual (std::string ("waiting for the 65C02"), Get (premium, "premium-softcard", "Z80", "State"));
        }



        //  The register's bit 0 is 0 in reset, and the panel's Reset is on then.
        TEST_METHOD (ThePremiumPanelsResetIsOnInReset)
        {
            Z80MachineRig        rig (Card::Premium);
            DiagnosticsSnapshot  inReset;
            DiagnosticsSnapshot  running;



            rig.machine.GetPremiumSoftCard()->GetDiagnostics (inReset);
            rig.machine.GetMemoryBus().WriteByte (PremiumSoftCard::kRegisterAddress, PremiumSoftCard::kRun | PremiumSoftCard::kNotReset);
            rig.machine.GetPremiumSoftCard()->GetDiagnostics (running);

            Assert::AreEqual (std::string ("Reset"), inReset.groups[0].rows[1].bits.back().name);
            Assert::IsTrue   (inReset.groups[0].rows[1].bits.back().set);
            Assert::IsFalse  (running.groups[0].rows[1].bits.back().set);
        }



        TEST_METHOD (AHaltedZ80IsInThePanel)
        {
            Z80MachineRig  rig (Card::SoftCard);



            rig.Start();
            rig.PutZ80 (0x0000, { 0x76 });              // HALT
            Step (rig, 1);

            Assert::AreEqual (std::string ("on"), Get (rig.machine, "softcard", "Processors", "Halted"));
        }



        TEST_METHOD (TheZRamPanelHasTheBankRegister)
        {
            TestMachine  machine ("Apple2c", WithBoard (ZRam::Model::kUltra3));



            machine.PowerCycle();
            Assert::AreEqual (std::string ("Z-RAM Ultra 3"), Get (machine, "z-ram", "Memory", "Model"));
            Assert::AreEqual (std::string ("512 KB"),        Get (machine, "z-ram", "Memory", "Memory"));
            Assert::AreEqual (std::string ("$00"),           Get (machine, "z-ram", "Memory", "Bank register"));
            Assert::AreEqual (std::string ("//c"),           Get (machine, "z-ram", "Memory", "Bank is in"));

            machine.GetMemoryBus().WriteByte (0xC073, 0x05);
            Assert::AreEqual (std::string ("$05"),           Get (machine, "z-ram", "Memory", "Bank register"));
            Assert::AreEqual (std::string ("Z-RAM"),         Get (machine, "z-ram", "Memory", "Bank is in"));

            machine.GetMemoryBus().WriteByte (0xC073, 0x7F);
            Assert::AreEqual (std::string ("$7F"),           Get (machine, "z-ram", "Memory", "Bank register"));
            Assert::AreEqual (std::string ("none"),          Get (machine, "z-ram", "Memory", "Bank is in"));

            Assert::AreEqual (std::string ("$C700-$C7FF"),   Get (machine, "z-ram", "Processors", "Control page"));
        }



        //  The Ultra 1 has only memory, the Ultra 2 has the clock, the II has the
        //  Z80, and the Ultra 3 has both.
        TEST_METHOD (AZRamPanelHasAGroupForEachPartOfTheModel)
        {
            struct { ZRam::Model model; bool hasZ80; bool hasClock; }  cases[] =
            {
                { ZRam::Model::kUltra1, false, false },
                { ZRam::Model::kUltra2, false, true  },
                { ZRam::Model::kUltra3, true,  true  },
                { ZRam::Model::kZRam2,  true,  false },
            };



            for (const auto & each : cases)
            {
                TestMachine  machine  ("Apple2c", WithBoard (each.model));
                std::string  expected = std::format ("{}{}", each.hasZ80 ? "65C02" : "no row", each.hasClock ? "$00" : "no row");
                std::string  actual   = Get (machine, "z-ram", "Processors", "Running") + Get (machine, "z-ram", "Clock", "Control E");



                Assert::AreEqual (expected, actual);
                Assert::AreEqual ((size_t) 1 + each.hasZ80 + each.hasClock, CountGroups (machine, "z-ram"));

                Assert::AreEqual (each.hasZ80,   !GetIoText (machine, "z-ram", 0xC700).empty());
                Assert::AreEqual (each.hasClock, !GetIoText (machine, "z-ram", 0xC060).empty());
                Assert::AreEqual (each.hasClock, !GetIoText (machine, "z-ram", 0xC06F).empty());
                Assert::IsFalse  (GetIoText (machine, "z-ram", 0xC073).empty());
            }
        }



        TEST_METHOD (TheClockGroupHasTheTimeAndTheRegisters)
        {
            TestMachine  machine ("Apple2c", WithBoard (ZRam::Model::kUltra2));
            HostTime     time;
            int          reads   = 0;
            ZRam       * board   = machine.GetZRam();



            time.year      = 2026;
            time.month     = 12;
            time.day       = 30;
            time.dayOfWeek = 4;
            time.hour      = 13;
            time.minute    = 45;
            time.second    = 7;

            board->SetTimeSource ([&] { reads++; return time; });

            Assert::AreEqual (HostClock::Format (time),                  Get (machine, "z-ram", "Clock", "Time"));
            Assert::AreEqual (std::string ("7 0 5 4 3 1 0 3 2 1 6 2 3"), Get (machine, "z-ram", "Clock", "Time registers"));
            Assert::AreEqual (std::string ("off"),                       Get (machine, "z-ram", "Clock", "Hold"));
            Assert::AreEqual (std::string ("$04"),                        Get (machine, "z-ram", "Clock", "Control F"));

            //  With HOLD set, the registers are at the time of the write.
            for (int i = 0; i < Oki6242::kWritesToStore; i++)
            {
                machine.GetMemoryBus().WriteByte (0xC06D, 0x01);
            }

            time.second = 59;
            Assert::AreEqual (std::string ("on"),                        Get (machine, "z-ram", "Clock", "Hold"));
            Assert::AreEqual (std::string ("7 0 5 4 3 1 0 3 2 1 6 2 3"), Get (machine, "z-ram", "Clock", "Time registers"));
        }



        //  Three writes in a row change a register, and a read starts the count
        //  again. A look at the panel isn't a read.
        TEST_METHOD (ThePanelDoesNotChangeTheClock)
        {
            TestMachine  machine ("Apple2c", WithBoard (ZRam::Model::kUltra2));



            for (int i = 0; i < Oki6242::kWritesToStore; i++)
            {
                (void) Get (machine, "z-ram", "Clock", "Time");
                machine.GetMemoryBus().WriteByte (0xC06E, 0x0A);
            }

            Assert::AreEqual (std::string ("$0A"), Get (machine, "z-ram", "Clock", "Control E"));
        }



        TEST_METHOD (ThePremiumPanelHasTheStateAndTheRegister)
        {
            Z80MachineRig     rig  (Card::Premium);
            PremiumSoftCard * card = rig.machine.GetPremiumSoftCard();



            Assert::AreEqual (std::string ("in reset"), Get (rig.machine, "premium-softcard", "Z80", "State"));
            Assert::AreEqual (std::string ("0"),        Get (rig.machine, "premium-softcard", "Z80", "Switches to Z80"));

            rig.machine.GetMemoryBus().WriteByte (PremiumSoftCard::kRegisterAddress, PremiumSoftCard::kNotReset);
            Assert::AreEqual (std::string ("stopped"),  Get (rig.machine, "premium-softcard", "Z80", "State"));

            rig.PutZ80 (0x0000, { 0x3E, 0x80,                   // LD A,80H
                                  0xED, 0x47 });                // LD I,A
            rig.machine.GetMemoryBus().WriteByte (PremiumSoftCard::kRegisterAddress, PremiumSoftCard::kRun | PremiumSoftCard::kNotReset);
            Assert::AreEqual (std::string ("running"),  Get (rig.machine, "premium-softcard", "Z80", "State"));
            Assert::AreEqual (std::string ("$41"),      Get (rig.machine, "premium-softcard", "Z80", "$C07E"));
            Assert::AreEqual (std::string ("1"),        Get (rig.machine, "premium-softcard", "Z80", "Switches to Z80"));

            card->Step();
            card->Step();
            Assert::AreEqual (std::string ("waiting for the 6502"), Get (rig.machine, "premium-softcard", "Z80", "State"));
            Assert::AreEqual (std::string ("$80"),      Get (rig.machine, "premium-softcard", "Z80", "I register"));
            Assert::AreEqual (std::string ("2"),        Get (rig.machine, "premium-softcard", "Z80", "Instructions"));

            rig.machine.GetMemoryBus().WriteByte (PremiumSoftCard::kRegisterAddress, PremiumSoftCard::kRun | PremiumSoftCard::kNotReset);
            Assert::AreEqual (std::string ("2"),        Get (rig.machine, "premium-softcard", "Z80", "Switches to Z80"));

            //  The same value again while the Z80 runs isn't a start.
            rig.machine.GetMemoryBus().WriteByte (PremiumSoftCard::kRegisterAddress, PremiumSoftCard::kRun | PremiumSoftCard::kNotReset);
            Assert::AreEqual (std::string ("2"),        Get (rig.machine, "premium-softcard", "Z80", "Switches to Z80"));

            rig.machine.PowerCycle();
            Assert::AreEqual (std::string ("0"),        Get (rig.machine, "premium-softcard", "Z80", "Switches to Z80"));
            Assert::AreEqual (std::string ("0"),        Get (rig.machine, "premium-softcard", "Z80", "Instructions"));
        }



        //  The counts go back with the machine on a step back.
        TEST_METHOD (TheCountsAreInTheSavedState)
        {
            for (Card which : { Card::SoftCard, Card::Premium })
            {
                Z80MachineRig           rig  (which);
                bool                    isPremium = which == Card::Premium;
                std::string             id        = isPremium ? "premium-softcard" : "softcard";
                std::string             group     = isPremium ? "Z80"              : "Processors";
                std::string             label     = "Instructions";
                IMachineState         * device    = isPremium ? static_cast<IMachineState *> (rig.machine.GetPremiumSoftCard()) : rig.machine.GetRefs().softCard;
                StateWriter             writer;
                std::string             count;



                rig.Start();
                Step (rig, 4);
                count = Get (rig.machine, id, group, label);
                Assert::AreNotEqual (std::string ("0"), count);
                AssertSucceeded     (device->SaveState (writer), L"SaveState");

                Step (rig, 4);
                Assert::AreNotEqual (count, Get (rig.machine, id, group, label));

                {
                    StateReader  reader (writer.GetBytes());

                    AssertSucceeded (device->LoadState (reader), L"LoadState");
                }

                Assert::AreEqual (count, Get (rig.machine, id, group, label));
            }
        }



        TEST_METHOD (TheControlAddressesHaveTips)
        {
            Z80MachineRig  softCard (Card::SoftCard);
            Z80MachineRig  premium  (Card::Premium);



            Assert::AreEqual (std::string ("Z-80 SoftCard, slot 4: a write switches between the 6502 and the Z80"), GetIoText (softCard.machine, "softcard", 0xC400));
            Assert::AreEqual (std::string ("Premium SoftCard IIe: control register"), GetIoText (premium.machine, "premium-softcard", 0xC07E));
        }
    };
}
