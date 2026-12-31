#include "Pch.h"

#include "EmuTests/TestMachine.h"
#include "HResultAssert.h"

#include "Debugger/CallStack.h"
#include "Debugger/DebugMemoryView.h"
#include "Debugger/Reverse/ReverseHost.h"
#include "Shell/LiveCallRecord.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace LiveCallRecordTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DirectCallRecord
    //
    //  A call record with nothing deferred: the recorder gets each watched
    //  fetch and each access to the stack page as it happens. The live record
    //  has to come out the same.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class DirectCallRecord : public IOpcodeWatcher,
                             public IWatchSink
    {
    public:
        explicit DirectCallRecord (MachineHost & machine) :
            m_machine (machine),
            m_view    (machine)
        {
            Word  pc = machine.GetCpu()->GetPC();



            m_recorder.SetPeek          ([this] (Word address) { return PeekByte (address); });
            m_recorder.SetClock         ([this]                { return m_machine.GetCpu()->GetHistoryCycles(); });
            m_recorder.SetSourceLocator ([this] (Word address) { return m_view.GetSourceKey (address); });
            m_recorder.SetWriterLocator ([this]
            {
                return CallStackRecorder::FindStoreInProgress (m_machine.GetCpu()->GetCpu6502()->GetInstructionSet(), m_machine.GetCpu()->GetPC(),
                                                               [this] (Word address) { return PeekByte (address); });
            });

            CallStackRecorder::MarkOpcodes (m_opcodes.data());
            m_recorder.Begin (pc, PeekByte (pc), true);
            machine.GetRunner().SetOpcodeWatch (m_opcodes.data(), this);
            machine.GetMemoryBus().SetWatchSink (this);
            machine.GetMemoryBus().SetWatchedPage (0x01, true);
        }

        ~DirectCallRecord() override
        {
            m_machine.GetRunner().SetOpcodeWatch (nullptr, nullptr);
            m_machine.GetMemoryBus().SetWatchSink (nullptr);
        }

        void OnReset (bool isPowerCycle)
        {
            Word  pc = m_machine.GetCpu()->GetPC();



            m_recorder.OnReset (pc, PeekByte (pc), isPowerCycle);
        }

        CallRecord GetRecord()
        {
            Cpu6502Registers  registers = m_machine.GetCpu()->GetCpu6502()->GetRegisters();



            m_recorder.Settle (registers.pc, registers.sp);

            return m_recorder.GetRecord();
        }

        // IOpcodeWatcher
        void  OnWatchedFetch (Word pc, Byte sp, Byte opcode) override { m_recorder.OnInstruction (pc, sp, opcode); }

        // IWatchSink
        void  OnWatchedAccess (Word address, Byte value, BusAccess access, std::optional<Byte> previous) override
        {
            if (access == BusAccess::Write)
            {
                m_recorder.OnStackWrite (address, value, previous);
            }
        }

    private:
        Byte PeekByte (Word address) const
        {
            Byte  value  = 0;
            bool  isRead = m_view.TryPeek (address, value);



            return isRead ? value : (Byte) 0;
        }

        MachineHost              & m_machine;
        DebugMemoryView            m_view;
        CallStackRecorder          m_recorder;
        std::array<bool, 0x100>    m_opcodes = {};
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  LiveRig
    //
    //  A machine at power-on with history on. The live record starts with it,
    //  as the shell starts it.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class LiveRig
    {
    public:
        static constexpr int   kBudgetMb = 4;
        static constexpr Word  kStart    = 0x0800;
        static constexpr Word  kStackTop = 0xFF;

        TestMachine                      machine;
        ReverseHost                      history;
        std::unique_ptr<LiveCallRecord>  live;

        explicit LiveRig (const char * machineId = "Apple2e", int intervalFrames = 10) :
            machine (machineId, TestMachine::Slots::Empty),
            history (machine)
        {
            HRESULT  hr = S_OK;



            machine.PowerCycle();
            hr = history.StartRecording (ReverseHost::MakeSettings (kBudgetMb, intervalFrames));
            AssertSucceeded (hr, L"StartRecording");
        }

        void StartLive()
        {
            live = std::make_unique<LiveCallRecord> (machine);
            live->Start (history.GetController());
            Assert::IsTrue (live->IsWhole(), L"the record begins at power-on");
        }

        void Write (Word at, std::span<const Byte> bytes)
        {
            for (Byte value : bytes)
            {
                machine.GetMemoryBus().WriteByte (at++, value);
            }
        }

        void SetRegisters (Word pc, Byte sp)
        {
            Cpu6502Registers  registers = machine.GetCpu()->GetCpu6502()->GetRegisters();



            registers.pc = pc;
            registers.sp = sp;
            machine.GetCpu()->GetCpu6502()->SetRegisters (registers);
        }

        void Step (int count)
        {
            for (int i = 0; i < count; i++)
            {
                machine.GetRunner().StepOne();
            }
        }

        CallRecord TakeRecord()
        {
            CallRecord        record;
            CallRecordCopies  copies;
            bool              isTaken = false;



            live->Stop();
            isTaken = live->TryTake (record, copies);
            Assert::IsTrue (isTaken, L"the record is whole");

            return record;
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  LiveCallRecordTests
    //
    //  The call record made while the debugger is closed is the one a recorder
    //  makes by judging every call as it happens, though the CPU only appends
    //  the calls to a buffer: when the buffer fills, when an interrupt or a
    //  store into the stack page needs it sooner, and when a bank switch
    //  follows a call before the buffer is processed.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (LiveCallRecordTests)
    {
    public:
        static constexpr Byte  kJsr = 0x20;
        static constexpr Byte  kJmp = 0x4C;



        static void AssertSameFrame (const CallStackFrame & expected, const CallStackFrame & actual, const std::wstring & where)
        {
            Assert::AreEqual (expected.callSite,                 actual.callSite,                 (where + L": call site").c_str());
            Assert::AreEqual (expected.target,                   actual.target,                   (where + L": target").c_str());
            Assert::AreEqual ((int) expected.kind,               (int) actual.kind,               (where + L": kind").c_str());
            Assert::AreEqual (expected.stackLevel,               actual.stackLevel,               (where + L": stack level").c_str());
            Assert::AreEqual (expected.cycle,                    actual.cycle,                    (where + L": cycle").c_str());
            Assert::AreEqual (expected.isRewritten,              actual.isRewritten,              (where + L": rewritten").c_str());
            Assert::AreEqual (expected.hasRisen,                 actual.hasRisen,                 (where + L": risen").c_str());
            Assert::AreEqual ((int) expected.source,             (int) actual.source,             (where + L": source").c_str());
            Assert::AreEqual (expected.note,                     actual.note,                     (where + L": note").c_str());
        }



        static void AssertSameRecord (const CallRecord & expected, const CallRecord & actual, const std::wstring & where)
        {
            Assert::AreEqual (expected.isActive,               actual.isActive,               (where + L": on").c_str());
            Assert::AreEqual (expected.startCycle,             actual.startCycle,             (where + L": start").c_str());
            Assert::AreEqual (expected.frames.size(),          actual.frames.size(),          (where + L": frames").c_str());
            Assert::AreEqual (expected.breaks.size(),          actual.breaks.size(),          (where + L": breaks").c_str());
            Assert::AreEqual (expected.lastReturn.has_value(), actual.lastReturn.has_value(), (where + L": last return").c_str());

            for (size_t i = 0; i < expected.frames.size(); i++)
            {
                AssertSameFrame (expected.frames[i], actual.frames[i], where + std::format (L", frame {}", i));
            }

            for (size_t i = 0; i < expected.breaks.size(); i++)
            {
                Assert::AreEqual ((int) expected.breaks[i].info.kind, (int) actual.breaks[i].info.kind, (where + std::format (L", break {}: kind",   i)).c_str());
                Assert::AreEqual (expected.breaks[i].info.pc,         actual.breaks[i].info.pc,         (where + std::format (L", break {}: pc",     i)).c_str());
                Assert::AreEqual (expected.breaks[i].info.opcode,     actual.breaks[i].info.opcode,     (where + std::format (L", break {}: opcode", i)).c_str());
                Assert::AreEqual (expected.breaks[i].depth,           actual.breaks[i].depth,           (where + std::format (L", break {}: depth",  i)).c_str());
            }

            if (expected.lastReturn.has_value())
            {
                AssertSameFrame (*expected.lastReturn, *actual.lastReturn, where + L", last return");
            }
        }



        //  Random instructions, most of which move the stack pointer, store
        //  into the stack page or switch banks, and the offset of each.
        static std::vector<Byte> MakeProgram (std::mt19937 & random, std::vector<Word> & outOffsets)
        {
            static constexpr Byte    kPlain[]    = { 0x48, 0x68, 0x08, 0x28, 0x60, 0x60, 0x60, 0x40, 0xBA, 0x9A, 0xEA, 0xE8, 0xCA, 0x18 };
            static constexpr Byte    kStores[]   = { 0x8D, 0x9D, 0x99, 0xEE, 0x0E, 0x8E };
            static constexpr Word    kSwitches[] = { 0xC080, 0xC081, 0xC082, 0xC083, 0xC088, 0xC08B, 0xC002, 0xC003, 0xC004, 0xC005,
                                                     0xC006, 0xC007, 0xC008, 0xC009, 0xCFFF, 0xC300 };
            static constexpr size_t  kBytes      = 0x500;
            static constexpr Word    kBankStart  = 0xD000;
            std::vector<Byte>        program;
            std::vector<size_t>      calls;
            Word                     address     = 0;



            auto  add = [&program] (Byte opcode, Word operand)
            {
                program.push_back (opcode);
                program.push_back ((Byte) operand);
                program.push_back ((Byte) (operand >> 8));
            };

            outOffsets.clear();

            while (program.size() < kBytes)
            {
                outOffsets.push_back ((Word) program.size());

                switch (random() % 8)
                {
                case 0:
                case 1:
                    calls.push_back (program.size());
                    add (kJsr, 0);
                    break;

                case 2:
                    calls.push_back (program.size());
                    add (kJmp, 0);
                    break;

                case 3:
                    add (kStores[random() % std::size (kStores)], (Word) (0x0100 + random() % 0x100));
                    break;

                case 4:
                    add ((random() % 2 == 0) ? (Byte) 0xAD : (Byte) 0x8D, kSwitches[random() % std::size (kSwitches)]);
                    break;

                case 5:
                    program.push_back ((random() % 2 == 0) ? (Byte) 0xA2 : (Byte) 0xA9);    // LDX # or LDA #
                    program.push_back ((Byte) random());
                    break;

                default:
                    program.push_back ((random() % 40 == 0) ? (Byte) 0x00 : kPlain[random() % std::size (kPlain)]);
                    break;
                }
            }

            //  The calls and jumps go to instructions of the program, in main
            //  or auxiliary RAM or in the language card.
            for (size_t at : calls)
            {
                address         = (Word) (((random() % 4 == 0) ? kBankStart : LiveRig::kStart) + outOffsets[random() % outOffsets.size()]);
                program[at + 1] = (Byte) address;
                program[at + 2] = (Byte) (address >> 8);
            }

            return program;
        }



        //  The program in each bank a switch can map over it.
        static void LoadProgram (LiveRig & rig, const std::vector<Byte> & program)
        {
            MemoryBus  & bus = rig.machine.GetMemoryBus();



            rig.Write (LiveRig::kStart, program);
            bus.WriteByte (0xC005, 0);
            rig.Write (LiveRig::kStart, program);
            bus.WriteByte (0xC004, 0);

            for (Word lcSwitch : { (Word) 0xC083, (Word) 0xC08B })
            {
                bus.ReadByte (lcSwitch);
                bus.ReadByte (lcSwitch);
                rig.Write (0xD000, program);
            }
        }



        //  Two machines run the same random program with the same interrupts,
        //  resets and jumps back into it, one with each record.
        static void AssertRandomRunRecordsTheSame (const char * machineId, unsigned seed, int intervalFrames, int steps)
        {
            static constexpr int               kRestartSteps = 150;
            std::mt19937                       random (seed);
            std::vector<Word>                  offsets;
            std::vector<Byte>                  program       = MakeProgram (random, offsets);
            std::unique_ptr<LiveRig>           direct        = std::make_unique<LiveRig> (machineId, intervalFrames);
            std::unique_ptr<LiveRig>           live          = std::make_unique<LiveRig> (machineId, intervalFrames);
            std::unique_ptr<DirectCallRecord>  reference;
            Word                               start         = 0;
            Byte                               sp            = 0;
            unsigned                           event         = 0;



            for (LiveRig * rig : { direct.get(), live.get() })
            {
                LoadProgram (*rig, program);
            }

            reference = std::make_unique<DirectCallRecord> (direct->machine);
            live->StartLive();

            for (int step = 0; step < steps; step++)
            {
                event = random();
                start = (Word) (LiveRig::kStart + offsets[random() % offsets.size()]);
                sp    = (Byte) random();

                for (LiveRig * rig : { direct.get(), live.get() })
                {
                    if (step % kRestartSteps == 0)
                    {
                        rig->SetRegisters (start, sp);
                    }

                    rig->machine.GetCpu()->GetCpu6502()->SetInterruptLine (CpuInterruptKind::kMaskable,    event % 50 == 1);
                    rig->machine.GetCpu()->GetCpu6502()->SetInterruptLine (CpuInterruptKind::kNonMaskable, event % 90 == 2);
                    rig->Step (1);
                }

                if (event % 5000 == 3)
                {
                    direct->machine.SoftReset();
                    reference->OnReset (false);
                    live->machine.SoftReset();
                    live->live->OnReset (false);
                }
            }

            Assert::AreEqual (direct->machine.GetCpu()->GetPC(),            live->machine.GetCpu()->GetPC(),            L"both machines ran the same");
            Assert::AreEqual (direct->machine.GetCpu()->GetHistoryCycles(), live->machine.GetCpu()->GetHistoryCycles(), L"for as long");
            AssertSameRecord (reference->GetRecord(), live->TakeRecord(), std::format (L"seed {}", seed));
            reference.reset();
        }



        TEST_METHOD (ARandomRunIsRecordedAsIfEachCallWereJudgedAtOnce)
        {
            static constexpr unsigned  kSeeds = 24;
            static constexpr int       kSteps = 4000;



            for (unsigned seed = 1; seed <= kSeeds; seed++)
            {
                //  An odd number of steps, so each run ends at a different
                //  point in the buffer.
                AssertRandomRunRecordsTheSame ((seed % 2 == 0) ? "Apple2e" : "Apple2eEnhanced", seed, 10, kSteps + (int) seed * 37);
            }
        }



        //  Each keyframe settles the record.
        TEST_METHOD (ARandomRunAcrossKeyframesIsRecordedTheSame)
        {
            static constexpr int  kSteps = 60000;



            AssertRandomRunRecordsTheSame ("Apple2eEnhanced", 101, 1, kSteps);
        }



        //  The fetch after a previous one, as a program would make it: the
        //  stack pointer moved as the previous opcode moves it, and a return
        //  to just past the innermost call, apart from a few that are neither.
        static WatchedFetch MakeNextFetch (
            std::mt19937             & random,
            const WatchedFetch       & previous,
            const CallStackRecorder  & recorder,
            bool                       isCalling)
        {
            static constexpr Byte  kOpcodes[] = { 0x20, 0x20, 0x20, 0x20, 0x60, 0x60, 0x60, 0x60, 0x48, 0x68, 0x4C, 0x4C, 0xEA, 0xEA };
            static constexpr Byte  kRare[]    = { 0x9A, 0x40, 0x00, 0x68, 0x68, 0x9B, 0xBB, 0x6C };
            static constexpr Byte  kRts       = 0x60;
            WatchedFetch           next;
            int                    delta      = 0;



            switch (previous.opcode)
            {
            case kJsr:  delta = -2;  break;
            case 0x00:  delta = -3;  break;
            case 0x48:  delta = -1;  break;
            case 0x68:  delta = 1;   break;
            case kRts:  delta = 2;   break;
            case 0x40:  delta = 3;   break;
            default:                 break;
            }

            next.sp     = (Byte) (previous.sp + delta);
            next.pc     = (Word) random();
            next.cycle  = previous.cycle + 1 + random() % 6;
            next.opcode = (random() % 50 == 0) ? kRare[random() % std::size (kRare)] : kOpcodes[random() % std::size (kOpcodes)];

            if (isCalling && random() % 20 != 0)
            {
                next.opcode = kJsr;
            }

            if (random() % 150 == 0)
            {
                next.sp = (Byte) random();
            }

            if (previous.opcode == kRts && !recorder.GetFrames().empty() && random() % 15 != 0)
            {
                next.pc = (Word) (recorder.GetFrames().back().callSite + 3 + ((random() % 20 == 0) ? random() % 6 : 0));
            }

            next.source = (next.opcode == kJsr) ? GetTestSource (next.pc) : (uint16_t) 0;
            return next;
        }



        static uint16_t GetTestSource (Word address)
        {
            return (uint16_t) (address >> 12);
        }



        //  Fetches applied a batch at a time make the record that the same
        //  fetches applied singly make, after every batch.
        TEST_METHOD (ABatchOfFetchesIsAppliedAsEachWouldBe)
        {
            static constexpr int       kBatches     = 1000;
            static constexpr int       kPhase       = 20;
            static constexpr unsigned  kSeed        = 7;
            std::mt19937               random (kSeed);
            CallStackRecorder          single;
            CallStackRecorder          batched;
            uint64_t                   cycle        = 0;
            WatchedFetch               last;
            std::vector<WatchedFetch>  batch;
            size_t                     size         = 0;
            size_t                     mostFrames   = 0;



            for (CallStackRecorder * recorder : { &single, &batched })
            {
                recorder->SetPeek          ([] (Word address) { return (Byte) (address * 7); });
                recorder->SetClock         ([&cycle]          { return cycle; });
                recorder->SetSourceLocator (GetTestSource);
                recorder->Begin            (0, 0xEA, true);
            }

            last.sp     = LiveRig::kStackTop;
            last.opcode = 0xEA;

            for (int i = 0; i < kBatches; i++)
            {
                size = 1 + random() % ((i % 3 == 0) ? 256 : 24);
                batch.clear();

                while (batch.size() < size)
                {
                    last  = MakeNextFetch (random, last, single, (i / kPhase) % 4 == 3);
                    cycle = last.cycle;
                    batch.push_back (last);
                    single.OnInstruction (last.pc, last.sp, last.opcode);
                }

                batched.OnFetches (batch);
                mostFrames = std::max (mostFrames, single.GetFrames().size());
                AssertSameRecord (single.GetRecord(), batched.GetRecord(), std::format (L"batch {}", i));
            }

            Assert::AreEqual ((size_t) 256, mostFrames, L"the program called past the limit");
        }



        //  Calls past the most a record has room for, with no return.
        TEST_METHOD (ARunawayRecursionIsRecordedAsIfEachCallWereJudgedAtOnce)
        {
            static constexpr Byte     kProgram[] = { 0x20, 0x00, 0x08 };    // $0800 JSR $0800
            static constexpr int      kSteps     = 900;
            std::unique_ptr<LiveRig>  direct     = std::make_unique<LiveRig>();
            LiveRig                   live;
            DirectCallRecord          reference (direct->machine);



            live.StartLive();

            for (LiveRig * rig : { direct.get(), &live })
            {
                rig->Write (LiveRig::kStart, kProgram);
                rig->SetRegisters (LiveRig::kStart, LiveRig::kStackTop);
                rig->Step (kSteps);
            }

            AssertSameRecord (reference.GetRecord(), live.TakeRecord(), L"runaway");
        }



        //  A call made before more returns and calls than the buffer has room
        //  for.
        TEST_METHOD (CallsMadeBeforeTheBufferFilledAreRecorded)
        {
            static constexpr Byte  kProgram[] =
            {
                0x20, 0x06, 0x08,       // $0800 JSR $0806
                0x4C, 0x03, 0x08,       // $0803 JMP $0803
                0x20, 0x0F, 0x08,       // $0806 JSR $080F
                0x4C, 0x06, 0x08,       // $0809 JMP $0806
                0xEA, 0xEA, 0xEA,       // $080C
                0x60,                   // $080F RTS
            };
            LiveRig     rig;
            CallRecord  record;



            rig.Write (LiveRig::kStart, kProgram);
            rig.StartLive();
            rig.SetRegisters (LiveRig::kStart, LiveRig::kStackTop);
            rig.Step (1 + 3 * 2000);
            record = rig.TakeRecord();

            Assert::AreEqual ((size_t) 1,    record.frames.size());
            Assert::AreEqual ((Word) 0x0800, record.frames[0].callSite);
            Assert::AreEqual ((Word) 0x0806, record.frames[0].target);
            Assert::AreEqual ((size_t) 1,    record.breaks.size(), L"power-on, and no break");
        }



        //  The instruction that changed a return address is on the frame's
        //  note, and the return is not a break.
        TEST_METHOD (AStoreIntoAReturnAddressIsNotedWithItsAddress)
        {
            static constexpr Byte  kProgram[] =
            {
                0x20, 0x06, 0x08,       // $0800 JSR $0806
                0x4C, 0x03, 0x08,       // $0803 JMP $0803
                0xBA,                   // $0806 TSX
                0xA9, 0x20,             // $0807 LDA #$20
                0x9D, 0x01, 0x01,       // $0809 STA $0101,X
                0x4C, 0x0C, 0x08,       // $080C JMP $080C
            };
            LiveRig     rig;
            CallRecord  record;



            rig.Write (LiveRig::kStart, kProgram);
            rig.StartLive();
            rig.SetRegisters (LiveRig::kStart, LiveRig::kStackTop);
            rig.Step (10);
            record = rig.TakeRecord();

            Assert::AreEqual ((size_t) 1, record.frames.size());
            Assert::IsTrue   (record.frames[0].isRewritten);
            Assert::AreEqual (std::string ("return address changed by the store at $0809"), record.frames[0].note);
        }



        //  A call from the language card's RAM, which maps its ROM back before
        //  the record is taken, is from RAM.
        TEST_METHOD (ACallsSourceIsWhatWasMappedWhenItWasMade)
        {
            static constexpr Byte  kCaller[] = { 0x20, 0x00, 0x08 };                      // $D000 JSR $0800
            static constexpr Byte  kCallee[] = { 0xAD, 0x82, 0xC0, 0x4C, 0x03, 0x08 };    // $0800 LDA $C082 / JMP $0803
            LiveRig                rig;
            DebugMemoryView        view (rig.machine);
            CallRecord             record;
            uint16_t               fromRam   = 0;



            rig.Write (LiveRig::kStart, kCallee);
            rig.machine.GetMemoryBus().ReadByte (0xC083);
            rig.machine.GetMemoryBus().ReadByte (0xC083);
            rig.Write (0xD000, kCaller);
            fromRam = view.GetSourceKey (0xD000);

            rig.StartLive();
            rig.SetRegisters (0xD000, LiveRig::kStackTop);
            rig.Step (20);
            record = rig.TakeRecord();

            Assert::AreNotEqual ((int) fromRam, (int) view.GetSourceKey (0xD000), L"the ROM is mapped now");
            Assert::AreEqual    ((size_t) 1,    record.frames.size());
            Assert::AreEqual    ((int) fromRam, (int) record.frames[0].source);
        }
    };
}





