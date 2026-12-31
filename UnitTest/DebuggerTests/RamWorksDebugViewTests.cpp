#include "Pch.h"

#include "EmuTests/TestMachine.h"
#include "Core/MachineConfig.h"
#include "Debugger/AccessHeatMap.h"
#include "Debugger/DebugHook.h"
#include "Debugger/DebugMemoryView.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Debugger/IRunObserver.h"
#include "Debugger/MachineDebugTarget.h"
#include "Debugger/SynchronousRunDriver.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2e/RamWorksCard.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RamWorksDebugViewTests
//
//  The debugger with a RamWorks: the AUX views, the MMU panel, the memory map,
//  the heat map and breakpoints, with a bank other than 0 selected.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (RamWorksDebugViewTests)
    {
    public:

        static constexpr int       kMemoryKB     = 256;
        static constexpr Byte      kNotInstalled = 0x20;
        static constexpr Word      kProgram      = 0x0300;
        static constexpr uint64_t  kBudget       = 2000;


        class RecordingObserver : public IRunObserver
        {
        public:
            std::vector<StopEvent>  stops;

            void OnStopped (const StopEvent & stop) override { stops.push_back (stop); }
        };


        class StopAt : public DebugHook
        {
        public:
            Word  address = 0;

            bool ShouldStopBefore (Word pc) override { return pc == address; }
            bool HasPendingStop   () const override  { return false; }
        };


        struct Rig
        {
            TestMachine           machine;
            MachineDebugTarget    target;
            SynchronousRunDriver  driver;
            RecordingObserver     observer;

            Rig() :
                machine ("Apple2e", TestMachine::Slots::Empty, [] (MachineConfig & config, MachineBuildServices &)
                {
                    config.auxCard     = kpszRamWorksDevice;
                    config.auxMemoryKB = kMemoryKB;
                }),
                target  (machine),
                driver  (machine, target.GetRunHook())
            {
                target.SetRunDriver   (&driver);
                target.SetRunObserver (&observer);
                machine.PowerCycle();
            }
        };


        static void Select (TestMachine & machine, Byte bank)
        {
            machine.GetMemoryBus().WriteByte (RamWorksCard::kBankRegister, bank);
        }


        static void Load (Rig & rig, const std::vector<Byte> & code)
        {
            Cpu6502Registers  registers = rig.target.GetRegisters();



            for (size_t i = 0; i < code.size(); i++)
            {
                Assert::IsTrue (rig.target.TryPoke (static_cast<Word> (kProgram + i), code[i]));
            }

            registers.pc = kProgram;
            registers.p  = 0x34;
            rig.target.SetRegisters (registers);
        }


        static void Go (Rig & rig)
        {
            RunRequest  run;



            run.kind   = RunKind::Go;
            run.budget = kBudget;
            Assert::AreEqual (S_OK, rig.target.StartRun (run));
        }


        TEST_METHOD (TheAuxViewsAreTheSelectedBank)
        {
            struct Place { const char * space; Word address; };

            static constexpr Place  kPlaces[] = { { "AUX", 0x0080 }, { "AUX", 0x6000 }, { "AUXLC1", 0xD000 }, { "AUXLC2", 0xD000 }, { "AUXLC1", 0xE000 } };

            Rig              rig;
            DebugMemoryView  view  (rig.machine);
            Byte             value = 0;



            for (Byte bank : { 0, 1, 3 })
            {
                Select (rig.machine, bank);

                for (size_t i = 0; i < std::size (kPlaces); i++)
                {
                    Assert::IsTrue (view.TrySelectSpace (kPlaces[i].space));
                    Assert::IsTrue (view.TryPoke (kPlaces[i].address, static_cast<Byte> (bank * 0x10 + i)));
                }
            }

            for (Byte bank : { 0, 1, 3 })
            {
                Select (rig.machine, bank);

                for (size_t i = 0; i < std::size (kPlaces); i++)
                {
                    Assert::IsTrue (view.TrySelectSpace (kPlaces[i].space));
                    Assert::IsTrue (view.TryPeek (kPlaces[i].address, value));
                    Assert::AreEqual<int> (bank * 0x10 + (int) i, value, std::format (L"bank {}, place {}", bank, i).c_str());
                }
            }

            //  The processor reads the same bytes.
            rig.machine.GetMemoryBus().WriteByte (0xC009, 0);
            rig.machine.GetMemoryBus().ReadByte  (0xC08B);
            rig.machine.GetMemoryBus().ReadByte  (0xC08B);
            Assert::AreEqual<int> (0x32, rig.machine.GetMemoryBus().ReadByte (0xD000), L"bank 3, $D000 bank 1");
            Assert::AreEqual<int> (0x34, rig.machine.GetMemoryBus().ReadByte (0xE000), L"bank 3, $E000");
        }


        TEST_METHOD (ABankThatIsNotInstalledIsEmpty)
        {
            Rig              rig;
            DebugMemoryView  view  (rig.machine);
            Byte             value = 0;



            Select (rig.machine, kNotInstalled);

            for (const char * space : { "AUX", "AUXLC1", "AUXLC2" })
            {
                Word  address = (space == std::string ("AUX")) ? 0x6000 : 0xD000;



                Assert::IsTrue (view.TrySelectSpace (space));
                view.TryPoke (address, 0x5A);
                Assert::IsTrue (view.TryPeek (address, value));
                Assert::AreEqual<int> (0xFF, value);
            }

            Select (rig.machine, 0);
            Assert::IsTrue (view.TrySelectSpace ("AUX"));
            Assert::IsTrue (view.TryPeek (0x6000, value));
            Assert::AreNotEqual<int> (0x5A, value, L"the poke isn't in bank 0");
        }


        TEST_METHOD (TheMmuPanelListsTheBank)
        {
            Rig                  rig;
            TestMachine          plain ("Apple2e", TestMachine::Slots::Empty);



            Select (rig.machine, 3);
            Assert::AreEqual (std::string ("$03"), FindRow (*rig.machine.GetMmu(), "Aux bank (RamWorks)").value);
            Assert::IsFalse  (FindRow (*rig.machine.GetMmu(), "Aux bank (RamWorks)").tip.empty());

            Select (rig.machine, kNotInstalled);
            Assert::AreEqual (std::string ("$20 (not installed)"), FindRow (*rig.machine.GetMmu(), "Aux bank (RamWorks)").value);

            Assert::IsTrue   (FindRow (*plain.GetMmu(), "Aux bank (RamWorks)").value.empty(), L"there is no row without the card");
        }


        TEST_METHOD (ThePagesOfABankAreAuxMemory)
        {
            constexpr int  kPage = 0x60;
            Rig            rig;



            rig.machine.GetMemoryBus().WriteByte (0xC003, 0);

            Select (rig.machine, 3);
            Assert::IsTrue (rig.machine.GetMmu()->GetMemoryMap().pages[kPage].read  == MemorySource::Aux);
            Assert::IsTrue (rig.machine.GetMmu()->GetMemoryMap().pages[kPage].write == MemorySource::Main);
            Assert::IsTrue (rig.target.GetRegion (0x6000) == MemoryRegion::AuxRam);

            Select (rig.machine, kNotInstalled);
            Assert::IsTrue (rig.machine.GetMmu()->GetMemoryMap().pages[kPage].read  == MemorySource::None);
        }


        //  STA $2000 in two banks and in one that isn't installed, and STA
        //  $D001 in one.
        TEST_METHOD (TheHeatMapCountsEveryBankAsAux)
        {
            const std::vector<Byte>  code =
            {
                0x8D, 0x05, 0xC0,           // 0300  STA $C005    RAMWRT on
                0xA9, 0x01,                 // 0303  LDA #$01
                0x8D, 0x73, 0xC0,           // 0305  STA $C073
                0x8D, 0x00, 0x20,           // 0308  STA $2000
                0xA9, 0x03,                 // 030B  LDA #$03
                0x8D, 0x73, 0xC0,           // 030D  STA $C073
                0x8D, 0x00, 0x20,           // 0310  STA $2000
                0x8D, 0x09, 0xC0,           // 0313  STA $C009    ALTZP on
                0xAD, 0x8B, 0xC0,           // 0316  LDA $C08B
                0xAD, 0x8B, 0xC0,           // 0319  LDA $C08B
                0x8D, 0x01, 0xD0,           // 031C  STA $D001
                0xA9, kNotInstalled,        // 031F  LDA #$20
                0x8D, 0x73, 0xC0,           // 0321  STA $C073
                0x8D, 0x00, 0x20,           // 0324  STA $2000
                0x4C, 0x27, 0x03,           // 0327  JMP $0327
            };

            Rig                    rig;
            const AccessHeatMap  * map   = nullptr;
            Byte                   value = 0;



            rig.target.SetHeatMapOn (true);
            Load (rig, code);
            Go   (rig);
            map = rig.target.FoldHeatMap();

            Assert::IsNotNull (map);
            Assert::AreEqual<uint64_t> (3, map->GetTotal (HeatSpace::Cpu,  HeatKind::Write, 0x2000));
            Assert::AreEqual<uint64_t> (2, map->GetTotal (HeatSpace::Aux,  HeatKind::Write, 0x2000), L"the installed banks");
            Assert::AreEqual<uint64_t> (0, map->GetTotal (HeatSpace::Main, HeatKind::Write, 0x2000));
            Assert::AreEqual<uint64_t> (1, map->GetTotal (HeatSpace::Aux,  HeatKind::Write, 0xC001), L"$D001 in bank 1 of the language card");

            Assert::IsFalse (map->GetBankMap().TryPeek (HeatSpace::Aux, 0x2000, value), L"the selected bank isn't installed");

            Select (rig.machine, 3);
            Assert::IsTrue (map->GetBankMap().TryPeek (HeatSpace::Aux, 0x2000, value));
            Assert::AreEqual<int> (0x03, value, L"the byte is the selected bank's");
        }


        TEST_METHOD (ABreakpointStopsInEachBank)
        {
            constexpr Word           kStop = 0x6000;
            const std::vector<Byte>  code  = { 0x8D, 0x03, 0xC0 };        // 0300  STA $C003    RAMRD on
            Rig                      rig;
            StopAt                   conditions;



            conditions.address = kStop;

            for (Byte bank : { 1, 2 })
            {
                rig.machine.GetMemoryBus().WriteByte (0xC002, 0);
                rig.machine.GetMemoryBus().WriteByte (0xC005, 0);
                Select (rig.machine, bank);

                //  LDA #bank at the breakpoint, and the JMP $6000 that runs after
                //  STA $C003, both in the bank.
                rig.machine.GetMemoryBus().WriteByte (0x6000, 0xA9);
                rig.machine.GetMemoryBus().WriteByte (0x6001, bank);
                rig.machine.GetMemoryBus().WriteByte (0x0303, 0x4C);
                rig.machine.GetMemoryBus().WriteByte (0x0304, 0x00);
                rig.machine.GetMemoryBus().WriteByte (0x0305, 0x60);
                rig.machine.GetMemoryBus().WriteByte (0xC004, 0);

                Load (rig, code);
                rig.target.SetStopConditions (&conditions);
                Go (rig);

                Assert::IsFalse       (rig.observer.stops.empty());
                Assert::AreEqual<int> ((int) StopReason::Breakpoint, (int) rig.observer.stops.back().reason);
                Assert::AreEqual<int> (kStop, rig.target.GetRegisters().pc);
                Assert::AreEqual<int> (bank, rig.machine.GetMemoryBus().ReadByte (kStop + 1), L"the bank the program is in");
            }
        }


    private:
        static DiagnosticsRow FindRow (const Apple2eMmu & mmu, const std::string & label)
        {
            DiagnosticsSnapshot  snapshot;
            DiagnosticsRow       found;



            mmu.GetDiagnostics (snapshot);

            for (const DiagnosticsGroup & group : snapshot.groups)
            {
                for (const DiagnosticsRow & row : group.rows)
                {
                    found = (row.label == label) ? row : found;
                }
            }

            return found;
        }
    };
}
