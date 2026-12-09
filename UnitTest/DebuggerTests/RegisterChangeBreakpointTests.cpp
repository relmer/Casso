#include "Pch.h"

#include "Apple3Tests/Apple3TestFixture.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/IRegisterChangeSink.h"
#include "Debugger/RegisterChangeSpecText.h"
#include "Debugger/ReplyJson.h"
#include "DebuggerTests/HandlerTestRig.h"
#include "Ui/Debugger/BreakpointColumns.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterChangeBreakpointTests
//
//  The Apple ///'s bank, environment and zero page change breakpoints: what
//  a change must be to stop, BPREG in each command mode, the stop at the
//  boundary after the change, the listener on the memory map, and the row
//  in the Breakpoints pane.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (RegisterChangeBreakpointTests)
    {
    public:

        using Rig = HandlerRig<BreakpointHandlers>;

        static constexpr Word  kPc = 0x3000;


        //  Records each change the memory map reports.
        class RecordingSink : public IRegisterChangeSink
        {
        public:
            struct Change
            {
                ChangedRegister  reg      = ChangedRegister::Bank;
                Byte             previous = 0;
                Byte             value    = 0;
            };

            std::vector<Change>  changes;

            void OnRegisterChange (ChangedRegister reg, Byte previous, Byte value) override
            {
                changes.push_back ({ reg, previous, value });
            }
        };

        //  The registers a mock target lists, so BPREG is accepted.
        static void ListRegisters (Rig & rig)
        {
            rig.target.machineRegisters = { { "E", 0, "" }, { "B", 0, "" }, { "Z", 0, "" } };
        }

        static Reply Run (Rig & rig, const std::string & line, CommandMode mode)
        {
            Reply  reply = rig.session.ExecuteLine (line, mode);



            rig.session.FormatReply (reply, mode);
            return reply;
        }

        static RegisterChangeSpec GetOnlySpec (Rig & rig)
        {
            const std::vector<Breakpoint> &  entries = rig.session.GetBreakpoints().GetAll();



            Assert::AreEqual ((size_t) 1, entries.size());
            Assert::AreEqual ((int) BreakpointKind::RegisterChange, (int) entries.at (0).kind);
            Assert::IsTrue   (entries.at (0).registerChange.has_value());
            return *entries.at (0).registerChange;
        }



        TEST_METHOD (AnyChange_Stops_ButAWriteOfTheSameValueDoesNot)
        {
            RegisterChangeSpec  spec;



            spec.reg = ChangedRegister::ZeroPage;

            Assert::IsTrue  (RegisterChangeSpecText::IsMatch (spec, 0x1A, 0x18));
            Assert::IsFalse (RegisterChangeSpecText::IsMatch (spec, 0x18, 0x18));
        }


        TEST_METHOD (AValue_StopsOnlyOnAChangeToIt)
        {
            RegisterChangeSpec  spec;



            spec.value = 2;

            Assert::IsTrue  (RegisterChangeSpecText::IsMatch (spec, 1, 2));
            Assert::IsFalse (RegisterChangeSpecText::IsMatch (spec, 2, 3));
            Assert::IsFalse (RegisterChangeSpecText::IsMatch (spec, 2, 2), L"no change");
        }


        TEST_METHOD (ABit_StopsOnAChangeOfThatBit_ToTheLevelWhenGiven)
        {
            RegisterChangeSpec  anyLevel;
            RegisterChangeSpec  toZero;



            anyLevel.reg = ChangedRegister::Environment;
            anyLevel.bit = 4;
            toZero       = anyLevel;
            toZero.value = 0;

            Assert::IsTrue  (RegisterChangeSpecText::IsMatch (anyLevel, 0x30, 0x20), L"bit 4 cleared");
            Assert::IsTrue  (RegisterChangeSpecText::IsMatch (anyLevel, 0x20, 0x30), L"bit 4 set");
            Assert::IsFalse (RegisterChangeSpecText::IsMatch (anyLevel, 0x30, 0x31), L"another bit");
            Assert::IsTrue  (RegisterChangeSpecText::IsMatch (toZero,   0x30, 0x20));
            Assert::IsFalse (RegisterChangeSpecText::IsMatch (toZero,   0x20, 0x30), L"set, not cleared");
        }


        TEST_METHOD (Casso_SetsEachRegisterAndForm)
        {
            Rig                 rig;
            RegisterChangeSpec  spec;



            ListRegisters (rig);

            Assert::AreEqual ((int) CommandStatus::Ok, (int) Run (rig, "BPREG BANK 2", CommandMode::Casso).status);
            spec = GetOnlySpec (rig);
            Assert::AreEqual ((int) ChangedRegister::Bank, (int) spec.reg);
            Assert::AreEqual ((int) 2, (int) spec.value.value_or (0));
            Assert::IsFalse  (spec.bit.has_value());

            rig.RunOk ("BPC *");
            Assert::AreEqual ((int) CommandStatus::Ok, (int) Run (rig, "bpreg env bit 4 0", CommandMode::Casso).status);
            spec = GetOnlySpec (rig);
            Assert::AreEqual ((int) ChangedRegister::Environment, (int) spec.reg);
            Assert::AreEqual (4, spec.bit.value_or (-1));
            Assert::AreEqual ((int) 0, (int) spec.value.value_or (1));

            rig.RunOk ("BPC *");
            Assert::AreEqual ((int) CommandStatus::Ok, (int) Run (rig, "BPREG ZP IF A == 1", CommandMode::Casso).status);
            spec = GetOnlySpec (rig);
            Assert::AreEqual ((int) ChangedRegister::ZeroPage, (int) spec.reg);
            Assert::IsFalse  (spec.value.has_value());
            Assert::AreEqual (std::string ("A == 1"), rig.session.GetBreakpoints().GetAll().at (0).condition.text);
        }


        TEST_METHOD (EachMode_SetsTheBreakpointInItsOwnSpelling)
        {
            const std::pair<const char *, CommandMode>  lines[] =
            {
                { "BPREG BANK 2",     CommandMode::AppleWin  },
                { "/BPREG BANK 2",    CommandMode::Monitor   },
                { "BPREG bank 2",     CommandMode::GSSquared },
                { "!BPREG bank 2",    CommandMode::WinDbg    },
            };

            for (const auto & [line, mode] : lines)
            {
                Rig           rig;
                std::wstring  where = TextEncoding::NarrowToWide (line);
                Reply         reply;



                ListRegisters (rig);
                reply = Run (rig, line, mode);

                Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status, (where + L": " + TextEncoding::NarrowToWide (reply.error.detail)).c_str());
                Assert::AreEqual ((int) ChangedRegister::Bank, (int) GetOnlySpec (rig).reg, where.c_str());
            }
        }


        TEST_METHOD (BadArguments_AreAnErrorAndSetNothing)
        {
            Rig  rig;



            ListRegisters (rig);

            for (const char * line : { "BPREG", "BPREG PC", "BPREG BANK 100", "BPREG ENV BIT 8", "BPREG ENV BIT 3 2", "BPREG BANK 2 3" })
            {
                Assert::AreNotEqual ((int) CommandStatus::Ok, (int) Run (rig, line, CommandMode::Casso).status, TextEncoding::NarrowToWide (line).c_str());
            }

            Assert::IsTrue (rig.session.GetBreakpoints().GetAll().empty());
        }


        TEST_METHOD (AMachineWithoutTheRegisters_IsAnError)
        {
            Rig    rig;
            Reply  reply = Run (rig, "BPREG BANK", CommandMode::Casso);



            Assert::AreEqual ((int) CommandStatus::Error, (int) reply.status);
            Assert::IsTrue   (rig.session.GetBreakpoints().GetAll().empty());
            Assert::IsNull   (rig.target.registerSink, L"no listener");
        }


        TEST_METHOD (AChange_StopsAtTheNextBoundary_AndCountsTheHit)
        {
            Rig  rig;



            ListRegisters (rig);
            rig.RunOk ("BPREG BANK 2");

            Assert::IsNotNull (rig.target.registerSink, L"the listener is attached");
            Assert::IsFalse   (rig.session.ShouldStopBefore (kPc), L"no change yet");

            rig.target.registerSink->OnRegisterChange (ChangedRegister::Bank, 2, 3);
            Assert::IsFalse   (rig.session.ShouldStopBefore (kPc), L"a change to bank 3");

            rig.target.registerSink->OnRegisterChange (ChangedRegister::ZeroPage, 1, 2);
            Assert::IsFalse   (rig.session.ShouldStopBefore (kPc), L"another register");

            rig.target.registerSink->OnRegisterChange (ChangedRegister::Bank, 1, 2);
            Assert::IsTrue    (rig.session.ShouldStopBefore (kPc), L"a change to bank 2");
            Assert::IsFalse   (rig.session.ShouldStopBefore (kPc), L"once");
            Assert::AreEqual  ((uint32_t) 1, rig.session.GetBreakpoints().GetAll().at (0).hits);
        }


        TEST_METHOD (ClearingTheLastOne_DetachesTheListener)
        {
            Rig  rig;



            ListRegisters (rig);
            rig.RunOk ("BPREG ZP");
            Assert::IsNotNull (rig.target.registerSink);

            rig.RunOk ("BPD 0");
            Assert::IsNull (rig.target.registerSink, L"disabled");

            rig.RunOk ("BPE 0");
            rig.RunOk ("BPC 0");
            Assert::IsNull (rig.target.registerSink, L"cleared");
        }


        TEST_METHOD (ListSaveAndJson_DescribeTheChange)
        {
            Rig             rig;
            std::string     list;
            BreakpointInfo  info;
            std::string     json;



            ListRegisters (rig);
            rig.RunOk ("BPREG ENV BIT 4 1 IF A == 1");

            for (const std::string & line : rig.RunOk ("BPL").text)
            {
                list += line + "\n";
            }

            info = BreakpointHandlers::MakeInfo (rig.session.GetBreakpoints().GetAll().at (0));
            json = ReplyJson::WriteReply (rig.session.ExecuteLine ("BPL"), std::nullopt);

            Assert::IsTrue   (list.find ("on environment bit 4 change to 1 if A == 1") != std::string::npos, TextEncoding::NarrowToWide (list).c_str());
            Assert::AreEqual (std::string ("BPREG ENV BIT 4 1 IF A == 1"), BreakpointHandlers::MakeDefinition (info));
            Assert::IsTrue   (json.find ("\"kind\":\"registerChange\"") != std::string::npos, TextEncoding::NarrowToWide (json).c_str());
            Assert::IsTrue   (json.find ("\"register\":{\"name\":\"E\",\"bit\":4,\"value\":1}") != std::string::npos, TextEncoding::NarrowToWide (json).c_str());
        }


        TEST_METHOD (TheSavedDefinition_SetsTheSameBreakpoint)
        {
            Rig          rig;
            std::string  definition;



            ListRegisters (rig);
            rig.RunOk ("BPREG BANK 0E");
            definition = BreakpointHandlers::MakeDefinition (BreakpointHandlers::MakeInfo (rig.session.GetBreakpoints().GetAll().at (0)));

            rig.RunOk ("BPC *");
            rig.RunOk (definition);

            Assert::AreEqual (std::string ("BPREG BANK 0E"), definition);
            Assert::AreEqual ((int) 0x0E, (int) GetOnlySpec (rig).value.value_or (0));
        }


        TEST_METHOD (ThePaneRow_ShowsTheRegisterAndTheChange)
        {
            DebuggerViewSnapshot                  snapshot;
            DebuggerViewSnapshot::BreakpointLine  bp;
            BreakpointColumns::Cells              cells;



            bp.info.kind           = BreakpointKind::RegisterChange;
            bp.info.registerChange = RegisterChangeSpec { ChangedRegister::ZeroPage, (Byte) 0x18, std::nullopt };
            snapshot.breakpoints.push_back (bp);

            cells = BreakpointColumns::GetCells (snapshot, snapshot.breakpoints[0]);

            Assert::AreEqual (std::string ("Zero page change to $18"), cells[(size_t) BreakpointColumns::Column::Name]);
            Assert::AreEqual (std::string ("Register"),                cells[(size_t) BreakpointColumns::Column::Kind]);
            Assert::AreEqual (std::string ("Zero page"),               cells[(size_t) BreakpointColumns::Column::Trigger]);
            Assert::IsTrue   (cells[(size_t) BreakpointColumns::Column::Address].empty());
        }


        TEST_METHOD (TheMemoryMap_ReportsEachChange_AndNoWriteOfTheSameValue)
        {
            Apple3TestFixture  f;
            RecordingSink      sink;



            f.mmu.SetBank (1);
            f.mmu.SetRegisterChangeSink (&sink);

            f.mmu.SetBank        (1);
            f.mmu.SetBank        (2);
            f.mmu.SetZeroPage    (0x18);
            f.mmu.SetEnvironment ((Byte) (f.mmu.GetEnvironment() ^ Apple3Mmu::kEnvSlowClock));

            Assert::AreEqual ((size_t) 3, sink.changes.size());
            Assert::AreEqual ((int) ChangedRegister::Bank,        (int) sink.changes[0].reg);
            Assert::AreEqual ((int) 1,                            (int) sink.changes[0].previous);
            Assert::AreEqual ((int) 2,                            (int) sink.changes[0].value);
            Assert::AreEqual ((int) ChangedRegister::ZeroPage,    (int) sink.changes[1].reg);
            Assert::AreEqual ((int) 0x18,                         (int) sink.changes[1].value);
            Assert::AreEqual ((int) ChangedRegister::Environment, (int) sink.changes[2].reg);

            f.mmu.SetRegisterChangeSink (nullptr);
            f.mmu.SetBank (3);
            Assert::AreEqual ((size_t) 3, sink.changes.size(), L"detached");
        }
    };
}
