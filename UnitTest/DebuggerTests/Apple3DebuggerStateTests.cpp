#include "Pch.h"

#include "CpuFetchObservers.h"
#include "CpuTrace.h"
#include "ITraceBankSource.h"
#include "DebuggerTests/HandlerTestRig.h"
#include "Core/Cpu65C02Table.h"
#include "Core/MemoryBus.h"
#include "Debugger/AccessHeatMap.h"
#include "Debugger/AppleWinFormatter.h"
#include "Debugger/DebugAddress.h"
#include "Debugger/DebugHandlerSet.h"
#include "Debugger/Events/ProfileEventProbe.h"
#include "Debugger/HeatMapOptions.h"
#include "Debugger/MachineDebugTarget.h"
#include "Debugger/ProfileTable.h"
#include "Debugger/Project/DebugProject.h"
#include "Debugger/Reply.h"
#include "Core/TextEncoding.h"
#include "EmuTests/TestMachine.h"
#include "Machines/Apple3/Apple3System.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DebuggerStateTests
//
//  The debugger's records of a machine with banked memory: the banks of the
//  PC and the access in a trace entry and their printed form, and a debug
//  project's bank addresses, with a project from an Apple II loading in the
//  current view; and the heat map's and the profiler's numbered banks,
//  live and rebuilt from history. Breakpoints on a change of the bank,
//  environment or zero page register come back from a project, and stop on
//  the registers of an Apple ///.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (Apple3DebuggerStateTests)
    {
    public:

        //  Puts $2000-$9FFF in bank 2 and moves page 0 to $1A00 of the
        //  system bank, as the Apple ///'s registers can.
        class FakeBankSource : public ITraceBankSource
        {
        public:
            static constexpr Byte  kBank     = 2;
            static constexpr Word  kZeroPage = 0x1A00;
            static constexpr Word  kPageSize = 0x100;

            Word ResolveTraceAddress (Word address, Byte & space, Byte & bank) const override
            {
                bank = 0;

                if (address >= DebugAddress::kFirstBanked && address <= DebugAddress::kLastBanked)
                {
                    space = (Byte) DebugAddressSpace::Bank;
                    bank  = kBank;
                    return address;
                }

                space = (Byte) DebugAddressSpace::System;
                return (address < kPageSize) ? (Word) (kZeroPage | address) : address;
            }
        };

        //  A session over a 128K Apple ///'s spaces, with every handler.
        struct SessionRig
        {
            HandlerRig<BreakpointHandlers>  rig;
            DebugHandlerSet                 handlers;

            SessionRig()
            {
                rig.target.spaces = { { "BANK0",  0x2000, 0x9FFF }, { "BANK1", 0x2000, 0x9FFF }, { "BANK2", 0x2000, 0x9FFF },
                                      { "SYSTEM", 0x0000, 0x1FFF }, { "SYSTEM", 0xA000, 0xFFFF }, { "ROM",  0xF000, 0xFFFF } };
                handlers.Attach (rig.session);
            }
        };

        static std::string List (SessionRig & session, const std::string & line)
        {
            std::string  text;



            for (const std::string & each : session.rig.RunOk (line).text)
            {
                text += each + "\n";
            }

            return text;
        }

        static constexpr size_t  kCapacity    = 4;
        static constexpr Word    kPc          = 0x3000;
        static constexpr Word    kPointer     = 0x0050;
        static constexpr Byte    kData        = 0x12;
        static constexpr Word    kStoreLength = 2;



        TEST_METHOD (TraceEntry_RecordsTheBanksOfThePcAndTheAccess)
        {
            CpuFetchObservers    observers;
            CpuTrace             trace (observers, nullptr);
            FakeBankSource       source;
            CpuTrace::Entry      entry  = {};
            CpuTrace::Entry    * pushed = nullptr;



            trace.SetBankSource (&source);
            trace.Enable        (kCapacity);

            pushed     = &trace.PushNext();
            pushed->pc = kPc;

            trace.StampBank    (*pushed);
            trace.RecordAccess (kPointer, kData, true, kPc + kStoreLength);

            Assert::IsTrue   (trace.TryGetEntry (0, entry));
            Assert::AreEqual ((int) DebugAddressSpace::Bank,   (int) entry.m6502.pcSpace);
            Assert::AreEqual ((int) FakeBankSource::kBank,     (int) entry.m6502.pcBank);
            Assert::AreEqual ((int) kPc,                       (int) entry.m6502.pcResolved);
            Assert::AreEqual ((int) DebugAddressSpace::System, (int) entry.m6502.accessSpace);
            Assert::AreEqual ((int) (FakeBankSource::kZeroPage | kPointer), (int) entry.m6502.accessResolved);
            Assert::AreEqual ((int) kPointer,                  (int) entry.m6502.accessAddress, L"the CPU's address");
        }



        //  An interrupt's entry has the bank of the instruction the interrupt
        //  came ahead of.
        TEST_METHOD (TraceEntry_RecordsTheBankOfAnInterrupt)
        {
            TestMachine        machine ("Apple3");
            Cpu6502          & cpu    = *machine.GetCpu()->GetCpu6502();
            FakeBankSource     source;
            CpuTrace::Entry    entry  = {};



            cpu.GetTrace().SetBankSource (&source);
            machine.GetCpu()->SetPC            (kPc);
            machine.GetCpu()->EnableTrace      (kCapacity);
            machine.GetCpu()->SetInterruptLine (CpuInterruptKind::kNonMaskable, true);
            machine.GetCpu()->StepOne();

            Assert::IsTrue   (cpu.GetTrace().TryGetEntry (0, entry));
            Assert::IsTrue   (entry.m6502.dispatch != CpuTrace::kIntrNone, L"the interrupt's entry");
            Assert::AreEqual ((int) DebugAddressSpace::Bank, (int) entry.m6502.pcSpace);
            Assert::AreEqual ((int) FakeBankSource::kBank,   (int) entry.m6502.pcBank);

            cpu.GetTrace().SetBankSource (nullptr);
        }



        TEST_METHOD (TraceEntry_RecordsNoBanksWithoutASource)
        {
            CpuFetchObservers    observers;
            CpuTrace             trace (observers, nullptr);
            CpuTrace::Entry      entry  = {};
            CpuTrace::Entry    * pushed = nullptr;



            trace.Enable (kCapacity);

            pushed     = &trace.PushNext();
            pushed->pc = kPc;

            trace.StampBank    (*pushed);
            trace.RecordAccess (kPointer, kData, true, kPc + kStoreLength);

            Assert::IsTrue   (trace.TryGetEntry (0, entry));
            Assert::AreEqual ((int) DebugAddressSpace::CurrentView, (int) entry.m6502.pcSpace);
            Assert::AreEqual ((int) DebugAddressSpace::CurrentView, (int) entry.m6502.accessSpace);
        }



        TEST_METHOD (TraceLine_PrintsABankedAccessWithItsBank)
        {
            TraceRecord  record;



            record.hasAccess     = true;
            record.accessAddress = kPc;
            record.accessSpace   = DebugAddress::MakeBank (FakeBankSource::kBank, kPc);

            Assert::AreEqual (std::string ("BANK2:3000"), AppleWinFormatter::FormatTraceAccess (record));

            record.accessSpace = DebugAddress (kPc);

            Assert::AreEqual (std::string ("3000"), AppleWinFormatter::FormatTraceAccess (record));
        }



        TEST_METHOD (Project_BankAddressesComeBackInTheNextSession)
        {
            std::unique_ptr<SessionRig>    firstRig  = std::make_unique<SessionRig>();
            std::unique_ptr<SessionRig>    secondRig = std::make_unique<SessionRig>();
            SessionRig                   & first     = *firstRig;
            SessionRig                   & second    = *secondRig;
            DebugProject                   project;
            DebugProject                   read;
            std::string                    error;
            std::vector<std::string>       failures;



            first.rig.RunOk ("BP BANK2:3000");
            first.rig.RunOk ("BPM BANK1:4000");
            first.rig.RunOk ("WA BANK2:5000");
            first.rig.RunOk ("BMA BANK1:6000");

            project.CaptureItems (first.rig.session);

            Assert::IsTrue (DebugProject::TryParse (project.ToJson (L"C:\\Work"), L"C:\\Work", read, error), TextEncoding::NarrowToWide (error).c_str());
            read.ApplyItems (second.rig.session, failures);

            Assert::IsTrue   (failures.empty(), failures.empty() ? L"" : TextEncoding::NarrowToWide (failures.front()).c_str());
            Assert::AreEqual (List (first, "BPL"), List (second, "BPL"));
            Assert::AreEqual (List (first, "WL"),  List (second, "WL"));
            Assert::AreEqual (List (first, "BML"), List (second, "BML"));
            Assert::IsTrue   (List (second, "BPL").find ("BANK2:$3000") != std::string::npos, L"the breakpoint keeps its bank");
            Assert::IsTrue   (List (second, "BPL").find ("BANK1:") != std::string::npos,      L"the data breakpoint keeps its bank");
        }



        TEST_METHOD (Project_RegisterChangeBreakpointsComeBackInTheNextSession)
        {
            std::unique_ptr<SessionRig>    firstRig  = std::make_unique<SessionRig>();
            std::unique_ptr<SessionRig>    secondRig = std::make_unique<SessionRig>();
            SessionRig                   & first     = *firstRig;
            SessionRig                   & second    = *secondRig;
            DebugProject                   project;
            DebugProject                   read;
            std::string                    error;
            std::vector<std::string>       failures;



            first.rig.target.machineRegisters  = { { "E", 0, "" }, { "B", 0, "" }, { "Z", 0, "" } };
            second.rig.target.machineRegisters = first.rig.target.machineRegisters;

            first.rig.RunOk ("BPREG BANK 02");
            first.rig.RunOk ("BPREG ENV BIT 4 1");
            first.rig.RunOk ("BPREG ZP");

            project.CaptureItems (first.rig.session);

            Assert::IsTrue (DebugProject::TryParse (project.ToJson (L"C:\\Work"), L"C:\\Work", read, error), TextEncoding::NarrowToWide (error).c_str());
            read.ApplyItems (second.rig.session, failures);

            Assert::IsTrue    (failures.empty(), failures.empty() ? L"" : TextEncoding::NarrowToWide (failures.front()).c_str());
            Assert::AreEqual  (List (first, "BPL"), List (second, "BPL"));
            Assert::AreEqual  (first.rig.session.GetBreakpoints().GetAll().size(), second.rig.session.GetBreakpoints().GetAll().size());
            Assert::IsNotNull (second.rig.target.registerSink, L"the session listens for a change");
        }



        //  Each register of an Apple ///'s memory map, written as its VIA
        //  writes it. The other two registers don't stop it.
        TEST_METHOD (RegisterChange_StopsOnAnApple3sRegisters)
        {
            MachineHandlerRig<BreakpointHandlers>    rig ("Apple3");
            Apple3Mmu                              & mmu = rig.machine.GetApple3()->GetMmu();



            mmu.SetBank        (0);
            mmu.SetZeroPage    (0x18);
            mmu.SetEnvironment (0x74);

            rig.RunOk ("BPREG BANK 01");
            mmu.SetZeroPage (0x1A);
            Assert::IsFalse (rig.session.ShouldStopBefore (kPc), L"the zero page register");
            mmu.SetBank (1);
            Assert::IsTrue  (rig.session.ShouldStopBefore (kPc), L"the bank register");

            rig.RunOk ("BPC *");
            rig.RunOk ("BPREG ENV BIT 7 1");
            mmu.SetEnvironment (0x34);
            Assert::IsFalse (rig.session.ShouldStopBefore (kPc), L"another environment bit");
            mmu.SetEnvironment (0xB4);
            Assert::IsTrue  (rig.session.ShouldStopBefore (kPc), L"the environment register");

            rig.RunOk ("BPC *");
            rig.RunOk ("BPREG ZP");
            mmu.SetBank (2);
            Assert::IsFalse (rig.session.ShouldStopBefore (kPc), L"the bank register");
            mmu.SetZeroPage (0x18);
            Assert::IsTrue  (rig.session.ShouldStopBefore (kPc), L"the zero page register");
        }



        TEST_METHOD (Project_FromAnAppleIi_LoadsInTheCurrentView)
        {
            SessionRig                  session;
            DebugProject                project;
            std::vector<std::string>    failures;
            Breakpoint                  entry;



            project.breakpoints = { { .line = "BP 3000" } };
            project.ApplyItems (session.rig.session, failures);

            Assert::IsTrue   (failures.empty());
            Assert::AreEqual ((size_t) 1, session.rig.session.GetBreakpoints().GetAll().size());

            entry = session.rig.session.GetBreakpoints().GetAll().at (0);

            Assert::IsTrue   (entry.space.IsCurrentView(), L"an address with no bank stops in every bank");
            Assert::AreEqual ((int) kPc, (int) entry.first);
        }



        //  An Apple II's map has the four spaces it always had, and every
        //  table is the size it always was.
        TEST_METHOD (HeatMap_AnAppleIiAllocatesWhatItAlwaysHas)
        {
            constexpr size_t      kAppleIiSpaces  = 4;
            constexpr size_t      kKinds          = 6;
            constexpr size_t      kAddresses      = 0x10000;
            constexpr size_t      kEntries        = kAppleIiSpaces * kKinds * kAddresses;
            constexpr size_t      kWordsPerSpace  = kAddresses / AccessHeatMap::kBitsPerWord;
            constexpr size_t      kKeptWords      = 2 * kWordsPerSpace + 3 * kWordsPerSpace + (kAppleIiSpaces + 1) * kWordsPerSpace;
            std::vector<Byte>     main (kAddresses);
            std::vector<Byte>     aux  (kAddresses);
            std::vector<uint64_t> kept;
            std::vector<int64_t>  totals;
            AccessHeatMap         map;



            map.GetBankMap().AddRegion (main.data(), main.size(), HeatSpace::Main, 0);
            map.GetBankMap().AddRegion (aux.data(),  aux.size(),  HeatSpace::Aux,  0);
            map.Start (GetCpu65C02InstructionSet(), 0);
            map.GetKeptBits (kept);
            map.GetTotalsNow (totals);

            Assert::AreEqual (kAppleIiSpaces, map.GetSpaceCount());
            Assert::AreEqual (kEntries,       map.GetHeatTable().size());
            Assert::AreEqual (kEntries,       totals.size());
            Assert::AreEqual (kKeptWords,     kept.size());
        }



        //  An Apple /// adds a space for each two banks it has installed, and
        //  no more: 128K has banks 0 to 2, 256K banks 0 to 6.
        TEST_METHOD (HeatMap_AddsSpaceForTheInstalledBanksOnly)
        {
            constexpr Byte        kBanks128K = 3;
            constexpr Byte        kBanks256K = 7;
            std::vector<Byte>     ram (kBanks256K * HeatBankMap::kBankSize);
            AccessHeatMap         map128K;
            AccessHeatMap         map256K;



            for (Byte bank = 0; bank < kBanks256K; bank++)
            {
                if (bank < kBanks128K)
                {
                    map128K.GetBankMap().AddBank (ram.data() + bank * HeatBankMap::kBankSize, bank);
                }

                map256K.GetBankMap().AddBank (ram.data() + bank * HeatBankMap::kBankSize, bank);
            }

            map128K.Start (GetCpu65C02InstructionSet(), 0);
            map256K.Start (GetCpu65C02InstructionSet(), 0);

            Assert::AreEqual (AccessHeatMap::kBaseSpaceCount + 2, map128K.GetSpaceCount());
            Assert::AreEqual (AccessHeatMap::kBaseSpaceCount + 4, map256K.GetSpaceCount());
            Assert::AreEqual (map128K.GetEntryCount(), map128K.GetHeatTable().size());
            Assert::IsTrue   (map128K.GetBankMap().HasBank (2));
            Assert::IsFalse  (map128K.GetBankMap().HasBank (3), L"an absent bank");
        }



        TEST_METHOD (HeatMap_PacksTwoBanksToASpaceAndGivesBankAddressesBack)
        {
            HeatLocation  location;
            Byte          bank    = 0;
            Word          address = 0;



            location = HeatBankMap::GetBankLocation (0, 0x2000);
            Assert::AreEqual ((int) HeatSpace::Banks, (int) location.space);
            Assert::AreEqual ((int) 0x0000,           (int) location.index);

            location = HeatBankMap::GetBankLocation (1, 0x2000);
            Assert::AreEqual ((int) HeatSpace::Banks, (int) location.space);
            Assert::AreEqual ((int) 0x8000,           (int) location.index, L"the second bank of the pair");

            location = HeatBankMap::GetBankLocation (3, 0x9FFF);
            Assert::AreEqual ((int) HeatSpace::Banks + 1, (int) location.space);
            Assert::AreEqual ((int) 0xFFFF,               (int) location.index);

            Assert::IsTrue   (HeatBankMap::TryGetBankAddress (location, bank, address));
            Assert::AreEqual ((int) 3,      (int) bank);
            Assert::AreEqual ((int) 0x9FFF, (int) address);
            Assert::IsFalse  (HeatBankMap::TryGetBankAddress (HeatLocation { HeatSpace::Main, 0x3000 }, bank, address));
        }



        //  A read of $3000 with bank 3 switched in counts at bank 3's $3000,
        //  and not at bank 2's, which shares its space with bank 3.
        TEST_METHOD (HeatMap_CountsAnAccessInTheBankItLandsIn)
        {
            constexpr Byte        kBankCount  = 4;
            constexpr Byte        kSelected   = 3;
            constexpr int         kFirstPage  = HeatBankMap::kBankFirst >> 8;
            constexpr int         kLastPage   = HeatBankMap::kBankLast >> 8;
            constexpr Word        kRead       = 0x3000;
            constexpr size_t      kPageSize   = 0x100;
            std::vector<Byte>     ram (kBankCount * HeatBankMap::kBankSize);
            MemoryBus             bus;
            AccessHeatMap         map;
            HeatLocation          selected    = HeatBankMap::GetBankLocation (kSelected,     kRead);
            HeatLocation          other       = HeatBankMap::GetBankLocation (kSelected - 1, kRead);



            for (int page = kFirstPage; page <= kLastPage; page++)
            {
                bus.SetReadPage  (page, ram.data() + kSelected * HeatBankMap::kBankSize + (page - kFirstPage) * kPageSize);
                bus.SetWritePage (page, ram.data() + kSelected * HeatBankMap::kBankSize + (page - kFirstPage) * kPageSize);
            }

            map.GetBankMap().SetBus (&bus);

            for (Byte bank = 0; bank < kBankCount; bank++)
            {
                map.GetBankMap().AddBank (ram.data() + bank * HeatBankMap::kBankSize, bank);
            }

            map.Start (GetCpu65C02InstructionSet(), 0);
            map.OnWatchedAccess (kRead, 0, BusAccess::Read, std::nullopt);
            map.Fold (0);

            Assert::AreEqual ((int) selected.space, (int) other.space, L"banks 2 and 3 share a space");
            Assert::AreEqual ((uint64_t) 1, map.GetTotal (selected.space, HeatKind::Read, selected.index));
            Assert::AreEqual ((uint64_t) 0, map.GetTotal (other.space,    HeatKind::Read, other.index));
            Assert::AreEqual ((uint64_t) 1, map.GetTotal (HeatSpace::Cpu, HeatKind::Read, kRead));
        }



        TEST_METHOD (HeatMapOptions_ShowsANumberedBankAtTheAddressesItCovers)
        {
            HeatMapOptions          options;
            HeatMapOptions::Bank    bank     = HeatMapOptions::MakeNumberedBank (3);
            HeatMapOptions::Bank    parsed   = HeatMapOptions::Bank::Cpu;
            HeatBankMap             bankMap;
            std::vector<Byte>       ram (HeatBankMap::kBankSize);
            HeatLocation            location = HeatMapOptions::GetLocation (bank, 0x3000);
            Word                    shown    = 0;
            Byte                    number   = 0;



            options.bank = bank;

            Assert::AreEqual (std::string ("fade=10 view=all bank=bank3"), options.ToText());
            Assert::IsTrue   (HeatMapOptions::FromText (options.ToText()) == options);
            Assert::IsTrue   (HeatMapOptions::TryGetBankNumber (bank, number));
            Assert::AreEqual ((int) 3, (int) number);
            Assert::IsFalse  (HeatMapOptions::TryGetBankNumber (HeatMapOptions::Bank::Rom, number));
            Assert::IsFalse  (HeatMapOptions::TryGetBank ("bank16", parsed), L"past the last bank a machine can have");

            Assert::AreEqual (std::wstring (L"Bank 3"),       HeatMapOptions::GetBankLabel (bank));
            Assert::AreEqual (std::wstring (L"Bank 3 $3000"), HeatMapOptions::DescribeLocation (bank, 0x3000, false));
            Assert::IsTrue   (HeatMapOptions::IsShown (bank, 0x2000));
            Assert::IsTrue   (HeatMapOptions::IsShown (bank, 0x9FFF));
            Assert::IsFalse  (HeatMapOptions::IsShown (bank, 0x1FFF));
            Assert::IsFalse  (HeatMapOptions::IsShown (bank, 0xA000));

            Assert::AreEqual ((int) HeatBankMap::GetBankLocation (3, 0x3000).space, (int) location.space);
            Assert::AreEqual ((int) HeatBankMap::GetBankLocation (3, 0x3000).index, (int) location.index);
            Assert::IsTrue   (HeatMapOptions::TryGetShownAddress (bank, location, shown));
            Assert::AreEqual ((int) 0x3000, (int) shown);
            Assert::IsFalse  (HeatMapOptions::TryGetShownAddress (HeatMapOptions::MakeNumberedBank (2), location, shown), L"bank 2 shares the space");

            Assert::IsFalse  (HeatMapOptions::IsAvailable (bank, bankMap));
            bankMap.AddBank (ram.data(), 3);
            Assert::IsTrue   (HeatMapOptions::IsAvailable (bank, bankMap));
        }



        //  The same address in two banks is two rows of the profile, each
        //  printed with its bank.
        TEST_METHOD (Profile_CountsTheSameAddressInTwoBanksApart)
        {
            constexpr Byte            kLda    = 0xAD;
            constexpr Byte            kCycles = 4;
            ProfileTable              table;
            ProfileData               data;
            Reply                     reply;
            std::string               text;



            table.SetOn (true);
            table.Record (DebugAddress::MakeBank (1, kPc), kLda, kCycles, 0);
            table.Record (DebugAddress::MakeBank (2, kPc), kLda, kCycles, 0);
            table.Record (DebugAddress::MakeBank (2, kPc), kLda, kCycles, 0);
            table.Record ((Word) 0x0300, kLda, kCycles, 0);

            Assert::AreEqual ((size_t) 3, table.GetByAddress().size());
            Assert::AreEqual ((uint64_t) kCycles,     table.GetByAddress().at (ProfileTable::GetKey (DebugAddress::MakeBank (1, kPc))));
            Assert::AreEqual ((uint64_t) 2 * kCycles, table.GetByAddress().at (ProfileTable::GetKey (DebugAddress::MakeBank (2, kPc))));
            Assert::AreEqual ((uint64_t) kCycles,     table.GetByAddress().at (0x0300), L"an address in the current view is its own key");
            Assert::IsTrue   (ProfileTable::KeyToAddress (ProfileTable::GetKey (DebugAddress::MakeBank (2, kPc))) == DebugAddress::MakeBank (2, kPc));

            data.isOn         = true;
            data.list         = ProfileList::Addresses;
            data.instructions = 3;
            data.cycles       = 3 * kCycles;
            data.addresses.push_back ({ kPc, "", 2 * kCycles, DebugAddress::MakeBank (2, kPc) });

            reply.data = data;
            AppleWinFormatter::Format (reply);

            for (const std::string & line : reply.text)
            {
                text += line + "\n";
            }

            Assert::IsTrue (text.find ("BANK2:$3000") != std::string::npos, TextEncoding::NarrowToWide (text).c_str());
        }



        //  The PROFILE address column widens to fit a bank prefix, so the
        //  columns line up; without one, it prints as on an Apple II.
        TEST_METHOD (Profile_AddressColumnFitsTheBankPrefix)
        {
            constexpr uint64_t  kCycles = 8;
            ProfileData         data;
            Reply               plain;
            Reply               banked;



            data.isOn         = true;
            data.list         = ProfileList::Addresses;
            data.instructions = 2;
            data.cycles       = 2 * kCycles;
            data.addresses.push_back ({ kPc, "", kCycles, DebugAddress (kPc) });

            plain.data = data;
            AppleWinFormatter::Format (plain);

            Assert::IsTrue (std::ranges::find (plain.text, std::string ("Address Symbol                   Cycles Percent")) != plain.text.end(), L"the Apple II header");
            Assert::IsTrue (std::ranges::find (plain.text, std::string ("$3000                                 8   50.0%")) != plain.text.end(), L"the Apple II row");

            data.addresses.push_back ({ kPc, "", kCycles, DebugAddress::MakeBank (2, kPc) });

            banked.data = data;
            AppleWinFormatter::Format (banked);

            Assert::IsTrue (std::ranges::find (banked.text, std::string ("Address     Symbol                   Cycles Percent")) != banked.text.end(), L"the header widened");
            Assert::IsTrue (std::ranges::find (banked.text, std::string ("BANK2:$3000                               8   50.0%")) != banked.text.end(), L"the banked row");
            Assert::IsTrue (std::ranges::find (banked.text, std::string ("$3000                                     8   50.0%")) != banked.text.end(), L"the plain row lines up");
        }


        //  The scanline and cycle come from the Apple ///'s time base, so the
        //  status bar, the beam breakpoints and the video log have its beam.
        TEST_METHOD (VideoPosition_FollowsTheTimeBase)
        {
            static constexpr int  kSteps = 200;

            TestMachine            machine ("Apple3");
            MachineDebugTarget     target  (machine);
            Apple3TimeBase       & time    = machine.GetApple3()->GetTimeBase();
            uint32_t               last    = 0;



            for (int i = 0; i < kSteps; i++)
            {
                machine.GetRunner().StepOne();
                last = std::max (last, target.GetVideoPosition().scanline);

                Assert::AreEqual (time.GetLine(),        target.GetVideoPosition().scanline);
                Assert::AreEqual (time.GetStateInLine(), target.GetVideoPosition().cycleInLine);
            }

            Assert::IsTrue (last > 1, L"the beam moves");
        }


        //  A history rebuild connects its map to the replaying machine
        //  before it starts the map, so the map has the machine's banks.
        TEST_METHOD (HistoryRebuild_HeatMapHasTheReplayingMachinesBanks)
        {
            TestMachine    machine ("Apple3");
            AccessHeatMap  map;
            bool           isConnected = false;



            isConnected = MachineDebugTarget::TryConnectHeatMap (machine, &map);
            map.Restart (machine.GetCpu()->GetCpu6502()->GetInstructionSet(), 0);

            Assert::IsTrue   (isConnected);
            Assert::IsTrue   (map.GetBankMap().HasBank (0));
            Assert::IsTrue   (map.GetSpaceCount() > AccessHeatMap::kBaseSpaceCount, L"a space for the banks");
            Assert::AreEqual (map.GetEntryCount(), map.GetHeatTable().size());

            isConnected = MachineDebugTarget::TryConnectHeatMap (machine, nullptr);
            Assert::IsTrue   (isConnected);
        }



        //  A profile rebuilt from history counts each address in the bank
        //  switched in when the instruction there ran.
        TEST_METHOD (HistoryRebuild_ProfileCountsInTheBankSwitchedIn)
        {
            constexpr Byte                                    kBank  = 1;
            constexpr Byte                                    kSp    = 0xFF;
            constexpr Byte                                    kNop   = 0xEA;
            TestMachine                                       machine ("Apple3");
            ProfileEventProbe                                 probe;
            std::vector<DebugEventEntry<ProfileBlockPtr>>     entries;
            ProfileTable                                      table;
            RoutineProfile                                    routines;
            HRESULT                                           hr     = S_OK;



            machine.GetApple3()->GetMmu().SetBank (kBank);

            probe.Begin (0, UINT64_MAX - 1);
            hr = probe.Attach (machine, entries);
            Assert::AreEqual (S_OK, hr);

            probe.OnWatchedFetch (kPc, kSp, kNop);
            probe.Detach (machine);

            Assert::AreEqual ((size_t) 1, entries.size());
            table.Add    (entries[0].event->table);
            routines.Merge (entries[0].event->routines);

            Assert::IsTrue   (table.GetByAddress().contains (ProfileTable::GetKey (DebugAddress::MakeBank (kBank, kPc))));
            Assert::IsFalse  (table.GetByAddress().contains (kPc), L"not in the current view");
            Assert::IsTrue   (routines.GetTopCycles().contains (ProfileTable::GetKey (DebugAddress::MakeBank (kBank, kPc))), L"the cycles outside a routine");
        }
    };
}
