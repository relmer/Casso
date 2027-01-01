#include "Pch.h"

#include "CaptureTests/FakeHostDialogs.h"
#include "Core/TextEncoding.h"
#include "Debugger/CapturedDebugTarget.h"
#include "Debugger/DebugViewCapture.h"
#include "Debugger/MachineDebugTarget.h"
#include "DebuggerTests/HandlerTestRig.h"
#include "EmuTests/TestMachine.h"
#include "Machines/Apple3/Apple3System.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/BankList.h"
#include "Ui/Debugger/BreakpointActions.h"
#include "Ui/Debugger/CodeAnnotations.h"
#include "Ui/Debugger/DebuggerWindow.h"
#include "Ui/Debugger/GoToAddressText.h"
#include "Ui/Debugger/InstructionLookup.h"
#include "Ui/Debugger/InstructionTouches.h"
#include "Ui/Debugger/MemoryActions.h"
#include "Ui/Debugger/MemoryBarCommands.h"
#include "Ui/Debugger/Panes/DisassemblyViewPane.h"
#include "Ui/Debugger/Panes/DisassemblyViews.h"
#include "Ui/Debugger/Panes/MemoryPane.h"
#include "Ui/Debugger/Panes/MemoryWindows.h"
#include "Ui/Debugger/Panes/WatchesPane.h"
#include "Ui/Debugger/SymbolActions.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BankViewTests
//
//  A disassembly view, a memory window and the watches on a machine with
//  banks: the snapshot's bytes in a view of one bank, the list a bank is
//  chosen from, the Bank columns, and the commands on a line or a byte of a
//  bank that isn't mapped.
//
////////////////////////////////////////////////////////////////////////////////

namespace BankViewTests
{
    static constexpr Byte  kBank0Byte = 0xEA;       // NOP
    static constexpr Byte  kBank2Byte = 0x60;       // RTS
    static constexpr Word  kInBank    = 0x3000;
    static constexpr int   kLines     = 8;





    static std::vector<DebugMemorySpace>  MakeSpaces()
    {
        return { { "BANK0",  0x2000, 0x9FFF }, { "BANK1",  0x2000, 0x9FFF }, { "BANK2", 0x2000, 0x9FFF },
                 { "SYSTEM", 0x0000, 0x1FFF }, { "SYSTEM", 0xA000, 0xFFFF }, { "ROM",   0xF000, 0xFFFF } };
    }





    //  An Apple /// with bank 0 mapped, NOPs there and RTSs in bank 2, and a
    //  session over a capture of it, as the window's panes are built.
    struct CaptureRig
    {
        TestMachine                         machine   { "Apple3" };
        MachineDebugTarget                  live      { machine };
        std::shared_ptr<DebugViewCapture>   capture   = std::make_shared<DebugViewCapture>();
        CapturedDebugTarget                 captured;
        RecordingNotificationSink           sink;
        DebugSession                        session   { captured, sink, RunState::Paused };
        std::unique_ptr<DebuggerViewState>  viewState = std::make_unique<DebuggerViewState>();     // too large for the stack
        DebuggerViewState                 & view      = *viewState;

        CaptureRig()
        {
            Cpu6502Registers  registers;



            machine.PowerCycle();
            machine.GetApple3()->GetMmu().SetBank (0);

            registers    = live.GetRegisters();
            registers.pc = kInBank;
            live.SetRegisters (registers);

            for (Word at = 0; at < 0x100; at++)
            {
                (void) live.TryPoke (DebugAddress::MakeBank (0, (Word) (kInBank + at)), kBank0Byte);
                (void) live.TryPoke (DebugAddress::MakeBank (2, (Word) (kInBank + at)), kBank2Byte);
            }

            Take();
            view.GetCodeViews().SetCodeLines (kLines);
        }

        void  Take()
        {
            DebugViewCapture::Take (live, CallRecord(), 0, 0, *capture);
            captured.SetCapture (capture);
        }

        DebuggerViewSnapshot  Build() { return view.BuildCaptured (session, true); }
    };





    //  A host with a list of each call's arguments.
    class BankHost : public IDebuggerWindowHost
    {
    public:
        void  RunDebuggerCommand      (const std::string & line)                 override { commands.push_back (line); }
        void  PauseDebugger           ()                                         override {}
        void  SetDebuggerCodeLines    (int, int)                                 override {}
        void  SetDebuggerCodeAddress  (std::optional<Word> address, int)         override { plain.push_back (address.value_or (0)); }
        void  SetDebuggerCodeSpace    (const std::string & space, Word address, bool isTop, int view) override { spaces.push_back (std::format ("{} {:04X} {} {}", space, address, isTop, view)); }
        void  SetDebuggerCodeTop      (Word, int)                                override {}
        void  SetDebuggerFollowView   (int)                                      override {}
        void  CloseDebuggerCodeView   (int)                                      override {}
        void  SetDebuggerMemoryWindow (int, std::optional<Word>)                 override {}
        void  SetDebuggerTraceTop     (std::optional<uint64_t>)                  override {}
        void  GoToDebuggerMemory      (int id, const std::string & text)         override { goTos.push_back (std::format ("{} {}", id, text)); }
        void  ScrollDebuggerCode      (int, int)                                 override {}
        void  OnDebuggerWindowClosed  ()                                         override {}
        void  SetDebuggerKeyScheme    (const std::string &)                      override {}
        void  SetDebuggerLayout       (const std::string &)                      override {}
        void  SetDebuggerOpenViews    (const std::string &)                      override {}
        void  SetDebuggerPlacement    (const RECT &)                             override {}

        void  RunDebuggerCommandInMode (const std::string &, CommandMode) override {}
        void  RunDebuggerAction       (const DebuggerAction & action)   override { actions.push_back (action); }

        bool  TakeDebuggerUpdate (std::shared_ptr<const DebuggerViewSnapshot> &, std::vector<std::string> &) override { return false; }
        bool  TryGetDebuggerPlacement (RECT &)                                   override { return false; }

        IHostDialogs &  GetHostDialogs()         noexcept override { return m_dialogs; }
        std::string     GetDebuggerKeyScheme()            override { return {}; }
        std::string     GetDebuggerLayout()               override { return {}; }
        std::string     GetDebuggerOpenViews()            override { return {}; }

        SourceLookup  FindDebuggerSource         (const DebugSourceFile &, const std::wstring &, const std::string &)                     override { return {}; }
        SourceLookup  MatchDroppedDebuggerSource (const std::vector<DebugSourceFile> &, const std::wstring &, const std::string &, int &) override { return {}; }

        std::vector<std::string>     goTos;
        std::vector<std::string>     commands;
        std::vector<std::string>     spaces;
        std::vector<Word>            plain;
        std::vector<DebuggerAction>  actions;

    private:
        FakeHostDialogs  m_dialogs;
    };





    class BankWindow : public DebuggerWindow
    {
    public:
        BankWindow (const CassoTheme & theme, IDebuggerWindowHost & host)
        {
            m_look.SetTheme (&theme);
            m_host = &host;
        }

        using DebuggerWindow::OnCreate;
        using DebuggerWindow::TakeSnapshot;
        using DebuggerWindow::FindPaneForTest;
        using DebuggerWindow::GetCodeGroup;
        using DebuggerWindow::GetMemoryGroup;
    };





    //  A paused Apple ///, with view 1 in bank 2 while bank 0 is mapped, and
    //  memory window 1 in bank 2.
    static std::shared_ptr<DebuggerViewSnapshot>  MakeSnapshot (const std::string & space)
    {
        auto                                snapshot = std::make_shared<DebuggerViewSnapshot>();
        DebuggerViewSnapshot::CodeLine      line;
        DebuggerViewSnapshot::MemoryWindow  memory;



        line.address      = kInBank;
        line.bytes        = "60";
        line.instruction  = "RTS";
        line.space        = DebugAddress::MakeBank (space.empty() ? 0 : 2, kInBank);
        line.isMapped     = space.empty();
        line.commandSpace = space;

        memory.id      = 1;
        memory.first   = kInBank;
        memory.space   = space;
        memory.bytes   = std::vector<std::optional<Byte>> (16, kBank2Byte);
        memory.regions = std::vector<MemoryRegion>        (16, MemoryRegion::MainRam);

        snapshot->isPaused      = true;
        snapshot->hasBanks      = true;
        snapshot->spaces        = MakeSpaces();
        snapshot->pc            = 0x4000;
        snapshot->codeViews[0]  = { line };
        snapshot->code          = snapshot->codeViews[0];
        snapshot->codeSpace[0]  = space;
        snapshot->codeOpen[0]   = true;
        snapshot->memoryWindows = { memory };
        return snapshot;
    }





    static bool  HasEntry (const DxuiToolbar & bar, int id)
    {
        for (int i = 0; i < bar.GetEntryCount(); i++)
        {
            if (bar.GetEntryCommandId (i) == id)
            {
                return true;
            }
        }

        return false;
    }





    static bool  HasRow (const PaneMenuItems & items, const std::wstring & label)
    {
        return std::ranges::any_of (items, [&label] (const auto & item) { return item.first == label; });
    }





    TEST_CLASS (BankViewTests)
    {
    public:

        TEST_METHOD (ACaptureResolvesEveryAddressAsTheMachineDoes)
        {
            CaptureRig  rig;



            for (uint32_t at = 0; at <= 0xFFFF; at++)
            {
                if (!(rig.captured.ResolveCurrentView ((Word) at) == rig.live.ResolveCurrentView ((Word) at)))
                {
                    Assert::Fail (std::format (L"${:04X}", at).c_str());
                }
            }
        }

        TEST_METHOD (ACaptureReadsEachSpaceAsTheMachineDoes)
        {
            CaptureRig                     rig;
            std::vector<DebugMemorySpace>  spaces;
            std::vector<DebugMemorySpace>  live;
            Byte                           captured = 0;
            Byte                           expected = 0;



            rig.captured.GetMemorySpaces (spaces);
            rig.live.GetMemorySpaces     (live);
            Assert::AreEqual (live.size(), spaces.size());

            for (const DebugMemorySpace & space : spaces)
            {
                Assert::IsTrue (rig.captured.TrySelectMemorySpace (space.word));
                Assert::IsTrue (rig.live.TrySelectMemorySpace     (space.word));

                for (uint32_t at = space.first; at <= space.last; at++)
                {
                    bool  isRead     = rig.captured.TryPeek ((Word) at, captured);
                    bool  isExpected = rig.live.TryPeek     ((Word) at, expected);

                    if (isRead != isExpected || (isRead && captured != expected))
                    {
                        Assert::Fail (std::format (L"{:04X}", at).c_str());
                    }
                }
            }

            (void) rig.live.TrySelectMemorySpace     (std::string());
            Assert::IsTrue   (rig.captured.TrySelectMemorySpace (std::string()));
            Assert::IsTrue   (rig.captured.TryPeek (kInBank, captured));
            Assert::AreEqual (kBank0Byte, captured, L"the current view again");
            Assert::IsFalse  (rig.captured.TrySelectMemorySpace ("BANK9"));
        }

        //  LDA ($50),Y in bank 0, whose pointer has an extension byte that
        //  sends the access to bank 1. The watches for the instruction have
        //  bank 1's byte and symbol, and the line has the resolved access, as
        //  the live machine lists it.
        TEST_METHOD (ASessionReadsABankFromItsFirstByte)
        {
            constexpr Word             kOffset = 0x0201;
            constexpr Word             kSystem = 0xA000;
            constexpr Byte             kValue  = 0x5A;
            TestMachine                machine { "Apple3" };
            MachineDebugTarget         live    { machine };
            RecordingNotificationSink  sink;
            DebugSession               session { live, sink, RunState::Paused };
            Byte                       value   = 0;



            machine.PowerCycle();

            Assert::IsTrue   (live.TryPoke (DebugAddress::MakeBank (0, (Word) (DebugAddress::kFirstBanked + kOffset)), kValue));
            Assert::IsTrue   (live.TryPoke (DebugAddress::MakeSystem (kSystem), (Byte) (kValue + 1)));

            Assert::IsTrue   (session.TryPeekBank (0, kOffset, value));
            Assert::AreEqual (kValue, value, L"the offset counts from the bank's first byte");

            Assert::IsTrue   (session.TryPeekBank (IDebugExpressionContext::kSystemBank, kSystem, value));
            Assert::AreEqual ((Byte) (kValue + 1), value, L"the system bank is read at its address");

            Assert::IsFalse  (session.TryPeekBank (14, kOffset, value), L"a bank the machine doesn't have");
        }


        TEST_METHOD (AnExtendedAccessIsWatchedInItsBank)
        {
            static constexpr Byte  kZeroPage  = 0x1A;
            static constexpr Word  kPointer   = 0x1A50;      // $50 in the zero page in use
            static constexpr Word  kExtension = 0x1651;
            static constexpr Byte  kInBank1   = 0x5C;
            CaptureRig             rig;
            DebuggerViewSnapshot   snapshot;
            DebugAddress           access;
            std::string            text;
            auto                   poke       = [&rig] (const DebugAddress & at, Byte value) { Assert::IsTrue (rig.live.TryPoke (at, value)); };



            rig.machine.GetApple3()->GetMmu().SetZeroPage (kZeroPage);
            poke (DebugAddress::MakeBank   (0, kInBank),                0xB1);
            poke (DebugAddress::MakeBank   (0, (Word) (kInBank + 1)),   0x50);
            poke (DebugAddress::MakeSystem (kPointer),                  0x10);
            poke (DebugAddress::MakeSystem ((Word) (kPointer + 1)),     0x4A);
            poke (DebugAddress::MakeSystem (kExtension),                0x81);
            poke (DebugAddress::MakeBank   (1, 0x6A10),                 kInBank1);
            rig.session.GetSymbols().Add (SymbolTableId::User, "INBANK1", DebugAddress::MakeBank (1, 0x6A10));
            rig.session.GetSymbols().Add (SymbolTableId::User, "INBANK0", DebugAddress::MakeBank (0, 0x4A10));
            rig.Take();

            Assert::IsTrue    (rig.live.TryGetStopAccess (access));
            Assert::IsTrue    (access == DebugAddress::MakeBank (1, 0x6A10));
            Assert::IsTrue    (rig.captured.TryGetStopAccess (access));
            Assert::IsTrue    (access == DebugAddress::MakeBank (1, 0x6A10));
            Assert::IsNotNull (rig.captured.GetDisassemblyMachine (true, DebugAddress::kColon));
            Assert::IsTrue    (rig.captured.GetDisassemblyMachine (true, DebugAddress::kColon)->TryGetResolvedAccess (kInBank, text));
            Assert::AreEqual  (std::string ("BANK1:6A10"), text);
            Assert::IsFalse   (rig.captured.GetDisassemblyMachine (false, DebugAddress::kColon)->TryGetResolvedAccess (kInBank, text), L"no stop");

            snapshot = rig.Build();

            auto  found = std::ranges::find_if (snapshot.autoWatches, [] (const DebuggerViewSnapshot::AutoWatchLine & line) { return line.key == "M:BANK1:6A10"; });
            Assert::IsTrue   (found != snapshot.autoWatches.end(), L"the access in its bank");
            Assert::AreEqual (std::string ("INBANK1 BANK1:$6A10"), found->label);
            Assert::AreEqual (std::string ("5C"), found->value);
            Assert::IsTrue   (std::ranges::any_of (snapshot.autoWatches, [] (const DebuggerViewSnapshot::AutoWatchLine & line) { return line.key == "M:0050"; }), L"the pointer");
        }

        //  The code line at the stop has the bank's address and byte, and its
        //  result is the one the machine will produce: the load reads bank 1's
        //  byte and the store writes there.
        TEST_METHOD (AnExtendedAccessIsOnItsCodeLine)
        {
            static constexpr Byte                  kZeroPage  = 0x1A;
            static constexpr Word                  kPointer   = 0x1A50;      // $50 in the zero page in use
            static constexpr Word                  kExtension = 0x1651;
            static constexpr Byte                  kInBank1   = 0x5C;
            static constexpr Byte                  kInBank0   = 0x11;
            static constexpr Byte                  kLoad      = 0xB1;        // LDA ($50),Y
            static constexpr Byte                  kStore     = 0x91;        // STA ($50),Y
            CaptureRig                             rig;
            Cpu6502Registers                       registers;
            InstructionTouches::Result             touches;
            std::optional<DisassemblyLine>         line;
            DebuggerViewSnapshot::AnnotationParts  parts;
            std::string                            effect;
            auto                                   poke       = [&rig] (const DebugAddress & at, Byte value) { Assert::IsTrue (rig.live.TryPoke (at, value)); };



            rig.machine.GetApple3()->GetMmu().SetZeroPage (kZeroPage);
            poke (DebugAddress::MakeBank   (0, kInBank),                kLoad);
            poke (DebugAddress::MakeBank   (0, (Word) (kInBank + 1)),   0x50);
            poke (DebugAddress::MakeSystem (kPointer),                  0x10);
            poke (DebugAddress::MakeSystem ((Word) (kPointer + 1)),     0x4A);
            poke (DebugAddress::MakeSystem (kExtension),                0x81);
            poke (DebugAddress::MakeBank   (1, 0x6A10),                 kInBank1);
            poke (DebugAddress::MakeBank   (0, 0x4A10),                 kInBank0);
            rig.Take();

            registers = rig.captured.GetRegisters();
            touches   = InstructionTouches::FindInSession (rig.session, registers, kInBank, 2);
            line      = InstructionLookup::GetInstructionAt (rig.session, kInBank);

            Assert::IsTrue   (touches.extendedAt.has_value() && *touches.extendedAt == DebugAddress::MakeBank (1, 0x6A10));
            Assert::AreEqual (kInBank1, touches.after.a, L"the load reads bank 1's byte");
            Assert::IsTrue   (line.has_value());

            parts = CodeAnnotations::GetAnnotationParts (rig.session, *line, registers, touches);
            Assert::AreEqual (std::string ("BANK1:6A10=5C"), parts.operandValue);

            //  An instruction that isn't at the PC is listed in the current view.
            touches = InstructionTouches::FindInSession (rig.session, registers, (Word) (kInBank + 2), 2);
            Assert::IsFalse  (touches.extendedAt.has_value());

            poke (DebugAddress::MakeBank (0, kInBank), kStore);
            rig.Take();

            touches = InstructionTouches::FindInSession (rig.session, registers, kInBank, 2);
            effect  = CodeAnnotations::GetEffect (rig.session, registers, touches, (Word) (kInBank + 2));

            Assert::IsTrue   (effect.find (std::format ("BANK1:6A10={:02X}", registers.a)) != std::string::npos, TextEncoding::NarrowToWide (effect).c_str());
            Assert::IsTrue   (effect.find ("$4A10") == std::string::npos, TextEncoding::NarrowToWide (effect).c_str());
        }

        //  A breakpoint in a bank that isn't mapped has its bank's symbol, and
        //  the address is not one the current view has.
        TEST_METHOD (AnExtendedAccessIsListedOnlyInTheBankAtThePc)
        {
            static constexpr Byte        kZeroPage  = 0x1A;
            static constexpr Word        kPointer   = 0x1A50;      // $50 in the zero page in use
            static constexpr Word        kExtension = 0x1651;
            static constexpr Byte        kLoad      = 0xB1;        // LDA ($50),Y
            CaptureRig                   rig;
            IDebugTarget               * targets[]  = { &rig.live, &rig.captured };
            const IDisassemblyMachine  * machine    = nullptr;
            std::string                  text;
            auto                         poke       = [&rig] (const DebugAddress & at, Byte value) { Assert::IsTrue (rig.live.TryPoke (at, value)); };



            rig.machine.GetApple3()->GetMmu().SetZeroPage (kZeroPage);

            for (Byte bank : { (Byte) 0, (Byte) 2 })
            {
                poke (DebugAddress::MakeBank (bank, kInBank),              kLoad);
                poke (DebugAddress::MakeBank (bank, (Word) (kInBank + 1)), 0x50);
            }

            poke (DebugAddress::MakeSystem (kPointer),              0x10);
            poke (DebugAddress::MakeSystem ((Word) (kPointer + 1)), 0x4A);
            poke (DebugAddress::MakeSystem (kExtension),            0x81);
            rig.Take();

            for (IDebugTarget * target : targets)
            {
                for (const char * word : { "", "BANK0", "BANK2" })
                {
                    bool  isAtPc = std::string (word) != "BANK2";



                    Assert::IsTrue   (target->TrySelectMemorySpace (word));
                    machine = target->GetDisassemblyMachine (true, DebugAddress::kColon);
                    Assert::IsNotNull (machine);
                    Assert::AreEqual (isAtPc, machine->TryGetResolvedAccess (kInBank, text), TextEncoding::NarrowToWide (word).c_str());
                }

                Assert::AreEqual (std::string ("BANK1:6A10"), text);
                Assert::IsTrue   (target->TrySelectMemorySpace (std::string()));
            }
        }


        TEST_METHOD (ABreakpointIsLabeledInItsBank)
        {
            CaptureRig            rig;
            DebuggerViewSnapshot  snapshot;



            rig.session.GetSymbols().Add (SymbolTableId::User, "INBANK0", DebugAddress::MakeBank (0, kInBank));
            rig.session.GetSymbols().Add (SymbolTableId::User, "INBANK2", DebugAddress::MakeBank (2, kInBank));
            (void) rig.session.GetBreakpoints().AddAddress (DebugAddress::MakeBank (2, kInBank), 0);

            snapshot = rig.Build();

            Assert::AreEqual ((size_t) 1, snapshot.breakpoints.size());
            Assert::AreEqual (std::string ("INBANK2"), snapshot.breakpoints.front().label);
            Assert::IsFalse  (snapshot.IsMapped (DebugAddress::MakeBank (2, kInBank)));
            Assert::IsTrue   (snapshot.IsMapped (DebugAddress::MakeBank (0, kInBank)));
            Assert::IsTrue   (snapshot.IsMapped (DebugAddress (kInBank)));
        }

        TEST_METHOD (TheSelectedBankCoversOnlyItsAddresses)
        {
            CaptureRig  rig;



            for (IDebugTarget * target : { static_cast<IDebugTarget *> (&rig.live), static_cast<IDebugTarget *> (&rig.captured) })
            {
                Assert::IsTrue (target->ResolveSelectedView (kInBank) == DebugAddress::MakeBank (0, kInBank), L"the mapped bank");

                Assert::IsTrue (target->TrySelectMemorySpace ("BANK2"));
                Assert::IsTrue (target->ResolveSelectedView (kInBank) == DebugAddress::MakeBank (2, kInBank));
                Assert::IsTrue (target->ResolveSelectedView (0x0300)  == target->ResolveCurrentView (0x0300), L"not in a bank");

                Assert::IsTrue (target->TrySelectMemorySpace (std::string()));
                Assert::IsTrue (target->ResolveSelectedView (kInBank) == DebugAddress::MakeBank (0, kInBank));
            }
        }

        TEST_METHOD (AViewOfABankHasThatBanksBytes)
        {
            CaptureRig            rig;
            DebuggerViewSnapshot  snapshot;



            rig.view.GetCodeViews().SetCodeSpace ("BANK2", kInBank, true);
            snapshot = rig.Build();

            Assert::IsTrue   (snapshot.hasBanks);
            Assert::AreEqual (std::string ("BANK2"), snapshot.codeSpace[0]);
            Assert::AreEqual (kInBank, snapshot.codeViews[0].front().address);

            for (const DebuggerViewSnapshot::CodeLine & line : snapshot.codeViews[0])
            {
                Assert::AreEqual (std::string ("60"), line.bytes);
                Assert::IsTrue   (line.space == DebugAddress::MakeBank (2, line.address));
                Assert::IsFalse  (line.isMapped);
                Assert::IsFalse  (line.isCurrent, L"the PC is in bank 0");
            }
        }

        TEST_METHOD (TheCurrentViewListsTheMappedBank)
        {
            CaptureRig            rig;
            DebuggerViewSnapshot  snapshot;
            bool                  hasPc = false;



            rig.view.GetCodeViews().SetCodeSpace ("BANK2", kInBank, true);
            (void) rig.Build();
            rig.view.GetCodeViews().SetCodeSpace (std::string(), kInBank, true);
            snapshot = rig.Build();

            Assert::IsTrue (snapshot.codeSpace[0].empty());

            for (const DebuggerViewSnapshot::CodeLine & line : snapshot.codeViews[0])
            {
                hasPc = hasPc || line.isCurrent;
                Assert::AreEqual (std::string ("EA"), line.bytes);
                Assert::IsTrue   (line.space == DebugAddress::MakeBank (0, line.address));
                Assert::IsTrue   (line.isMapped && line.commandSpace.empty());
            }

            Assert::IsTrue (hasPc);
        }

        TEST_METHOD (ScrollingStaysInTheBank)
        {
            CaptureRig            rig;
            DebuggerViewSnapshot  snapshot;



            rig.view.GetCodeViews().SetCodeSpace ("BANK2", kInBank, true);
            (void) rig.Build();
            rig.view.GetCodeViews().ScrollCode (3);
            snapshot = rig.Build();

            Assert::AreEqual (std::string ("BANK2"), snapshot.codeSpace[0]);
            Assert::AreEqual ((Word) (kInBank + 3), snapshot.codeViews[0].front().address);
            Assert::AreEqual (std::string ("60"), snapshot.codeViews[0].front().bytes);
        }

        TEST_METHOD (GoingToAPlainAddressLeavesTheBank)
        {
            CaptureRig            rig;
            DebuggerViewSnapshot  snapshot;



            rig.view.GetCodeViews().SetCodeSpace ("BANK2", kInBank, true);
            (void) rig.Build();
            rig.view.GetCodeViews().CenterCodeOn (kInBank);
            snapshot = rig.Build();

            Assert::IsTrue   (snapshot.codeSpace[0].empty());
            Assert::AreEqual (std::string ("EA"), snapshot.codeViews[0].back().bytes);
        }

        TEST_METHOD (AFindInABankSearchesItsLines)
        {
            //  Past the first bytes, which RAM below them can list as the end of a
            //  SOS call.
            static constexpr Word  kPastStart = kInBank + 0x10;
            CaptureRig             rig;
            DebuggerViewSnapshot   snapshot;



            rig.view.GetCodeViews().SetCodeSpace ("BANK2", kInBank, true);
            Assert::IsNull (rig.Build().codeSpaceFind[0].get(), L"made only for a find");

            rig.view.GetCodeViews().RequestFindText();
            snapshot = rig.Build();
            Assert::IsNotNull (snapshot.codeSpaceFind[0].get());

            auto  found = std::ranges::find_if (*snapshot.codeSpaceFind[0], [] (const DebuggerViewSnapshot::CodeLine & line) { return line.address == kPastStart; });

            Assert::IsTrue   (found != snapshot.codeSpaceFind[0]->end());
            Assert::AreEqual (std::string ("60"), found->bytes);
            Assert::IsTrue   (rig.Build().codeSpaceFind[0] == snapshot.codeSpaceFind[0], L"and not made again while nothing changes");
        }

        TEST_METHOD (ABreakpointInAnotherBankIsNotOnTheLine)
        {
            CaptureRig  rig;



            (void) rig.session.GetBreakpoints().AddAddress (DebugAddress::MakeBank (2, kInBank), kInBank);

            Assert::IsFalse (HasBreakpointAt (rig.Build(), kInBank), L"bank 0 is mapped");

            rig.view.GetCodeViews().SetCodeSpace ("BANK2", kInBank, true);
            Assert::IsTrue (HasBreakpointAt (rig.Build(), kInBank));
        }

        static bool  HasBreakpointAt (const DebuggerViewSnapshot & snapshot, Word address)
        {
            return std::ranges::any_of (snapshot.codeViews[0], [address] (const DebuggerViewSnapshot::CodeLine & line) { return line.address == address && line.hasBreakpoint; });
        }

        TEST_METHOD (AMemoryWindowOfABankFindsInItsBytes)
        {
            CaptureRig            rig;
            DebuggerViewSnapshot  snapshot;



            rig.view.GetMemoryWindows().SetMemoryAddress     (kInBank);
            rig.view.GetMemoryWindows().SetMemoryWindowSpace (1, "BANK2");
            snapshot = rig.Build();

            Assert::AreEqual  (std::string ("BANK2"), snapshot.memoryWindows[0].space);
            Assert::AreEqual  (kBank2Byte, *snapshot.memoryWindows[0].bytes[0]);
            Assert::IsNotNull (snapshot.memoryWindows[0].image.get());
            Assert::AreEqual  (kBank2Byte, snapshot.memoryWindows[0].image->bytes[kInBank]);
        }

        TEST_METHOD (TheListHasTheCurrentViewThenEachSpaceOnce)
        {
            std::string                     chosen = "BANK2";
            std::vector<std::wstring>       labels;
            std::vector<DxuiPopupMenuItem>  items  = BankList::BuildItems (MakeSpaces(), [&chosen] { return chosen; }, [&chosen] (const std::string & word) { chosen = word; });



            for (const DxuiPopupMenuItem & item : items)
            {
                labels.push_back (item.command->label);
            }

            Assert::IsTrue  (labels == std::vector<std::wstring> { L"Current view", L"Bank 0", L"Bank 1", L"Bank 2", L"System bank", L"ROM" });
            Assert::IsTrue  (items[3].command->isChecked());
            items[4].command->dispatch();
            Assert::AreEqual (std::string ("SYSTEM"), chosen);
            Assert::IsFalse (items[3].command->isChecked());
            Assert::IsTrue  (items[4].command->isChecked());
        }

        TEST_METHOD (AnAddressOutsideTheSpaceMovesToIt)
        {
            Assert::AreEqual ((Word) 0x3000, BankList::GetAddressIn (MakeSpaces(), "BANK2",  0x3000));
            Assert::AreEqual ((Word) 0x2000, BankList::GetAddressIn (MakeSpaces(), "BANK2",  0xF000));
            Assert::AreEqual ((Word) 0x1000, BankList::GetAddressIn (MakeSpaces(), "SYSTEM", 0x1000));
            Assert::AreEqual ((Word) 0xA000, BankList::GetAddressIn (MakeSpaces(), "SYSTEM", 0x3000));
            Assert::AreEqual ((Word) 0x3000, BankList::GetAddressIn (MakeSpaces(), std::string(), 0x3000));
        }

        TEST_METHOD (GoToTakesABankAddress)
        {
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = MakeSnapshot (std::string());
            std::string                            space;
            std::wstring                           error;
            Word                                   address  = 0;



            Assert::IsTrue   (GoToAddressText::TryParseSpaceGoTo (L"bank2:3000", snapshot.get(), space, address, error));
            Assert::AreEqual (std::string ("BANK2"), space);
            Assert::AreEqual (kInBank, address);

            Assert::IsTrue   (GoToAddressText::TryParseSpaceGoTo (L"SYSTEM:A000", snapshot.get(), space, address, error));
            Assert::AreEqual (std::string ("SYSTEM"), space);
            Assert::AreEqual ((Word) 0xA000, address);

            Assert::IsTrue   (GoToAddressText::TryParseSpaceGoTo (L"ROM:F000", snapshot.get(), space, address, error));
            Assert::AreEqual (std::string ("ROM"), space);
            Assert::AreEqual ((Word) 0xF000, address);

            Assert::IsTrue   (GoToAddressText::TryParseSpaceGoTo (L"3000", snapshot.get(), space, address, error));
            Assert::IsTrue   (space.empty(), L"the current view");

            Assert::IsFalse  (GoToAddressText::TryParseSpaceGoTo (L"BANK2:A000", snapshot.get(), space, address, error));
            Assert::AreEqual (std::wstring (L"BANK2 covers $2000-$9FFF."), error);

            Assert::IsFalse  (GoToAddressText::TryParseSpaceGoTo (L"BANK9:3000", snapshot.get(), space, address, error));
            Assert::AreEqual (std::wstring (L"This machine doesn't have BANK9 memory."), error);

            snapshot->hasBanks = false;
            Assert::IsFalse  (GoToAddressText::TryParseSpaceGoTo (L"BANK2:3000", snapshot.get(), space, address, error));
            Assert::IsTrue   (error.empty(), L"plain bad text on a machine without banks");
        }

        TEST_METHOD (ACommandInASpaceEchoesItAsTyped)
        {
            static constexpr Byte  kBytes[] = { 0xEA };
            DebuggerAction         patch    = DebuggerActions::InSpace (MemoryActions::GetPatch (kInBank, kBytes, CommandMode::AppleWin), "BANK2", CommandMode::AppleWin);
            DebuggerAction         symbol   = DebuggerActions::InSpace (SymbolActions::GetAddSymbol ("LOOP", kInBank, CommandMode::AppleWin), "BANK2", CommandMode::AppleWin);
            DebuggerAction         plain    = DebuggerActions::InSpace (MemoryActions::GetPatch (kInBank, kBytes, CommandMode::AppleWin), std::string(), CommandMode::AppleWin);



            Assert::AreEqual (std::string ("BANK2"), patch.command.space);
            Assert::IsTrue   (patch.echo.find (" BANK2:3000")   != std::string::npos, TextEncoding::NarrowToWide (patch.echo).c_str());
            Assert::IsTrue   (symbol.echo.find ("= BANK2:3000") != std::string::npos, TextEncoding::NarrowToWide (symbol.echo).c_str());
            Assert::IsTrue   (plain.command.space.empty());
            Assert::IsTrue   (plain.echo.find ("BANK") == std::string::npos);
        }

        TEST_METHOD (TogglingALineOfABankSetsTheBreakpointThere)
        {
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = MakeSnapshot ("BANK2");
            DebuggerViewSnapshot::BreakpointLine   bp;
            DebuggerAction                         action;



            bp.id              = 4;
            bp.address         = kInBank;
            bp.info.space      = DebugAddress::MakeBank (1, kInBank);
            snapshot->breakpoints.push_back (bp);

            action = BreakpointActions::GetToggleBreakpoint (*snapshot, snapshot->codeViews[0][0], CommandMode::AppleWin);
            Assert::IsTrue   (action.command.verb == DebugVerb::SetBreakpoint, L"bank 1's breakpoint isn't on the line");
            Assert::AreEqual (std::string ("BANK2"), action.command.space);

            snapshot->breakpoints[0].info.space = DebugAddress::MakeBank (2, kInBank);
            action = BreakpointActions::GetToggleBreakpoint (*snapshot, snapshot->codeViews[0][0], CommandMode::AppleWin);
            Assert::IsTrue   (action.command.verb == BreakpointActions::GetClearBreakpoint (4, CommandMode::AppleWin).command.verb);
        }

        TEST_METHOD (TheBankListsAreOnlyOnAMachineWithBanks)
        {
            CassoTheme  theme  = CassoTheme::MakeSkeuomorphic();
            BankHost    host;
            BankWindow  window (theme, host);
            auto        appleII = std::make_shared<DebuggerViewSnapshot>();



            window.OnCreate();
            window.TakeSnapshot (appleII);
            Assert::IsFalse (HasEntry (*window.GetMemoryGroup().GetBar(), MemoryBarCommands::kBank));
            Assert::IsFalse (HasEntry (*window.GetCodeGroup().GetView (0).GetBar(), DisassemblyViewPane::kBankEntry));
            Assert::IsFalse (window.GetCodeGroup().GetCodeList (0)->IsColumnVisible (DisassemblyCells::kBankColumn));

            window.TakeSnapshot (MakeSnapshot (std::string()));
            Assert::IsTrue  (HasEntry (*window.GetMemoryGroup().GetBar(), MemoryBarCommands::kBank));
            Assert::IsTrue  (HasEntry (*window.GetCodeGroup().GetView (0).GetBar(), DisassemblyViewPane::kBankEntry));
            Assert::IsTrue  (window.GetCodeGroup().GetCodeList (0)->IsColumnVisible (DisassemblyCells::kBankColumn));
            Assert::AreEqual (std::wstring (L"BANK0"), window.GetCodeGroup().GetCodeList (0)->GetCellsOfRow (0)[DisassemblyCells::kBankColumn].text);

            window.TakeSnapshot (appleII);
            Assert::IsFalse (HasEntry (*window.GetMemoryGroup().GetBar(), MemoryBarCommands::kBank));
            Assert::IsFalse (HasEntry (*window.GetCodeGroup().GetView (0).GetBar(), DisassemblyViewPane::kBankEntry));
        }

        TEST_METHOD (ChoosingABankMovesTheViewAndTheWindow)
        {
            CassoTheme  theme  = CassoTheme::MakeSkeuomorphic();
            BankHost    host;
            BankWindow  window (theme, host);



            window.OnCreate();
            window.TakeSnapshot (MakeSnapshot (std::string()));

            window.GetCodeGroup().SetSpace (0, "BANK2");
            window.GetCodeGroup().SetSpace (0, "ROM");
            window.GetCodeGroup().SetSpace (0, std::string());
            Assert::IsTrue (host.spaces == std::vector<std::string> { "BANK2 3000 true 0", "ROM F000 true 0" }, L"the space the view is in sends nothing");

            window.GetMemoryGroup().ChooseSpace ("BANK2");
            Assert::IsTrue (host.goTos == std::vector<std::string> { "1 BANK2:3000" });
        }

        TEST_METHOD (AWindowInABankHasItInItsTabAndSendsItsEditsThere)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            BankHost            host;
            BankWindow          window (theme, host);
            MemoryWindowPane  * pane   = nullptr;
            Byte                typed  = 0x4C;



            window.OnCreate();
            window.TakeSnapshot (MakeSnapshot ("BANK2"));
            pane = window.GetMemoryGroup().GetWindow (1);

            Assert::AreEqual (std::wstring (L"Memory 1: Bank 2"), pane->GetTabTitle());

            Assert::IsTrue   (pane->GetView()->GetSource()->WriteBytes (kInBank, std::span<const uint8_t> (&typed, 1)));
            Assert::AreEqual ((size_t) 1, host.actions.size());
            Assert::AreEqual (std::string ("BANK2"), host.actions[0].command.space);
            Assert::IsTrue   (pane->GetModel().CanUndo());

            window.GetMemoryGroup().ShowAddress (0x0300);
            Assert::IsTrue   (host.goTos == std::vector<std::string> { "1 0300" }, L"another pane's address is in the current view");

            window.TakeSnapshot (MakeSnapshot (std::string()));
            Assert::AreEqual (std::wstring (L"Memory 1"), pane->GetTabTitle());
            Assert::IsFalse  (pane->GetModel().CanUndo(), L"the bank's edits don't undo in another space");
        }

        TEST_METHOD (ALineThatIsNotMappedHasNoCommandsThatSetThePc)
        {
            CassoTheme     theme  = CassoTheme::MakeSkeuomorphic();
            BankHost       host;
            BankWindow     window (theme, host);
            PaneMenuItems  mapped;
            PaneMenuItems  unmapped;



            window.OnCreate();
            window.TakeSnapshot (MakeSnapshot (std::string()));
            (void) window.GetCodeGroup().GetView (0).AddMenuItems (window.GetCodeGroup().GetCodeList (0), 0, mapped);
            window.TakeSnapshot (MakeSnapshot ("BANK2"));
            (void) window.GetCodeGroup().GetView (0).AddMenuItems (window.GetCodeGroup().GetCodeList (0), 0, unmapped);

            for (const wchar_t * label : { L"Run to cursor", L"Set next statement", L"Call subroutine here" })
            {
                Assert::IsTrue  (HasRow (mapped,   label), label);
                Assert::IsFalse (HasRow (unmapped, label), label);
            }

            Assert::IsTrue (HasRow (unmapped, L"Edit instruction..."));
            Assert::IsTrue (HasRow (unmapped, L"Add bookmark"));
        }

        TEST_METHOD (TheWatchesHaveABankColumn)
        {
            static constexpr size_t                kBank    = 6;       // the gripper's column is 0
            CassoTheme                             theme    = CassoTheme::MakeSkeuomorphic();
            BankHost                               host;
            BankWindow                             window   (theme, host);
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = MakeSnapshot (std::string());
            DebuggerViewSnapshot::WatchLine        watch;
            WatchesPane                          * pane     = nullptr;



            watch.id      = 0;
            watch.address = kInBank;
            watch.enabled = true;
            watch.value   = "60";
            watch.space   = DebugAddress::MakeBank (2, kInBank);
            snapshot->watches.push_back (watch);
            watch.id      = 1;
            watch.space   = DebugAddress (kInBank);
            snapshot->watches.push_back (watch);

            window.OnCreate();
            pane = dynamic_cast<WatchesPane *> (window.FindPaneForTest (DebuggerLayout::kWatches));
            Assert::IsNotNull (pane);
            Assert::IsFalse   (pane->GetList()->IsColumnVisible (kBank));

            window.TakeSnapshot (snapshot);
            pane->Apply (*snapshot);
            Assert::IsTrue   (pane->GetList()->IsColumnVisible (kBank));
            Assert::AreEqual (std::wstring (L"Bank"), pane->GetList()->GetColumnAt (kBank).title);
            Assert::AreEqual (std::wstring (L"BANK2"),     pane->GetList()->GetCellsOfRow (0)[kBank].text);
            Assert::AreEqual (std::wstring (L"All banks"), pane->GetList()->GetCellsOfRow (1)[kBank].text);

            snapshot->hasBanks = false;
            pane->Apply (*snapshot);
            Assert::IsFalse  (pane->GetList()->IsColumnVisible (kBank));
            Assert::IsTrue   (pane->GetList()->IsColumnVisible (kBank - 1), L"Keep for");
        }
    };
}
