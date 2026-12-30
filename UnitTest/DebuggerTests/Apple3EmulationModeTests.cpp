#include "Pch.h"

#include "DebuggerTests/HandlerTestRig.h"
#include "Debugger/Basic/BasicProgramFactory.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/Handlers/MemoryHandlers.h"
#include "Debugger/Handlers/SymbolHandlers.h"
#include "Debugger/MemoryMap.h"
#include "Debugger/Reverse/ReverseController.h"
#include "EmuTests/ReverseSessionRig.h"
#include "HResultAssert.h"
#include "Machines/Apple3/Apple3System.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3EmulationModeTests
//
//  The debugger follows an Apple /// into its Apple II emulation mode and
//  back: the machine's info, registers, switches, symbols and memory map are
//  a ][+'s in it, and after a seek in history to either side of the switch
//  the machine is the one on that side.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (Apple3EmulationModeTests)
    {
    public:

        using Rig = MachineHandlerRig<SymbolHandlers>;

        static constexpr Word  kPortDdra      = 0xFFE3;    // the E VIA's data direction register A
        static constexpr Word  kPort          = 0xFFEF;    // the E VIA's port A
        static constexpr Byte  kLockedOutputs = 0x4F;
        static constexpr Byte  kLockedPort    = 0x00;
        static constexpr Byte  kEmulationEnv  = 0xFC;      // the environment the emulation disk locks
        static constexpr Byte  kLoadingEnv    = 0x74;      // RAM at $F000, not write protected
        static constexpr Word  kEnvDdr        = 0xFFD3;    // the D VIA's data direction register A
        static constexpr Byte  kAllOutputs    = 0xFF;
        static constexpr Word  kResetVector   = 0xFFFC;
        static constexpr Byte  kResetLow      = 0x62;
        static constexpr Word  kRwtsJmp       = 0x03D9;
        static constexpr Word  kProDosGlobal  = 0xBF00;
        static constexpr Word  kDriverVector  = 0xBF1C;    // slot 6, drive 1
        static constexpr Byte  kJmp           = 0x4C;

        static constexpr const char *  kpszMonitorRoutine = "HOME";


        static std::string GetBasicReason (DebugSession & session)
        {
            std::string  reason;



            Assert::IsNull (BasicProgramFactory::Create (session, reason).get());

            return reason;
        }


        //  The writes the Apple II Emulation disk ends with.
        static void EnterEmulation (MachineHost & machine)
        {
            machine.GetApple3()->GetMmu().SetEnvironment (kEmulationEnv);
            machine.GetMemoryBus().WriteByte (kPort,     kLockedPort);
            machine.GetMemoryBus().WriteByte (kPortDdra, kLockedOutputs);
            Assert::IsTrue (machine.GetApple3()->GetMmu().IsLockedOut());
        }


        static bool HasSymbol (DebugSession & session, const std::string & name, SymbolTableId table = SymbolTableId::Main)
        {
            Word  address = 0;



            return session.GetSymbols().TryResolveIn (table, name, address);
        }


        //  A routine of the Apple II's Monitor that isn't in the Apple ///'s.
        static bool HasMonitor (DebugSession & session)
        {
            return HasSymbol (session, kpszMonitorRoutine);
        }


        static std::string Map (Rig & rig)
        {
            MemoryHandlers  memory;
            DebugCommand    command;
            Reply           reply;
            std::string     text;



            command.verb = DebugVerb::ShowMemoryMap;
            Assert::IsTrue (memory.TryExecute (rig.session, command, reply));

            for (const std::string & line : std::get<MessageData> (reply.data).lines)
            {
                text += line + "\n";
            }

            return text;
        }


        TEST_METHOD (MachineInfo_IsAnApple2Plus)
        {
            auto                               rig      = std::make_unique<Rig> ("Apple3");
            std::vector<DebugMachineRegister>  registers;
            DebugMachineInfo                   info;



            rig->target.GetMachineRegisters (registers);
            info = rig->target.GetMachineInfo();
            Assert::AreEqual (std::string ("Apple3"), info.machineId);
            Assert::IsFalse  (registers.empty(), L"E, B and Z");
            Assert::IsNotNull (rig->target.GetDisassemblyMachine (false, DebugAddress::kColon), L"SOS calls");

            EnterEmulation (rig->machine);

            rig->target.GetMachineRegisters (registers);
            info = rig->target.GetMachineInfo();
            Assert::AreEqual (std::string ("Apple2Plus"), info.machineId);
            Assert::AreEqual (std::string ("Apple2Plus"), info.name);
            Assert::AreEqual (std::string ("Disk ]["),    info.slotCards[6], L"the built-in drive");
            Assert::IsTrue   (registers.empty());
            Assert::IsFalse  (rig->target.TrySetMachineRegister ("B", 1));
            Assert::IsNull   (rig->target.GetDisassemblyMachine (false, DebugAddress::kColon), L"BRK is a BRK");
        }


        //  A project saved in the native mode has register breakpoints, which
        //  load in either mode.
        TEST_METHOD (RegisterBreakpoints_AreSetInEmulation)
        {
            auto  rig = std::make_unique<MachineHandlerRig<BreakpointHandlers>> ("Apple3");



            EnterEmulation (rig->machine);
            rig->RunOk ("BPREG BANK 02");
            Assert::AreEqual ((size_t) 1, rig->session.GetBreakpoints().GetAll().size());
        }


        TEST_METHOD (SoftSwitches_AreAnApple2s)
        {
            auto                     rig      = std::make_unique<Rig> ("Apple3");
            std::vector<SoftSwitch>  switches;



            rig->target.GetSoftSwitches (switches);
            Assert::IsTrue (switches.empty());

            EnterEmulation (rig->machine);
            (void) rig->machine.GetMemoryBus().ReadByte (0xC050);
            (void) rig->machine.GetMemoryBus().ReadByte (0xC057);
            (void) rig->machine.GetMemoryBus().ReadByte (0xC055);

            rig->target.GetSoftSwitches (switches);

            Assert::AreEqual ((size_t) 4, switches.size());
            Assert::AreEqual (std::string ("TEXT"),  switches[0].name);
            Assert::IsFalse  (switches[0].value);
            Assert::AreEqual (std::string ("PAGE2"), switches[2].name);
            Assert::IsTrue   (switches[2].value);
            Assert::AreEqual (std::string ("HIRES"), switches[3].name);
            Assert::IsTrue   (switches[3].value);
        }


        TEST_METHOD (Symbols_FollowTheModeWithTheUsersSymbolsInThem)
        {
            auto  rig  = std::make_unique<Rig> ("Apple3");
            Word  user = 0;



            Assert::IsFalse (HasMonitor (rig->session));
            rig->RunOk ("SYMMAIN MINE = 1234");

            EnterEmulation (rig->machine);
            rig->RunOk ("SYM");
            Assert::IsTrue   (HasMonitor (rig->session), L"a Monitor routine");
            Assert::IsTrue   (rig->session.GetSymbols().TryResolveIn (SymbolTableId::Main, "MINE", user));
            Assert::AreEqual ((Word) 0x1234, user);

            rig->machine.GetApple3()->GetVias().Reset();
            rig->RunOk ("SYM");
            Assert::IsFalse (HasMonitor (rig->session), L"a reset ends the mode");
            Assert::IsTrue  (HasSymbol (rig->session, "MINE"));
        }


        //  SOS runs from RAM at the ROM's addresses.
        TEST_METHOD (RomLabels_AreOnlyForTheRom)
        {
            static constexpr Word  kBlockIo = 0xF479;

            auto           rig         = std::make_unique<Rig> ("Apple3");
            Apple3Mmu    & mmu         = rig->machine.GetApple3()->GetMmu();
            Byte           environment = mmu.GetEnvironment();
            SymbolTableId  table       = SymbolTableId::User;
            std::string    name;



            mmu.SetEnvironment (environment | Apple3Mmu::kEnvRomSelect);
            Assert::IsTrue   (rig->session.GetSymbols().TryFindName (kBlockIo, name, table));
            Assert::AreEqual (std::string ("BLOCKIO"), name);

            mmu.SetEnvironment (environment & ~Apple3Mmu::kEnvRomSelect);
            Assert::IsFalse (rig->session.GetSymbols().TryFindName (kBlockIo, name, table), L"RAM");
        }


        //  SOS has its code at Applesoft's addresses.
        TEST_METHOD (Applesoft_IsOnlyInEmulation)
        {
            auto  rig = std::make_unique<Rig> ("Apple3");



            Assert::IsFalse (HasSymbol (rig->session, "FRMNUM", SymbolTableId::Basic));

            EnterEmulation (rig->machine);
            rig->RunOk ("SYM");
            Assert::IsTrue (HasSymbol (rig->session, "FRMNUM", SymbolTableId::Basic));

            rig->machine.GetApple3()->GetVias().Reset();
            rig->RunOk ("SYM");
            Assert::IsFalse (HasSymbol (rig->session, "FRMNUM", SymbolTableId::Basic), L"a reset ends the mode");
        }


        //  The machine's BASIC follows the mode: Business BASIC as an
        //  Apple ///, the Apple II's in emulation. The system bank has neither
        //  interpreter here, as with Integer BASIC in emulation.
        TEST_METHOD (TheBasicCommands_FollowTheMode)
        {
            auto  rig = std::make_unique<MachineHandlerRig<MemoryHandlers>> ("Apple3");



            rig->files.WriteAllText (L"C:\\Work\\prog.bas", "10 PRINT 1\n");

            Assert::AreEqual (std::string (BasicProgramFactory::kUnsupportedRelease), GetBasicReason (rig->session));
            rig->RunFails ("BASICLOAD prog.bas", "no Business BASIC");
            rig->RunFails ("BASICCLEAR",         "no Business BASIC");

            EnterEmulation (rig->machine);

            Assert::AreEqual (std::string (BasicProgramFactory::kNoApplesoft), GetBasicReason (rig->session));
            rig->RunFails ("BASICLOAD prog.bas", "no Applesoft BASIC");
            rig->RunFails ("BASICCLEAR",         "no Applesoft BASIC");
        }


        //  The bytes of DOS 3.3's and ProDOS's vectors are SOS's memory in the
        //  native mode, whatever they are.
        TEST_METHOD (DiskCalls_ResolveOnlyInEmulation)
        {
            auto  rig = std::make_unique<MachineHandlerRig<BreakpointHandlers>> ("Apple3");



            for (Word at : { kRwtsJmp, kProDosGlobal, kDriverVector })
            {
                rig->target.TryPoke (at,              kJmp);
                rig->target.TryPoke ((Word) (at + 1), 0x34);
                rig->target.TryPoke ((Word) (at + 2), 0x12);
            }

            rig->RunOk ("BPDISK RWTS");
            rig->RunOk ("BPDISK DRIVER");

            for (const Breakpoint & entry : rig->session.GetBreakpoints().GetAll())
            {
                Assert::IsFalse (entry.resolved.has_value(), L"SOS's memory");
            }

            EnterEmulation (rig->machine);
            rig->RunOk ("BPL");
            Assert::AreEqual ((Word) 0x1234, rig->session.GetBreakpoints().GetAll().at (0).resolved.value_or (0));
            Assert::IsTrue   (rig->session.GetBreakpoints().GetAll().at (1).resolved.has_value());

            rig->machine.GetApple3()->GetVias().Reset();
            rig->RunOk ("BPL");

            for (const Breakpoint & entry : rig->session.GetBreakpoints().GetAll())
            {
                Assert::IsFalse (entry.resolved.has_value(), L"a reset ends the mode");
            }
        }


        TEST_METHOD (Symbols_FollowTheModeInTheNextView)
        {
            auto              rig  = std::make_unique<Rig> ("Apple3");
            DebugSessionView  view;
            Word              home = 0;



            EnterEmulation (rig->machine);
            rig->session.TakeView (view);

            Assert::IsTrue (view.symbols->TryResolveIn (SymbolTableId::Main, kpszMonitorRoutine, home));
        }


        //  The Apple II's ROM is the system bank's RAM, write protected, up
        //  to $FFFF: under the lockout no VIA is in the top page.
        TEST_METHOD (TheRom_IsReadableToItsLastByte)
        {
            auto  rig   = std::make_unique<Rig> ("Apple3");
            Byte  value = 0;



            rig->machine.GetMemoryBus().WriteByte (kEnvDdr, kAllOutputs);
            rig->machine.GetApple3()->GetVias().SetEnvironment (kLoadingEnv);
            rig->machine.GetMemoryBus().WriteByte (kResetVector, kResetLow);
            rig->machine.GetApple3()->GetVias().SetEnvironment (kEmulationEnv);
            rig->machine.GetMemoryBus().WriteByte (kPort,     kLockedPort);
            rig->machine.GetMemoryBus().WriteByte (kPortDdra, kLockedOutputs);
            Assert::IsTrue (rig->machine.GetApple3()->GetMmu().IsLockedOut());

            Assert::IsTrue   (rig->target.TryPeek (kResetVector, value), L"the reset vector");
            Assert::AreEqual (kResetLow, value);
            Assert::IsTrue   (rig->target.TryPeek (kPort, value), L"RAM where the VIA was");
        }


        TEST_METHOD (MemoryMap_IsAnApple2s)
        {
            auto         rig = std::make_unique<Rig> ("Apple3");
            std::string  map;



            rig->machine.GetApple3()->GetMmu().SetEnvironment (0x74);
            rig->machine.GetApple3()->GetMmu().SetBank        (1);
            map = Map (*rig);
            Assert::IsTrue (map.find ("$2000-$9FFF  bank 1") != std::string::npos,      L"the switched bank");
            Assert::IsTrue (map.find ("$0000-$1FFF  system bank") != std::string::npos, L"the system bank");

            EnterEmulation (rig->machine);
            map = Map (*rig);
            Assert::IsTrue (map.find ("$0000-$BFFF  main RAM") != std::string::npos, L"48K");
            Assert::IsTrue (map.find ("$D000-$FFFF  ROM") != std::string::npos,      L"the Apple II's ROM");
            Assert::IsTrue (map.find ("bank") == std::string::npos);
        }


        TEST_METHOD (History_ASeekAcrossTheSwitchGivesThatSidesMachine)
        {
            static constexpr Word      kStart        = 0xB000;
            static constexpr uint64_t  kBeforeCycles = 600;
            static constexpr uint64_t  kAfterCycles  = 6000;

            auto                 rig        = std::make_unique<Rig> ("Apple3");
            MachineHost        & machine    = rig->machine;
            ReverseController    controller (machine);
            Apple3Mmu          & mmu        = machine.GetApple3()->GetMmu();
            ReverseResult        result;
            uint64_t             before     = 0;
            HRESULT              hr         = S_OK;



            mmu.SetEnvironment (kEmulationEnv & ~Apple3Mmu::kEnvWriteProtect);

            rig->Load (kStart,
            {
                0xA0, 0x00,          // LDY #$00
                0x88,                // DEY
                0xD0, 0xFD,          // BNE *-1
                0xA9, 0x00,          // LDA #$00
                0x8D, 0xEF, 0xFF,    // STA $FFEF
                0xA9, 0x4F,          // LDA #$4F
                0x8D, 0xE3, 0xFF,    // STA $FFE3
                0x4C, 0x0F, 0xB0,    // JMP *
            }, kStart);

            hr = controller.Start (ReverseSessionRig::MakeSettings (1));
            AssertSucceeded (hr, L"Start");

            machine.GetRunner().RunCycles (kBeforeCycles);
            before = machine.GetCpu()->GetTotalCycles();
            Assert::IsFalse (mmu.IsLockedOut(), L"in the delay loop");

            machine.GetRunner().RunCycles (kAfterCycles);
            Assert::IsTrue (mmu.IsLockedOut(), L"past the switch");
            rig->RunOk ("SYM");
            Assert::IsTrue (HasMonitor (rig->session));

            hr = controller.GetSeeker().SeekToCycle (before, result);
            AssertSucceeded  (hr, L"SeekToCycle before");
            rig->RunOk ("SYM");
            Assert::IsFalse  (mmu.IsLockedOut(), L"before the switch");
            Assert::AreEqual (std::string ("Apple3"), rig->target.GetMachineInfo().machineId);
            Assert::IsFalse  (HasMonitor (rig->session));

            hr = controller.GetSeeker().SeekToCycle (UINT64_MAX, result);
            AssertSucceeded  (hr, L"SeekToCycle live");
            rig->RunOk ("SYM");
            Assert::IsTrue   (mmu.IsLockedOut(), L"after the switch");
            Assert::AreEqual (std::string ("Apple2Plus"), rig->target.GetMachineInfo().machineId);
            Assert::IsTrue   (HasMonitor (rig->session));
        }
    };
}
