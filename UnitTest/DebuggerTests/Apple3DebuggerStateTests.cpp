#include "Pch.h"

#include "CpuFetchObservers.h"
#include "CpuTrace.h"
#include "ITraceBankSource.h"
#include "DebuggerTests/HandlerTestRig.h"
#include "Debugger/AppleWinFormatter.h"
#include "Debugger/DebugAddress.h"
#include "Debugger/DebugHandlerSet.h"
#include "Debugger/Project/DebugProject.h"
#include "Debugger/Reply.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DebuggerStateTests
//
//  The debugger's records of a machine with banked memory: the banks of the
//  PC and the access in a trace entry and their printed form, and a debug
//  project's bank addresses, with a project from an Apple II loading in the
//  current view.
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
            Assert::AreEqual ((int) DebugAddressSpace::Bank,   (int) entry.pcSpace);
            Assert::AreEqual ((int) FakeBankSource::kBank,     (int) entry.pcBank);
            Assert::AreEqual ((int) kPc,                       (int) entry.pcResolved);
            Assert::AreEqual ((int) DebugAddressSpace::System, (int) entry.accessSpace);
            Assert::AreEqual ((int) (FakeBankSource::kZeroPage | kPointer), (int) entry.accessResolved);
            Assert::AreEqual ((int) kPointer,                  (int) entry.accessAddress, L"the CPU's address");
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
            Assert::AreEqual ((int) DebugAddressSpace::CurrentView, (int) entry.pcSpace);
            Assert::AreEqual ((int) DebugAddressSpace::CurrentView, (int) entry.accessSpace);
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

            project.CaptureEngine (first.rig.session);

            Assert::IsTrue (DebugProject::TryParse (project.ToJson (L"C:\\Work"), L"C:\\Work", read, error), TextEncoding::NarrowToWide (error).c_str());
            read.ApplyEngine (second.rig.session, failures);

            Assert::IsTrue   (failures.empty(), failures.empty() ? L"" : TextEncoding::NarrowToWide (failures.front()).c_str());
            Assert::AreEqual (List (first, "BPL"), List (second, "BPL"));
            Assert::AreEqual (List (first, "WL"),  List (second, "WL"));
            Assert::AreEqual (List (first, "BML"), List (second, "BML"));
            Assert::IsTrue   (List (second, "BPL").find ("BANK2:$3000") != std::string::npos, L"the breakpoint keeps its bank");
            Assert::IsTrue   (List (second, "BPL").find ("BANK1:") != std::string::npos,      L"the data breakpoint keeps its bank");
        }



        TEST_METHOD (Project_FromAnAppleIi_LoadsInTheCurrentView)
        {
            SessionRig                  session;
            DebugProject                project;
            std::vector<std::string>    failures;
            Breakpoint                  entry;



            project.engineScript = { "BPC *", "BP 3000" };
            project.ApplyEngine (session.rig.session, failures);

            Assert::IsTrue   (failures.empty());
            Assert::AreEqual ((size_t) 1, session.rig.session.GetBreakpoints().GetAll().size());

            entry = session.rig.session.GetBreakpoints().GetAll().at (0);

            Assert::IsTrue   (entry.space.IsCurrentView(), L"an address with no bank stops in every bank");
            Assert::AreEqual ((int) kPc, (int) entry.first);
        }
    };
}
