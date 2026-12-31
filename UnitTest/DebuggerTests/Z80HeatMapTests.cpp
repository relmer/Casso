#include "Pch.h"

#include "Debugger/AccessHeatMap.h"
#include "Debugger/DebugZ80.h"
#include "Debugger/HeatAccessJump.h"
#include "Debugger/HeatMapOptions.h"
#include "Debugger/HeatMapSymbols.h"
#include "Debugger/Reverse/ReverseController.h"
#include "EmuTests/HeatHistoryChecks.h"
#include "EmuTests/ReverseSessionRig.h"
#include "HResultAssert.h"
#include "Shell/ScratchHeatReplayer.h"
#include "Ui/Debugger/DebuggerViewState.h"
#include "Ui/Debugger/Panes/HeatMapView.h"
#include "Z80MachineRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Z80HeatMapTests
    //
    //  The Z80's accesses on the heat map, for each card: counted at the memory that
    //  they are to, and listed by the Z80's addresses in the Z80 bank.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Z80HeatMapTests)
    {
    public:

        using Card = Z80MachineRig::Card;
        using Bank = HeatMapOptions::Bank;

        static constexpr Card  kCards[]    = { Card::SoftCard, Card::ZRam, Card::Premium };
        static constexpr Word  kStore      = 0x0002;
        static constexpr Word  kSameStore  = 0x0005;
        static constexpr Word  kLoad       = 0x0008;
        static constexpr Word  kLoadFresh  = 0x000B;
        static constexpr Word  kStoreText  = 0x000E;
        static constexpr Word  kPrefixed   = 0x0011;
        static constexpr Word  kSpin       = 0x0015;
        static constexpr Word  kCell       = 0x2000;
        static constexpr Word  kFresh      = 0x2100;
        static constexpr Word  kText       = 0x0400;

        //  A machine with its map on from power-on, and the Z80 past this:
        struct Rig : Z80MachineRig
        {
            std::unique_ptr<DebuggerViewState>  view = std::make_unique<DebuggerViewState>();



            explicit Rig (Card which) : Z80MachineRig (which)
            {
                target.SetHeatMapOn (true);
                Start();
                PutZ80 (0x0000, { 0x3E, 0x5A,                   // 0000  LD A,5AH
                                  0x32, 0x00, 0x20,             // 0002  LD (2000H),A
                                  0x32, 0x00, 0x20,             // 0005  LD (2000H),A
                                  0x3A, 0x00, 0x20,             // 0008  LD A,(2000H)
                                  0x3A, 0x00, 0x21,             // 000B  LD A,(2100H)
                                  0x32, 0x00, 0x04,             // 000E  LD (0400H),A
                                  0xDD, 0x21, 0x34, 0x12,       // 0011  LD IX,1234H
                                  0x18, 0xFE });                // 0015  JR $
                (void) Go();
            }

            const AccessHeatMap & Fold()
            {
                const AccessHeatMap  * map = target.FoldHeatMap();



                Assert::IsNotNull (map, L"the map is on");
                return *map;
            }

            bool          IsPremium()                                 const { return card == Card::Premium; }
            HeatLocation  Find     (Word address)                     const { return HeatBankMap::GetZ80Location (address, IsPremium()); }
            uint64_t      GetTotal (HeatKind kind, Word address)            { return Fold().GetTotal (Find (address).space, kind, Find (address).index); }
            std::wstring  Where    (const char * what)                const { return TextEncoding::NarrowToWide (std::format ("{} on card {}", what, (int) card)); }

            DebuggerViewSnapshot Build (Bank bank, bool isCumulative = true)
            {
                HeatMapOptions  options;



                options.bank       = bank;
                options.cumulative = isCumulative;
                view->GetHeatMap().SetHeatMapShown     (true);
                view->GetHeatMap().SetHeatColumnsShown (true);
                view->GetHeatMap().SetHeatMapOptions   (options);

                return view->Build (session);
            }
        };



        static void CheckLocation (Word address, bool isPremium, HeatSpace space, Word index)
        {
            HeatLocation  location = HeatBankMap::GetZ80Location (address, isPremium);



            Assert::AreEqual ((int) space, (int) location.space);
            Assert::AreEqual ((int) index, (int) location.index);
        }



        TEST_METHOD (AnAddressIsAtTheMemoryOfItsCard)
        {
            CheckLocation (0x0100, false, HeatSpace::Cpu, 0x1100);
            CheckLocation (0xF400, false, HeatSpace::Cpu, 0x0400);
            CheckLocation (0x0100, true,  HeatSpace::Aux, 0x0100);
            CheckLocation (0x0400, true,  HeatSpace::Rom, 0x0400);
            CheckLocation (0x07FF, true,  HeatSpace::Rom, 0x07FF);
            CheckLocation (0x0800, true,  HeatSpace::Aux, 0x0800);
        }



        TEST_METHOD (EachAccessIsCountedAtItsMemory)
        {
            for (Card card : kCards)
            {
                std::unique_ptr<Rig>  rig = std::make_unique<Rig> (card);



                for (Word address = 0; address < kSpin; address++)
                {
                    Assert::AreEqual ((uint64_t) 1, rig->GetTotal (HeatKind::Execute, address), rig->Where ("a byte fetched").c_str());
                    Assert::AreEqual ((uint64_t) 0, rig->GetTotal (HeatKind::Read,    address), rig->Where ("code is not data").c_str());
                }

                Assert::IsTrue   (rig->GetTotal (HeatKind::Execute, kSpin) > 1,                   rig->Where ("the loop").c_str());
                Assert::AreEqual ((uint64_t) 2, rig->GetTotal (HeatKind::Write,         kCell),   rig->Where ("writes").c_str());
                Assert::AreEqual ((uint64_t) 1, rig->GetTotal (HeatKind::ChangedWrite,  kCell),   rig->Where ("changes").c_str());
                Assert::AreEqual ((uint64_t) 1, rig->GetTotal (HeatKind::Read,          kCell),   rig->Where ("reads").c_str());
                Assert::AreEqual ((uint64_t) 0, rig->GetTotal (HeatKind::UnwrittenRead, kCell),   rig->Where ("written first").c_str());
                Assert::AreEqual ((uint64_t) 1, rig->GetTotal (HeatKind::Write,         kText),   rig->Where ("the text page").c_str());
                Assert::AreEqual ((uint64_t) 1, rig->GetTotal (HeatKind::Read,          kFresh),  rig->Where ("fresh read").c_str());
                Assert::AreEqual ((uint64_t) 1, rig->GetTotal (HeatKind::UnwrittenRead, kFresh),  rig->Where ("read before written").c_str());
            }
        }



        //  The Z80 on the bus also counts in main RAM, where its writes land, and
        //  a Premium SoftCard IIe's does not count at the CPU's addresses.
        TEST_METHOD (TheOtherBanksHaveTheSameCounts)
        {
            for (Card card : kCards)
            {
                std::unique_ptr<Rig>   rig    = std::make_unique<Rig> (card);
                const AccessHeatMap  & map    = rig->Fold();
                HeatLastAccess         access;
                uint64_t               onBus  = card == Card::Premium ? 0 : 2;



                Assert::AreEqual (onBus,          map.GetTotal (HeatSpace::Cpu,  HeatKind::Write, 0x3000), rig->Where ("CPU").c_str());
                Assert::AreEqual (onBus,          map.GetTotal (HeatSpace::Main, HeatKind::Write, 0x3000), rig->Where ("main").c_str());
                Assert::AreEqual ((uint64_t) 2 - onBus, map.GetTotal (HeatSpace::Aux, HeatKind::Write, kCell), rig->Where ("aux").c_str());
                Assert::AreEqual ((uint64_t) 0,   map.GetTotal (HeatSpace::Cpu,  HeatKind::Write, kCell),  rig->Where ("not translated").c_str());
                Assert::AreEqual ((uint64_t) 0,   map.GetTotal (HeatSpace::Cpu,  HeatKind::ChangedWrite,  kCell),  rig->Where ("not a change").c_str());
                Assert::AreEqual ((uint64_t) 0,   map.GetTotal (HeatSpace::Cpu,  HeatKind::UnwrittenRead, kFresh), rig->Where ("not a read").c_str());
                Assert::AreEqual ((int) HeatAccessState::None, (int) map.GetLastAccess (HeatSpace::Cpu, true, kCell, access), rig->Where ("no writer").c_str());
            }
        }



        TEST_METHOD (TheLastWriterAndReaderAreZ80Instructions)
        {
            for (Card card : kCards)
            {
                std::unique_ptr<Rig>  rig  = std::make_unique<Rig> (card);
                HeatLocation          cell = rig->Find (kCell);
                HeatLastAccess        access;
                HeatAccessRequest     request;
                HeatAccessPlan        plan;



                (void) rig->Fold();

                Assert::AreEqual ((int) HeatAccessState::Found, (int) rig->target.LookUpHeatMapAccess (cell.space, true, cell.index, access), rig->Where ("writer").c_str());
                Assert::IsTrue   (access.IsZ80(), rig->Where ("writer").c_str());
                Assert::AreEqual ((int) kSameStore, (int) access.GetPc(), rig->Where ("writer").c_str());

                plan = HeatAccessJump::Plan (request, HeatAccessState::Found, access, false, 0);
                Assert::IsTrue (plan.kind == HeatAccessPlan::Kind::ShowCode && plan.isZ80 && plan.pc == kSameStore, rig->Where ("plan").c_str());

                Assert::AreEqual ((int) HeatAccessState::Found, (int) rig->target.LookUpHeatMapAccess (cell.space, false, cell.index, access), rig->Where ("reader").c_str());
                Assert::IsTrue   (access.IsZ80(), rig->Where ("reader").c_str());
                Assert::AreEqual ((int) kLoad, (int) access.GetPc(), rig->Where ("reader").c_str());
            }
        }



        TEST_METHOD (AnAccessIsOfOneProcessorAndHasItsPosition)
        {
            HeatLastAccess  z80   = HeatLastAccess::Make (0xFFFF, 1234, 99, true);
            HeatLastAccess  m6502 = HeatLastAccess::Make (0xFFFF, 1234, 99);



            Assert::IsTrue   (z80.IsZ80());
            Assert::IsFalse  (m6502.IsZ80());
            Assert::AreEqual ((int) 0xFFFF,     (int) z80.GetPc());
            Assert::AreEqual ((uint64_t) 1234,  z80.GetPosition());
            Assert::AreEqual ((uint64_t) 1234,  m6502.GetPosition());
        }



        TEST_METHOD (TheZ80BankIsListedByTheZ80sAddresses)
        {
            for (Card card : kCards)
            {
                for (bool isCumulative : { true, false })
                {
                    std::unique_ptr<Rig>  rig      = std::make_unique<Rig> (card);
                    DebuggerViewSnapshot  snapshot;



                    rig->view->GetHeatMap().SetHeatMapHover (kCell);
                    snapshot = rig->Build (Bank::Z80, isCumulative);

                    const DebuggerViewSnapshot::HeatMapState & state = snapshot.heatMap;

                    Assert::IsTrue   (state.bank == Bank::Z80,                     rig->Where ("bank").c_str());
                    Assert::IsTrue   (state.banks.back() == Bank::Z80,             rig->Where ("banks").c_str());
                    Assert::AreEqual (card == Card::Premium, state.isPremiumZ80,   rig->Where ("premium").c_str());
                    Assert::IsTrue   (state.execute[0x0000] > 0,                   rig->Where ("execute").c_str());
                    Assert::IsTrue   (state.write[kCell] > 0,                      rig->Where ("write").c_str());
                    Assert::IsTrue   (state.changed[kCell] > 0,                    rig->Where ("changed").c_str());
                    Assert::IsTrue   (state.read[kLoad] == 0,                      rig->Where ("code is not data").c_str());
                    Assert::IsTrue   (state.write[kText] > 0,                      rig->Where ("text page").c_str());
                    Assert::IsTrue   (state.unwritten[kFresh] > 0,                 rig->Where ("unwritten").c_str());
                    Assert::AreEqual (0x3E, (int) state.values[0x0000],            rig->Where ("value").c_str());
                    Assert::AreEqual (0x5A, (int) state.values[kCell],             rig->Where ("value written").c_str());
                    Assert::IsTrue   (state.instructions[kPrefixed] != 0,          rig->Where ("opcode").c_str());
                    Assert::IsTrue   (state.instructions[kPrefixed + 1] == 0,      rig->Where ("after a prefix").c_str());
                    Assert::AreEqual ((int) kSpin, (int) state.pc.value_or (0),    rig->Where ("PC").c_str());

                    Assert::IsNotNull (state.hover.get(),                                             rig->Where ("hover").c_str());
                    Assert::IsTrue    (state.hover->writer.isZ80,                                      rig->Where ("hover").c_str());
                    Assert::AreEqual  ((int) kSameStore, (int) state.hover->writer.pc,                 rig->Where ("hover").c_str());
                    Assert::IsTrue    (state.hover->writer.instruction.find ("LD") != std::string::npos, rig->Where ("hover").c_str());
                    Assert::IsTrue    (HeatAccessJump::Describe (true, state.hover->writer).find (L"Last written by Z80:$0005 ") == 0, rig->Where ("hover").c_str());
                }
            }
        }



        //  One write to the text page and two to $2000: on one scale, the text
        //  page's level is the lower one.
        TEST_METHOD (TheTextPageIsOnTheScaleOfTheRest)
        {
            for (Card card : kCards)
            {
                std::unique_ptr<Rig>  rig      = std::make_unique<Rig> (card);
                DebuggerViewSnapshot  snapshot = rig->Build (Bank::Z80);



                Assert::IsTrue   (snapshot.heatMap.write[kText] < snapshot.heatMap.write[kCell], rig->Where ("levels").c_str());
                Assert::AreEqual ((int) snapshot.heatMap.read[kFresh], (int) snapshot.heatMap.write[kText], rig->Where ("one access each").c_str());
            }
        }



        //  That page's counts are not ROM's, so they are not on the ROM bank and
        //  don't change its scale, now or once the totals are read again.
        TEST_METHOD (TheTextPageIsNotOnTheRomBank)
        {
            std::unique_ptr<Rig>  rig    = std::make_unique<Rig> (Card::Premium);
            AccessHeatMap       & map    = const_cast<AccessHeatMap &> (rig->Fold());
            std::vector<int64_t>  totals;



            Assert::AreEqual ((uint64_t) 0, map.GetMostTotal (HeatSpace::Rom));
            map.GetTotalsNow (totals);
            map.SetTotals    (totals);
            Assert::AreEqual ((uint64_t) 0, map.GetMostTotal (HeatSpace::Rom));

            Assert::IsFalse (HeatMapOptions::IsShown (Bank::Rom, kText));
            Assert::IsTrue  (HeatMapOptions::IsShown (Bank::Rom, 0xC100));
        }



        //  An opcode the Z80 fetched is one of its instructions, not the 6502's,
        //  and is not an operand in the other banks.
        TEST_METHOD (TheOtherBanksHaveTheZ80sOpcodesAndNotItsInstructions)
        {
            for (Card card : kCards)
            {
                std::unique_ptr<Rig>  rig      = std::make_unique<Rig> (card);
                bool                  isAux    = card == Card::Premium;
                DebuggerViewSnapshot  snapshot = rig->Build (isAux ? Bank::Aux : Bank::Cpu);
                Word                  opcode   = isAux ? kStore : (Word) (kStore + 0x1000);



                Assert::IsTrue  (snapshot.heatMap.opcodes[opcode]          != 0, rig->Where ("opcode").c_str());
                Assert::IsTrue  (snapshot.heatMap.opcodes[opcode + 1]      == 0, rig->Where ("operand").c_str());
                Assert::IsTrue  (snapshot.heatMap.instructions.empty() || snapshot.heatMap.instructions[opcode] == 0, rig->Where ("instruction").c_str());

                snapshot = rig->Build (Bank::Main);
                Assert::AreEqual (!isAux, snapshot.heatMap.opcodes[kStore + 0x1000] != 0, rig->Where ("main RAM").c_str());
            }
        }



        TEST_METHOD (TheDisassemblyHasTheHeatOfItsProcessor)
        {
            for (Card card : kCards)
            {
                std::unique_ptr<Rig>  rig      = std::make_unique<Rig> (card);
                DebuggerViewSnapshot  snapshot;



                rig->RunOk ("CPU Z80");
                snapshot = rig->Build (Bank::Cpu);

                Assert::IsTrue   (snapshot.GetCodeHeat() == snapshot.heatColumnsZ80.get() && snapshot.GetCodeHeat() != nullptr, rig->Where ("Z80").c_str());
                Assert::AreEqual (1u, snapshot.GetCodeHeat()->executeCount[kStore], rig->Where ("fetches").c_str());
                Assert::AreEqual (2u, snapshot.GetCodeHeat()->writeCount[kCell],    rig->Where ("writes").c_str());
                Assert::AreEqual (0u, snapshot.heatColumns->writeCount[kCell],      rig->Where ("the 6502's addresses").c_str());

                rig->RunOk ("CPU 6502");
                snapshot = rig->Build (Bank::Cpu);

                Assert::IsTrue (snapshot.GetCodeHeat() == snapshot.heatColumns.get() && snapshot.GetCodeHeat() != nullptr, rig->Where ("6502").c_str());
                Assert::IsTrue (snapshot.heatColumnsZ80 == nullptr,                                                        rig->Where ("6502").c_str());
            }
        }



        TEST_METHOD (EachProcessorHasASymbolList)
        {
            std::unique_ptr<Rig>  rig = std::make_unique<Rig> (Card::SoftCard);
            DebuggerViewSnapshot  snapshot;
            std::string           name;



            rig->session.GetSymbols (DebugProcessor::Z80).Add (SymbolTableId::User, "BDOS", 0x0005);
            snapshot = rig->Build (Bank::Z80);

            Assert::IsNotNull (snapshot.heatMapSymbolsZ80.get());
            Assert::IsTrue    (snapshot.heatMapSymbolsZ80->TryGetNameAt (0x0005, name));
            Assert::IsFalse   (snapshot.heatMapSymbols->TryGetNameAt (0x0005, name));
        }



        TEST_METHOD (WithNoZ80ThereIsNoZ80Bank)
        {
            HeatBankMap     map;
            HeatMapOptions  options;



            Assert::IsFalse (HeatMapOptions::IsAvailable (Bank::Z80, map));
            map.SetHasZ80 (true);
            Assert::IsTrue  (HeatMapOptions::IsAvailable (Bank::Z80, map));
            map.Clear();
            Assert::IsFalse (HeatMapOptions::IsAvailable (Bank::Z80, map));

            options.bank = Bank::Z80;
            Assert::IsTrue   (HeatMapOptions::FromText (options.ToText()) == options);
            Assert::AreEqual (std::wstring (L"Z80"),       HeatMapOptions::GetBankLabel (Bank::Z80));
            Assert::AreEqual (std::wstring (L"Z80:$0100"), HeatMapOptions::DescribeLocation (Bank::Z80, 0x0100, false));
        }



        TEST_METHOD (TurningTheMapOffDisconnectsTheZ80)
        {
            for (Card card : kCards)
            {
                std::unique_ptr<Rig>  rig   = std::make_unique<Rig> (card);
                uint64_t              total = 0;



                rig->target.SetHeatMapOn (false);
                (void) rig->Go();
                rig->target.SetHeatMapOn (true);
                total = rig->GetTotal (HeatKind::Execute, kSpin);
                (void) rig->Go();

                Assert::IsTrue (rig->GetTotal (HeatKind::Execute, kSpin) > total, rig->Where ("on again").c_str());
            }
        }



        //  The bytes, the opcodes among them, and the length and text of the
        //  instruction at $0100.
        TEST_METHOD (ACellHasAZ80InstructionOfAnyLength)
        {
            struct Case
            {
                std::vector<Byte>     bytes;
                int                   length;
                const wchar_t       * text;
            };

            HeatMapCells                      cells;
            std::vector<int16_t>              values  (HeatMapCells::kAddressCount, -1);
            std::vector<Byte>                 marks   (HeatMapCells::kAddressCount, 0);
            std::vector<Byte>                 execute (HeatMapCells::kAddressCount, 0);
            std::shared_ptr<HeatMapSymbols>   symbols = std::make_shared<HeatMapSymbols>();
            const Case                        cases[] = { { { 0x00 },                   1, L"NOP" },
                                                          { { 0xED, 0xB0 },             2, L"LDIR" },
                                                          { { 0xCD, 0x05, 0x00 },       3, L"CALL BDOS" },
                                                          { { 0xDD, 0x21, 0x34, 0x12 }, 4, L"LD IX,$1234" } };



            symbols->Add ("BDOS", 0x0005);
            marks[0x0100] = 1;

            for (const Case & each : cases)
            {
                std::ranges::fill (values,  (int16_t) -1);
                std::ranges::fill (execute, (Byte) 0);

                for (size_t i = 0; i < each.bytes.size(); i++)
                {
                    values[0x0100 + i]  = each.bytes[i];
                    execute[0x0100 + i] = 200;
                }

                cells.SetShownBank    (Bank::Z80);
                cells.SetSymbols      (symbols);
                cells.SetValues       (values);
                cells.SetOpcodes      (marks);
                cells.SetInstructions (marks);
                cells.SetLevels       (execute, {}, {});

                Assert::AreEqual (each.length, cells.GetInstructionLength (0x0100), each.text);
                Assert::AreEqual (each.length, cells.GetMergeLength       (0x0100), each.text);
                Assert::AreEqual (std::wstring (each.text), cells.GetInstructionText (0x0100));
                Assert::AreEqual (0, cells.GetInstructionLength (0x0101), L"not an opcode");
            }

            Assert::AreEqual (std::string ("LD IX,...."), cells.GetInstructionForm (0x0100));

            values[0x0103] = -1;
            cells.SetValues (values);
            Assert::AreEqual (0, cells.GetInstructionLength (0x0100), L"a byte that isn't known");
            Assert::AreEqual (std::wstring(), cells.GetInstructionText (0x0100));
        }



        TEST_METHOD (ABreakpointIsOutlinedInTheBankOfItsProcessor)
        {
            BreakpointInfo  info;



            info.kind      = BreakpointKind::Address;
            info.enabled   = true;
            info.processor = DebugProcessor::Z80;

            Assert::IsTrue  (HeatMapCells::GetBreakKind (info, DebugProcessor::Z80).has_value());
            Assert::IsFalse (HeatMapCells::GetBreakKind (info, DebugProcessor::M6502).has_value());

            info.processor = DebugProcessor::M6502;

            Assert::IsFalse (HeatMapCells::GetBreakKind (info, DebugProcessor::Z80).has_value());
            Assert::IsTrue  (HeatMapCells::GetBreakKind (info, DebugProcessor::M6502).has_value());
        }



        TEST_METHOD (TheAddressBoxTakesAnAddressOfTheZ80s)
        {
            std::unique_ptr<Rig>  rig = std::make_unique<Rig> (Card::SoftCard);
            DebuggerViewSnapshot  snapshot;



            rig->session.GetSymbols (DebugProcessor::Z80).Add (SymbolTableId::User, "CELL", kCell);
            rig->view->GetCommands().RequestGoTo (rig->session, DebuggerViewState::kHeatMapZ80GoTo, "CELL+1");
            snapshot = rig->Build (Bank::Z80);

            Assert::IsTrue   (snapshot.goTo.has_value() && snapshot.goTo->address.has_value());
            Assert::AreEqual ((int) DebuggerViewState::kHeatMapGoTo, snapshot.goTo->window);
            Assert::AreEqual ((int) kCell + 1, (int) *snapshot.goTo->address);
        }



        //  The counts and the last writer after a move in history are the ones the
        //  map had there. The Z80 adds to a cell and writes it, over and over.
        static void CheckHistory (Card card)
        {
            static constexpr uint64_t  kCycles = 150'000;

            std::unique_ptr<Z80MachineRig>  rig        = std::make_unique<Z80MachineRig> (card);
            HeatLocation                    cell       = HeatBankMap::GetZ80Location (kCell, card == Card::Premium);
            std::wstring                    where      = std::format (L"card {}", (int) card);
            ReverseController               controller { rig->machine };
            ScratchHeatReplayer             finder;
            ReverseResult                   result;
            HeatLastAccess                  live;
            HeatLastAccess                  there;
            std::vector<int64_t>            totals;
            std::vector<Byte>               marks;
            uint64_t                        position   = 0;



            rig->Start();
            rig->PutZ80 (0x0000, { 0x3C, 0x32, 0x00, 0x20, 0x18, 0xFA });      // INC A / LD (2000H),A / JR 0
            rig->machine.GetRunner().RunCycles (kCycles);

            AssertSucceeded (controller.Start (ReverseSessionRig::MakeSettings (KeyframeSettings::kDefaultFrames)), L"Start");
            finder.SetMachine (rig->machine.GetConfig(), rig->machine.GetCurrentMachineName());
            rig->target.AttachHistory (&controller.GetKeyframes(), nullptr);
            rig->target.SetHeatAccessFinder (&finder);
            controller.GetCapturer().SetObserver (rig->target.GetHistoryObserver());
            rig->target.SetHeatMapOn (true);

            rig->machine.GetRunner().RunCycles (kCycles);
            position = rig->machine.GetRunner().GetPosition();
            totals   = HeatHistoryChecks::GetShown (*rig->target.FoldHeatMap());
            Assert::AreEqual ((int) HeatAccessState::Found, (int) rig->target.LookUpHeatMapAccess (cell.space, true, cell.index, live), where.c_str());

            rig->machine.GetRunner().RunCycles (kCycles);
            AssertSucceeded (controller.GetSeeker().SeekToPosition (position, result), L"SeekToPosition");
            rig->target.NoteHistoryMoved (false);

            HeatHistoryChecks::AssertSameTotals (totals, HeatHistoryChecks::GetShown (*rig->target.FoldHeatMap()), where);
            Assert::IsTrue   (rig->target.FoldHeatMap()->GetTotal (cell.space, HeatKind::Write, cell.index) > 100, where.c_str());
            Assert::AreEqual ((int) HeatAccessState::Found, (int) rig->target.LookUpHeatMapAccess (cell.space, true, cell.index, there), where.c_str());
            Assert::IsTrue   (there == live && there.IsZ80() && there.GetPc() == 0x0001, where.c_str());

            rig->target.FoldHeatMap()->GetZ80OpcodeMarks (marks);
            Assert::IsTrue (marks[0x0001] != 0 && marks[0x0002] == 0, where.c_str());

            controller.GetCapturer().SetObserver (nullptr);
            rig->target.AttachHistory (nullptr, nullptr);
            controller.Stop();
        }

        TEST_METHOD (CountsFollowAMoveInHistory_OnSoftCard) { CheckHistory (Card::SoftCard); }
        TEST_METHOD (CountsFollowAMoveInHistory_OnZRam)     { CheckHistory (Card::ZRam); }
        TEST_METHOD (CountsFollowAMoveInHistory_OnPremium)  { CheckHistory (Card::Premium); }
    };
}
